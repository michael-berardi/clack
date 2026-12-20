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

int clack_spawn(const char *const *args, StrBuf *capture, bool merge_err, bool verbose) {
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
        si.hStdError = merge_err ? wr : GetStdHandle(STD_ERROR_HANDLE);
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
            if (dup2(fd[1], STDOUT_FILENO) < 0 || (merge_err && dup2(fd[1], STDERR_FILENO) < 0)) _exit(127);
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
            if (linking && strstr(target, "linux")) args[n++] = "-Wl,--gc-sections";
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

static bool valid_key(const char *key) {
    return key && strlen(key) == 64 && strspn(key, "0123456789abcdef") == 64;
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
    if (!valid_key(key) || !*root || (create && !clack_mkdir_p(root))) return false;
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

#define RT_ARCHIVE "libclack_rt.a"

/* Compile exactly the bytes hashed, including the header. Publish both as one
 * directory. Generated code includes that same header, never a fresh read. */
static bool compile_runtime(const char *root, const char *dest, const char *cc,
                            const char *version, const char *target, int opt,
                            const char *src, size_t slen, const char *hdr, size_t hlen) {
    char tmp[PATH_CAP], c[PATH_CAP], h[PATH_CAP], obj[PATH_CAP], lib[PATH_CAP];
    char objarg[PATH_CAP + 8], libarg[PATH_CAP + 8];
    const char *args[24];
    int n = clack_cc_args(args, cc, version, target, opt, false);
    if (n < 0 || !clack_private_dir(root, tmp, sizeof(tmp))) return false;
    bool ok = false;
    if (!join(c, sizeof(c), tmp, "clack_rt.c") || !join(h, sizeof(h), tmp, "clack_rt.h") ||
        !join(obj, sizeof(obj), tmp, "clack_rt.o") || !join(lib, sizeof(lib), tmp, RT_ARCHIVE)) {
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
    remove(obj);
    if (ok && clack_publish(tmp, dest)) return true;
    remove(h);
    remove(lib);
    rmdir(tmp);
    return false;
}

bool clack_runtime_at_root(const char *root, const char *rt_dir, const char *cc,
                           const char *target, int opt_level, char *out_lib_path,
                           size_t out_cap, char *out_cc_ver, size_t cc_ver_cap) {
    char c[PATH_CAP], h[PATH_CAP], dest[PATH_CAP], key[65], name[72];
    if (!*root || !find_runtime(rt_dir, c, h)) {
        fprintf(stderr, "clack: missing cache root or runtime/clack_rt.{c,h}; check CLACK_CACHE_DIR and CLACK_ROOT_DIR\n");
        return false;
    }
    char version[4096];
    if (!clack_cc_version(cc, version, sizeof(version))) return false;
    if (out_cc_ver && cc_ver_cap) snprintf(out_cc_ver, cc_ver_cap, "%s", version);
    size_t slen = 0, hlen = 0;
    char *src = clack_read_file_all(c, &slen), *hdr = clack_read_file_all(h, &hlen);
    bool ok = false;
    if (!src || !hdr) goto done;
    char sha[65];
    StrBuf b;
    sb_init(&b);
    sb_printf(&b, "clack-rt-v2:%d:", opt_level);
    key_field(&b, CLACK_VERSION);
    clack_sha256_hex_buf((uint8_t *)src, slen, sha);
    key_field(&b, sha);
    clack_sha256_hex_buf((uint8_t *)hdr, hlen, sha); /* retained for the hit check below */
    key_field(&b, sha);
    key_field(&b, target);
    key_field(&b, cc);
    key_field(&b, version);
    clack_sha256_hex_buf((uint8_t *)b.data, b.len, key);
    sb_free(&b);
    snprintf(name, sizeof(name), "rt-%s", key);
    if (!join(dest, sizeof(dest), root, name) || !join(out_lib_path, out_cap, dest, RT_ARCHIVE) ||
        !join(h, sizeof(h), dest, "clack_rt.h") || !clack_mkdir_p(root)) goto done;
    Lock lock;
    if (!cas_lock(root, &lock)) goto done;
    if (plain_file(dest, true)) {
        char cached_sha[65];
        ok = plain_file(out_lib_path, false) && clack_file_size_bytes(out_lib_path) > 0 &&
             plain_file(h, false) && clack_sha256_file_hex(h, cached_sha) && !strcmp(cached_sha, sha);
        if (!ok) {
            /* Recover an interrupted GC without removing unrelated files. */
            if (plain_file(h, false)) remove(h);
            if (plain_file(out_lib_path, false)) remove(out_lib_path);
            rmdir(dest);
        }
    }
    if (!ok) ok = compile_runtime(root, dest, cc, version, target, opt_level, src, slen, hdr, hlen);
    cas_unlock(lock);
done:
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
        bool runtime = !strncmp(name, "rt-", 3) && valid_key(name + 3);
        bool run_dir = !strcmp(name, "runs");
        walk_dir(stats, path, runs || run_dir, gc);
        if (!runtime) {
            if (gc && run_dir) rmdir(path);
            return;
        }
        const char *files[] = {RT_ARCHIVE, "clack_rt.h"};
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
        bool keyed = (!strncmp(name, "bin-", 4) || !strncmp(name, "sym-", 4)) && valid_key(name + 4);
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
