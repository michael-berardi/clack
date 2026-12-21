/* Clack Stage-0 support routines. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "clack.h"
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <time.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
#include <sys/wait.h>
#include <pwd.h>
#endif

static void oom(void) {
    fputs("clack: out of memory\n", stderr);
    abort();
}

static void *resize(void *ptr, size_t size) {
    void *p = realloc(ptr, size);
    if (!p) oom();
    return p;
}

static char *duplicate(const char *s) {
    size_t n = strlen(s) + 1;
    return memcpy(resize(NULL, n), s, n);
}

void arena_init(Arena *a) { a->head = NULL; }

/* The flexible array itself need not start at a max-aligned offset. */
void *arena_alloc(Arena *a, size_t size) {
    const size_t align = _Alignof(max_align_t);
    if (!size) size = 1;
    if (size > SIZE_MAX - sizeof(ArenaBlock) - 2 * align) oom();
    size_t n = (size + align - 1) / align * align;
    ArenaBlock *b = a->head;
    if (!b || n > b->cap - b->used) {
        size_t cap = (n < 16384 ? 16384 : n) + align;
        b = resize(NULL, sizeof(*b) + cap);
        b->cap = cap;
        b->used = (align - (uintptr_t)b->data % align) % align;
        b->next = a->head;
        a->head = b;
    }
    void *ptr = b->data + b->used;
    b->used += n;
    return memset(ptr, 0, size);
}

char *arena_strndup(Arena *a, const char *s, size_t n) {
    if (n == SIZE_MAX) oom();
    char *r = arena_alloc(a, n + 1);
    if (n) memcpy(r, s, n);
    return r;
}

char *arena_strdup(Arena *a, const char *s) {
    return s ? arena_strndup(a, s, strlen(s)) : NULL;
}

void arena_free(Arena *a) {
    while (a->head) {
        ArenaBlock *b = a->head;
        a->head = b->next;
        free(b);
    }
}

void sb_init(StrBuf *sb) { *sb = (StrBuf){0}; }
void sb_free(StrBuf *sb) { free(sb->data); sb_init(sb); }

static void reserve(StrBuf *sb, size_t add) {
    if (add >= SIZE_MAX - sb->len) oom();
    size_t need = sb->len + add + 1;
    if (sb->cap >= need) return;
    size_t cap = sb->cap ? sb->cap : 128;
    while (cap < need) cap = cap > SIZE_MAX / 2 ? need : cap * 2;
    sb->data = resize(sb->data, cap);
    sb->cap = cap;
}

void sb_push_len(StrBuf *sb, const char *s, size_t n) {
    /* A slice of this buffer remains usable across growth. */
    size_t offset = (size_t)((uintptr_t)s - (uintptr_t)sb->data);
    bool internal = sb->data && offset <= sb->len;
    reserve(sb, n);
    if (n) memmove(sb->data + sb->len, internal ? sb->data + offset : s, n);
    sb->len += n;
    sb->data[sb->len] = 0;
}

void sb_push_char(StrBuf *sb, char c) { sb_push_len(sb, &c, 1); }
void sb_push_str(StrBuf *sb, const char *s) { if (s) sb_push_len(sb, s, strlen(s)); }

void sb_printf(StrBuf *sb, const char *fmt, ...) {
    va_list ap, measure;
    va_start(ap, fmt);
    va_copy(measure, ap);
    int n = vsnprintf(NULL, 0, fmt, measure);
    va_end(measure);
    if (n >= 0) {
        reserve(sb, (size_t)n);
        vsnprintf(sb->data + sb->len, (size_t)n + 1, fmt, ap);
        sb->len += (size_t)n;
    }
    va_end(ap);
}

void sb_push_json_str(StrBuf *sb, const char *s) {
    sb_push_char(sb, '"');
    for (const unsigned char *p = (const unsigned char *)s; p && *p; ++p) {
        switch (*p) {
        case '\\': sb_push_str(sb, "\\\\"); break;
        case '"': sb_push_str(sb, "\\\""); break;
        case '\n': sb_push_str(sb, "\\n"); break;
        case '\r': sb_push_str(sb, "\\r"); break;
        case '\t': sb_push_str(sb, "\\t"); break;
        case '\b': sb_push_str(sb, "\\b"); break;
        case '\f': sb_push_str(sb, "\\f"); break;
        default:
            if (*p < 32) sb_printf(sb, "\\u%04x", (unsigned)*p);
            else sb_push_char(sb, (char)*p);
        }
    }
    sb_push_char(sb, '"');
}

/* FIPS 180-4 sections 4.1.2, 4.2.2, 5 and 6.2. All additions wrap at 32 bits. */
static uint32_t ror(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

static void sha_block(uint32_t state[8], const uint8_t *block) {
    static const uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };
    uint32_t w[64];
    for (int i = 0; i < 16; ++i, block += 4)
        w[i] = (uint32_t)block[0] << 24 | (uint32_t)block[1] << 16 |
               (uint32_t)block[2] << 8 | block[3];
    for (int i = 16; i < 64; ++i) {
        uint32_t x = w[i-15], y = w[i-2];
        uint32_t s0 = ror(x, 7) ^ ror(x, 18) ^ (x >> 3);
        uint32_t s1 = ror(y, 17) ^ ror(y, 19) ^ (y >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t s1 = ror(e, 6) ^ ror(e, 11) ^ ror(e, 25);
        uint32_t s0 = ror(a, 2) ^ ror(a, 13) ^ ror(a, 22);
        uint32_t t1 = h + s1 + ((e & f) ^ (~e & g)) + k[i] + w[i];
        uint32_t t2 = s0 + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

void clack_sha256_raw(const uint8_t *data, size_t len, uint8_t out[32]) {
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                     0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    uint64_t bits = (uint64_t)len * 8;
    while (len >= 64) {
        sha_block(h, data);
        data += 64;
        len -= 64;
    }
    uint8_t tail[128] = {0};
    if (len) memcpy(tail, data, len);
    tail[len] = 0x80;
    size_t end = len < 56 ? 64 : 128;
    for (size_t i = 0; i < 8; ++i) tail[end - 1 - i] = (uint8_t)(bits >> (8 * i));
    sha_block(h, tail);
    if (end == 128) sha_block(h, tail + 64);
    for (int i = 0; i < 32; ++i) out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
}

void clack_sha256_hex_buf(const uint8_t *data, size_t len, char out_hex[65]) {
    static const char hex[] = "0123456789abcdef";
    uint8_t hash[32];
    clack_sha256_raw(data, len, hash);
    for (int i = 0; i < 32; ++i) {
        out_hex[2*i] = hex[hash[i] >> 4];
        out_hex[2*i+1] = hex[hash[i] & 15];
    }
    out_hex[64] = 0;
}

bool clack_sha256_file_hex(const char *path, char out_hex[65]) {
    size_t n;
    char *data = clack_read_file_all(path, &n);
    if (!data) return false;
    clack_sha256_hex_buf((const uint8_t *)data, n, out_hex);
    free(data);
    return true;
}

#if defined(__aarch64__) || defined(_M_ARM64) || defined(__arm64__)
#define HOST_ARCH "aarch64"
#elif defined(__x86_64__) || defined(_M_X64)
#define HOST_ARCH "x86_64"
#elif defined(__i386__) || defined(_M_IX86)
#define HOST_ARCH "i686"
#elif defined(__arm__) || defined(_M_ARM)
#define HOST_ARCH "arm"
#elif defined(__riscv) && __riscv_xlen == 64
#define HOST_ARCH "riscv64"
#else
#define HOST_ARCH "unknown"
#endif
#if defined(_WIN32)
#define HOST_OS "windows"
#ifdef __MINGW32__
#define TRIPLE "-pc-windows-gnu"
#else
#define TRIPLE "-pc-windows-msvc"
#endif
#define STAT _stat64
#define ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#define ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#elif defined(__APPLE__)
#define HOST_OS "macos"
#define TRIPLE "-apple-darwin"
#else
#define HOST_OS "linux"
#define TRIPLE "-unknown-linux-gnu"
#endif
#ifndef _WIN32
#define STAT stat
#define ISDIR(m) S_ISDIR(m)
#define ISREG(m) S_ISREG(m)
#endif

const char *clack_host_os(void) { return HOST_OS; }
const char *clack_host_arch(void) { return HOST_ARCH; }
const char *clack_default_target(void) { return HOST_ARCH TRIPLE; }

bool clack_file_exists(const char *path) {
    struct STAT st;
    return STAT(path, &st) == 0;
}

bool clack_is_file(const char *path) {
    struct STAT st;
    return STAT(path, &st) == 0 && ISREG(st.st_mode);
}

bool clack_is_dir(const char *path) {
    struct STAT st;
    return STAT(path, &st) == 0 && ISDIR(st.st_mode);
}

int64_t clack_file_size_bytes(const char *path) {
    struct STAT st;
    return STAT(path, &st) == 0 ? (int64_t)st.st_size : -1;
}

static bool separator(char c) {
#ifdef _WIN32
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

static size_t root_len(const char *p) {
#ifdef _WIN32
    if (p[0] && p[1] == ':') return 2 + separator(p[2]);
    if (separator(p[0]) && separator(p[1])) {
        size_t i = 2;
        while (p[i] && !separator(p[i])) ++i;
        if (p[i]) ++i;
        while (p[i] && !separator(p[i])) ++i;
        return i;
    }
#endif
    return separator(*p);
}

bool clack_mkdir_p(const char *path) {
    if (!path || !*path) return false;
    char *p = duplicate(path);
    bool ok = true;
    for (size_t i = root_len(p); p[i]; ) {
        if (separator(p[i])) { ++i; continue; }
        while (p[i] && !separator(p[i])) ++i;
        char saved = p[i];
        p[i] = 0;
#ifdef _WIN32
        int rc = _mkdir(p);
#else
        int rc = mkdir(p, 0777);
#endif
        if (rc && !(errno == EEXIST && clack_is_dir(p))) { ok = false; break; }
        p[i] = saved;
    }
    free(p);
    return ok;
}

void clack_dirname(const char *path, char *out, size_t cap) {
    if (!cap) return;
    size_t n = strlen(path), root = root_len(path);
    while (n > root && separator(path[n-1])) --n;
    while (n > root && !separator(path[n-1])) --n;
    while (n > root && separator(path[n-1])) --n;
    if (!n) { path = "."; n = 1; }
    if (n >= cap) n = cap - 1;
    memmove(out, path, n);
    out[n] = 0;
}

void clack_path_join_buf(const char *a, const char *b, char *out, size_t cap) {
    if (!cap) return;
    size_t n = strlen(a);
    StrBuf path = {0};
    if (!root_len(b)) {
        sb_push_str(&path, a);
        if (n && *b && !separator(a[n-1])) sb_push_char(&path, '/');
    }
    sb_push_str(&path, b);
    n = path.len < cap ? path.len : cap - 1;
    memcpy(out, path.data, n);
    out[n] = 0;
    sb_free(&path);
}

static bool read_stream(FILE *fp, StrBuf *buf) {
    char chunk[16384];
    size_t n;
    while ((n = fread(chunk, 1, sizeof(chunk), fp))) sb_push_len(buf, chunk, n);
    return !ferror(fp);
}

char *clack_read_file_all(const char *path, size_t *len_out) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    StrBuf buf = {0};
    bool ok = read_stream(fp, &buf);
    if (fclose(fp) || !ok) { sb_free(&buf); return NULL; }
    if (len_out) *len_out = buf.len;
    return buf.data ? buf.data : duplicate("");
}

/* Exclusive temporary file beside the destination, then one atomic rename. */
static bool write_atomic(const char *path, const char *data, size_t n, const char *mode_from) {
    StrBuf name = {0};
    FILE *fp = NULL;
#ifdef _WIN32
    int fd = -1;
    for (int i = 0; i < 100; ++i) {
        name.len = 0;
        sb_printf(&name, "%s.tmp.%lu.%d", path, (unsigned long)GetCurrentProcessId(), i);
        fd = _open(name.data, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
        if (fd != -1 || errno != EEXIST) break;
    }
    if (fd != -1 && !(fp = _fdopen(fd, "wb"))) _close(fd);
#else
    sb_printf(&name, "%s.tmp.XXXXXX", path);
    int fd = mkstemp(name.data);
    if (fd >= 0) {
        struct stat st;
        bool set_mode = stat(mode_from, &st) == 0 && S_ISREG(st.st_mode);
        if (!set_mode || fchmod(fd, st.st_mode & 0777) == 0) fp = fdopen(fd, "wb");
        if (!fp) close(fd);
    }
#endif
    bool ok = fp && (!n || fwrite(data, 1, n, fp) == n);
    if (fp && fclose(fp)) ok = false;
#ifdef _WIN32
    if (ok) ok = MoveFileExA(name.data, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    if (ok) ok = rename(name.data, path) == 0;
#endif
    if (!ok && fd != -1) remove(name.data);
    sb_free(&name);
    return ok;
}

bool clack_write_file_atomic(const char *path, const char *data, size_t len) {
    return write_atomic(path, data, len, path);
}

bool clack_copy_file(const char *src, const char *dst) {
    size_t len;
    char *data = clack_read_file_all(src, &len);
    if (!data) return false;
    bool ok = write_atomic(dst, data, len, src);
    free(data);
    return ok;
}

int64_t clack_now_ns(void) {
#ifdef _WIN32
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    uint64_t ticks = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return (int64_t)(ticks - UINT64_C(116444736000000000)) * 100;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts)) return -1;
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
#endif
}

char *clack_home_dir(void) {
#ifdef _WIN32
    const char *home = getenv("USERPROFILE");
    if (!home || !*home) home = getenv("HOME");
#else
    const char *home = getenv("HOME");
    if (!home || !*home) {
        struct passwd *pw = getpwuid(getuid());
        if (pw) home = pw->pw_dir;
    }
#endif
    return duplicate(home && *home ? home : ".");
}

static FILE *capture_file(void) {
#ifdef _WIN32
    /* MSVCRT tmpfile() may require write access to the drive root. */
    char dir[MAX_PATH + 1], path[MAX_PATH + 1];
    DWORD n = GetTempPathA(sizeof(dir), dir);
    if (!n || n >= sizeof(dir)) return NULL;
    for (int i = 0; i < 100; ++i) {
        int count = snprintf(path, sizeof(path), "%sclack-%lu-%d.tmp", dir,
                             (unsigned long)GetCurrentProcessId(), i);
        if (count < 0 || (size_t)count >= sizeof(path)) return NULL;
        int fd = _open(path, _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY | _O_TEMPORARY,
                       _S_IREAD | _S_IWRITE);
        if (fd >= 0) {
            FILE *fp = _fdopen(fd, "w+b");
            if (!fp) _close(fd);
            return fp;
        }
        if (errno != EEXIST) return NULL;
    }
    return NULL;
#else
    return tmpfile();
#endif
}

/* Separate streams avoid interleaving and pipe backpressure. NULL inherits. */
int clack_exec_cmd(const char *cmd, StrBuf *stdout_out, StrBuf *stderr_out) {
    FILE *out = stdout_out ? capture_file() : NULL;
    FILE *err = stderr_out ? capture_file() : NULL;
    int rc = -1;
    if ((!stdout_out || out) && (!stderr_out || err)) {
#ifdef _WIN32
        STARTUPINFOA si = {0};
        PROCESS_INFORMATION pi = {0};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        si.hStdOutput = out ? (HANDLE)_get_osfhandle(_fileno(out)) : GetStdHandle(STD_OUTPUT_HANDLE);
        si.hStdError = err ? (HANDLE)_get_osfhandle(_fileno(err)) : GetStdHandle(STD_ERROR_HANDLE);
        if (out) SetHandleInformation(si.hStdOutput, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
        if (err) SetHandleInformation(si.hStdError, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
        StrBuf line = {0};
        sb_printf(&line, "cmd.exe /d /s /c \"%s\"", cmd);
        char shell[MAX_PATH + 1];
        UINT n = GetSystemDirectoryA(shell, sizeof(shell));
        bool have_shell = n && n + sizeof("\\cmd.exe") <= sizeof(shell);
        if (have_shell) memcpy(shell + n, "\\cmd.exe", sizeof("\\cmd.exe"));
        if (have_shell && CreateProcessA(shell, line.data, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
            DWORD code;
            if (WaitForSingleObject(pi.hProcess, INFINITE) == WAIT_OBJECT_0 &&
                GetExitCodeProcess(pi.hProcess, &code)) rc = (int)code;
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        sb_free(&line);
#else
        pid_t pid = fork();
        if (pid == 0) {
            if ((out && dup2(fileno(out), 1) < 0) || (err && dup2(fileno(err), 2) < 0)) _exit(127);
            execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
            _exit(127);
        }
        if (pid > 0) {
            int status;
            pid_t result;
            do { result = waitpid(pid, &status, 0); } while (result < 0 && errno == EINTR);
            if (result == pid) {
                if (WIFEXITED(status)) rc = WEXITSTATUS(status);
                else if (WIFSIGNALED(status)) rc = 128 + WTERMSIG(status);
            }
        }
#endif
    }
    if (out) {
        rewind(out);
        if (!read_stream(out, stdout_out)) rc = -1;
        if (!stdout_out->data) sb_push_str(stdout_out, "");
        fclose(out);
    }
    if (err) {
        rewind(err);
        if (!read_stream(err, stderr_out)) rc = -1;
        if (!stderr_out->data) sb_push_str(stderr_out, "");
        fclose(err);
    }
    return rc;
}

void sourceset_init(SourceSet *ss) { *ss = (SourceSet){0}; }

static int find_file(const SourceSet *ss, const char *path) {
    for (int i = 0; i < ss->count; ++i)
        if (!strcmp(ss->files[i].path, path)) return i;
    return -1;
}

/* Transfer ownership of this exact buffer. Neither hashing nor any frontend
 * phase needs to reopen the path (which may have changed by then). */
static int snapshot(SourceSet *ss, const char *path, char *data, size_t len) {
    if (ss->count == ss->cap) {
        if (ss->cap > INT_MAX / 2) oom();
        ss->cap = ss->cap ? 2 * ss->cap : 8;
        if ((size_t)ss->cap > SIZE_MAX / sizeof(SourceFile)) oom();
        ss->files = resize(ss->files, (size_t)ss->cap * sizeof(SourceFile));
    }
    int id = ss->count;
    SourceFile *sf = &ss->files[id];
    sf->id = id;
    sf->path = duplicate(path);
    sf->data = data;
    sf->len = len;
    const char *ext = strrchr(path, '.');
    sf->is_rust_dialect = ext && !strcmp(ext, ".rs");
    clack_sha256_hex_buf((const uint8_t *)data, len, sf->sha256);
    ss->count++;
    return id;
}

int sourceset_load(SourceSet *ss, const char *path) {
    int id = find_file(ss, path);
    if (id >= 0) return id;
    size_t len;
    char *data = clack_read_file_all(path, &len);
    return data ? snapshot(ss, path, data, len) : -1;
}

int sourceset_add_memory(SourceSet *ss, const char *path, const char *data, size_t len) {
    int id = find_file(ss, path);
    if (id >= 0) return id;
    if (len == SIZE_MAX) return -1;
    char *copy = resize(NULL, len + 1);
    if (len) memcpy(copy, data, len);
    copy[len] = 0;
    return snapshot(ss, path, copy, len);
}

void sourceset_free(SourceSet *ss) {
    for (int i = 0; i < ss->count; ++i) {
        free(ss->files[i].path);
        free(ss->files[i].data);
    }
    free(ss->files);
    sourceset_init(ss);
}
