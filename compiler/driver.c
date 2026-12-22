/* Clack Stage 0: project loading, compilation, tooling and commands. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700 /* realpath in glibc */
#endif
#include "clack.h"
#include <ctype.h>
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
#include <unistd.h>
#endif

#define PATH_CAP 4096
#define VERSION_CAP 4096
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

/* Internal tool and artifact helpers implemented alongside the CAS. */
bool clack_executable_path(char *, size_t);
enum { SPAWN_ERRORS, SPAWN_MERGE_ERRORS, SPAWN_DROP_ERRORS };
int clack_spawn(const char *const *, StrBuf *, int, bool);
bool clack_cc_version(const char *, char *, size_t);
void clack_cc_env_key(StrBuf *);
bool clack_is_msvc(const char *);
int clack_cc_args(const char **, const char *, const char *, const char *, int, bool);
bool clack_private_dir(const char *, char *, size_t);
bool clack_install_artifact(const char *, const char *, bool);
bool clack_runtime_at_root(const char *, const char *, const char *, const char *, int,
                           char *, size_t, char *, size_t);
bool clack_runtime_pch(const char *, const char *, const char *, const char *, int, char *, size_t);
void clack_runtime_pch_disable(const char *);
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
    Strings flags, libs, sources, frameworks, packages, pkg_cflags, pkg_libs, pkg_versions;
} Project;

/* The manifest subset consists of plain strings and arrays of strings. Keep
 * flags as individual arguments; comments and commas within quotes are data. */
static const char *skip_space(const char *s, bool lines) {
    for (;;) {
        while (*s == ' ' || *s == '\t' || *s == '\r' || (lines && *s == '\n')) ++s;
        if (*s != '#') return s;
        s += strcspn(s, "\n");
    }
}

static const char *toml_string(Arena *a, const char **cursor) {
    const char *start = *cursor, *s = start;
    char quote = *s;
    if (quote != '\'' && quote != '"') return NULL;
    ++s;
    while (*s && *s != quote && *s != '\n') {
        if (*s == '\\' && quote == '"' && s[1]) ++s;
        ++s;
    }
    if (*s != quote) return NULL;
    *cursor = s + 1;
    char *value = arena_alloc(a, (size_t)(s - start)), *v = value;
    for (const char *p = start + 1; p < s; ++p) {
        if (*p == '\\' && quote == '"') {
            switch (*++p) {
                case 'n': *v++ = '\n'; break;
                case 't': *v++ = '\t'; break;
                case 'r': *v++ = '\r'; break;
                case '\\': case '"': *v++ = *p; break;
                default: return NULL;
            }
        } else *v++ = *p;
    }
    *v = 0;
    return value;
}

static bool parse_manifest(Arena *a, Project *p, const char *text, const char *target) {
    bool mac = strstr(target, "darwin") != NULL;
    bool linux_target = strstr(target, "linux") != NULL;
    bool win = strstr(target, "windows") != NULL;
    Strings ignored = {0};
    bool active = true;
    const char *s = text;
    while (*(s = skip_space(s, true))) {
        if (*s == '[') {
            const char *end = s + strcspn(s, "\n]");
            if (*end != ']') return false;
            char *section = arena_strndup(a, s + 1, (size_t)(end - s - 1));
            active = eq(section, "package") || eq(section, "build") || eq(section, "ffi") || eq(section, "lib");
            s = end + strcspn(end, "\n");
            continue;
        }
        if (!active) { s += strcspn(s, "\n"); continue; }
        const char *k = s;
        s += strcspn(s, "\t =\r\n");
        char *key = arena_strndup(a, k, s - k);
        s = skip_space(s, false);
        if (*s != '=') return false;
        s = skip_space(s + 1, false);
        const char **field = eq(key, "name") ? &p->name : eq(key, "entry") ? &p->entry :
                             eq(key, "crate_type") ? &p->crate : NULL;
        /* Consume inactive arrays too: a foreign target's multiline list
         * must not turn into top-level keys, or enter the artifact key. */
        Strings *values = NULL;
        if (eq(key, "c_flags")) values = &p->flags;
        else if (eq(key, "link_libs")) values = &p->libs;
        else if (eq(key, "c_sources")) values = &p->sources;
        else if (eq(key, "frameworks") || eq(key, "macos_frameworks")) values = mac ? &p->frameworks : &ignored;
        else if (eq(key, "macos_c_sources")) values = mac ? &p->sources : &ignored;
        else if (eq(key, "linux_c_sources")) values = linux_target ? &p->sources : &ignored;
        else if (eq(key, "linux_pkg_config")) values = linux_target ? &p->packages : &ignored;
        else if (eq(key, "windows_c_sources")) values = win ? &p->sources : &ignored;
        else if (eq(key, "windows_libs")) values = win ? &p->libs : &ignored;
        if (field) {
            *field = toml_string(a, &s);
            if (!*field || !**field) return false;
        } else if (values) {
            bool array = *s == '[';
            if (array) s = skip_space(s + 1, true);
            while (!array || *s != ']') {
                const char *v = toml_string(a, &s);
                if (!v || !*v) return false;
                if (values != &ignored) add(a, values, v);
                if (!array) break;
                s = skip_space(s, true);
                if (*s != ',') break;
                s = skip_space(s + 1, true);
            }
            if (array && *s++ != ']') return false;
        } else s += strcspn(s, "\n");
        s = skip_space(s, false);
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
        bool ok = parse_manifest(a, p, text, target);
        free(text);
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
    if (!p->crate || r->test_mode || r->bench_mode) p->crate = "bin";
    if (!eq(p->crate, "bin") && !eq(p->crate, "staticlib") && !eq(p->crate, "cdylib")) {
        complain("expected crate type bin, staticlib or cdylib", p->crate); return false;
    }
    return true;
}

static const char *const targets[] = {
    "aarch64-apple-darwin", "x86_64-apple-darwin",
    "x86_64-unknown-linux-gnu", "aarch64-unknown-linux-gnu",
    "x86_64-pc-windows-msvc", "aarch64-pc-windows-msvc",
    "x86_64-pc-windows-gnu", "aarch64-pc-windows-gnu"
};

static const char *resolve_target(const char *input) {
    if (!input || eq(input, "native") || eq(input, clack_default_target())) return clack_default_target();
    for (size_t i = 0; i < COUNT(targets); ++i) if (eq(input, targets[i])) return targets[i];
    if (eq(input, "arm64-apple-darwin")) return targets[0];
    if (eq(input, "x86_64-linux-gnu")) return targets[2];
    if (eq(input, "aarch64-linux-gnu")) return targets[3];
    return NULL;
}

static const char *find_cc(const char *target, char *version) {
    const char *cc = getenv("CC");
    if (cc && *cc) return clack_cc_version(cc, version, VERSION_CAP) ? cc : NULL;
    const char *options[] = {
#ifdef _WIN32
        "cl",
#endif
        "clang", "cc", "gcc"
    };
    for (size_t i = 0; i < COUNT(options); ++i) {
        const char *args[16];
        if (clack_cc_version(options[i], version, VERSION_CAP) &&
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
    if (eq(p->crate, "bin")) {
        if (win) name = concat(a, name, ".exe");
    } else {
        if (!win) name = concat(a, "lib", name);
        name = concat(a, name, eq(p->crate, "staticlib") ? (win ? ".lib" : ".a") :
                      win ? ".dll" : strstr(target, "darwin") ? ".dylib" : ".so");
    }
    if (r->test_mode || r->bench_mode) {
        char cas_root[512];
        clack_cas_root(cas_root, sizeof(cas_root));
        char *dir = join(a, arena_strdup(a, cas_root), "runs");
        return join(a, dir, name);
    }
    char *dir = join(a, p->root, ".clack-out");
    if (!eq(target, clack_default_target())) dir = join(a, dir, target);
    return join(a, dir, name);
}

/* Each build owns a private scratch directory next to its destination. */
typedef struct Build {
    Arena arena;
    SourceSet ss;
    DiagList diags;
    Project project;
    SemaProgram sema;
    MirProgram mir;
    VerifyReport proofs;
    StrBuf c, h;
    const BuildRequest *req;
    const char *target, *cc, *output;
    char compiler_sha[65], binary_sha[65], version[VERSION_CAP];
    char scratch[PATH_CAP], runtime[PATH_CAP];
    char mod_libs[CLACK_RT_MOD_COUNT][PATH_CAP]; /* optional runtime archives, "" if unused */
    Strings temps;
    const char *store_path, *store_symbols, *symbols;
    char key[65];
} Build;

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
        if (b->req->no_cache) {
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
    sb_free(&b->h);
    diag_free(&b->diags);
    sourceset_free(&b->ss);
    arena_free(&b->arena);
}

static bool analyze(Build *b) {
    Arena *a = &b->arena;
    const char *path = b->project.entry;
    int id = sourceset_load(&b->ss, path);
    if (id < 0) { complain("cannot read source", path); return false; }
    SourceFile *root = &b->ss.files[id];
    bool rust = root->is_rust_dialect || eq(extension(path), ".rs");
    TokenList tokens = {0};
    if (!clack_lex(a, root, rust, &tokens, &b->diags)) { clack_token_list_free(&tokens); return false; }
    ModuleAst *mod = clack_parse(a, &tokens, id, b->project.name, &b->diags);
    clack_token_list_free(&tokens);
    if (!mod || b->diags.error_count) return false;
    mod->rust_dialect |= rust;
    if (!clack_sema_check(a, &b->ss, mod, parent_dir(a, path), &b->sema, &b->diags) ||
        b->diags.error_count) return false;
    if (!clack_build_and_check_mir(a, &b->sema, &b->mir, &b->diags) || b->diags.error_count) return false;
    return clack_verify_mir(a, &b->sema, &b->mir, b->req->verify_strict, &b->proofs, &b->diags)
           && !b->diags.error_count;
}

static bool generate(Build *b) {
    const BuildRequest *r = b->req;
    CodegenOpts opts = {
        .emit_line_directives = true,
        .emit_test_runner = r->test_mode,
        .emit_bench_runner = r->bench_mode,
        .emit_c_header = r->header_out_path != NULL,
        .release_mode = r->release,
        .staticlib_mode = !eq(b->project.crate, "bin"),
        .header_out_path = r->header_out_path,
        .source_root = r->release ? b->project.root : NULL
    };
    if (!clack_codegen_c(&b->sema, &b->mir, &b->ss, &opts, &b->c, &b->h, &b->diags) ||
        b->diags.error_count) return false;
    if (r->header_out_path && (!make_parent(&b->arena, r->header_out_path) ||
        !clack_write_file_atomic(r->header_out_path, b->h.data, b->h.len))) {
        complain("cannot write header", r->header_out_path); return false;
    }
    return true;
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
    bool http = *b->mod_libs[0] != 0, net = *b->mod_libs[1] != 0, thread = *b->mod_libs[2] != 0, ml = *b->mod_libs[3] != 0;
    if (http) argv[n++] = msvc_abi ? "libcurl.lib" : "-lcurl";
    if ((http || net) && windows) argv[n++] = msvc_abi ? "ws2_32.lib" : "-lws2_32";
    if ((http || thread || ml) && !msvc_abi && !windows) argv[n++] = "-pthread";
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

static int unit_options(Build *, const char **, int, const char *, int);
static bool native_compile(Build *b, const char *result, const char *rt_dir,
                           const char **sources, int opt) {
    Arena *a = &b->arena;
    Project *p = &b->project;
    bool archive = eq(p->crate, "staticlib"), shared = eq(p->crate, "cdylib");
    bool msvc = clack_is_msvc(b->cc);
    int count = 1 + p->sources.n;
    const char **objects = arena_alloc(a, count * sizeof(*objects));
    size_t capacity = 64u + count + p->flags.n + p->libs.n + 2u * p->frameworks.n +
                      p->pkg_cflags.n + p->pkg_libs.n;
    const char **argv = arena_alloc(a, capacity * sizeof(*argv));
    bool darwin = strstr(b->target, "darwin") != NULL, windows = strstr(b->target, "windows") != NULL;
    bool mods = false;
    for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i) mods |= *b->mod_libs[i] != 0;
    /* A pure Clack executable is one translation unit: let the C driver
     * compile and link it in a single process. On Darwin the debug map would
     * name the driver's deleted temporary object (and make clang run
     * dsymutil), so builds that install symbols keep the two-step path. */
    bool one_shot = !p->sources.n && !archive && !shared && !msvc && !b->symbols;
    if (one_shot) {
        /* Release builds whose command line matches the runtime's own (no
         * user compiler flags, no -pthread from the http/thread modules) also
         * reuse the cached runtime's precompiled header. Should the C compiler
         * still reject it, the second attempt is the plain build and is the
         * one that reports. */
        char pch[PATH_CAP];
        bool pthread = (*b->mod_libs[0] || *b->mod_libs[2]) && !windows;
        bool use_pch = opt >= 2 && !b->req->no_cache && !p->flags.n && !p->pkg_cflags.n && !pthread &&
                       clack_runtime_pch(b->runtime, b->cc, b->version, b->target, opt, pch, sizeof(pch));
        for (int attempt = use_pch ? 0 : 1; attempt < 2; ++attempt) {
            int n = clack_cc_args(argv, b->cc, b->version, b->target, opt, true), m = 0;
            if (n < 0) return false;
            for (int k = 0; k < n; ++k) if (!darwin || !eq(argv[k], "-g")) argv[m++] = argv[k];
            n = m;
            argv[n++] = concat(a, "-I", rt_dir);
            if (!attempt) { argv[n++] = "-include-pch"; argv[n++] = pch; }
            for (int k = 0; k < p->flags.n; ++k) argv[n++] = p->flags.v[k];
            for (int k = 0; k < p->pkg_cflags.n; ++k) argv[n++] = p->pkg_cflags.v[k];
            argv[n++] = "-o";
            argv[n++] = result;
            argv[n++] = sources[0];
            n = link_inputs(b, argv, n, mods, darwin, windows, false, false);
            if (!tool(b, argv, n, !attempt)) {
                if (attempt && use_pch) clack_runtime_pch_disable(pch);
                return true;
            }
        }
        return false;
    }
    for (int i = 0; i < count; ++i) {
        char name[64];
        snprintf(name, sizeof(name), "unit%d.%s", i, msvc ? "obj" : "o");
        objects[i] = temp_path(b, name);
        int n = unit_options(b, argv, i, rt_dir, opt);
        if (n < 0) return false;
        /* `__FILE__` in a C source is its name in the project, not that of our copy, nor where the project is. */
        if (i && !msvc) {
            if (*p->root == '/') argv[n++] = concat(a, concat(a, "-ffile-prefix-map=", p->root), "=.");
            argv[n++] = concat(a, concat(a, concat(a, "-ffile-prefix-map=", sources[i]), "="), p->sources.v[i - 1]);
        }
        argv[n++] = msvc ? "/c" : "-c";
        argv[n++] = sources[i];
        if (msvc) argv[n++] = concat(a, "/Fo", objects[i]);
        else { argv[n++] = "-o"; argv[n++] = objects[i]; }
        if (tool(b, argv, n, false)) return false;
    }
    int n = 0;
    if (archive) {
        /* Seed with the runtime archive to include its object, not a nested archive. */
        const char *ar = getenv("AR");
        argv[n++] = ar && *ar ? ar : (msvc ? "lib" : "ar");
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
        if (msvc) argv[n++] = concat(a, "/Fe:", result);
        else { argv[n++] = "-o"; argv[n++] = result; }
        for (int k = 0; k < p->flags.n; ++k) argv[n++] = p->flags.v[k];
    }
    for (int i = 0; i < count; ++i) argv[n++] = objects[i];
    if (!archive) n = link_inputs(b, argv, n, mods, darwin, windows, msvc, shared);
    return tool(b, argv, n, false) == 0;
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
    if (unit) {
        const char *original = join(a, p->root, p->sources.v[unit - 1]);
        argv[n++] = concat(a, msvc ? "/I" : "-I", parent_dir(a, original));
        if (strstr(b->target, "darwin") && eq(extension(original), ".m")) argv[n++] = "-fobjc-arc";
    }
    for (int k = 0; k < p->flags.n; ++k) argv[n++] = p->flags.v[k];
    for (int k = 0; k < p->pkg_cflags.n; ++k) argv[n++] = p->pkg_cflags.v[k];
    return n;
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
 * map before scratch objects disappear, and cache the resulting DWARF by
 * binary digest so concurrent builds cannot pair it with the wrong UUID. */
static char *symbol_cache_path(Build *b) {
    char root[PATH_CAP];
    clack_cas_root(root, sizeof(root));
    return join(&b->arena, root, concat(&b->arena, "sym-", b->binary_sha));
}

static bool install_symbols(Build *b, const char *dwarf) {
    return clack_file_size_bytes(dwarf) > 0 && make_parent(&b->arena, b->symbols) &&
           clack_install_artifact(dwarf, b->symbols, false);
}

static bool compile_artifact(Build *b) {
    const BuildRequest *r = b->req;
    Arena *a = &b->arena;
    Project *p = &b->project;
    int opt = r->release ? 3 : 0;
    if (p->packages.n && (!pkg_flags(b, "--cflags", &p->pkg_cflags) ||
        !pkg_flags(b, "--libs", &p->pkg_libs) || !pkg_flags(b, "--modversion", &p->pkg_versions))) return false;
    if (!make_parent(a, b->output) || !clack_private_dir(parent_dir(a, b->output), b->scratch, sizeof(b->scratch))) {
        b->scratch[0] = 0;
        complain("cannot create build directory for", b->output); return false;
    }
    bool rt = r->no_cache ?
        clack_runtime_at_root(b->scratch, NULL, b->cc, b->target, opt, b->runtime,
                              sizeof(b->runtime), b->version, sizeof(b->version)) :
        clack_cas_ensure_runtime(NULL, b->cc, b->target, opt, b->runtime,
                                 sizeof(b->runtime), b->version, sizeof(b->version));
    if (!rt) { complain("cannot prepare runtime for", b->target); return false; }
    const char *rt_dir = parent_dir(a, b->runtime);
    /* Optional runtime modules: only those the generated C (or another
     * needed module) refers to are built, linked and keyed. */
    unsigned need = clack_runtime_mods_used(b->c.data), have = 0;
    while (need & ~have) {
        for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i) {
            unsigned bit = 1u << i, deps = 0;
            if (!(need & ~have & bit)) continue;
            bool ok = r->no_cache ?
                clack_runtime_mod_at_root(b->scratch, b->runtime, i, b->cc, b->version, b->target, opt,
                                          b->mod_libs[i], PATH_CAP, &deps) :
                clack_cas_ensure_runtime_mod(b->runtime, i, b->cc, b->version, b->target, opt,
                                             b->mod_libs[i], PATH_CAP, &deps);
            if (!ok) {
                b->mod_libs[i][0] = 0;
                complain("cannot prepare runtime module", concat(a, "std::", clack_runtime_mod_name(i)));
                return false;
            }
            have |= bit;
            need |= deps;
        }
    }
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
    sb_printf(&extra, "%u:", have);
    for (int i = 0; i < CLACK_RT_MOD_COUNT; ++i)
        if (*b->mod_libs[i]) key_part(&extra, basename_of(parent_dir(a, b->mod_libs[i])));
    key_part(&extra, p->crate);
    if (eq(p->crate, "cdylib")) key_part(&extra, basename_of(b->output));
    char sha[65];
    char *key = b->key;
    clack_sha256_hex_buf((const uint8_t *)b->c.data, b->c.len, sha);
    key_part(&extra, sha);
    sb_printf(&extra, "%d:%d:%d:%d:%d:", r->bench_mode, r->strip_binary, p->flags.n, p->libs.n, p->sources.n);
    const Strings *options[] = {&p->flags, &p->frameworks, &p->packages, &p->pkg_cflags, &p->pkg_libs, &p->pkg_versions};
    for (size_t k = 0; k < COUNT(options); ++k) {
        sb_printf(&extra, "%d:", options[k]->n);
        for (int i = 0; i < options[k]->n; ++i) key_part(&extra, options[k]->v[i]);
    }
    Strings folders = library_folders(b);
    bool uncertain = false;  /* an option may name a file the key cannot cover */
    for (int i = 0; i < p->libs.n; ++i) {
        const char *lib = p->libs.v[i];
        key_part(&extra, lib);
        if (strchr(lib, '/') || strchr(lib, '\\') || eq(extension(lib), ".a")) {
            const char *path = join(a, p->root, lib);
            if (!clack_sha256_file_hex(path, sha)) {
                complain("cannot hash linked library", path); sb_free(&extra); return false;
            }
            key_part(&extra, sha);
        } else {
            library_key(b, &extra, &folders, lib);
            if (*lib == '-' && !option_covered(lib)) uncertain = true;
        }
    }
    /* Options may name libraries too: `-lname`, a framework found through -F, or a file. */
    for (int i = 0; i < p->flags.n; ++i) {
        const char *flag = p->flags.v[i];
        if (!option_covered(flag)) uncertain = true;
        if (!strncmp(flag, "-l", 2)) library_key(b, &extra, &folders, flag[2] || i + 1 == p->flags.n ? flag : p->flags.v[i + 1]);
        else if (!strncmp(flag, "-Wl,", 4)) for (const char *at = flag + 4; *at; at += strspn(at, ",")) {
            const char *part = arena_strndup(a, at, strcspn(at, ","));
            if (clack_is_file(part) && clack_sha256_file_hex(part, sha)) key_part(&extra, sha);
            at += strlen(part);
        }
        else if (*flag != '-' && clack_is_file(flag) && clack_sha256_file_hex(flag, sha)) key_part(&extra, sha);
    }
    framework_key(b, &extra);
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
    bool cache = !r->no_cache && !uncertain;
    const char *headers = cache ? headers_key(b, sources, rt_dir, opt) : NULL;
    cache = cache && headers;
    key_part(&extra, headers ? headers : "");
    clack_cas_compute_key(&b->ss, b->compiler_sha, b->target, extra.data, opt,
                          r->test_mode, r->verify_strict, key);
    sb_free(&extra);
    char cached[PATH_CAP];
    bool executable = !eq(p->crate, "staticlib");
    if (cache && clack_cas_lookup_bin(key, cached, sizeof(cached)) &&
        clack_install_artifact(cached, b->output, executable) &&
        clack_sha256_file_hex(b->output, b->binary_sha) &&
        (!b->symbols || install_symbols(b, symbol_cache_path(b)))) {
        if (r->verbose) fprintf(stderr, "clack: cache hit %s\n", key);
    } else {
        if (r->verbose && cache) fprintf(stderr, "clack: cache miss %s\n", key);
        else if (r->verbose && !r->no_cache) fprintf(stderr, "clack: not cached: a C option or source may name a file that only the C compiler or the linker can find\n");
        const char *leaf = "artifact";
        if (strstr(b->target, "windows")) leaf = eq(p->crate, "bin") ? "artifact.exe" :
            eq(p->crate, "cdylib") ? "artifact.dll" : "artifact.lib";
        const char *result = temp_path(b, leaf);
        if (!clack_write_file_atomic(sources[0], b->c.data, b->c.len) ||
            !native_compile(b, result, rt_dir, sources, opt) ||
            !clack_install_artifact(result, b->output, executable)) {
            complain("failed to build", b->output); return false;
        }
        if (!clack_sha256_file_hex(b->output, b->binary_sha)) return false;
        if (b->symbols) {
            const char *dwarf = temp_path(b, "artifact.dwarf");
            const char *args[] = {"dsymutil", "--flat", "-o", dwarf, result, NULL};
            if (tool(b, args, 5, false) || !install_symbols(b, dwarf)) {
                complain("cannot install debug symbols for", b->output); return false;
            }
            if (cache) b->store_symbols = dwarf;
        }
        /* The compiler read the headers itself. If one was edited meanwhile, this binary may not match the key. */
        if (cache && *headers) {
            const char *now = headers_key(b, sources, rt_dir, opt);
            cache = now && eq(headers, now);
        }
        if (!cache) b->store_symbols = NULL;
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
    const char *paths[] = {r->check_only ? NULL : b->output, r->header_out_path, r->evidence_path, b->symbols};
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
        if (clack_is_dir(path)) path = join(&b->arena, path, ".clack-evidence.json");
        if (!make_parent(&b->arena, path) || !clack_write_evidence_json(path, &b->ss, &b->sema,
            &b->mir, &b->proofs, b->target, b->version, b->compiler_sha, b->binary_sha)) {
            complain("failed to write evidence", path); return false;
        }
    }
    return true;
}

static int build_impl(const BuildRequest *req, char *out, size_t cap, bool verify, bool ephemeral) {
    Build b = {0};
    b.req = req;
    arena_init(&b.arena);
    sourceset_init(&b.ss);
    diag_init(&b.diags);
    sb_init(&b.c);
    sb_init(&b.h);
    bool ok = false;
    if (out && cap) *out = 0;
    b.target = resolve_target(req->target);
    if (!b.target) { complain("unsupported target (see clack doctor)", req->target); goto done; }
    if (!load_project(&b.arena, &b.project, req, b.target)) goto done;
    b.output = artifact_path(&b.arena, req, &b.project, b.target);
    if (out && cap <= strlen(b.output)) { complain("output path too long", b.output); goto done; }
    if (!req->check_only && !req->release && !ephemeral && !eq(b.project.crate, "staticlib") &&
        strstr(b.target, "darwin")) {
        const char *dir = concat(&b.arena, b.output, ".dSYM/Contents/Resources/DWARF");
        b.symbols = join(&b.arena, dir, basename_of(b.output));
    }
    if (!analyze(&b) || !distinct_outputs(&b)) goto done;
    if (!req->check_only || req->evidence_path) {
        b.cc = find_cc(b.target, b.version);
        if (!b.cc) {
            complain("no C compiler; install clang/cc/gcc/cl or set CC for target", b.target);
            goto done;
        }
        char exe[PATH_CAP];
        if (!clack_executable_path(exe, sizeof(exe)) || !clack_sha256_file_hex(exe, b.compiler_sha)) {
            complain("cannot hash compiler executable", "clack"); goto done;
        }
    }
    if ((!req->check_only || req->header_out_path) && !generate(&b)) goto done;
    if (!req->check_only && !compile_artifact(&b)) goto done;
    if (!export_reports(&b)) goto done;
    if (b.store_path) {
        char cached[PATH_CAP];
        if ((b.store_symbols && !clack_install_artifact(b.store_symbols, symbol_cache_path(&b), false)) ||
            !clack_cas_store_bin(b.key, b.store_path, cached, sizeof(cached)))
            fprintf(stderr, "clack: warning: failed to cache %s\n", b.output);
    }
    if (!req->check_only && out) strcpy(out, b.output);
    ok = true;
    if (!req->json_diag && (verify || req->verbose)) {
        fprintf(stderr, "%s: %d proved, %d runtime checked, %d unproved\n",
                b.proofs.assurance_level ? b.proofs.assurance_level : "checked",
                b.proofs.proved_count, b.proofs.runtime_checked_count, b.proofs.unproved_count);
    }
    if (req->verbose && !req->check_only) fprintf(stderr, "clack: built %s (%s)\n", b.output, b.binary_sha);
done:
    if (req->json_diag) {
        if (!ok && !b.diags.error_count)
            diag_add(&b.diags, DIAG_ERROR, "E0001", (Span){0}, "build failed", "see driver messages on stderr");
        if (verify && ok && !b.diags.count) {
            printf("{\"schema_version\":\"%s\",\"assurance_level\":\"%s\",\"proved\":%d,\"runtime_checked\":%d,\"unproved\":%d,\"diagnostics\":[]}\n",
                   CLACK_SCHEMA_VERSION,
                   b.proofs.assurance_level ? b.proofs.assurance_level : "checked",
                   b.proofs.proved_count, b.proofs.runtime_checked_count, b.proofs.unproved_count);
        } else if (!req->test_mode || !ok) diag_print_json(&b.diags, &b.ss, stdout);
        else if (b.diags.count) diag_print_json(&b.diags, &b.ss, stderr);
    } else if (b.diags.count) diag_print_human(&b.diags, &b.ss, stderr);
    cleanup_build(&b);
    return ok ? 0 : 1;
}

int clack_cmd_build(const BuildRequest *req, char *out_bin_path, size_t out_cap) {
    return build_impl(req, out_bin_path, out_cap, false, false);
}

static int run_impl(const BuildRequest *req, bool test, bool bench) {
    BuildRequest r = *req;
    r.test_mode = test;
    r.bench_mode = bench;
    r.check_only = false;
    r.crate_type = "bin";
    if (bench) r.release = true;
    char run_out[PATH_CAP];
    if (!r.output_path) {
        char cas_root[512];
        clack_cas_root(cas_root, sizeof(cas_root));
        if (!*cas_root) return complain("missing cache root", "set CLACK_CACHE_DIR");
        snprintf(run_out, sizeof(run_out), "%s/runs/clack_run_%ld_%lld%s", cas_root,
                 (long)getpid(), (long long)clack_now_ns(),
                 strstr(clack_default_target(), "windows") ? ".exe" : "");
        r.output_path = run_out;
    }
    char output[PATH_CAP];
    bool ephemeral = !req->output_path;
    int rc = build_impl(&r, output, sizeof(output), false, ephemeral);
    if (!rc) {
        Arena a;
        arena_init(&a);
        const char **argv = arena_alloc(&a, (r.run_argc + 3) * sizeof(*argv));
        int n = 0;
        argv[n++] = basename_of(output) == output ? concat(&a, "./", output) : output;
        if (test && r.json_diag) argv[n++] = "--json";
        for (int i = 0; i < r.run_argc; ++i) argv[n++] = r.run_argv[i];
        argv[n] = NULL;
        rc = clack_spawn(argv, NULL, false, r.verbose);
        arena_free(&a);
    }
    if (ephemeral && remove(run_out) && errno != ENOENT)
        fprintf(stderr, "clack: cannot remove temporary executable %s: %s\n", run_out, strerror(errno));
    return rc;
}

int clack_cmd_run(const BuildRequest *r) { return run_impl(r, false, false); }

int clack_cmd_eval(const BuildRequest *req, const char *code) {
    char cas_root[512];
    clack_cas_root(cas_root, sizeof(cas_root));
    if (!*cas_root) return complain("missing cache root", "set CLACK_CACHE_DIR");
    StrBuf src;
    sb_init(&src);
    if (strstr(code, "fn main")) {
        sb_push_str(&src, code);
        sb_push_char(&src, '\n');
    } else {
        sb_push_str(&src, "fn main() {\n");
        sb_push_str(&src, code);
        sb_push_str(&src, ";\n}\n");
    }
    char sha[65];
    clack_sha256_hex_buf((const uint8_t *)src.data, src.len, sha);
    char eval_dir[PATH_CAP], script_path[PATH_CAP];
    snprintf(eval_dir, sizeof(eval_dir), "%s/eval", cas_root);
    if (!clack_mkdir_p(eval_dir)) { sb_free(&src); return complain("cannot create eval cache dir", eval_dir); }
    snprintf(script_path, sizeof(script_path), "%s/e-%s.clack", eval_dir, sha);
    if (!clack_file_exists(script_path) && !clack_write_file_atomic(script_path, src.data, src.len)) {
        sb_free(&src);
        return complain("cannot write eval script", script_path);
    }
    sb_free(&src);
    BuildRequest r = *req;
    r.input_path = script_path;
    return run_impl(&r, false, false);
}

int clack_cmd_test(const BuildRequest *r) { return run_impl(r, true, false); }
int clack_cmd_bench(const BuildRequest *r) { return run_impl(r, false, true); }
int clack_cmd_check(const BuildRequest *req) {
    BuildRequest r = *req;
    r.check_only = true;
    return build_impl(&r, NULL, 0, false, false);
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

int clack_cmd_cache(const char *subcmd, bool json_out) {
    bool gc = subcmd && eq(subcmd, "gc");
    if (subcmd && !gc && !eq(subcmd, "stats")) return complain("expected cache stats or cache gc", subcmd);
    int removed = gc ? clack_cas_gc() : 0;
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
    return removed < 0 || !stats.root_dir[0];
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
        printf("Cache: %s (%d entries, %lld bytes)\nSupported targets (require corresponding SDK/toolchain):\n",
               stats.root_dir, stats.entry_count, (long long)stats.total_bytes);
        for (size_t i = 0; i < COUNT(targets); ++i) printf("  %s\n", targets[i]);
    }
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
            (k == TOK_LPAREN && (value_token(prev) || prev == TOK_BANG || prev == TOK_OLD ||
                                 prev == TOK_ENSURES || prev == TOK_REQUIRES || prev == TOK_INVARIANT)) ||
            (k == TOK_LBRACKET && (value_token(prev) || prev == TOK_HASH || prev == TOK_BANG))) space = false;
        if (k == TOK_LT || k == TOK_GT || prev == TOK_LT || prev == TOK_GT ||
            k == TOK_PIPE || prev == TOK_PIPE) space = gap;
        if (k == TOK_LBRACE && prev != TOK_LBRACE) space = true;
        if (k == TOK_AMP && prev == TOK_AMP) space = true;
        if (prev == TOK_RBRACKET && k == TOK_IDENT) space = true;
        fmt_start(&f, space, clause ? 1 : 0);
        sb_push_len(out, file->data + start, end - start);
        f.tight = k == TOK_LPAREN || k == TOK_LBRACKET || k == TOK_DOT || k == TOK_COLONCOLON ||
            k == TOK_DOTDOT || k == TOK_DOTDOTEQ || k == TOK_HASH || k == TOK_BANG || k == TOK_TILDE ||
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
        {"async ", "port async code to an explicit state machine"},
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
