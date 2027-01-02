/* Clack Stage 0: WebAssembly. `wasm32-unknown-unknown` is a module of functions for a host, with no system under it; `wasm32-wasi` is a
 * program for WASI (preview 1). The C compiler is a clang with that backend, the C library is runtime/clack_wasm.c, and no SDK is needed. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "wasm.h"
#include <ctype.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#define rmdir _rmdir
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
enum { PATHS = 4096 };
enum { SPAWN_ERRORS, SPAWN_MERGE_ERRORS, SPAWN_DROP_ERRORS };
int clack_spawn(const char *const *, StrBuf *, int, bool);
void clack_spawn_all(const char *const *const *, int, StrBuf *, int *, bool);
bool clack_private_dir(const char *, char *, size_t);
void clack_cc_env_key(StrBuf *);
bool clack_cwd(char *, size_t);
const char *clack_runtime_file(const char *leaf, size_t *len);

static bool eq(const char *a, const char *b) { return !strcmp(a, b); }
static bool begins(const char *s, const char *with) { return !strncmp(s, with, strlen(with)); }
static const char *text(Arena *a, const char *format, const char *x, const char *y) {
    StrBuf s = {0};
    sb_printf(&s, format, x, y);
    const char *kept = arena_strdup(a, s.data);
    sb_free(&s);
    return kept;
}
bool clack_is_wasm(const char *target) { return target && begins(target, "wasm32"); }
static bool wasi(const char *target) { return strstr(target, "wasi") != NULL; }

/* ---- the C compiler and the linker ---- */
static int major_of(const char *s) {  /* "Homebrew clang version 23.1.4", "LLD 23.1.4 (compatible ..)" */
    const char *at = strstr(s, "version ");
    at = at ? at + 8 : strstr(s, "LLD ") ? strstr(s, "LLD ") + 4 : "";
    return atoi(at);
}
static bool asked(const char *tool, const char *with, const char *want, StrBuf *said) {
    const char *argv[] = {tool, with, NULL};
    said->len = 0;
    return (!strchr(tool, '/') || clack_is_file(tool)) && !clack_spawn(argv, said, SPAWN_DROP_ERRORS, false) && said->data && strstr(said->data, want);
}
const WasmTools *clack_wasm_tools(void) {
    static WasmTools t;
    static bool looked;
    static char cc[PATHS], ld[PATHS];
    static const char *const homes[] = {"/opt/homebrew/opt/llvm", "/usr/local/opt/llvm", "/home/linuxbrew/.linuxbrew/opt/llvm"};
    if (looked) return &t;
    looked = true;
    StrBuf said = {0};
    int major = 0;
    /* Who names one gets that one or none. */
    const char *own = getenv("CLACK_WASM_CC"), *usual = getenv("CC");
    for (int i = -2; i < 64 && !t.cc; ++i) {
        if (i == -2) { if (!own || !*own) continue; snprintf(cc, sizeof(cc), "%s", own); }
        else if (own && *own) break;
        else if (i == -1) { if (!usual || !*usual) continue; snprintf(cc, sizeof(cc), "%s", usual); }
        else if (i < 3) snprintf(cc, sizeof(cc), "%s/bin/clang", homes[i]);
        else if (i == 3) strcpy(cc, "clang");
        else if (i < 20) snprintf(cc, sizeof(cc), "clang-%d", 34 - i);  /* 30 down to 15 */
        else if (i < 36) snprintf(cc, sizeof(cc), "/usr/lib/llvm-%d/bin/clang", 50 - i);
        else if (i < 52) snprintf(cc, sizeof(cc), "/opt/homebrew/opt/llvm@%d/bin/clang", 66 - i);
        else break;
        if (asked(cc, "--print-targets", "wasm32", &said) && asked(cc, "--version", "clang", &said)) t.cc = cc;
    }
    if (t.cc) { t.major = major = major_of(said.data); snprintf(t.said, sizeof(t.said), "%.*s", (int)strcspn(said.data, "\r\n"), said.data); }
    own = getenv("CLACK_WASM_LD");
    char beside[PATHS] = "";
    if (t.cc && strchr(t.cc, '/')) clack_dirname(t.cc, beside, sizeof(beside));
    for (int i = -1; i < 9 && !t.ld; ++i) {
        if (i == -1) { if (!own || !*own) continue; snprintf(ld, sizeof(ld), "%s", own); }
        else if (own && *own) break;
        else if (!i) { if (!*beside) continue; snprintf(ld, sizeof(ld), "%.4000s/wasm-ld", beside); }
        else if (i == 1) snprintf(ld, sizeof(ld), "wasm-ld-%d", major);
        else if (i == 2) strcpy(ld, "wasm-ld");
        else if (i == 3) snprintf(ld, sizeof(ld), "/usr/lib/llvm-%d/bin/wasm-ld", major);
        else if (i == 4) snprintf(ld, sizeof(ld), "/opt/homebrew/opt/lld@%d/bin/wasm-ld", major);
        else if (i == 5) strcpy(ld, "/opt/homebrew/opt/lld/bin/wasm-ld");
        else if (i == 6) strcpy(ld, "/usr/local/opt/lld/bin/wasm-ld");
        else if (i == 7) strcpy(ld, "/opt/homebrew/bin/wasm-ld");
        else strcpy(ld, "/usr/local/bin/wasm-ld");
        if (asked(ld, "--help", "--start-lib", &said) && asked(ld, "--version", "LLD", &said)) t.ld = ld;
        else if (!t.old_ld && asked(ld, "--version", "LLD", &said)) { static char old[PATHS]; snprintf(old, sizeof(old), "%s", ld); t.old_ld = old; }
    }
    if (t.ld) {
        size_t n = strlen(t.said);
        t.together = major && major_of(said.data) == major;
        snprintf(t.said + n, sizeof(t.said) - n, "%s%.*s", n ? ", " : "", (int)strcspn(said.data, "\r\n"), said.data);
    }
    sb_free(&said);
    return &t;
}
void clack_wasm_missing(StrBuf *out) {
    const WasmTools *t = clack_wasm_tools();
    const char *own_cc = getenv("CLACK_WASM_CC"), *own_ld = getenv("CLACK_WASM_LD");
    if (!t->cc && own_cc && *own_cc) sb_printf(out, "CLACK_WASM_CC names `%s`, which is no clang that can compile for WebAssembly. ", own_cc);
    else if (!t->cc) sb_push_str(out, "there is no C compiler that can compile for WebAssembly: that is a clang with the wasm32 backend, which gcc and many of Apple's clangs do not have. ");
    if (!t->ld && t->old_ld) sb_printf(out, "The linker `%s` is too old: Clack needs one that knows --start-lib, which LLVM's has had since version 18. ", t->old_ld);
    else if (!t->ld && own_ld && *own_ld) sb_printf(out, "CLACK_WASM_LD names `%s`, which is no wasm-ld. ", own_ld);
    else if (!t->ld) sb_push_str(out, "The linker wasm-ld is missing, which is part of LLD. ");
    sb_push_str(out, eq(clack_host_os(), "macos") ? "Install both with `brew install llvm lld`" :
        eq(clack_host_os(), "windows") ? "Install both with `winget install LLVM.LLVM`" :
        "Install both: `apt install clang lld` on Debian and Ubuntu, `dnf install clang lld` on Fedora, `apk add clang lld` on Alpine");
    sb_push_str(out, ", or name them in CLACK_WASM_CC and CLACK_WASM_LD. Nothing else is needed, no SDK and no sysroot");
}

int clack_wasm_cc_args(const char **args, const char *cc, const char *target, int opt) {
    int n = 0;
    args[n++] = cc;
    if (clack_wasm_tools()->major >= 15) args[n++] = "--no-default-config";  /* Homebrew's names the SDK of macOS; clang 14 reads none unasked */
    args[n++] = "--target=wasm32-unknown-unknown";
    args[n++] = "-std=gnu11";
    args[n++] = "-nostdlibinc";
    args[n++] = opt == 4 ? "-Oz" : opt >= 2 ? "-O3" : "-O1";
    if (opt >= 2 && clack_wasm_tools()->together) args[n++] = "-flto";
    args[n++] = "-ffp-contract=off";
    args[n++] = "-fno-math-errno";
    args[n++] = "-fvisibility=hidden";
    args[n++] = "-ffunction-sections";
    args[n++] = "-fdata-sections";
    /* What every engine has had since 2021. */
    args[n++] = "-msimd128"; args[n++] = "-mbulk-memory"; args[n++] = "-msign-ext"; args[n++] = "-mnontrapping-fptoint"; args[n++] = "-mmutable-globals";
    args[n++] = "-Wno-format";  /* size_t has 64 bits here, and the printf that is linked knows it */
    args[n++] = "-Wno-incompatible-library-redeclaration";
    args[n++] = "-Dmain=clack_w_main";
    if (wasi(target)) args[n++] = "-DCLACK_WASI";
    args[n++] = wasi(target) ? "-DCLACK_OS_NAME=\"wasi\"" : "-DCLACK_OS_NAME=\"unknown\"";
    return n;
}

/* ---- the runtime ---- */
static const char *const units[] = {"wasm", "rt", "std", "thread", "net", "gpu", "ml", "check"};
/* Each of C's headers is this one. */
static const char *const headers[] = {"dirent", "errno", "fcntl", "float", "grp", "inttypes", "limits", "locale", "math", "netdb", "poll", "pthread", "pwd", "sched",
    "setjmp", "signal", "stdarg", "stdbool", "stddef", "stdint", "stdio", "stdlib", "string", "strings", "termios", "time", "unistd", "wchar", "assert", "ctype",
    "arpa/inet", "netinet/in", "netinet/tcp", "sys/auxv", "sys/file", "sys/ioctl", "sys/mman", "sys/random", "sys/socket", "sys/stat", "sys/syscall", "sys/time",
    "sys/types", "sys/un", "sys/wait"};
static const char *const folders[] = {"arpa", "netinet", "sys"};
static bool plain_dir(const char *path) {
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_REPARSE_POINT) &&
           (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat st;
    return lstat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}
static bool ensure_plain_dir(const char *path) {
    if (plain_dir(path)) return true;
#ifdef _WIN32
    if (_mkdir(path) != 0) return plain_dir(path);
#else
    if (mkdir(path, 0755) != 0) return plain_dir(path);
#endif
    return plain_dir(path);
}
static bool plain_file(const char *path, bool nonempty) {
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data)) return false;
    if (data.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) return false;
    return !nonempty || data.nFileSizeHigh > 0 || data.nFileSizeLow > 0;
#else
    struct stat st;
    return lstat(path, &st) == 0 && S_ISREG(st.st_mode) && (!nonempty || st.st_size > 0);
#endif
}
static bool runtime_there(Arena *a, const char *dir) {
    if (!plain_dir(dir)) return false;
    for (size_t i = 0; i < COUNT(folders); ++i) if (!plain_dir(text(a, "%s/%s", dir, folders[i]))) return false;
    for (size_t i = 0; i < COUNT(units); ++i) if (!plain_file(text(a, text(a, "%s/clack_%%s.o", dir, ""), units[i], ""), true)) return false;
    if (!plain_file(text(a, "%s/clack_rt.h", dir, ""), false) ||
        !plain_file(text(a, "%s/clack_wasm.h", dir, ""), false) ||
        !plain_file(text(a, "%s/clack_wasm_tasks.h", dir, ""), false)) return false;
    for (size_t i = 0; i < COUNT(headers); ++i) if (!plain_file(text(a, "%s/%s.h", dir, headers[i]), false)) return false;
    return true;
}
bool clack_wasm_runtime(Arena *a, const char *root, const char *cc, const char *target, int opt, bool verbose, char *dir, size_t cap) {
    const char *source[COUNT(units)], *rt_h, *wasm_h, *tasks_h;
    size_t len[COUNT(units)], rt_len, wasm_len, tasks_len;
    StrBuf key = {0};
    char sha[65], tmp[PATHS];
    if (!(rt_h = clack_runtime_file("clack_rt.h", &rt_len)) || !(wasm_h = clack_runtime_file("clack_wasm.h", &wasm_len)) || !(tasks_h = clack_runtime_file("clack_wasm_tasks.h", &tasks_len))) {
        fputs("clack: missing runtime/clack_rt.h, runtime/clack_wasm.h or runtime/clack_wasm_tasks.h; check CLACK_ROOT_DIR\n", stderr); return false;
    }
    sb_printf(&key, "wasm-1:%s:%d:%d:%s:%s:", CLACK_VERSION, wasi(target), opt, cc, clack_wasm_tools()->said);
    clack_cc_env_key(&key);
    clack_sha256_hex_buf((const uint8_t *)rt_h, rt_len, sha); sb_push_str(&key, sha);
    clack_sha256_hex_buf((const uint8_t *)wasm_h, wasm_len, sha); sb_push_str(&key, sha);
    clack_sha256_hex_buf((const uint8_t *)tasks_h, tasks_len, sha); sb_push_str(&key, sha);
    for (size_t i = 0; i < COUNT(units); ++i) {
        const char *leaf = text(a, "clack_%s.c", units[i], "");
        if (!(source[i] = clack_runtime_file(leaf, &len[i]))) { fprintf(stderr, "clack: missing runtime/%s; check CLACK_ROOT_DIR\n", leaf); sb_free(&key); return false; }
        clack_sha256_hex_buf((const uint8_t *)source[i], len[i], sha); sb_push_str(&key, sha);
    }
    clack_sha256_hex_buf((const uint8_t *)key.data, key.len, sha);
    sb_free(&key);
    if ((size_t)snprintf(dir, cap, "%s/wasm-%s", root, sha) >= cap) return false;
    if (runtime_there(a, dir)) { clack_cas_used(text(a, "%s/clack_rt.o", dir, "")); return true; }
    if (!clack_cas_ensure_dir(root) || !clack_private_dir(root, tmp, sizeof(tmp))) return false;
    const char *made[COUNT(units) * 2 + COUNT(headers) + 3]; int n = 0;
    bool ok = true;
    for (size_t i = 0; i < COUNT(folders); ++i) ok = ok && clack_mkdir_p(text(a, "%s/%s", tmp, folders[i]));
#define MADE(path, data, size) do { made[n] = path; ok = ok && clack_write_file_atomic(made[n], data, size); ++n; } while (0)
    MADE(text(a, "%s/clack_rt.h", tmp, ""), rt_h, rt_len);
    MADE(text(a, "%s/clack_wasm.h", tmp, ""), wasm_h, wasm_len);
    MADE(text(a, "%s/clack_wasm_tasks.h", tmp, ""), tasks_h, tasks_len);
    for (size_t i = 0; i < COUNT(headers); ++i) MADE(text(a, "%s/%s.h", tmp, headers[i]), "#include \"clack_wasm.h\"\n", 24);
    const char **jobs[COUNT(units)];
    for (size_t i = 0; i < COUNT(units); ++i) {
        MADE(text(a, "%s/clack_%s.c", tmp, units[i]), source[i], len[i]);
        const char **argv = jobs[i] = arena_alloc(a, 40 * sizeof(*argv));
        int k = clack_wasm_cc_args(argv, cc, target, opt);
        argv[k++] = text(a, "-I%s", tmp, "");
        argv[k++] = text(a, "-ffile-prefix-map=%s=runtime", tmp, "");
        argv[k++] = "-c"; argv[k++] = made[n - 1];
        argv[k++] = "-o"; argv[k++] = made[n] = text(a, "%s/clack_%s.o", tmp, units[i]); ++n;
        argv[k] = NULL;
    }
    StrBuf said[COUNT(units)] = {{0}};
    int status[COUNT(units)] = {0};
    if (ok) clack_spawn_all((const char *const *const *)jobs, COUNT(units), said, status, verbose);
    for (size_t i = 0; i < COUNT(units); ++i) {
        if (status[i]) { ok = false; fwrite(said[i].data ? said[i].data : "", 1, said[i].len, stderr); }
        sb_free(&said[i]);
    }
    for (size_t i = 0; i < COUNT(units); ++i) remove(text(a, "%s/clack_%s.c", tmp, units[i]));
    if (ok && !rename(tmp, dir)) return true;
    if (ok && !runtime_there(a, dir)) {  /* a folder that something was taken out of: these are the same files */
        size_t at = strlen(tmp);
        bool safe = plain_dir(dir);
        for (size_t i = 0; safe && i < COUNT(folders); ++i)
            safe = ensure_plain_dir(text(a, "%s/%s", dir, folders[i]));
        if (safe) {
            for (int i = 0; i < n; ++i) rename(made[i], text(a, "%s%s", dir, made[i] + at));
        } else {
            ok = false;
        }
    }
    ok = ok && runtime_there(a, dir);  /* another build was first */
    while (n) remove(made[--n]);
    for (size_t i = 0; i < COUNT(folders); ++i) rmdir(text(a, "%s/%s", tmp, folders[i]));
    rmdir(tmp);
    return ok;
}

/* ---- what a module cannot do ----
 * The generated C is one definition after another, each from the first column to a `}` there. From what the host can call, everything is
 * followed that is named on the way. */
typedef struct { const char *name; size_t len; const char *from, *to; bool seen; } Chunk;
typedef struct { Arena *a; Chunk *v; int n, *slot; unsigned slots; const SourceSet *ss; bool wasi; DiagList *diags; const char *told[32]; int told_n; bool ok; } Look;
static bool word(char c) { return isalnum((unsigned char)c) || c == '_'; }
static unsigned hash_of(const char *s, size_t n) { unsigned h = 2166136261u; while (n--) h = (h ^ (unsigned char)*s++) * 16777619u; return h; }
static Chunk *chunk_named(Look *l, const char *s, size_t n) {
    for (unsigned at = hash_of(s, n);; ++at) {
        int i = l->slot[at & (l->slots - 1)];
        if (!i) return NULL;
        if (l->v[i - 1].len == n && !memcmp(l->v[i - 1].name, s, n)) return &l->v[i - 1];
    }
}
/* What it takes, by the name in the runtime. `*instead` is what to do. */
static const char *needs(Look *l, const char *s, size_t n, const char **instead) {
    static const struct { const char *start, *what, *instead; } without[] = {
        {"clack_io_", "a terminal", "Return the text, or declare a function of the host for it"},
        {"clack_fs_", "files", "Let the host read them and hand over the bytes"},
        {"clack_std_fs_", "files", "Let the host read them and hand over the bytes"},
        {"clack_std_fd_", "files", "Let the host read them and hand over the bytes"},
        {"clack_time_", "a clock", "Take the time as an argument, or declare a function of the host for it"},
        {"clack_std_time_", "a clock", "Take the time as an argument, or declare a function of the host for it"},
        {"clack_env_", "an environment", "Take what is needed as an argument"},
        {"clack_std_env_", "an environment", "Take what is needed as an argument"},
        {"clack_net_", "a network", "Let the host do it"}, {"clack_std_sock_", "a network", "Let the host do it"}, {"clack_http_", "a network", "Let the host do it"},
        {"clack_proc_", "processes", "Let the host do it"}, {"clack_std_proc_", "processes", "Let the host do it"},
    };
    static const char *const fine[] = {"clack_env_os", "clack_env_arch", "clack_std_proc_abort", "clack_std_fd_raw"};
    char name[64];
    if (n >= sizeof(name) || !begins(s, "clack_")) return NULL;
    memcpy(name, s, n); name[n] = 0;
    if (l->wasi) { *instead = "WASI has no network that a program could open; let the host fetch it, or run this natively"; return begins(name, "clack_http_") ? "HTTP" : NULL; }
    for (size_t i = 0; i < COUNT(fine); ++i) if (eq(name, fine[i])) return NULL;
    if ((n > 5 && (eq(name + n - 5, "_drop") || eq(name + n - 5, "_keep"))) || strstr(name, "_close")) return NULL;  /* of something that nobody could open */
    for (size_t i = 0; i < COUNT(without); ++i) if (begins(name, without[i].start)) { *instead = without[i].instead; return without[i].what; }
    return NULL;
}
static void refuse(Look *l, const char *what, const char *instead, int file, unsigned line) {
    for (int i = 0; i < l->told_n; ++i) if (eq(l->told[i], what)) return;  /* one of a kind is enough */
    if (l->told_n < (int)COUNT(l->told)) l->told[l->told_n++] = what;
    Span at = {.file_id = file < 0 ? 0 : file, .line = line, .col = 1};
    const SourceFile *f = &l->ss->files[at.file_id];
    uint32_t p = 0;
    for (unsigned k = 1; k < line && p < f->len; ++p) if (f->data[p] == '\n') ++k;
    while (p < f->len && (f->data[p] == ' ' || f->data[p] == '\t')) { ++p; ++at.col; }
    at.start = at.end = p;
    while (at.end < f->len && f->data[at.end] != '\n') ++at.end;
    l->ok = false;
    diag_add(l->diags, DIAG_ERROR, "CL5012", at, l->wasi ? text(l->a, "a program for wasm32-wasi cannot use %s", what, "") :
             text(l->a, "this needs %s, and a module for wasm32-unknown-unknown has no system under it", what, ""),
             l->wasi ? instead : text(l->a, "%s; or build a program for wasm32-wasi, which has files, a clock and a terminal", instead, ""));
}
static void follow(Look *l, Chunk *c, int file, unsigned line) {
    c->seen = true;
    bool own = file >= 0;
    for (const char *s = c->from; s < c->to; ) {
        if (*s == '#' && begins(s, "#line ") && (s == c->from || s[-1] == '\n')) {
            const char *end = memchr(s, '\n', (size_t)(c->to - s)), *q = memchr(s, '"', (size_t)(end ? end - s : c->to - s));
            unsigned n = (unsigned)strtoul(s + 6, NULL, 10);
            if (q) {
                own = false;
                for (int i = 0; i < l->ss->count && !own; ++i) {
                    size_t k = strlen(l->ss->files[i].path);
                    if (!l->ss->files[i].in_memory && k && end && (size_t)(end - q) == k + 2 && !memcmp(l->ss->files[i].path, q + 1, k)) { own = true; file = i; }
                }
            }
            if (own) line = n;
            if (!end) return;
            s = end + 1;
        } else if (*s == '"' || *s == '\'') {
            char quote = *s++;
            while (s < c->to && *s != quote) s += *s == '\\' ? 2 : 1;
            ++s;
        } else if (word(*s)) {
            const char *from = s, *instead = NULL;
            while (s < c->to && word(*s)) ++s;
            size_t n = (size_t)(s - from);
            const char *what = needs(l, from, n, &instead);
            if (what) { refuse(l, what, instead, file, line); continue; }
            Chunk *to = !isdigit((unsigned char)*from) ? chunk_named(l, from, n) : NULL;
            if (to && !to->seen) follow(l, to, file, line);
        } else ++s;
    }
}
bool clack_wasm_allowed(Arena *a, const SourceSet *ss, const char *target, const char *c_text, DiagList *diags) {
    Look l = {.a = a, .ss = ss, .wasi = wasi(target), .diags = diags, .ok = true};
    int cap = 1;
    for (const char *s = c_text; (s = strchr(s, '\n')); ++s) ++cap;
    l.v = arena_alloc(a, (size_t)cap * sizeof(*l.v));
    for (l.slots = 64; l.slots < (unsigned)cap * 2; l.slots *= 2) { }
    l.slot = arena_alloc(a, l.slots * sizeof(*l.slot));
    memset(l.slot, 0, l.slots * sizeof(*l.slot));
    const char *mark = c_text;  /* the `#line` before a definition belongs to it */
    for (const char *s = c_text; *s; ) {
        const char *end = strchr(s, '\n');
        end = end ? end + 1 : s + strlen(s);
        if (isspace((unsigned char)*s) || *s == '}') { s = mark = end; continue; }
        if (*s == '#') { if (!begins(s, "#line")) mark = end; else if (mark == s || !begins(mark, "#line")) mark = s; s = end; continue; }
        const char *brace = memchr(s, '{', (size_t)(end - s)), *set = memchr(s, '=', (size_t)(end - s)), *last = end;
        while (last > s && isspace((unsigned char)last[-1])) --last;
        if (!brace && !set) { s = mark = end; continue; }                /* only says that there is one */
        const char *to = end;
        if (last[-1] == '{') { const char *close = strstr(end - 1, "\n}"); to = close ? close + 2 : s + strlen(s); }
        /* Its name stands before the first bracket that is not of an attribute. */
        const char *p = s, *name = NULL; size_t n = 0;
        while (p < to) {
            if (begins(p, "__attribute__") || begins(p, "import_module")) { int depth = 0; while (p < to) { char c = *p++; if (c == '(') ++depth; else if (c == ')' && !--depth) break; } name = NULL; continue; }
            if (word(*p)) { const char *from = p; while (p < to && word(*p)) ++p; name = from; n = (size_t)(p - from); continue; }
            if (*p == '(' || *p == '=' || *p == '[' || *p == '{') break;
            ++p;
        }
        if (name) {
            Chunk *c = &l.v[l.n++];
            *c = (Chunk){name, n, mark, to, false};
            unsigned at = hash_of(name, n);
            while (l.slot[at & (l.slots - 1)]) ++at;
            l.slot[at & (l.slots - 1)] = l.n;
        }
        s = mark = to;
    }
    for (int i = 0; i < l.n; ++i) {
        Chunk *c = &l.v[i];
        const char *how = strstr(c->from, "__attribute__((");  /* exported, or it runs before everything */
        bool root = (c->len == 4 && !memcmp(c->name, "main", 4)) || (how && how < c->name && (begins(how + 15, "export_name") || begins(how + 15, "constructor")));
        if (root && !c->seen) follow(&l, c, -1, 1);
    }
    return l.ok;
}

/* ---- the linker ---- */
bool clack_wasm_link(Arena *a, const char *target, const char *dir, const char *const *objects, int count, const char *const *libs, int lib_count,
                     const char *told, const char *names_file, bool strip, int opt, bool verbose, const char *result) {
    const char **argv = arena_alloc(a, (size_t)(40 + count + lib_count) * sizeof(*argv));
    int n = 0;
    argv[n++] = clack_wasm_tools()->ld;
    argv[n++] = "--no-entry";
    argv[n++] = "--fatal-warnings";  /* a function that is declared one way and defined another would trap when it is called */
    argv[n++] = "--gc-sections";
    argv[n++] = "--stack-first";  /* one that grows too far traps, and does not write over the data */
    argv[n++] = "-z"; argv[n++] = wasi(target) ? "stack-size=8388608" : "stack-size=1048576";
    if (opt == 4) { argv[n++] = "--lto-O2"; argv[n++] = "-O2"; }
    else if (opt >= 2) { argv[n++] = "--lto-O3"; argv[n++] = "-O2"; }
    if (strip) argv[n++] = "--strip-all";
    /* Only what the program declares as a function of C is left to the host; anything else that is missing is an error. */
    StrBuf names = {0};
    bool table = false;
    for (const char *s = told; *s; s += strcspn(s, "\n"), s += *s == '\n') if (begins(s, "host\t")) {
        sb_push_len(&names, s + 5, strcspn(s + 5, "\t")); sb_push_char(&names, '\n'); table = true;
    }
    bool ok = clack_write_file_atomic(names_file, names.data ? names.data : "", names.len);
    sb_free(&names);
    argv[n++] = text(a, "--allow-undefined-file=%s", names_file, "");
    if (table) argv[n++] = "--export-table";  /* a callback goes to the host as its place in there */
    for (int i = 0; i < count; ++i) argv[n++] = objects[i];
    for (int i = 0; i < lib_count; ++i) argv[n++] = libs[i];
    argv[n++] = "--start-lib";
    for (size_t i = 1; i < COUNT(units); ++i) argv[n++] = text(a, "%s/clack_%s.o", dir, units[i]);
    argv[n++] = "--end-lib";
    argv[n++] = text(a, "%s/clack_wasm.o", dir, "");
    argv[n++] = "-o"; argv[n++] = result;
    argv[n] = NULL;
    StrBuf said = {0};
    int rc = ok ? clack_spawn(argv, &said, SPAWN_MERGE_ERRORS, verbose) : 1;
    if (said.len && (rc || verbose)) fwrite(said.data, 1, said.len, stderr);
    if (rc) fprintf(stderr, "clack: %s exited with status %d (target %s)\n", argv[0], rc, target);
    sb_free(&said);
    return !rc;
}

/* ---- the loader ---- */
static const struct { const char *of, *js, *array; int bits; bool sign; } numbers[] = {
    {"u8", "number", "Uint8Array", 8, 0}, {"i8", "number", "Int8Array", 8, 1}, {"u16", "number", "Uint16Array", 16, 0}, {"i16", "number", "Int16Array", 16, 1},
    {"u32", "number", "Uint32Array", 32, 0}, {"i32", "number", "Int32Array", 32, 1}, {"u64", "bigint", "BigUint64Array", 64, 0}, {"i64", "bigint", "BigInt64Array", 64, 1},
    {"usize", "number", "BigUint64Array", 64, 0}, {"isize", "number", "BigInt64Array", 64, 1}, {"f32", "number", "Float32Array", 0, 1}, {"f64", "number", "Float64Array", 0, 1}
};
static int number_of(const char *t) { for (size_t i = 0; i < COUNT(numbers); ++i) if (eq(t, numbers[i].of)) return (int)i; return -1; }
static const char *js_type(const char *t, bool given) {
    if (begins(t, "list ")) { const char *each = numbers[number_of(t + 5)].array; static char both[80]; if (!given) return each; snprintf(both, sizeof(both), "%s | readonly %s[]", each, strstr(each, "Big") ? "bigint" : "number"); return both; }
    if (begins(t, "mut ")) return numbers[number_of(t + 4)].array;
    if (eq(t, "text") || eq(t, "c_text") || eq(t, "char")) return "string";
    if (eq(t, "bool")) return "boolean";
    if (eq(t, "void")) return "void";
    int i = number_of(t);
    return i < 0 ? "number" : given && numbers[i].bits == 64 ? "number | bigint" : numbers[i].js;
}
static const char *js_name(Arena *a, const char *s) {  /* a word of JavaScript is no name of an argument */
    static const char *const taken[] = {"arguments", "await", "case", "catch", "class", "debugger", "default", "delete", "do", "eval", "export", "extends", "finally", "function", "import",
        "instanceof", "interface", "new", "null", "package", "private", "protected", "public", "super", "switch", "this", "throw", "try", "typeof", "var", "void", "with", "yield"};
    for (size_t i = 0; i < COUNT(taken); ++i) if (eq(s, taken[i])) return text(a, "%s_", s, "");
    return s;
}
static const char js_head[] =
"const encode = new TextEncoder(), decode = new TextDecoder('utf-8', { fatal: true, ignoreBOM: true });\n"
"const whole = (name, x, low, high) => {\n"
"  if (typeof x !== 'number' || !Number.isInteger(x) || x < low || x > high) throw new RangeError(`${name}: ${String(x)} is no whole number from ${low} to ${high}`);\n"
"  return x;\n"
"};\n"
"const wide = (name, x, signed) => {\n"
"  if (typeof x !== 'bigint' && !Number.isSafeInteger(x)) throw new RangeError(`${name}: ${String(x)} is no whole number that is exact; use a BigInt`);\n"
"  const n = BigInt(x);\n"
"  if ((signed ? BigInt.asIntN(64, n) : BigInt.asUintN(64, n)) !== n) throw new RangeError(`${name}: ${n} has no place in 64 bits`);\n"
"  return n;\n"
"};\n"
"const near = (name, x) => {\n"
"  const n = Number(x);\n"
"  if (!Number.isSafeInteger(n)) throw new RangeError(`${name}: ${x} is too large for a number`);\n"
"  return n;\n"
"};\n"
"const real = (name, x) => {\n"
"  if (typeof x !== 'number') throw new TypeError(`${name}: ${String(x)} is no number`);\n"
"  return x;\n"
"};\n"
"const sign = (name, x) => {\n"
"  const c = typeof x === 'string' ? x.codePointAt(0) : undefined;\n"
"  if (c === undefined || String.fromCodePoint(c) !== x || (c >= 0xd800 && c < 0xe000)) throw new TypeError(`${name}: this takes one character`);\n"
"  return c;\n"
"};\n"
"async function moduleFrom(source) {\n"
"  if (source instanceof WebAssembly.Module) return source;\n"
"  if (typeof source === 'string' || source instanceof URL) {\n"
"    const url = new URL(source, import.meta.url);\n"
"    if (url.protocol === 'file:') source = await (await import('node:fs/promises')).readFile(url);\n"
"    else source = fetch(url);\n"
"  }\n"
"  source = await source;\n"
"  if (typeof Response !== 'undefined' && source instanceof Response) {\n"
"    if (!source.ok) throw new Error(`cannot load ${source.url}: ${source.status}`);\n"
"    source = await source.arrayBuffer();\n"
"  }\n"
"  return WebAssembly.compile(source);\n"
"}\n\n";
static const char js_start[] =
"  let own, stopped, thrown = false;\n"
"  const bytes = (p, n) => new Uint8Array(own.memory.buffer, p >>> 0, n);\n"
"  const room = (n) => {\n"
"    if (!n) return 0;\n"
"    const p = own.clack_alloc(n) >>> 0;\n"
"    if (!p) throw new RangeError(`no memory for ${n} bytes in the module`);\n"
"    return p;\n"
"  };\n"
"  const put = (data) => {\n"
"    const p = room(data.byteLength);\n"
"    if (p) bytes(p, data.byteLength).set(new Uint8Array(data.buffer, data.byteOffset, data.byteLength));\n"
"    return p;\n"
"  };\n"
"  const pair = (data) => BigInt.asIntN(64, (BigInt(data.length) << 32n) | BigInt(put(data)));\n"
"  const view = (Kind, p, n) => { const copy = new Kind(n); if (n) new Uint8Array(copy.buffer).set(bytes(p, copy.byteLength)); return copy; };\n"
"  const take = (Kind, r) => {\n"
"    const p = Number(r & 0xffffffffn), copy = view(Kind, p, Number((r >> 32n) & 0xffffffffn));\n"
"    if (p) own.clack_free(p, copy.byteLength);\n"
"    return copy;\n"
"  };\n"
"  const list = (name, Kind, x) => {\n"
"    if (x instanceof Kind) return x;\n"
"    if (!Array.isArray(x) && !(ArrayBuffer.isView(x) && 'length' in x)) throw new TypeError(`${name}: this takes a ${Kind.name} or an array`);\n"
"    const made = Kind.from(x), real = Kind === Float64Array || Kind === Float32Array;\n"
"    for (let i = 0; i < made.length; ++i) if (real ? typeof x[i] !== 'number' : made[i] !== x[i]) throw new RangeError(`${name}[${i}]: ${String(x[i])} has no place in a ${Kind.name}`);\n"
"    return made;\n"
"  };\n"
"  const changed = (name, Kind, x) => { if (!(x instanceof Kind)) throw new TypeError(`${name}: this is changed in place and has to be a ${Kind.name}`); return x; };\n"
"  const said = (name, x) => { if (typeof x !== 'string') throw new TypeError(`${name}: this takes a string`); return encode.encode(x); };\n"
"  const text = (p, n) => decode.decode(bytes(p, n));\n"
"  const until = (p) => { const all = new Uint8Array(own.memory.buffer), at = all.indexOf(0, p >>> 0); return decode.decode(all.subarray(p >>> 0, at)); };\n"
"  const run = (f) => {\n"
"    if (stopped) throw new Error('the module has stopped: ' + stopped, { cause: stopped });\n"
"    try { return f(); } catch (e) {\n"
"      if (thrown) { stopped = `its host threw ${String(e)}`; throw e; }\n"  /* what the functions on the way would have done at their end was not done: a lock is still held */
"      if (!(e instanceof WebAssembly.RuntimeError) && !(e instanceof RangeError && /stack/i.test(e.message))) throw e;\n"
"      let why = '';\n"
"      try { const p = own.clack_message() >>> 0, all = new Uint8Array(own.memory.buffer); why = new TextDecoder().decode(all.subarray(p, all.indexOf(0, p))).trim(); } catch { /* it has nothing more to say */ }\n"
"      stopped = why || e.message;\n"
"      throw new Error(stopped, { cause: e });\n"
"    }\n"
"  };\n"
"  const out = (f) => { try { return f(); } catch (e) { thrown = true; throw e; } };\n";
typedef struct { bool in; const char *name, *ret, *arg[64], *type[64]; int n; } Told;
static bool next_told(Arena *a, const char **s, Told *t) {
    if (!**s) return false;
    size_t len = strcspn(*s, "\n");
    char *line = arena_strndup(a, *s, len), *field[3] = {0};
    *s += len + ((*s)[len] == '\n');
    *t = (Told){0};
    for (int i = 0; line; ++i) {
        char *next = strchr(line, '\t');
        if (next) *next++ = 0;
        if (i < 3) field[i] = line;
        else if (t->n < 64) {
            if (!(i & 1)) { t->type[t->n++] = line; line = next; continue; }
            t->arg[t->n] = js_name(a, line);
            for (int k = 0; k < t->n; ++k) if (eq(t->arg[k], t->arg[t->n])) t->arg[t->n] = text(a, "%s_%s", t->arg[t->n], (char[]){(char)('0' + t->n / 10), (char)('0' + t->n % 10), 0});  /* `_` twice */
        }
        line = next;
    }
    t->in = eq(field[0], "host"); t->name = field[1]; t->ret = field[2];
    return true;
}
/* A value that goes into the module, as JavaScript. */
static const char *js_in(Arena *a, const char *name, const char *what, const char *t, const char *x) {
    int i = number_of(t);
    const char *q = text(a, "'%s: %s'", name, what);
    if (eq(t, "bool")) return text(a, "%s ? 1 : 0", x, "");
    if (eq(t, "char")) return text(a, "sign(%s, %s)", q, x);
    if (i < 0) return text(a, "whole(%s, %s, 0, 4294967295)", q, x);
    if (!numbers[i].bits) return text(a, "real(%s, %s)", q, x);
    if (numbers[i].bits == 64) return text(a, numbers[i].sign ? "wide(%s, %s, true)" : "wide(%s, %s, false)", q, x);
    char range[64];
    int64_t high = ((int64_t)1 << (numbers[i].bits - numbers[i].sign)) - 1;
    snprintf(range, sizeof(range), "%lld, %lld)", numbers[i].sign ? (long long)(-high - 1) : 0ll, (long long)high);
    return text(a, text(a, "whole(%%s, %%s, %s", range, ""), q, x);
}
/* One that comes out of it. */
static const char *js_out(Arena *a, const char *name, const char *t, const char *x) {
    int i = number_of(t);
    if (eq(t, "bool")) return text(a, "%s !== 0", x, "");
    if (eq(t, "char")) return text(a, "String.fromCodePoint(%s)", x, "");
    if (eq(t, "text")) return text(a, "decode.decode(take(Uint8Array, %s))", x, "");
    if (eq(t, "c_text")) return text(a, "until(%s)", x, "");
    if (begins(t, "list ")) return text(a, "take(%s, %s)", numbers[number_of(t + 5)].array, x);
    if (i < 0) return eq(t, "void") ? x : text(a, "%s >>> 0", x, "");
    if (t[1] == 's') return text(a, numbers[i].sign ? "near('%s', %s)" : "near('%s', BigInt.asUintN(64, %s))", name, x);
    if (eq(t, "u64")) return text(a, "BigInt.asUintN(64, %s)", x, "");
    if (eq(t, "u32")) return text(a, "%s >>> 0", x, "");
    if (numbers[i].bits && numbers[i].bits < 32) return text(a, eq(t, "u8") ? "%s & 255" : eq(t, "u16") ? "%s & 65535" : eq(t, "i8") ? "(%s << 24) >> 24" : "(%s << 16) >> 16", x, "");
    return x;
}
void clack_wasm_loader(Arena *a, const char *told, const char *wasm, bool types, StrBuf *out) {
    Told t;
    bool hosts = strstr(told, "host\t") != NULL;
    sb_push_str(out, "// Generated by Clack " CLACK_VERSION ". It is made again with every build that has --emit-loader.\n");
    if (types) {
        sb_push_str(out, "\n/** What the module needs from you. */\nexport interface Host {\n");
        for (const char *s = told; next_told(a, &s, &t);) if (t.in) {
            sb_printf(out, "  %s(", t.name);
            for (int i = 0; i < t.n; ++i) sb_printf(out, "%s%s: %s", i ? ", " : "", t.arg[i], js_type(t.type[i], false));
            sb_printf(out, "): %s;\n", js_type(t.ret, true));
        }
        sb_push_str(out, "}\n\n/** What the module does. A panic in it is an Error with its message, and after one the module has stopped: load it again. */\nexport interface Module {\n");
        for (const char *s = told; next_told(a, &s, &t);) if (!t.in) {
            sb_printf(out, "  %s(", t.name);
            for (int i = 0; i < t.n; ++i) sb_printf(out, "%s%s: %s", i ? ", " : "", t.arg[i], js_type(t.type[i], true));
            sb_printf(out, "): %s;\n", js_type(t.ret, false));
        }
        sb_printf(out, "  /** The module as WebAssembly shows it, with its memory. */\n  readonly instance: WebAssembly.Instance;\n}\n\n"
                  "export type Source = string | URL | Response | Promise<Response> | BufferSource | WebAssembly.Module;\n"
                  "/** Loads the module, from the file beside this one when nothing else is said. */\nexport function load(source?: Source | null%s): Promise<Module>;\n", hosts ? ", host?: Host" : "");
        return;
    }
    sb_push_str(out, js_head);
    sb_printf(out, "export async function load(source%s) {\n  const module = await moduleFrom(source ?? new URL(", hosts ? ", host" : "");
    sb_push_str(out, "\"./");
    for (const char *c = wasm; *c; ++c) sb_printf(out, isalnum((unsigned char)*c) || strchr("-._~", *c) ? "%c" : "%%%02X", (unsigned char)*c);
    sb_push_str(out, "\"");
    sb_push_str(out, ", import.meta.url));\n");
    sb_push_str(out, js_start);
    if (hosts) {
        sb_push_str(out, "  const need = (name) => { if (typeof host?.[name] !== 'function') throw new TypeError(`the module needs a function ${name} from its host: load(source, { ${name}() { .. } })`); };\n");
        for (const char *s = told; next_told(a, &s, &t);) if (t.in) sb_printf(out, "  if (WebAssembly.Module.imports(module).some((i) => i.name === '%s')) need('%s');\n", t.name, t.name);
        sb_push_str(out, "  const env = {\n");
        for (const char *s = told; next_told(a, &s, &t);) if (t.in) {
            StrBuf takes = {0}, gives = {0}, first = {0}, last = {0};
            for (int i = 0; i < t.n; ++i) {
                const char *k = t.type[i], *x = text(a, "a%s", (char[]){(char)('0' + i / 10), (char)('0' + i % 10), 0}, ""), *n = text(a, "n%s", x + 1, "");
                bool list = begins(k, "list ") || begins(k, "mut ");
                sb_printf(&takes, i ? ", %s" : "%s", x);
                if (list || eq(k, "text")) sb_printf(&takes, ", %s", n);
                if (i) sb_push_str(&gives, ", ");
                if (begins(k, "mut ")) {  /* a copy that is put back: the memory itself is another one when it has grown */
                    sb_printf(&first, "const m%s = view(%s, %s, %s); ", x + 1, numbers[number_of(k + 4)].array, x, n);
                    sb_printf(&last, "if (%s) bytes(%s, m%s.byteLength).set(new Uint8Array(m%s.buffer, m%s.byteOffset, m%s.byteLength)); ", n, x, x + 1, x + 1, x + 1, x + 1);
                    sb_printf(&gives, "m%s", x + 1);
                }
                else if (list) sb_printf(&gives, "view(%s, %s, %s)", numbers[number_of(k + 5)].array, x, n);
                else if (eq(k, "text")) sb_printf(&gives, "text(%s, %s)", x, n);
                else sb_push_str(&gives, js_out(a, t.name, k, x));
            }
            const char *call = text(a, text(a, "host.%s(%%s)", t.name, ""), gives.data ? gives.data : "", "");
            if (first.len) {
                bool none = eq(t.ret, "void");
                call = text(a, text(a, none ? "(() => { %s%%s; %%s})()" : "(() => { %sconst r = %%s; %%sreturn r; })()", first.data, ""), call, last.data);
            }
            const char *back = eq(t.ret, "void") ? text(a, "{ %s; }", call, "") : eq(t.ret, "text") ? text(a, "pair(said('%s', %s))", t.name, call) :
                begins(t.ret, "list ") ? text(a, text(a, "pair(list('%s', %s, %%s))", t.name, numbers[number_of(t.ret + 5)].array), call, "") :
                eq(t.ret, "bool") ? text(a, "(%s ? 1 : 0)", call, "") : js_in(a, t.name, "what the host returned", t.ret, call);
            sb_printf(out, "    %s: (%s) => out(() => %s),\n", t.name, takes.data ? takes.data : "", back);
            sb_free(&first); sb_free(&last);
            sb_free(&takes); sb_free(&gives);
        }
        sb_push_str(out, "  };\n");
    }
    sb_printf(out, "  const instance = await WebAssembly.instantiate(module, %s);\n  own = instance.exports;\n", hosts ? "{ env }" : "{}");
    sb_push_str(out, "  crypto.getRandomValues(bytes(own.clack_seed(), 16));\n  run(() => own._initialize());\n  return {\n    instance,\n");
    for (const char *s = told; next_told(a, &s, &t);) if (!t.in) {
        StrBuf takes = {0}, ready = {0}, put = {0}, gives = {0}, after = {0};
        for (int i = 0; i < t.n; ++i) {
            const char *k = t.type[i], *q = text(a, "%s: %s", t.name, t.arg[i]), *x = text(a, "a%s", (char[]){(char)('0' + i / 10), (char)('0' + i % 10), 0}, "");  /* a name of theirs could be one of ours */
            bool mut = begins(k, "mut "), list = mut || begins(k, "list "), is_text = eq(k, "text");
            sb_printf(&takes, i ? ", %s" : "%s", x);
            if (i) sb_push_str(&gives, ", ");
            if (!list && !is_text) { sb_push_str(&gives, js_in(a, t.name, t.arg[i], k, x)); continue; }
            if (is_text) sb_printf(&ready, "      const d%d = said('%s', %s);\n", i, q, x);
            else sb_printf(&ready, "      const d%d = %s('%s', %s, %s);\n", i, mut ? "changed" : "list", q, numbers[number_of(k + (mut ? 4 : 5))].array, x);
            sb_printf(&put, "        const p%d = put(d%d);\n", i, i);
            sb_printf(&gives, "p%d, d%d.length", i, i);
            if (mut) sb_printf(&after, "        if (p%d) new Uint8Array(d%d.buffer, d%d.byteOffset, d%d.byteLength).set(bytes(p%d, d%d.byteLength));\n", i, i, i, i, i, i);
            sb_printf(&after, "        if (p%d) own.clack_free(p%d, d%d.byteLength);\n", i, i, i);
        }
        const char *call = text(a, text(a, "own.%s(%%s)", t.name, ""), gives.data ? gives.data : "", "");
        sb_printf(out, "    %s(%s) {\n%s", t.name, takes.data ? takes.data : "", ready.data ? ready.data : "");
        if (!after.len) sb_printf(out, "      return run(() => %s);\n    },\n", eq(t.ret, "void") ? text(a, "{ %s; }", call, "") : js_out(a, t.name, t.ret, call));
        else {
            sb_printf(out, "      return run(() => {\n%s", put.data);
            if (eq(t.ret, "void")) sb_printf(out, "        %s;\n%s      });\n    },\n", call, after.data);
            else sb_printf(out, "        const r = %s;\n%s        return %s;\n      });\n    },\n", call, after.data, js_out(a, t.name, t.ret, "r"));
        }
        sb_free(&takes); sb_free(&ready); sb_free(&put); sb_free(&gives); sb_free(&after);
    }
    sb_push_str(out, "  };\n}\n");
}

/* ---- running a program ---- */
static const char node_runs[] =
"const {WASI}=require('node:wasi'),{readFileSync}=require('node:fs');"
"const w=new WASI({version:'preview1',args:process.argv.slice(1),env:process.env,preopens:{'/':'/'},returnOnExit:true});"
"const m=new WebAssembly.Module(readFileSync(process.argv[1]));"
"let i;try{i=new WebAssembly.Instance(m,w.getImportObject());}catch(e){console.error('clack: this program needs functions of a host that `clack run` does not have: '+e.message);process.exit(1);}"
"try{process.exitCode=w.start(i);}catch(e){if(!(e instanceof WebAssembly.RuntimeError)&&!(e instanceof RangeError))throw e;"
"if(e.message!=='unreachable')console.error('fatal: '+e.message);process.exit(134);}";
int clack_wasm_runner(Arena *a, const char *program, const char **argv) {
    const char *own = getenv("CLACK_WASM_RUNNER");
    char here[PATHS];
    StrBuf said = {0};
    int n = 0;
    if (own && *own) { argv[n++] = own; argv[n++] = program; }
    else if (asked("wasmtime", "--version", "wasmtime", &said)) {
        argv[n++] = "wasmtime"; argv[n++] = "run"; argv[n++] = "--dir=/"; argv[n++] = "-S"; argv[n++] = "inherit-env=y";
        if (clack_cwd(here, sizeof(here))) { argv[n++] = "--env"; argv[n++] = text(a, "PWD=%s", here, ""); }
        argv[n++] = program;
    } else if (asked("node", "--version", "v", &said)) {
        argv[n++] = "node"; argv[n++] = "--no-warnings"; argv[n++] = "-e"; argv[n++] = node_runs; argv[n++] = "--"; argv[n++] = program;
    } else fputs("clack: nothing on this computer runs a program for WASI: install wasmtime or Node.js, or name a program that does in CLACK_WASM_RUNNER\n", stderr);
    sb_free(&said);
    return n;
}

/* ---- running tests ----
 * Natively the program with the tests starts itself once for each, so that one that panics is one that failed. A program for WASI can start
 * nothing. So it is asked first which tests it would run, then each is run from here, and at last it is run as always and finds how they
 * ended in files (clack_rt.c, clack_w_test_result). */
static void set_env(const char *name, const char *value) {
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value) setenv(name, value, 1); else unsetenv(name);
#endif
}
int clack_wasm_test(Arena *a, const char **argv, int n, bool verbose) {
    char root[PATHS], dir[PATHS];
    clack_cas_root(root, sizeof(root));
    if (!*root || !clack_cas_ensure_dir(root) || !clack_private_dir(root, dir, sizeof(dir))) { fputs("clack: no folder for what the tests say; check CLACK_CACHE_DIR\n", stderr); return 1; }
    const char *asks = text(a, "%s/ask", dir, "");
    StrBuf said = {0};
    set_env("CLACK_TEST_RUNS", dir);
    set_env("CLACK_TEST_ASK", "1");
    clack_spawn(argv, &said, 2, verbose);
    set_env("CLACK_TEST_ASK", NULL);
    size_t len = 0;
    char *list = clack_is_file(asks) ? clack_read_file_all(asks, &len) : NULL;
    const char **one = arena_alloc(a, (size_t)(n + 3) * sizeof(*one));
    memcpy(one, argv, (size_t)n * sizeof(*one));
    one[n] = "--clack-test-id"; one[n + 2] = NULL;
    StrBuf gone = {0};  /* the files to remove, each with a zero after it */
    for (char *id = list ? strtok(list, "\n") : NULL; id; id = strtok(NULL, "\n")) {
        one[n + 1] = id;
        said.len = 0;
        int64_t start = clack_now_ns();
        int rc = clack_spawn(one, &said, 1, verbose);
        int64_t took = clack_now_ns() - start;
        char how[64]; snprintf(how, sizeof(how), "%d %lld", rc, (long long)took);
        const char *out = text(a, "%s/%s.out", dir, id), *end = text(a, "%s/%s.rc", dir, id), *err = text(a, "%s/%s.err", dir, id);
        clack_write_file_atomic(out, said.data ? said.data : "", said.len); clack_write_file_atomic(end, how, strlen(how));
        sb_push_len(&gone, out, strlen(out) + 1); sb_push_len(&gone, end, strlen(end) + 1); sb_push_len(&gone, err, strlen(err) + 1);
    }
    int rc = clack_spawn(argv, NULL, 0, verbose);
    set_env("CLACK_TEST_RUNS", NULL);
    for (size_t at = 0; at < gone.len; at += strlen(gone.data + at) + 1) remove(gone.data + at);
    remove(asks); rmdir(dir);
    free(list); sb_free(&gone); sb_free(&said);
    return rc;
}
