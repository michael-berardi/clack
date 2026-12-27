/* Clack Stage 0: the package manager.
 *
 * A package is one file, the bundle: a list of paths and sizes, then the bytes of the files. It is known by the SHA-256 of
 * those bytes, kept once per machine, and read as it is; nothing is ever unpacked for a build, and nothing in it is run.
 *
 * A requirement is the oldest version that will do: "1.4" is 1.4.0 or anything newer before 2.0.0. Different major versions
 * live side by side, so there is always an answer and it is found without a search: the newest version of each major version
 * that something asks for. clack.lock then holds exactly what was chosen. */
#ifndef _WIN32
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700 /* realpath in glibc */
#endif
#include "package.h"
#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#define rmdir _rmdir
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#define PATH_CAP 4096
#define LOCK_NAME "clack.lock"
#define DEFAULT_REGISTRY "https://raw.githubusercontent.com/michael-berardi/clack/main/packages"
enum { LARGEST_BUNDLE = 32 << 20, NAME_CAP = 64 };

bool clack_executable_path(char *, size_t);
int clack_spawn(const char *const *, StrBuf *, int, bool);
bool clack_private_dir(const char *, char *, size_t);
void clack_sweep_private(const char *);

static bool eq(const char *a, const char *b) { return !strcmp(a, b); }
static int complain(const char *what, const char *arg) {
    fprintf(stderr, "clack: %s%s%s\n", what, arg ? ": " : "", arg ? arg : "");
    return 1;
}
static void *zeroed(Arena *a, size_t n) { return memset(arena_alloc(a, n ? n : 1), 0, n ? n : 1); }
static char *text(Arena *a, const char *format, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static char *text(Arena *a, const char *format, ...) {
    va_list args, again;
    va_start(args, format); va_copy(again, args);
    int n = vsnprintf(NULL, 0, format, args);
    char *s = arena_alloc(a, (size_t)n + 1);
    vsnprintf(s, (size_t)n + 1, format, again);
    va_end(args); va_end(again);
    return s;
}
static char *join(Arena *a, const char *dir, const char *name) {
    size_t cap = strlen(dir) + strlen(name) + 2;
    char *s = arena_alloc(a, cap);
    clack_path_join_buf(dir, name, s, cap);
    return s;
}
#define PUSH(a, list, count, cap, ...) do { \
    if ((count) == (cap)) { \
        int next_ = (cap) ? 2 * (cap) : 16; \
        void *grown_ = arena_alloc((a), sizeof(*(list)) * (size_t)next_); \
        if (count) memcpy(grown_, (list), sizeof(*(list)) * (size_t)(count)); \
        (list) = grown_; (cap) = next_; \
    } \
    (list)[(count)++] = (__VA_ARGS__); \
} while (0)

/* ---- Names to numbers ---- */
typedef struct Table { Arena *a; const char **keys; int *values; size_t cap, count; } Table;
static size_t slot_of(const Table *t, const char *key) {
    uint32_t h = 2166136261u;
    for (const char *p = key; *p; ++p) h = (h ^ (uint8_t)*p) * 16777619u;
    size_t at = (h ^ h >> 15) & (t->cap - 1);
    while (t->keys[at] && !eq(t->keys[at], key)) at = (at + 1) & (t->cap - 1);
    return at;
}
static int look(const Table *t, const char *key) {
    if (!t->cap) return -1;
    size_t at = slot_of(t, key);
    return t->keys[at] ? t->values[at] : -1;
}
static void put(Table *t, const char *key, int value) {
    if (2 * (t->count + 1) > t->cap) {
        Table old = *t;
        t->cap = old.cap ? 2 * old.cap : 64;
        t->keys = zeroed(t->a, t->cap * sizeof(*t->keys)); t->values = arena_alloc(t->a, t->cap * sizeof(*t->values));
        for (size_t i = 0; i < old.cap; ++i) if (old.keys[i]) { size_t at = slot_of(t, old.keys[i]); t->keys[at] = old.keys[i]; t->values[at] = old.values[i]; }
    }
    size_t at = slot_of(t, key);
    if (!t->keys[at]) { t->keys[at] = key; ++t->count; }
    t->values[at] = value;
}

/* ---- Versions ---- */
typedef struct Version { uint32_t n[3]; int parts; const char *pre; } Version;
static bool version_of(Arena *a, const char *s, Version *v) {
    *v = (Version){.pre = ""};
    for (; v->parts < 3; ) {
        if (!isdigit((unsigned char)*s) || (*s == '0' && isdigit((unsigned char)s[1]))) return false;
        uint64_t n = 0;
        while (isdigit((unsigned char)*s)) { n = n * 10 + (uint64_t)(*s++ - '0'); if (n > UINT32_MAX) return false; }
        v->n[v->parts++] = (uint32_t)n;
        if (*s != '.' || v->parts == 3) break;
        ++s;
    }
    if (*s == '-' && v->parts == 3 && s[1]) {
        for (const char *p = s + 1; *p; ++p) if ((!isalnum((unsigned char)*p) && *p != '.' && *p != '-') || isupper((unsigned char)*p)) return false;  /* -rc.1 and -RC.1 would be one file on many disks */
        v->pre = arena_strdup(a, s + 1);
        return true;
    }
    return !*s;
}
/* As semantic versioning orders them: 1.0.0-rc.2 < 1.0.0-rc.10 < 1.0.0. */
static int compare_pre(const char *a, const char *b) {
    if (!*a || !*b) return !*a - !*b;
    while (*a && *b) {
        size_t n = strcspn(a, "."), m = strcspn(b, ".");
        bool x = strspn(a, "0123456789") >= n, y = strspn(b, "0123456789") >= m;
        int c = x != y ? (x ? -1 : 1) : x && n != m ? (n < m ? -1 : 1) : strncmp(a, b, n < m ? n : m);
        if (!c && n != m) c = n < m ? -1 : 1;
        if (c) return c < 0 ? -1 : 1;
        a += n; b += m; a += *a == '.'; b += *b == '.';
    }
    return !!*a - !!*b;
}
static int compare(const Version *a, const Version *b) {
    for (int i = 0; i < 3; ++i) if (a->n[i] != b->n[i]) return a->n[i] < b->n[i] ? -1 : 1;
    return compare_pre(a->pre, b->pre);
}
/* Versions that promise to work in place of each other share this: "1", "0_3", "0_0_5". */
static char *line_of(Arena *a, const Version *v) {
    if (v->n[0]) return text(a, "%u", v->n[0]);
    if (v->n[1]) return text(a, "0_%u", v->n[1]);
    return v->parts < 3 ? text(a, "0_%u", v->n[1]) : text(a, "0_0_%u", v->n[2]);
}
static char *shown(Arena *a, const Version *v) { return text(a, "%u.%u.%u%s%s", v->n[0], v->n[1], v->n[2], *v->pre ? "-" : "", v->pre); }
/* A version before its release is only taken by those who ask for one of the same release. */
static bool will_do(const Version *want, const Version *v) {
    return compare(v, want) >= 0 && (!*v->pre || (*want->pre && !memcmp(v->n, want->n, sizeof(v->n))));
}

/* ---- The manifest ---- */
const char *clack_toml_space(const char *s, bool lines) {
    for (;;) {
        while (*s == ' ' || *s == '\t' || *s == '\r' || (lines && *s == '\n')) ++s;
        if (*s != '#') return s;
        s += strcspn(s, "\n");
    }
}
const char *clack_toml_string(Arena *a, const char **cursor) {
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

typedef struct Need {               /* one line of [dependencies], or one of a version in the index */
    const char *alias, *name;
    Version min;
    const char *path, *git, *rev;
} Need;
typedef struct Manifest { const char *name, *version, *about, *entry, *features; Need *needs; int need_count, need_cap; } Manifest;

/* What a list may hold. A name that means something to this clack, or to a later one, only cannot be used as it is. */
static const char *bad_form(const char *n) {
    size_t len = strlen(n);
    if (!len || len > NAME_CAP) return "a package name has 1 to 64 characters";
    if (*n < 'a' || *n > 'z') return "a package name begins with a small letter";
    for (const char *p = n; *p; ++p) if (!(*p >= 'a' && *p <= 'z') && !isdigit((unsigned char)*p) && *p != '_') return "a package name has small letters, digits and _ only";
    return strstr(n, "__") || n[len - 1] == '_' ? "a package name has no double _ and none at its end" : NULL;
}
static const char *bad_name(const char *n) {
    static const char *const words[] = {"as","break","const","continue","crate","else","enum","extern","false","fn","for","if","impl","in","let","loop","match","mod","mut","pub",
        "return","self","static","std","struct","super","trait","true","type","unsafe","use","where","while","requires","ensures","invariant","main",NULL};
    const char *bad = bad_form(n);
    if (bad) return bad;
    for (int i = 0; words[i]; ++i) if (eq(words[i], n)) return "a package cannot be named like a word of the language";
    return clack_std_module(n) ? "the standard library has a module of this name" : NULL;
}

static bool read_need(Arena *a, const char *alias, const char **cursor, Need *d, const char **why) {
    const char *s = *cursor, *version = NULL;
    *d = (Need){.alias = alias, .name = alias};
    if (*s != '{') version = clack_toml_string(a, &s);
    else {
        s = clack_toml_space(s + 1, true);
        while (*s && *s != '}') {
            const char *k = s;
            s += strspn(s, "abcdefghijklmnopqrstuvwxyz_");
            char *key = arena_strndup(a, k, (size_t)(s - k));
            s = clack_toml_space(s, true);
            if (*s != '=') { *why = "expected { key = \"value\" }"; return false; }
            s = clack_toml_space(s + 1, true);
            const char **to = eq(key, "version") ? &version : eq(key, "package") ? &d->name : eq(key, "path") ? &d->path : eq(key, "git") ? &d->git : eq(key, "rev") ? &d->rev : NULL;
            if (!to) { *why = text(a, "unknown key `%s`; there are version, package, path, git and rev", key); return false; }
            if (!(*to = clack_toml_string(a, &s))) { *why = text(a, "`%s` has to be a \"text\"", key); return false; }
            s = clack_toml_space(s, true);
            if (*s == ',') s = clack_toml_space(s + 1, true); else if (*s != '}') { *why = "expected , or }"; return false; }
        }
        if (*s++ != '}') { *why = "expected }"; return false; }
    }
    *cursor = s;
    if (!d->path + !d->git + !version != 2) { *why = "say one of: a version, { path = \"..\" } or { git = \"..\" }"; return false; }
    if (version && !version_of(a, version, &d->min)) {
        *why = strpbrk(version, "^~=<>*, ") ? "write the oldest version that will do, as in \"1.4\"; clack.lock holds the exact one" : "a version is written like \"1.4\" or \"1.4.2\"";
        return false;
    }
    /* Before 1.0 the second number is what may break things, and before 0.1 the third. */
    if (version && !d->min.n[0] && (d->min.parts == 1 || (d->min.parts == 2 && !d->min.n[1]))) {
        *why = d->min.parts == 1 ? "below 1.0 say which one, as in \"0.3\"" : "below 0.1 say exactly which one, as in \"0.0.5\"";
        return false;
    }
    const char *bad = bad_name(alias);
    if (!bad) bad = bad_form(d->name);
    if (bad) { *why = bad; return false; }
    return true;
}

/* `where` is what an error calls this file. */
static bool read_manifest(Arena *a, const char *s, const char *where, Manifest *m) {
    enum { OTHER, PACKAGE, NEEDS, FEATURES } section = PACKAGE;
    *m = (Manifest){0};
    const char *start = s;
    while (*(s = clack_toml_space(s, true))) {
        if (*s == '[') {
            size_t n = strcspn(s, "\n]");
            char *name = arena_strndup(a, s + 1, n ? n - 1 : 0);
            if (!strncmp(name, "dependencies.", 13)) {
                int line = 1;
                for (const char *p = start; p < s; ++p) line += *p == '\n';
                fprintf(stderr, "clack: %s:%d: [%s]: write it as a line of [dependencies], as in %s = \"1.4\"\n", where, line, name, name + 13);
                return false;
            }
            section = eq(name, "package") ? PACKAGE : eq(name, "dependencies") ? NEEDS : eq(name, "features") ? FEATURES : OTHER;
            s += strcspn(s, "\n");
            continue;
        }
        if (section == OTHER) { s += strcspn(s, "\n"); continue; }
        const char *k = s;
        s += strcspn(s, "\t =\r\n");
        char *key = arena_strndup(a, k, (size_t)(s - k));
        s = clack_toml_space(s, false);
        const char *why = "expected name = \"version\"";
        bool ok = *s == '=';
        if (ok) s = clack_toml_space(s + 1, false);
        if (section == NEEDS) {
            Need d;
            ok = ok && read_need(a, key, &s, &d, &why);
            for (int i = 0; ok && i < m->need_count; ++i) if (eq(m->needs[i].alias, key)) { ok = false; why = "listed twice"; }
            if (ok) { s = clack_toml_space(s, false); if (*s && *s != '\n') { ok = false; why = "something is left on the line"; } }
            if (!ok) {
                int line = 1;
                for (const char *p = start; p < k; ++p) line += *p == '\n';
                fprintf(stderr, "clack: %s:%d: dependency `%s`: %s\n", where, line, key, why);
                return false;
            }
            PUSH(a, m->needs, m->need_count, m->need_cap, d);
            continue;
        }
        if (section == FEATURES) {  /* those of `default`: a list of names, on one line or several */
            if (ok && eq(key, "default") && *s == '[') for (s = clack_toml_space(s + 1, true); *s && *s != ']'; ) {
                const char *one = clack_toml_string(a, &s);
                if (!one || !*one) break;
                m->features = m->features ? text(a, "%s,%s", m->features, one) : one;
                s = clack_toml_space(s, true); if (*s == ',') s = clack_toml_space(s + 1, true);
            }
            s += strcspn(s, "\n");
            continue;
        }
        const char **to = eq(key, "name") ? &m->name : eq(key, "version") ? &m->version : eq(key, "description") ? &m->about : eq(key, "entry") ? &m->entry : NULL;
        if (ok && to) *to = clack_toml_string(a, &s);
        s += strcspn(s, "\n");
    }
    return true;
}

/* ---- The bundle ---- */
typedef struct Entry { const char *path; const char *data; size_t len; } Entry;
typedef struct Bundle { Entry *v; int n; } Bundle;
#define BUNDLE_HEAD "clack-package 1\n"

static bool safe_path(const char *p) {
    if (!*p || strlen(p) > 200) return false;
    for (const char *part = p;; ) {
        size_t n = strcspn(part, "/");
        if (!n || part[0] == '.') return false;  /* no hidden file, no `..`, nothing absolute */
        for (size_t i = 0; i < n; ++i) if (!isalnum((unsigned char)part[i]) && !strchr("._-+", part[i])) return false;
        if (!part[n]) return true;
        part += n + 1;
    }
}
static bool read_bundle(Arena *a, const char *data, size_t len, Bundle *b) {
    *b = (Bundle){0};
    size_t head = strlen(BUNDLE_HEAD);
    if (len < head || memcmp(data, BUNDLE_HEAD, head)) return false;
    const char *s = data + head, *end = data + len;
    int cap = 0;
    while (s < end && *s != '\n') {
        const char *line = memchr(s, '\n', (size_t)(end - s));
        size_t size = 0;
        if (!line || !isdigit((unsigned char)*s)) return false;
        for (; isdigit((unsigned char)*s); ++s) { size = size * 10 + (size_t)(*s - '0'); if (size > LARGEST_BUNDLE) return false; }
        if (*s++ != ' ') return false;
        const char *path = arena_strndup(a, s, (size_t)(line - s));
        if (strlen(path) != (size_t)(line - s) || !safe_path(path) || (b->n && strcmp(b->v[b->n - 1].path, path) >= 0)) return false;
        PUSH(a, b->v, b->n, cap, (Entry){path, NULL, size});
        s = line + 1;
    }
    if (s++ >= end) return false;
    for (int i = 0; i < b->n; ++i) {
        if (b->v[i].len > (size_t)(end - s)) return false;
        b->v[i].data = s; s += b->v[i].len;
    }
    return s == end;
}
static const Entry *in_bundle(const Bundle *b, const char *path) {
    for (int i = 0; i < b->n; ++i) if (eq(b->v[i].path, path)) return &b->v[i];
    return NULL;
}

/* Hidden files never are in a package. What builds and other tools leave behind is so only at the top: `src/build/` is source. */
static bool left_out(const char *name, bool top) {
    static const char *const names[] = {LOCK_NAME, "vendor", "target", "build", "dist", NULL};
    for (int i = 0; top && names[i]; ++i) if (eq(names[i], name)) return true;
    return *name == '.' || eq(name, "node_modules");
}
/* Keys and passwords by the names they usually have, also as `x.pem.bak` or in a folder `secrets`. Source and text to read may be about them. */
static bool secret(const char *path) {
    static const char *const kinds[] = {"pem", "key", "p8", "p12", "pfx", "jks", "keystore", "kdbx", "ppk", "gpg", "asc", "env", NULL};
    static const char *const words[] = {"secret", "credential", "password", "passwd", "id_rsa", "id_dsa", "id_ecdsa", "id_ed25519", "authkey", "auth_key", "private_key", "private-key",
        "privatekey", "service-account", "service_account", "serviceaccount", "api_key", "api-key", "apikey", NULL};
    static const char *const fine[] = {".clack", ".cl", ".rt", ".rs", ".c", ".h", ".m", ".md", ".pub", NULL};
    char low[256];
    size_t n = 0;
    for (; path[n] && n + 1 < sizeof(low); ++n) low[n] = (char)tolower((unsigned char)path[n]);
    low[n] = 0;
    const char *name = strrchr(low, '/') ? strrchr(low, '/') + 1 : low, *dot = strrchr(name, '.');
    for (int i = 0; dot && fine[i]; ++i) if (eq(dot, fine[i])) return false;
    for (int i = 0; words[i]; ++i) if (strstr(low, words[i])) return true;
    if (!strncmp(name, "env.", 4)) return true;
    for (const char *part = strchr(name, '.'); part; part = strchr(part, '.')) {
        size_t len = strcspn(++part, ".");
        for (int i = 0; kinds[i]; ++i) if (strlen(kinds[i]) == len && !strncmp(part, kinds[i], len)) return true;
    }
    return false;
}
/* A registry that is kept inside the project is not part of the package. */
static bool holds_registry(Arena *a, const char *dir) {
    char head[17] = {0};
    FILE *f = fopen(join(a, dir, "names"), "rb");
    size_t n = f ? fread(head, 1, 16, f) : 0;
    if (f) fclose(f);
    return n == 16 && eq(head, "clack-registry 1");
}
typedef struct Files { const char **v; int n, cap; } Files;
/* What cannot be in a package stops its author from publishing it. In somebody else's repository it is passed over. */
static bool list_files(Arena *a, const char *root, const char *under, bool pass, Files *out) {
#ifdef _WIN32
    WIN32_FIND_DATAA e;
    HANDLE d = FindFirstFileA(text(a, "%s/%s%s*", root, under, *under ? "/" : ""), &e);
    if (d == INVALID_HANDLE_VALUE) return false;
    bool ok = true, more = true;
    for (; ok && more; more = FindNextFileA(d, &e) != 0) {
        const char *name = e.cFileName; bool folder = (e.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, link = (e.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    DIR *d = opendir(*under ? join(a, root, under) : root);
    if (!d) return false;
    bool ok = true;
    for (struct dirent *e; ok && (e = readdir(d)); ) {
        const char *name = e->d_name;
        struct stat st;
        if (left_out(name, !*under)) continue;
        if (lstat(join(a, root, *under ? text(a, "%s/%s", under, name) : name), &st)) { ok = false; break; }
        bool folder = S_ISDIR(st.st_mode), link = !folder && !S_ISREG(st.st_mode);
#endif
        if (left_out(name, !*under)) continue;
        char *path = *under ? text(a, "%s/%s", under, name) : arena_strdup(a, name);
        if (pass && !folder && (link || secret(path) || !safe_path(path))) continue;
        if (link) { complain("a package has plain files only, no links", path); ok = false; }
        else if (folder) ok = holds_registry(a, join(a, root, path)) || list_files(a, root, path, pass, out);
        else if (secret(path)) { complain("this looks like a secret; take it out of the folder, or give it another name", path); ok = false; }
        else if (!safe_path(path)) { complain("a name in a package has letters, digits and ._-+ only", path); ok = false; }
        else PUSH(a, out->v, out->n, out->cap, path);
    }
#ifdef _WIN32
    FindClose(d);
#else
    closedir(d);
#endif
    return ok;
}
static int by_name(const void *x, const void *y) { return strcmp(*(const char *const *)x, *(const char *const *)y); }
static bool make_bundle(Arena *a, const char *root, bool pass, StrBuf *out) {
    Files files = {0};
    if (!list_files(a, root, "", pass, &files)) return complain("cannot read all of", root), false;
    qsort(files.v, (size_t)files.n, sizeof(*files.v), by_name);
    StrBuf body = {0};
    sb_push_str(out, BUNDLE_HEAD);
    bool ok = true;
    for (int i = 0; ok && i < files.n; ++i) {
        size_t len = 0;
        char *data = clack_read_file_all(join(a, root, files.v[i]), &len);
        if (!data) { complain("cannot read", files.v[i]); ok = false; break; }
        sb_printf(out, "%zu %s\n", len, files.v[i]);
        sb_push_len(&body, data, len);
        free(data);
        if (body.len > LARGEST_BUNDLE) { complain("a package is at most 32 MB", root); ok = false; }
    }
    sb_push_char(out, '\n');
    if (body.len) sb_push_len(out, body.data, body.len);
    sb_free(&body);
    return ok;
}

/* ---- What was chosen ---- */
typedef struct Pick {
    const char *name, *version;
    Version v;
    char sha[65];
    long long size;
    Need *needs; int need_count;    /* what this version needs; `alias` is not known here */
    const char *git, *commit, *rev; /* rev: what the project asked for, or HEAD */
    char *line;                     /* name and version line: "json 1" */
    bool live, present, locked, gone;  /* gone: the project does not name this address any more */
    bool beaten;                    /* it was followed, and is too old for something else */
} Pick;

typedef struct Release { Version v; const char *version; char sha[65]; long long size; Need *needs; int need_count; bool withdrawn; } Release;
typedef struct Known {              /* a package in the registry */
    const char *name, *about;
    Release newest;                 /* as the list of names has it; no version if all were withdrawn */
    char hash[33], got[33];         /* of its index file: as the list of names has it, and as it came */
    Release *releases; int release_count;
    enum { UNREAD, ASKED, READ } state;
    bool listed;
} Known;
typedef struct Edge { Need need; const char *from; } Edge;

typedef struct Solver {
    Arena *a;
    const char *root;               /* the project's folder */
    const char *registry;
    bool remote;
    const PackageOptions *opt;
    Net *net;
    char store[PATH_CAP], cache[PATH_CAP];
    Pick *picks; int pick_count, pick_cap; Table by_line;
    Known *known; int known_count, known_cap; Table by_name;
    Edge *waiting; int wait_count, wait_cap;
    Edge *todo; int todo_count, todo_cap;
    Pick *start; int start_count, start_cap;    /* what was chosen before it began */
    /* A version that was followed and then replaced may have asked for more than anything in use does. So it begins again, and
     * this time knows from the first mention of a package what the ones in use ask for. Then the order of lines says nothing. */
    Need *least; int least_count, least_cap; Table least_of;
    bool replaced;
    char *names_etag, *names_text;
    enum { NAMES_UNKNOWN, NAMES_ASKED, NAMES_READ } names;
    bool download, failed, anew;    /* anew: what is held is no good */
    int fetched;
} Solver;

static bool fail(Solver *s, const char *what, const char *arg) {
    if (!s->failed) complain(what, arg);
    s->failed = true;
    return false;
}

static char *bundle_name(Arena *a, const char *name, const char *version) { return text(a, "%s-%s.clackpkg", name, version); }
/* A package this machine has: in the project's vendor folder, or in the store. */
static char *held_bundle(Solver *s, const Pick *p, size_t *len) {
    const char *places[] = {join(s->a, s->root, text(s->a, "vendor/%s", bundle_name(s->a, p->name, p->version))), join(s->a, s->store, p->sha)};
    for (int i = 0; i < 2; ++i) {
        char *data = clack_read_file_all(places[i], len), sha[65];
        if (!data) continue;
        clack_sha256_hex_buf((const uint8_t *)data, *len, sha);
        if (eq(sha, p->sha)) return data;
        free(data);
        if (i) remove(places[i]);   /* damaged: fetch it again */
        else fprintf(stderr, "clack: %s is not what " LOCK_NAME " says; it is not used\n", places[i]);
    }
    return NULL;
}
static bool is_held(Solver *s, const Pick *p) {
    int64_t at = clack_file_size_bytes(join(s->a, s->store, p->sha));
    return at == p->size || clack_file_size_bytes(join(s->a, s->root, text(s->a, "vendor/%s", bundle_name(s->a, p->name, p->version)))) == p->size;
}

/* `name=1.2` as it stands in the index and in the lock. */
static bool read_needs(Arena *a, const char *s, Need **out, int *count) {
    int cap = 0;
    while (*(s += strspn(s, " "))) {
        size_t n = strcspn(s, " ");
        char *word = arena_strndup(a, s, n), *is = strchr(word, '=');
        Need d = {0};
        s += n;
        if (!is) return false;
        *is = 0; d.name = d.alias = word;
        if (!version_of(a, is + 1, &d.min) || bad_form(word)) return false;
        PUSH(a, *out, *count, cap, d);
    }
    return true;
}
static void write_needs(Arena *a, StrBuf *b, const Need *needs, int n) {
    for (int i = 0; i < n; ++i) sb_printf(b, " %s=%s", needs[i].name, shown(a, &needs[i].min));
}
static bool hex64(const char *s) { return strlen(s) == 64 && strspn(s, "0123456789abcdef") == 64; }
static char *word(Arena *a, const char **s) {
    *s += strspn(*s, " ");
    size_t n = strcspn(*s, " \n");
    char *w = arena_strndup(a, *s, n);
    *s += n;
    return w;
}

static Pick *picked(Solver *s, const char *name, const Version *v) {
    int at = look(&s->by_line, text(s->a, "%s %s", name, line_of(s->a, v)));
    return at < 0 || s->picks[at].gone ? NULL : &s->picks[at];
}
static Pick *pick(Solver *s, Pick p) {
    p.line = text(s->a, "%s %s", p.name, line_of(s->a, &p.v));
    int at = look(&s->by_line, p.line);
    if (at >= 0) { p.beaten |= s->picks[at].beaten; s->picks[at] = p; return &s->picks[at]; }
    put(&s->by_line, p.line, s->pick_count);
    PUSH(s->a, s->picks, s->pick_count, s->pick_cap, p);
    return &s->picks[s->pick_count - 1];
}

/* ---- clack.lock ---- */
#define LOCK_HEAD "# What this project was built with. Written by clack; keep it with the source.\nclack-lock 1\n"
static bool read_lock(Solver *s) {
    size_t len;
    const char *path = join(s->a, s->root, LOCK_NAME);
    char *data = clack_read_file_all(path, &len);
    if (!data) return true;
    bool ok = true, head = false;
    int number = 0;
    for (const char *at = data; ok && *at; ) {
        size_t n = strcspn(at, "\n");
        const char *line = arena_strndup(s->a, at, n);
        at += n + (at[n] == '\n'); ++number;
        if (n && line[n - 1] == '\r') line = arena_strndup(s->a, line, n - 1);
        if (!*line || *line == '#') continue;
        if (!head) { ok = head = eq(line, "clack-lock 1"); continue; }
        Pick p = {.locked = true};
        p.name = word(s->a, &line); p.version = word(s->a, &line);
        const char *sha = word(s->a, &line), *size = word(s->a, &line);
        ok = !bad_form(p.name) && version_of(s->a, p.version, &p.v) && p.v.parts == 3 && hex64(sha) && (p.size = strtoll(size, NULL, 10)) > 0;
        if (!ok) break;
        memcpy(p.sha, sha, 65);
        const char *git = strstr(line, " @ ");
        if (git) {
            const char *g = git + 3;
            p.git = word(s->a, &g); p.commit = word(s->a, &g); p.rev = word(s->a, &g);
            line = arena_strndup(s->a, line, (size_t)(git - line));
        }
        ok = read_needs(s->a, line, &p.needs, &p.need_count);
        if (ok) pick(s, p);
    }
    free(data);
    if (!ok && !head) fprintf(stderr, "clack: %s was written by a newer clack, or is damaged; `clack update` makes a new one\n", path);
    else if (!ok) fprintf(stderr, "clack: %s:%d: damaged line; `clack update` makes a new one\n", path, number);
    return ok;
}
static int by_pick(const void *x, const void *y) {
    const Pick *a = *(const Pick *const *)x, *b = *(const Pick *const *)y;
    int c = strcmp(a->name, b->name);
    return c ? c : compare(&a->v, &b->v);
}
static Pick **in_order(Solver *s, int *count) {
    Pick **v = arena_alloc(s->a, sizeof(*v) * (size_t)(s->pick_count + 1));
    *count = 0;
    for (int i = 0; i < s->pick_count; ++i) if (s->picks[i].live) v[(*count)++] = &s->picks[i];
    qsort(v, (size_t)*count, sizeof(*v), by_pick);
    return v;
}
static bool write_lock(Solver *s) {
    const char *path = join(s->a, s->root, LOCK_NAME);
    StrBuf b = {0};
    int n;
    Pick **v = in_order(s, &n);
    sb_push_str(&b, LOCK_HEAD);
    for (int i = 0; i < n; ++i) {
        sb_printf(&b, "%s %s %s %lld", v[i]->name, v[i]->version, v[i]->sha, v[i]->size);
        write_needs(s->a, &b, v[i]->needs, v[i]->need_count);
        if (v[i]->git) sb_printf(&b, " @ %s %s %s", v[i]->git, v[i]->commit, v[i]->rev);
        sb_push_char(&b, '\n');
    }
    size_t len = 0;
    char *old = clack_read_file_all(path, &len);
    bool same = old && len == b.len && !memcmp(old, b.data, len), ok = true;
    if (!n && !old) same = true;
    if (!same) {
        if (s->opt->locked) ok = fail(s, "clack.lock does not match clack.toml, and --locked forbids changing it", "run `clack install` without --locked and keep the new clack.lock");
        else if (!clack_write_file_atomic(path, b.data, b.len)) ok = fail(s, "cannot write", path);
    }
    free(old); sb_free(&b);
    return ok;
}

/* ---- The registry ----
 * names              clack-registry 1, then a line per package: name, its newest version, needs, a colon and what it is for
 * index/<name>       clack-index 1, then a line per version, for those who need another than the newest
 * A version is written as: version sha256 size hash-of-the-index needs, without that hash in the index itself. A version that
 * was withdrawn has a ! after it. So the first file tells all that most projects need to know, and one round trip is enough.
 * bundles/<name>-<version>.clackpkg
 * The last line of both lists is a dot and how many lines there are, so one that was cut off on the way is not taken for the whole.
 * All are plain files, so any web server or folder will do.
 * The files are written in this order: bundle, index, names. So an index may know more than the names do, for a moment or because
 * somebody was stopped in between, and that is fine: everything it names is there. */
enum { GET_NAMES, GET_INDEX, GET_BUNDLE };

static Known *known(Solver *s, const char *name) {
    int at = look(&s->by_name, name);
    if (at >= 0) return &s->known[at];
    char *own = arena_strdup(s->a, name);
    put(&s->by_name, own, s->known_count);
    PUSH(s->a, s->known, s->known_count, s->known_cap, (Known){.name = own});
    return &s->known[s->known_count - 1];
}
static void short_hash(const char *data, size_t len, char out[33]) {
    char full[65];
    clack_sha256_hex_buf((const uint8_t *)data, len, full);
    memcpy(out, full, 32); out[32] = 0;
}
/* version sha256 size needs, up to the end of the line or a colon */
static bool read_release(Solver *s, const char **line, char *hash, Release *r) {
    char *version = word(s->a, line), *sha = word(s->a, line), *size = word(s->a, line);
    size_t n = strlen(version);
    if (n && version[n - 1] == '!') { r->withdrawn = true; version[n - 1] = 0; }
    r->version = version;
    if (!version_of(s->a, version, &r->v) || r->v.parts != 3 || !hex64(sha) || (r->size = strtoll(size, NULL, 10)) <= 0 || r->size > LARGEST_BUNDLE + (1 << 20)) return false;
    memcpy(r->sha, sha, 65);
    if (hash) {
        const char *h = word(s->a, line);
        if (strlen(h) != 32) return false;
        memcpy(hash, h, 33);
    }
    const char *end = *line + strcspn(*line, ":\n");
    bool ok = read_needs(s->a, arena_strndup(s->a, *line, (size_t)(end - *line)), &r->needs, &r->need_count);
    *line = end;
    return ok;
}
static bool last_line(const char *t, int lines) {
    char *end;
    if (strncmp(t, ". ", 2) || !isdigit((unsigned char)t[2])) return false;
    return strtol(t + 2, &end, 10) == lines && eq(end, "\n");
}
static bool read_names(Solver *s, const char *t) {
    if (strncmp(t, "clack-registry 1\n", 17)) return fail(s, "this is not a registry that this clack can read", s->registry);
    for (int i = 0; i < s->known_count; ++i) s->known[i].listed = false;
    int lines = 0;
    for (t += 17; *t != '.'; t += strcspn(t, "\n"), t += *t == '\n', ++lines) {
        const char *line = t;
        char *name = word(s->a, &line);
        Known *k = bad_form(name) ? NULL : known(s, name);
        if (k) k->newest = (Release){0};
        if (!k || !read_release(s, &line, k->hash, &k->newest) || *line != ':') return fail(s, "the registry's list of names is damaged", s->registry);
        k->listed = true;
        ++line; line += strspn(line, " ");
        char *about = arena_strndup(s->a, line, strcspn(line, "\n"));
        for (char *p = about; *p; ++p) if ((unsigned char)*p < ' ' || *p == 127) *p = ' ';  /* it is shown on a terminal */
        k->about = about;
    }
    if (!last_line(t, lines)) return fail(s, "the registry's list of names is damaged", s->registry);
    s->names = NAMES_READ;
    return true;
}
static bool read_index(Solver *s, Known *k, const char *t) {
    int cap = 0, lines = 0;
    k->releases = NULL; k->release_count = 0;
    bool ok = !strncmp(t, "clack-index 1\n", 14);
    for (t += ok ? 14 : 0; ok && *t != '.'; t += strcspn(t, "\n"), t += *t == '\n', ++lines) {
        Release r = {0};
        ok = read_release(s, &t, NULL, &r) && *t != ':';
        if (ok) PUSH(s->a, k->releases, k->release_count, cap, r);
    }
    ok = ok && last_line(t, lines);
    k->state = READ;
    return ok || fail(s, "the registry's index is damaged", k->name);
}

/* Whether an index is the one the names speak of, or a later one: that has the newest version they know. */
static bool current(const Known *k) {
    if (eq(k->got, k->hash)) return true;
    for (int i = 0; i < k->release_count; ++i) if (!compare(&k->releases[i].v, &k->newest.v) && eq(k->releases[i].sha, k->newest.sha)) return true;
    return false;
}

static void arrived(Net *, Fetch *, void *);
static bool ready(Solver *s) {
    if (s->net) return true;
    char why[200];
    if (s->opt->offline) return fail(s, "this needs the registry, and --offline forbids asking it", s->registry);
    const char *token = getenv("CLACK_REGISTRY_TOKEN");
    const char *host = s->registry + 7;  /* both names of this machine have nine letters */
    const char *port = strchr(s->registry, ':');
    port += port ? strspn(port, ":/") : 0;  /* the address itself, and the first / after it */
    const char *user = port ? strchr(port, '@') : NULL;
    if (user && user < port + strcspn(port, "/?#")) return fail(s, "a registry address has no user name in it (use CLACK_REGISTRY_TOKEN)", s->registry);
    if (!strncmp(s->registry, "http://", 7)) for (port = host + strcspn(host, ":/"); *port == ':' || isdigit((unsigned char)*port); ) ++port;
    if (!strncmp(s->registry, "http://", 7) && ((strncmp(host, "127.0.0.1", 9) && strncmp(host, "localhost", 9)) || (host[9] && host[9] != ':' && host[9] != '/') || (*port && *port != '/')))
        return fail(s, "a registry has an https:// address, or is on this computer", s->registry);
    if (!(s->net = clack_net_open(token, why, sizeof(why)))) return fail(s, why, NULL);
    return true;
}
static char *read_local(Solver *s, const char *what, size_t *len) { return clack_read_file_all(join(s->a, s->registry, what), len); }
static void serve(Solver *s, const char *name);

static void ask_names(Solver *s) {
    if (s->names != NAMES_UNKNOWN || s->failed) return;
    if (!s->remote) {
        size_t len;
        char *t = read_local(s, "names", &len);
        if (!t) { fail(s, "there is no registry here (no file `names`)", s->registry); return; }
        if (read_names(s, t)) serve(s, NULL);
        free(t);
        return;
    }
    size_t len = 0;
    char *kept = clack_read_file_all(join(s->a, s->cache, "names"), &len), *body = kept ? strchr(kept, '\n') : NULL;
    if (body) {                     /* the first line: the hash of what follows, and the ETag it came with */
        char hash[33];
        *body++ = 0;
        short_hash(body, len - (size_t)(body - kept), hash);
        if (!strncmp(kept, hash, 32) && kept[32] == ' ') { s->names_etag = arena_strdup(s->a, kept + 33); s->names_text = arena_strndup(s->a, body, len - (size_t)(body - kept)); }
    }
    free(kept);
    if (s->opt->offline) {
        if (s->names_text) { if (read_names(s, s->names_text)) serve(s, NULL); }
        else fail(s, "--offline, and nothing is known of the registry yet", s->registry);
        return;
    }
    s->names = NAMES_ASKED;
    if (ready(s)) clack_net_get(s->net, text(s->a, "%s/names", s->registry), s->names_etag && *s->names_etag ? s->names_etag : NULL, GET_NAMES, 0);
}

static int distance(const char *a, const char *b) {  /* how many letters differ */
    int row[NAME_CAP + 2], n = (int)strlen(b);
    for (int j = 0; j <= n; ++j) row[j] = j;
    for (int i = 1; a[i - 1]; ++i) {
        int corner = row[0];
        row[0] = i;
        for (int j = 1; j <= n; ++j) {
            int up = row[j], best = corner + (a[i - 1] != b[j - 1]);
            if (up + 1 < best) best = up + 1;
            if (row[j - 1] + 1 < best) best = row[j - 1] + 1;
            corner = up; row[j] = best;
        }
    }
    return row[n];
}
static bool no_such(Solver *s, const char *name) {
    const char *close = NULL;
    int best = 3;
    for (int i = 0; i < s->known_count; ++i) if (s->known[i].listed) {
        int d = distance(name, s->known[i].name);
        if (d < best) { best = d; close = s->known[i].name; }
    }
    return fail(s, "the registry has no package named", close ? text(s->a, "%s; did you mean %s?", name, close) : name);
}

/* Asks for the index of a package, or reads the one that is held if it is still the current one. The names are known. */
static void ask_index(Solver *s, Known *k) {
    if (k->state != UNREAD || s->failed) return;
    if (!k->listed) { no_such(s, k->name); return; }
    size_t len = 0;
    char *kept = s->remote ? clack_read_file_all(join(s->a, s->cache, text(s->a, "index-%s", k->name)), &len) : read_local(s, text(s->a, "index/%s", k->name), &len);
    bool any = kept != NULL;
    if (any) {
        short_hash(kept, len, k->got);
        const char *own = !s->remote || eq(k->got, k->hash) ? arena_strndup(s->a, kept, len) : NULL;
        free(kept);
        if (own) {
            if (!read_index(s, k, own)) return;
            if (current(k)) serve(s, k->name); else fail(s, "the registry's index is older than its list of names", k->name);
            return;
        }
    }
    if (!s->remote) { fail(s, "the registry has no index for", k->name); return; }
    if (s->opt->offline) { fail(s, "--offline, and the older versions of this package were never looked up here", k->name); return; }
    k->state = ASKED;
    /* The hash is for the caches on the way: one that still has the file as it was does not know this address. */
    if (ready(s)) clack_net_get(s->net, text(s->a, "%s/index/%s?%s", s->registry, k->name, k->hash), NULL, GET_INDEX, (int)(k - s->known));
}

static const char *bundle_url(Solver *s, const Pick *p) { return text(s->a, "%s/bundles/%s", s->registry, bundle_name(s->a, p->name, p->version)); }
static bool from_git(Solver *s, Pick *p, const char *url, const char *rev);
static bool keep_bundle(Solver *s, Pick *p, const char *data, size_t len) {
    char sha[65];
    clack_sha256_hex_buf((const uint8_t *)data, len, sha);
    if (!eq(sha, p->sha)) return fail(s, "what was downloaded is not what the registry and clack.lock promise; it is thrown away", bundle_name(s->a, p->name, p->version));
    if (!clack_write_file_atomic(join(s->a, s->store, p->sha), data, len)) return fail(s, "cannot write to the package store", s->store);
    p->present = true; ++s->fetched;
    return true;
}
static void ask_bundle(Solver *s, Pick *p) {
    if (p->present || !s->download || s->failed) return;
    p->present = true;
    if (!s->anew && is_held(s, p)) return;
    if (p->git) { p->present = false; from_git(s, p, p->git, p->commit); return; }
    if (!s->remote) {
        size_t len;
        char *data = read_local(s, text(s->a, "bundles/%s", bundle_name(s->a, p->name, p->version)), &len);
        if (!data) { fail(s, "the registry lacks the file of", bundle_name(s->a, p->name, p->version)); return; }
        keep_bundle(s, p, data, len); free(data);
        return;
    }
    if (ready(s)) clack_net_get(s->net, bundle_url(s, p), NULL, GET_BUNDLE, (int)(p - s->picks));
}

/* What it needs in turn is put on a list, not called for: there may be thousands in a row. */
static void take(Solver *s, Pick p) {
    Pick *to = pick(s, p);
    ask_bundle(s, to);
    for (int i = 0; i < to->need_count; ++i) PUSH(s->a, s->todo, s->todo_count, s->todo_cap, (Edge){to->needs[i], to->name});
}
static void take_release(Solver *s, const char *name, const Release *r) {
    Pick p = {.name = name, .version = r->version, .v = r->v, .size = r->size, .needs = r->needs, .need_count = r->need_count};
    memcpy(p.sha, r->sha, 65);
    take(s, p);
}
static void choose(Solver *s, const Need *d, const char *from, Known *k) {
    const Release *best = NULL, *latest = NULL, *gone = NULL;
    const char *line = line_of(s->a, &d->min);
    for (int i = 0; i < k->release_count; ++i) {
        const Release *r = &k->releases[i];
        if (r->withdrawn) { if (will_do(&d->min, &r->v) && eq(line_of(s->a, &r->v), line)) gone = r; continue; }
        if (!latest || compare(&r->v, &latest->v) > 0) latest = r;
        if (eq(line_of(s->a, &r->v), line) && will_do(&d->min, &r->v) && (!best || compare(&r->v, &best->v) > 0)) best = r;
    }
    if (!best) {
        fail(s, text(s->a, "%s needs %s %s, %s", from, d->name, shown(s->a, &d->min), gone ? text(s->a, "and %s was withdrawn", gone->version) : "which the registry does not have"), latest ? text(s->a, "the newest is %s", latest->version) : "it has no version of it");
        return;
    }
    take_release(s, k->name, best);
}
/* Something needs this package. What is chosen already stays, unless it is too old. */
static void want(Solver *s, const Need *d, const char *from) {
    if (s->failed) return;
    if (s->least_count) {
        int at = look(&s->least_of, text(s->a, "%s %s", d->name, line_of(s->a, &d->min)));
        if (at >= 0 && compare(&s->least[at].min, &d->min) > 0) d = &s->least[at];
    }
    Pick *p = picked(s, d->name, &d->min);
    if (p && (p->git || compare(&p->v, &d->min) >= 0)) {  /* whether the one from git is new enough is looked at in the end */
        if (!p->locked) return;
        p->locked = false;           /* its own needs, once */
        take(s, *p);
        return;
    }
    if (p && !p->locked) { p->beaten = true; s->replaced = true; }
    if (s->names != NAMES_READ) {
        PUSH(s->a, s->waiting, s->wait_count, s->wait_cap, (Edge){*d, from});
        ask_names(s);
        return;
    }
    Known *k = known(s, d->name);
    const Release *newest = &k->newest;
    if (!k->listed) no_such(s, d->name);
    else if (!newest->withdrawn && eq(line_of(s->a, &newest->v), line_of(s->a, &d->min)) && will_do(&d->min, &newest->v)) take_release(s, k->name, newest);
    else if (k->state == READ) choose(s, d, from, k);
    else {
        PUSH(s->a, s->waiting, s->wait_count, s->wait_cap, (Edge){*d, from});
        ask_index(s, k);
    }
}
/* The index of a package is here, or the list of names if `name` is NULL: everything that waited for it goes on. */
static void work(Solver *s) {
    while (s->todo_count && !s->failed) { Edge e = s->todo[--s->todo_count]; want(s, &e.need, e.from); }
}
static void serve(Solver *s, const char *name) {
    Edge *was = s->waiting;
    int n = s->wait_count;
    s->waiting = NULL; s->wait_count = s->wait_cap = 0;
    for (int i = 0; i < n; ++i)
        if (name && !eq(was[i].need.name, name)) PUSH(s->a, s->waiting, s->wait_count, s->wait_cap, was[i]);
    for (int i = 0; i < n; ++i) if (!name || eq(was[i].need.name, name)) PUSH(s->a, s->todo, s->todo_count, s->todo_cap, was[i]);
}
static void arrive(Net *net, Fetch *f, void *ctx);
static void arrived(Net *net, Fetch *f, void *ctx) { arrive(net, f, ctx); work(ctx); }
static void arrive(Net *net, Fetch *f, void *ctx) {
    Solver *s = ctx;
    if (s->failed) return;
    if (f->kind == GET_NAMES && f->status == 304 && s->names_text) { if (read_names(s, s->names_text)) serve(s, NULL); return; }
    if (f->status != 200) {
        fail(s, f->status == 401 || f->status == 403 ? "the registry refuses access (CLACK_REGISTRY_TOKEN)" : "cannot download", f->status ? text(s->a, "%s: HTTP %ld", f->url, f->status) : text(s->a, "%s: %s", f->url, f->error));
        return;
    }
    const char *body = f->body.data ? f->body.data : "";
    if (f->kind == GET_BUNDLE) {
        if (eq(f->url, bundle_url(s, &s->picks[f->index]))) keep_bundle(s, &s->picks[f->index], body, f->body.len);
        return;                      /* or another version was chosen meanwhile */
    }
    clack_mkdir_p(s->cache);
    if (f->kind == GET_NAMES) {
        if (!read_names(s, body)) return;
        StrBuf b = {0};
        char hash[33];
        short_hash(body, f->body.len, hash);
        sb_printf(&b, "%s %s\n", hash, f->etag ? f->etag : ""); sb_push_len(&b, body, f->body.len);
        clack_write_file_atomic(join(s->a, s->cache, "names"), b.data, b.len);
        sb_free(&b);
        serve(s, NULL);
        return;
    }
    Known *k = &s->known[f->index];
    const char *own = arena_strndup(s->a, body, f->body.len);
    short_hash(own, f->body.len, k->got);
    if (eq(k->got, k->hash)) clack_write_file_atomic(join(s->a, s->cache, text(s->a, "index-%s", k->name)), own, f->body.len);
    if (read_index(s, k, own)) serve(s, k->name);
    (void)net;
}
/* A cache on the way may give an index as it was before the names were written. */
static bool torn(Solver *s) {
    for (int i = 0; i < s->known_count; ++i) if (s->remote && !s->opt->offline && s->known[i].state == READ && !current(&s->known[i])) return true;
    return false;
}

/* ---- Folders and git ---- */
/* Only for folders that this process made itself. */
static void remove_tree(Arena *a, const char *dir) {
#ifdef _WIN32
    const char *gone[] = {"cmd", "/c", "rmdir", "/s", "/q", dir, NULL};
    clack_spawn(gone, NULL, 0, false); (void)a;
#else
    DIR *d = opendir(dir);
    for (struct dirent *e; d && (e = readdir(d)); ) {
        if (eq(e->d_name, ".") || eq(e->d_name, "..")) continue;
        const char *path = join(a, dir, e->d_name);
        struct stat st;
        if (!lstat(path, &st) && S_ISDIR(st.st_mode)) remove_tree(a, path); else remove(path);
    }
    if (d) closedir(d);
    rmdir(dir);
#endif
}
/* Where git runs a hook, or something that a hook started, these say which repository is meant. They would win over `-C`. */
static const char *const git_names[] = {"GIT_DIR", "GIT_WORK_TREE", "GIT_COMMON_DIR", "GIT_INDEX_FILE", "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_PREFIX",
    "GIT_NAMESPACE", "GIT_SHALLOW_FILE", "GIT_GRAFT_FILE", "GIT_REPLACE_REF_BASE", "GIT_IMPLICIT_WORK_TREE", "GIT_CEILING_DIRECTORIES", "GIT_TEMPLATE_DIR",
    "GIT_QUARANTINE_PATH", "GIT_DEFAULT_HASH", "GIT_ATTR_SOURCE", "GIT_ATTR_GLOBAL", "GIT_ATTR_SYSTEM"};
enum { GIT_NAMES = sizeof(git_names) / sizeof(*git_names) };
static void set_env(const char *name, const char *value) {
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value) setenv(name, value, 1); else unsetenv(name);
#endif
}
static bool from_git(Solver *s, Pick *p, const char *url, const char *rev) {
    char tmp[PATH_CAP], why[] = "cannot fetch with git";
    if (s->opt->offline) return fail(s, "--offline, and this git package is not on this machine", url);
    for (const char *c = rev; !*rev || *c; ++c) if (!*rev || *rev == '-' || (unsigned char)*c <= ' ' || *c == ':') return fail(s, "this is not a branch, a tag or a commit", rev);
    for (const char *c = url; *c; ++c) if ((unsigned char)*c <= ' ' || *c == 127) return fail(s, "a git address has no spaces", url);
    if (*url == '-' || strstr(url, "::") || (strncmp(url, "https://", 8) && strncmp(url, "ssh://", 6) && strncmp(url, "file://", 7) && strncmp(url, "git@", 4)))
        return fail(s, "a git address begins with https://, ssh://, git@ or file://", url);
    if (!clack_mkdir_p(s->store)) return fail(s, "cannot write to the package store", s->store);
    clack_sweep_private(s->store);
    if (!clack_private_dir(s->store, tmp, sizeof(tmp))) return fail(s, "cannot write to the package store", s->store);
    /* The same bytes for everybody: nothing of the user's own settings may change a file on its way out of the repository. */
    const char *steps[][24] = {
        {"git", "init", "-q", "--template=", strspn(rev, "0123456789abcdef") == 64 ? "--object-format=sha256" : "--object-format=sha1", tmp, NULL},
        {"git", "-C", tmp, "fetch", "-q", "--depth", "1", url, rev, NULL},
        {"git", "-C", tmp, "-c", "core.hooksPath=/dev/null", "-c", "core.symlinks=false", "-c", "core.autocrlf=false", "-c", "core.eol=lf", "-c", "core.attributesFile=/dev/null",
         "-c", "filter.lfs.smudge=", "-c", "filter.lfs.process=", "-c", "filter.lfs.required=false", "checkout", "-q", "FETCH_HEAD", NULL},
        {"git", "-C", tmp, "rev-parse", "HEAD", NULL},
    };
    bool ok = true;
    StrBuf said = {0}, bundle = {0};
    const char *was[GIT_NAMES];
    for (int i = 0; i < GIT_NAMES; ++i) { was[i] = getenv(git_names[i]); if (was[i]) { was[i] = arena_strdup(s->a, was[i]); set_env(git_names[i], NULL); } }
    const char *system = getenv("GIT_ATTR_NOSYSTEM");
    set_env("GIT_ATTR_NOSYSTEM", "1");
    for (int i = 0; ok && i < 4; ++i) {
        said.len = 0; ok = clack_spawn(steps[i], &said, 1, false) == 0;
        if (!ok && i == 1 && said.data && strstr(said.data, "sha256") && !strstr(steps[0][4], "sha256")) {  /* a repository of the newer kind */
            remove_tree(s->a, join(s->a, tmp, ".git"));
            steps[0][4] = "--object-format=sha256"; ok = true; i = -1;
        }
    }
    for (int i = 0; i < GIT_NAMES; ++i) if (was[i]) set_env(git_names[i], was[i]);
    if (!system) set_env("GIT_ATTR_NOSYSTEM", NULL);
    if (!ok) fail(s, why, text(s->a, "%s %s\n%.*s", url, rev, (int)said.len, said.data ? said.data : ""));
    Manifest m;
    size_t len = 0;
    char *commit = ok ? arena_strndup(s->a, said.data, strcspn(said.data, "\n")) : NULL;
    ok = ok && make_bundle(s->a, tmp, true, &bundle);
    char *manifest = ok ? clack_read_file_all(join(s->a, tmp, "clack.toml"), &len) : NULL;
    if (ok && !manifest) ok = fail(s, "there is no clack.toml in", url);
    ok = ok && read_manifest(s->a, arena_strdup(s->a, manifest), url, &m);
    free(manifest);
    remove_tree(s->a, tmp);
    if (ok && p->sha[0]) ok = keep_bundle(s, p, bundle.data, bundle.len);  /* it was locked: the same bytes again */
    else if (ok) {
        const char *bad = m.name ? bad_name(m.name) : "its clack.toml has no name";
        Version v;
        if (bad || !m.version || !version_of(s->a, m.version, &v) || v.parts != 3) ok = fail(s, bad ? bad : "its clack.toml has no version like 1.2.3", url);
        else {
            *p = (Pick){.name = m.name, .version = m.version, .v = v, .size = (long long)bundle.len, .needs = m.needs, .need_count = m.need_count, .git = url, .commit = commit, .rev = rev};
            for (int i = 0; ok && i < m.need_count; ++i) if (m.needs[i].path || m.needs[i].git) ok = fail(s, "a package that others use needs packages of the registry only", url);
            clack_sha256_hex_buf((const uint8_t *)bundle.data, bundle.len, p->sha);
            ok = ok && keep_bundle(s, p, bundle.data, bundle.len);
        }
    }
    sb_free(&said); sb_free(&bundle);
    if (!ok) s->failed = true;
    return ok;
}
/* What a requirement stands for once it is chosen: a git package goes by the address it came from. */
static Pick *answer(Solver *s, const Need *d) {
    if (!d->git) return picked(s, d->name, &d->min);
    const char *rev = d->rev ? d->rev : "HEAD";
    for (int i = 0; i < s->pick_count; ++i) {
        Pick *p = &s->picks[i];
        if (p->git && !p->gone && eq(p->git, d->git) && eq(p->name, d->name) && eq(p->rev, rev)) return p;
    }
    return NULL;
}

/* Folders that are packages, and those that they name in turn. */
typedef struct Folder { const char *path; Manifest m; char *manifest; } Folder;
typedef struct Folders { Folder *v; int n, cap; } Folders;
static char *real(Arena *a, const char *path) {
#ifdef _WIN32
    char full[PATH_CAP];
    return _fullpath(full, path, sizeof(full)) ? arena_strdup(a, full) : arena_strdup(a, path);
#else
    char *r = realpath(path, NULL), *own = arena_strdup(a, r ? r : path);
    free(r);
    return own;
#endif
}
static int folder_of(Solver *s, Folders *f, const char *path, const char *manifest) {
    char *own = real(s->a, path);
    for (int i = 0; i < f->n; ++i) if (eq(f->v[i].path, own)) return i;
    Folder it = {.path = own};
    size_t len;
    char *data = manifest ? NULL : clack_read_file_all(join(s->a, path, "clack.toml"), &len);
    if (!manifest && !data) { fail(s, "there is no package in this folder (no clack.toml)", path); return -1; }
    it.manifest = arena_strdup(s->a, manifest ? manifest : data);
    free(data);
    if (!read_manifest(s->a, it.manifest, join(s->a, path, "clack.toml"), &it.m)) { s->failed = true; return -1; }
    int at = f->n;
    PUSH(s->a, f->v, f->n, f->cap, it);
    for (int i = 0; i < it.m.need_count; ++i) if (it.m.needs[i].path) {
        const Need *d = &it.m.needs[i];
        const char *next = *d->path == '/' ? d->path : join(s->a, own, d->path);
        int to = folder_of(s, f, next, NULL);
        if (to < 0) return -1;
        if (!f->v[to].m.name || !eq(f->v[to].m.name, d->name)) { fail(s, text(s->a, "the package in %s is not named", next), d->name); return -1; }
    }
    return at;
}

/* ---- Solving ---- */
static void place_of_cache(Solver *s) {
    char root[PATH_CAP], hash[33];
    clack_cas_root(root, sizeof(root));
    if (*root) clack_cas_ensure_dir(root);
    clack_path_join_buf(root, "packages", s->store, sizeof(s->store));
    short_hash(s->registry, strlen(s->registry), hash);
    hash[16] = 0;
    clack_path_join_buf(s->store, text(s->a, "registry-%s", hash), s->cache, sizeof(s->cache));
}
static const char *registry_of(Arena *a) {
    const char *own = getenv("CLACK_REGISTRY");
    if (!own || !*own) return DEFAULT_REGISTRY;
    size_t n = strlen(own);
    while (n > 1 && own[n - 1] == '/') --n;
    return arena_strndup(a, own, n);
}
static void solver(Solver *s, Arena *a, const char *root, const PackageOptions *opt) {
    *s = (Solver){.a = a, .root = root, .opt = opt, .download = true, .registry = registry_of(a), .by_line.a = a, .by_name.a = a};
    s->remote = !strncmp(s->registry, "http://", 7) || !strncmp(s->registry, "https://", 8);
    place_of_cache(s);
}
/* Marks what is in use, from these needs on, and makes sure that every need is met. */
static void reach(Solver *s, const Need *needs, int n, const char *who) {
    s->todo_count = 0;
    for (int i = 0; i < n; ++i) if (!needs[i].path) PUSH(s->a, s->todo, s->todo_count, s->todo_cap, (Edge){needs[i], who});
    while (s->todo_count && !s->failed) {
        Edge e = s->todo[--s->todo_count];
        Pick *p = answer(s, &e.need);
        if (p && p->beaten && !e.need.git) {
            int at = look(&s->least_of, p->line);
            if (at < 0) { put(&s->least_of, p->line, s->least_count); PUSH(s->a, s->least, s->least_count, s->least_cap, e.need); }
            else if (compare(&s->least[at].min, &e.need.min) < 0) s->least[at] = e.need;
        }
        if (!p) fail(s, text(s->a, "%s needs a package that was not found", e.from), e.need.name);
        else if (!e.need.git && compare(&p->v, &e.need.min) < 0)
            fail(s, text(s->a, "%s needs %s %s or newer, but the one from %s is", e.from, p->name, shown(s->a, &e.need.min), p->git ? p->git : "the registry"), p->version);
        else if (!p->live) {
            p->live = true;
            for (int i = 0; i < p->need_count; ++i) PUSH(s->a, s->todo, s->todo_count, s->todo_cap, (Edge){p->needs[i], p->name});
        }
    }
}
/* A package from git stands for all versions of its line, for as long as the project or one of its folders names it. */
static bool take_git(Solver *s, Folders *f) {
    for (int i = 0; i < s->pick_count; ++i) if (s->picks[i].git) {
        s->picks[i].gone = true;
        for (int k = 0; k < f->n; ++k) for (int n = 0; n < f->v[k].m.need_count; ++n) {
            const Need *d = &f->v[k].m.needs[n];
            if (d->git && eq(d->git, s->picks[i].git) && eq(d->name, s->picks[i].name) && eq(d->rev ? d->rev : "HEAD", s->picks[i].rev)) s->picks[i].gone = false;
        }
    }
    for (int i = 0; i < f->n; ++i) for (int k = 0; k < f->v[i].m.need_count; ++k) {
        const Need *d = &f->v[i].m.needs[k];
        if (!d->git) continue;
        Pick *p = answer(s, d), fresh = {0};
        if (p) { if (p->locked) { p->locked = false; take(s, *p); } continue; }
        if (!from_git(s, &fresh, d->git, d->rev ? d->rev : "HEAD")) return false;
        if (!eq(fresh.name, d->name)) return fail(s, text(s->a, "the package at %s is not named", d->git), d->name);
        Pick *other = picked(s, fresh.name, &fresh.v);
        if (other && other->git && !other->locked) return fail(s, "two different sources are named for", d->name);
        take(s, fresh);
        fresh.locked = true;         /* if it all begins again, this need not be fetched again */
        PUSH(s->a, s->start, s->start_count, s->start_cap, fresh);
    }
    return true;
}
/* Everything that the project and the folders it uses need, chosen and on this machine. Nothing is asked of the registry as
 * long as the lock answers. */
static bool solve(Solver *s, Folders *f) {
    enum { TRIES = 3, ROUNDS = 32 };
    if (!clack_mkdir_p(s->store)) return fail(s, "cannot create the package store", s->store);
    s->least_of.a = s->a;
    for (int i = 0; i < s->pick_count; ++i) PUSH(s->a, s->start, s->start_count, s->start_cap, s->picks[i]);
    for (int again = 0, round = 0; ; ) {
        if (!take_git(s, f)) break;
        for (int i = 0; i < f->n; ++i) for (int k = 0; k < f->v[i].m.need_count; ++k) {
            const Need *d = &f->v[i].m.needs[k];
            if (!d->path && !d->git) PUSH(s->a, s->todo, s->todo_count, s->todo_cap, (Edge){*d, f->v[i].m.name ? f->v[i].m.name : "this project"});
        }
        work(s);
        if (s->net) clack_net_run(s->net, arrived, s);
        if (s->failed) break;
        bool old = torn(s);
        if (old && ++again > TRIES) return fail(s, "the registry keeps changing; try again in a minute", s->registry);
        if (!old) {
            for (int i = 0; i < f->n; ++i) reach(s, f->v[i].m.needs, f->v[i].m.need_count, f->v[i].m.name ? f->v[i].m.name : "this project");
            if (s->failed || !s->replaced || ++round > ROUNDS) break;
        }
        s->pick_count = s->wait_count = s->todo_count = 0; s->replaced = false;
        s->by_line = (Table){.a = s->a};
        if (old) { s->names = NAMES_UNKNOWN; s->known_count = 0; s->by_name = (Table){.a = s->a}; }
        for (int i = 0; i < s->start_count; ++i) pick(s, s->start[i]);
    }
    return !s->failed;
}
static void finish(Solver *s) { clack_net_close(s->net); s->net = NULL; }

/* The bytes of all that was chosen, checked against the lock. What is damaged is fetched again. */
static bool hold(Solver *s, Pick **picks, int count, char **held, size_t *held_len) {
    for (int round = 0; round < 2 && !s->failed; ++round) {
        bool missing = false;
        for (int i = 0; i < count; ++i) if (!held[i]) {
            char *data = held_bundle(s, picks[i], &held_len[i]);
            if (data) { held[i] = arena_alloc(s->a, held_len[i] + 1); memcpy(held[i], data, held_len[i]); held[i][held_len[i]] = 0; free(data); continue; }
            if (round) return fail(s, "this package is damaged or gone", bundle_name(s->a, picks[i]->name, picks[i]->version));
            missing = true; picks[i]->present = false; s->anew = true;
            ask_bundle(s, picks[i]);
        }
        if (!missing) break;
        if (s->net) clack_net_run(s->net, arrived, s);
    }
    return !s->failed;
}

/* ---- For the compiler ---- */
static const char *library_entry(const Bundle *b, const char *dir, Arena *a) {
    static const char *const usual[] = {"src/lib.clack", "src/lib.cl", NULL};
    for (int i = 0; usual[i]; ++i) if (b ? in_bundle(b, usual[i]) != NULL : clack_is_file(join(a, dir, usual[i]))) return usual[i];
    return NULL;
}
static bool is_source(const char *path) {
    const char *dot = strrchr(path, '.');
    return dot && (eq(dot, ".clack") || eq(dot, ".cl") || eq(dot, ".rt") || eq(dot, ".rs")) && !strncmp(path, "src/", 4);
}
/* What `entry` says of a package. A program names its src/main.clack there, and may have a library besides. */
static bool is_library(const char *entry) { return strncmp(entry, "src/main.", 9) != 0; }
bool clack_packages_load(Arena *a, const char *root, const char *manifest, const PackageOptions *opt, SourceSet *ss, PackageSet *out) {
    Solver s;
    Folders f = {0};
    *out = (PackageSet){0};
    solver(&s, a, root, opt);
    if (folder_of(&s, &f, root, manifest) < 0) return false;
    bool any = false;
    for (int i = 0; i < f.n; ++i) any |= f.v[i].m.need_count > 0;
    if (!any) return true;
    if (!read_lock(&s) || !solve(&s, &f) || !write_lock(&s)) { finish(&s); return false; }
    int count;
    Pick **picks = in_order(&s, &count);
    char **held = zeroed(a, sizeof(*held) * (size_t)(count + 1));
    size_t *held_len = zeroed(a, sizeof(*held_len) * (size_t)(count + 1));
    hold(&s, picks, count, held, held_len);
    finish(&s);
    if (s.failed) return false;
    if (s.fetched && !opt->quiet) fprintf(stderr, "clack: fetched %d package%s\n", s.fetched, s.fetched == 1 ? "" : "s");
    Package *v = zeroed(a, sizeof(*v) * (size_t)(f.n + count));
    int *at = arena_alloc(a, sizeof(int) * (size_t)(s.pick_count + 1));
    out->v = v; out->n = f.n + count;
    Manifest *of = zeroed(a, sizeof(*of) * (size_t)out->n);
    for (int i = 0; i < f.n; ++i) {
        of[i] = f.v[i].m;
        v[i] = (Package){.name = f.v[i].m.name, .root = f.v[i].path, .manifest = f.v[i].manifest};
        if (!i) continue;
        const char *entry = f.v[i].m.entry ? f.v[i].m.entry : library_entry(NULL, f.v[i].path, a);
        if (!entry) return complain("this package has no src/lib.clack", f.v[i].path), false;
        v[i].mount = text(a, "%s__here%s", v[i].name, i > 1 ? text(a, "_%d", i) : "");
        v[i].entry = join(a, f.v[i].path, entry);
        char *dir = arena_strdup(a, v[i].entry);
        clack_dirname(v[i].entry, dir, strlen(dir) + 1);
        v[i].dir = dir;
    }
    for (int i = 0; i < count; ++i) {
        const Pick *p = picks[i];
        Package *k = &v[f.n + i];
        at[p - s.picks] = f.n + i;
        size_t len = held_len[i];
        char *own = held[i];
        Bundle b;
        const char *label = text(a, "%s@%s", p->name, p->version);
        if (!read_bundle(a, own, len, &b)) return complain("this is not a package that this clack can read", label), false;
        const Entry *m = in_bundle(&b, "clack.toml");
        *k = (Package){.name = p->name, .version = p->version, .bundle = own, .bundle_len = len, .mount = text(a, "%s__%s", p->name, line_of(a, &p->v))};
        if (!m) return complain("this package has no clack.toml", label), false;
        k->manifest = arena_strndup(a, m->data, m->len);
        if (!read_manifest(a, k->manifest, label, &of[f.n + i])) return false;
        const char *entry = library_entry(&b, NULL, a);
        if (of[f.n + i].entry && is_library(of[f.n + i].entry)) entry = in_bundle(&b, of[f.n + i].entry) ? of[f.n + i].entry : NULL;
        if (!entry) return complain("this package has no src/lib.clack, or not the entry that it names", label), false;
        k->entry = text(a, "%s/%s", label, entry);
        char *dir = arena_strdup(a, k->entry);
        clack_dirname(k->entry, dir, strlen(dir) + 1);
        k->dir = dir;
        for (int e = 0; e < b.n; ++e) {
            const char *path = text(a, "%s/%s", label, b.v[e].path);
            if (!is_source(b.v[e].path)) sourceset_add_beside(ss, path, b.v[e].data, b.v[e].len);  /* for include_str! */
            else if (sourceset_add_memory(ss, path, b.v[e].data, b.v[e].len) < 0) return false;
        }
    }
    for (int i = 0; i < out->n; ++i) {
        v[i].says_version = of[i].version; v[i].features = of[i].features;
        v[i].uses = zeroed(a, sizeof(*v[i].uses) * (size_t)(of[i].need_count + 1));
        for (int k = 0; k < of[i].need_count; ++k) {
            const Need *d = &of[i].needs[k];
            int to = -1;
            if (d->path && i < f.n) {
                char *path = real(a, *d->path == '/' ? d->path : join(a, f.v[i].path, d->path));
                for (int j = 1; j < f.n; ++j) if (eq(f.v[j].path, path)) to = j;
            } else if (!d->path) { const Pick *p = answer(&s, d); if (p && p->live) to = at[p - s.picks]; }
            if (to < 0) return complain(text(a, "%s needs a package that clack.lock does not have; run `clack update`", v[i].name ? v[i].name : "this project"), d->name), false;
            v[i].uses[v[i].use_count++] = (PackageName){d->alias, to};
        }
    }
    return true;
}

static int count_files(Arena *a, const char *dir) {  /* -1: something is there that no package has */
#ifdef _WIN32
    (void)a; (void)dir;
    return 0;
#else
    DIR *d = opendir(dir);
    int n = d ? 0 : -1;
    for (struct dirent *e; n >= 0 && (e = readdir(d)); ) {
        if (eq(e->d_name, ".") || eq(e->d_name, "..")) continue;
        const char *path = join(a, dir, e->d_name);
        struct stat st;
        int more = lstat(path, &st) ? -1 : S_ISDIR(st.st_mode) ? count_files(a, path) : S_ISREG(st.st_mode) ? 1 : -1;
        n = more < 0 ? -1 : n + more;
    }
    if (d) closedir(d);
    return n;
#endif
}
static bool same_files(Arena *a, const char *place, const Bundle *b) {
    int n = count_files(a, place);
#ifndef _WIN32
    if (n != b->n) return false;
#endif
    for (int i = 0; i < b->n; ++i) {
        size_t len;
        char *data = clack_read_file_all(join(a, place, b->v[i].path), &len);
        bool same = data && len == b->v[i].len && !memcmp(data, b->v[i].data, len);
        free(data);
        if (!same) return false;
    }
    return n >= 0;
}
bool clack_package_has(Arena *a, const Package *p, const char *path) {
    Bundle b;
    return safe_path(path) && read_bundle(a, p->bundle, p->bundle_len, &b) && in_bundle(&b, path);
}
bool clack_package_path(const char *path) { return safe_path(path); }
bool clack_package_files(Arena *a, Package *p) {
    if (p->root) return true;
    char sha[65], root[PATH_CAP], store[PATH_CAP], tmp[PATH_CAP];
    clack_sha256_hex_buf((const uint8_t *)p->bundle, p->bundle_len, sha);
    clack_cas_root(root, sizeof(root));
    clack_path_join_buf(root, "packages", store, sizeof(store));
    const char *place = join(a, store, text(a, "files-%s", sha));
    Bundle b;
    if (!read_bundle(a, p->bundle, p->bundle_len, &b)) return complain("this is not a package that this clack can read", p->name), false;
    for (int tries = 0; !same_files(a, place, &b); ++tries) {  /* not there yet, or somebody changed it */
        bool ok = tries < 5 && clack_private_dir(store, tmp, sizeof(tmp));
        if (!ok) return complain("cannot write to the package store", place), false;
        for (int i = 0; ok && i < b.n; ++i) {
            const char *to = join(a, tmp, b.v[i].path);
            char dir[PATH_CAP];
            clack_dirname(to, dir, sizeof(dir));
            ok = clack_mkdir_p(dir) && clack_write_file_atomic(to, b.v[i].data, b.v[i].len);
        }
        if (ok && rename(tmp, place) && clack_is_dir(place)) {
            /* Another build may have put it there just now. If not, what is there has to go. */
            if (!same_files(a, place, &b)) { const char *old = text(a, "%s.old", tmp); if (!rename(place, old)) remove_tree(a, old); ok = !rename(tmp, place) || clack_is_dir(place); }
        }
        if (clack_is_dir(tmp)) remove_tree(a, tmp);
        if (!ok) return complain("cannot write to the package store", place), false;
    }
    p->root = place;
    return true;
}

/* ---- Commands ---- */
/* The manifest with one dependency set, or taken out when `line` is NULL. Everything else stays as it was written. */
static bool edit_needs(Arena *a, const char *t, const char *alias, const char *line, StrBuf *out) {
    const char *s = t, *insert = NULL;
    bool in = false;
    while (*s) {
        const char *start = s, *at = clack_toml_space(s, false);
        if (*at == '[') { in = !strncmp(at, "[dependencies]", 14); s = at + strcspn(at, "\n"); s += *s == '\n'; if (in) insert = s; continue; }
        if (in && *at && *at != '\n') {
            size_t n = strcspn(at, "\t =\r\n");
            const char *v = clack_toml_space(at + n, false), *why;
            Need d;
            char *key = arena_strndup(a, at, n);
            if (*v == '=') { v = clack_toml_space(v + 1, false); if (!read_need(a, key, &v, &d, &why)) v = at; }
            s = v + strcspn(v, "\n"); s += *s == '\n';
            if (eq(key, alias)) {
                sb_push_len(out, t, (size_t)(start - t));
                if (line) sb_printf(out, "%s\n", line);
                sb_push_str(out, s);
                return true;
            }
            insert = s;
            continue;
        }
        s = at + strcspn(at, "\n"); s += *s == '\n';
    }
    if (!line) return false;
    if (insert) {
        sb_push_len(out, t, (size_t)(insert - t));
        if (out->len && out->data[out->len - 1] != '\n') sb_push_char(out, '\n');
        sb_printf(out, "%s\n", line);
        sb_push_str(out, insert);
    } else {
        sb_push_str(out, t);
        if (out->len && out->data[out->len - 1] != '\n') sb_push_char(out, '\n');
        sb_printf(out, "\n[dependencies]\n%s\n", line);
    }
    return true;
}

typedef struct Job {
    Arena *a;
    PackageOptions opt;
    const char *root, *manifest_path;
    char *manifest;
    int64_t begun;
} Job;
static bool open_job(Job *j) {
    size_t len;
    j->manifest_path = join(j->a, j->root, "clack.toml");
    char *data = clack_read_file_all(j->manifest_path, &len);
    if (!data) { complain("there is no project here (no clack.toml)", j->root); return false; }
    j->manifest = arena_strdup(j->a, data);
    free(data);
    return true;
}
/* Solves for the manifest as it would be, and writes the lock and then the manifest once that worked. */
static bool settle(Job *j, Solver *s, Folders *f, const char *manifest) {
    bool ok = folder_of(s, f, j->root, manifest) >= 0 && solve(s, f);
    if (ok && !eq(manifest, j->manifest)) {
        ok = !j->opt.locked || fail(s, "--locked forbids changing", j->manifest_path);
        if (ok && !clack_write_file_atomic(j->manifest_path, manifest, strlen(manifest))) ok = fail(s, "cannot write", j->manifest_path);
    }
    ok = ok && write_lock(s);
    finish(s);
    return ok;
}
static void report(const Job *j, const Solver *s) {
    int live = 0;
    for (int i = 0; i < s->pick_count; ++i) live += s->picks[i].live;
    printf("%d package%s, %d downloaded, %lld ms\n", live, live == 1 ? "" : "s", s->fetched, (long long)((clack_now_ns() - j->begun) / 1000000));
}

static int add_command(Job *j, int argc, char **argv, const char *path, const char *git, const char *rev) {
    Arena *a = j->a;
    Solver s;
    Folders f = {0};
    const char *manifest = j->manifest;
    solver(&s, a, j->root, &j->opt);
    if (!argc) return complain("expected a package to add, as in", "clack add args");
    if ((path || git) && argc != 1) return complain("--path and --git are for one package", argv[1]);
    if (!read_lock(&s)) return 1;
    for (int i = 0; i < argc; ++i) {
        char *name = arena_strdup(a, argv[i]), *at = strchr(name, '@');
        if (at) *at++ = 0;
        const char *bad = bad_name(name), *line;
        Version v;
        if (bad) return complain(bad, name);
        if (at && !version_of(a, at, &v)) return complain("a version is written like 1.4 or 1.4.2", at);
        if (path || git) line = text(a, "%s = { %s = \"%s\"%s }", name, path ? "path" : "git", path ? path : git, rev ? text(a, ", rev = \"%s\"", rev) : "");
        else {
            if (!at) {
                ask_names(&s);
                if (s.net) clack_net_run(s.net, arrived, &s);
                if (s.failed) return 1;
                const Known *k = known(&s, name);
                if (!k->listed) return no_such(&s, name), 1;
                if (k->newest.withdrawn) return complain("every version of this package was withdrawn", name);
                at = arena_strdup(a, k->newest.version);
            }
            line = text(a, "%s = \"%s\"", name, at);
        }
        StrBuf b = {0};
        edit_needs(a, manifest, name, line, &b);
        manifest = arena_strdup(a, b.data); sb_free(&b);
    }
    if (!settle(j, &s, &f, manifest)) return 1;
    for (int i = 0; i < argc; ++i) for (int k = 0; k < f.v[0].m.need_count; ++k) {
        const Need *d = &f.v[0].m.needs[k];
        if (strncmp(d->alias, argv[i], strcspn(argv[i], "@")) || d->alias[strcspn(argv[i], "@")]) continue;
        const Pick *p = d->path ? NULL : answer(&s, d);
        printf("Added %s %s\n", d->alias, p ? p->version : "(a folder)");
    }
    report(j, &s);
    return 0;
}
static int remove_command(Job *j, int argc, char **argv) {
    Solver s;
    Folders f = {0};
    const char *manifest = j->manifest;
    solver(&s, j->a, j->root, &j->opt);
    if (!argc) return complain("expected a package to remove", NULL);
    for (int i = 0; i < argc; ++i) {
        StrBuf b = {0};
        if (!edit_needs(j->a, manifest, argv[i], NULL, &b)) return complain("clack.toml has no dependency named", argv[i]);
        manifest = arena_strdup(j->a, b.data ? b.data : ""); sb_free(&b);
    }
    if (!read_lock(&s) || !settle(j, &s, &f, manifest)) return 1;
    for (int i = 0; i < argc; ++i) printf("Removed %s\n", argv[i]);
    report(j, &s);
    return 0;
}
static int install_command(Job *j) {
    Solver s;
    Folders f = {0};
    solver(&s, j->a, j->root, &j->opt);
    if (!read_lock(&s) || !settle(j, &s, &f, j->manifest)) return 1;
    report(j, &s);
    return 0;
}
static int update_command(Job *j, int argc, char **argv) {
    Solver s, old;
    Folders f = {0};
    solver(&s, j->a, j->root, &j->opt); solver(&old, j->a, j->root, &j->opt);
    bool had = clack_file_exists(join(j->a, j->root, LOCK_NAME)) && read_lock(&old);
    if (argc) {
        if (!had) return clack_file_exists(join(j->a, j->root, LOCK_NAME)) ? 1 : complain("there is no clack.lock yet; run", "clack install");
        for (int i = 0; i < argc; ++i) {
            bool found = false;
            for (int k = 0; k < old.pick_count; ++k) found |= eq(old.picks[k].name, argv[i]);
            if (!found) return complain("clack.lock has no package named", argv[i]);
        }
        for (int k = 0; k < old.pick_count; ++k) {
            bool renew = false;
            for (int i = 0; i < argc; ++i) renew |= eq(old.picks[k].name, argv[i]);
            if (!renew) pick(&s, old.picks[k]);
        }
    }
    if (!settle(j, &s, &f, j->manifest)) return 1;
    for (int i = 0; i < s.pick_count; ++i) {
        if (!s.picks[i].live) continue;
        int at = look(&old.by_line, s.picks[i].line);
        if (at < 0) printf("  %s %s (new)\n", s.picks[i].name, s.picks[i].version);
        else if (!eq(old.picks[at].sha, s.picks[i].sha)) printf("  %s %s -> %s\n", s.picks[i].name, old.picks[at].version, s.picks[i].version);
    }
    for (int k = 0; k < old.pick_count; ++k) {
        int at = look(&s.by_line, old.picks[k].line);
        if (at < 0 || !s.picks[at].live) printf("  %s %s (no longer needed)\n", old.picks[k].name, old.picks[k].version);
    }
    report(j, &s);
    return 0;
}

static void show_tree(Solver *s, const Need *needs, int n, StrBuf *lead, Table *seen) {
    if (n && lead->len > 800) { printf("%s...\n", lead->data); return; }
    for (int i = 0; i < n; ++i) {
        const Pick *p = needs[i].path ? NULL : answer(s, &needs[i]);
        size_t was = lead->len;
        bool last = i + 1 == n, before = p && look(seen, p->line) >= 0;
        printf("%s%s%s %s%s\n", lead->data ? lead->data : "", last ? "`-- " : "|-- ", needs[i].name, p ? p->version : needs[i].path ? text(s->a, "(%s)", needs[i].path) : "?",
               before && p->need_count ? " (shown above)" : "");
        if (!p || before) continue;
        put(seen, p->line, 1);
        sb_push_str(lead, last ? "    " : "|   ");
        show_tree(s, p->needs, p->need_count, lead, seen);
        lead->len = was; lead->data[was] = 0;
    }
}
static bool solved(Job *j, Solver *s, Folders *f) {
    solver(s, j->a, j->root, &j->opt);
    return read_lock(s) && settle(j, s, f, j->manifest);
}
static int tree_command(Job *j) {
    Solver s;
    Folders f = {0};
    if (!solved(j, &s, &f)) return 1;
    StrBuf lead = {0};
    for (int i = 0; i < f.n; ++i) {
        Table seen = {.a = j->a};
        printf("%s%s%s\n", f.v[i].m.name ? f.v[i].m.name : "this project", f.v[i].m.version ? " " : "", f.v[i].m.version ? f.v[i].m.version : "");
        show_tree(&s, f.v[i].m.needs, f.v[i].m.need_count, &lead, &seen);
    }
    sb_free(&lead);
    return 0;
}
static int outdated_command(Job *j) {
    Solver s;
    Folders f = {0};
    if (!solved(j, &s, &f)) return 1;
    ask_names(&s);
    if (s.net) clack_net_run(s.net, arrived, &s);
    if (s.failed) return 1;
    int n, old = 0;
    Pick **v = in_order(&s, &n);
    /* The names say what is newest of all. What is newest of the line that is in use is in the index. */
    for (int i = 0; i < n; ++i) {
        Known *k = known(&s, v[i]->name);
        if (!v[i]->git && k->listed && !k->newest.withdrawn && !eq(line_of(j->a, &k->newest.v), line_of(j->a, &v[i]->v))) ask_index(&s, k);
    }
    if (s.net) clack_net_run(s.net, arrived, &s);
    finish(&s);
    if (s.failed) return 1;
    for (int i = 0; i < n; ++i) {
        const Known *k = known(&s, v[i]->name);
        const Release *best = NULL;
        if (v[i]->git || !k->listed || k->newest.withdrawn) continue;
        bool same = eq(line_of(j->a, &k->newest.v), line_of(j->a, &v[i]->v));
        if (same) best = &k->newest;
        else for (int r = 0; r < k->release_count; ++r) {
            const Release *one = &k->releases[r];
            if (!one->withdrawn && eq(line_of(j->a, &one->v), line_of(j->a, &v[i]->v)) && will_do(&v[i]->v, &one->v) && (!best || compare(&one->v, &best->v) > 0)) best = one;
        }
        if (best && compare(&best->v, &v[i]->v) <= 0) best = NULL;
        bool major = !same && compare(&k->newest.v, &v[i]->v) > 0;
        if (!best && !major) continue;
        printf("%s %s", v[i]->name, v[i]->version);
        if (best) printf(", newest %s (clack update)", best->version);
        if (major) printf(", newest%s %s (another major version: change clack.toml)", best ? " of all" : "", k->newest.version);
        putchar('\n');
        ++old;
    }
    if (!old) puts("Everything is on its newest version");
    return 0;
}
static bool has_word(const char *in, const char *w) {
    size_t n = strlen(w);
    for (; *in; ++in) { size_t i = 0; while (i < n && in[i] && tolower((unsigned char)in[i]) == tolower((unsigned char)w[i])) ++i; if (i == n) return true; }
    return false;
}
static int search_command(Job *j, int argc, char **argv) {
    Solver s;
    solver(&s, j->a, ".", &j->opt);
    ask_names(&s);
    if (s.net) clack_net_run(s.net, arrived, &s);
    finish(&s);
    if (s.failed) return 1;
    int shown_count = 0;
    for (int i = 0; i < s.known_count; ++i) {
        const Known *k = &s.known[i];
        bool all = k->listed && !k->newest.withdrawn;
        for (int w = 0; w < argc && all; ++w) all = has_word(k->name, argv[w]) || has_word(k->about, argv[w]);
        if (all) { printf("%s %s  %s\n", k->name, k->newest.version, k->about); ++shown_count; }
    }
    if (!shown_count) puts("No package matches");
    return !shown_count;
}
static int vendor_command(Job *j) {
    Solver s;
    Folders f = {0};
    if (!solved(j, &s, &f)) return 1;
    const char *dir = join(j->a, j->root, "vendor");
    int n;
    Pick **v = in_order(&s, &n);
    if (!clack_mkdir_p(dir)) return complain("cannot create", dir);
    char **held = zeroed(j->a, sizeof(*held) * (size_t)(n + 1));
    size_t *len = zeroed(j->a, sizeof(*len) * (size_t)(n + 1));
    bool all = hold(&s, v, n, held, len);
    finish(&s);
    if (!all) return 1;
    for (int i = 0; i < n; ++i) {
        const char *to = join(j->a, dir, bundle_name(j->a, v[i]->name, v[i]->version));
        if (!clack_write_file_atomic(to, held[i], len[i])) return complain("cannot write", to);
    }
    printf("%d package%s in %s; builds use these and need no network\n", n, n == 1 ? "" : "s", dir);
    return 0;
}

/* ---- Publishing: a registry is a folder of plain files ---- */
static int by_release(const void *x, const void *y) { return compare(&((const Release *)y)->v, &((const Release *)x)->v); }
static int by_known(const void *x, const void *y) { return strcmp((*(const Known *const *)x)->name, (*(const Known *const *)y)->name); }
/* Writes the index of one package and then the list of names, in the order that never shows a reader something missing. */
static void write_release(Arena *a, StrBuf *b, const Release *r, const char *hash) {
    sb_printf(b, "%s%s %s %lld%s%s", r->version, r->withdrawn ? "!" : "", r->sha, r->size, hash ? " " : "", hash ? hash : "");
    write_needs(a, b, r->needs, r->need_count);
}
static bool write_registry(Solver *s, Known *k, const char *about) {
    Arena *a = s->a;
    StrBuf b = {0};
    qsort(k->releases, (size_t)k->release_count, sizeof(*k->releases), by_release);
    /* The newest is one that was not withdrawn, and one that is no preview, if there is any. */
    const Release *newest = NULL;
    sb_push_str(&b, "clack-index 1\n");
    for (int i = 0; i < k->release_count; ++i) {
        const Release *r = &k->releases[i];
        if (!newest || (newest->withdrawn && !r->withdrawn) || (newest->withdrawn == r->withdrawn && *newest->v.pre && !*r->v.pre)) newest = r;
        write_release(a, &b, r, NULL);
        sb_push_char(&b, '\n');
    }
    sb_printf(&b, ". %d\n", k->release_count);
    k->newest = *newest; k->listed = true;
    short_hash(b.data, b.len, k->hash);
    if (about) k->about = about;
    bool ok = clack_mkdir_p(join(a, s->registry, "index")) && clack_write_file_atomic(join(a, s->registry, text(a, "index/%s", k->name)), b.data, b.len);
    b.len = 0;
    const Known **v = arena_alloc(a, sizeof(*v) * (size_t)s->known_count);
    int n = 0;
    for (int i = 0; i < s->known_count; ++i) if (s->known[i].listed) v[n++] = &s->known[i];
    qsort(v, (size_t)n, sizeof(*v), by_known);
    sb_push_str(&b, "clack-registry 1\n");
    for (int i = 0; i < n; ++i) {
        sb_printf(&b, "%s ", v[i]->name);
        write_release(a, &b, &v[i]->newest, v[i]->hash);
        sb_printf(&b, " : %s\n", v[i]->about);
    }
    sb_printf(&b, ". %d\n", n);
    ok = ok && clack_write_file_atomic(join(a, s->registry, "names"), b.data, b.len);
    sb_free(&b);
    return ok || fail(s, "cannot write to the registry", s->registry);
}
/* One at a time may change a registry; the lock is on the folder itself and leaves nothing behind. */
static bool lock_registry(const char *dir) {
#ifdef _WIN32
    char path[PATH_CAP];
    clack_path_join_buf(dir, ".publishing", path, sizeof(path));
    for (int i = 0; i < 600; ++i) {
        if (CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, NULL) != INVALID_HANDLE_VALUE) return true;
        Sleep(100);
    }
    return false;
#else
    int fd = open(dir, O_RDONLY | O_CLOEXEC);
    return fd >= 0 && !flock(fd, LOCK_EX);  /* until this process ends */
#endif
}
/* Whether a project can use the package as it would be published: a small one is made that has nothing else, and built. */
static bool can_be_used(Job *j, const Manifest *m, const Version *v, const StrBuf *bundle) {
    Arena *a = j->a;
    Solver s;
    char tmp[PATH_CAP], sha[65];
    solver(&s, a, j->root, &j->opt);
    if (clack_mkdir_p(s.store)) clack_sweep_private(s.store);
    if (!clack_private_dir(s.store, tmp, sizeof(tmp))) return complain("cannot write to the package store", s.store), false;
    StrBuf lock = {0};
    clack_sha256_hex_buf((const uint8_t *)bundle->data, bundle->len, sha);
    sb_printf(&lock, LOCK_HEAD "%s %s %s %zu", m->name, m->version, sha, bundle->len);
    write_needs(a, &lock, m->needs, m->need_count);
    sb_push_char(&lock, '\n');
    const struct { const char *path, *data; size_t len; } files[] = {
        {"clack.toml", text(a, "[package]\nname = \"check\"\nversion = \"0.0.1\"\n[dependencies]\n%s = \"%s\"\n", m->name, shown(a, v)), 0},
        {"src/main.clack", "fn main() { }\n", 0}, {LOCK_NAME, lock.data, lock.len}, {text(a, "vendor/%s", bundle_name(a, m->name, m->version)), bundle->data, bundle->len},
    };
    bool ok = clack_mkdir_p(join(a, tmp, "src")) && clack_mkdir_p(join(a, tmp, "vendor"));
    for (size_t i = 0; ok && i < sizeof(files) / sizeof(*files); ++i) ok = clack_write_file_atomic(join(a, tmp, files[i].path), files[i].data, files[i].len ? files[i].len : strlen(files[i].data));
    if (!ok) complain("cannot write to the package store", tmp);
    BuildRequest build = {.input_path = tmp, .output_path = join(a, tmp, "check"), .no_cache = true, .offline = j->opt.offline};
    ok = ok && !clack_cmd_build(&build, NULL, 0);
    sb_free(&lock);
    remove_tree(a, tmp);
    return ok;
}
static int publish_command(Job *j, const char *to, bool dry, const char *withdraw) {
    Arena *a = j->a;
    Solver s;
    Manifest m;
    StrBuf bundle = {0};
    solver(&s, a, j->root, &j->opt);
    if (to) s.registry = to;
    s.remote = !strncmp(s.registry, "http://", 7) || !strncmp(s.registry, "https://", 8);
    if (s.remote && !dry) return complain("a registry is a folder of plain files: give yours, or your copy of a shared one, with", "--to FOLDER");
    if (withdraw) {
        char *name = arena_strdup(a, withdraw), *at = strchr(name, '@');
        if (!at) return complain("say which version, as in", "--withdraw name@1.2.3");
        *at++ = 0;
        if (!clack_file_exists(join(a, s.registry, "names"))) return complain("there is no registry here (no file `names`)", s.registry);
        if (!lock_registry(s.registry)) return complain("cannot lock the registry", s.registry);
        ask_names(&s);
        ask_index(&s, known(&s, name));
        if (s.failed) return 1;
        Known *k = known(&s, name);
        for (int i = 0; i < k->release_count; ++i) if (eq(k->releases[i].version, at)) {
            if (dry) { printf("%s %s would be withdrawn (--dry-run)\n", name, at); return 0; }
            k->releases[i].withdrawn = true;
            if (!write_registry(&s, k, NULL)) return 1;
            printf("Withdrew %s %s: projects that are locked to it still build, no other will get it\n", name, at);
            return 0;
        }
        return complain("the registry has no such version", withdraw);
    }
    if (!open_job(j) || !read_manifest(a, j->manifest, j->manifest_path, &m)) return 1;
    Version v;
    const char *bad = m.name ? bad_name(m.name) : "clack.toml has no name";
    if (bad) return complain(bad, m.name);
    if (!m.version || !version_of(a, m.version, &v) || v.parts != 3) return complain("clack.toml needs a version like 1.2.3 or 1.2.3-rc.1", m.version);
    if (!m.about || !*m.about || strlen(m.about) > 120 || strpbrk(m.about, "\n\r")) return complain("clack.toml needs a line that says what the package is for", "description = \"...\" (120 characters at most)");
    if (m.entry && is_library(m.entry)) {
        if (!safe_path(m.entry) || !is_source(m.entry) || !clack_is_file(join(a, j->root, m.entry))) return complain("the entry of a package is a file in src/, written like", "entry = \"src/lib.clack\"");
    } else if (!library_entry(NULL, j->root, a)) return complain("a package is a library: it needs", "src/lib.clack");
    for (int i = 0; i < m.need_count; ++i) if (m.needs[i].path || m.needs[i].git) return complain("a published package needs packages of the registry only", m.needs[i].name);
    if (!make_bundle(a, j->root, false, &bundle)) return 1;
    Bundle b;
    if (!read_bundle(a, bundle.data, bundle.len, &b)) return complain("cannot make the package of", j->root);
    for (int i = 0; i < b.n; ++i) printf("  %8zu  %s\n", b.v[i].len, b.v[i].path);
    fflush(stdout);
    if (!can_be_used(j, &m, &v, &bundle)) return complain("a project that uses it does not compile; nothing was published", m.name);
    if (dry) { printf("%s %s, %zu bytes; nothing was published (--dry-run)\n", m.name, m.version, bundle.len); return 0; }
    if (!clack_mkdir_p(s.registry) || !lock_registry(s.registry)) return complain("cannot lock the registry", s.registry);
    if (!clack_file_exists(join(a, s.registry, "names"))) {
        if (clack_is_dir(join(a, s.registry, "index"))) return complain("this registry has lost its file `names`", s.registry);
        if (!clack_write_file_atomic(join(a, s.registry, "names"), "clack-registry 1\n. 0\n", 21)) return complain("cannot create the registry", s.registry);
    }
    ask_names(&s);
    if (s.failed) return 1;
    Known *k = known(&s, m.name);
    if (k->listed) { ask_index(&s, k); if (s.failed) return 1; k = known(&s, m.name); }
    else {                          /* it was stopped before it wrote the list of names */
        size_t len;
        char *index = read_local(&s, text(a, "index/%s", m.name), &len);
        if (index && !read_index(&s, k, arena_strndup(a, index, len))) return 1;
        free(index);
    }
    Release r = {.v = v, .version = m.version, .size = (long long)bundle.len, .needs = m.needs, .need_count = m.need_count};
    clack_sha256_hex_buf((const uint8_t *)bundle.data, bundle.len, r.sha);
    for (int i = 0; i < k->release_count; ++i) if (!compare(&k->releases[i].v, &v)) {
        if (!eq(k->releases[i].sha, r.sha)) return complain("this version is published with other content, and a version never changes; raise the version of", m.name);
        if ((!k->listed || !eq(k->got, k->hash)) && !write_registry(&s, k, m.about)) return 1;  /* the names were not written then */
        printf("%s %s is published already\n", m.name, m.version);
        return 0;
    }
    Release *all = arena_alloc(a, sizeof(*all) * (size_t)(k->release_count + 1));
    if (k->release_count) memcpy(all, k->releases, sizeof(*all) * (size_t)k->release_count);
    all[k->release_count] = r;
    k->releases = all; ++k->release_count;
    const char *file = join(a, s.registry, text(a, "bundles/%s", bundle_name(a, m.name, m.version)));
    if (!clack_mkdir_p(join(a, s.registry, "bundles")) || !clack_write_file_atomic(file, bundle.data, bundle.len)) return complain("cannot write", file);
    if (!write_registry(&s, k, m.about)) return 1;  /* what is there by now stays: the next publish goes on from it */
    printf("Published %s %s to %s\n", m.name, m.version, s.registry);
    sb_free(&bundle);
    return 0;
}

static const char *const commands[] = {"add", "remove", "update", "install", "publish", "tree", "outdated", "search", "vendor", NULL};
bool clack_is_package_command(const char *cmd) {
    for (int i = 0; commands[i]; ++i) if (eq(commands[i], cmd)) return true;
    return false;
}
int clack_cmd_package(const char *cmd, int argc, char **argv) {
    Arena arena;
    arena_init(&arena);
    Job j = {.a = &arena, .root = ".", .begun = clack_now_ns()};
    const char *path = NULL, *git = NULL, *rev = NULL, *to = NULL, *withdraw = NULL;
    bool dry = false;
    char **names = arena_alloc(&arena, sizeof(*names) * (size_t)(argc + 1));
    int n = 0, rc = -1;
    for (int i = 0; i < argc && rc < 0; ++i) {
        const char *flag = argv[i];
        if (*flag != '-') { names[n++] = argv[i]; continue; }
        struct { const char *flag, *only; const char **value; bool *set; } options[] = {
            {"--offline", NULL, NULL, &j.opt.offline}, {"--locked", NULL, NULL, &j.opt.locked}, {"--dry-run", "publish", NULL, &dry}, {"--project", NULL, &j.root, NULL},
            {"--path", "add", &path, NULL}, {"--git", "add", &git, NULL}, {"--rev", "add", &rev, NULL}, {"--to", "publish", &to, NULL}, {"--withdraw", "publish", &withdraw, NULL},
        };
        size_t k = 0;
        while (k < sizeof(options) / sizeof(*options) && !(eq(options[k].flag, flag) && (!options[k].only || eq(options[k].only, cmd)))) ++k;
        if (k == sizeof(options) / sizeof(*options)) { fprintf(stderr, "clack: clack %s has no option %s\n", cmd, flag); rc = 2; }
        else if (options[k].set) *options[k].set = true;
        else if (++i == argc) { fprintf(stderr, "clack: expected a value for %s\n", flag); rc = 2; }
        else *options[k].value = argv[i];
    }
    bool takes = eq(cmd, "add") || eq(cmd, "remove") || eq(cmd, "update") || eq(cmd, "search");
    if (rc < 0 && n && !takes) { fprintf(stderr, "clack: clack %s takes no names: %s\n", cmd, names[0]); rc = 2; }
    if (rc < 0 && rev && !git) { fputs("clack: --rev goes with --git\n", stderr); rc = 2; }
    if (rc < 0) {
        if (eq(cmd, "search")) rc = search_command(&j, n, names);
        else if (eq(cmd, "publish")) rc = publish_command(&j, to, dry, withdraw);
        else if (!open_job(&j)) rc = 1;
        else if (eq(cmd, "add")) rc = add_command(&j, n, names, path, git, rev);
        else if (eq(cmd, "remove")) rc = remove_command(&j, n, names);
        else if (eq(cmd, "update")) rc = update_command(&j, n, names);
        else if (eq(cmd, "install")) rc = install_command(&j);
        else if (eq(cmd, "tree")) rc = tree_command(&j);
        else if (eq(cmd, "outdated")) rc = outdated_command(&j);
        else rc = vendor_command(&j);
    }
    arena_free(&arena);
    return rc;
}
