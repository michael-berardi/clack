/* Clack Stage-0 support routines. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "clack.h"
#define CLACK_SHA_ONLY
#include "clack_rt.c"
#undef CLACK_SHA_ONLY
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#endif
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
        /* Blocks grow with the arena. What is large gets one of its own, behind the one that still has room. */
        size_t usual = !b ? 16384 : b->cap < 1u << 19 ? 2 * b->cap : 1u << 20;
        bool own = b && n > usual / 8;
        size_t cap = (own || n > usual ? n : usual) + align;
        ArenaBlock *made = resize(NULL, sizeof(*b) + cap);
        made->cap = cap;
        made->used = (align - (uintptr_t)made->data % align) % align;
        if (own) { made->next = b->next; b->next = made; } else { made->next = b; a->head = made; }
        b = made;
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

size_t arena_used(const Arena *a) { size_t all=0; for (ArenaBlock *b=a->head;b;b=b->next) all+=b->cap; return all; }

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

void clack_sha256_raw(const uint8_t *data, size_t len, uint8_t out[32]) {
#ifdef __APPLE__
    if (len <= UINT32_MAX) { CC_SHA256(data, (CC_LONG)len, out); return; }  /* the processor's own instructions */
#endif
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                     0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    uint64_t bits = (uint64_t)len * 8;
    if (len >= 64) {
        clack_sha_blocks(h, data, len / 64);
        data += len & ~(size_t)63;
        len &= 63;
    }
    uint8_t tail[128] = {0};
    if (len) memcpy(tail, data, len);
    tail[len] = 0x80;
    size_t end = len < 56 ? 64 : 128;
    for (size_t i = 0; i < 8; ++i) tail[end - 1 - i] = (uint8_t)(bits >> (8 * i));
    clack_sha_blocks(h, tail, end / 64);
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

const ClackWatch *clack_watch;
const char *(*clack_unsaved)(const char *path, size_t *len);
bool clack_file_exists(const char *path) {
    if (clack_unsaved && path) { size_t n; if (clack_unsaved(path, &n)) return true; }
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

bool clack_read_stream(FILE *fp, StrBuf *buf) {
    char chunk[16384];
    size_t n;
    while ((n = fread(chunk, 1, sizeof(chunk), fp))) sb_push_len(buf, chunk, n);
    return !ferror(fp);
}

char *clack_read_file_all(const char *path, size_t *len_out) {
    size_t held = 0;
    const char *text = clack_unsaved ? clack_unsaved(path, &held) : NULL;
    if (text) {
        char *copy = resize(NULL, held + 1);
        memcpy(copy, text, held); copy[held] = 0;
        if (len_out) *len_out = held;
        return copy;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    StrBuf buf = {0};
    bool ok = clack_read_stream(fp, &buf);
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
        mode_t mask = umask(0);     /* a new file is as open as any other that the user makes */
        umask(mask);
        mode_t mode = stat(mode_from, &st) == 0 && S_ISREG(st.st_mode) ? st.st_mode & 0777 : 0666 & ~mask;
        if (fchmod(fd, mode) == 0) fp = fdopen(fd, "wb");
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
        if (!clack_read_stream(out, stdout_out)) rc = -1;
        if (!stdout_out->data) sb_push_str(stdout_out, "");
        fclose(out);
    }
    if (err) {
        rewind(err);
        if (!clack_read_stream(err, stderr_out)) rc = -1;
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
    sf->shown = NULL;
    sf->data = data;
    sf->len = len;
    sf->in_memory = sf->included = false;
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
    id = snapshot(ss, path, copy, len);
    ss->files[id].in_memory = true;
    return id;
}

int sourceset_again(SourceSet *ss, int id) {
    size_t len = ss->files[id].len; bool in_memory = ss->files[id].in_memory;
    char *copy = resize(NULL, len + 1); memcpy(copy, ss->files[id].data, len + 1);
    int again = snapshot(ss, ss->files[id].path, copy, len);
    ss->files[again].shown = ss->files[id].shown;
    ss->files[again].in_memory = in_memory; ss->files[again].is_rust_dialect = ss->files[id].is_rust_dialect;
    return again;
}

void sourceset_missing(SourceSet *ss, const char *path) {
    if (ss->missing_count == ss->missing_cap) {
        ss->missing_cap = ss->missing_cap ? 2 * ss->missing_cap : 16;
        ss->missing = resize(ss->missing, (size_t)ss->missing_cap * sizeof(*ss->missing));
    }
    ss->missing[ss->missing_count++] = duplicate(path);
}

void sourceset_add_beside(SourceSet *ss, const char *path, const char *data, size_t len) {
    if (ss->beside_count == ss->beside_cap) {
        ss->beside_cap = ss->beside_cap ? 2 * ss->beside_cap : 16;
        ss->beside = resize(ss->beside, (size_t)ss->beside_cap * sizeof(*ss->beside));
    }
    char *copy = resize(NULL, len + 1);
    if (len) memcpy(copy, data, len);
    copy[len] = 0;
    ss->beside[ss->beside_count++] = (struct Beside){duplicate(path), copy, len};
}
/* "a@1.0.0/src/../x.txt" is "a@1.0.0/x.txt". What would leave the package is refused. */
static bool shorten(char *path) {
    char *out = path;
    for (const char *s = path; *s; ) {
        size_t n = strcspn(s, "/");
        if (n == 2 && !strncmp(s, "..", 2)) {
            do { if (out == path) return false; --out; } while (out > path && out[-1] != '/');
            if (out == path) return false;
        } else if (n && !(n == 1 && *s == '.')) {
            memmove(out, s, n); out += n;
            if (s[n]) *out++ = '/';
        }
        s += n; if (*s) ++s;
    }
    *out = 0;
    return true;
}
const char *sourceset_find(const SourceSet *ss, const char *path, size_t *len) {
    char *own = duplicate(path);
    const char *data = NULL;
    if (shorten(own)) {
        for (int i = 0; !data && i < ss->count; ++i) if (ss->files[i].in_memory && !strcmp(ss->files[i].path, own)) { data = ss->files[i].data; *len = ss->files[i].len; }
        for (int i = 0; !data && i < ss->beside_count; ++i) if (!strcmp(ss->beside[i].path, own)) { data = ss->beside[i].data; *len = ss->beside[i].len; }
    }
    free(own);
    return data;
}

void sourceset_free(SourceSet *ss) {
    for (int i = 0; i < ss->count; ++i) {
        free(ss->files[i].path);
        free(ss->files[i].data);
    }
    for (int i = 0; i < ss->missing_count; ++i) free(ss->missing[i]);
    for (int i = 0; i < ss->beside_count; ++i) { free(ss->beside[i].path); free(ss->beside[i].data); }
    free(ss->files); free(ss->missing); free(ss->beside);
    sourceset_init(ss);
}
