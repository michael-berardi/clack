/* Clack Stage 0: host tools and content-addressed artifacts. */
#ifndef _WIN32
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#endif
#include "clack.h"
#include <errno.h>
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
#include <fcntl.h>
#include <dirent.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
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
    if (CreateProcessA(NULL, cmd.data, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        if (capture) {
            DWORD n;
            CloseHandle(wr); wr = NULL;
            while (ReadFile(rd, buf, sizeof(buf), &n, NULL) && n) sb_push_len(capture, buf, n);
        }
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &status);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
done:
    if (rd) CloseHandle(rd);
    if (wr) CloseHandle(wr);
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

/* Shared by the runtime build and the driver, so both use the same ABI. */
int clack_cc_args(const char **args, const char *cc, const char *version,
                  const char *target, int opt, bool linking) {
    int n = 0;
    args[n++] = cc;
    if (clack_is_msvc(cc)) {
        args[n++] = "/nologo";
        args[n++] = "/std:c11";
        args[n++] = opt ? "/O2" : "/Od";
        args[n++] = "/utf-8";
        if (!strstr(target, "windows") ||
            (strstr(version, "x64") && !strstr(target, "x86_64")) ||
            (strstr(version, "ARM64") && strstr(target, "x86_64"))) return -1;
    } else {
        args[n++] = "-std=c11";
        args[n++] = opt >= 2 ? "-O3" : opt ? "-O1" : "-O0";
        if (opt >= 2) {
            args[n++] = "-ffunction-sections";
            args[n++] = "-fdata-sections";
            if (linking && strstr(target, "darwin")) args[n++] = "-Wl,-dead_strip";
            if (linking && strstr(target, "linux")) {
                args[n++] = "-Wl,--gc-sections";
                args[n++] = "-Wl,-z,relro";
                args[n++] = "-Wl,-z,now";
            }
        }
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
    if (!is_hex64(key) || !*root || (create && !clack_mkdir_p(root))) return false;
    snprintf(name, sizeof(name), "bin-%s", key);
    return join(out, cap, root, name);
}

bool clack_cas_lookup_bin(const char *key, char *out_bin_path, size_t cap) {
    return bin_path(key, out_bin_path, cap, false) && plain_file(out_bin_path, false) &&
           clack_file_size_bytes(out_bin_path) > 0;
}

bool clack_cas_store_bin(const char *key, const char *src_bin_path,
                         char *out_bin_path, size_t cap) {
    return bin_path(key, out_bin_path, cap, true) && clack_file_size_bytes(src_bin_path) > 0 &&
           clack_install_artifact(src_bin_path, out_bin_path, true);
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

/* OS locks are automatically released even if a compiler process is killed.
 * Leave the lock inode alone during GC, including when another builder waits. */
#ifdef _WIN32
typedef HANDLE Lock;
#else
typedef int Lock;
#endif
static bool cas_lock(const char *root, Lock *lock) {
    char path[PATH_CAP];
    if (!join(path, sizeof(path), root, ".clack.lock")) return false;
#ifdef _WIN32
    OVERLAPPED pos = {0};
    *lock = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (*lock == INVALID_HANDLE_VALUE) return false;
    if (LockFileEx(*lock, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &pos)) return true;
    CloseHandle(*lock);
#else
    struct flock fl = {0};
    fl.l_type = F_WRLCK;
    fl.l_whence = SEEK_SET;
    *lock = open(path, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (*lock < 0) return false;
    do {
        if (!fcntl(*lock, F_SETLKW, &fl)) return true;
    } while (errno == EINTR);
    close(*lock);
#endif
    return false;
}

static void cas_unlock(Lock lock) {
#ifdef _WIN32
    CloseHandle(lock);
#else
    close(lock);
#endif
}

#define RT_HEADER "clack_rt.h"
#define RT_PCH RT_HEADER ".pch"

/* Optional runtime modules, in link order: a module may only depend on the
 * modules after it and on the core archive. */
static const char *const rt_mods[CLACK_RT_MOD_COUNT] = {"http", "net", "thread", "ml"};

const char *clack_runtime_mod_name(int index) {
    return index >= 0 && index < CLACK_RT_MOD_COUNT ? rt_mods[index] : NULL;
}

/* Every symbol a module exports carries one of these prefixes, so a textual
 * scan of the C that is about to be compiled can only over-approximate. */
unsigned clack_runtime_mods_used(const char *c_text) {
    static const struct { const char *needle; unsigned mod; } uses[] = {
        {"clack_http_", CLACK_RT_MOD_HTTP}, {"clack_net_", CLACK_RT_MOD_NET},
        {"clack_thread_", CLACK_RT_MOD_THREAD}, {"clack_mutex_", CLACK_RT_MOD_THREAD},
        {"clack_chan_", CLACK_RT_MOD_THREAD}, {"clack_atomic_", CLACK_RT_MOD_THREAD},
        {"clack_proc_run_batch", CLACK_RT_MOD_THREAD},
        {"clack_ml_", CLACK_RT_MOD_ML}, {"clack_float_", CLACK_RT_MOD_ML},
        {"clack_fs_mmap_", CLACK_RT_MOD_ML}, {"clack_ipc_shm_", CLACK_RT_MOD_ML}
    };
    unsigned mods = 0;
    if (!c_text) return 0;
    for (size_t i = 0; i < sizeof(uses) / sizeof(uses[0]); ++i)
        if (!(mods & uses[i].mod) && strstr(c_text, uses[i].needle)) mods |= uses[i].mod;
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
    bool msvc = clack_is_msvc(cc);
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
    if (clack_spawn(args, NULL, false, false)) goto cleanup;
    const char *ar = getenv("AR");
    n = 0;
    args[n++] = ar && *ar ? ar : (msvc ? "lib" : "ar");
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
    char dest[PATH_CAP], h[PATH_CAP], obj[PATH_CAP], pch[PATH_CAP], leaf[2][64];
    bool core = !strcmp(stem, "rt"), ok = false;
    snprintf(leaf[0], sizeof(leaf[0]), "libclack_%s.a", stem);
    snprintf(leaf[1], sizeof(leaf[1]), "clack_%s.o", stem);
    if (!join(dest, sizeof(dest), root, name) || !join(out_lib_path, out_cap, dest, leaf[0]) ||
        !join(h, sizeof(h), dest, RT_HEADER) || !join(obj, sizeof(obj), dest, leaf[1]) ||
        !join(pch, sizeof(pch), dest, RT_PCH) || !clack_mkdir_p(root)) return false;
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
            if (plain_file(pch, false)) remove(pch);
            if (plain_file(obj, false)) remove(obj);
            if (plain_file(out_lib_path, false)) remove(out_lib_path);
            rmdir(dest);
        }
    }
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
    key_field(b, target);
    key_field(b, cc);
    key_field(b, version);
    clack_cc_env_key(b);
    clack_sha256_hex_buf((const uint8_t *)b->data, b->len, key);
    sb_free(b);
}

/* out_cc_ver is in/out: a non-empty value is the caller's already probed
 * `cc --version` text for this same cc and is reused instead of re-spawning. */
bool clack_runtime_at_root(const char *root, const char *rt_dir, const char *cc,
                           const char *target, int opt_level, char *out_lib_path,
                           size_t out_cap, char *out_cc_ver, size_t cc_ver_cap) {
    char c[PATH_CAP], h[PATH_CAP], key[65], sha[65], name[72];
    if (!*root || !find_runtime(rt_dir, c, h)) {
        fprintf(stderr, "clack: missing cache root or runtime/clack_rt.{c,h}; check CLACK_CACHE_DIR and CLACK_ROOT_DIR\n");
        return false;
    }
    char version[4096];
    if (out_cc_ver && cc_ver_cap && *out_cc_ver) {
        if (!fit(version, sizeof(version), out_cc_ver)) return false;
    } else {
        if (!clack_cc_version(cc, version, sizeof(version))) return false;
        if (out_cc_ver && cc_ver_cap) snprintf(out_cc_ver, cc_ver_cap, "%s", version);
    }
    size_t slen = 0, hlen = 0;
    char *src = clack_read_file_all(c, &slen), *hdr = clack_read_file_all(h, &hlen);
    bool ok = false;
    if (src && hdr) {
        StrBuf b;
        sb_init(&b);
        runtime_key(&b, "clack-rt-v3", opt_level, src, slen, hdr, hlen, target, cc, version, sha, key);
        snprintf(name, sizeof(name), "rt-%s", key);
        ok = publish_runtime(root, name, "rt", cc, version, target, opt_level, src, slen, hdr, hlen,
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
    char c[PATH_CAP], h[PATH_CAP], dir[PATH_CAP], key[65], sha[65], leaf[64], stem[32], name[112];
    const char *mod = clack_runtime_mod_name(mod_index);
    if (out_deps) *out_deps = 0;
    if (!mod || !*root || !core_lib_path || !cc_ver || !*cc_ver || !find_runtime(NULL, c, h)) return false;
    clack_dirname(c, dir, sizeof(dir));
    snprintf(leaf, sizeof(leaf), "clack_%s.c", mod);
    if (!join(c, sizeof(c), dir, leaf)) return false;
    clack_dirname(core_lib_path, dir, sizeof(dir));
    if (!join(h, sizeof(h), dir, RT_HEADER)) return false;
    if (!clack_file_exists(c)) {
        fprintf(stderr, "clack: missing runtime module source %s (required by std::%s)\n", c, mod);
        return false;
    }
    size_t slen = 0, hlen = 0;
    char *src = clack_read_file_all(c, &slen), *hdr = clack_read_file_all(h, &hlen);
    bool ok = false;
    if (src && hdr) {
        StrBuf b;
        sb_init(&b);
        key_field(&b, mod);
        runtime_key(&b, "clack-rtmod-v2", opt_level, src, slen, hdr, hlen, target, cc, cc_ver, sha, key);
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

/* A precompiled form of the published core header, so an edit rebuild does
 * not re-parse libc for every program. It is a pure accelerator: clang itself
 * rejects a PCH whose inputs (including system headers) or options changed,
 * and the driver then compiles without it. The PCH has to be produced from
 * the header's final path, so it is added beside the archive after publish;
 * an empty file records that this toolchain cannot use one. */
bool clack_runtime_pch(const char *core_lib_path, const char *cc, const char *cc_ver,
                       const char *target, int opt_level, char *out_pch_path, size_t out_cap) {
    char dir[PATH_CAP], root[PATH_CAP], h[PATH_CAP], tmp[PATH_CAP], out[PATH_CAP];
    const char *args[24];
    if (!core_lib_path || !cc_ver || clack_is_msvc(cc) || !strstr(cc_ver, "clang")) return false;
    clack_dirname(core_lib_path, dir, sizeof(dir));
    clack_dirname(dir, root, sizeof(root));
    if (!join(out_pch_path, out_cap, dir, RT_PCH) || !join(h, sizeof(h), dir, RT_HEADER)) return false;
    if (plain_file(out_pch_path, false)) return clack_file_size_bytes(out_pch_path) > 0;
    int n = clack_cc_args(args, cc, cc_ver, target, opt_level, false);
    Lock lock;
    if (n < 0 || !cas_lock(root, &lock)) return false;
    bool ok = plain_file(out_pch_path, false);
    if (!ok && plain_file(h, false) && clack_private_dir(root, tmp, sizeof(tmp))) {
        if (join(out, sizeof(out), tmp, RT_PCH)) {
            StrBuf text;
            sb_init(&text);
            args[n++] = "-x";
            args[n++] = "c-header";
            args[n++] = h;
            args[n++] = "-o";
            args[n++] = out;
            args[n] = NULL;
            if (clack_spawn(args, &text, true, false) || clack_file_size_bytes(out) <= 0) {
                remove(out);
                clack_write_file_atomic(out, "", 0);
            }
            sb_free(&text);
            ok = plain_file(dir, true) && clack_publish(out, out_pch_path);
            if (!ok) remove(out);
        }
        rmdir(tmp);
    }
    cas_unlock(lock);
    return ok && clack_file_size_bytes(out_pch_path) > 0;
}

/* Called when a compile failed with the PCH but succeeded without it. */
void clack_runtime_pch_disable(const char *pch_path) {
    char dir[PATH_CAP], root[PATH_CAP], tmp[PATH_CAP], out[PATH_CAP];
    clack_dirname(pch_path, dir, sizeof(dir));
    clack_dirname(dir, root, sizeof(root));
    Lock lock;
    if (!cas_lock(root, &lock)) return;
    if (plain_file(dir, true) && clack_private_dir(root, tmp, sizeof(tmp))) {
        if (join(out, sizeof(out), tmp, RT_PCH) && clack_write_file_atomic(out, "", 0) &&
            !clack_publish(out, pch_path)) remove(out);
        rmdir(tmp);
    }
    cas_unlock(lock);
}

/* CLACK_CACHE_DIR can point at a directory containing unrelated files. Walk
 * subdirectories without following links, but remove only Clack artifacts. */
static void walk_dir(CasStats *stats, const char *dir, bool runs, bool gc);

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
    return n && (!id[n] || !strcmp(id + n, ".exe"));
}

static void visit_entry(CasStats *stats, char *path, const char *name, bool runs, bool gc) {
    int64_t size;
    if (plain_file(path, true)) {
        const char *stem = runtime_dir_stem(name);
        bool runtime = stem != NULL;
        bool run_dir = !strcmp(name, "runs");
        walk_dir(stats, path, runs || run_dir, gc);
        if (!runtime) {
            if (gc && run_dir) rmdir(path);
            return;
        }
        char archive[64], object[64];
        snprintf(archive, sizeof(archive), "libclack_%s.a", stem);
        snprintf(object, sizeof(object), "clack_%s.o", stem);
        const char *files[] = {archive, RT_PCH, RT_HEADER, object};
        size = 0;
        size_t len = strlen(path);
        for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i) {
            if (len + strlen(files[i]) + 2 > PATH_CAP) return;
            path[len] = '/';
            strcpy(path + len + 1, files[i]);
            if (plain_file(path, false)) {
                size += clack_file_size_bytes(path);
                if (gc && remove(path)) return;
            }
            path[len] = 0;
        }
        if (gc && rmdir(path)) return;
    } else {
        bool keyed = (!strncmp(name, "bin-", 4) || !strncmp(name, "sym-", 4)) && is_hex64(name + 4);
        if ((!keyed && !(runs && run_artifact(name))) || !plain_file(path, false)) return;
        size = clack_file_size_bytes(path);
        if (gc && remove(path)) return;
    }
    ++stats->entry_count;
    if (size > 0) stats->total_bytes += size;
}

static void walk_dir(CasStats *stats, const char *dir, bool runs, bool gc) {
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
                    visit_entry(stats, path, name, runs, gc);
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
                visit_entry(stats, path, name, runs, gc);
        }
        closedir(d);
    }
#endif
    free(path);
}

static CasStats walk_cache(bool gc) {
    CasStats stats = {0};
    clack_cas_root(stats.root_dir, sizeof(stats.root_dir));
    if (!*stats.root_dir || !clack_is_dir(stats.root_dir)) return stats;
    Lock lock;
    if (gc && !cas_lock(stats.root_dir, &lock)) { stats.entry_count = -1; return stats; }
    walk_dir(&stats, stats.root_dir, false, gc);
    if (gc) cas_unlock(lock);
    return stats;
}

CasStats clack_cas_stats(void) { return walk_cache(false); }
int clack_cas_gc(void) { return walk_cache(true).entry_count; }
