/* Clack Stage 0: project loading, compilation, tooling and commands. */
#ifndef _WIN32
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700 /* realpath in glibc */
#endif
#include "slice.h"
#include "clack.h"
#include "linker.h"
#include "package.h"
#include "wasm.h"
#include <ctype.h>
#include <inttypes.h>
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
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#endif

#define PATH_CAP 4096
#define VERSION_CAP 4096
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

/* Internal tool and artifact helpers implemented alongside the CAS. */
bool clack_executable_path(char *, size_t);
bool clack_compiler_id(char [65]);
enum { SPAWN_ERRORS, SPAWN_MERGE_ERRORS, SPAWN_DROP_ERRORS };
int clack_spawn(const char *const *, StrBuf *, int, bool);
bool clack_cwd(char *, size_t);
void clack_spawn_all(const char *const *const *, int, StrBuf *, int *, bool);
bool clack_cc_version(const char *, char *, size_t);
void clack_cc_env_key(StrBuf *);
bool clack_is_msvc(const char *);
int clack_cc_args(const char **, const char *, const char *, const char *, int, bool);
const char *clack_archiver(const char *);
bool clack_private_dir(const char *, char *, size_t);
void clack_sweep_private(const char *);
bool clack_install_artifact(const char *, const char *, bool);
bool clack_runtime_at_root(const char *, const char *, const char *, const char *, int,
                           char *, size_t, char *, size_t);
bool clack_cc_identity(const char *, char *, size_t, char *, char *);
int clack_runtime_prebuilt(const char *, const char *, LinkInput *);
void clack_runtime_key(StrBuf *, const char *target);
bool clack_runtime_mod_at_root(const char *, const char *, int, const char *, const char *,
                               const char *, int, char *, size_t, unsigned *);

static bool eq(const char *a, const char *b) { return !strcmp(a, b); }

static const char *basename_of(const char *s) {
    const char *name = s;
    for (; *s; ++s) if (*s == '/' || *s == '\\') name = s + 1;
    return name;
}

static const char *extension(const char *s) {
    const char *ext = strrchr(basename_of(s), '.');
    return ext ? ext : "";
}

static bool source_path(const char *s) {
    const char *ext = extension(s);
    return eq(ext, ".clack") || eq(ext, ".cl") || eq(ext, ".rt") || eq(ext, ".rs");
}

static char *concat(Arena *a, const char *left, const char *right) {
    size_t n = strlen(left);
    char *s = arena_alloc(a, n + strlen(right) + 1);
    memcpy(s, left, n);
    strcpy(s + n, right);
    return s;
}

static char *join(Arena *a, const char *base, const char *name) {
    if (*name == '/'
#ifdef _WIN32
        || *name == '\\' || (*name && name[1] == ':')
#endif
       ) return arena_strdup(a, name);
    size_t cap = strlen(base) + strlen(name) + 2;
    char *s = arena_alloc(a, cap);
    clack_path_join_buf(base, name, s, cap);
    return s;
}

static char *parent_dir(Arena *a, const char *path) {
    size_t cap = strlen(path) + 3;
    char *dir = arena_alloc(a, cap);
    clack_dirname(path, dir, cap);
    return *dir ? dir : arena_strdup(a, ".");
}

static bool make_parent(Arena *a, const char *path) {
    const char *d = parent_dir(a, path);
    return clack_is_dir(d) || clack_mkdir_p(d);
}

static int complain(const char *msg, const char *arg) {
    fprintf(stderr, "clack: %s: %s\n", msg, arg);
    return 1;
}

static bool valid_name(const char *s) {
    if (!*s || *s == '-') return false;
    for (; *s; ++s) if (!isalnum((unsigned char)*s) && *s != '_' && *s != '-') return false;
    return true;
}

typedef struct Strings {
    const char **v;
    int n, cap;
} Strings;

static void add(Arena *a, Strings *list, const char *s) {
    if (list->n == list->cap) {
        list->cap = list->cap ? list->cap * 2 : 8;
        const char **v = arena_alloc(a, sizeof(*v) * list->cap);
        if (list->n) memcpy(v, list->v, sizeof(*v) * list->n);
        list->v = v;
    }
    list->v[list->n++] = s;
}

typedef struct Project {
    const char *root, *name, *entry, *crate;
    Strings flags, libs, sources, frameworks, packages, pkg_cflags, pkg_libs, pkg_versions, features;
    const char *release_version;  /* `version` in clack.toml */
    const char *manifest;
    PackageSet uses;             /* the packages it is built with; the first is the project itself */
    int own_sources;             /* the C sources after these are of packages, with the options of theirs, and the folder they may not leave: */
    const char **inside;
    const Strings **options;
    bool gpu;
} Project;

/* The manifest subset consists of plain strings and arrays of strings. Keep
 * flags as individual arguments; comments and commas within quotes are data. */
static bool parse_manifest(Arena *a, Project *p, const char *text, const char *target) {
    static const char *const systems[][2] = {{"macos_", "darwin"}, {"linux_", "linux"}, {"windows_", "windows"}};
    Strings ignored = {0};
    bool active = true, features = false;
    const char *s = text;
    while (*(s = clack_toml_space(s, true))) {
        if (*s == '[') {
            const char *end = s + strcspn(s, "\n]");
            if (*end != ']') return false;
            char *section = arena_strndup(a, s + 1, (size_t)(end - s - 1));
            features = eq(section, "features");
            active = features || eq(section, "package") || eq(section, "build") || eq(section, "ffi") || eq(section, "lib");
            s = end + strcspn(end, "\n");
            continue;
        }
        if (!active) { s += strcspn(s, "\n"); continue; }
        const char *k = s;
        s += strcspn(s, "\t =\r\n");
        char *key = arena_strndup(a, k, s - k);
        s = clack_toml_space(s, false);
        if (*s != '=') return false;
        s = clack_toml_space(s + 1, false);
        if (features && !eq(key, "default")) { s += strcspn(s, "\n"); continue; }  /* what a feature brings with it is not followed */
        const char **field = eq(key, "name") ? &p->name : eq(key, "entry") ? &p->entry :
                             eq(key, "version") ? &p->release_version : eq(key, "crate_type") ? &p->crate : NULL;
        /* `linux_c_sources` is `c_sources` for Linux alone, and so for each system and each list of the C side. */
        const char *list = key;
        bool here = true;
        for (size_t i = 0; i < COUNT(systems); ++i) {
            size_t n = strlen(systems[i][0]);
            if (!strncmp(key, systems[i][0], n)) { list = key + n; here = strstr(target, systems[i][1]) != NULL; }
        }
        Strings *values = NULL;
        if (features) values = &p->features;
        else if (eq(list, "c_flags")) values = &p->flags;
        else if (eq(list, "link_libs") || eq(key, "windows_libs")) values = &p->libs;
        else if (eq(list, "c_sources")) values = &p->sources;
        else if (eq(list, "pkg_config")) values = &p->packages;
        else if (eq(list, "frameworks")) { values = &p->frameworks; here = here && strstr(target, "darwin"); }
        /* Consume inactive arrays too: a foreign target's multiline list
         * must not turn into top-level keys, or enter the artifact key. */
        if (values && !here) values = &ignored;
        if (eq(key, "gpu")) {
            if (!strncmp(s, "true", 4)) { p->gpu = true; s += 4; }
            else if (!strncmp(s, "false", 5)) { p->gpu = false; s += 5; }
            else return false;
        } else if (field) {
            *field = clack_toml_string(a, &s);
            if (!*field || !**field) return false;
        } else if (values) {
            bool array = *s == '[';
            if (array) s = clack_toml_space(s + 1, true);
            while (!array || *s != ']') {
                const char *v = clack_toml_string(a, &s);
                if (!v || !*v) return false;
                if (values != &ignored) add(a, values, v);
                if (!array) break;
                s = clack_toml_space(s, true);
                if (*s != ',') break;
                s = clack_toml_space(s + 1, true);
            }
            if (array && *s++ != ']') return false;
        } else s += strcspn(s, "\n");
        s = clack_toml_space(s, false);
        if (*s && *s != '\n') return false;
    }
    return true;
}

static bool load_project(Arena *a, Project *p, const BuildRequest *r, const char *target) {
    const char *input = r->input_path ? r->input_path : ".";
    if (clack_is_dir(input)) {
        p->root = input;
        char *manifest = join(a, input, "clack.toml");
        size_t len;
        char *text = clack_read_file_all(manifest, &len);
        if (!text) { complain("cannot read manifest", manifest); return false; }
        p->manifest = arena_strdup(a, text);
        free(text);
        bool ok = parse_manifest(a, p, p->manifest, target);
        if (!ok || (p->name && !valid_name(p->name))) {
            complain("invalid project manifest", manifest); return false;
        }
        if (p->entry) p->entry = join(a, input, p->entry);
        else {
            const char *entries[] = { "src/main.clack", "src/main.cl", "src/main.rt", "src/lib.clack", "src/lib.cl" };
            for (size_t i = 0; i < COUNT(entries); ++i) {
                const char *candidate = join(a, input, entries[i]);
                if (clack_file_exists(candidate)) { p->entry = candidate; break; }
            }
        }
        if (!p->entry) { complain("missing src/main.clack, src/main.cl, src/main.rt or src/lib.clack", input); return false; }
        if (!p->crate && (eq(basename_of(p->entry), "lib.clack") || eq(basename_of(p->entry), "lib.cl"))) p->crate = "staticlib";
    } else {
        p->entry = input;
        p->root = parent_dir(a, input);
    }
    if (!source_path(p->entry)) { complain("expected a .cl, .rt or .rs entry", p->entry); return false; }
    if (!p->name) {
        const char *file = basename_of(p->entry);
        p->name = arena_strndup(a, file, strlen(file) - strlen(extension(file)));
        if (!*p->name || eq(p->name, ".") || eq(p->name, "..")) p->name = "main";
    }
    /* Resolve common directory flags relative to the manifest, even when the
     * caller builds a project from somewhere else. */
    for (int i = 0; i < p->flags.n; ++i) {
        const char *v = p->flags.v[i];
        if (!strncmp(v, "-I", 2) || !strncmp(v, "-L", 2)) {
            if (v[2]) p->flags.v[i] = concat(a, arena_strndup(a, v, 2), join(a, p->root, v + 2));
            else if (i + 1 < p->flags.n) { ++i; p->flags.v[i] = join(a, p->root, p->flags.v[i]); }
        }
    }
    if (r->crate_type) p->crate = r->crate_type;
    bool module = eq(target, "wasm32-unknown-unknown");  /* functions for a host: there is nothing that would call `main` */
    if (module && (r->test_mode || r->bench_mode)) return complain("tests and benchmarks need a system: use --target wasm32-wasi, not", target), false;
    if (module && p->crate && !eq(p->crate, "cdylib") && r->crate_type) return complain("a module for wasm32-unknown-unknown is a cdylib (a program with `main` needs --target wasm32-wasi), not a", p->crate), false;
    if (module) p->crate = "cdylib";
    if (!p->crate || r->test_mode || r->bench_mode) p->crate = "bin";
    if (clack_is_wasm(target) && eq(p->crate, "staticlib")) {
        if (r->crate_type) return complain("WebAssembly has no static libraries here: use --crate-type cdylib, not", p->crate), false;
        p->crate = "cdylib";
    }
    if (!eq(p->crate, "bin") && !eq(p->crate, "staticlib") && !eq(p->crate, "cdylib")) {
        complain("expected crate type bin, staticlib or cdylib", p->crate); return false;
    }
    return true;
}

/* What the C code of a package may ask of the compiler: only what changes the meaning of its own files. */
static bool package_option(const char *flag) {
    static const char *const starts[] = {"-D", "-U", "-I", "-std=", "-O", "-fno-", "-fvisibility", "-fwrapv", "-fsigned-char", "-funsigned-char", "-pthread", NULL};
    for (int i = 0; starts[i]; ++i) if (!strncmp(flag, starts[i], strlen(starts[i]))) return true;
    return !strncmp(flag, "-W", 2) && !strchr(flag, ',');
}
/* The packages the project names, and the C code that they bring. */
static bool load_packages(Arena *a, Project *p, const BuildRequest *r, const char *target, SourceSet *ss) {
    PackageOptions opt = {.offline = r->offline, .locked = r->locked};
    if (!p->manifest || !strstr(p->manifest, "[dependencies]")) return true;
    if (!clack_packages_load(a, p->root, p->manifest, &opt, ss, &p->uses)) return false;
    p->own_sources = p->sources.n;
    for (int i = 1; i < p->uses.n; ++i) {
        Package *k = &p->uses.v[i];
        Project of = {0};
        if (!parse_manifest(a, &of, k->manifest, target)) { complain("invalid clack.toml in package", k->name); return false; }
        if (!of.sources.n && !of.flags.n && !of.libs.n && !of.frameworks.n && !of.packages.n) continue;
        if (!clack_package_files(a, k)) return false;
        Strings *flags = arena_alloc(a, sizeof(*flags));
        *flags = (Strings){0};
        for (int n = 0; n < of.flags.n; ++n) {
            const char *flag = of.flags.v[n];
            if (!package_option(flag) || !flag[2]) { complain(concat(a, k->name, ": a package cannot set this C option"), flag); return false; }
            if (k->bundle && !strncmp(flag, "-I", 2) && !eq(flag + 2, ".") && !clack_package_path(flag + 2)) { complain(concat(a, k->name, ": this folder is not in the package"), flag); return false; }
            add(a, flags, strncmp(flag, "-I", 2) ? flag : concat(a, "-I", join(a, k->root, flag + 2)));
        }
        /* What is outside of a package is not in its hash. */
        for (int n = 0; k->bundle && n < of.sources.n; ++n) if (!clack_package_has(a, k, of.sources.v[n])) { complain(concat(a, k->name, ": this file is not in the package"), of.sources.v[n]); return false; }
        for (int n = 0; k->bundle && n < of.libs.n; ++n) if ((strchr(of.libs.v[n], '/') || eq(extension(of.libs.v[n]), ".a")) && !clack_package_has(a, k, of.libs.v[n])) { complain(concat(a, k->name, ": this file is not in the package"), of.libs.v[n]); return false; }
        int total = p->sources.n + of.sources.n;
        const Strings **all = arena_alloc(a, sizeof(*all) * (size_t)(total + 1));
        const char **inside = arena_alloc(a, sizeof(*inside) * (size_t)(total + 1));
        for (int n = 0; n < total; ++n) {
            all[n] = n < p->own_sources ? NULL : n < p->sources.n ? p->options[n] : flags;
            inside[n] = n < p->own_sources ? NULL : n < p->sources.n ? p->inside[n] : k->bundle ? k->root : NULL;
        }
        p->inside = inside;
        p->options = all;
        for (int n = 0; n < of.sources.n; ++n) add(a, &p->sources, join(a, k->root, of.sources.v[n]));
        for (int n = 0; n < of.libs.n; ++n) {
            const char *lib = of.libs.v[n];
            if (*lib == '-' && strncmp(lib, "-l", 2)) { complain(concat(a, k->name, ": a package cannot set this linker option"), lib); return false; }
            add(a, &p->libs, strchr(lib, '/') || eq(extension(lib), ".a") ? join(a, k->root, lib) : lib);
        }
        for (int n = 0; n < of.frameworks.n; ++n) add(a, &p->frameworks, of.frameworks.v[n]);
        for (int n = 0; n < of.packages.n; ++n) add(a, &p->packages, of.packages.v[n]);
    }
    return true;
}

static const char *const targets[] = {
    "aarch64-apple-darwin", "x86_64-apple-darwin",
    "x86_64-unknown-linux-gnu", "aarch64-unknown-linux-gnu",
    "x86_64-pc-windows-msvc", "aarch64-pc-windows-msvc",
    "x86_64-pc-windows-gnu", "aarch64-pc-windows-gnu",
    "wasm32-unknown-unknown", "wasm32-wasi"
};

static const char *resolve_target(const char *input) {
    if (!input || eq(input, "native") || eq(input, clack_default_target())) return clack_default_target();
    for (size_t i = 0; i < COUNT(targets); ++i) if (eq(input, targets[i])) return targets[i];
    if (eq(input, "arm64-apple-darwin")) return targets[0];
    if (eq(input, "x86_64-linux-gnu")) return targets[2];
    if (eq(input, "aarch64-linux-gnu")) return targets[3];
    if (eq(input, "wasm32") || eq(input, "wasm32-unknown")) return targets[8];
    if (eq(input, "wasi") || eq(input, "wasm32-wasip1")) return targets[9];
    return NULL;
}

static const char *find_cc(const char *target, char *version) {
    const char *cc = getenv("CC"), *args[24];
    if (clack_is_wasm(target)) {
        const WasmTools *t = clack_wasm_tools();
        snprintf(version, VERSION_CAP, "%s", t->said);
        return t->ld ? t->cc : NULL;
    }
    if (cc && *cc) return clack_cc_identity(cc, version, VERSION_CAP, NULL, NULL) || clack_cc_version(cc, version, VERSION_CAP) ? cc : NULL;
    /* For another system first the gcc that is made for it: it has the system's headers and libraries, which clang has not. */
    const char *options[] = {
        eq(target, clack_default_target()) ? NULL : eq(target, "x86_64-pc-windows-gnu") ? "x86_64-w64-mingw32-gcc" : eq(target, "aarch64-pc-windows-gnu") ? "aarch64-w64-mingw32-gcc" :
            eq(target, "x86_64-unknown-linux-gnu") ? "x86_64-linux-gnu-gcc" : eq(target, "aarch64-unknown-linux-gnu") ? "aarch64-linux-gnu-gcc" : NULL,
#ifdef _WIN32
        "cl",
#endif
        "clang", "cc", "gcc"
    };
    for (size_t i = 0; i < COUNT(options); ++i) {
        if (options[i] && (clack_cc_identity(options[i], version, VERSION_CAP, NULL, NULL) || clack_cc_version(options[i], version, VERSION_CAP)) &&
            clack_cc_args(args, options[i], version, target, 0, false) >= 0) return options[i];
    }
    return NULL;
}

static const char *artifact_path(Arena *a, const BuildRequest *r, const Project *p, const char *target) {
    if (r->output_path) return r->output_path;
    bool win = strstr(target, "windows") != NULL;
    const char *name = p->name;
    if (r->test_mode) name = concat(a, name, "-tests");
    if (r->bench_mode) name = concat(a, name, "-bench");
    if (clack_is_wasm(target)) name = concat(a, name, ".wasm");
    else if (eq(p->crate, "bin")) {
        if (win) name = concat(a, name, ".exe");
    } else {
        bool msvc = win && strstr(target, "msvc");
        if (!win || (!msvc && eq(p->crate, "staticlib"))) name = concat(a, "lib", name);
        name = concat(a, name, eq(p->crate, "staticlib") ? (msvc ? ".lib" : ".a") :
                      win ? ".dll" : strstr(target, "darwin") ? ".dylib" : ".so");
    }
    if (r->test_mode || r->bench_mode) {
        char cas_root[PATH_CAP];
        clack_cas_root(cas_root, sizeof(cas_root));
        char *dir = join(a, arena_strdup(a, cas_root), "runs");
        return join(a, dir, name);
    }
    char *dir = join(a, p->root, ".clack-out");
    if (!eq(target, clack_default_target())) dir = join(a, dir, target);
    return join(a, dir, name);
}

/* Each build owns a private scratch directory next to its destination. */
enum { QUICK_CAP = 16 * 1024 };  /* bytes of C for which starting fast counts for more than compiling fast */
typedef struct Build {
    Arena arena;
    SourceSet ss;
    DiagList diags;
    Project project;
    SemaProgram sema;
    MirProgram mir;
    VerifyReport proofs;
    bool whole;  /* see once_more */
    StrBuf c, h;
    StrBuf wasm;  /* what a WebAssembly module gives and takes, see wasm_glue.h */
    struct CUnits units;  /* the parts of a long program; none when it is compiled as one */
    const BuildRequest *req;
    const char *target, *cc, *output;
    const char *quick;               /* a compiler that starts faster than `cc`, for a program where that is what counts */
    char compiler_sha[65], binary_sha[65], version[VERSION_CAP], quick_version[VERSION_CAP];
    char scratch[PATH_CAP], runtime[PATH_CAP];
    const char *outside, *reader;    /* a file of a package that reads one which is not in it */
    char mod_libs[CLACK_RT_MOD_COUNT][PATH_CAP]; /* optional runtime archives, "" if unused */
    unsigned mods;                               /* which of them are ready */
    LinkInput prebuilt[CLACK_RT_MOD_COUNT + 2];  /* the runtime inside the compiler, after a place for the program itself */
    int prebuilt_count;                          /* 0: this build does not link by itself */
    Strings temps;
    const char *store_path, *store_symbols, *symbols;
    char key[65];
    char question[65];  /* what was asked for, without what the sources say; "" where the answer cannot be remembered */
    bool sliced;        /* a test program with only what the tests that are left reach; when it does not build, the whole one is made */
    BuildFacts facts;
    const char *linker_used;
    const char *pgo_gen; /* internal: profile output path during --pgo-train instrumentation */
} Build;

static char *facts_dup(const char *t) {
    if (!t) return NULL;
    size_t n = strlen(t) + 1;
    char *r = malloc(n);
    if (!r) abort();
    return memcpy(r, t, n);
}

void clack_facts_init(BuildFacts *f) { *f = (BuildFacts){.current_fn = -1}; }

void clack_facts_free(BuildFacts *f) {
    if (!f) return;
    for (int i = 0; i < f->fn_count; ++i) {
        FnFact *fn = &f->fns[i];
        free(fn->name); free(fn->file);
        for (int j = 0; j < fn->pass_count; ++j) free(fn->passes[j]);
        free(fn->passes);
        for (int j = 0; j < fn->refusal_count; ++j) {
            free(fn->refusals[j].pass);
            free(fn->refusals[j].reason);
        }
        free(fn->refusals);
    }
    free(f->fns);
    *f = (BuildFacts){.current_fn = -1};
}

int clack_facts_begin_fn(BuildFacts *f, const char *name, const char *file, uint32_t line) {
    if (!f) return -1;
    if (f->fn_count == f->fn_cap) {
        f->fn_cap = f->fn_cap ? f->fn_cap * 2 : 16;
        f->fns = realloc(f->fns, (size_t)f->fn_cap * sizeof(FnFact));
        if (!f->fns) abort();
    }
    int idx = f->fn_count++;
    f->fns[idx] = (FnFact){
        .name = facts_dup(name ? name : "<anon>"),
        .file = facts_dup(file ? file : ""),
        .line = line
    };
    f->current_fn = idx;
    return idx;
}

void clack_facts_end_fn(BuildFacts *f, int idx, size_t c_bytes) {
    if (!f || idx < 0 || idx >= f->fn_count) return;
    f->fns[idx].c_bytes = c_bytes;
    if (f->current_fn == idx) f->current_fn = -1;
}

void clack_facts_add_pass(BuildFacts *f, const char *pass) {
    if (!f || f->current_fn < 0 || f->current_fn >= f->fn_count || !pass) return;
    FnFact *fn = &f->fns[f->current_fn];
    if (fn->pass_count == fn->pass_cap) {
        fn->pass_cap = fn->pass_cap ? fn->pass_cap * 2 : 4;
        fn->passes = realloc(fn->passes, (size_t)fn->pass_cap * sizeof(char *));
        if (!fn->passes) abort();
    }
    fn->passes[fn->pass_count++] = facts_dup(pass);
}

void clack_facts_add_refusal(BuildFacts *f, const char *pass, const char *reason) {
    if (!f || f->current_fn < 0 || f->current_fn >= f->fn_count || !pass) return;
    FnFact *fn = &f->fns[f->current_fn];
    const char *rsn = reason ? reason : "unspecified";
    for (int i = 0; i < fn->refusal_count; ++i)
        if (!strcmp(fn->refusals[i].pass, pass) && !strcmp(fn->refusals[i].reason, rsn)) return;
    if (fn->refusal_count == fn->refusal_cap) {
        fn->refusal_cap = fn->refusal_cap ? fn->refusal_cap * 2 : 4;
        fn->refusals = realloc(fn->refusals, (size_t)fn->refusal_cap * sizeof(PassRefusal));
        if (!fn->refusals) abort();
    }
    fn->refusals[fn->refusal_count++] = (PassRefusal){
        .pass = facts_dup(pass),
        .reason = facts_dup(reason ? reason : "unspecified")
    };
}

void clack_facts_add_check(BuildFacts *f, bool elided) {
    if (!f || f->current_fn < 0 || f->current_fn >= f->fn_count) return;
    if (elided) ++f->fns[f->current_fn].checks_elided;
    else ++f->fns[f->current_fn].checks_kept;
}

static char *temp_path(Build *b, const char *leaf) {
    char *path = join(&b->arena, b->scratch, leaf);
    add(&b->arena, &b->temps, path);
    return path;
}

/* The module's object is published beside its archive (see cas.c). */
static char *mod_object(Build *b, int i) {
    Arena *a = &b->arena;
    return join(a, parent_dir(a, b->mod_libs[i]), concat(a, concat(a, "clack_", clack_runtime_mod_name(i)), ".o"));
}

static void cleanup_build(Build *b) {
    for (int i = 0; i < b->temps.n; ++i) remove(b->temps.v[i]);
    if (*b->scratch) {
        if (b->req->no_cache && !clack_is_wasm(b->target)) {  /* that runtime is not of this build alone */
            for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i) {
                if (!*b->mod_libs[i]) continue;
                char *dir = parent_dir(&b->arena, b->mod_libs[i]);
                remove(b->mod_libs[i]);
                remove(mod_object(b, i));
                remove(join(&b->arena, dir, "clack_rt.h"));
                rmdir(dir);
            }
            if (*b->runtime) {
                char *dir = parent_dir(&b->arena, b->runtime);
                remove(b->runtime);
                remove(join(&b->arena, dir, "clack_rt.h"));
                rmdir(dir);
            }
            remove(join(&b->arena, b->scratch, ".clack.lock"));
        }
        rmdir(b->scratch);
    }
    sb_free(&b->c);
    for (int i = 0; i < b->units.n; ++i) sb_free(&b->units.v[i]);
    free(b->units.v);
    sb_free(&b->h);
    sb_free(&b->wasm);
    clack_facts_free(&b->facts);
    diag_free(&b->diags);
    sourceset_free(&b->ss);
    arena_free(&b->arena);
}

/* What `#[cfg]`, `cfg!` and `env!("CARGO_..")` answer with. */
static void configure(Build *b) {
    const BuildRequest *r = b->req;
    Project *p = &b->project;
    const char *on = r->features ? r->features : "";
    for (int i = 0; i < p->features.n; ++i) on = concat(&b->arena, concat(&b->arena, on, ","), p->features.v[i]);
    const char *root = *p->root ? p->root : ".";
    char cwd[PATH_CAP];
    if (*root != '/' && !(*root && root[1] == ':') && clack_cwd(cwd, sizeof(cwd))) root = eq(root, ".") ? arena_strdup(&b->arena, cwd) : join(&b->arena, cwd, root);
    clack_cfg = (ClackCfg){.target = b->target, .features = on, .pkg_name = p->name, .pkg_version = p->release_version ? p->release_version : "0.0.0",
                           .pkg_dir = root, .test = r->test_mode, .given = r->contracts, .release = r->release, .whole = b->whole || r->whole};
}

static bool analyze_as_written(Build *b) {
    configure(b);
    Arena *a = &b->arena;
    const char *path = b->project.entry;
    int id = sourceset_load(&b->ss, path);
    if (id < 0) { complain("cannot read source", path); return false; }
    SourceFile *root = &b->ss.files[id];
    if (b->req->eval_source) { root->shown = "<eval>"; root->from_eval_arg = b->req->eval_from_arg; }
    bool rust = root->is_rust_dialect || eq(extension(path), ".rs");
    TokenList tokens = {0};
    if (!clack_lex_file(a, &b->ss, id, rust, &tokens, &b->diags)) { clack_token_list_free(&tokens); return false; }
    clack_cfg.file = b->ss.files[id].path;
    clack_exports_of(a, &b->ss, &b->project.uses, path);
    ModuleAst *mod = clack_parse(a, &tokens, id, b->project.name, &b->diags);
    clack_token_list_free(&tokens);
    if (!mod || b->diags.error_count) return false;
    mod->rust_dialect |= rust;
    clack_says_why(a, mod, &b->diags);
    if (!clack_sema_check(a, &b->ss, mod, parent_dir(a, path), &b->project.uses, &b->sema, &b->diags) ||
        b->diags.error_count) return false;
    if (!clack_build_and_check_mir(a, &b->sema, &b->mir, &b->diags) || b->diags.error_count) return false;
    clack_generics_checked(a, &b->sema, &b->mir, b->req->verify_strict, &b->diags);
    return clack_verify_mir(a, &b->sema, &b->mir, b->req->verify_strict, &b->proofs, &b->diags)
           && !b->diags.error_count;
}

/* Most small programs do without the stage that works out every type (generic.c), and are built faster for it. One where a type is not known
 * without it, or a method that is written in Clack is called on something nobody took for a text, goes through it after all. If that finds
 * fault, too, what was said first stands. */
bool clack_about_types(const char *code) { return eq(code, "CL3003") || eq(code, "CL3009") || eq(code, "CL6001"); }
static bool once_more(Build *b, DiagList *was) {
    if (b->whole || b->sema.whole) return false;
    const char *first = NULL;
    for (int i = 0; i < b->diags.count && !first; ++i) if (b->diags.items[i].level == DIAG_ERROR) first = b->diags.items[i].code;
    if (!first) return false;  /* it did not get as far as the types: there is no such file */
    if (!clack_about_types(first)) return false;
    *was = b->diags; diag_init(&b->diags);
    b->sema = (SemaProgram){0}; b->mir = (MirProgram){0}; b->proofs = (VerifyReport){0}; b->whole = true;
    return true;
}
static bool settled(Build *b, DiagList *was, bool ok) {
    if (ok) diag_free(was); else { diag_free(&b->diags); b->diags = *was; }
    return ok;
}

static bool analyze(Build *b) {
    DiagList was;
    bool ok = analyze_as_written(b);
    if (!ok && once_more(b, &was)) ok = settled(b, &was, analyze_as_written(b));
    clack_generic_names(&b->arena, &b->diags);
    return ok;
}

static struct ClackTests *tests_fresh(struct TestRun *t);
/* For WebAssembly: what the module cannot do is refused here, and its loader is written. */
static bool wasm_ready(Build *b) {
    const char *told = b->wasm.data && b->wasm.len ? b->wasm.data : "", *loader = b->req->loader_out_path;
    Arena *a = &b->arena;
    if (!clack_wasm_allowed(a, &b->ss, b->target, b->c.data, &b->diags)) return false;
    if (eq(b->project.crate, "cdylib") && !strstr(told, "module\t")) {
        complain("the module would have no function for its host; write `#[no_mangle] pub extern \"C\" fn ..`, or build a program with `main` for wasm32-wasi", b->project.entry); return false;
    }
    if (!loader) return true;
    static const char *const taken[] = {"instance", "then"};
    for (int i = 0; i < 2; ++i) if (strstr(told, concat(a, "module\t", concat(a, taken[i], "\t")))) {
        complain(i ? "a function `then` makes a promise of what the loader gives; give it another name with #[export_name = \"..\"]" : "the loader gives the module itself as `instance`; give the function another name with #[export_name = \"..\"]", loader); return false;
    }
    if (!eq(b->project.crate, "cdylib")) { complain("--emit-loader is for a module of functions (wasm32-unknown-unknown); a program is started by its host", loader); return false; }
    const char *ext = extension(loader), *wasm = basename_of(b->output);
    if (!eq(ext, ".mjs") && !eq(ext, ".js")) { complain("the loader is JavaScript, so its name ends in .mjs or .js", loader); return false; }
    const char *types = concat(a, arena_strndup(a, loader, strlen(loader) - strlen(ext)), eq(ext, ".mjs") ? ".d.mts" : ".d.ts");
    bool ok = make_parent(a, loader);
    for (int i = 0; ok && i < 2; ++i) {
        StrBuf s = {0};
        clack_wasm_loader(a, told, wasm, i, &s);
        ok = clack_write_file_atomic(i ? types : loader, s.data, s.len);
        sb_free(&s);
    }
    return ok || (complain("cannot write loader", loader), false);
}
/* Whether C beside the program knows Clack's types and calls free() or realloc() itself, and not only clack_free(). */
static bool frees_itself(Build *b) {
    static const char *const calls[] = {"free", "realloc"};
    bool does = false;
    for (int i = 0; i < b->project.sources.n && !does; ++i) {
        size_t len; char *text_ = clack_read_file_all(join(&b->arena, b->project.root, b->project.sources.v[i]), &len);
        if (!text_) continue;
        if (strstr(text_, "ClackString") || strstr(text_, "ClackVec") || strstr(text_, "clack_rt.h"))
            for (size_t k = 0; k < COUNT(calls); ++k) for (const char *at = text_; !does && (at = strstr(at, calls[k])); ++at)
                does = !(at > text_ && (isalnum((unsigned char)at[-1]) || at[-1] == '_')) && !(isalnum((unsigned char)at[strlen(calls[k])]) || at[strlen(calls[k])] == '_');
        free(text_);
    }
    return does;
}
static bool generate_as_known(Build *b) {
    const BuildRequest *r = b->req;
    CodegenOpts opts = {
        .emit_line_directives = true,
        .emit_test_runner = r->test_mode,
        .emit_bench_runner = r->bench_mode,
        .system_heap = !clack_is_wasm(b->target) && (!eq(b->project.crate, "bin") || frees_itself(b)),
        .contracts = r->contracts,
        .tests = r->tests ? tests_fresh(r->tests) : NULL,
        .emit_c_header = r->header_out_path != NULL,
        .release_mode = r->release,
        .staticlib_mode = !eq(b->project.crate, "bin"),
        .header_out_path = r->header_out_path,
        .source_root = r->release ? b->project.root : NULL,
        .wasm = clack_is_wasm(b->target) ? &b->wasm : NULL,
        .units = r->check_only || b->symbols || clack_is_wasm(b->target) || clack_is_msvc(b->cc) ? NULL : &b->units,
        .opt_size = r->opt_size,
        .disable_opts = r->no_opt,
        .gpu = r->gpu || b->project.gpu,
        .facts = r->facts_path ? &b->facts : NULL
    };
    if (r->facts_path) { clack_facts_free(&b->facts); clack_facts_init(&b->facts); }
    b->wasm.len = 0;
    if (!clack_codegen_c(&b->sema, &b->mir, &b->ss, &opts, &b->c, &b->h, &b->diags) ||
        b->diags.error_count) return false;
    if (opts.wasm && !wasm_ready(b)) return false;
    if (r->header_out_path && (!make_parent(&b->arena, r->header_out_path) ||
        !clack_write_file_atomic(r->header_out_path, b->h.data, b->h.len))) {
        complain("cannot write header", r->header_out_path); return false;
    }
    return true;
}

static bool generate(Build *b) {
    DiagList was;
    if (generate_as_known(b)) return true;
    if (!once_more(b, &was)) { clack_generic_names(&b->arena, &b->diags); return false; }
    sb_free(&b->c); sb_init(&b->c); sb_free(&b->h); sb_init(&b->h);
    for (int i = 0; i < b->units.n; ++i) sb_free(&b->units.v[i]);
    b->units.n = 0;
    bool ok = settled(b, &was, analyze_as_written(b) && generate_as_known(b));
    clack_generic_names(&b->arena, &b->diags);
    return ok;
}

static int tool(Build *b, const char **argv, int n, bool quiet) {
    argv[n] = NULL;
    StrBuf text;
    sb_init(&text);
    int rc = clack_spawn(argv, &text, true, b->req->verbose);
    if (quiet && rc && !b->req->verbose) { sb_free(&text); return rc; }
    if (text.len && (rc || b->req->verbose)) fwrite(text.data, 1, text.len, stderr);
    sb_free(&text);
    if (rc) fprintf(stderr, "clack: %s exited with status %d (target %s)\n", argv[0], rc, b->target);
    return rc;
}

/* The same for several at once. */
static bool tools(Build *b, const char ***argv, int n, bool quiet) {
    StrBuf *said = calloc((size_t)n + 1, sizeof(*said));
    int *status = calloc((size_t)n + 1, sizeof(*status)), failed = 0;
    if (!said || !status) { fputs("clack: out of memory\n", stderr); exit(1); }
    clack_spawn_all((const char *const *const *)argv, n, said, status, b->req->verbose);
    for (int i = 0; i < n; ++i) {
        failed += status[i] != 0;
        if (said[i].len && (b->req->verbose || (status[i] && !quiet))) fwrite(said[i].data, 1, said[i].len, stderr);
        if (status[i] && (!quiet || b->req->verbose)) fprintf(stderr, "clack: %s exited with status %d (target %s)\n", argv[i][0], status[i], b->target);
        sb_free(&said[i]);
    }
    free(said); free(status);
    return !failed;
}
/* The generated program as one file, or in parts: `program.c`, or `part0.c` and so on. */
static int program_parts(const Build *b) { return b->units.n ? b->units.n : 1; }
static const char *program_part(Build *b, int i, const char *ext) {
    char name[64] = "program";
    if (b->units.n) snprintf(name, sizeof(name), "part%d", i);
    return temp_path(b, concat(&b->arena, concat(&b->arena, name, "."), ext));
}

/* pkg-config emits quoted, shell-style words. Decode quoting only: the
 * manifest and tool output are never evaluated as shell commands. */
static bool pkg_flags(Build *b, const char *mode, Strings *flags) {
    Arena *a = &b->arena;
    Strings *pkgs = &b->project.packages;
    const char **argv = arena_alloc(a, (pkgs->n + 3) * sizeof(*argv));
    const char *tool_path = getenv("PKG_CONFIG");
    argv[0] = tool_path && *tool_path ? tool_path : "pkg-config";
    argv[1] = mode;
    for (int i = 0; i < pkgs->n; ++i) {
        if (pkgs->v[i][0] == '-') { complain("invalid pkg-config module", pkgs->v[i]); return false; }
        argv[i + 2] = pkgs->v[i];
    }
    argv[pkgs->n + 2] = NULL;
    StrBuf text = {0};
    bool ok = clack_spawn(argv, &text, false, b->req->verbose) == 0;
    const char *s = text.data ? text.data : "";
    while (ok && *s) {
        while (isspace((unsigned char)*s)) ++s;
        if (!*s) break;
        StrBuf word = {0};
        char quote = 0;
        while (*s && (quote || !isspace((unsigned char)*s))) {
            char c = *s++;
            if (c == quote) { quote = 0; continue; }
            if (!quote && (c == '\'' || c == '"')) { quote = c; continue; }
            if (c == '\\' && quote != '\'') {
                if (!*s) { ok = false; break; }
                c = *s++;
            }
            sb_push_char(&word, c);
        }
        if (quote) ok = false;
        if (word.len) add(a, flags, arena_strdup(a, word.data));
        sb_free(&word);
    }
    sb_free(&text);
    if (!ok) complain("cannot resolve native dependencies via pkg-config", mode);
    return ok;
}

/* `#![windows_subsystem = "windows"]`, as in Rust: Windows opens no console for the program. */
static bool no_console(Build *b) {
    const ModuleAst *m = b->sema.module_count ? b->sema.modules[0] : NULL;
    for (int i = 0; m && i < m->inner_attr_count; ++i)
        if (eq(m->inner_attrs[i].name, "windows_subsystem") && m->inner_attrs[i].arg && strstr(m->inner_attrs[i].arg, "windows")) return true;
    return false;
}

/* Append everything a link needs after the program's own objects. Runtime
 * modules precede the core archive they depend on; a group makes the order
 * among the archives irrelevant to single-pass linkers. */
static int link_inputs(Build *b, const char **argv, int n, bool mods, bool darwin, bool windows,
                       bool msvc, bool shared) {
    Arena *a = &b->arena;
    Project *p = &b->project;
    bool msvc_abi = msvc || strstr(b->target, "windows-msvc") != NULL;
    bool group = mods && !msvc_abi && !darwin;
    if (group) argv[n++] = "-Wl,--start-group";
    for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i) if (*b->mod_libs[i]) argv[n++] = b->mod_libs[i];
    argv[n++] = b->runtime;
    if (group) argv[n++] = "-Wl,--end-group";
    for (int k = 0; k < p->libs.n; ++k) {
        const char *lib = p->libs.v[k];
        if (strchr(lib, '/') || strchr(lib, '\\') || eq(extension(lib), ".a")) argv[n++] = join(a, p->root, lib);
        else if (*lib == '-' || eq(extension(lib), ".lib")) argv[n++] = lib;
        else argv[n++] = msvc_abi ? concat(a, lib, ".lib") : concat(a, "-l", lib);
    }
    for (int k = 0; k < p->pkg_libs.n; ++k) argv[n++] = p->pkg_libs.v[k];
    for (int k = 0; k < p->frameworks.n; ++k) {
        argv[n++] = "-framework";
        argv[n++] = p->frameworks.v[k];
    }
    bool sim = b->mods & CLACK_RT_MOD_SIM, http = b->mods & CLACK_RT_MOD_HTTP, net = b->mods & CLACK_RT_MOD_NET, thread = b->mods & CLACK_RT_MOD_THREAD, gpu = b->mods & CLACK_RT_MOD_GPU, ml = b->mods & CLACK_RT_MOD_ML;
    if (http) argv[n++] = !windows ? "-lcurl" : msvc_abi ? "winhttp.lib" : "-lwinhttp";
    if (windows && !msvc_abi) {
        /* What the runtime calls of the system; the linker takes only what is used. */
        argv[n++] = "-lws2_32"; argv[n++] = "-lbcrypt"; argv[n++] = "-lwinpthread";
        if (no_console(b)) argv[n++] = "-Wl,--subsystem,windows";
    } else if ((http || net) && windows) argv[n++] = "ws2_32.lib";
    if ((http || thread || gpu || ml) && !msvc_abi && !windows) argv[n++] = "-pthread";
    if (sim && !darwin && !windows) argv[n++] = "-ldl";  /* a part of the C library only since glibc 2.34 */
    if (b->req->strip_binary && !msvc_abi && !shared) {
        argv[n++] = darwin ? "-Wl,-x" : "-Wl,-s";
    }
    if (!msvc_abi) argv[n++] = "-lm";
    if (msvc && shared) {
        argv[n++] = "/link";
        argv[n++] = concat(a, "/IMPLIB:", temp_path(b, "import.lib"));
        temp_path(b, "import.exp");
    }
    return n;
}

/* Nothing but the runtime's own header gives the program names, so the short form of it is enough. A header that the options or
 * the environment bring in may count on the system's. */
static bool lean(Build *b) {
    return !b->project.flags.n && !b->project.pkg_cflags.n && !getenv("CPATH") && !getenv("C_INCLUDE_PATH");
}

static int unit_options(Build *, const char **, int, const char *, int);
/* The folder a build works in has another name every time, and is gone afterwards: debugging information does not name it. */
static int unnamed(Build *b, const char **argv, int n) {
    if (b->units.n && !strstr(b->version, "clang")) argv[n++] = "-w";  /* gcc has no name for its word on a `static` function in one that is there to be copied in */
    argv[n++] = concat(&b->arena, concat(&b->arena, "-ffile-prefix-map=", b->scratch), "=clack");
    if (!strncmp(b->scratch, "./", 2)) argv[n++] = concat(&b->arena, concat(&b->arena, "-ffile-prefix-map=", b->scratch + 2), "=clack");  /* as clang writes it */
    return n;
}
static bool native_compile(Build *b, const char *result, const char *rt_dir,
                           const char **sources, int opt) {
    Arena *a = &b->arena;
    Project *p = &b->project;
    bool archive = eq(p->crate, "staticlib"), shared = eq(p->crate, "cdylib");
    bool msvc = clack_is_msvc(b->cc);
    int parts = program_parts(b), count = parts + p->sources.n;
    const char **objects = arena_alloc(a, count * sizeof(*objects)), ***jobs = arena_alloc(a, count * sizeof(*jobs));
    size_t capacity = 64u + count + p->flags.n + p->libs.n + 2u * p->frameworks.n +
                      p->pkg_cflags.n + p->pkg_libs.n;
    const char **argv = arena_alloc(a, capacity * sizeof(*argv));
    bool darwin = strstr(b->target, "darwin") != NULL, windows = strstr(b->target, "windows") != NULL, wasm = clack_is_wasm(b->target);
    bool mods = false;
    for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i) mods |= *b->mod_libs[i] != 0;
    /* A pure Clack executable is one translation unit: let the C driver
     * compile and link it in a single process. On Darwin the debug map would
     * name the driver's deleted temporary object (and make clang run
     * dsymutil), so builds that install symbols keep the two-step path. */
    bool one_shot = parts == 1 && !p->sources.n && !archive && !shared && !msvc && !wasm && !b->symbols;
    if (one_shot) {
        int n = clack_cc_args(argv, b->cc, b->version, b->target, opt, true), m = 0;
        if (n < 0) return false;
        for (int k = 0; k < n; ++k) if (!darwin || !eq(argv[k], "-g")) argv[m++] = argv[k];
        n = m;
        argv[n++] = concat(a, "-I", rt_dir);
        if (lean(b)) argv[n++] = "-DCLACK_LEAN";
        if (b->pgo_gen) argv[n++] = concat(a, "-fprofile-instr-generate=", b->pgo_gen);
        if (b->req->pgo_use) {
            argv[n++] = concat(a, "-fprofile-instr-use=", b->req->pgo_use);
            argv[n++] = "-Wno-profile-instr-out-of-date";
            argv[n++] = "-Wno-profile-instr-unprofiled";
        }
        n = unnamed(b, argv, n);
        for (int k = 0; k < p->flags.n; ++k) argv[n++] = p->flags.v[k];
        for (int k = 0; k < p->pkg_cflags.n; ++k) argv[n++] = p->pkg_cflags.v[k];
        argv[n++] = "-o";
        argv[n++] = result;
        argv[n++] = sources[0];
        n = link_inputs(b, argv, n, mods, darwin, windows, false, false);
        return !tool(b, argv, n, b->sliced);
    }
    for (int k = 0; k < count; ++k) {
        int i = k < parts ? 0 : k - parts + 1;  /* 0: the program, or a part of it */
        const char *source = i ? sources[i] : program_part(b, k, "c");
        char name[64];
        snprintf(name, sizeof(name), "unit%d.%s", k, msvc ? "obj" : "o");
        objects[k] = temp_path(b, name);
        argv = jobs[k] = arena_alloc(a, capacity * sizeof(*argv));
        int n = unit_options(b, argv, i, rt_dir, opt);
        if (n < 0) return false;
        /* `__FILE__` in a C source is its name in the project, not that of our copy, nor where the project is. */
        if (i && !msvc) {
            if (*p->root == '/') argv[n++] = concat(a, concat(a, "-ffile-prefix-map=", p->root), "=.");
            argv[n++] = concat(a, concat(a, concat(a, "-ffile-prefix-map=", sources[i]), "="), p->sources.v[i - 1]);
        }
        argv[n++] = msvc ? "/c" : "-c";
        argv[n++] = source;
        if (msvc) argv[n++] = concat(a, "/Fo", objects[k]);
        else { argv[n++] = "-o"; argv[n++] = objects[k]; }
        argv[n] = NULL;
    }
    if (!tools(b, jobs, count, b->sliced)) return false;
    if (wasm) {
        const char **libs = arena_alloc(a, ((size_t)p->libs.n + 1) * sizeof(*libs));
        for (int k = 0; k < p->libs.n; ++k) libs[k] = strchr(p->libs.v[k], '/') || eq(extension(p->libs.v[k]), ".a") ? join(a, p->root, p->libs.v[k]) : *p->libs.v[k] == '-' ? p->libs.v[k] : concat(a, "-l", p->libs.v[k]);
        return clack_wasm_link(a, b->target, rt_dir, objects, count, libs, p->libs.n, b->wasm.len ? b->wasm.data : "", temp_path(b, "host.txt"), b->req->release || b->req->strip_binary, opt, b->req->verbose, result);
    }
    argv = arena_alloc(a, capacity * sizeof(*argv));
    int n = 0;
    if (archive) {
        /* Seed with the runtime archive to include its object, not a nested archive. */
        argv[n++] = clack_archiver(b->cc);
        if (msvc) {
            argv[n++] = "/nologo";
            argv[n++] = concat(a, "/OUT:", result);
            argv[n++] = b->runtime;
        } else {
            if (!clack_copy_file(b->runtime, result)) return false;
            argv[n++] = "rcs";
            argv[n++] = result;
        }
        /* MSVC lib merges archives; ar needs each module's object. */
        for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i)
            if (*b->mod_libs[i]) argv[n++] = msvc ? b->mod_libs[i] : mod_object(b, i);
    } else {
        n = clack_cc_args(argv, b->cc, b->version, b->target, opt, true);
        if (n < 0) return false;
        if (shared) {
            argv[n++] = msvc ? "/LD" : strstr(b->target, "darwin") ? "-dynamiclib" : "-shared";
            /* A dylib's install name must never reference our scratch directory. */
            if (strstr(b->target, "darwin"))
                argv[n++] = concat(a, "-Wl,-install_name,@rpath/", basename_of(b->output));
        }
        if (b->pgo_gen && !msvc) argv[n++] = concat(a, "-fprofile-instr-generate=", b->pgo_gen);
        if (msvc) argv[n++] = concat(a, "/Fe:", result);
        else { argv[n++] = "-o"; argv[n++] = result; }
        for (int k = 0; k < p->flags.n; ++k) argv[n++] = p->flags.v[k];
    }
    for (int i = 0; i < count; ++i) argv[n++] = objects[i];
    if (!archive) n = link_inputs(b, argv, n, mods, darwin, windows, msvc, shared);
    return tool(b, argv, n, b->sliced) == 0;
}

static void key_part(StrBuf *buf, const char *s) {
    sb_printf(buf, "%zu:", strlen(s));
    sb_push_str(buf, s);
}

/* Where the linker looks for libraries besides the system folders: the project's own options and the variables it reads.
 * What pkg-config names is covered by the package's version instead. */
static Strings library_folders(Build *b) {
    static const char *const vars[] = {"LIBRARY_PATH", "LIB"};
    Arena *a = &b->arena;
    Strings out = {0};
    const Strings *options[] = {&b->project.flags, &b->project.libs};
    for (size_t o = 0; o < COUNT(options); ++o) for (int k = 0; k < options[o]->n; ++k) {
        const char *flag = options[o]->v[k];
        if (strncmp(flag, "-L", 2)) continue;
        if (flag[2]) add(a, &out, flag + 2);
        else if (k + 1 < options[o]->n) add(a, &out, options[o]->v[++k]);
    }
#ifdef _WIN32
    const char *between = ";";
#else
    const char *between = ":";
#endif
    for (size_t v = 0; v < COUNT(vars); ++v) for (const char *at = getenv(vars[v]); at; ) {
        size_t len = strcspn(at, between);
        add(a, &out, len ? arena_strndup(a, at, len) : ".");
        at = at[len] ? at + len + 1 : NULL;
    }
    return out;
}

/* The compiler options for one unit: the generated program (0) or a C source of the project, with the folder it came from. */
static int unit_options(Build *b, const char **argv, int unit, const char *rt_dir, int opt) {
    Arena *a = &b->arena;
    Project *p = &b->project;
    bool msvc = clack_is_msvc(b->cc);
    int n = clack_cc_args(argv, b->cc, b->version, b->target, opt, false);
    if (n < 0) return -1;
    argv[n++] = concat(a, msvc ? "/I" : "-I", rt_dir);
    if (!unit && !msvc && !clack_is_wasm(b->target) && lean(b)) argv[n++] = "-DCLACK_LEAN";
    if (!unit && !msvc && b->pgo_gen) argv[n++] = concat(a, "-fprofile-instr-generate=", b->pgo_gen);
    if (!unit && !msvc && b->req->pgo_use) {
        argv[n++] = concat(a, "-fprofile-instr-use=", b->req->pgo_use);
        argv[n++] = "-Wno-profile-instr-out-of-date";
        argv[n++] = "-Wno-profile-instr-unprofiled";
    }
    if (!unit && !msvc) n = unnamed(b, argv, n);
    if (unit) {
        const char *original = join(a, p->root, p->sources.v[unit - 1]);
        argv[n++] = concat(a, msvc ? "/I" : "-I", parent_dir(a, original));
        if (strstr(b->target, "darwin") && eq(extension(original), ".m")) argv[n++] = "-fobjc-arc";
    }
    const Strings *flags = unit > p->own_sources && p->options ? p->options[unit - 1] : &p->flags;
    for (int k = 0; k < flags->n; ++k) argv[n++] = flags->v[k];
    for (int k = 0; k < p->pkg_cflags.n; ++k) argv[n++] = p->pkg_cflags.v[k];
    return n;
}

static bool below(const char *path, const char *dir) {
    size_t n = strlen(dir);
    while (n > 1 && dir[n - 1] == '/') --n;
    return n && !strncmp(path, dir, n) && (path[n] == '/' || path[n] == '\\');
}
static const char *real_path(Arena *a, const char *path) {
    char out[PATH_CAP];
#ifdef _WIN32
    return _fullpath(out, path, sizeof(out)) && clack_is_file(out) ? arena_strdup(a, out) : NULL;
#else
    char *full = realpath(path, NULL);
    if (!full || strlen(full) >= sizeof(out)) { free(full); return NULL; }
    strcpy(out, full); free(full);
    return arena_strdup(a, out);
#endif
}
/* The first file that the C code of a package reads from outside of it, by what is left of it after preprocessing: such a file
 * is in no hash. The system's headers are, by the version of the compiler. */
static const char *outside(Build *b, const char *text, const char *root) {
    static const char *const vars[] = {"CPATH", "C_INCLUDE_PATH"};
    Arena *a = &b->arena;
    Strings may = {0};
    add(a, &may, root); add(a, &may, b->scratch); if (*b->runtime) add(a, &may, parent_dir(a, b->runtime));
    for (int i = 0; i < b->project.pkg_cflags.n; ++i) if (!strncmp(b->project.pkg_cflags.v[i], "-I", 2)) add(a, &may, b->project.pkg_cflags.v[i] + 2);
    for (size_t v = 0; v < COUNT(vars); ++v) for (const char *at = getenv(vars[v]); at && *at; at += strcspn(at, ":;"), at += *at != 0) add(a, &may, arena_strndup(a, at, strcspn(at, ":;")));
    for (int i = 0; i < may.n; ++i) { const char *real = real_path(a, may.v[i]); if (real) may.v[i] = real; }
    const char *last = "";
    for (const char *line = text; line && *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
        if (*line != '#') continue;
        const char *s = line + 1;
        while (*s == ' ') ++s;
        if (!strncmp(s, "line ", 5)) s += 5;
        if (*s < '0' || *s > '9') continue;
        s += strspn(s, "0123456789 ");
        size_t len = *s == '"' ? strcspn(++s, "\"\n") : 0;
        if (!len || *s == '<' || s[len - 1] == '/' || (strlen(last) == len && !strncmp(last, s, len))) continue;
        const char *flags = s + len, *end = flags + strcspn(flags, "\n");  /* gcc also names the working folder, with a / at its end */
        char *name = arena_strndup(a, s, len);
        last = name;
        if (memchr(flags, '3', (size_t)(end - flags))) continue;  /* a header of the system */
        const char *real = real_path(a, name);
        bool ok = !real;             /* a name that a `#line` gives */
        for (int i = 0; !ok && i < may.n; ++i) ok = below(real, may.v[i]);
        if (!ok) return name;
    }
    return NULL;
}

/* `#embed` leaves no name behind, only the bytes. */
static const char *embeds(Build *b, const char *source) {
    size_t len;
    char *text = clack_read_file_all(source, &len);
    const char *found = NULL;
    for (const char *at = text; at && !found && (at = strstr(at, "embed")); at += 5) {
        const char *before = at, *name = at + 5 + strspn(at + 5, " \t<\"");
        while (before > text && (before[-1] == ' ' || before[-1] == '\t')) --before;
        if (before == text || before[-1] != '#') continue;
        name = arena_strndup(&b->arena, name, strcspn(name, "\">\n"));
        if (*name == '/' || strstr(name, "..") || strchr(name, ':')) found = name;
    }
    free(text);
    return found;
}

/* One value for everything the C compiler reads besides what is already in the key: it is asked for each unit after
 * preprocessing, so headers are found exactly as they are for the build, however a source or an option names them. NULL when
 * that text does not say it all. Of the generated program only the headers can change here. */
static const char *headers_key(Build *b, const char **sources, const char *rt_dir, int opt) {
    /* Files the assembler or a later stage opens on its own. */
    static const char *const later[] = {".incbin", "#embed", "# embed", "#pragma clang module import", "@import ", ".include "};
    Arena *a = &b->arena;
    Project *p = &b->project;
    if (!p->sources.n && !p->flags.n && !p->pkg_cflags.n && !getenv("CPATH") && !getenv("C_INCLUDE_PATH")) return "";
    const char **argv = arena_alloc(a, (size_t)(64 + p->flags.n + p->pkg_cflags.n) * sizeof(*argv));
    const char *prelude = temp_path(b, "prelude.c");
    size_t scratch = strlen(b->scratch);
    StrBuf all, text;
    sb_init(&all);
    for (const char *line = b->c.data; line && *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL)
        if (!strncmp(line, "#include", 8)) sb_push_len(&all, line, strcspn(line, "\n") + 1);
    bool known = clack_write_file_atomic(prelude, all.data ? all.data : "", all.len);
    all.len = 0;
    for (int i = 0; known && i <= p->sources.n; ++i) {
        int n = unit_options(b, argv, i, rt_dir, opt);
        if (n < 0) { known = false; break; }
        argv[n++] = clack_is_msvc(b->cc) ? "/E" : "-E";
        /* The program itself is not in the prelude, so what its headers define has to be in the text. */
        if (!i && !clack_is_msvc(b->cc)) argv[n++] = "-dD";
        argv[n++] = i ? sources[i] : prelude;
        argv[n] = NULL;
        sb_init(&text);
        known = clack_spawn(argv, &text, SPAWN_DROP_ERRORS, b->req->verbose) == 0 && text.len;
        if (known && i > p->own_sources && p->inside && p->inside[i - 1]) {
            b->outside = outside(b, text.data, p->inside[i - 1]);
            if (!b->outside && (strstr(text.data, ".incbin") || strstr(text.data, ".include "))) b->outside = "a file that the assembler reads";
            if (!b->outside) b->outside = embeds(b, sources[i]);
            if (b->outside) { b->reader = p->sources.v[i - 1]; known = false; }
        }
        for (size_t k = 0; known && k < COUNT(later); ++k) if (strstr(text.data, later[k])) known = false;
        /* The snapshots are in a folder of their own for every build: leave its name out. */
        size_t kept = 0;
        for (size_t at = 0; known && at < text.len; ) {
            const char *next = memchr(text.data + at, *b->scratch, text.len - at);
            size_t end = next ? (size_t)(next - text.data) : text.len;
            memmove(text.data + kept, text.data + at, end - at);
            kept += end - at; at = end;
            if (!next) break;
            if (text.len - at >= scratch && !memcmp(next, b->scratch, scratch)) at += scratch;
            else text.data[kept++] = text.data[at++];
        }
        char sha[65];
        if (known) { clack_sha256_hex_buf((const uint8_t *)text.data, kept, sha); key_part(&all, sha); }
        sb_free(&text);
    }
    char *sha = arena_alloc(a, 65);
    if (known) clack_sha256_hex_buf((const uint8_t *)all.data, all.len, sha);
    sb_free(&all);
    return known ? sha : NULL;
}

/* Whether an option is one whose effect is all in its text, or in files the key covers. Any other may name a file that only
 * the compiler or the linker can find, and then the result is not cached. */
static bool option_covered(const char *flag) {
    static const char *const starts[] = {"-D", "-U", "-I", "-O", "-W", "-f", "-g", "-m", "-l", "-L", "-F", "-u", "-std=", "-pedantic", "-isystem",
        "-iquote", "-idirafter", "-isysroot", "-include", "-imacros", "-nostd", "--target=", "/I", "/D", "/U", "/W", "/w", "/O", "/EH",
        "/std:", "/utf-8", "/FI", "/M", "/G", "/Z", "/nologo", NULL};
    static const char *const whole[] = {"-w", "-x", "-s", "-arch", "-ansi", "-pipe", "-pthread", "-static", "-shared", "-undef", "-target",
        "-rdynamic", "-Qunused-arguments", NULL};
    static const char *const files[] = {"-Wa,", "-fplugin", "-fpass-plugin", "-fprofile", "-fauto-profile", "-fuse-ld", "-fmodule", "-filelist",
        "-fsanitize-", "-fcrash", "-fvfs", "-include-pch", "-mllvm", NULL};
    static const char *const linker[] = {"-dead_strip", "-dead_strip_dylibs", "-x", "-s", "-S", "-u", "-rpath", "--gc-sections", "--as-needed",
        "--no-as-needed", "-z", "-no_compact_unwind", "-headerpad_max_install_names", "--strip-all", "--strip-debug", "-stack_size",
        "-install_name", "-soname", "--export-dynamic", "-export_dynamic", "-undefined", "-no_warn_duplicate_libraries", NULL};
    if (*flag != '-' && *flag != '/') return *flag != '@';  /* a value of the option before it, or a file, which is hashed */
    if (!strncmp(flag, "-Wl,", 4)) {
        for (const char *at = flag + 4; *at; ) {
            size_t len = strcspn(at, ",");
            bool known = *at != '-' && *at != '@';
            for (int k = 0; !known && linker[k]; ++k) known = strlen(linker[k]) == len && !strncmp(at, linker[k], len);
            if (!known && !(*at == '@' && at != flag + 4)) return false;
            at += len; at += *at == ',';
        }
        return true;
    }
    for (int k = 0; files[k]; ++k) if (!strncmp(flag, files[k], strlen(files[k]))) return false;
    for (int k = 0; whole[k]; ++k) if (eq(flag, whole[k])) return true;
    for (int k = 0; starts[k]; ++k) if (!strncmp(flag, starts[k], strlen(starts[k]))) return true;
    return *flag == '/' && clack_is_file(flag);
}

/* A library linked by its short name is part of the key wherever a folder outside the system has it. */
static void library_key(Build *b, StrBuf *key, const Strings *folders, const char *name) {
    static const char *const forms[] = {"lib%s.a", "lib%s.dylib", "lib%s.so", "lib%s.tbd", "%s.lib", "%s"};
    Arena *a = &b->arena;
    char file[PATH_CAP], sha[65];
    if (!strncmp(name, "-l", 2)) name += 2;
    if (*name == ':') ++name;
    if (!*name || *name == '-') return;
    for (int k = 0; k < folders->n; ++k) for (size_t f = 0; f < COUNT(forms); ++f) {
        if (snprintf(file, sizeof(file), forms[f], name) >= (int)sizeof(file)) continue;
        const char *path = join(a, folders->v[k], file);
        if (clack_is_file(path) && clack_sha256_file_hex(path, sha)) { key_part(key, path); key_part(key, sha); }
    }
}

/* The same for a framework in a folder named with -F. */
static void framework_key(Build *b, StrBuf *key) {
    Arena *a = &b->arena;
    Project *p = &b->project;
    const Strings *options[] = {&p->flags, &p->libs};
    Strings names = {0}, folders = {0};
    char sha[65];
    for (int k = 0; k < p->frameworks.n; ++k) add(a, &names, p->frameworks.v[k]);
    for (size_t o = 0; o < COUNT(options); ++o) for (int k = 0; k < options[o]->n; ++k) {
        const char *flag = options[o]->v[k], *next = k + 1 < options[o]->n ? options[o]->v[k + 1] : NULL;
        if (eq(flag, "-framework") && next) add(a, &names, next);
        else if (!strncmp(flag, "-F", 2) && (flag[2] || next)) add(a, &folders, flag[2] ? flag + 2 : next);
    }
    for (int f = 0; f < folders.n; ++f) for (int k = 0; k < names.n; ++k) {
        const char *base = join(a, folders.v[f], concat(a, names.v[k], concat(a, ".framework/", names.v[k])));
        const char *forms[] = {base, concat(a, base, ".tbd")};
        for (size_t i = 0; i < COUNT(forms); ++i)
            if (clack_is_file(forms[i]) && clack_sha256_file_hex(forms[i], sha)) { key_part(key, forms[i]); key_part(key, sha); }
    }
}

/* Mach-O executables contain a debug map, not the DWARF itself. Link the
 * map before scratch objects disappear, and cache the resulting DWARF by the
 * key and the binary digest: concurrent builds cannot pair it with the wrong
 * UUID, nor two sources that make the same binary with each other's lines. */
static char *symbol_cache_path(Build *b) {
    char root[PATH_CAP], both[129], name[65];
    clack_cas_root(root, sizeof(root));
    snprintf(both, sizeof(both), "%s%s", b->key, b->binary_sha);
    clack_sha256_hex_buf((const uint8_t *)both, strlen(both), name);
    return join(&b->arena, root, concat(&b->arena, "sym-", name));
}

static bool install_symbols(Build *b, const char *dwarf) {
    return clack_file_size_bytes(dwarf) > 0 && make_parent(&b->arena, b->symbols) &&
           clack_install_artifact(dwarf, b->symbols, false);
}

/* Whether this machine's own linker is needed: only for what is more than Clack and the system's own library. */
static bool links_itself(Build *b) {
    const Project *p = &b->project;
    const char *with = getenv("CLACK_LINKER");
    if (with && eq(with, "system")) return false;
    if (b->req->opt_size || b->req->no_opt || b->req->pgo_use || b->pgo_gen) return false;
    return clack_has_linker() && eq(b->target, clack_default_target()) && eq(p->crate, "bin") && !p->sources.n && lean(b) &&
        !p->libs.n && !p->frameworks.n && !p->packages.n && (b->prebuilt_count = clack_runtime_prebuilt(b->c.data, b->target, b->prebuilt + 1)) > 0;
}

/* On Linux gcc is ready with a small program 6 ms before clang has started, a third of the whole build. What it makes of loops
 * is slower (matrices: three times), so it gets only what is short and has none. Who sets CC gets that one. */
static void find_quick(Build *b) {
    const char *cc = getenv("CC");
    if (!(cc && *cc) && eq(b->cc, "clang") && strstr(b->target, "linux") && eq(b->target, clack_default_target()) &&
        clack_cc_identity("gcc", b->quick_version, sizeof(b->quick_version), NULL, NULL)) b->quick = "gcc";
}
static bool starts_first(Build *b) {
    static const char *const loops[] = {"for (", "while (", "do {", "goto "};
    if (!b->quick || b->units.n || b->c.len > QUICK_CAP || !links_itself(b)) return false;
    for (size_t i = 0; i < COUNT(loops); ++i) if (strstr(b->c.data, loops[i])) return false;
    return true;
}

/* The program compiled against the header inside the compiler, with the objects inside the compiler, linked by the compiler: only
 * the C compiler itself is started. False when the ordinary way has to be taken, which also reports what is wrong. */
static bool build_alone(Build *b, const char *result, const char *dwarf, int opt) {
    char direct[PATH_CAP], sdk[PATH_CAP], version[VERSION_CAP], why[256];
    int parts = program_parts(b);
    const char *argv[32], *cc = getenv("CC"), ***jobs = arena_alloc(&b->arena, (size_t)parts * sizeof(*jobs));
    bool known = !(cc && *cc) && clack_cc_identity(b->cc, version, sizeof(version), direct, sdk) && *direct;
    size_t hlen;
    const uint8_t *header = clack_embedded("clack_rt.h", &hlen);
    int n = clack_cc_args(argv, known ? direct : b->cc, b->version, b->target, opt, false);
    if (n < 0 || !header || !clack_write_file_atomic(temp_path(b, "clack_rt.h"), (const char *)header, hlen)) return false;
    if (known && *sdk) { argv[n++] = "-isysroot"; argv[n++] = sdk; }
    argv[n++] = "-DCLACK_LEAN";
    n = unnamed(b, argv, n);
    /* Clang moves loads and stores next to each other to pair them, on Apple's processors at the cost of better orders: without that, loops
     * over the fields of structs take up to 9% less, and nothing takes more. A clang that does not know it makes this way fail, not the build. */
    if (opt >= 2 && strstr(b->target, "darwin") && !strstr(b->target, "x86_64") && strstr(b->version, "clang")) { argv[n++] = "-mllvm"; argv[n++] = "-misched-cluster=0"; }
    if (strstr(b->target, "aarch64") && strstr(b->target, "linux")) argv[n++] = "-mno-outline-atomics";  /* gcc's helpers are in a library of its own */
    argv[n++] = "-c";
    bool unit_cache = !b->req->no_cache && parts > 1 && !dwarf && !b->pgo_gen && !b->req->pgo_use;
    char (*ukeys)[65] = unit_cache ? arena_alloc(&b->arena, (size_t)parts * 65) : NULL;
    char **obj_paths = arena_alloc(&b->arena, sizeof(*obj_paths) * (size_t)parts);
    int *miss = arena_alloc(&b->arena, sizeof(int) * (size_t)parts);
    size_t *msize = arena_alloc(&b->arena, sizeof(size_t) * (size_t)parts);
    int nmiss = 0;
    char base_sha[65] = "";
    if (unit_cache) {
        StrBuf bk; sb_init(&bk);
        sb_printf(&bk, "clack-unit-obj-v1\n%s\n%s\n%d\n", b->version, b->target, opt);
        for (int a = 0; a < n; ++a) if (strncmp(argv[a], "-ffile-prefix-map=", 18)) { sb_push_str(&bk, argv[a]); sb_push_char(&bk, '\0'); }
        clack_cc_env_key(&bk);  /* SDKROOT, CPATH and the like change what the same C gives */
        sb_push_len(&bk, (const char *)header, hlen);
        clack_sha256_hex_buf((const uint8_t *)bk.data, bk.len, base_sha);
        sb_free(&bk);
    }
    for (int i = 0; i < parts; ++i) {
        const char *cpath = program_part(b, i, "c");
        const char *opath = program_part(b, i, "o");
        obj_paths[i] = (char *)opath;
        if (unit_cache) {
            char csha[65], kbuf[140], hit[PATH_CAP];
            size_t clen = 0;
            char *cdata = clack_read_file_all(cpath, &clen);
            if (cdata) {
                clack_sha256_hex_buf((const uint8_t *)cdata, clen, csha);
                free(cdata);
                snprintf(kbuf, sizeof(kbuf), "%s:%s", base_sha, csha);
                clack_sha256_hex_buf((const uint8_t *)kbuf, strlen(kbuf), ukeys[i]);
                if (clack_cas_lookup_obj(ukeys[i], hit, sizeof(hit))) {
                    obj_paths[i] = arena_strdup(&b->arena, hit);
                    continue;
                }
                msize[nmiss] = clen;
            } else { ukeys[i][0] = 0; msize[nmiss] = 0; }
        } else {
            int64_t sz = clack_file_size_bytes(cpath);
            msize[nmiss] = sz > 0 ? (size_t)sz : 0;
        }
        miss[nmiss++] = i;
    }
    /* Longest-processing-time-first scheduling cuts multi-unit tail latency. */
    for (int a = 1; a < nmiss; ++a) {
        int ki = miss[a]; size_t ks = msize[a]; int j = a - 1;
        while (j >= 0 && msize[j] < ks) { miss[j + 1] = miss[j]; msize[j + 1] = msize[j]; --j; }
        miss[j + 1] = ki; msize[j + 1] = ks;
    }
    for (int m = 0; m < nmiss; ++m) {
        int i = miss[m];
        const char *own[] = {program_part(b, i, "c"), "-o", program_part(b, i, "o"), NULL};
        jobs[m] = arena_alloc(&b->arena, sizeof(argv) + sizeof(own));
        memcpy(jobs[m], argv, sizeof(*argv) * (size_t)n); memcpy(jobs[m] + n, own, sizeof(own));
    }
    if (nmiss > 0 && !tools(b, jobs, nmiss, true)) return false;
    if (unit_cache) for (int m = 0; m < nmiss; ++m) if (ukeys[miss[m]][0]) clack_cas_store_obj(ukeys[miss[m]], program_part(b, miss[m], "o"));
    LinkInput *in = arena_alloc(&b->arena, sizeof(*in) * (size_t)(parts + b->prebuilt_count));
    char **text = arena_alloc(&b->arena, sizeof(*text) * (size_t)parts);
    bool ok = true;
    for (int i = 0; i < parts; ++i) {
        size_t len = 0;
        ok = (text[i] = clack_read_file_all(obj_paths[i], &len)) && ok;
        in[i] = (LinkInput){.data = (const uint8_t *)text[i], .len = len, .name = "program"};
    }
    if (b->prebuilt_count) memcpy(in + parts, b->prebuilt + 1, sizeof(*in) * (size_t)b->prebuilt_count);
    LinkOptions how = {.name = b->project.name, .symbols = !b->req->strip_binary, .debug = dwarf};
    for (int i = 1; i <= b->prebuilt_count; ++i) how.curl |= eq(b->prebuilt[i].name, "http");
    if (ok && !(ok = clack_link_native(in, parts + b->prebuilt_count, &how, result, why, sizeof(why))) && b->req->verbose) fprintf(stderr, "clack: using the system's linker: %s\n", why);
    for (int i = 0; i < parts; ++i) free(text[i]);
    return ok;
}

static bool prepare_runtime(Build *b, int opt) {
    const BuildRequest *r = b->req;
    if (clack_is_wasm(b->target)) {  /* `runtime` is then a file in the folder that has all of it */
        char dir[PATH_CAP - 16], root[PATH_CAP];
        clack_cas_root(root, sizeof(root));
        if (!clack_wasm_runtime(&b->arena, root, b->cc, b->target, opt, r->verbose, dir, sizeof(dir))) { complain("cannot prepare runtime for", b->target); return false; }
        snprintf(b->runtime, sizeof(b->runtime), "%s/clack_rt.o", dir);
        return true;
    }
    bool rt = r->no_cache ?
        clack_runtime_at_root(b->scratch, NULL, b->cc, b->target, opt, b->runtime,
                              sizeof(b->runtime), b->version, sizeof(b->version)) :
        clack_cas_ensure_runtime(NULL, b->cc, b->target, opt, b->runtime,
                                 sizeof(b->runtime), b->version, sizeof(b->version));
    if (!rt) { complain("cannot prepare runtime for", b->target); return false; }
    /* Optional runtime modules: only those the generated C (or another
     * needed module) refers to are built, linked and keyed. */
    unsigned need = clack_runtime_mods_used(b->c.data);
    while (need & ~b->mods) {
        for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i) {
            unsigned bit = 1u << i, deps = 0;
            if (!(need & ~b->mods & bit)) continue;
            bool ok = r->no_cache ?
                clack_runtime_mod_at_root(b->scratch, b->runtime, i, b->cc, b->version, b->target, opt,
                                          b->mod_libs[i], PATH_CAP, &deps) :
                clack_cas_ensure_runtime_mod(b->runtime, i, b->cc, b->version, b->target, opt,
                                             b->mod_libs[i], PATH_CAP, &deps);
            if (!ok) {
                b->mod_libs[i][0] = 0;
                complain("cannot prepare runtime module", concat(&b->arena, "std::", clack_runtime_mod_name(i)));
                if (eq(clack_runtime_mod_name(i), "http") && strstr(b->target, "linux"))
                    fprintf(stderr, "clack: std::http needs the libcurl development package: libcurl4-openssl-dev on Debian and Ubuntu, libcurl-devel on Fedora, curl-dev on Alpine\n");
                return false;
            }
            b->mods |= bit;
            need |= deps;
        }
    }
    return true;
}

/* ---- A program that macOS has checked ----
 * macOS checks a program when it starts for the first time, which takes some 200 ms, and it knows the file again, not what is in it: each
 * new copy is checked anew. So `clack run` keeps the copy that it started, one for each program, and the next run takes it by giving it a
 * name of its own. Only one run can do that, any other makes a copy: no two runs have the same file, and none has the one in the cache.
 * Its name is that of the runs of old, `clack_run_<number>`, which `clack cache gc` takes away. */
static struct { bool wanted; char path[PATH_CAP], key[65]; } checked;
#ifdef __APPLE__
static bool checked_path(const Build *b, char *path) {
    char root[PATH_CAP], part[17];
    clack_cas_root(root, sizeof(root));
    memcpy(part, b->key, 16); part[16] = 0;
    return *root && snprintf(path, PATH_CAP, "%s/runs/clack_run_%llu", root, strtoull(part, NULL, 16)) < PATH_CAP;
}
static bool as_installed(const struct stat *st) {
    return S_ISREG(st->st_mode) && (st->st_mode & 07777) == 0755 && st->st_nlink == 1 && st->st_uid == geteuid();
}
/* The caller compares the hash with that of the cache; here it is compared with the kept program itself, which may be damaged. */
static bool claim_checked(Build *b, const char *cached) {
    char path[PATH_CAP];
    struct stat st;
    if (!checked.wanted || !checked_path(b, path) || rename(path, b->output)) return false;
    size_t n = 0, m = 0;
    char *mine = !lstat(b->output, &st) && as_installed(&st) ? clack_read_file_all(b->output, &n) : NULL;
    char *kept = mine ? clack_read_file_all(cached, &m) : NULL;
    bool ok = kept && n == m && !memcmp(mine, kept, n);
    free(mine); free(kept);
    if (!ok) remove(b->output);
    return ok;
}
static void may_keep_checked(const Build *b) {
    if (checked.wanted && checked_path(b, checked.path)) strcpy(checked.key, b->key); else *checked.path = 0;
}
/* It is kept only if nothing has touched it since before it started: a change of any kind, also of its name or its mode, sets st_ctime.
 * If the cache was emptied while it ran, it goes, too. */
static bool keep_checked(const char *program, const struct stat *was) {
    struct stat st;
    char cached[PATH_CAP];
    if (!*checked.path || !clack_cas_use(false)) return false;
    bool kept = clack_cas_lookup_bin(checked.key, cached, sizeof(cached)) && !lstat(program, &st) && as_installed(&st) && st.st_dev == was->st_dev && st.st_ino == was->st_ino && st.st_size == was->st_size &&
        st.st_ctimespec.tv_sec == was->st_ctimespec.tv_sec && st.st_ctimespec.tv_nsec == was->st_ctimespec.tv_nsec && !rename(program, checked.path);
    if (kept) clack_cas_used(checked.path);
    clack_cas_leave(false);
    return kept;
}
#else
static bool claim_checked(Build *b, const char *cached) { (void)b; (void)cached; return false; }
static void may_keep_checked(const Build *b) { (void)b; }
static bool keep_checked(const char *program, const struct stat *was) { (void)program; (void)was; return false; }
#endif

/* ---- When nothing has changed ----
 * A file `src-<question>` says which artifact the same question had for an answer, and what each source was then. If all are
 * still the same, and what was looked for in vain is still not there, nothing has to be read, checked or generated again. */
static bool from_cache(Build *b) {
    char cached[PATH_CAP];
    bool ok = clack_cas_lookup_bin(b->key, cached, sizeof(cached)) &&
        (claim_checked(b, cached) || clack_install_artifact(cached, b->output, !eq(b->project.crate, "staticlib"))) &&
        clack_sha256_file_hex(b->output, b->binary_sha) && clack_cas_is_whole(b->key, b->binary_sha) &&
        (!b->symbols || install_symbols(b, symbol_cache_path(b)));
    if (ok) {
        clack_cas_used(cached);
        if (b->symbols) clack_cas_used(symbol_cache_path(b));
        may_keep_checked(b);
    }
    return ok;
}
static char *answer_path(Build *b) {
    char root[PATH_CAP];
    clack_cas_root(root, sizeof(root));
    return join(&b->arena, root, concat(&b->arena, "src-", b->question));
}
static void ask(Build *b, bool ephemeral) {
    const BuildRequest *r = b->req;
    const Project *p = &b->project;
    char cwd[PATH_CAP];
    const char *with = getenv("CLACK_LINKER"), *runtime = getenv("CLACK_ROOT_DIR");
    if (r->no_cache || r->check_only || r->verbose || r->json_diag || r->evidence_path || r->facts_path || r->antt_out_dir || r->header_out_path || r->no_opt || r->pgo_use || b->pgo_gen || !eq(p->crate, "bin") ||
        p->sources.n || p->flags.n || p->libs.n || p->frameworks.n || p->packages.n || clack_is_wasm(b->target) || !lean(b) || !clack_cwd(cwd, sizeof(cwd))) return;
    StrBuf q = {0};
    const char *parts[] = {b->compiler_sha, b->target, b->cc, b->version, b->quick_version, cwd, p->entry, p->name, r->features ? r->features : "", ephemeral ? "" : b->output, with ? with : "", runtime ? runtime : "", p->manifest ? p->manifest : ""};
    for (size_t i = 0; i < COUNT(parts); ++i) key_part(&q, parts[i]);
    clack_cc_env_key(&q);
    clack_runtime_key(&q, b->target);
    if (r->eval_source) key_part(&q, "<eval>");  /* the program says so when it panics */
    sb_printf(&q, "%d%d%d%d%d%d%d%d%d:", r->contracts, r->release, r->opt_size, r->test_mode, r->bench_mode, r->verify_strict, r->strip_binary, r->gpu || p->gpu, b->symbols != NULL);
    for (int i = 1; i < p->uses.n; ++i) {
        const Package *k = &p->uses.v[i];
        char sha[65] = "";
        if (k->bundle) clack_sha256_hex_buf((const uint8_t *)k->bundle, k->bundle_len, sha);
        key_part(&q, k->mount); key_part(&q, k->entry); key_part(&q, k->manifest); key_part(&q, sha);
        for (int j = 0; j < k->use_count; ++j) { key_part(&q, k->uses[j].alias); sb_printf(&q, "%d:", k->uses[j].to); }
    }
    clack_sha256_hex_buf((const uint8_t *)q.data, q.len, b->question);
    sb_free(&q);
}
static bool is_hex64_n(const char *s, size_t n) {
    if (n != 64) return false;
    for (size_t i = 0; i < 64; ++i)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    return true;
}
static bool valid_runtime_ref(const char *ref) {
    if (!ref || strncmp(ref, "rt-", 3)) return false;
    const char *slash = strchr(ref, '/');
    if (!slash) return false;
    const char *p = ref + 3;
    size_t dlen = (size_t)(slash - p);
    if (!is_hex64_n(p, dlen)) {
        const char *dash = memchr(p, '-', dlen);
        if (!dash || dash == p || (size_t)(dash - p) > 16) return false;
        for (const char *c = p; c < dash; ++c) if (*c < 'a' || *c > 'z') return false;
        if (!is_hex64_n(dash + 1, (size_t)(slash - (dash + 1)))) return false;
    }
    const char *leaf = slash + 1;
    if (!*leaf || *leaf == '.' || strlen(leaf) > 64 || strstr(leaf, "..")) return false;
    for (const char *c = leaf; *c; ++c) {
        unsigned char u = (unsigned char)*c;
        if (!(isalnum(u) || u == '.' || u == '_' || u == '-')) return false;
    }
    return true;
}
static bool answered(Build *b) {
    size_t len;
    char *text = *b->question ? clack_read_file_all(answer_path(b), &len) : NULL, sha[65];
    const char *rt_refs[CLACK_RT_MOD_COUNT + 2];
    int rt_count = 0;
    bool ok = text && len > 65 && text[64] == '\n';
    for (char *line = ok ? text + 65 : NULL; ok && *line; ) {
        char *end = strchr(line, '\n');
        if (!end) { ok = false; break; }
        *end = 0;
        if (*line == 'r' && line[1] == ' ') {
            if (!valid_runtime_ref(line + 2)) { ok = false; break; }
            if (rt_count < (int)COUNT(rt_refs)) rt_refs[rt_count++] = line + 2;
            line = end + 1;
            continue;
        }
        if (end - line < 66) { ok = false; break; }
        ok = *line == '-' ? !clack_file_exists(line + 66) : clack_sha256_file_hex(line + 66, sha) && !strncmp(sha, line + 1, 64);
        line = end + 1;
    }
    if (ok) { memcpy(b->key, text, 64); b->key[64] = 0; ok = from_cache(b); }
    if (ok) {
        clack_cas_used(answer_path(b));
        if (rt_count) {
            char root[PATH_CAP];
            clack_cas_root(root, sizeof(root));
            for (int i = 0; *root && i < rt_count; ++i)
                if (valid_runtime_ref(rt_refs[i]))
                    clack_cas_used(join(&b->arena, root, rt_refs[i]));
        }
    }
    free(text);
    return ok;
}
static void remember_runtime(StrBuf *s, Arena *a, const char *lib_path) {
    if (!lib_path || !*lib_path) return;
    const char *dir = basename_of(parent_dir(a, lib_path)), *leaf = basename_of(lib_path);
    const char *ref = concat(a, concat(a, dir, "/"), leaf);
    if (valid_runtime_ref(ref)) sb_printf(s, "r %s\n", ref);
}
static void remember(Build *b) {
    if (!*b->question || b->diags.count || clack_cfg.read_outside) return;  /* the sources do not say all */
    StrBuf s = {0};
    sb_printf(&s, "%s\n", b->key);
    for (int i = 0; i < b->ss.count; ++i) if (!b->ss.files[i].in_memory) sb_printf(&s, "+%s %s\n", b->ss.files[i].sha256, b->ss.files[i].path);
    for (int i = 0; i < b->ss.missing_count; ++i) sb_printf(&s, "-%064d %s\n", 0, b->ss.missing[i]);
    remember_runtime(&s, &b->arena, b->runtime);
    for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i) remember_runtime(&s, &b->arena, b->mod_libs[i]);
    clack_write_file_atomic(answer_path(b), s.data, s.len);
    sb_free(&s);
}

/* The libraries that go into the program. An option may name a file that the key cannot cover: then it is `uncertain`. */
static bool libraries_key(Build *b, StrBuf *key, bool *uncertain) {
    Arena *a = &b->arena;
    Project *p = &b->project;
    char sha[65];
    Strings folders = library_folders(b);
    for (int i = 0; i < p->libs.n; ++i) {
        const char *lib = p->libs.v[i];
        key_part(key, lib);
        if (strchr(lib, '/') || strchr(lib, '\\') || eq(extension(lib), ".a")) {
            const char *path = join(a, p->root, lib);
            if (!clack_sha256_file_hex(path, sha)) return complain("cannot hash linked library", path), false;
            key_part(key, sha);
        } else {
            library_key(b, key, &folders, lib);
            if (*lib == '-' && !option_covered(lib)) *uncertain = true;
        }
    }
    /* Options may name libraries too: `-lname`, a framework found through -F, or a file. */
    for (int i = 0; i < p->flags.n; ++i) {
        const char *flag = p->flags.v[i];
        if (!option_covered(flag)) *uncertain = true;
        if (!strncmp(flag, "-l", 2)) library_key(b, key, &folders, flag[2] || i + 1 == p->flags.n ? flag : p->flags.v[i + 1]);
        else if (!strncmp(flag, "-Wl,", 4)) for (const char *at = flag + 4; *at; at += strspn(at, ",")) {
            const char *part = arena_strndup(a, at, strcspn(at, ","));
            if (clack_is_file(part) && clack_sha256_file_hex(part, sha)) key_part(key, sha);
            at += strlen(part);
        }
        else if (*flag != '-' && clack_is_file(flag) && clack_sha256_file_hex(flag, sha)) key_part(key, sha);
    }
    framework_key(b, key);
    return true;
}

static bool compile_artifact(Build *b) {
    const BuildRequest *r = b->req;
    Arena *a = &b->arena;
    Project *p = &b->project;
    int opt = r->no_opt ? 0 : r->opt_size ? 4 : r->release ? 3 : 0;
    if (p->packages.n && (!pkg_flags(b, "--cflags", &p->pkg_cflags) ||
        !pkg_flags(b, "--libs", &p->pkg_libs) || !pkg_flags(b, "--modversion", &p->pkg_versions))) return false;
    clack_sweep_private(parent_dir(a, b->output));
    if (!make_parent(a, b->output) || (!*b->scratch && !clack_private_dir(parent_dir(a, b->output), b->scratch, sizeof(b->scratch)))) {
        b->scratch[0] = 0;
        complain("cannot create build directory for", b->output); return false;
    }
    bool alone = links_itself(b);
    if (!alone && !prepare_runtime(b, opt)) return false;
    const char *rt_dir = alone ? "" : parent_dir(a, b->runtime);
    const char **sources = arena_alloc(a, (p->sources.n + 1) * sizeof(*sources));
    sources[0] = temp_path(b, "program.c");
    /* Extend the source key with backend inputs that aren't fields of the
     * public CAS API. Keep a separate snapshot for each foreign translation unit. */
    StrBuf extra;
    sb_init(&extra);
    key_part(&extra, b->version);
    key_part(&extra, b->cc);
    clack_cc_env_key(&extra);
    key_part(&extra, basename_of(rt_dir));
    sb_printf(&extra, "%u:", b->mods);
    for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i)
        if (*b->mod_libs[i]) key_part(&extra, basename_of(parent_dir(a, b->mod_libs[i])));
    key_part(&extra, p->crate);
    if (eq(p->crate, "cdylib")) key_part(&extra, basename_of(b->output));
    char sha[65];
    char *key = b->key;
    clack_sha256_hex_buf((const uint8_t *)b->c.data, b->c.len, sha);
    key_part(&extra, sha);
    sb_printf(&extra, "%d:%d:%d:%d:%d:%d:%d:", r->bench_mode, r->strip_binary, r->opt_size, r->no_opt, p->flags.n, p->libs.n, p->sources.n);
    if (r->pgo_use) {
        if (clack_is_msvc(b->cc) || !strstr(b->version, "clang")) {
            complain("--pgo-use requires a Clang C compiler", b->cc); sb_free(&extra); return false;
        }
        char psha[65];
        if (!clack_sha256_file_hex(r->pgo_use, psha)) {
            complain("cannot read PGO profile", r->pgo_use); sb_free(&extra); return false;
        }
        key_part(&extra, "pgo"); key_part(&extra, psha);
    }
    const Strings *options[] = {&p->flags, &p->frameworks, &p->packages, &p->pkg_cflags, &p->pkg_libs, &p->pkg_versions};
    for (size_t k = 0; k < COUNT(options); ++k) {
        sb_printf(&extra, "%d:", options[k]->n);
        for (int i = 0; i < options[k]->n; ++i) key_part(&extra, options[k]->v[i]);
    }
    bool uncertain = false;
    size_t libs_from = extra.len;
    if (!libraries_key(b, &extra, &uncertain)) { sb_free(&extra); return false; }
    const char *libs = arena_strndup(a, extra.data + libs_from, extra.len - libs_from);
    if (b->symbols) {  /* debugging information names the folder it was made in */
        char cwd[PATH_CAP];
        key_part(&extra, clack_cwd(cwd, sizeof(cwd)) ? cwd : "");
    }
    if (alone) key_part(&extra, p->name);  /* the signature has it */
    for (int i = 0; i < p->sources.n; ++i) {
        const char *src = join(a, p->root, p->sources.v[i]);
        char name[64];
        bool objc = strstr(b->target, "darwin") && eq(extension(src), ".m");
        snprintf(name, sizeof(name), "foreign%d.%s", i, objc ? "m" : "c");
        sources[i + 1] = temp_path(b, name);
        if (!clack_copy_file(src, sources[i + 1]) || !clack_sha256_file_hex(sources[i + 1], sha)) {
            complain("cannot snapshot C source", src); sb_free(&extra); return false;
        }
        key_part(&extra, src);
        key_part(&extra, sha);
    }
    bool cache = !r->no_cache && !uncertain && !b->pgo_gen;
    const char *headers = alone ? "" : cache || p->sources.n > p->own_sources ? headers_key(b, sources, rt_dir, opt) : NULL;
    if (b->outside) {
        complain(concat(a, basename_of(b->reader), ": the C code of a package can only read files that are in it, or are the system's"), b->outside);
        sb_free(&extra); return false;
    }
    cache = cache && headers;
    key_part(&extra, headers ? headers : "");
    clack_cas_compute_key(&b->ss, b->compiler_sha, b->target, extra.data, opt,
                          r->test_mode, r->verify_strict, key);
    sb_free(&extra);
    bool executable = !eq(p->crate, "staticlib");
    if (cache && from_cache(b)) {
        if (r->verbose) fprintf(stderr, "clack: cache hit %s\n", key);
    } else {
        if (r->verbose && cache) fprintf(stderr, "clack: cache miss %s\n", key);
        else if (r->verbose && !r->no_cache) fprintf(stderr, "clack: not cached: a C option or source may name a file that only the C compiler or the linker can find\n");
        const char *leaf = "artifact";
        if (strstr(b->target, "windows")) leaf = eq(p->crate, "bin") ? "artifact.exe" :
            eq(p->crate, "cdylib") ? "artifact.dll" : "artifact.lib";
        const char *result = temp_path(b, leaf);
        const char *dwarf = b->symbols ? temp_path(b, "artifact.dwarf") : NULL;
        for (int i = 0; i < program_parts(b); ++i) {
            const StrBuf *c = b->units.n ? &b->units.v[i] : &b->c;
            if (!clack_write_file_atomic(program_part(b, i, "c"), c->data, c->len)) { complain("cannot write", program_part(b, i, "c")); return false; }
        }
        if (alone) {
            alone = build_alone(b, result, dwarf, opt);
            if (alone) b->linker_used = strstr(b->target, "darwin") ? "macho" : "elf";
            if (!alone && !prepare_runtime(b, opt)) return false;
        }
        if (!alone) b->linker_used = clack_is_wasm(b->target) ? "wasm" : "system";
        if ((!alone && !native_compile(b, result, parent_dir(a, b->runtime), sources, opt)) ||
            !clack_install_artifact(result, b->output, executable)) {
            if (b->sliced && !r->verbose) return false;
            complain("failed to build", b->output); return false;
        }
        if (!clack_sha256_file_hex(b->output, b->binary_sha)) return false;
        if (b->symbols) {
            const char *args[] = {"dsymutil", "--flat", "-o", dwarf, result, NULL};
            if ((!alone && tool(b, args, 5, false)) || !install_symbols(b, dwarf)) {
                complain("cannot install debug symbols for", b->output); return false;
            }
            if (cache) b->store_symbols = dwarf;
        }
        /* The compiler read the headers itself. If one was edited meanwhile, this binary may not match the key. */
        if (cache && *headers) {
            const char *now = headers_key(b, sources, rt_dir, opt);
            cache = now && eq(headers, now);
        }
        if (cache && *libs) {
            StrBuf now = {0};
            cache = libraries_key(b, &now, &uncertain) && now.len == strlen(libs) && !memcmp(now.data, libs, now.len);
            sb_free(&now);
        }
        if (!cache) { b->store_symbols = NULL; *b->question = 0; }
        else b->store_path = result;
    }
    return true;
}

/* Output aliases can otherwise destroy a source file, including modules
 * discovered during semantic analysis. Match existing files by identity. */
static bool aliases(const char *a, const char *b) {
    if (eq(a, b)) return true;
#ifdef _WIN32
    char pa[PATH_CAP], pb[PATH_CAP];
    return _fullpath(pa, a, sizeof(pa)) && _fullpath(pb, b, sizeof(pb)) && !_stricmp(pa, pb);
#else
    struct stat sa, sb;
    return !stat(a, &sa) && !stat(b, &sb) && sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
#endif
}

static bool distinct_outputs(Build *b) {
    const BuildRequest *r = b->req;
    const char *paths[] = {r->check_only ? NULL : b->output, r->header_out_path, r->evidence_path, r->facts_path, b->symbols};
    for (size_t i = 0; i < COUNT(paths); ++i) {
        if (!paths[i]) continue;
        for (int j = 0; j < b->project.sources.n; ++j) {
            if (aliases(paths[i], join(&b->arena, b->project.root, b->project.sources.v[j]))) {
                complain("refusing to overwrite C source", paths[i]); return false;
            }
        }
        for (int j = 0; j < b->ss.count; ++j) {
            if (aliases(paths[i], b->ss.files[j].path)) {
                complain("refusing to overwrite source", paths[i]); return false;
            }
        }
        for (size_t j = 0; j < i; ++j) {
            if (paths[j] && aliases(paths[i], paths[j])) {
                complain("outputs must have distinct paths", paths[i]); return false;
            }
        }
    }
    return true;
}

static bool export_reports(Build *b) {
    const BuildRequest *r = b->req;
    if (r->antt_out_dir && (!clack_mkdir_p(r->antt_out_dir) ||
        !clack_export_antt(r->antt_out_dir, &b->sema, &b->mir, &b->proofs))) {
        complain("failed to export AnTT", r->antt_out_dir); return false;
    }
    if (r->evidence_path) {
        const char *path = r->evidence_path;
        char version[VERSION_CAP];
        if (!clack_cc_version(b->cc, version, sizeof(version))) { complain("the C compiler does not say its version", b->cc); return false; }
        if (clack_is_dir(path)) path = join(&b->arena, path, ".clack-evidence.json");
        char exe[PATH_CAP], own_sha[65];  /* evidence names the compiler's file itself */
        if (!make_parent(&b->arena, path) || !clack_executable_path(exe, sizeof(exe)) || !clack_sha256_file_hex(exe, own_sha) || !clack_write_evidence_json(path, &b->ss, &b->sema,
            &b->mir, &b->proofs, b->target, version, own_sha, b->binary_sha)) {
            complain("failed to write evidence", path); return false;
        }
    }
    if (r->facts_path) {
        const char *path = r->facts_path;
        if (clack_is_dir(path)) path = join(&b->arena, path, ".clack-facts.json");
        StrBuf j = {0};
        size_t bin_bytes = !r->check_only && b->output ? (size_t)clack_file_size_bytes(b->output) : 0;
        int opt_lvl = r->no_opt ? 0 : r->opt_size ? 4 : r->release ? 3 : 0;
        sb_push_str(&j, "{\"schema_version\":\"" CLACK_SCHEMA_VERSION "\",\"clack_version\":\"" CLACK_VERSION "\",\"target\":");
        sb_push_json_str(&j, b->target ? b->target : "");
        sb_printf(&j, ",\"release\":%s,\"opt_size\":%s,\"opt_level\":%d,\"linker\":",
                  r->release ? "true" : "false", r->opt_size ? "true" : "false", opt_lvl);
        sb_push_json_str(&j, b->linker_used ? b->linker_used : (r->check_only ? "none" : "cache"));
        sb_printf(&j, ",\"c_bytes\":%zu,\"binary_bytes\":%zu,\"proofs\":{\"proved\":%d,\"runtime_checked\":%d,\"unproved\":%d}",
                  b->c.len, bin_bytes, b->proofs.proved_count, b->proofs.runtime_checked_count, b->proofs.unproved_count);
        sb_push_str(&j, ",\"runtime_mods\":[");
        bool first_mod = true;
        unsigned mods = b->mods | clack_runtime_mods_used(b->c.data ? b->c.data : "");
        for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i) {
            if (!(mods & (1u << i))) continue;
            if (!first_mod) sb_push_char(&j, ',');
            first_mod = false;
            sb_push_json_str(&j, clack_runtime_mod_name(i));
        }
        sb_push_str(&j, "],\"functions\":[");
        for (int i = 0; i < b->facts.fn_count; ++i) {
            const FnFact *fn = &b->facts.fns[i];
            if (i) sb_push_char(&j, ',');
            sb_push_str(&j, "{\"name\":"); sb_push_json_str(&j, fn->name);
            sb_push_str(&j, ",\"file\":"); sb_push_json_str(&j, fn->file);
            sb_printf(&j, ",\"line\":%" PRIu32 ",\"c_bytes\":%zu,\"checks_kept\":%d,\"checks_elided\":%d,\"passes\":[",
                      (unsigned)fn->line, fn->c_bytes, fn->checks_kept, fn->checks_elided);
            for (int k = 0; k < fn->pass_count; ++k) {
                if (k) sb_push_char(&j, ',');
                sb_push_json_str(&j, fn->passes[k]);
            }
            sb_push_str(&j, "],\"refusals\":[");
            for (int k = 0; k < fn->refusal_count; ++k) {
                if (k) sb_push_char(&j, ',');
                sb_push_str(&j, "{\"pass\":"); sb_push_json_str(&j, fn->refusals[k].pass);
                sb_push_str(&j, ",\"reason\":"); sb_push_json_str(&j, fn->refusals[k].reason);
                sb_push_char(&j, '}');
            }
            sb_push_str(&j, "]}");
        }
        sb_push_str(&j, "]}\n");
        bool wrote = make_parent(&b->arena, path) && clack_write_file_atomic(path, j.data, j.len);
        sb_free(&j);
        if (!wrote) { complain("failed to write facts", path); return false; }
    }
    return true;
}

/* `clack check` keeps what it found out about a program without a fault, and looks only at what an edit can have changed: see slice.c. */
static bool sliced(Build *b, bool again, SliceAnswer *answer) {
    const BuildRequest *r = b->req;
    const Project *p = &b->project;
    char cwd[PATH_CAP], root[PATH_CAP], path[PATH_CAP], id[65], where[65], question[65];
    clack_cas_root(root, sizeof(root));
    if (!r->check_only || r->no_cache || r->verify_strict || r->evidence_path || r->antt_out_dir || r->header_out_path || !*root ||
        !clack_cwd(cwd, sizeof(cwd)) || !clack_compiler_id(id)) return false;
    StrBuf q = {0};
    const char *parts[] = {r->seen ? "for an editor" : "", cwd, p->root, p->entry, b->target, r->features ? r->features : "", id, p->name, p->crate, p->manifest ? p->manifest : ""};
    for (size_t i = 0; i < COUNT(parts); ++i) {
        key_part(&q, parts[i]);
        if (i == 5) clack_sha256_hex_buf((const uint8_t *)q.data, q.len, where);
    }
    for (int i = 1; i < p->uses.n; ++i) {
        const Package *k = &p->uses.v[i];
        char sha[65] = "";
        if (k->bundle) clack_sha256_hex_buf((const uint8_t *)k->bundle, k->bundle_len, sha);
        key_part(&q, k->mount); key_part(&q, k->entry); key_part(&q, k->manifest); key_part(&q, sha);
        for (int j = 0; j < k->use_count; ++j) { key_part(&q, k->uses[j].alias); sb_printf(&q, "%d:", k->uses[j].to); }
    }
    clack_sha256_hex_buf((const uint8_t *)q.data, q.len, question);
    sb_free(&q);
    snprintf(path, sizeof(path), "%s/check", root);
    if (!clack_mkdir_p(path) || snprintf(path, sizeof(path), "%s/check/%s", root, where) >= (int)sizeof(path)) return false;
    if (again) { clack_slice_learn(path, question); *answer = SLICE_ALL; }
    else *answer = clack_slice_begin(path, question);
    return true;
}
static int check_impl(const BuildRequest *req, bool again) {
    Build b = {0};
    SliceAnswer answer = SLICE_ALL;
    b.req = req;
    arena_init(&b.arena); sourceset_init(&b.ss); diag_init(&b.diags); sb_init(&b.c); sb_init(&b.h);
    b.target = resolve_target(req->target);
    bool using = clack_cas_use(!req->no_cache), ok = false, whole = false, more = false, keeps = false;
    if (!b.target) { complain("unsupported target (see clack doctor)", req->target); goto done; }
    if (!load_project(&b.arena, &b.project, req, b.target) || !load_packages(&b.arena, &b.project, req, b.target, &b.ss)) goto done;
    b.output = artifact_path(&b.arena, req, &b.project, b.target);
    keeps = (!req->seen || req->seen_parts) && sliced(&b, again, &answer);
    if (keeps && answer == SLICE_SAME) ok = true;
    else {
        ok = analyze(&b) && distinct_outputs(&b) && generate(&b);
        if (keeps) {
            bool known = clack_slice_end(&b.diags, &b.ss);
            more = answer == SLICE_SOME && !ok && clack_slice_more(&b.diags);
            whole = !more && answer == SLICE_SOME && !(ok ? known : clack_slice_vouches(&b.diags, &b.ss));  /* the edit reaches further than what was looked at */
        }
    }
    if (keeps && req->verbose && !whole && !more) {
        int all, n = clack_slice_checked(&all);
        if (answer == SLICE_ALL) fprintf(stderr, "clack: checked all %d functions\n", all);
        else fprintf(stderr, "clack: checked %d of %d functions, the others are as they were\n", n, all);
    }
done:
    if (whole || more) { if (req->seen) req->seen(req->seen_at, NULL); }  /* once more: what it was told of is gone */
    else if (req->seen) {
        ClackSeen all = {&b.ss, &b.sema, &b.mir, &b.proofs, &b.diags, &b.project.uses, ok, keeps && answer == SLICE_SOME ? 1 : keeps && answer == SLICE_SAME ? 2 : 0};
        req->seen(req->seen_at, &all);
    } else {
        if (req->json_diag) {
            if (!ok && !b.diags.error_count) diag_add(&b.diags, DIAG_ERROR, "E0001", (Span){0}, "build failed", "see driver messages on stderr");
            diag_print_json(&b.diags, &b.ss, stdout);
        } else if (b.diags.count) diag_print_human(&b.diags, &b.ss, stderr);
    }
    clack_slice_again = more;
    clack_slice_stop();
    cleanup_build(&b);
    if (using) clack_cas_leave(keeps && !whole && !more);
    return whole || more ? check_impl(req, whole) : ok ? 0 : 1;
}

#include "testrun.h"

static int build_impl_ex(const BuildRequest *req, char *out, size_t cap, bool verify, bool ephemeral, const char *pgo_gen) {
    Build b = {0};
    b.req = req;
    b.pgo_gen = pgo_gen;
    arena_init(&b.arena);
    sourceset_init(&b.ss);
    diag_init(&b.diags);
    sb_init(&b.c);
    sb_init(&b.h);
    bool ok = false;
    if (out && cap) *out = 0;
    b.target = resolve_target(req->target);
    bool using = clack_cas_use((!req->check_only && !req->no_cache) || ephemeral || req->eval_source);
    if (req->eval_source && !clack_file_exists(req->input_path) &&
        (!make_parent(&b.arena, req->input_path) || !clack_write_file_atomic(req->input_path, req->eval_source, strlen(req->eval_source)))) {
        complain("cannot write eval script", req->input_path); goto done;
    }
    if (!b.target) { complain("unsupported target (see clack doctor)", req->target); goto done; }
    if (!load_project(&b.arena, &b.project, req, b.target) || !load_packages(&b.arena, &b.project, req, b.target, &b.ss)) goto done;
    b.output = artifact_path(&b.arena, req, &b.project, b.target);
    if (out && cap <= strlen(b.output)) { complain("output path too long", b.output); goto done; }
    if (!req->check_only && !req->release && !ephemeral && !eq(b.project.crate, "staticlib") &&
        strstr(b.target, "darwin")) {
        const char *dir = concat(&b.arena, b.output, ".dSYM/Contents/Resources/DWARF");
        b.symbols = join(&b.arena, dir, basename_of(b.output));
    }
    bool before = req->check_only;  /* the C compiler is part of the question */
    if (before && (!analyze(&b) || !distinct_outputs(&b))) goto done;
    if (!req->check_only || req->evidence_path) {
        b.cc = find_cc(b.target, b.version);
        if (!b.cc) {
            if (!before && !analyze(&b)) goto done;  /* what is wrong with the program goes first */
            if (clack_is_wasm(b.target)) {
                StrBuf why = {0};
                clack_wasm_missing(&why);
                complain(arena_strdup(&b.arena, b.target), why.data); sb_free(&why);
                goto done;
            }
            complain("no C compiler; install clang/cc/gcc/cl or set CC for target", b.target);
            goto done;
        }
        find_quick(&b);
        if (!clack_compiler_id(b.compiler_sha)) {
            complain("cannot hash compiler executable", "clack"); goto done;
        }
    }
    ask(&b, ephemeral);
    bool known = req->tests && tests_known(&b, req->tests);
    if (known && tests_over(req, req->tests)) { ok = true; goto done; }
    if (known ? answered_for_the_rest(&b, req->tests) : !req->tests && answered(&b)) {
        if (out) strcpy(out, b.output);
        ok = true; goto done;
    }
    if (!before && (!analyze(&b) || !distinct_outputs(&b))) goto done;
    if ((!verify || req->header_out_path || req->facts_path) && !generate(&b)) goto done;  /* a check does it, too: some faults show only there */
    if (req->tests) { tests_found(&b, req->tests); if (tests_over(req, req->tests)) { ok = true; goto done; } }
    if (!req->check_only && starts_first(&b)) { b.cc = b.quick; strcpy(b.version, b.quick_version); }
    if (!req->check_only && !(req->tests ? compile_the_rest(&b, req->tests) : compile_artifact(&b))) goto done;
    if (!export_reports(&b)) goto done;
    if (b.store_path) {
        char cached[PATH_CAP], root[PATH_CAP];
        clack_cas_root(root, sizeof(root));
        if (!clack_cas_ensure_dir(root) || (b.store_symbols && !clack_install_artifact(b.store_symbols, symbol_cache_path(&b), false)) ||
            !clack_cas_store_bin(b.key, b.store_path, cached, sizeof(cached)))
            fprintf(stderr, "clack: warning: failed to cache %s\n", b.output);
        else { remember(&b); may_keep_checked(&b); }
    } else if (!req->check_only) remember(&b);
    if (!req->check_only && out) strcpy(out, b.output);
    ok = true;
    if (!req->json_diag && (verify || req->verbose)) {
        fprintf(stderr, "%s: %d proved, %d runtime checked, %d unproved\n",
                b.proofs.assurance_level ? b.proofs.assurance_level : "checked",
                b.proofs.proved_count, b.proofs.runtime_checked_count, b.proofs.unproved_count);
    }
    if (req->verbose && !req->check_only) fprintf(stderr, "clack: built %s (%s)\n", b.output, b.binary_sha);
done:
    if (!ok && !b.diags.error_count && (req->seen || req->json_diag))
        diag_add(&b.diags, DIAG_ERROR, "E0001", (Span){0}, "build failed", "see driver messages on stderr");
    if (req->seen) {
        ClackSeen all = {&b.ss, &b.sema, &b.mir, &b.proofs, &b.diags, &b.project.uses, ok, 0};
        req->seen(req->seen_at, &all);
    } else if (req->json_diag) {
        if (!ok && !b.diags.error_count)
            diag_add(&b.diags, DIAG_ERROR, "E0001", (Span){0}, "build failed", "see driver messages on stderr");
        if (verify && ok && !b.diags.count) {
            printf("{\"schema_version\":\"%s\",\"assurance_level\":\"%s\",\"proved\":%d,\"runtime_checked\":%d,\"unproved\":%d,\"diagnostics\":[]}\n",
                   CLACK_SCHEMA_VERSION,
                   b.proofs.assurance_level ? b.proofs.assurance_level : "checked",
                   b.proofs.proved_count, b.proofs.runtime_checked_count, b.proofs.unproved_count);
        } else if (!(req->test_mode || req->bench_mode || req->against) || !ok) diag_print_json(&b.diags, &b.ss, stdout);
        else if (b.diags.count) diag_print_json(&b.diags, &b.ss, stderr);
    } else if (b.diags.count) diag_print_human(&b.diags, &b.ss, stderr);
    cleanup_build(&b);
    if (using) clack_cas_leave(!req->no_cache && !req->check_only);
    return ok ? 0 : 1;
}

static int build_impl(const BuildRequest *req, char *out, size_t cap, bool verify, bool ephemeral) {
    return build_impl_ex(req, out, cap, verify, ephemeral, NULL);
}

static bool find_profdata(Arena *a, const char **argv, int *argc) {
    StrBuf out = {0};
#ifdef __APPLE__
    const char *xc[] = {"xcrun", "-f", "llvm-profdata", NULL};
    if (clack_spawn(xc, &out, SPAWN_DROP_ERRORS, false) == 0 && out.len > 0) {
        while (out.len && (out.data[out.len - 1] == '\n' || out.data[out.len - 1] == '\r')) out.data[--out.len] = 0;
        if (*out.data && clack_is_file(out.data)) {
            argv[0] = arena_strdup(a, out.data);
            *argc = 1;
            sb_free(&out);
            return true;
        }
    }
    sb_free(&out);
    sb_init(&out);
#endif
    const char *lp[] = {"llvm-profdata", "--version", NULL};
    if (clack_spawn(lp, &out, SPAWN_DROP_ERRORS, false) == 0) {
        sb_free(&out);
        argv[0] = "llvm-profdata";
        *argc = 1;
        return true;
    }
    sb_free(&out);
    return false;
}

static int pgo_fail(const BuildRequest *req, const char *msg, const char *arg) {
    if (req->json_diag) {
        DiagList dl; diag_init(&dl);
        diag_add(&dl, DIAG_ERROR, "E0001", (Span){0}, msg, arg);
        diag_print_json(&dl, NULL, stdout);
        diag_free(&dl);
        return 1;
    }
    return complain(msg, arg);
}

static int build_pgo_train(const BuildRequest *req, char *out_bin_path, size_t out_cap) {
    Arena a;
    arena_init(&a);
    const char *target = resolve_target(req->target);
    if (!target || clack_is_wasm(target)) { arena_free(&a); return pgo_fail(req, "--pgo-train is not supported for target", target ? target : ""); }
    char ver[VERSION_CAP];
    const char *cc = find_cc(target, ver);
    if (!cc || !strstr(ver, "clang")) { arena_free(&a); return pgo_fail(req, "--pgo-train requires a Clang C compiler", cc ? cc : ""); }
    const char *prof_argv[8];
    int prof_n = 0;
    if (!find_profdata(&a, prof_argv, &prof_n)) { arena_free(&a); return pgo_fail(req, "--pgo-train requires llvm-profdata in PATH (or Xcode Command Line Tools)", "llvm-profdata"); }

    char cas_root[PATH_CAP], dir[PATH_CAP];
    clack_cas_root(cas_root, sizeof(cas_root));
    if (!*cas_root || !clack_cas_ensure_dir(cas_root) || !clack_private_dir(cas_root, dir, sizeof(dir))) {
        arena_free(&a); return pgo_fail(req, "cannot create PGO scratch directory", cas_root);
    }
    const char *inst_bin = join(&a, dir, strstr(target, "windows") ? "pgo_inst.exe" : "pgo_inst");
    const char *raw_prof = join(&a, dir, "default.profraw");
    const char *merged_prof = join(&a, dir, "merged.profdata");

    BuildRequest r1 = *req;
    r1.release = true;
    r1.no_cache = true;
    r1.pgo_train = false;
    r1.pgo_use = NULL;
    r1.facts_path = NULL;
    r1.evidence_path = NULL;
    r1.json_diag = false;
    r1.output_path = inst_bin;
    int rc = build_impl_ex(&r1, NULL, 0, false, true, raw_prof);
    if (rc != 0) {
        pgo_fail(req, "PGO instrumented build failed", req->input_path);
        remove(inst_bin); remove(raw_prof); rmdir(dir); arena_free(&a);
        return rc;
    }

    const char **run_argv = arena_alloc(&a, (size_t)(req->run_argc + 4) * sizeof(*run_argv));
    int rn = 0;
    run_argv[rn++] = inst_bin;
    for (int i = 0; i < req->run_argc; ++i) run_argv[rn++] = req->run_argv[i];
    run_argv[rn] = NULL;
    if (req->verbose) fprintf(stderr, "clack: running PGO training binary %s\n", inst_bin);
    StrBuf train_out = {0};
    rc = clack_spawn(run_argv, req->json_diag ? &train_out : NULL, req->json_diag ? SPAWN_MERGE_ERRORS : SPAWN_ERRORS, req->verbose);
    sb_free(&train_out);
    if (rc != 0 || !clack_is_file(raw_prof)) {
        pgo_fail(req, rc ? "PGO training run failed" : "PGO training produced no profile data", raw_prof);
        remove(inst_bin); remove(raw_prof); rmdir(dir); arena_free(&a);
        return 1;
    }

    prof_argv[prof_n++] = "merge";
    prof_argv[prof_n++] = "-output";
    prof_argv[prof_n++] = merged_prof;
    prof_argv[prof_n++] = raw_prof;
    prof_argv[prof_n] = NULL;
    StrBuf merge_err = {0};
    rc = clack_spawn(prof_argv, &merge_err, SPAWN_MERGE_ERRORS, req->verbose);
    if (rc != 0 || !clack_is_file(merged_prof)) {
        if (merge_err.len && !req->json_diag) fwrite(merge_err.data, 1, merge_err.len, stderr);
        sb_free(&merge_err);
        pgo_fail(req, "llvm-profdata merge failed", merged_prof);
        remove(inst_bin); remove(raw_prof); remove(merged_prof); rmdir(dir); arena_free(&a);
        return 1;
    }
    sb_free(&merge_err);

    BuildRequest r2 = *req;
    r2.release = true;
    r2.pgo_train = false;
    r2.pgo_use = merged_prof;
    rc = build_impl_ex(&r2, out_bin_path, out_cap, false, false, NULL);
    remove(inst_bin); remove(raw_prof); remove(merged_prof); rmdir(dir);
    arena_free(&a);
    return rc;
}

int clack_cmd_build(const BuildRequest *req, char *out_bin_path, size_t out_cap) {
    if (req->pgo_train) return build_pgo_train(req, out_bin_path, out_cap);
    return build_impl(req, out_bin_path, out_cap, false, false);
}

/* CLACK_RUNNER is what starts the programs of `clack run`, `test` and `bench`, with its arguments between spaces: `wine`, say. */
static Strings runner_words(Arena *a) {
    Strings words = {0};
    for (const char *s = getenv("CLACK_RUNNER"); s && *(s += strspn(s, " ")); s += strcspn(s, " ")) add(a, &words, arena_strndup(a, s, strcspn(s, " ")));
    return words;
}
static bool starts_here(const char *target) {
    static const char *const systems[] = {"darwin", "linux", "windows"};
    const char *with = getenv("CLACK_RUNNER"), *here = clack_default_target();
    if (with && with[strspn(with, " ")]) return true;
    for (size_t i = 0; i < COUNT(systems); ++i) if (strstr(target, systems[i]) && strstr(here, systems[i])) return true;
    return false;
}

#if defined(__APPLE__) && defined(__aarch64__)
/* What build.sh made of the runtime that is linked into clack-host. Without it there is no clack-host that fits this compiler. */
#ifndef CLACK_HOST_ABI_SHA
#define CLACK_HOST_ABI_SHA ""
#endif

static bool find_clack_host(char *out, size_t cap) {
    char exe[PATH_CAP];
    if (!clack_executable_path(exe, sizeof(exe))) return false;
    char *slash = strrchr(exe, '/');
    if (!slash) return false;
    size_t dir_len = (size_t)(slash - exe);
    if (dir_len + sizeof("/clack-host") > cap) return false;
    memcpy(out, exe, dir_len);
    memcpy(out + dir_len, "/clack-host", sizeof("/clack-host"));
    return clack_is_file(out) && access(out, X_OK) == 0;
}

static bool host_eligible_req(const BuildRequest *r, const char *target, bool test, bool bench,
                              char *host_path, size_t host_cap) {
    if (r->release || r->opt_size || r->no_opt || r->gpu || test || bench || r->output_path ||
        r->pgo_train || r->pgo_use || r->evidence_path || r->facts_path ||
        r->header_out_path || r->antt_out_dir || r->strip_binary) return false;
    if (!target || !eq(target, clack_default_target())) return false;
    const char *runner = getenv("CLACK_RUNNER");
    if (runner && runner[strspn(runner, " \t\r\n")]) return false;
    const char *no_host = getenv("CLACK_NO_HOST");
    if (no_host && *no_host && !eq(no_host, "0")) return false;
    const char *linker = getenv("CLACK_LINKER");
    if (linker && *linker) return false;
    const char *root = getenv("CLACK_ROOT_DIR");  /* another runtime than the one in clack-host */
    if (root && *root) return false;
    if (!*CLACK_HOST_ABI_SHA) return false;
    return find_clack_host(host_path, host_cap);
}

static char *host_answer_path(Build *b) {
    char root[PATH_CAP];
    clack_cas_root(root, sizeof(root));
    return join(&b->arena, root, concat(&b->arena, "hst-", b->question));
}

static bool host_answered(Build *b, char *obj_out, size_t obj_cap) {
    size_t len = 0;
    char *text = *b->question ? clack_read_file_all(host_answer_path(b), &len) : NULL, sha[65];
    bool ok = text && len > 65 && text[64] == '\n';
    for (char *line = ok ? text + 65 : NULL; ok && *line; ) {
        char *end = strchr(line, '\n');
        if (!end || end - line < 66) { ok = false; break; }
        *end = 0;
        ok = *line == '-' ? !clack_file_exists(line + 66)
                          : clack_sha256_file_hex(line + 66, sha) && !strncmp(sha, line + 1, 64);
        line = end + 1;
    }
    if (ok) {
        char obj_key[65];
        memcpy(obj_key, text, 64);
        obj_key[64] = 0;
        ok = clack_cas_lookup_obj(obj_key, obj_out, obj_cap);
    }
    if (ok) clack_cas_used(host_answer_path(b));
    free(text);
    return ok;
}

static void host_remember(Build *b, const char *obj_key) {
    if (!*b->question || !obj_key || !*obj_key || b->diags.count || clack_cfg.read_outside) return;
    StrBuf s = {0};
    sb_printf(&s, "%s\n", obj_key);
    for (int i = 0; i < b->ss.count; ++i)
        if (!b->ss.files[i].in_memory) sb_printf(&s, "+%s %s\n", b->ss.files[i].sha256, b->ss.files[i].path);
    for (int i = 0; i < b->ss.missing_count; ++i)
        sb_printf(&s, "-%064d %s\n", 0, b->ss.missing[i]);
    clack_write_file_atomic(host_answer_path(b), s.data, s.len);
    sb_free(&s);
}

/* False if nothing of the program has run, so that it may be built and started the ordinary way. clack-host says so itself, with a byte
 * through a pipe right before the program starts: its exit status cannot, because a program may end with any. */
static bool spawn_clack_host(Arena *a, const char *host_path, const char *prog_name,
                             const char *obj_path, const BuildRequest *r, int *out_rc) {
    int ready[2];
    if (pipe(ready) != 0) return false;
    for (int i = 0; i < 2; ++i) if (ready[i] >= 0 && ready[i] <= STDERR_FILENO) {  /* clack was started without one of these */
        int up = fcntl(ready[i], F_DUPFD, STDERR_FILENO + 1);
        close(ready[i]);
        ready[i] = up;
    }
    if (ready[0] < 0 || ready[1] < 0 || fcntl(ready[0], F_SETFD, FD_CLOEXEC) != 0 || fcntl(ready[0], F_SETFL, O_NONBLOCK) != 0) {
        for (int i = 0; i < 2; ++i) if (ready[i] >= 0) close(ready[i]);
        return false;
    }
    char ready_fd[16];
    snprintf(ready_fd, sizeof(ready_fd), "%d", ready[1]);
    const char **argv = arena_alloc(a, (size_t)(r->run_argc + 11) * sizeof(*argv));
    int n = 0;
    argv[n++] = host_path;
    argv[n++] = "--abi"; argv[n++] = CLACK_HOST_ABI_SHA;
    argv[n++] = "--ready-fd"; argv[n++] = ready_fd;
    if (prog_name && *prog_name) { argv[n++] = "--argv0"; argv[n++] = prog_name; }
    argv[n++] = obj_path;
    if (r->run_argc > 0) {
        argv[n++] = "--";
        for (int i = 0; i < r->run_argc; ++i) argv[n++] = r->run_argv[i];
    }
    argv[n] = NULL;
    int rc = clack_spawn(argv, NULL, false, r->verbose);
    close(ready[1]);
    char said = 0;
    ssize_t got;
    do got = read(ready[0], &said, 1); while (got < 0 && errno == EINTR);
    close(ready[0]);
    if (got != 1 || said != '1') {
        if (r->verbose) fprintf(stderr, "clack: clack-host requested fallback; using native link\n");
        return false;
    }
    *out_rc = rc;
    return true;
}

/* Fast in-memory execution path via companion `clack-host`.
 * Returns true if execution completed (or failed with user diagnostics; *out_rc set).
 * Returns false to fall back transparently to standard native build+exec. */
static bool try_run_with_host(const BuildRequest *req, const char *target,
                              const char *host_path, int *out_rc) {
    Build b = {0};
    b.req = req;
    b.target = target;
    arena_init(&b.arena);
    sourceset_init(&b.ss);
    diag_init(&b.diags);
    sb_init(&b.c);
    sb_init(&b.h);

    bool handled = false;
    bool cas_locked = false;
    char cas_root[PATH_CAP];
    clack_cas_root(cas_root, sizeof(cas_root));
    if (!*cas_root) goto done;

    cas_locked = clack_cas_use(!req->no_cache || req->eval_source != NULL);
    if (req->eval_source && !clack_file_exists(req->input_path) &&
        (!make_parent(&b.arena, req->input_path) ||
         !clack_write_file_atomic(req->input_path, req->eval_source, strlen(req->eval_source)))) {
        goto done;
    }
    if (!load_project(&b.arena, &b.project, req, b.target) ||
        !load_packages(&b.arena, &b.project, req, b.target, &b.ss)) {
        goto done;
    }
    if (!eq(b.project.crate, "bin") || b.project.sources.n || b.project.flags.n ||
        b.project.libs.n || b.project.frameworks.n || b.project.packages.n || !lean(&b)) {
        goto done;
    }

    b.cc = find_cc(b.target, b.version);
    if (!b.cc || !clack_compiler_id(b.compiler_sha)) goto done;
    find_quick(&b);
    ask(&b, true);

    char cached_obj[PATH_CAP] = "";
    bool answer_hit = !req->no_cache && host_answered(&b, cached_obj, sizeof(cached_obj));
    const char *prog_name = req->eval_source ? "<eval>" : b.project.entry;
    if (answer_hit) {
        if (cas_locked) { clack_cas_leave(!req->no_cache); cas_locked = false; }
        if (!spawn_clack_host(&b.arena, host_path, prog_name, cached_obj, req, out_rc)) {
            if (clack_cas_use(true)) { remove(host_answer_path(&b)); clack_cas_leave(false); }
            goto done;
        }
        handled = true;
        goto done;
    }

    if (!analyze(&b)) {
        if (req->json_diag) diag_print_json(&b.diags, &b.ss, stdout);
        else if (b.diags.count) diag_print_human(&b.diags, &b.ss, stderr);
        *out_rc = 1;
        handled = true;
        goto done;
    }
    if (!generate(&b)) {
        if (req->json_diag) diag_print_json(&b.diags, &b.ss, stdout);
        else if (b.diags.count) diag_print_human(&b.diags, &b.ss, stderr);
        *out_rc = 1;
        handled = true;
        goto done;
    }

    /* Require single translation unit and only core/std/thread/net runtime modules. */
    if (program_parts(&b) != 1) goto done;
    unsigned mods = clack_runtime_mods_used(b.c.data ? b.c.data : "");
    unsigned allowed_mods = CLACK_RT_MOD_STD | CLACK_RT_MOD_THREAD | CLACK_RT_MOD_NET;
    if ((mods & ~allowed_mods) != 0) goto done;

    /* Compute object cache key for generated C. */
    char obj_key[65] = "";
    if (!req->no_cache) {
        StrBuf k = {0};
        sb_push_str(&k, "clack-host-obj-v1:");
        key_part(&k, b.compiler_sha);
        key_part(&k, b.target);
        key_part(&k, b.cc);
        key_part(&k, b.version);
        clack_cc_env_key(&k);
        char csha[65];
        clack_sha256_hex_buf((const uint8_t *)b.c.data, b.c.len, csha);
        key_part(&k, csha);
        clack_sha256_hex_buf((const uint8_t *)k.data, k.len, obj_key);
        sb_free(&k);
        if (clack_cas_lookup_obj(obj_key, cached_obj, sizeof(cached_obj))) {
            if (cas_locked) { clack_cas_leave(!req->no_cache); cas_locked = false; }
            if (b.diags.count) {
                if (req->json_diag) diag_print_json(&b.diags, &b.ss, stderr);
                else diag_print_human(&b.diags, &b.ss, stderr);
            }
            if (!spawn_clack_host(&b.arena, host_path, prog_name, cached_obj, req, out_rc)) goto done;
            if (!req->no_cache && *b.question && clack_cas_use(true)) {
                host_remember(&b, obj_key);
                clack_cas_leave(true);
            }
            handled = true;
            goto done;
        }
    }

    /* Compile program.c -> program.o via clang -O0 -c (no linking!). */
    const char *runs_dir = join(&b.arena, cas_root, "runs");
    if (!clack_mkdir_p(runs_dir) || !clack_private_dir(runs_dir, b.scratch, sizeof(b.scratch))) {
        b.scratch[0] = 0;
        goto done;
    }
    size_t hlen = 0;
    const uint8_t *header = clack_embedded("clack_rt.h", &hlen);
    const char *cpath = temp_path(&b, "program.c");
    const char *opath = temp_path(&b, "program.o");
    if (!header ||
        !clack_write_file_atomic(temp_path(&b, "clack_rt.h"), (const char *)header, hlen) ||
        !clack_write_file_atomic(cpath, b.c.data, b.c.len)) {
        goto done;
    }

    char direct[PATH_CAP] = "", sdk[PATH_CAP] = "", ver_tmp[VERSION_CAP] = "";
    const char *cc_env = getenv("CC");
    bool known = !(cc_env && *cc_env) &&
                 clack_cc_identity(b.cc, ver_tmp, sizeof(ver_tmp), direct, sdk) && *direct;
    const char *cc_argv[32];
    int n = clack_cc_args(cc_argv, known ? direct : b.cc, b.version, b.target, 0, false);
    if (n < 0) goto done;
    /* Strip -g for ephemeral host objects: faster clang compile and smaller .o. */
    int m = 0;
    for (int i = 0; i < n; ++i) if (!eq(cc_argv[i], "-g")) cc_argv[m++] = cc_argv[i];
    n = m;
    if (known && *sdk) { cc_argv[n++] = "-isysroot"; cc_argv[n++] = sdk; }
    cc_argv[n++] = "-DCLACK_LEAN";
    n = unnamed(&b, cc_argv, n);
    cc_argv[n++] = "-c";
    cc_argv[n++] = cpath;
    cc_argv[n++] = "-o";
    cc_argv[n++] = opath;
    cc_argv[n] = NULL;

    if (tool(&b, cc_argv, n, true) != 0) goto done;

    /* Release CAS lock BEFORE executing user code (prevents deadlock on nested clack). */
    if (cas_locked) { clack_cas_leave(false); cas_locked = false; }

    if (b.diags.count) {
        if (req->json_diag) diag_print_json(&b.diags, &b.ss, stderr);
        else diag_print_human(&b.diags, &b.ss, stderr);
    }

    if (!spawn_clack_host(&b.arena, host_path, prog_name, opath, req, out_rc)) goto done;

    if (!req->no_cache && *obj_key && clack_cas_use(true)) {
        if (clack_cas_store_obj(obj_key, opath)) host_remember(&b, obj_key);
        clack_cas_leave(true);
    }
    handled = true;

done:
    cleanup_build(&b);
    if (cas_locked) clack_cas_leave(!req->no_cache && handled);
    return handled;
}
#endif

static int run_impl(const BuildRequest *req, bool test, bool bench) {
    BuildRequest r = *req;
    r.test_mode = test;
    r.bench_mode = bench;
    r.check_only = false;
    r.crate_type = "bin";
    const char *target = resolve_target(r.target);
    if (target && !test && !bench && eq(target, "wasm32-unknown-unknown")) return complain("a module of functions is started by its host; `clack run` can start a program for --target wasm32-wasi, not for", target);
    if (bench && clack_is_wasm(target)) return complain("`clack bench` measures programs for this machine, not for", target);
    if (target && !clack_is_wasm(target) && !starts_here(target)) return complain("this system cannot start its programs; name what can in CLACK_RUNNER (`wine`, say), or use `clack build`. The target is", target);
    if (bench) r.release = true;
#if defined(__APPLE__) && defined(__aarch64__)
    {
        char host_path[PATH_CAP];
        int host_rc = 0;
        if (host_eligible_req(&r, target, test, bench, host_path, sizeof(host_path)) &&
            try_run_with_host(&r, target, host_path, &host_rc)) {
            return host_rc;
        }
    }
#endif
    TestRun tests = {0};
    if (test && !clack_is_wasm(target)) { r.tests = &tests; tests.program_wanted = req->output_path != NULL; }
    if (bench && r.against) r.bench_mode = false;  /* the program itself */
    char run_out[PATH_CAP];
    if (!r.output_path) {
        char cas_root[PATH_CAP];
        clack_cas_root(cas_root, sizeof(cas_root));
        if (!*cas_root) return complain("missing cache root", "set CLACK_CACHE_DIR");
        if ((size_t)snprintf(run_out, sizeof(run_out), "%s/runs/clack_run_%ld_%lld%s", cas_root,
                             (long)getpid(), (long long)clack_now_ns(),
                             target && strstr(target, "windows") ? ".exe" : "") >= sizeof(run_out))
            return complain("cache path too long", cas_root);
        r.output_path = run_out;
    }
    char output[PATH_CAP];
    bool ephemeral = !req->output_path;
    checked.wanted = ephemeral && !test && !bench && !r.no_cache && !clack_is_wasm(target);
    *checked.path = 0;
    int rc = build_impl(&r, output, sizeof(output), false, ephemeral);
    checked.wanted = false;
    struct stat before = {0};
    bool ran = false;
    if (!rc && *checked.path && stat(output, &before)) *checked.path = 0;
    if (!rc && tests.over) rc = tests.code;
    else if (!rc && bench) rc = clack_bench_run(&r, output);
    else if (!rc) {
        Arena a;
        arena_init(&a);
        Strings runner = runner_words(&a);
        const char **argv = arena_alloc(&a, (size_t)(r.run_argc + runner.n + 20) * sizeof(*argv));
        int n = 0;
        if (clack_is_wasm(target)) { if (!(n = clack_wasm_runner(&a, output, argv))) rc = 1; }
        else if (runner.n) { memcpy(argv, runner.v, sizeof(*argv) * (size_t)runner.n); n = runner.n; argv[n++] = output; }
        else argv[n++] = basename_of(output) == output ? concat(&a, "./", output) : output;
        int own = n;
        if (test && r.json_diag) argv[n++] = "--json";
        const char *plan = r.tests ? tests_plan(&r, &tests, output) : NULL;
        if (plan) { argv[n++] = "--clack-plan"; argv[n++] = plan; }
        for (int i = 0; i < r.run_argc; ++i) argv[n++] = r.run_argv[i];
        argv[n] = NULL;
        if (n && test && clack_is_wasm(target)) rc = clack_wasm_test(&a, argv, own, r.verbose);
        else if (n) { rc = clack_spawn(argv, NULL, false, r.verbose); ran = true; }
        if (plan) tests_done(&r, &tests, plan);
        arena_free(&a);
    }
    if (r.tests) arena_free(&tests.arena);
    if (ephemeral && !tests.over && !(ran && keep_checked(run_out, &before)) && remove(run_out) && errno != ENOENT)
        fprintf(stderr, "clack: cannot remove temporary executable %s: %s\n", run_out, strerror(errno));
    return rc;
}

#ifndef _WIN32
typedef struct DiffRun {
    StrBuf out, err;
    int exit_code;
    int sig;
    bool timed_out;
    bool failed;
} DiffRun;

static int read_fd_into(int fd, StrBuf *buf) {
    char tmp[4096];
    ssize_t n = read(fd, tmp, sizeof(tmp));
    if (n > 0) { sb_push_len(buf, tmp, (size_t)n); return 1; }
    if (n == 0) return 0;
    return (errno == EINTR || errno == EAGAIN) ? 1 : -1;
}

static long elapsed_since_ms(struct timespec t0) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - t0.tv_sec) * 1000L + (now.tv_nsec - t0.tv_nsec) / 1000000L;
}

static DiffRun exec_captured(const char *exe, const char *const *argv, bool use_path, const char *stdin_path, int timeout_ms) {
    DiffRun r = {0};
    int po[2], pe[2], px[2];
    if (pipe(po) != 0) { r.failed = true; return r; }
    if (pipe(pe) != 0) { close(po[0]); close(po[1]); r.failed = true; return r; }
    if (pipe(px) != 0) { close(po[0]); close(po[1]); close(pe[0]); close(pe[1]); r.failed = true; return r; }
    fcntl(px[1], F_SETFD, FD_CLOEXEC);
    pid_t pid = fork();
    if (pid < 0) {
        close(po[0]); close(po[1]); close(pe[0]); close(pe[1]); close(px[0]); close(px[1]);
        r.failed = true; return r;
    }
    if (pid == 0) {
        close(px[0]);
        dup2(po[1], STDOUT_FILENO);
        dup2(pe[1], STDERR_FILENO);
        close(po[0]); close(po[1]); close(pe[0]); close(pe[1]);
        int in_fd = open(stdin_path ? stdin_path : "/dev/null", O_RDONLY);
        if (in_fd < 0) { int e = errno; (void)write(px[1], &e, sizeof(e)); _exit(127); }
        dup2(in_fd, STDIN_FILENO); close(in_fd);
        setenv("CLACK_BACKTRACE", "0", 0);
        if (use_path) execvp(exe, (char *const *)argv);
        else execv(exe, (char *const *)argv);
        int e = errno;
        (void)write(px[1], &e, sizeof(e));
        _exit(127);
    }
    close(po[1]); close(pe[1]); close(px[1]);
    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    fcntl(px[0], F_SETFL, O_NONBLOCK);
    for (;;) {
        long elapsed_ms = elapsed_since_ms(t0);
        if (timeout_ms > 0 && elapsed_ms >= timeout_ms) {
            close(px[0]); close(po[0]); close(pe[0]);
            kill(pid, SIGKILL);
            int st0 = 0; while (waitpid(pid, &st0, 0) < 0 && errno == EINTR) {}
            r.timed_out = true;
            return r;
        }
        struct pollfd xpfd = {.fd = px[0], .events = POLLIN};
        int wms = timeout_ms > 0 ? (int)(timeout_ms - elapsed_ms) : 100;
        if (wms > 100) wms = 100;
        int pr = poll(&xpfd, 1, wms);
        if (pr == 0) continue;
        if (pr < 0 && errno == EINTR) continue;
        int exec_err = 0;
        ssize_t xn = pr < 0 ? -1 : read(px[0], &exec_err, sizeof(exec_err));
        if (xn < 0 && (errno == EINTR || errno == EAGAIN)) continue;
        close(px[0]);
        if (xn != 0) {
            close(po[0]); close(pe[0]);
            kill(pid, SIGKILL);
            int st0 = 0; while (waitpid(pid, &st0, 0) < 0 && errno == EINTR) {}
            r.failed = true;
            return r;
        }
        break;
    }
    fcntl(po[0], F_SETFL, O_NONBLOCK);
    fcntl(pe[0], F_SETFL, O_NONBLOCK);
    bool o_open = true, e_open = true, exited = false;
    int st = 0;
    while (o_open || e_open || !exited) {
        long elapsed_ms = elapsed_since_ms(t0);
        if (timeout_ms > 0 && elapsed_ms >= timeout_ms) {
            r.timed_out = true;
            if (!exited) kill(pid, SIGKILL);
            break;
        }
        if (o_open || e_open) {
            struct pollfd fds[2];
            int nfds = 0, oi = -1, ei = -1;
            if (o_open) { oi = nfds; fds[nfds++] = (struct pollfd){.fd = po[0], .events = POLLIN}; }
            if (e_open) { ei = nfds; fds[nfds++] = (struct pollfd){.fd = pe[0], .events = POLLIN}; }
            int wait_ms = timeout_ms > 0 ? (int)(timeout_ms - elapsed_ms) : 100;
            if (wait_ms > 100) wait_ms = 100;
            if (wait_ms < 1) wait_ms = 1;
            int pr = poll(fds, (nfds_t)nfds, wait_ms);
            if (pr < 0 && errno != EINTR) { r.failed = true; if (!exited) kill(pid, SIGKILL); break; }
            if (pr > 0) {
                if (oi >= 0 && (fds[oi].revents & (POLLIN | POLLHUP | POLLERR))) {
                    int rr = read_fd_into(po[0], &r.out);
                    if (rr < 0) { r.failed = true; close(po[0]); o_open = false; }
                    else if (rr == 0) { close(po[0]); o_open = false; }
                }
                if (ei >= 0 && (fds[ei].revents & (POLLIN | POLLHUP | POLLERR))) {
                    int rr = read_fd_into(pe[0], &r.err);
                    if (rr < 0) { r.failed = true; close(pe[0]); e_open = false; }
                    else if (rr == 0) { close(pe[0]); e_open = false; }
                }
            }
        }
        if (!exited) {
            pid_t wr = waitpid(pid, &st, WNOHANG);
            if (wr == pid) exited = true;
            else if (wr < 0 && errno != EINTR) { r.failed = true; break; }
            else if (!o_open && !e_open) {
                struct timespec sl = {.tv_sec = 0, .tv_nsec = 10000000L};
                nanosleep(&sl, NULL);
            }
        }
    }
    if (o_open) close(po[0]);
    if (e_open) close(pe[0]);
    if (!exited) {
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    }
    if (WIFEXITED(st)) r.exit_code = WEXITSTATUS(st);
    else if (WIFSIGNALED(st)) { r.sig = WTERMSIG(st); r.exit_code = 128 + r.sig; }
    return r;
}

static size_t first_diff_offset(const StrBuf *a, const StrBuf *b, size_t *out_line) {
    size_t n = a->len < b->len ? a->len : b->len, line = 1;
    for (size_t i = 0; i < n; ++i) {
        if (a->data[i] != b->data[i]) { *out_line = line; return i; }
        if (a->data[i] == '\n') ++line;
    }
    *out_line = line;
    return n;
}

static int run_diff_opt(const BuildRequest *req) {
    const char *target = resolve_target(req->target);
    if (!target || clack_is_wasm(target) || !starts_here(target)) {
        complain("--diff-opt requires a native runnable target", target ? target : "");
        return 2;
    }
    char cas_root[PATH_CAP], dir[PATH_CAP];
    clack_cas_root(cas_root, sizeof(cas_root));
    if (!*cas_root || !clack_cas_ensure_dir(cas_root) || !clack_private_dir(cas_root, dir, sizeof(dir))) {
        complain("cannot create --diff-opt scratch directory", cas_root);
        return 2;
    }
    Arena a;
    arena_init(&a);
    const char *ref_bin = join(&a, dir, "ref_bin");
    const char *opt_bin = join(&a, dir, "opt_bin");
    int timeout_ms = 30000;
    const char *env_t = getenv("CLACK_DIFF_TIMEOUT");
    if (env_t && atoi(env_t) > 0) timeout_ms = atoi(env_t) * 1000;

    const char *stdin_file = NULL;
    struct stat in_st;
    if (!isatty(STDIN_FILENO) && fstat(STDIN_FILENO, &in_st) == 0 &&
        !(S_ISCHR(in_st.st_mode) && in_st.st_size == 0)) {
        StrBuf inbuf = {0};
        struct timespec st0;
        clock_gettime(CLOCK_MONOTONIC, &st0);
        bool stdin_err = false;
        int old_fl = fcntl(STDIN_FILENO, F_GETFL, 0);
        if (old_fl >= 0 && !S_ISREG(in_st.st_mode)) fcntl(STDIN_FILENO, F_SETFL, old_fl | O_NONBLOCK);
        for (;;) {
            if (!S_ISREG(in_st.st_mode)) {
                long rem = timeout_ms - elapsed_since_ms(st0);
                if (rem <= 0) { stdin_err = true; break; }
                struct pollfd pfd = {.fd = STDIN_FILENO, .events = POLLIN};
                int pr = poll(&pfd, 1, (int)(rem > 250 ? 250 : rem));
                if (pr == 0) continue;
                if (pr < 0) { if (errno == EINTR) continue; stdin_err = true; break; }
            }
            char tmp[4096];
            ssize_t got = read(STDIN_FILENO, tmp, sizeof(tmp));
            if (got > 0) { sb_push_len(&inbuf, tmp, (size_t)got); continue; }
            if (got == 0) break;
            if (errno == EINTR || errno == EAGAIN) continue;
            stdin_err = true;
            break;
        }
        if (old_fl >= 0 && !S_ISREG(in_st.st_mode)) fcntl(STDIN_FILENO, F_SETFL, old_fl);
        if (!stdin_err && inbuf.len > 0) {
            stdin_file = join(&a, dir, "stdin.bin");
            if (!clack_write_file_atomic(stdin_file, inbuf.data, inbuf.len)) stdin_err = true;
        }
        sb_free(&inbuf);
        if (stdin_err) {
            if (req->json_diag)
                printf("{\"schema_version\":\"%s\",\"status\":\"inconclusive\",\"reason\":\"stdin capture failed or timed out\"}\n", CLACK_SCHEMA_VERSION);
            else fprintf(stderr, "clack --diff-opt: INCONCLUSIVE (stdin capture failed or timed out)\n");
            if (stdin_file) remove(stdin_file); rmdir(dir); arena_free(&a);
            return 2;
        }
    }

    BuildRequest r_ref = *req;
    r_ref.release = true;
    r_ref.crate_type = "bin";
    r_ref.no_opt = true;
    r_ref.opt_size = false;
    r_ref.diff_opt = false;
    r_ref.no_cache = true;
    r_ref.json_diag = false;
    r_ref.output_path = ref_bin;
    int rc_ref = build_impl(&r_ref, NULL, 0, false, true);

    BuildRequest r_opt = *req;
    r_opt.release = true;
    r_opt.crate_type = "bin";
    r_opt.no_opt = false;
    r_opt.diff_opt = false;
    r_opt.json_diag = false;
    r_opt.output_path = opt_bin;
    int rc_opt = rc_ref == 0 ? build_impl(&r_opt, NULL, 0, false, true) : 1;

    if (rc_ref != 0 || rc_opt != 0) {
        if (req->json_diag)
            printf("{\"schema_version\":\"%s\",\"status\":\"inconclusive\",\"reason\":\"build failed\"}\n", CLACK_SCHEMA_VERSION);
        remove(ref_bin); remove(opt_bin); if (stdin_file) remove(stdin_file); rmdir(dir);
        arena_free(&a);
        return 2;
    }

    Strings runner = runner_words(&a);
    const char *run_slot = join(&a, dir, "program");
    const char **argv = arena_alloc(&a, (size_t)(req->run_argc + runner.n + 3) * sizeof(*argv));
    int rn = 0;
    if (runner.n) {
        for (int i = 0; i < runner.n; ++i) argv[rn++] = runner.v[i];
        argv[rn++] = run_slot;
    } else {
        argv[rn++] = "clack-diff-opt";
    }
    for (int i = 0; i < req->run_argc; ++i) argv[rn++] = req->run_argv[i];
    argv[rn] = NULL;

    DiffRun dref = {0}, dopt = {0};
    if (rename(ref_bin, run_slot) != 0) dref.failed = true;
    else dref = exec_captured(runner.n ? runner.v[0] : run_slot, argv, runner.n > 0, stdin_file, timeout_ms);
    remove(run_slot);
    if (rename(opt_bin, run_slot) != 0) dopt.failed = true;
    else dopt = exec_captured(runner.n ? runner.v[0] : run_slot, argv, runner.n > 0, stdin_file, timeout_ms);
    remove(run_slot);

    int status_rc = 0;
    const char *kind = "match";
    const char *stream = NULL;
    size_t diff_off = 0, diff_line = 1;
    if (dref.failed || dopt.failed || dref.timed_out || dopt.timed_out) {
        status_rc = 2;
        kind = "inconclusive";
    } else if (dref.exit_code != dopt.exit_code || dref.sig != dopt.sig) {
        status_rc = 1; kind = "mismatch"; stream = "exit";
    } else if (dref.out.len != dopt.out.len || (dref.out.len && memcmp(dref.out.data, dopt.out.data, dref.out.len))) {
        status_rc = 1; kind = "mismatch"; stream = "stdout";
        diff_off = first_diff_offset(&dref.out, &dopt.out, &diff_line);
    } else if (dref.err.len != dopt.err.len || (dref.err.len && memcmp(dref.err.data, dopt.err.data, dref.err.len))) {
        status_rc = 1; kind = "mismatch"; stream = "stderr";
        diff_off = first_diff_offset(&dref.err, &dopt.err, &diff_line);
    }

    if (req->json_diag) {
        StrBuf j = {0};
        sb_printf(&j, "{\"schema_version\":\"%s\",\"status\":\"%s\",\"ref\":{\"exit\":%d,\"signal\":%d,\"timed_out\":%s,\"stdout_bytes\":%zu,\"stderr_bytes\":%zu},\"opt\":{\"exit\":%d,\"signal\":%d,\"timed_out\":%s,\"stdout_bytes\":%zu,\"stderr_bytes\":%zu}",
                  CLACK_SCHEMA_VERSION, kind,
                  dref.exit_code, dref.sig, dref.timed_out ? "true" : "false", dref.out.len, dref.err.len,
                  dopt.exit_code, dopt.sig, dopt.timed_out ? "true" : "false", dopt.out.len, dopt.err.len);
        if (stream) sb_printf(&j, ",\"diff\":{\"stream\":\"%s\",\"byte\":%zu,\"line\":%zu}", stream, diff_off, diff_line);
        sb_push_str(&j, "}\n");
        fwrite(j.data, 1, j.len, stdout);
        sb_free(&j);
    } else if (status_rc == 0) {
        if (dopt.out.len) fwrite(dopt.out.data, 1, dopt.out.len, stdout);
        if (dopt.err.len) fwrite(dopt.err.data, 1, dopt.err.len, stderr);
        fprintf(stderr, "clack --diff-opt: OK (exit=%d, stdout=%zu B, stderr=%zu B)\n",
                dopt.exit_code, dopt.out.len, dopt.err.len);
    } else if (status_rc == 1) {
        fprintf(stderr, "clack --diff-opt: MISMATCH in %s (ref exit=%d sig=%d stdout=%zuB stderr=%zuB; opt exit=%d sig=%d stdout=%zuB stderr=%zuB",
                stream, dref.exit_code, dref.sig, dref.out.len, dref.err.len,
                dopt.exit_code, dopt.sig, dopt.out.len, dopt.err.len);
        if (!eq(stream, "exit")) fprintf(stderr, "; first diff at byte %zu line %zu", diff_off, diff_line);
        fprintf(stderr, ")\n");
    } else {
        fprintf(stderr, "clack --diff-opt: INCONCLUSIVE (ref timed_out=%d failed=%d, opt timed_out=%d failed=%d)\n",
                dref.timed_out, dref.failed, dopt.timed_out, dopt.failed);
    }

    sb_free(&dref.out); sb_free(&dref.err);
    sb_free(&dopt.out); sb_free(&dopt.err);
    remove(ref_bin); remove(opt_bin); if (stdin_file) remove(stdin_file); rmdir(dir);
    arena_free(&a);
    return status_rc;
}
#else
static int run_diff_opt(const BuildRequest *req) {
    (void)req;
    complain("--diff-opt is not yet supported on Windows", "run");
    return 2;
}
#endif

int clack_cmd_run(const BuildRequest *r) {
    if (r->diff_opt) return run_diff_opt(r);
    return run_impl(r, false, false);
}

/* A snippet may quote a whole program. Only a top-level `fn main` supplies
 * the entry point; leave diagnostics to the build of the resulting file. */
static bool eval_has_main(const char *code, size_t *attrs) {
    if (!strchr(code, '#') && (!strstr(code, "main") || !strstr(code, "fn"))) return false;
    SourceFile file = {.data = (char *)code, .len = strlen(code)};
    Arena arena;
    DiagList diags;
    TokenList tokens;
    arena_init(&arena);
    diag_init(&diags);
    clack_lex(&arena, &file, false, &tokens, &diags);
    /* Inner attributes belong to the file, not the synthetic main. Keep
     * their original bytes, including any leading comments and newlines. */
    int body = 0;
    while (body + 2 < tokens.count && tokens.items[body].kind == TOK_HASH &&
           tokens.items[body + 1].kind == TOK_BANG && tokens.items[body + 2].kind == TOK_LBRACKET) {
        body = clack_tree_end(tokens.items, body + 2);
        *attrs = tokens.items[body - 1].span.end;
    }
    bool found = false;
    int depth = 0;
    for (int i = body; i + 1 < tokens.count; ++i) {
        TokenKind k = tokens.items[i].kind;
        if (k == TOK_LPAREN || k == TOK_LBRACKET || k == TOK_LBRACE) ++depth;
        if (k == TOK_RPAREN || k == TOK_RBRACKET || k == TOK_RBRACE) --depth;
        if (!depth && k == TOK_FN) {
            const Token *name = &tokens.items[i + 1];
            if (name->kind == TOK_IDENT && name->len == 4 && !memcmp(name->text, "main", 4)) {
                found = true;
                break;
            }
        }
    }
    clack_token_list_free(&tokens);
    diag_free(&diags);
    arena_free(&arena);
    return found;
}

int clack_cmd_eval(const BuildRequest *req, const char *code) {
    char cas_root[PATH_CAP];
    clack_cas_root(cas_root, sizeof(cas_root));
    if (!*cas_root) return complain("missing cache root", "set CLACK_CACHE_DIR");
    StrBuf input = {0}, src = {0};
    bool from_arg = !eq(code, "-");
    if (!from_arg) {
        if (!clack_read_stream(stdin, &input)) {
            sb_free(&input);
            return complain("cannot read eval source from stdin", strerror(errno));
        }
        if (input.len && memchr(input.data, 0, input.len)) {
            sb_free(&input);
            return complain("invalid eval source on stdin", "unexpected NUL byte");
        }
        code = input.data ? input.data : "";
    }
    size_t attrs = 0;
    if (eval_has_main(code, &attrs)) {
        sb_push_str(&src, code);
        sb_push_char(&src, '\n');
    } else {
        sb_push_len(&src, code, attrs);
        sb_push_str(&src, "fn main() { ");
        sb_push_str(&src, code + attrs);
        sb_push_str(&src, "\n;\n}\n");
    }
    sb_free(&input);
    char sha[65];
    clack_sha256_hex_buf((const uint8_t *)src.data, src.len, sha);
    char script_path[PATH_CAP];
    if ((size_t)snprintf(script_path, sizeof(script_path), "%s/eval/e-%s.clack", cas_root, sha) >= sizeof(script_path)) {
        sb_free(&src);
        return complain("cache path too long", cas_root);
    }
    BuildRequest r = *req;
    r.input_path = script_path;
    r.eval_source = src.data;
    r.eval_from_arg = from_arg;
    int rc = run_impl(&r, false, false);
    sb_free(&src);
    return rc;
}

int clack_cmd_test(const BuildRequest *r) { return run_impl(r, true, false); }
int clack_cmd_bench(const BuildRequest *r) { return run_impl(r, false, true); }
int clack_cmd_check(const BuildRequest *req) {
    if (req->fix) return clack_cmd_check_fix(req);
    BuildRequest r = *req;
    r.check_only = true;
    return r.verify_strict || r.evidence_path || r.facts_path || r.antt_out_dir || r.header_out_path ? build_impl(&r, NULL, 0, false, false) : check_impl(&r, false);
}
int clack_cmd_verify(const BuildRequest *req) {
    BuildRequest r = *req;
    r.check_only = true;
    return build_impl(&r, NULL, 0, true, false);
}

static bool write_new(Arena *a, const char *path, const char *text) {
    if (clack_file_exists(path) || !make_parent(a, path) || !clack_write_file_atomic(path, text, strlen(text))) {
        complain("cannot create file (will not overwrite)", path); return false;
    }
    return true;
}

static bool write_manifest(Arena *a, const char *root, const char *name, bool library) {
    StrBuf s;
    sb_init(&s);
    sb_printf(&s, "[package]\nname = \"%s\"\nversion = \"0.1.0\"\nentry = \"src/%s.clack\"\ncrate_type = \"%s\"\n",
              name, library ? "lib" : "main", library ? "staticlib" : "bin");
    bool ok = write_new(a, join(a, root, "clack.toml"), s.data);
    sb_free(&s);
    return ok;
}

int clack_cmd_new(const char *path) {
    const char *name = basename_of(path);
    if (!valid_name(name)) return complain("invalid project name", name);
    if (clack_file_exists(path) || clack_is_dir(path)) return complain("path already exists", path);
    Arena a;
    arena_init(&a);
    const char *program =
        "fn identity(x: i64) -> i64\n"
        "    ensures { result == x }\n"
        "{\n"
        "    x\n"
        "}\n\n"
        "fn main() {\n"
        "    println!(\"Hello, Clack!\");\n"
        "}\n\n"
        "#[test]\n"
        "fn identity_preserves_value() {\n"
        "    assert_eq!(identity(42), 42);\n"
        "}\n";
    bool ok = write_manifest(&a, path, name, false) && write_new(&a, join(&a, path, "src/main.clack"), program);
    if (ok) printf("Created %s. Run it with `clack run %s`.\n", name, path);
    arena_free(&a);
    return ok ? 0 : 1;
}

static void cache_json(StrBuf *s, CasStats stats) {
    sb_push_str(s, "{\"root_dir\":");
    sb_push_json_str(s, stats.root_dir);
    sb_printf(s, ",\"entry_count\":%d,\"total_bytes\":%lld}", stats.entry_count, (long long)stats.total_bytes);
}

int clack_cmd_cache(const char *subcmd, const char *max_size, const char *older_than, bool json_out) {
    bool gc = subcmd && eq(subcmd, "gc");
    if (subcmd && !gc && !eq(subcmd, "stats")) return complain("expected cache stats or cache gc", subcmd);
    if (!gc && (max_size || older_than)) return complain("--max-size and --older-than are only valid for cache gc", subcmd ? subcmd : "stats");
    int removed = gc ? clack_cas_gc(max_size, older_than) : 0;
    if (removed < 0) return 1;
    CasStats stats = clack_cas_stats();
    if (json_out) {
        StrBuf s;
        sb_init(&s);
        cache_json(&s, stats);
        if (gc) {
            s.data[--s.len] = 0;
            sb_printf(&s, ",\"removed\":%d}", removed);
        }
        puts(s.data);
        sb_free(&s);
    } else {
        if (gc) printf("Removed %d entries\n", removed);
        printf("Cache: %s\nEntries: %d\nBytes: %lld\n", stats.root_dir, stats.entry_count, (long long)stats.total_bytes);
    }
    return !stats.root_dir[0];
}

static bool probe_tool(const char *tool, const char *flag) {
    const char *argv[] = {tool, flag, NULL};
    StrBuf text;
    sb_init(&text);
    int rc = clack_spawn(argv, &text, true, false);
    sb_free(&text);
    return rc == 0;
}

int clack_cmd_doctor(bool json_out) {
    char version[VERSION_CAP] = {0};
    const char *target = clack_default_target(), *cc = find_cc(target, version);
    if (cc && !clack_cc_version(cc, version, sizeof(version))) cc = NULL;
    const char *linker = cc && clack_is_msvc(cc) ? "link" : "ld";
    bool ld_ok = probe_tool(linker, eq(linker, "link") ? "/?" :
#ifdef __APPLE__
                            "-v"
#else
                            "--version"
#endif
                            );
    bool antt = probe_tool("antt", "--version");
    CasStats stats = clack_cas_stats();
    const WasmTools *wasm = clack_wasm_tools();
    StrBuf missing = {0};
    if (!wasm->cc || !wasm->ld) clack_wasm_missing(&missing);
    if (json_out) {
        StrBuf s;
        sb_init(&s);
        sb_push_str(&s, "{\"schema_version\":\"" CLACK_SCHEMA_VERSION "\",\"version\":\"" CLACK_VERSION "\",\"host_os\":");
        sb_push_json_str(&s, clack_host_os());
        sb_push_str(&s, ",\"host_arch\":"); sb_push_json_str(&s, clack_host_arch());
        sb_push_str(&s, ",\"default_target\":"); sb_push_json_str(&s, target);
        sb_push_str(&s, ",\"cc\":"); sb_push_json_str(&s, cc ? cc : "");
        sb_push_str(&s, ",\"cc_version\":"); sb_push_json_str(&s, version);
        sb_printf(&s, ",\"linker\":\"%s\",\"linker_available\":%s,\"antt\":%s,\"cache\":", linker,
                  ld_ok ? "true" : "false", antt ? "true" : "false");
        cache_json(&s, stats);
        sb_push_str(&s, ",\"wasm_cc\":"); sb_push_json_str(&s, wasm->cc ? wasm->cc : "");
        sb_push_str(&s, ",\"wasm_ld\":"); sb_push_json_str(&s, wasm->ld ? wasm->ld : "");
        sb_push_str(&s, ",\"wasm_missing\":"); sb_push_json_str(&s, missing.data ? missing.data : "");
        sb_push_str(&s, ",\"supported_targets\":[");
        for (size_t i = 0; i < COUNT(targets); ++i) {
            if (i) sb_push_char(&s, ',');
            sb_push_json_str(&s, targets[i]);
        }
        sb_push_str(&s, "]}");
        puts(s.data);
        sb_free(&s);
    } else {
        printf("Clack %s\nHost: %s %s (%s)\nC compiler: %s %.*s\nLinker: %s (%s)\nAnTT: %s\n",
               CLACK_VERSION, clack_host_os(), clack_host_arch(), target, cc ? cc : "missing",
               (int)strcspn(version, "\r\n"), version, linker, ld_ok ? "available" : "missing",
               antt ? "available" : "not installed (optional)");
        if (missing.len) printf("WebAssembly: not available (optional): %s.\n", missing.data);
        else printf("WebAssembly: %s with %s (%s)\n", wasm->cc, wasm->ld, wasm->said);
        printf("Cache: %s (%d entries, %lld bytes)\nSupported targets (require corresponding SDK/toolchain):\n",
               stats.root_dir, stats.entry_count, (long long)stats.total_bytes);
        for (size_t i = 0; i < COUNT(targets); ++i) printf("  %s\n", targets[i]);
    }
    sb_free(&missing);
    return !cc || !ld_ok;
}

/* Formatting is token-based. Copy literal and comment bytes from the source
 * snapshot, not from decoded token values. Keep ambiguous operators tight
 * when they were tight in the input (references, generics and unary signs). */
typedef struct Formatter {
    StrBuf *out;
    int depth, parens, brackets;
    bool newline, blank, tight;
    TokenKind prev;
} Formatter;

static void fmt_start(Formatter *f, bool space, int extra) {
    StrBuf *s = f->out;
    if (f->newline || !s->len) {
        if (s->len) {
            sb_push_char(s, '\n');
            if (f->blank) sb_push_char(s, '\n');
        }
        for (int i = 0; i < f->depth + extra; ++i) sb_push_str(s, "    ");
    } else if (space) sb_push_char(s, ' ');
    f->newline = false;
    f->blank = false;
}

static void fmt_trivia(Formatter *f, const char *s, const char *end) {
    int lines = 0;
    while (s < end) {
        if (*s == '\n') { ++lines; ++s; continue; }
        if (isspace((unsigned char)*s)) { ++s; continue; }
        const char *start = s;
        bool line = s + 1 < end && s[0] == '/' && s[1] == '/';
        if (line) while (s < end && *s != '\n' && *s != '\r') ++s;
        else if (s + 1 < end && s[0] == '/' && s[1] == '*') {
            int depth = 1;
            s += 2;
            while (s + 1 < end && depth) {
                if (s[0] == '/' && s[1] == '*') { ++depth; s += 2; }
                else if (s[0] == '*' && s[1] == '/') { --depth; s += 2; }
                else ++s;
            }
        } else ++s;
        f->newline = lines > 0;
        f->blank = lines > 1;
        fmt_start(f, true, 0);
        sb_push_len(f->out, start, (size_t)(s - start));
        f->newline = line;
        lines = 0;
    }
    if (lines) f->newline = true;
    if (lines > 1) f->blank = true;
}

static bool value_token(TokenKind k) {
    return (k >= TOK_IDENT && k <= TOK_CHAR_LIT) || k == TOK_TRUE || k == TOK_FALSE ||
        k == TOK_SELF_LOWER || k == TOK_SELF_UPPER || k == TOK_RPAREN || k == TOK_RBRACKET ||
        k == TOK_RBRACE || k == TOK_QUESTION;
}

static bool format_source(Arena *a, const SourceFile *file, StrBuf *out, DiagList *dl) {
    TokenList t = {0};
    if (!clack_lex(a, file, file->is_rust_dialect, &t, dl) || dl->error_count) { clack_token_list_free(&t); return false; }
    Formatter f = {.out = out};
    size_t offset = 0;
    bool attr = false, inline_clause = false;
    for (int i = 0; i < t.count; ++i) {
        Token *tok = &t.items[i];
        TokenKind k = tok->kind, prev = f.prev;
        if (k == TOK_EOF) break;
        size_t start = tok->span.start, end = tok->span.end;
        if (start < offset || end <= start || end > file->len) { clack_token_list_free(&t); return false; }
        bool gap = start != offset;
        fmt_trivia(&f, file->data + offset, file->data + start);
        TokenKind next = i + 1 < t.count ? t.items[i + 1].kind : TOK_EOF;
        bool clause = (k == TOK_REQUIRES || k == TOK_ENSURES || k == TOK_INVARIANT) && prev != TOK_LBRACKET;
        if (clause) f.newline = true;
        if (k == TOK_LBRACE && (prev == TOK_REQUIRES || prev == TOK_ENSURES || prev == TOK_INVARIANT)) {
            /* Preserve short, single-line contracts such as the new-project template. */
            for (int j = i + 1; j < t.count && t.items[j].span.line == tok->span.line; ++j) {
                if (t.items[j].kind == TOK_LBRACE) break;
                if (t.items[j].kind == TOK_RBRACE) { inline_clause = true; break; }
            }
        }
        if (k == TOK_RBRACE) {
            if (f.depth) --f.depth;
            if (prev != TOK_LBRACE && !inline_clause) f.newline = true;
            inline_clause = false;
        }
        bool space = !f.tight;
        if (k == TOK_COMMA || k == TOK_SEMI || k == TOK_COLON || k == TOK_DOT ||
            k == TOK_RPAREN || k == TOK_RBRACKET || k == TOK_QUESTION || k == TOK_COLONCOLON ||
            k == TOK_DOTDOT || k == TOK_DOTDOTEQ || (k == TOK_BANG && (prev == TOK_IDENT || prev == TOK_HASH)) ||
            (k == TOK_LPAREN && (value_token(prev) || prev == TOK_BANG || prev == TOK_OLD || prev == TOK_NEW_KW ||
                                 prev == TOK_ENSURES || prev == TOK_REQUIRES || prev == TOK_INVARIANT)) ||
            (k == TOK_LBRACKET && (value_token(prev) || prev == TOK_HASH || prev == TOK_BANG))) space = false;
        if (k == TOK_LT || k == TOK_GT || prev == TOK_LT || prev == TOK_GT ||
            k == TOK_SHR || prev == TOK_SHR || k == TOK_PIPE || prev == TOK_PIPE) space = gap;
        if (k == TOK_LBRACE && prev != TOK_LBRACE) space = true;
        if (k == TOK_AMP && prev == TOK_AMP) space = true;
        if (prev == TOK_RBRACKET && k == TOK_IDENT) space = true;
        fmt_start(&f, space, clause ? 1 : 0);
        sb_push_len(out, file->data + start, end - start);
        f.tight = k == TOK_LPAREN || k == TOK_LBRACKET || k == TOK_DOT || k == TOK_COLONCOLON ||
            k == TOK_DOTDOT || k == TOK_DOTDOTEQ || k == TOK_HASH || k == TOK_DOLLAR || k == TOK_BANG || k == TOK_TILDE ||
            ((k == TOK_MINUS || k == TOK_STAR || k == TOK_AMP) && !value_token(prev)) ||
            (k == TOK_LBRACE && next == TOK_RBRACE);
        if (k == TOK_LPAREN) ++f.parens;
        if (k == TOK_RPAREN && f.parens) --f.parens;
        if (k == TOK_HASH) attr = true;
        if (k == TOK_LBRACKET) ++f.brackets;
        if (k == TOK_RBRACKET && f.brackets && --f.brackets == 0 && attr) { f.newline = true; attr = false; }
        if (k == TOK_LBRACE) { ++f.depth; f.newline = !inline_clause && next != TOK_RBRACE; }
        if (k == TOK_SEMI && !f.parens && !f.brackets) f.newline = true;
        if (k == TOK_RBRACE && (next == TOK_FN || next == TOK_STRUCT || next == TOK_ENUM ||
            next == TOK_IMPL || next == TOK_PUB || next == TOK_HASH || next == TOK_LET || next == TOK_RETURN)) {
            f.newline = true;
            if (!f.depth) f.blank = true;
        }
        f.prev = k;
        offset = end;
    }
    fmt_trivia(&f, file->data + offset, file->data + file->len);
    if (out->len) sb_push_char(out, '\n');
    /* Reject any rewrite that accidentally joined tokens (e.g. & &x -> &&x). */
    SourceFile check = *file;
    check.data = out->data ? out->data : "";
    check.len = out->len;
    TokenList after = {0};
    bool ok = clack_lex(a, &check, check.is_rust_dialect, &after, dl) && !dl->error_count &&
              t.count == after.count;
    for (int i = 0; ok && i < t.count; ++i) {
        if (t.items[i].kind != after.items[i].kind) { ok = false; break; }
        if (t.items[i].kind == TOK_EOF) break;
        Span l = t.items[i].span, r = after.items[i].span;
        if (l.end - l.start != r.end - r.start || memcmp(file->data + l.start, check.data + r.start, l.end - l.start)) ok = false;
    }
    clack_token_list_free(&after);
    clack_token_list_free(&t);
    return ok;
}

static int format_file(const char *path, bool check_only) {
    SourceSet ss;
    DiagList dl;
    Arena a;
    StrBuf out;
    arena_init(&a);
    sourceset_init(&ss);
    diag_init(&dl);
    sb_init(&out);
    int rc = 0, id = sourceset_load(&ss, path);
    if (id < 0) rc = complain("cannot read source", path);
    else if (!format_source(&a, &ss.files[id], &out, &dl)) {
        if (dl.count) diag_print_human(&dl, &ss, stderr);
        rc = complain("cannot safely format", path);
    } else if (out.len != ss.files[id].len || (out.len && memcmp(out.data, ss.files[id].data, out.len))) {
        if (check_only) rc = complain("would reformat", path);
        else {
            char sha[65];
            if (!clack_sha256_file_hex(path, sha) || !eq(sha, ss.files[id].sha256) ||
                !clack_write_file_atomic(path, out.data ? out.data : "", out.len))
                rc = complain("source changed or could not be written", path);
            else printf("Formatted %s\n", path);
        }
    }
    sb_free(&out);
    diag_free(&dl);
    sourceset_free(&ss);
    arena_free(&a);
    return rc;
}

const char *clack_entry_of(Arena *a, const char *root) {
    Project p = {0}; BuildRequest r = {.input_path = root};
    return load_project(a, &p, &r, clack_default_target()) ? p.entry : NULL;
}
/* The same for a text that an editor has. */
bool clack_format_text(const char *path, const char *text, size_t len, StrBuf *out) {
    SourceSet ss;
    DiagList dl;
    Arena a;
    arena_init(&a); sourceset_init(&ss); diag_init(&dl);
    int id = sourceset_add_memory(&ss, path, text, len);
    bool ok = id >= 0 && format_source(&a, &ss.files[id], out, &dl);
    diag_free(&dl); sourceset_free(&ss); arena_free(&a);
    return ok;
}

typedef int (*VisitSource)(const char *, bool);
static int walk_sources(const char *path, VisitSource visit, bool flag) {
    if (!clack_is_dir(path)) return source_path(path) ? visit(path, flag) : complain("expected a source file", path);
    Arena a;
    arena_init(&a);
    int rc = 0;
#ifdef _WIN32
    WIN32_FIND_DATAA entry;
    HANDLE d = FindFirstFileA(join(&a, path, "*"), &entry);
    if (d == INVALID_HANDLE_VALUE) rc = complain("cannot list directory", path);
    else do {
        const char *name = entry.cFileName;
        if (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
#else
    DIR *d = opendir(path);
    struct dirent *entry;
    if (!d) rc = complain("cannot list directory", path);
    while (d && (entry = readdir(d))) {
        const char *name = entry->d_name;
#endif
        if (*name == '.' || eq(name, "target") || eq(name, "build") || eq(name, "vendor")) continue;
        const char *child = join(&a, path, name);
#ifndef _WIN32
        struct stat st;
        if (lstat(child, &st) || !(S_ISREG(st.st_mode) || S_ISDIR(st.st_mode))) continue;
#endif
        if (clack_is_dir(child) || source_path(child)) rc |= walk_sources(child, visit, flag);
#ifdef _WIN32
    } while (FindNextFileA(d, &entry));
    if (d != INVALID_HANDLE_VALUE) FindClose(d);
#else
    }
    if (d) closedir(d);
#endif
    arena_free(&a);
    return rc;
}

int clack_cmd_fmt(const char *path, bool check_only) { return walk_sources(path, format_file, check_only); }

/* Migration is deliberately non-destructive. Rust-like syntax is accepted by
 * Clack, but Cargo dependencies and unsafe code need review. */
static int migrate_file(const char *path, bool walking) {
    if (!eq(extension(path), ".rs") && !eq(extension(path), ".rt"))
        return walking ? 0 : complain("expected .rs or .rt input", path);
    Arena a;
    arena_init(&a);
    size_t len;
    char *input = clack_read_file_all(path, &len);
    if (!input) { arena_free(&a); return complain("cannot read source", path); }
    const char *dest = concat(&a, arena_strndup(&a, path, strlen(path) - 3), ".clack");
    StrBuf text;
    sb_init(&text);
    int changes = 0, reviews = 0;
    const char *line = input;
    while (line < input + len) {
        const char *end = line + strcspn(line, "\n");
        const char *s = line + strspn(line, " \t");
        /* Strip a standalone Rust-only lint attribute, not the declaration
         * following it. Keep non-trivial imports visible for manual review. */
        const char *close = memchr(s, ']', (size_t)(end - s));
        if ((!strncmp(s, "#![allow(", 9) || !strncmp(s, "#![warn(", 8) || !strncmp(s, "#![deny(", 8)) &&
            close && close + 1 + strspn(close + 1, " \t\r") == end) {
            sb_push_str(&text, "// Rust lint: "); ++changes;
        } else if (!strncmp(s, "extern crate ", 13)) {
            sb_push_str(&text, "// TODO: port dependency: "); ++changes; ++reviews;
        }
        sb_push_len(&text, line, (size_t)(end - line));
        if (*end) sb_push_char(&text, '\n');
        line = end + (*end != 0);
    }
    const char *patterns[][2] = {
        {"unsafe", "review unsafe blocks and isolate FFI"},
        {"use std::", "check standard library imports against Clack's built-ins"},
        {"async ", "async and .await block their thread; replace tokio:: calls with std::task, std::time and std::sync"},
        {".unwrap()", "prefer match or ? for fallible values"},
        {"assert!", "consider requires/ensures or prove! for invariants"},
        {"#[derive", "check supported derives"},
        {"macro_rules!", "replace custom macros with functions"}
    };
    for (size_t i = 0; i < COUNT(patterns); ++i) {
        if (strstr(input, patterns[i][0])) { printf("%s: %s\n", path, patterns[i][1]); ++reviews; }
    }
    bool ok = write_new(&a, dest, text.data ? text.data : "");
    if (ok) printf("Migrated %s -> %s (%d rewrites, %d review items). Check with `clack check %s`.\n",
                   path, dest, changes, reviews, dest);
    free(input);
    sb_free(&text);
    arena_free(&a);
    return ok ? 0 : 1;
}

int clack_cmd_migrate(const char *path) {
    if (!clack_is_dir(path)) return migrate_file(path, false);
    Arena a;
    arena_init(&a);
    const char *manifest = join(&a, path, "Cargo.toml"), *src = join(&a, path, "src");
    size_t len;
    char *text = clack_read_file_all(manifest, &len);
    Project cargo = {0};
    bool library = !clack_file_exists(join(&a, src, "main.rs"));
    bool valid = text && parse_manifest(&a, &cargo, text, clack_default_target()) && cargo.name && valid_name(cargo.name) &&
                 clack_file_exists(join(&a, src, library ? "lib.rs" : "main.rs"));
    int rc = 1;
    if (!valid) complain("expected a Cargo package with src/main.rs or src/lib.rs", path);
    else if (clack_file_exists(join(&a, path, "clack.toml"))) complain("project already has clack.toml", path);
    else {
        if (strstr(text, "[dependencies]")) puts("Review Cargo dependencies; they are not copied automatically.");
        rc = walk_sources(src, migrate_file, true);
        if (!rc && !write_manifest(&a, path, cargo.name, library)) rc = 1;
    }
    free(text);
    arena_free(&a);
    return rc;
}
