/* Clack Stage 0: host tools and content-addressed artifacts. */
#ifndef _WIN32
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700 /* realpath in glibc */
#endif
#include "clack.h"
#include "linker.h"
#include "wasm.h"
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <process.h>
#define getpid _getpid
#define rmdir _rmdir
#else
#include <unistd.h>
#include <poll.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/file.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#endif
#endif

#define PATH_CAP 4096

static bool fit(char *dst, size_t cap, const char *s) {
    size_t n = strlen(s);
    if (n >= cap) return false;
    memmove(dst, s, n + 1);
    return true;
}

static bool join(char *dst, size_t cap, const char *dir, const char *name) {
    if (strlen(dir) + strlen(name) + 2 > cap) return false;
    clack_path_join_buf(dir, name, dst, cap);
    return true;
}

bool clack_executable_path(char *out, size_t cap) {
#ifdef _WIN32
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)cap);
    return n && n < cap;
#elif defined(__APPLE__)
    uint32_t n = (uint32_t)cap;
    if (_NSGetExecutablePath(out, &n)) return false;
    /* dyld may return the symlink through which the compiler was invoked. */
    char *resolved = realpath(out, NULL);
    if (!resolved) return false;
    bool ok = fit(out, cap, resolved);
    free(resolved);
    return ok;
#else
    ssize_t n = readlink("/proc/self/exe", out, cap);
    if (n <= 0 || (size_t)n >= cap) return false;
    out[n] = '\0';
    return true;
#endif
}

/* What tells this compiler from any other, for the keys of the cache. On a Mac its signature does: that has a hash of every page of
 * the file, and the system holds the file to it. It is a hundredth of the file, which every build would read whole otherwise. */
#ifdef __APPLE__
static bool signature_hash(const char *exe, char out[65]) {
    union { struct mach_header_64 h; uint8_t bytes[16384]; } head;
    int fd = open(exe, O_RDONLY | O_CLOEXEC);
    ssize_t n = fd < 0 ? -1 : pread(fd, &head, sizeof(head), 0);
    bool ok = false;
    if (n > (ssize_t)sizeof(head.h) && head.h.magic == MH_MAGIC_64) {
        size_t at = sizeof(head.h);
        for (uint32_t i = 0; i < head.h.ncmds && at + sizeof(struct linkedit_data_command) <= (size_t)n; ++i) {
            struct linkedit_data_command c;
            memcpy(&c, head.bytes + at, sizeof(c));
            if (c.cmdsize < sizeof(struct load_command)) break;
            if (c.cmd == LC_CODE_SIGNATURE && c.datasize > 8 && c.datasize < 1u << 24) {
                uint8_t *s = malloc(c.datasize);
                ok = s && pread(fd, s, c.datasize, c.dataoff) == (ssize_t)c.datasize && !memcmp(s, "\xfa\xde\x0c\xc0", 4);
                if (ok) clack_sha256_hex_buf(s, c.datasize, out);
                free(s);
                break;
            }
            at += c.cmdsize;
        }
    }
    if (fd >= 0) close(fd);
    return ok;
}
#endif
bool clack_compiler_id(char out[65]) {
    char exe[PATH_CAP];
    if (!clack_executable_path(exe, sizeof(exe))) return false;
#ifdef __APPLE__
    if (signature_hash(exe, out)) return true;
#endif
    return clack_sha256_file_hex(exe, out);
}

/* Never pass project paths, manifest options or program arguments through a
 * shell. Windows needs the inverse of the CRT's backslash/quote decoding. */
#ifdef _WIN32
static void win_arg(StrBuf *cmd, const char *p) {
    if (cmd->len) sb_push_char(cmd, ' ');
    sb_push_char(cmd, '"');
    while (*p) {
        size_t n = 0;
        while (*p == '\\') { ++p; ++n; }
        if (!*p || *p == '"') n = 2 * n + (*p == '"');
        for (size_t i = 0; i < n; ++i) sb_push_char(cmd, '\\');
        if (*p) sb_push_char(cmd, *p++);
    }
    sb_push_char(cmd, '"');
}
#endif

/* `err`, when the output is captured: 0 leaves the error stream alone, 1 captures it too, 2 drops it. */
int clack_spawn(const char *const *args, StrBuf *capture, int err, bool verbose) {
    if (verbose) {
        for (int i = 0; args[i]; ++i) fprintf(stderr, "%s%s", i ? " " : "+ ", args[i]);
        fputc('\n', stderr);
    }
    fflush(NULL);
    char buf[8192];
#ifdef _WIN32
    /* A program that starts gets every handle that may be passed on: one at a time, or it would hold the pipe of another open. */
    static SRWLOCK starting = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&starting);
    bool started = false;
    StrBuf cmd;
    sb_init(&cmd);
    for (int i = 0; args[i]; ++i) win_arg(&cmd, args[i]);
    STARTUPINFOA si = {0};
    PROCESS_INFORMATION pi = {0};
    SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
    HANDLE rd = NULL, wr = NULL;
    DWORD status = 127;
    si.cb = sizeof(si);
    if (capture) {
        if (!CreatePipe(&rd, &wr, &sa, 0) || !SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0)) goto done;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        si.hStdOutput = wr;
        si.hStdError = err == 1 ? wr : err ? NULL : GetStdHandle(STD_ERROR_HANDLE);
    }
    started = CreateProcessA(NULL, cmd.data, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi);
    if (wr) CloseHandle(wr);
    wr = NULL;
    ReleaseSRWLockExclusive(&starting);
    if (started) {
        if (capture) {
            DWORD n;
            while (ReadFile(rd, buf, sizeof(buf), &n, NULL) && n) sb_push_len(capture, buf, n);
        }
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &status);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    if (0) { done: if (wr) CloseHandle(wr); ReleaseSRWLockExclusive(&starting); }
    if (rd) CloseHandle(rd);
    sb_free(&cmd);
    return (int)status;
#else
    int fd[2];
    if (capture && pipe(fd)) return 127;
    pid_t pid = fork();
    if (pid == 0) {
        if (capture) {
            close(fd[0]);
            if (err == 2) close(STDERR_FILENO), open("/dev/null", O_WRONLY);
            if (dup2(fd[1], STDOUT_FILENO) < 0 || (err == 1 && dup2(fd[1], STDERR_FILENO) < 0)) _exit(127);
            close(fd[1]);
        }
        execvp(args[0], (char *const *)args);
        _exit(errno == ENOENT ? 127 : 126);
    }
    if (capture) {
        close(fd[1]);
        for (;;) {
            ssize_t n = read(fd[0], buf, sizeof(buf));
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            sb_push_len(capture, buf, (size_t)n);
        }
        close(fd[0]);
    }
    if (pid < 0) return 127;
    int status;
    while (waitpid(pid, &status, 0) < 0) if (errno != EINTR) return 127;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
#endif
}

bool clack_cwd(char *out, size_t cap) {
#ifdef _WIN32
    DWORD n = GetCurrentDirectoryA((DWORD)cap, out);
    return n && n < cap;
#else
    return getcwd(out, cap) != NULL;
#endif
}

#ifdef _WIN32
typedef struct { const char *const *const *args; int n; StrBuf *said; int *status; bool verbose; volatile LONG next; } Batch;
static DWORD WINAPI batch_worker(void *x) {
    Batch *b = x;
    for (int i; (i = (int)InterlockedIncrement(&b->next) - 1) < b->n;) b->status[i] = clack_spawn(b->args[i], &b->said[i], 1, b->verbose);
    return 0;
}
#endif
/* Several programs side by side, as many as there are processors, with what each prints and how it ends. */
void clack_spawn_all(const char *const *const *args, int n, StrBuf *said, int *status, bool verbose) {
#ifdef _WIN32
    SYSTEM_INFO cpu; GetSystemInfo(&cpu);
    Batch b = {args, n, said, status, verbose, 0};
    HANDLE others[63]; DWORD k = 0, most = cpu.dwNumberOfProcessors > 64 ? 64 : cpu.dwNumberOfProcessors;
    while (k + 1 < most && (int)k + 1 < n && (others[k] = CreateThread(NULL, 0, batch_worker, &b, 0, NULL))) ++k;
    batch_worker(&b);
    if (k) WaitForMultipleObjects(k, others, TRUE, INFINITE);
    while (k) CloseHandle(others[--k]);
#else
    if (n == 1) { status[0] = clack_spawn(args[0], &said[0], 1, verbose); return; }
    long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    int most = cpus < 1 ? 1 : cpus > 64 ? 64 : (int)cpus, begun = 0, running = 0;
    int *from = calloc((size_t)n, sizeof(*from));
    pid_t *pids = calloc((size_t)n, sizeof(*pids));
    if (!from || !pids) { fputs("clack: out of memory\n", stderr); exit(1); }
    for (int i = 0; i < n; ++i) status[i] = 127;
    fflush(NULL);
    char buf[8192];
    while (begun < n || running > 0) {
        while (begun < n && running < most) {
            const char *const *argv = args[begun];
            int fd[2];
            if (verbose) { for (int i = 0; argv[i]; ++i) fprintf(stderr, "%s%s", i ? " " : "+ ", argv[i]); fputc('\n', stderr); fflush(stderr); }
            pids[begun] = -1;
            if (pipe(fd)) { ++begun; continue; }
            fcntl(fd[0], F_SETFD, FD_CLOEXEC); fcntl(fd[1], F_SETFD, FD_CLOEXEC);
            if (!(pids[begun] = fork())) {
                if (dup2(fd[1], STDOUT_FILENO) < 0 || dup2(fd[1], STDERR_FILENO) < 0) _exit(127);
                execvp(argv[0], (char *const *)argv);
                _exit(errno == ENOENT ? 127 : 126);
            }
            close(fd[1]);
            if (pids[begun] < 0) { close(fd[0]); ++begun; continue; }
            from[begun] = fd[0];
            ++begun; ++running;
        }
        if (running <= 0) break;
        struct pollfd wait[64];
        int which[64], k = 0;
        for (int i = 0; i < begun; ++i) if (pids[i] > 0 && from[i] > 0) { wait[k] = (struct pollfd){ .fd = from[i], .events = POLLIN }; which[k++] = i; }
        if (!k) break;
        if (poll(wait, (nfds_t)k, -1) < 0) { if (errno == EINTR) continue; break; }
        for (int j = 0; j < k; ++j) if (wait[j].revents) {
            int idx = which[j];
            ssize_t got = read(wait[j].fd, buf, sizeof(buf));
            if (got < 0 && errno == EINTR) continue;
            if (got > 0) sb_push_len(&said[idx], buf, (size_t)got);
            else {
                close(wait[j].fd); from[idx] = 0;
                int how;
                while (waitpid(pids[idx], &how, 0) < 0) if (errno != EINTR) { how = 127 << 8; break; }
                status[idx] = WIFEXITED(how) ? WEXITSTATUS(how) : 128 + WTERMSIG(how);
                pids[idx] = 0; --running;
            }
        }
    }
    free(from); free(pids);
#endif
}

bool clack_is_msvc(const char *cc) {
    const char *base = cc;
    for (const char *p = cc; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
#ifdef _WIN32
    return !_stricmp(base, "cl") || !_stricmp(base, "cl.exe");
#else
    return !strcmp(base, "cl") || !strcmp(base, "cl.exe");
#endif
}

bool clack_cc_version(const char *cc, char *out, size_t cap) {
    bool msvc = clack_is_msvc(cc);
    const char *args[] = { cc, msvc ? NULL : "--version", NULL };
    StrBuf text;
    sb_init(&text);
    int rc = clack_spawn(args, &text, true, false);
    while (text.len && strchr("\r\n", text.data[text.len - 1])) text.data[--text.len] = 0;
    bool ok = (!rc || (msvc && rc != 127)) && text.len && fit(out, cap, text.data);
    sb_free(&text);
    return ok;
}

#ifndef _WIN32
static bool in_path(const char *name, char *out) {
    for (const char *at = getenv("PATH"); at && *at; ) {
        size_t len = strcspn(at, ":");
        if (snprintf(out, PATH_CAP, "%.*s/%s", len ? (int)len : 1, len ? at : ".", name) < PATH_CAP && !access(out, X_OK) && clack_is_file(out)) return true;
        at += len; at += *at == ':';
    }
    return false;
}
/* Says which file a tool is without starting it. */
static bool file_identity(StrBuf *b, const char *path) {
    struct stat st;
    if (stat(path, &st)) return false;
#ifdef __APPLE__
    long ns = st.st_mtimespec.tv_nsec;
#else
    long ns = st.st_mtim.tv_nsec;
#endif
    sb_printf(b, " %s:%lld:%lld.%09ld:%lld", path, (long long)st.st_size, (long long)st.st_mtime, ns, (long long)st.st_ino);
    return true;
}

/* Asking a compiler for its version takes as long as compiling a small program, and the file it is says the same. That holds
 * for a compiler itself, not for a script or a wrapper that starts another: those are asked. On macOS `/usr/bin/clang` is such
 * a wrapper, for the compiler of the selected developer folder. Its rules are few and known: with them `direct` and `sdk` get
 * what it would start and use. */
bool clack_cc_identity(const char *cc, char *out, size_t cap, char *direct, char *sdk) {
    char path[PATH_CAP];
    StrBuf b = {0};
    if (direct) *direct = *sdk = 0;
    if (strchr(cc, '/') ? !fit(path, sizeof(path), cc) : !in_path(cc, path)) return false;
#ifdef __APPLE__
    if (!strcmp(path, "/usr/bin/clang")) {
        const char *dev = getenv("DEVELOPER_DIR"), *own = getenv("SDKROOT");
        char link[PATH_CAP], kit[PATH_CAP], settings[PATH_CAP], real[PATH_CAP];
        static const char *const inside[][2] = {
            {"Toolchains/XcodeDefault.xctoolchain/usr/bin/clang", "Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk"},
            {"usr/bin/clang", "SDKs/MacOSX.sdk"},
        };
        if (getenv("TOOLCHAINS")) return false;
        if (!dev || !*dev) {
            ssize_t n = readlink("/var/db/xcode_select_link", link, sizeof(link) - 1);
            if (n <= 0) return false;
            link[n] = 0; dev = link;
        }
        for (int i = 0; i < 2; ++i) {
            if (!join(real, sizeof(real), dev, inside[i][0]) || !join(kit, sizeof(kit), dev, inside[i][1]) || !clack_is_file(real) || !clack_is_dir(kit)) continue;
            sb_push_str(&b, "clang");
            bool ok = join(settings, sizeof(settings), kit, "SDKSettings.json") && file_identity(&b, real) && file_identity(&b, settings) && fit(out, cap, b.data);
            sb_free(&b);
            if (ok && direct) ok = fit(direct, PATH_CAP, real) && fit(sdk, PATH_CAP, own && *own ? "" : kit);
            return ok;
        }
        return false;
    }
#endif
    char *resolved = realpath(path, NULL);
    if (!resolved) return false;
    const char *base = strrchr(resolved, '/');
    bool clang = base && strstr(base, "clang"), ok = false;
    FILE *f = clang || (base && strstr(base, "gcc")) ? fopen(resolved, "rb") : NULL;
    if (f) {
        unsigned char head[4] = {0};
        ok = fread(head, 1, 4, f) == 4 && (!memcmp(head, "\177ELF", 4) || !memcmp(head, "\317\372\355\376", 4));
        fclose(f);
    }
    sb_push_str(&b, clang ? "clang" : "gcc");
    ok = ok && file_identity(&b, resolved) && fit(out, cap, b.data);
    sb_free(&b); free(resolved);
    return ok;
}
#else
bool clack_cc_identity(const char *cc, char *out, size_t cap, char *direct, char *sdk) {
    (void)cc; (void)out; (void)cap;
    if (direct) *direct = *sdk = 0;
    return false;
}
#endif

/* The archiver that goes with a C compiler: `x86_64-w64-mingw32-ar` beside `x86_64-w64-mingw32-gcc`. */
const char *clack_archiver(const char *cc) {
    static char own[PATH_CAP];
    static const char *const names[] = {"gcc", "clang", "cc"};
    const char *ar = getenv("AR");
    if (ar && *ar) return ar;
    if (clack_is_msvc(cc)) return "lib";
    const char *base = strrchr(cc, '/');
    base = base ? base + 1 : cc;
    if (!strstr(base, "-linux-") && !strstr(base, "-mingw32-")) return "ar";  /* `old-cc` is somebody's wrapper */
    for (size_t i = 0, len = strlen(cc); i < sizeof(names) / sizeof(*names); ++i) {
        size_t n = strlen(names[i]);
        if (len <= n || strcmp(cc + len - n, names[i])) continue;
        if (cc[len - n - 1] != '-' || len >= sizeof(own)) break;
        memcpy(own, cc, len - n); strcpy(own + len - n, "ar");
        return own;
    }
    return "ar";
}

/* Shared by the runtime build and the driver, so both use the same ABI. */
int clack_cc_args(const char **args, const char *cc, const char *version,
                  const char *target, int opt, bool linking) {
    int n = 0;
    if (clack_is_wasm(target)) return clack_wasm_cc_args(args, cc, target, opt);
    args[n++] = cc;
    if (clack_is_msvc(cc)) {
        args[n++] = "/nologo";
        args[n++] = "/std:c11";
        args[n++] = opt == 4 ? "/O1" : opt ? "/O2" : "/Od";
        args[n++] = "/utf-8";
        if (!strstr(target, "windows") ||
            (strstr(version, "x64") && !strstr(target, "x86_64")) ||
            (strstr(version, "ARM64") && strstr(target, "x86_64"))) return -1;
    } else {
        args[n++] = "-std=c11";
        if (strstr(target, "linux")) args[n++] = "-pipe";  /* GCC then runs its assembler alongside: 1.5 ms less */
        args[n++] = opt == 4 ? (strstr(version, "clang") ? "-Oz" : "-Os") : opt >= 2 ? "-O3" : opt ? "-O1" : "-O0";
        /* `a * b + c` is rounded after each step, as in Rust. Clang makes one step of it where the machine can, and gcc does not:
         * the same program had other results on another machine or with another C compiler. */
        args[n++] = "-ffp-contract=off";
        if (opt >= 2) {
            args[n++] = "-ffunction-sections";
            args[n++] = "-fdata-sections";
            if (linking && strstr(target, "darwin")) args[n++] = "-Wl,-dead_strip";
            if (linking && strstr(target, "windows-gnu")) args[n++] = "-Wl,--gc-sections";
            if (linking && strstr(target, "linux")) {
                args[n++] = "-Wl,--gc-sections";
                args[n++] = "-Wl,-z,relro";
                args[n++] = "-Wl,-z,now";
            }
        }
        if (linking && strstr(target, "windows-gnu")) args[n++] = "-static";  /* the program needs no DLL of the compiler's */
        if (!opt) args[n++] = "-g";
        if (!strstr(target, "windows")) args[n++] = "-fPIC";
        if (strcmp(target, clack_default_target())) {
#ifdef __APPLE__
            if (strstr(target, "darwin")) {
                args[n++] = "-arch";
                args[n++] = strstr(target, "x86_64") ? "x86_64" : "arm64";
            } else
#endif
            if (strstr(version, "clang")) {
                args[n++] = "-target";
                args[n++] = target;
            } else if (!strstr(cc, target) &&
                       !(strstr(target, "linux-gnu") && strstr(cc, strstr(target, "aarch64") ?
                         "aarch64-linux-gnu-" : "x86_64-linux-gnu-")) &&
                       !(strstr(target, "windows-gnu") && strstr(cc, strstr(target, "aarch64") ?
                         "aarch64-w64-mingw32-" : "x86_64-w64-mingw32-"))) {
                return -1; /* require a target-prefixed cross GCC */
            }
        }
    }
    return n;
}

void clack_cas_root(char *out, size_t cap) {
    if (!cap) return;
    out[0] = 0;
    const char *custom = getenv("CLACK_CACHE_DIR");
    if (custom && *custom) { fit(out, cap, custom); return; }
#ifdef _WIN32
    const char *home = getenv("LOCALAPPDATA");
    if (home && *home) join(out, cap, home, "clack\\cas");
#else
    const char *home = getenv("HOME");
    if (home && *home) join(out, cap, home, ".cache/clack/cas");
#endif
}

/* Length framing keeps the boundary between adjacent variable fields unique. */
static void key_field(StrBuf *b, const char *s) {
    if (!s) s = "";
    sb_printf(b, "%zu:", strlen(s));
    sb_push_str(b, s);
}

void clack_cas_compute_key(const SourceSet *ss, const char *compiler_sha,
                           const char *target, const char *cc_ver, int opt_level,
                           bool test_mode, bool strict_verify, char out_key[65]) {
    StrBuf b;
    sb_init(&b);
    sb_printf(&b, "clack-bin-v1:%d:%d:%d:%d:", opt_level, test_mode, strict_verify, ss->count);
    key_field(&b, CLACK_VERSION);
    for (int i = 0; i < ss->count; ++i) {
        key_field(&b, ss->files[i].path);
        if (ss->files[i].shown) key_field(&b, ss->files[i].shown);
        key_field(&b, ss->files[i].sha256);
    }
    key_field(&b, compiler_sha);
    key_field(&b, target);
    key_field(&b, cc_ver);
    clack_sha256_hex_buf((uint8_t *)b.data, b.len, out_key);
    sb_free(&b);
}

static bool is_hex64(const char *s) {
    if (!s || strlen(s) != 64) return false;
    for (int i = 0; i < 64; ++i) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

static bool plain_file(const char *path, bool directory) {
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_REPARSE_POINT) &&
           !!(attr & FILE_ATTRIBUTE_DIRECTORY) == directory;
#else
    struct stat st;
    return lstat(path, &st) == 0 && (directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode));
#endif
}

#define PRUNE_STAMP ".clack.prune"
#define CACHE_TAG "CACHEDIR.TAG"
static bool protected_name(const char *name) {
    return !strcmp(name, ".clack.lock") || !strcmp(name, ".clack.use") ||
           !strcmp(name, PRUNE_STAMP) || !strcmp(name, CACHE_TAG);
}

static void write_cachedir_tag(const char *dir) {
    static const char tag[] = "Signature: 8a477f597d28d172789f06886806bc55\n"
                              "# This file is a cache directory tag created by Clack.\n";
    char path[PATH_CAP];
    if (join(path, sizeof(path), dir, CACHE_TAG) && !clack_file_exists(path))
        clack_write_file_atomic(path, tag, sizeof(tag) - 1);
}

bool clack_cas_ensure_dir(const char *root) {
    if (!*root || (!clack_is_dir(root) && !clack_mkdir_p(root))) return false;
    write_cachedir_tag(root);
    /* The parent of a custom cache need not belong to Clack. */
    const char *custom = getenv("CLACK_CACHE_DIR");
    if (!custom || !*custom) {
        char parent[PATH_CAP];
        clack_dirname(root, parent, sizeof(parent));
        write_cachedir_tag(parent);
    }
    return true;
}

/* Both limits take unsigned whole numbers. Reject overflow rather than
 * wrapping a large limit into a request to evict nearly everything. */
static bool parse_limit(const char *text, bool bytes, int64_t *out) {
    if (!text || !isdigit((unsigned char)*text)) return false;
    char *end;
    errno = 0;
    unsigned long long value = strtoull(text, &end, 10), scale = 1;
    if (errno) return false;
    if (*end) {
        int unit = tolower((unsigned char)*end++);
        if (bytes) {
            if (unit == 'k') scale = 1024;
            else if (unit == 'm') scale = 1024 * 1024;
            else if (unit == 'g') scale = 1024 * 1024 * 1024;
            else if (unit != 'b') return false;
            if (unit != 'b' && tolower((unsigned char)*end) == 'b') ++end;
        } else {
            if (unit == 'm') scale = 60;
            else if (unit == 'h') scale = 3600;
            else if (unit == 'd') scale = 86400;
            else if (unit != 's') return false;
        }
        if (*end) return false;
    }
    if (value > INT64_MAX / scale) return false;
    *out = (int64_t)(value * scale);
    return true;
}

bool clack_private_dir(const char *parent, char *out, size_t cap) {
    for (int i = 0; i < 32; ++i) {
        char leaf[96];
        snprintf(leaf, sizeof(leaf), ".clack-%ld-%lld-%d", (long)getpid(), (long long)clack_now_ns(), i);
        if (!join(out, cap, parent, leaf)) return false;
#ifdef _WIN32
        if (!_mkdir(out)) return true;
#else
        if (!mkdir(out, 0700)) return true;
#endif
        if (errno != EEXIST) return false;
    }
    return false;
}

/* Whether this is a folder from above whose process has ended without taking it away: it was killed. */
static bool left_behind(const char *name) {
    char *end;
    if (strncmp(name, ".clack-", 7) || !isdigit((unsigned char)name[7])) return false;
    long pid = strtol(name + 7, &end, 10);
    if (*end != '-' || !isdigit((unsigned char)end[1]) || pid <= 0) return false;
    long long made = strtoll(end + 1, &end, 10);
    if (*end != '-' || !isdigit((unsigned char)end[1]) || end[1 + strspn(end + 1, "0123456789")]) return false;
    long long age = (long long)clack_now_ns() - made;
#ifndef _WIN32
    if (kill((pid_t)pid, 0) && errno == ESRCH) return true;
#endif
    return age > 86400000000000LL;  /* the number may belong to another process by now */
}
static void remove_all(const char *dir) {
    char *path = malloc(PATH_CAP);
    if (!path) return;
#ifdef _WIN32
    WIN32_FIND_DATAA entry;
    HANDLE d = join(path, PATH_CAP, dir, "*") ? FindFirstFileA(path, &entry) : INVALID_HANDLE_VALUE;
    if (d != INVALID_HANDLE_VALUE) {
        do {
            const char *name = entry.cFileName;
            if (!strcmp(name, ".") || !strcmp(name, "..") || protected_name(name) || !join(path, PATH_CAP, dir, name)) continue;
            if (plain_file(path, true)) remove_all(path); else { SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL); remove(path); }
        } while (FindNextFileA(d, &entry));
        FindClose(d);
    }
    _rmdir(dir);
#else
    DIR *d = opendir(dir);
    for (struct dirent *e; d && (e = readdir(d)); ) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || protected_name(e->d_name) || !join(path, PATH_CAP, dir, e->d_name)) continue;
        if (plain_file(path, true)) remove_all(path); else unlink(path);
    }
    if (d) closedir(d);
    rmdir(dir);
#endif
    free(path);
}
void clack_sweep_private(const char *parent) {
    char path[PATH_CAP];
#ifdef _WIN32
    WIN32_FIND_DATAA entry;
    HANDLE d = join(path, sizeof(path), parent, ".clack-*") ? FindFirstFileA(path, &entry) : INVALID_HANDLE_VALUE;
    if (d == INVALID_HANDLE_VALUE) return;
    do { if (left_behind(entry.cFileName) && join(path, sizeof(path), parent, entry.cFileName) && plain_file(path, true)) remove_all(path); } while (FindNextFileA(d, &entry));
    FindClose(d);
#else
    DIR *d = opendir(parent);
    for (struct dirent *e; d && (e = readdir(d)); )
        if (left_behind(e->d_name) && join(path, sizeof(path), parent, e->d_name) && plain_file(path, true)) remove_all(path);
    if (d) closedir(d);
#endif
}

static bool clack_publish(const char *src, const char *dst) {
#ifdef _WIN32
    return MoveFileExA(src, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return rename(src, dst) == 0;
#endif
}

bool clack_install_artifact(const char *src, const char *dst, bool executable) {
    char parent[PATH_CAP], tmp[PATH_CAP], path[PATH_CAP];
    clack_dirname(dst, parent, sizeof(parent));
    if (!clack_private_dir(parent, tmp, sizeof(tmp))) return false;
    bool ok = join(path, sizeof(path), tmp, "artifact");
    if (ok) {
        ok = clack_copy_file(src, path);
#ifndef _WIN32
        if (ok && executable) ok = chmod(path, 0755) == 0;
#endif
        if (ok) ok = clack_publish(path, dst);
        if (!ok) remove(path);
    }
    rmdir(tmp);
    return ok;
}

static bool bin_path(const char *key, char *out, size_t cap, bool create) {
    char root[PATH_CAP], name[80];
    clack_cas_root(root, sizeof(root));
    if (!is_hex64(key) || !*root || (create && !clack_cas_ensure_dir(root))) return false;
    snprintf(name, sizeof(name), "bin-%s", key);
    return join(out, cap, root, name);
}

/* What a kept program was when it was kept, beside it: a disk that ran full or a copy cut short must not become a build. */
static bool sum_path(const char *key, char *out, size_t cap) {
    char root[PATH_CAP], name[80];
    clack_cas_root(root, sizeof(root));
    snprintf(name, sizeof(name), "sum-%s", key);
    return is_hex64(key) && join(out, cap, root, name);
}
bool clack_cas_is_whole(const char *key, const char *sha) {
    char path[PATH_CAP];
    size_t len = 0;
    char *kept = sum_path(key, path, sizeof(path)) ? clack_read_file_all(path, &len) : NULL;
    bool ok = kept && len == 64 && !memcmp(kept, sha, 64);
    free(kept);
    if (ok) clack_cas_used(path);
    return ok;
}

bool clack_cas_lookup_bin(const char *key, char *out_bin_path, size_t cap) {
    return bin_path(key, out_bin_path, cap, false) && plain_file(out_bin_path, false) &&
           clack_file_size_bytes(out_bin_path) > 0;
}

bool clack_cas_store_bin(const char *key, const char *src_bin_path,
                         char *out_bin_path, size_t cap) {
    char sha[65], sum[PATH_CAP];
    return bin_path(key, out_bin_path, cap, true) && clack_file_size_bytes(src_bin_path) > 0 && clack_sha256_file_hex(src_bin_path, sha) &&
           clack_install_artifact(src_bin_path, out_bin_path, true) && sum_path(key, sum, sizeof(sum)) && clack_write_file_atomic(sum, sha, 64);
}

static bool obj_path(const char *key, char *out, size_t cap, bool create) {
    char root[PATH_CAP], name[80];
    clack_cas_root(root, sizeof(root));
    if (!is_hex64(key) || !*root || (create && !clack_cas_ensure_dir(root))) return false;
    snprintf(name, sizeof(name), "obj-%s", key);
    return join(out, cap, root, name);
}
bool clack_cas_lookup_obj(const char *key, char *out_obj_path, size_t cap) {
    if (!obj_path(key, out_obj_path, cap, false) || !plain_file(out_obj_path, false) || clack_file_size_bytes(out_obj_path) <= 0) return false;
    clack_cas_used(out_obj_path);
    return true;
}
bool clack_cas_store_obj(const char *key, const char *src_obj_path) {
    char dst[PATH_CAP];
    return obj_path(key, dst, sizeof(dst), true) && clack_file_size_bytes(src_obj_path) > 0 && clack_install_artifact(src_obj_path, dst, false);
}

static bool runtime_at(const char *dir, char *src, char *hdr) {
    return dir && *dir && join(src, PATH_CAP, dir, "clack_rt.c") &&
           join(hdr, PATH_CAP, dir, "clack_rt.h") &&
           clack_file_exists(src) && clack_file_exists(hdr);
}

static bool find_runtime(const char *rt_dir, char *src, char *hdr) {
    char dir[PATH_CAP], exe[PATH_CAP], parent[PATH_CAP];
    if (runtime_at(rt_dir, src, hdr)) return true;
    const char *root = getenv("CLACK_ROOT_DIR");
    if (root && *root && join(dir, sizeof(dir), root, "runtime") && runtime_at(dir, src, hdr)) return true;
    if (clack_executable_path(exe, sizeof(exe))) {
        clack_dirname(exe, parent, sizeof(parent));
        if (join(dir, sizeof(dir), parent, "../share/clack/runtime") && runtime_at(dir, src, hdr)) return true;
        if (join(dir, sizeof(dir), parent, "../runtime") && runtime_at(dir, src, hdr)) return true;
        if (join(dir, sizeof(dir), parent, "runtime") && runtime_at(dir, src, hdr)) return true;
    }
#ifdef CLACK_ROOT_DIR
    if (join(dir, sizeof(dir), CLACK_ROOT_DIR, "runtime") && runtime_at(dir, src, hdr)) return true;
#endif
    if (runtime_at("/usr/local/share/clack/runtime", src, hdr)) return true;
    const char *home = getenv("HOME");
#ifdef _WIN32
    if (!home) home = getenv("USERPROFILE");
#endif
    return home && join(dir, sizeof(dir), home, ".local/share/clack/runtime") && runtime_at(dir, src, hdr);
}

/* The runtime's source: the one beside the compiler, or the one inside it when there is none. */
static char *runtime_source(const char *rt_dir, const char *leaf, size_t *len, bool required) {
    char c[PATH_CAP], h[PATH_CAP], dir[PATH_CAP], path[PATH_CAP];
    if (find_runtime(rt_dir, c, h)) {
        clack_dirname(c, dir, sizeof(dir));
        char *text = join(path, sizeof(path), dir, leaf) ? clack_read_file_all(path, len) : NULL;
        if (!text && required) fprintf(stderr, "clack: cannot read runtime file %s/%s; check CLACK_ROOT_DIR\n", dir, leaf);
        return text;
    }
    const uint8_t *in = clack_embedded(leaf, len);
    if (!in && required) fprintf(stderr, "clack: missing embedded runtime file %s; check CLACK_ROOT_DIR\n", leaf);
    char *copy = in ? malloc(*len + 1) : NULL;
    if (copy) { memcpy(copy, in, *len); copy[*len] = 0; }
    return copy;
}
/* The same, read once: a build asks for it three times. It is not freed. */
static const char *runtime_text(const char *leaf, size_t *len) {
    static struct { char leaf[32]; char *text; size_t len; } kept[2 * (CLACK_RT_MOD_COUNT + 5)];
    size_t i = 0;
    for (; i < sizeof(kept) / sizeof(*kept) && *kept[i].leaf; ++i) if (!strcmp(kept[i].leaf, leaf)) { *len = kept[i].len; return kept[i].text; }
    char *text = runtime_source(NULL, leaf, len, false);
    if (i < sizeof(kept) / sizeof(*kept)) { snprintf(kept[i].leaf, sizeof(kept[i].leaf), "%s", leaf); kept[i].text = text; kept[i].len = *len; }
    return text;
}
const char *clack_runtime_file(const char *leaf, size_t *len) { return runtime_text(leaf, len); }
/* The runtime beside the compiler is not part of the compiler's own hash. */
static void windows_key(StrBuf *b);
void clack_runtime_key(StrBuf *out, const char *target) {
    if (strstr(target, "windows")) windows_key(out);
    for (int i = -2; i < CLACK_RT_MOD_COUNT; ++i) {
        char leaf[64], sha[65] = "";
        size_t len = 0;
        snprintf(leaf, sizeof(leaf), "clack_%s.%c", i < 0 ? "rt" : clack_runtime_mod_name(i), i == -2 ? 'h' : 'c');
        const char *text = runtime_text(leaf, &len);
        if (text) clack_sha256_hex_buf((const uint8_t *)text, len, sha);
        sb_printf(out, "%s:", sha);
    }
}
static bool is_embedded(const char *leaf, const char *text, size_t len) {
    size_t n;
    const uint8_t *in = clack_embedded(leaf, &n);
    return in && n == len && !memcmp(in, text, n);
}
/* The object inside the compiler for a source, when it was made from these very bytes and works on this machine. */
static bool windows_embedded(void);
static const uint8_t *prebuilt(const char *stem, const char *src, size_t slen, const char *hdr, size_t hlen, const char *target, size_t *len) {
    char c[64], o[64];
    snprintf(c, sizeof(c), "clack_%s.c", stem); snprintf(o, sizeof(o), "clack_%s.o", stem);
    return !strcmp(target, clack_default_target()) && clack_embedded_fits() && is_embedded(c, src, slen) && is_embedded("clack_rt.h", hdr, hlen) && (!strstr(target, "windows") || windows_embedded()) ? clack_embedded(o, len) : NULL;
}

/* The core and the modules that a program needs, from inside the compiler. 0 when the runtime beside the compiler is not the
 * one they were made from, or they are not for this target. */
int clack_runtime_prebuilt(const char *c_text, const char *target, LinkInput out[CLACK_RT_MOD_COUNT + 1]) {
    unsigned need = clack_runtime_mods_used(c_text), have = 0;
    size_t hlen = 0;
    const char *hdr = runtime_text("clack_rt.h", &hlen);
    int n = 0;
    bool ok = hdr != NULL;
    for (int i = -1; ok && i < CLACK_RT_MOD_COUNT; ++i) {
        if (i >= 0 && (!(need & 1u << i) || have & 1u << i)) continue;
        const char *stem = i < 0 ? "rt" : clack_runtime_mod_name(i);
        char leaf[64];
        size_t slen = 0;
        snprintf(leaf, sizeof(leaf), "clack_%s.c", stem);
        const char *src = runtime_text(leaf, &slen);
        out[n] = (LinkInput){.name = stem, .runtime = true};
        out[n].data = src ? prebuilt(stem, src, slen, hdr, hlen, target, &out[n].len) : NULL;
        ok = out[n++].data != NULL;
        if (ok && i >= 0) { have |= 1u << i; need |= clack_runtime_mods_used(src); if (need & ~have) i = -1; }
    }
    return ok ? n : 0;
}

/* OS locks are automatically released even if a compiler process is killed.
 * Leave the lock inode alone during GC, including when another builder waits. */
#ifdef _WIN32
typedef HANDLE Lock;
#else
typedef int Lock;
#endif
typedef enum { LOCK_ALONE, LOCK_SHARED, LOCK_TRY_ALONE } LockHow;
static bool lock_file(const char *root, const char *name, LockHow how, Lock *lock) {
    char path[PATH_CAP];
    if (!join(path, sizeof(path), root, name)) return false;
#ifdef _WIN32
    OVERLAPPED pos = {0};
    *lock = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (*lock == INVALID_HANDLE_VALUE) return false;
    if (LockFileEx(*lock, (how == LOCK_SHARED ? 0 : LOCKFILE_EXCLUSIVE_LOCK) | (how == LOCK_TRY_ALONE ? LOCKFILE_FAIL_IMMEDIATELY : 0), 0, 1, 0, &pos)) return true;
    CloseHandle(*lock);
#else
    struct flock fl = {0};
    fl.l_type = how == LOCK_SHARED ? F_RDLCK : F_WRLCK;
    fl.l_whence = SEEK_SET;
    *lock = open(path, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (*lock < 0) return false;
    do {
        if (!fcntl(*lock, how == LOCK_TRY_ALONE ? F_SETLK : F_SETLKW, &fl)) return true;
    } while (errno == EINTR);
    close(*lock);
#endif
    return false;
}
static bool cas_lock(const char *root, Lock *lock) { return lock_file(root, ".clack.lock", LOCK_ALONE, lock); }

static void cas_unlock(Lock lock) {
#ifdef _WIN32
    CloseHandle(lock);
#else
    close(lock);
#endif
}

/* A build links what it found in the cache, or what it put there, long after it looked: `clack cache gc` waits until no build
 * is under way, and a build that begins meanwhile waits for it. */
#define USE_LOCK ".clack.use"
static Lock using;
static int users;
bool clack_cas_use(bool create) {
    char root[PATH_CAP];
    if (users) { ++users; return true; }
    clack_cas_root(root, sizeof(root));
    if (!(create ? clack_cas_ensure_dir(root) : clack_is_dir(root))) return false;
    if (!lock_file(root, USE_LOCK, LOCK_SHARED, &using)) return false;  /* a read-only cache cannot be emptied either */
    users = 1; return true;
}
static void maybe_prune(void);
void clack_cas_leave(bool prune) {
    if (users && !--users) {
        cas_unlock(using);
        /* A build may still need even the oldest archive up to this point. */
        if (prune) maybe_prune();
    }
}

#define RT_HEADER "clack_rt.h"
#define RT_PCH RT_HEADER ".pch"  /* before 0.6 a cache could hold one */

/* Optional runtime modules, in link order: a module may only depend on the
 * modules after it and on the core archive. */
static const char *const rt_mods[CLACK_RT_MOD_COUNT] = {"sim", "http", "net", "thread", "gpu", "ml", "std", "check"};

const char *clack_runtime_mod_name(int index) {
    return index >= 0 && index < CLACK_RT_MOD_COUNT ? rt_mods[index] : NULL;
}

/* Look at identifiers in generated C and in the runtime modules themselves. The more specific
 * std_ prefixes belong to the thread module, even in a program that also uses other threads. */
static unsigned runtime_module(const char *name, size_t len) {
    if (len < 7 || memcmp(name, "clack_", 6)) return 0;
    name += 6; len -= 6;
#define PREFIX(s) (len >= sizeof(s) - 1 && !memcmp(name, s, sizeof(s) - 1))
#define EXACT(s) (len == sizeof(s) - 1 && PREFIX(s))
    if (PREFIX("sim_")) return CLACK_RT_MOD_SIM;
    if (PREFIX("http_")) return CLACK_RT_MOD_HTTP;
    if (PREFIX("net_")) return CLACK_RT_MOD_NET;
    if (PREFIX("thread_") || PREFIX("task_") || PREFIX("mutex_") || PREFIX("chan_") || PREFIX("sync_") ||
        PREFIX("atomic_") || EXACT("proc_run_batch") || PREFIX("std_task_") || PREFIX("std_bell_") || PREFIX("std_seat_"))
        return CLACK_RT_MOD_THREAD;
    if (PREFIX("gpu_")) return CLACK_RT_MOD_GPU;
    if (PREFIX("ml_") || PREFIX("float_") || PREFIX("fs_mmap_") || PREFIX("ipc_shm_")) return CLACK_RT_MOD_ML;
    if (PREFIX("std_")) return CLACK_RT_MOD_STD;
    if (EXACT("check_main") || EXACT("bench_main")) return CLACK_RT_MOD_CHECK;
#undef EXACT
#undef PREFIX
    return 0;
}
static bool identifier_byte(char c) { return c == '_' || isalnum((unsigned char)c); }
unsigned clack_runtime_mods_used(const char *c_text) {
    if (!c_text) return 0;
    unsigned mods = 0;
    for (const char *p = c_text; *p; ) {
        if (*p == '"' || *p == '\'') {
            char quote = *p++;
            const char *name = p;
            while (*p && *p != quote) { if (*p == '\\' && p[1]) ++p; ++p; }
            /* #[link_name] gives the linker a name in __asm__("..."), with a leading _ on macOS. */
            const size_t n = sizeof("__asm__(\"") - 1;
            if ((size_t)(name - c_text) >= n && !memcmp(name - n, "__asm__(\"", n)) {
                if (*name == '_') ++name;
                mods |= runtime_module(name, (size_t)(p - name));
            }
            if (*p) ++p;
        } else if (*p == '/' && p[1] == '/') {
            p += strcspn(p, "\n");
        } else if (*p == '/' && p[1] == '*') {
            p = strstr(p + 2, "*/");
            if (!p) break;
            p += 2;
        } else if (!identifier_byte(*p)) ++p;
        else {
            const char *name = p++;
            while (identifier_byte(*p)) ++p;
            mods |= runtime_module(name, (size_t)(p - name));
        }
    }
    return mods;
}

/* rt-<key> holds the core archive; rt-<mod>-<key> holds one optional module.
 * Module names are not hex, so the two forms cannot be confused. */
static const char *runtime_dir_stem(const char *name) {
    if (strncmp(name, "rt-", 3)) return NULL;
    name += 3;
    const char *stem = "rt";
    for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i) {
        size_t n = strlen(rt_mods[i]);
        if (!strncmp(name, rt_mods[i], n) && name[n] == '-') { stem = rt_mods[i]; name += n + 1; break; }
    }
    return is_hex64(name) ? stem : NULL;
}

/* What the sources include besides, for Windows alone. */
static const char *const win_headers[] = {"clack_win.h", "clack_win_rt.h", "clack_win_std.h", "clack_win_http.h"};
enum { WIN_HEADERS = sizeof(win_headers) / sizeof(*win_headers) };
static bool windows_embedded(void) {
    for (int i = 0; i < WIN_HEADERS; ++i) { size_t len = 0; const char *text = runtime_text(win_headers[i], &len); if (!text || !is_embedded(win_headers[i], text, len)) return false; }
    return true;
}

/* Compile exactly the bytes hashed, including the header. Publish both as one
 * directory. Generated code includes that same header, never a fresh read.
 * A module also keeps its object, so a staticlib can absorb it as a member. */
static bool compile_runtime(const char *root, const char *dest, const char *cc,
                            const char *version, const char *target, int opt, const char *stem,
                            const char *src, size_t slen, const char *hdr, size_t hlen) {
    char tmp[PATH_CAP], c[PATH_CAP], h[PATH_CAP], obj[PATH_CAP], lib[PATH_CAP];
    char objarg[PATH_CAP + 8], libarg[PATH_CAP + 8], map[PATH_CAP + 64], leaf[3][64];
    const char *args[24];
    bool core = !strcmp(stem, "rt");
    int n = clack_cc_args(args, cc, version, target, opt, false);
    if (n < 0 || !clack_private_dir(root, tmp, sizeof(tmp))) return false;
    bool ok = false;
    snprintf(leaf[0], sizeof(leaf[0]), "clack_%s.c", stem);
    snprintf(leaf[1], sizeof(leaf[1]), "clack_%s.o", stem);
    snprintf(leaf[2], sizeof(leaf[2]), "libclack_%s.a", stem);
    if (!join(c, sizeof(c), tmp, leaf[0]) || !join(h, sizeof(h), tmp, RT_HEADER) ||
        !join(obj, sizeof(obj), tmp, leaf[1]) || !join(lib, sizeof(lib), tmp, leaf[2])) {
        rmdir(tmp);
        return false;
    }
    if (!clack_write_file_atomic(c, src, slen) || !clack_write_file_atomic(h, hdr, hlen)) goto cleanup;
    for (int i = 0; i < WIN_HEADERS && strstr(target, "windows"); ++i) {
        char at[PATH_CAP]; size_t len = 0; const char *text = runtime_text(win_headers[i], &len);
        if (!text || !join(at, sizeof(at), tmp, win_headers[i]) || !clack_write_file_atomic(at, text, len)) { fprintf(stderr, "clack: missing runtime/%s; check CLACK_ROOT_DIR\n", win_headers[i]); goto cleanup; }
    }
    bool msvc = clack_is_msvc(cc);
    size_t olen = 0;
    const uint8_t *made = opt == 4 ? NULL : prebuilt(stem, src, slen, hdr, hlen, target, &olen);
    if (msvc) {
        snprintf(objarg, sizeof(objarg), "/Fo%s", obj);
        args[n++] = "/c";
        args[n++] = objarg;
    } else {
        if (!core && !strstr(target, "windows") && strcmp(stem, "net")) args[n++] = "-pthread";
        /* What a panic names is `runtime/clack_rt.c`, not the folder it was compiled in, which has the user's name in it. */
        snprintf(map, sizeof(map), "-ffile-prefix-map=%s=runtime", tmp);
        args[n++] = map;
        args[n++] = "-c";
        args[n++] = "-o";
        args[n++] = obj;
    }
    args[n++] = c;
    args[n] = NULL;
    size_t llen = 0;
    const uint8_t *archive = made ? clack_embedded(leaf[2], &llen) : NULL;
    if (archive) {
        ok = (core || clack_write_file_atomic(obj, (const char *)made, olen)) && clack_write_file_atomic(lib, (const char *)archive, llen);
        goto cleanup;
    }
    if (made ? !clack_write_file_atomic(obj, (const char *)made, olen) : clack_spawn(args, NULL, false, false) != 0) goto cleanup;
    n = 0;
    args[n++] = clack_archiver(cc);
    if (msvc) {
        snprintf(libarg, sizeof(libarg), "/OUT:%s", lib);
        args[n++] = "/nologo";
        args[n++] = libarg;
    } else {
        args[n++] = "rcs";
        args[n++] = lib;
    }
    args[n++] = obj;
    args[n] = NULL;
    ok = !clack_spawn(args, NULL, false, false) && clack_file_size_bytes(lib) > 0;
cleanup:
    remove(c);
    for (int i = 0; i < WIN_HEADERS && strstr(target, "windows"); ++i) { char at[PATH_CAP]; if (join(at, sizeof(at), tmp, win_headers[i])) remove(at); }
    if (core || !ok) remove(obj);
    if (ok && clack_publish(tmp, dest)) return true;
    remove(obj);
    remove(h);
    remove(lib);
    rmdir(tmp);
    return false;
}

/* Reuse a published directory only if its archive and the exact header it
 * was compiled against are both still present; otherwise rebuild it. */
static bool publish_runtime(const char *root, const char *name, const char *stem, const char *cc,
                            const char *version, const char *target, int opt,
                            const char *src, size_t slen, const char *hdr, size_t hlen,
                            const char *hdr_sha, char *out_lib_path, size_t out_cap) {
    char dest[PATH_CAP], h[PATH_CAP], obj[PATH_CAP], leaf[2][64];
    bool core = !strcmp(stem, "rt"), ok = false;
    snprintf(leaf[0], sizeof(leaf[0]), "libclack_%s.a", stem);
    snprintf(leaf[1], sizeof(leaf[1]), "clack_%s.o", stem);
    if (!join(dest, sizeof(dest), root, name) || !join(out_lib_path, out_cap, dest, leaf[0]) ||
        !join(h, sizeof(h), dest, RT_HEADER) || !join(obj, sizeof(obj), dest, leaf[1]) ||
        !clack_mkdir_p(root)) return false;
    Lock lock;
    if (!cas_lock(root, &lock)) return false;
    if (plain_file(dest, true)) {
        char cached_sha[65];
        ok = plain_file(out_lib_path, false) && clack_file_size_bytes(out_lib_path) > 0 &&
             (core || (plain_file(obj, false) && clack_file_size_bytes(obj) > 0)) &&
             plain_file(h, false) && clack_sha256_file_hex(h, cached_sha) && !strcmp(cached_sha, hdr_sha);
        if (!ok) {
            /* Recover an interrupted GC without removing unrelated files. */
            if (plain_file(h, false)) remove(h);
            if (plain_file(obj, false)) remove(obj);
            if (plain_file(out_lib_path, false)) remove(out_lib_path);
            rmdir(dest);
        }
    }
    if (ok) clack_cas_used(out_lib_path);
    if (!ok) ok = compile_runtime(root, dest, cc, version, target, opt, stem, src, slen, hdr, hlen);
    cas_unlock(lock);
    return ok;
}

/* The C compiler and linker read these on their own, so they are inputs like any flag: a binary built for macOS 13
 * must never be answered with one cached for macOS 27. One that is set but empty is not the same as one that is unset: an empty
 * CPATH searches the current directory. */
void clack_cc_env_key(StrBuf *b) {
    static const char *const names[] = {
        "MACOSX_DEPLOYMENT_TARGET", "SDKROOT", "DEVELOPER_DIR", "CPATH", "C_INCLUDE_PATH", "LIBRARY_PATH",
        "OBJC_INCLUDE_PATH", "COMPILER_PATH", "GCC_EXEC_PREFIX", "CCC_OVERRIDE_OPTIONS", "AR",
        "CL", "_CL_", "LINK", "_LINK_", "INCLUDE", "LIB",
    };
    int set = 0;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) set += getenv(names[i]) != NULL;
    sb_printf(b, "env%d:", set);
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        const char *value = getenv(names[i]);
        if (value) { key_field(b, names[i]); key_field(b, value); }
    }
}

static void windows_key(StrBuf *b) {
    for (int i = 0; i < WIN_HEADERS; ++i) {
        char sha[65] = ""; size_t len = 0; const char *text = runtime_text(win_headers[i], &len);
        if (text) clack_sha256_hex_buf((const uint8_t *)text, len, sha);
        key_field(b, sha);
    }
}
static void runtime_key(StrBuf *b, const char *tag, int opt, const char *src, size_t slen,
                        const char *hdr, size_t hlen, const char *target, const char *cc,
                        const char *version, char hdr_sha[65], char key[65]) {
    char sha[65];
    sb_printf(b, "%s:%d:", tag, opt);
    key_field(b, CLACK_VERSION);
    clack_sha256_hex_buf((const uint8_t *)src, slen, sha);
    key_field(b, sha);
    clack_sha256_hex_buf((const uint8_t *)hdr, hlen, hdr_sha);
    key_field(b, hdr_sha);
    if (strstr(target, "windows")) windows_key(b);
    key_field(b, target);
    key_field(b, cc);
    key_field(b, version);
    clack_cc_env_key(b);
    clack_sha256_hex_buf((const uint8_t *)b->data, b->len, key);
    sb_free(b);
}

/* cc_ver is in/out: what tells this compiler from another, asked of it when it is empty. */
bool clack_runtime_at_root(const char *root, const char *rt_dir, const char *cc,
                           const char *target, int opt_level, char *out_lib_path,
                           size_t out_cap, char *cc_ver, size_t cc_ver_cap) {
    char key[65], sha[65], name[72];
    size_t slen = 0, hlen = 0;
    if (!root || !*root) {
        fprintf(stderr, "clack: missing cache root; set CLACK_CACHE_DIR to a writable directory\n");
        return false;
    }
    char *src = runtime_source(rt_dir, "clack_rt.c", &slen, true);
    if (!src) return false;
    char *hdr = runtime_source(rt_dir, RT_HEADER, &hlen, true);
    if (!hdr) { free(src); return false; }
    bool ok = false;
    if (*cc_ver || clack_cc_version(cc, cc_ver, cc_ver_cap)) {
        StrBuf b;
        sb_init(&b);
        runtime_key(&b, "clack-rt-v4", opt_level, src, slen, hdr, hlen, target, cc, cc_ver, sha, key);
        snprintf(name, sizeof(name), "rt-%s", key);
        ok = publish_runtime(root, name, "rt", cc, cc_ver, target, opt_level, src, slen, hdr, hlen,
                             sha, out_lib_path, out_cap);
    }
    free(src);
    free(hdr);
    return ok;
}

bool clack_cas_ensure_runtime(const char *rt_dir, const char *cc, const char *target, int opt_level,
                              char *out_lib_path, size_t out_cap, char *out_cc_ver, size_t cc_ver_cap) {
    char root[PATH_CAP];
    clack_cas_root(root, sizeof(root));
    return clack_runtime_at_root(root, rt_dir, cc, target, opt_level, out_lib_path, out_cap, out_cc_ver, cc_ver_cap);
}

/* The module is compiled against the header published beside the core
 * archive: the very bytes the generated program includes. Its source comes
 * from the directory that provides clack_rt.c. */
bool clack_runtime_mod_at_root(const char *root, const char *core_lib_path, int mod_index,
                               const char *cc, const char *cc_ver, const char *target, int opt_level,
                               char *out_lib_path, size_t out_cap, unsigned *out_deps) {
    char h[PATH_CAP], dir[PATH_CAP], key[65], sha[65], leaf[64], stem[32], name[112];
    const char *mod = clack_runtime_mod_name(mod_index);
    if (out_deps) *out_deps = 0;
    if (!mod || !*root || !core_lib_path || !cc_ver || !*cc_ver) return false;
    snprintf(leaf, sizeof(leaf), "clack_%s.c", mod);
    clack_dirname(core_lib_path, dir, sizeof(dir));
    if (!join(h, sizeof(h), dir, RT_HEADER)) return false;
    size_t slen = 0, hlen = 0;
    char *src = runtime_source(NULL, leaf, &slen, false), *hdr = clack_read_file_all(h, &hlen);
    if (!src) fprintf(stderr, "clack: missing runtime module source %s (required by std::%s)\n", leaf, mod);
    bool ok = false;
    if (src && hdr) {
        StrBuf b;
        sb_init(&b);
        key_field(&b, mod);
        runtime_key(&b, "clack-rtmod-v3", opt_level, src, slen, hdr, hlen, target, cc, cc_ver, sha, key);
        snprintf(name, sizeof(name), "rt-%s-%s", mod, key);
        snprintf(stem, sizeof(stem), "%s", mod);
        ok = publish_runtime(root, name, stem, cc, cc_ver, target, opt_level, src, slen, hdr, hlen,
                             sha, out_lib_path, out_cap);
        if (ok && out_deps) *out_deps = clack_runtime_mods_used(src) & ~(1u << mod_index);
    }
    free(src);
    free(hdr);
    return ok;
}

bool clack_cas_ensure_runtime_mod(const char *core_lib_path, int mod_index, const char *cc,
                                  const char *cc_ver, const char *target, int opt_level,
                                  char *out_lib_path, size_t out_cap, unsigned *out_deps) {
    char root[PATH_CAP];
    clack_cas_root(root, sizeof(root));
    return clack_runtime_mod_at_root(root, core_lib_path, mod_index, cc, cc_ver, target, opt_level,
                                     out_lib_path, out_cap, out_deps);
}

/* CLACK_CACHE_DIR can contain unrelated files. Never follow links or
 * descend into unrecognized folders. Stats, GC and eviction share a walker. */
typedef enum { ENTRIES, RUNS, PACKAGES, EVAL, CHECK, LSP, ALL_OURS } Folder;
typedef struct {
    int64_t size, mtime;
    bool dir;
} CacheInfo;

static bool is_sep(char c) {
#ifdef _WIN32
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

#ifdef _WIN32
static int64_t filetime_ns(FILETIME ft) {
    uint64_t ticks = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    uint64_t epoch = UINT64_C(116444736000000000);
    if (ticks < epoch) ticks = epoch;
    return ticks - epoch > INT64_MAX / 100 ? INT64_MAX : (int64_t)(ticks - epoch) * 100;
}
#else
static int64_t stat_mtime_ns(const struct stat *st) {
    if (st->st_mtime < 0) return 0;
    if (st->st_mtime >= INT64_MAX / 1000000000) return INT64_MAX;
#ifdef __APPLE__
    return (int64_t)st->st_mtimespec.tv_sec * 1000000000 + st->st_mtimespec.tv_nsec;
#else
    return (int64_t)st->st_mtim.tv_sec * 1000000000 + st->st_mtim.tv_nsec;
#endif
}
#endif

/* Take size, type and modification time from a single non-following stat. */
static bool cache_info(const char *path, CacheInfo *info) {
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data) || (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    info->dir = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    info->size = ((int64_t)data.nFileSizeHigh << 32) | data.nFileSizeLow;
    info->mtime = filetime_ns(data.ftLastWriteTime);
#else
    struct stat st;
    if (lstat(path, &st) || (!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode))) return false;
    info->dir = S_ISDIR(st.st_mode);
    info->size = st.st_size;
    info->mtime = stat_mtime_ns(&st);
#endif
    return true;
}

/* An entry in use is not old: pruning takes the oldest first. To the hour is close enough, and a warm build writes nothing. */
#define SECOND_NS 1000000000LL
void clack_cas_used(const char *path) {
    if (!path || !*path) return;
    char root[PATH_CAP];
    clack_cas_root(root, sizeof(root));
    size_t rlen = strlen(root);
    if (!rlen) return;
    while (rlen > 1 && is_sep(root[rlen - 1])) --rlen;
    root[rlen] = 0;
    const char *rel = NULL;
    if (rlen == 1 && is_sep(root[0])) {
        if (is_sep(path[0])) rel = path + 1;
    } else if (!strncmp(path, root, rlen) && is_sep(path[rlen])) {
        rel = path + rlen + 1;
    }
    if (!rel) return;
    while (is_sep(*rel)) ++rel;
    if (!*rel) return;
#ifdef _WIN32
    if (!plain_file(root, true)) return;
    char cur[PATH_CAP];
    if (!fit(cur, sizeof(cur), root)) return;
    for (;;) {
        const char *sep = rel;
        while (*sep && !is_sep(*sep)) ++sep;
        size_t clen = (size_t)(sep - rel);
        if (!clen || clen >= 256 || (clen == 1 && rel[0] == '.') || (clen == 2 && rel[0] == '.' && rel[1] == '.')) return;
        if (!*sep) break;
        char comp[256];
        memcpy(comp, rel, clen);
        comp[clen] = 0;
        if (!join(cur, sizeof(cur), cur, comp) || !plain_file(cur, true)) return;
        rel = sep + 1;
    }
    HANDLE f = CreateFileA(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    BY_HANDLE_FILE_INFORMATION meta;
    if (GetFileInformationByHandle(f, &meta) &&
        !(meta.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) &&
        meta.nNumberOfLinks == 1 &&
        filetime_ns(meta.ftLastWriteTime) <= clack_now_ns() - 300 * SECOND_NS) {
        FILETIME t;
        GetSystemTimeAsFileTime(&t);
        SetFileTime(f, NULL, NULL, &t);
    }
    CloseHandle(f);
#else
    int dirfd = open(root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dirfd < 0) return;
    for (;;) {
        const char *slash = strchr(rel, '/');
        if (!slash) break;
        size_t clen = (size_t)(slash - rel);
        if (!clen || clen >= 256 || (clen == 1 && rel[0] == '.') || (clen == 2 && rel[0] == '.' && rel[1] == '.')) {
            close(dirfd);
            return;
        }
        char comp[256];
        memcpy(comp, rel, clen);
        comp[clen] = 0;
        int next = openat(dirfd, comp, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        close(dirfd);
        if (next < 0) return;
        dirfd = next;
        rel = slash + 1;
    }
    if (!*rel || !strcmp(rel, ".") || !strcmp(rel, "..")) { close(dirfd); return; }
    struct stat st;
    if (!fstatat(dirfd, rel, &st, AT_SYMLINK_NOFOLLOW) && S_ISREG(st.st_mode) && st.st_nlink == 1 &&
        stat_mtime_ns(&st) <= clack_now_ns() - 300 * SECOND_NS) {
        utimensat(dirfd, rel, NULL, AT_SYMLINK_NOFOLLOW);
    }
    close(dirfd);
#endif
}

typedef enum {
    ENTRY_FILE = 0,
    ENTRY_RUNTIME,
    ENTRY_TREE,
} EntryKind;

typedef struct {
    char *path;
    const char *rt_stem;
    EntryKind kind;
    int64_t size, mtime;
} CasEntry;

typedef struct {
    CasStats stats;
    bool clear;             /* unbounded GC removes entries as it goes */
    int64_t cutoff;         /* otherwise collect only candidates at least this old */
    CasEntry *items;
    size_t count, cap;
} CacheWalk;
static void walk_dir(CacheWalk *w, const char *dir, Folder in);

/* What the last answers of a registry were, and the files of a package for the C compiler: all in it is Clack's. */
static bool ours(const char *name) {
    return (!strncmp(name, "registry-", 9) && strspn(name + 9, "0123456789abcdef") == 16 && !name[25]) || (!strncmp(name, "files-", 6) && is_hex64(name + 6));
}
static bool run_artifact(const char *name) {
    if (strncmp(name, "clack_run_", 10)) return false;
    const char *id = name + 10;
    size_t n = strspn(id, "0123456789");
    if (!n) return false;
    /* Older run names used only a timestamp. */
    if (id[n] == '_') {
        id += n + 1;
        n = strspn(id, "0123456789");
    }
    id += n; id += !strncmp(id, ".exe", 4) ? 4 : 0;
    return n && (!*id || !strcmp(id, ".plan") || !strcmp(id, ".plan.done"));
}

/* `clack_run_<process>_<time>`: a program that `clack run` has built and is about to start, or has started. */
static bool run_in_use(const char *name) {
    char *end;
    long pid = strtol(name + 10, &end, 10);
    if (*end != '_' || pid <= 0) return false;
#ifdef _WIN32
    HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pid);
    if (!p) return false;
    bool runs = WaitForSingleObject(p, 0) == WAIT_TIMEOUT;
    CloseHandle(p);
    return runs;
#else
    return !kill((pid_t)pid, 0) || errno != ESRCH;
#endif
}

/* A runtime archive and its headers are one entry. A recent write to
 * any part protects the entire directory. Never remove unknown files. */
static bool runtime_entry(const char *dir, const char *stem, CacheInfo *info, bool clear, int64_t *freed) {
    char path[PATH_CAP], archive[64], object[64];
    snprintf(archive, sizeof(archive), "libclack_%s.a", stem);
    snprintf(object, sizeof(object), "clack_%s.o", stem);
    const char *files[] = {archive, RT_PCH, RT_HEADER, object};
    info->size = 0;
    if (freed) *freed = 0;
    bool has_file = false, ok = true;
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i) {
        if (!join(path, sizeof(path), dir, files[i])) return false;
        CacheInfo part;
        if (!cache_info(path, &part) || part.dir) continue;
        info->size += part.size;
        if (!has_file || part.mtime > info->mtime) { info->mtime = part.mtime; has_file = true; }
        if (clear) {
            if (remove(path)) ok = false;
            else if (freed) *freed += part.size;
        }
    }
    if (!clear) return true;
    return !rmdir(dir) && ok;
}

/* An atomic directory tree (wasm-<sha> runtime or dead .clack-<pid>-* scratch).
 * Never follows symlinks and never touches protected metadata files: if any
 * entry inside the tree is a symlink, protected, or unreadable, refuse to
 * evict the tree atomically rather than partially deleting it. */
static bool tree_entry_walk(const char *dir, CacheInfo *info, bool clear, bool *has_file) {
    char *path = malloc(PATH_CAP);
    if (!path) return false;
    bool ok = true;
#ifdef _WIN32
    WIN32_FIND_DATAA entry;
    HANDLE d = join(path, PATH_CAP, dir, "*") ? FindFirstFileA(path, &entry) : INVALID_HANDLE_VALUE;
    if (d == INVALID_HANDLE_VALUE) { free(path); return false; }
    do {
        const char *name = entry.cFileName;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        if (protected_name(name) || !join(path, PATH_CAP, dir, name)) { ok = false; if (!clear) break; continue; }
        CacheInfo part;
        if (!cache_info(path, &part)) { ok = false; if (!clear) break; continue; }
        if (part.dir) {
            if (!tree_entry_walk(path, info, clear, has_file)) { ok = false; if (!clear) break; }
        } else {
            if (!*has_file || part.mtime > info->mtime) { info->mtime = part.mtime; *has_file = true; }
            if (clear) {
                SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
                if (remove(path)) ok = false;
                else info->size += part.size;
            } else {
                info->size += part.size;
            }
        }
    } while (FindNextFileA(d, &entry));
    FindClose(d);
#else
    DIR *d = opendir(dir);
    if (!d) { free(path); return false; }
    for (struct dirent *e; (e = readdir(d)) != NULL; ) {
        const char *name = e->d_name;
        if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
        if (protected_name(name) || !join(path, PATH_CAP, dir, name)) { ok = false; if (!clear) break; continue; }
        CacheInfo part;
        if (!cache_info(path, &part)) { ok = false; if (!clear) break; continue; }
        if (part.dir) {
            if (!tree_entry_walk(path, info, clear, has_file)) { ok = false; if (!clear) break; }
        } else {
            if (!*has_file || part.mtime > info->mtime) { info->mtime = part.mtime; *has_file = true; }
            if (clear) {
                if (remove(path)) ok = false;
                else info->size += part.size;
            } else {
                info->size += part.size;
            }
        }
    }
    closedir(d);
#endif
    free(path);
    if (clear && rmdir(dir)) ok = false;
    return ok;
}

static bool tree_entry(const char *dir, CacheInfo *info, bool clear, int64_t *freed) {
    if (freed) *freed = 0;
    info->size = 0;
    bool has_file = false;
    if (!tree_entry_walk(dir, info, false, &has_file)) return false;
    if (!clear) return true;
    CacheInfo cleared = {.mtime = info->mtime};
    has_file = false;
    bool ok = tree_entry_walk(dir, &cleared, true, &has_file);
    if (freed) *freed = cleared.size;
    return ok;
}

static bool cache_file(Folder in, const char *name) {
    switch (in) {
    case ALL_OURS: return true;
    case RUNS: return run_artifact(name);
    case CHECK: case PACKAGES: return is_hex64(name);
    case EVAL: return !strncmp(name, "e-", 2) && strspn(name + 2, "0123456789abcdef") == 64 && !strcmp(name + 66, ".clack");
    case LSP: return !strncmp(name, "library-", 8) && strlen(name) > 11 && !strcmp(name + strlen(name) - 3, ".cl");
    case ENTRIES:
        return (!strncmp(name, "bin-", 4) || !strncmp(name, "sym-", 4) || !strncmp(name, "src-", 4) ||
                !strncmp(name, "sum-", 4) || !strncmp(name, "tst-", 4) || !strncmp(name, "tsl-", 4) || !strncmp(name, "obj-", 4) || !strncmp(name, "hst-", 4)) && is_hex64(name + 4);
    }
    return false;
}

static void visit_entry(CacheWalk *w, const char *path, const char *name, Folder in) {
    CacheInfo info;
    if (protected_name(name) || !cache_info(path, &info)) return;
    const char *stem = NULL;
    EntryKind kind = ENTRY_FILE;
    bool active = false;
    if (info.dir) {
        if (left_behind(name)) {
            kind = ENTRY_TREE;
            if (!tree_entry(path, &info, w->clear, NULL)) return;
        } else if (in == ENTRIES && (stem = runtime_dir_stem(name))) {
            kind = ENTRY_RUNTIME;
            if (!runtime_entry(path, stem, &info, w->clear, NULL)) return;
        } else if (in == ENTRIES && !strncmp(name, "wasm-", 5) && is_hex64(name + 5)) {
            kind = ENTRY_TREE;
            if (!tree_entry(path, &info, w->clear, NULL)) return;
        } else {
            Folder sub;
            if (in == ALL_OURS || (in == PACKAGES && ours(name)) || (in == LSP && !strcmp(name, "packages"))) sub = ALL_OURS;
            else if (in == RUNS) sub = RUNS;
            else if (in != ENTRIES) return;
            else if (!strcmp(name, "runs")) sub = RUNS;
            else if (!strcmp(name, "packages")) sub = PACKAGES;
            else if (!strcmp(name, "eval")) sub = EVAL;
            else if (!strcmp(name, "check")) sub = CHECK;
            else if (!strcmp(name, "lsp")) sub = LSP;
            else return;
            walk_dir(w, path, sub);
            if (w->clear) rmdir(path);
            return;
        }
    } else {
        if (!cache_file(in, name)) return;
        active = in == RUNS && (w->clear || w->cutoff) && run_in_use(name);
        if (w->clear && (active || remove(path))) return;
    }
    ++w->stats.entry_count;
    w->stats.total_bytes += info.size;
    if (!w->cutoff || active || info.mtime > w->cutoff) return;
    if (w->count == w->cap) {
        size_t cap = w->cap ? w->cap * 2 : 128;
        CasEntry *items = realloc(w->items, cap * sizeof(*items));
        if (!items) return;
        w->items = items;
        w->cap = cap;
    }
    char *copy = malloc(strlen(path) + 1);
    if (copy) w->items[w->count++] = (CasEntry){strcpy(copy, path), stem, kind, info.size, info.mtime};
}

static void walk_dir(CacheWalk *w, const char *dir, Folder in) {
    char *path = malloc(PATH_CAP);
    if (!path) return;
#ifdef _WIN32
    WIN32_FIND_DATAA entry;
    if (join(path, PATH_CAP, dir, "*")) {
        HANDLE d = FindFirstFileA(path, &entry);
        if (d != INVALID_HANDLE_VALUE) {
            do {
                const char *name = entry.cFileName;
                if (strcmp(name, ".") && strcmp(name, "..") && join(path, PATH_CAP, dir, name))
                    visit_entry(w, path, name, in);
            } while (FindNextFileA(d, &entry));
            FindClose(d);
        }
    }
#else
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            const char *name = ent->d_name;
            if (strcmp(name, ".") && strcmp(name, "..") && join(path, PATH_CAP, dir, name))
                visit_entry(w, path, name, in);
        }
        closedir(d);
    }
#endif
    free(path);
}

static int cmp_entry_mtime(const void *a, const void *b) {
    const CasEntry *ea = a, *eb = b;
    if (ea->mtime < eb->mtime) return -1;
    if (ea->mtime > eb->mtime) return 1;
    return strcmp(ea->path, eb->path);
}

/* The automatic scan does not hold the build locks. Recheck a candidate
 * under the locks before unlinking it: a build could have replaced it. */
static bool evict(const CasEntry *e, int64_t *freed) {
    *freed = 0;
    CacheInfo info;
    bool is_dir = e->kind != ENTRY_FILE;
    if (!cache_info(e->path, &info) || info.dir != is_dir) return false;
    if (e->kind == ENTRY_RUNTIME && !runtime_entry(e->path, e->rt_stem, &info, false, NULL)) return false;
    if (e->kind == ENTRY_TREE && !tree_entry(e->path, &info, false, NULL)) return false;
    if (info.mtime != e->mtime || info.size != e->size) return false;
    if (e->kind == ENTRY_RUNTIME) return runtime_entry(e->path, e->rt_stem, &info, true, freed);
    if (e->kind == ENTRY_TREE) return tree_entry(e->path, &info, true, freed);
    if (remove(e->path)) return false;
    *freed = e->size;
    return true;
}

static void prune_empty_parents(const char *root, const char *path) {
    char dir[PATH_CAP];
    size_t root_len = strlen(root);
    while (root_len > 1 && is_sep(root[root_len - 1])) --root_len;
    if (!fit(dir, sizeof(dir), path)) return;
    for (;;) {
        char *slash = NULL;
        for (char *p = dir; *p; ++p) if (is_sep(*p)) slash = p;
        if (!slash) break;
        *slash = 0;
        size_t len = (size_t)(slash - dir);
        if (len <= root_len) break;
        if (strncmp(dir, root, root_len) || !is_sep(dir[root_len])) break;
        if (rmdir(dir)) break;
    }
}

static bool gc_locks(const char *root, bool wait, Lock *all, Lock *lock) {
    if (!lock_file(root, USE_LOCK, LOCK_TRY_ALONE, all)) {
        if (!wait) return false;
        fprintf(stderr, "clack: waiting for the builds that use this cache\n");
        if (!lock_file(root, USE_LOCK, LOCK_ALONE, all)) return false;
    }
    if (lock_file(root, ".clack.lock", wait ? LOCK_ALONE : LOCK_TRY_ALONE, lock)) return true;
    cas_unlock(*all);
    return false;
}

static int prune_entries(const char *root, int64_t limit, int64_t age, bool automatic, bool *contended) {
    int64_t now = clack_now_ns();
    if (now <= 0) return 0;
    CacheWalk w = {.cutoff = now - (automatic ? 600 : 60) * SECOND_NS};
    walk_dir(&w, root, ENTRIES);
    int removed = 0;
    if (w.count && (age >= 0 || (limit >= 0 && w.stats.total_bytes > limit))) {
        /* Leave headroom so a build at the limit doesn't trigger eviction every time. */
        if (automatic) limit -= limit / 4 + (limit % 4 != 0);
        qsort(w.items, w.count, sizeof(*w.items), cmp_entry_mtime);
        /* Never hold the build locks over a scan or a whole auto-GC. Yield
         * between small batches and stop if a builder needs the cache. */
        size_t i = 0;
        bool done = false;
        while (!done && i < w.count) {
            if (age < 0 && limit >= 0 && w.stats.total_bytes <= limit) break;
            Lock all, lock;
            if (automatic && !gc_locks(root, false, &all, &lock)) {
                if (contended) *contended = true;
                break;
            }
            for (int batch = 0; i < w.count && batch < 32; ++batch, ++i) {
                CasEntry *e = &w.items[i];
                bool too_old = age >= 0 && (now - e->mtime) / SECOND_NS >= age;
                if (!too_old && (limit < 0 || w.stats.total_bytes <= limit)) { done = true; break; }
                int64_t freed = 0;
                if (evict(e, &freed)) {
                    ++removed;
                    w.stats.total_bytes -= freed;
                    prune_empty_parents(root, e->path);
                } else if (freed > 0) {
                    w.stats.total_bytes -= freed;
                }
                if (w.stats.total_bytes < 0) w.stats.total_bytes = 0;
            }
            if (automatic) { cas_unlock(lock); cas_unlock(all); }
        }
    }
    for (size_t i = 0; i < w.count; ++i) free(w.items[i].path);
    free(w.items);
    return removed;
}

CasStats clack_cas_stats(void) {
    CacheWalk w = {0};
    clack_cas_root(w.stats.root_dir, sizeof(w.stats.root_dir));
    if (*w.stats.root_dir) walk_dir(&w, w.stats.root_dir, ENTRIES);
    return w.stats;
}

int clack_cas_gc(const char *max_size, const char *older_than) {
    int64_t limit = -1, age = -1;
    if (max_size && !parse_limit(max_size, true, &limit)) {
        fprintf(stderr, "clack: invalid --max-size (expected bytes or K/M/G, e.g. 512M): %s\n", max_size);
        return -1;
    }
    if (older_than && !parse_limit(older_than, false, &age)) {
        fprintf(stderr, "clack: invalid --older-than (expected 7d, 24h, 30m or 3600s): %s\n", older_than);
        return -1;
    }
    char root[PATH_CAP];
    clack_cas_root(root, sizeof(root));
    if (!*root || !clack_is_dir(root)) return 0;
    Lock all, lock;
    if (!gc_locks(root, true, &all, &lock)) return -1;
    int removed;
    if (max_size || older_than) removed = prune_entries(root, limit, age, false, NULL);
    else {
        CacheWalk w = {.clear = true};
        walk_dir(&w, root, ENTRIES);
        removed = w.stats.entry_count;
    }
    cas_unlock(lock);
    cas_unlock(all);
    return removed;
}

#define DEFAULT_CACHE_MAX_BYTES (1024LL * 1024 * 1024)
#define PRUNE_INTERVAL (15 * 60 * SECOND_NS)

/* A warm cache needs only a stat. The winner updates the stamp in place
 * before scanning, never replacing the inode on which other pruners lock. */
static void maybe_prune(void) {
    int64_t cap = DEFAULT_CACHE_MAX_BYTES;
    const char *env = getenv("CLACK_CACHE_MAX_BYTES");
    if (env && *env && parse_limit(env, true, &cap) && !cap) return;
    char root[PATH_CAP], stamp[PATH_CAP];
    clack_cas_root(root, sizeof(root));
    if (!*root || !join(stamp, sizeof(stamp), root, PRUNE_STAMP)) return;
    int64_t now = clack_now_ns();
    CacheInfo info;
    if (now <= 0 || (cache_info(stamp, &info) && (info.dir || (info.size > 0 && info.mtime > now - PRUNE_INTERVAL)))) return;
#ifdef _WIN32
    HANDLE fd = CreateFileA(stamp, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            NULL, OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (fd == INVALID_HANDLE_VALUE) return;
    OVERLAPPED ov = {0};
    BY_HANDLE_FILE_INFORMATION meta;
    if (!LockFileEx(fd, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &ov) ||
        !GetFileInformationByHandle(fd, &meta) || (meta.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || meta.nNumberOfLinks != 1) {
        CloseHandle(fd); return;
    }
#else
    int fd = open(stamp, O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
    if (fd < 0) return;
    struct stat st;
    if (flock(fd, LOCK_EX | LOCK_NB) || fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_nlink != 1) {
        close(fd); return;
    }
#endif
    if (cache_info(stamp, &info) && (!info.size || info.mtime <= now - PRUNE_INTERVAL)) {
        bool contended = false;
        prune_entries(root, cap, -1, true, &contended);
        if (!contended) {
#ifdef _WIN32
            DWORD written;
            (void)WriteFile(fd, "1", 1, &written, NULL);
#else
            ssize_t written = write(fd, "1", 1);
            (void)written;
#endif
        }
    }
    cas_unlock(fd);
}
