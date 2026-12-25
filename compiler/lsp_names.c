/* What a name means and what type an expression has, in text that may be half typed.
 *
 * Where the compiler has said something about a place (LspFile.facts and .calls), that stands. The rest follows the same rules as sema.c as far
 * as an editor needs them: the module tree, `use`, scopes, the fields and methods of a type. What is not certain is said to be `unsure`, and
 * renaming stops there. */
#include "lsp.h"
#include <ctype.h>
#include "generic_library.h"
#include "lsp_library.h"
static const char *const std_text[] = {
#include "std_library.h"
    NULL
};
static const char *const methods_text[] = {
#include "methods_library.h"
    NULL
};
enum { DEEP = 40, STEPS = 200000 };

static const char *text_of(const Node *n) { return n->file->text; }
static size_t name_len(const Node *n) { return n->name_end - n->name; }
static bool same_name(const Node *n, const char *s, size_t len) { return name_len(n) == len && !memcmp(text_of(n) + n->name, s, len); }
static bool is_(const Node *n, const char *s) { return same_name(n, s, strlen(s)); }
LspFile *node_file(const Node *n) { return n->file; }
static void read_body(Node *n) { if (n->unread) lsp_read_body(n->file, n); }
static bool item_kind(NodeKind k) { return k >= N_FN && k <= N_MACRO; }
Node *node_fn(Node *n) { while (n && n->kind != N_FN) n = n->up; return n; }

/* ---- the library ---- */
static LspFile *library; static Node **library_impls, **library_heads; static int library_impl_count;   /* a head: the type it is for, NULL if that takes a closer look */
typedef struct LibName { const char *path; size_t len; Node *def; } LibName;     /* `std::path::Path` */
static LibName *library_names; static int library_name_count;
typedef struct Slot { const char *name; size_t len; Node *def; } Slot;
static Slot *library_items; static uint32_t library_mask;
static uint32_t hash_name(const char *s, size_t n) { uint32_t h = 2166136261u; while (n--) h = (h ^ (unsigned char)*s++) * 16777619u; return h ^ h >> 15; }
static Node *library_item(const char *s, size_t n) {
    library_files();
    for (uint32_t at = hash_name(s, n) & library_mask; library_items[at].def; at = (at + 1) & library_mask) if (library_items[at].len == n && !memcmp(library_items[at].name, s, n)) return library_items[at].def;
    return NULL;
}
static void add_library_name(const char *path, size_t len, Node *def) {
    if (!(library_name_count & (library_name_count - 1))) { library_names = realloc(library_names, sizeof(LibName) * (size_t)(library_name_count ? 2 * library_name_count : 1)); if (!library_names) abort(); }
    char *own = malloc(len + 1); if (!own) abort();
    memcpy(own, path, len); own[len] = 0; library_names[library_name_count++] = (LibName){own, len, def};
}
LspFile *library_files(void) {
    if (library) return library;
    library = calloc(1, sizeof(*library)); if (!library) abort();
    StrBuf b = {0}; const char *const *const parts[] = {lsp_library, clack_generic_library, methods_text, std_text};
    for (size_t p = 0; p < 4; ++p) for (int i = 0; parts[p][i]; ++i) sb_push_str(&b, parts[p][i]);
    /* The functions of Clack's own modules get a line each, `fn fs__write(..) -> ..`, with what the compiler's table says they give. */
    for (int i = 0; lsp_functions[i]; ++i) {
        const char *s = lsp_functions[i], *open = strchr(s, '('), *close = s + strlen(s); char path[128];
        int deep = 0; for (const char *c = open; *c; ++c) { deep += *c == '(' ? 1 : *c == ')' ? -1 : 0; if (!deep) { close = c + 1; break; } }
        snprintf(path, sizeof(path), "%.*s", (int)(open - s), s); const char *gives = clack_library_type(path);
        if (*close) sb_printf(&b, "///%s\n", close);
        sb_printf(&b, "//@fn %s\nfn ", path); for (const char *c = path; *c; ++c) sb_push_char(&b, *c == ':' ? '_' : *c);
        sb_push_len(&b, open, (size_t)(close - open)); if (gives && strcmp(gives, "()")) sb_printf(&b, " -> %s", gives);
        sb_push_str(&b, ";\n");
    }
    library->path = "clack/library.cl"; library->text = b.data; library->len = (uint32_t)b.len; library->library = true;
    lsp_read_file(library);
    int items = 0; for (Node *n = library->root->first; n; n = n->next) ++items;
    library_mask = 1024; while (library_mask < (uint32_t)items * 2) library_mask *= 2;
    library_items = calloc(library_mask--, sizeof(Slot)); library_impls = malloc(sizeof(Node *) * (size_t)(items + 1)); if (!library_items || !library_impls) abort();
    const char *mod = "std", *seen = library->text; size_t mod_len = 3;
    for (Node *n = library->root->first; n; n = n->next) {
        for (const char *at = seen, *to = library->text + n->start; at < to; ) {  /* the lines between: which module follows, and other names */
            const char *end = memchr(at, '\n', (size_t)(to - at)); if (!end) end = to;
            if (end - at > 7 && !memcmp(at, "//@mod ", 7)) { mod = at + 7; mod_len = (size_t)(end - mod); }
            else if (end - at > 8 && !memcmp(at, "//@name ", 8)) { const char *gap = memchr(at + 8, ' ', (size_t)(end - at - 8)); if (gap) { add_library_name(at + 8, (size_t)(gap - at - 8), NULL); library_names[library_name_count - 1].def = (Node *)(uintptr_t)gap; } }
            at = end + 1;
        }
        seen = library->text + n->end;
        if (n->kind == N_IMPL) { library_impls[library_impl_count++] = n; continue; }
        if (!name_len(n)) continue;
        const char *s = library->text + n->name; size_t len = name_len(n); const char *cut = NULL;
        uint32_t at = hash_name(s, len) & library_mask; while (library_items[at].def && !(library_items[at].len == len && !memcmp(library_items[at].name, s, len))) at = (at + 1) & library_mask;
        if (!library_items[at].def) library_items[at] = (Slot){s, len, n};
        if (n->kind == N_FN && n->start > 6 && len) { const char *line = library->text + n->start - 1; const char *from = line; while (from > library->text && from[-1] != '\n') --from;
            if (!strncmp(from, "//@fn ", 6)) { StrBuf full = {0}; sb_push_str(&full, "std::"); sb_push_len(&full, from + 6, (size_t)(line - from - 6)); add_library_name(full.data, full.len, n); sb_free(&full); continue; } }
        for (size_t i = 1; i + 2 < len; ++i) if (s[i] == '_' && s[i + 1] == '_') { cut = s + i + 2; break; }
        if (!n->pub || (len > 2 && !memcmp(s + len - 2, "__", 2))) continue;
        if (n->kind != N_FN && n->kind != N_CONST) cut = s;
        if (cut) { StrBuf full = {0}; sb_push_len(&full, mod, mod_len); sb_push_str(&full, "::"); sb_push_len(&full, cut, len - (size_t)(cut - s)); add_library_name(full.data, full.len, n); sb_free(&full); }
    }
    for (int i = 0; i < library_name_count; ++i) {  /* `//@name` said which type by its name */
        const char *gap = (const char *)(uintptr_t)library_names[i].def;
        if (gap > library->text && gap < library->text + library->len && *gap == ' ') { ++gap; library_names[i].def = library_item(gap, strcspn(gap, "\n")); }
    }
    static const char *const also[][2] = {{"std::collections::HashMap", "HashMap"}, {"std::option::Option", "Option"}, {"std::result::Result", "Result"}, {"std::vec::Vec", "Vec"}, {"std::string::String", "String"}, {"std::cmp::Ordering", "Ordering"}, {"std::boxed::Box", "Box"},
        {"std::fmt::Display", "Display"}, {"std::fmt::Debug", "Debug"}, {"std::fmt::Formatter", "Formatter"}, {"std::fmt::Error", "FmtError"}, {"std::error::Error", "Error"}, {"std::str::FromStr", "FromStr"}, {"std::iter::Iterator", "Iterator"}, {"std::iter::FromIterator", "FromIterator"}, {"std::iter::IntoIterator", "IntoIterator"}, {"std::iter::Peekable", "Peekable"},
        {"std::ops::Add", "Add"}, {"std::ops::Sub", "Sub"}, {"std::ops::Mul", "Mul"}, {"std::ops::Div", "Div"}, {"std::ops::Rem", "Rem"}, {"std::ops::Neg", "Neg"}, {"std::ops::Not", "Not"}, {"std::ops::Index", "Index"}, {"std::ops::IndexMut", "IndexMut"}, {"std::ops::Deref", "Deref"}, {"std::ops::DerefMut", "DerefMut"}, {"std::ops::AddAssign", "AddAssign"}, {"std::ops::Range", "Range"},
        {"std::convert::From", "From"}, {"std::convert::Into", "Into"}, {"std::convert::TryFrom", "TryFrom"}, {"std::convert::TryInto", "TryInto"}, {"std::convert::AsRef", "AsRef"}, {"std::default::Default", "Default"}, {"std::hash::Hash", "Hash"}, {"std::cmp::Ord", "Ord"}, {"std::cmp::PartialOrd", "PartialOrd"}, {"std::clone::Clone", "Clone"}, {"std::task::JoinHandle", "JoinHandle"}};
    for (size_t i = 0; i < sizeof(also) / sizeof(*also); ++i) { Node *d = library_item(also[i][1], strlen(also[i][1])); bool there = false; for (int k = 0; k < library_name_count && !there; ++k) there = !strcmp(library_names[k].path, also[i][0]); if (d && !there) add_library_name(also[i][0], strlen(also[i][0]), d); }
    return library;
}
/* The comment before an item, without its signs. */
bool library_doc(const Node *n, StrBuf *out) {
    const char *s = text_of(n) + n->doc, *end = text_of(n) + n->doc_end; size_t was = out->len;
    while (s < end) {
        const char *line = s, *to = memchr(s, '\n', (size_t)(end - s)); if (!to) to = end;
        s = to < end ? to + 1 : end;
        while (line < to && isspace((unsigned char)*line)) ++line;
        while (to > line && isspace((unsigned char)to[-1])) --to;
        if (to - line >= 3 && !memcmp(line, "///", 3)) line += 3; else if (to - line >= 2 && !memcmp(line, "//", 2)) line += 2;
        else if (to - line >= 3 && !memcmp(line, "/**", 3)) line += 3; else if (to - line >= 2 && !memcmp(line, "/*", 2)) line += 2; else if (line < to && *line == '*' && !(to - line > 1 && line[1] == '/')) ++line;
        if (to - line >= 2 && !memcmp(to - 2, "*/", 2)) to -= 2;
        if (line < to && *line == '@' && n->file->library) continue;
        if (line < to && *line == ' ') ++line;
        while (to > line && isspace((unsigned char)to[-1])) --to;
        if (out->len > was) sb_push_char(out, '\n');
        sb_push_len(out, line, (size_t)(to - line));
    }
    return out->len > was;
}

/* ---- modules ---- */
static char *dup_in(Arena *a, const char *s, size_t n) { return arena_strndup(a, s, n); }
static Mod *new_mod(World *w, const char *name, LspFile *f, Node *n, Mod *up) {
    Mod *m = arena_alloc(&w->mem, sizeof(*m)); *m = (Mod){name, f, n, up, NULL, NULL, false};
    if (up) { m->next = up->first; up->first = m; }
    return m;
}
typedef struct Loader { LspFile *(*load)(void *, World *, const char *); void *at; int deep, files; } Loader;
char *path_plain(char *path) {
    char *p = path, *out = p; const char *s = p;
    if (*s == '/') { ++s; ++out; }
    char *floor = out;
    while (*s) {
        size_t n = strcspn(s, "/");
        if (!n || (n == 1 && *s == '.')) {}
        else if (n == 2 && s[0] == '.' && s[1] == '.' && out > floor && !(out - floor >= 3 && !memcmp(out - 3, "../", 3))) { --out; while (out > floor && out[-1] != '/') --out; }
        else { memmove(out, s, n); out += n; if (s[n]) *out++ = '/'; }
        s += n; if (*s) ++s;
    }
    if (out > floor && out[-1] == '/') --out;
    *out = 0; return path;
}
static void sub_mods(World *w, Loader *l, Mod *m, Node *in, const char *dir, const char *base) {
    if (++l->deep < 40) for (Node *n = in->first; n; n = n->next) {
        if (n->kind != N_MOD || !name_len(n)) continue;
        char *name = dup_in(&w->mem, text_of(n) + n->name, name_len(n)), path[4096]; bool twice = false;
        for (Mod *k = m->first; k; k = k->next) twice |= !strcmp(k->name, name);
        if (twice) continue;
        if (n->star) { snprintf(path, sizeof(path), "%s/%s", dir, name); Mod *k = new_mod(w, name, n->file, n, m); sub_mods(w, l, k, n, dup_in(&w->mem, path, strlen(path)), base); continue; }
        static const char *const ends[] = {".clack", ".cl", ".rt", ".rs", "/mod.clack", "/mod.cl", "/mod.rs"};
        LspFile *f = NULL; char sub[4096];
        /* `#[path = "x.cl"]`: from the folder of the file that says it */
        const char *t = text_of(n) + n->start, *stop = text_of(n) + n->name, *stands = NULL; size_t stands_len = 0;
        for (const char *c = t; c + 8 < stop && !stands; ++c) if (!memcmp(c, "path", 4) && c > t && (c[-1] == '[' || c[-1] == ' ')) { const char *q = memchr(c, '"', (size_t)(stop - c)), *e = q ? memchr(q + 1, '"', (size_t)(stop - q - 1)) : NULL; if (e) { stands = q + 1; stands_len = (size_t)(e - q - 1); } }
        if (stands) { clack_dirname(n->file->path, sub, sizeof(sub)); if (snprintf(path, sizeof(path), "%s/%.*s", sub, (int)stands_len, stands) < (int)sizeof(path)) { f = l->load(l->at, w, path); if (f) { clack_dirname(path, sub, sizeof(sub)); } } }
        for (int pass = 0; pass < 2 && !f && !stands; ++pass) {
            const char *from = pass ? base : dir; if (pass && !strcmp(base, dir)) break;
            for (size_t i = 0; i < sizeof(ends) / sizeof(*ends) && !f; ++i) if (snprintf(path, sizeof(path), "%s/%s%s", from, name, ends[i]) < (int)sizeof(path)) f = l->load(l->at, w, path);
            snprintf(sub, sizeof(sub), "%s/%s", from, name);
        }
        Mod *k = new_mod(w, name, f, f ? f->root : NULL, m);
        if (f && ++l->files < 20000) sub_mods(w, l, k, f->root, dup_in(&w->mem, sub, strlen(sub)), base);
    }
    --l->deep;
}
void world_modules(World *w, LspFile *(*load)(void *, World *, const char *), void *at) {
    Loader l = {load, at, 0, 0}; char dir[4096];
    arena_free(&w->mem); arena_init(&w->mem); w->file_count = 0;
    LspFile *f = load(at, w, w->entry); clack_dirname(w->entry, dir, sizeof(dir));
    w->mods = new_mod(w, "", f, f ? f->root : NULL, NULL);
    if (f) sub_mods(w, &l, w->mods, f->root, dup_in(&w->mem, dir, strlen(dir)), dup_in(&w->mem, dir, strlen(dir)));
    Mod **end = &w->mods->next;  /* the packages stand beside the project's own root */
    for (int i = 0; i < w->package_count; ++i) {
        LspFile *p = load(at, w, w->packages[i].entry); clack_dirname(w->packages[i].entry, dir, sizeof(dir));
        Mod *m = new_mod(w, w->packages[i].alias, p, p ? p->root : NULL, NULL); m->package = true; *end = m; end = &m->next;
        if (p) sub_mods(w, &l, m, p->root, dup_in(&w->mem, dir, strlen(dir)), dup_in(&w->mem, dir, strlen(dir)));
    }
    static uint32_t stamps; w->stale = false; w->stamp = ++stamps;
}
static Mod *mod_with(Mod *m, const Node *root) {
    if (m->node == root) return m;
    for (Mod *k = m->first; k; k = k->next) { Mod *f = mod_with(k, root); if (f) return f; }
    return NULL;
}
Mod *world_mod_of(World *w, const Node *n) {
    while (n && n->kind != N_FILE && !(n->kind == N_MOD && n->star)) n = n->up;
    if (!n) return NULL;
    if (n->kind == N_MOD) { Mod *m = NULL; for (Mod *r = w->mods; r && !m; r = r->next) m = mod_with(r, n); return m; }
    for (Mod *r = w->mods; r; r = r->next) { Mod *m = mod_with(r, n); if (m) return m; }
    return NULL;
}
static Mod *mod_root(Mod *m) { while (m && m->up) m = m->up; return m; }
static Mod *mod_child(Mod *m, const char *s, size_t n) { for (Mod *k = m ? m->first : NULL; k; k = k->next) if (strlen(k->name) == n && !memcmp(k->name, s, n)) return k; return NULL; }

/* ---- names ---- */
typedef enum { IN_VALUE = 1, IN_TYPE = 2, IN_ANY = 3 } Space;
static Meaning means(Node *n) { return (Meaning){.def = n}; }
static bool nothing(Meaning m) { return !m.def && !m.mod && !m.builtin; }
static bool fits(const Node *n, Space s) {
    switch (n->kind) {
    case N_FN: case N_CONST: case N_STATIC: return s & IN_VALUE;
    case N_STRUCT: return true;
    case N_ENUM: case N_TRAIT: case N_ALIAS: return s & IN_TYPE;
    case N_MACRO: return true;
    default: return false;
    }
}
static Meaning in_mod(Names *s, Mod *m, const char *name, size_t len, Space sp, int hops, bool own);
static Meaning by_path(Names *s, Mod *from, Node *path, int count, Space sp, int hops);
static bool tired(Names *s) { return ++s->steps > STEPS || s->deep > DEEP; }

/* The full names, and the modules in them: `std`, `std::path`, `std::path::Path`. */
typedef struct FullName { const char *path; size_t len; Node *def; } FullName;
static FullName *full_names; static uint32_t full_mask;
static FullName *full_slot(const char *path, size_t len) { uint32_t at = hash_name(path, len) & full_mask; while (full_names[at].path && !(full_names[at].len == len && !memcmp(full_names[at].path, path, len))) at = (at + 1) & full_mask; return &full_names[at]; }
static void index_full_names(void) {
    full_mask = 1024; while (full_mask < (uint32_t)library_name_count * 4) full_mask *= 2;
    full_names = calloc(full_mask--, sizeof(FullName)); if (!full_names) abort();
    for (int i = 0; i < library_name_count; ++i) {
        const char *p = library_names[i].path; if (!library_names[i].def) continue;
        for (const char *c = strstr(p, "::"); ; c = strstr(c + 2, "::")) { size_t n = c ? (size_t)(c - p) : library_names[i].len; FullName *x = full_slot(p, n); if (!x->path) *x = (FullName){p, n, NULL}; if (!c) { if (!x->def) x->def = library_names[i].def; break; } }
    }
}
static Meaning library_path(const char *path, size_t len) {
    library_files(); if (!full_names) index_full_names();
    char room[256]; if (len > 6 && !memcmp(path, "core::", 6)) { int n = snprintf(room, sizeof(room), "std::%.*s", (int)(len - 6), path + 6); if (n >= (int)sizeof(room)) return (Meaning){0}; path = room; len = (size_t)n; }
    const FullName *x = full_slot(path, len); if (x->def) return means(x->def);
    return x->path ? (Meaning){.builtin = x->path} : (Meaning){0};
}
static bool builtin_type(const char *s, size_t n) {
    static const char *const all[] = {"i8", "i16", "i32", "i64", "i128", "isize", "u8", "u16", "u32", "u64", "u128", "usize", "f32", "f64", "bool", "char", "str", NULL};
    for (int i = 0; all[i]; ++i) if (strlen(all[i]) == n && !memcmp(all[i], s, n)) return true;
    return false;
}
/* What needs no `use`. */
static Meaning prelude(const char *s, size_t n, Space sp) {
    static const char *const all[] = {"String", "Vec", "Option", "Result", "Map", "Json", "Box", "Range", "Clone", "Copy", "Default", "Drop", "PartialEq", "Eq", "PartialOrd", "Ord", "Iterator", "IntoIterator", "DoubleEndedIterator", "FromIterator", "From", "Into", "TryFrom", "TryInto", "AsRef", "Send", "Sync", "Sized", "Hash", "Debug", "Display", "FromStr", "Ordering", "HashMap", "ToString", "Error", "JoinHandle", NULL};
    if ((sp & IN_TYPE) && builtin_type(s, n)) { static char kept[24][8]; for (int i = 0; i < 24; ++i) { if (!*kept[i]) { memcpy(kept[i], s, n); kept[i][n] = 0; } if (strlen(kept[i]) == n && !memcmp(kept[i], s, n)) return (Meaning){.builtin = kept[i]}; } }
    if (n == 4 && !memcmp(s, "Some", 4)) return means(library_item("Option", 6)->first->next->next ? library_item("Option", 6)->last : NULL);
    if (n == 4 && !memcmp(s, "None", 4)) { for (Node *v = library_item("Option", 6)->first; v; v = v->next) if (v->kind == N_VARIANT && is_(v, "None")) return means(v); }
    if ((n == 2 && !memcmp(s, "Ok", 2)) || (n == 3 && !memcmp(s, "Err", 3))) for (Node *v = library_item("Result", 6)->first; v; v = v->next) if (v->kind == N_VARIANT && same_name(v, s, n)) return means(v);
    for (int i = 0; all[i]; ++i) if (strlen(all[i]) == n && !memcmp(all[i], s, n)) { Node *d = library_item(s, n); if (d && fits(d, sp)) return means(d); }
    /* `fs::write` without a `use`: the modules of Clack's own library */
    if (sp & IN_TYPE) { char room[128]; int k = snprintf(room, sizeof(room), "std::%.*s", (int)n, s); if (k < (int)sizeof(room)) { Meaning m = library_path(room, (size_t)k); if (m.builtin) return m; } if (n == 3 && !memcmp(s, "std", 3)) return (Meaning){.builtin = "std"}; if (n == 4 && !memcmp(s, "core", 4)) return (Meaning){.builtin = "std"}; }
    return (Meaning){0};
}

static Node *impl_owner(Names *s, Node *impl, Meaning *m);
static Node *variant_named(Node *en, const char *s, size_t n) { for (Node *v = en->first; v; v = v->next) if (v->kind == N_VARIANT && same_name(v, s, n)) return v; return NULL; }
/* What was found for a name in a file or a module, while a question is answered. `what`: a Space, or one of these. */
enum { USES = 4, MACROS = 8 };
typedef struct { uint32_t when; int what; const Node *in; const char *name; size_t len; Meaning is; } Known;
static struct { bool on; uint32_t now; Known at[8192]; } kept;
void names_keep(bool on) { kept.on = on; if (on && !++kept.now) { memset(kept.at, 0, sizeof(kept.at)); kept.now = 1; } }
static Known *known(const Node *in, const char *s, size_t n, int what, bool *found) {
    *found = false; if (!kept.on || !in || (in->kind != N_FILE && in->kind != N_MOD)) return NULL;
    uint64_t h = (uint64_t)(uintptr_t)in * 31 + (uint64_t)what; for (size_t i = 0; i < n; ++i) h = (h ^ (unsigned char)s[i]) * 1099511628211u;
    Known *k = &kept.at[(h ^ h >> 29) % 8192];
    if (k->when == kept.now && k->what == what && k->in == in && k->len == n && !memcmp(k->name, s, n)) *found = true;
    else *k = (Known){0, what, in, s, n, {0}};
    return k;
}
static void keep(Known *k, const Node *in, const char *s, size_t n, int what, Meaning is) { if (k) *k = (Known){kept.now, what, in, s, n, is}; }
/* An item of a module or a block by its name. */
static Node *item_among(Node *in, const char *s, size_t n, Space sp);
static Node *item_in(Node *in, const char *s, size_t n, Space sp) {
    bool found; Known *k = known(in, s, n, sp, &found); if (found) return k->is.def;
    Node *is = item_among(in, s, n, sp); keep(k, in, s, n, sp, (Meaning){.def = is}); return is;
}
static Node *item_among(Node *in, const char *s, size_t n, Space sp) {
    Node *second = NULL;
    for (Node *k = in ? in->first : NULL; k; k = k->next) {
        if (k->kind == N_EXTERN) { Node *f = item_in(k, s, n, sp); if (f) return f; }
        if (!item_kind(k->kind) || k->kind == N_USE || k->kind == N_MOD || k->kind == N_IMPL || !same_name(k, s, n) || !fits(k, sp) || k->kind == N_MACRO) continue;
        if (sp == IN_ANY || k->kind != N_STRUCT || sp == IN_TYPE) return k;
        second = k;  /* a struct where a value is wanted: a function of that name goes first */
    }
    return second;
}
static Meaning among_uses(Names *s, Mod *m, Node *in, const char *name, size_t len, Space sp, int hops);
static Meaning by_uses(Names *s, Mod *m, Node *in, const char *name, size_t len, Space sp, int hops) {
    bool found = false; Known *k = hops ? NULL : known(in, name, len, sp | USES, &found); if (found) return k->is;
    Meaning is = among_uses(s, m, in, name, len, sp, hops); if (s->steps <= STEPS && s->deep <= DEEP) keep(k, in, name, len, sp | USES, is);
    return is;
}
static Meaning among_uses(Names *s, Mod *m, Node *in, const char *name, size_t len, Space sp, int hops) {
    if (hops > 12 || tired(s)) return (Meaning){0};
    for (int star = 0; star < 2; ++star) for (Node *u = in ? in->first : NULL; u; u = u->next) {
        if (u->kind != N_USE) continue;
        for (Node *l = u->first; l; l = l->next) {
            if (l->kind != N_USE || l->star != (star == 1) || !l->on) continue;
            int segs = 0; for (Node *g = l->on->first; g; g = g->next) segs += name_len(g) > 0;
            if (!star) {
                if (!same_name(l, name, len)) continue;
                if (l->self) --segs;
                Meaning f = by_path(s, m, l->on, segs, sp, hops + 1);
                if (!nothing(f)) return f;
            } else {
                Meaning at = {0};  /* what it names is the same for every name that is looked for */
                if (l->gate) continue;
                if (l->doc == s->w->stamp && s->w->stamp) { at.def = l->value; at.mod = (Mod *)(void *)l->body; at.builtin = at.def || at.mod ? NULL : l->by_ref ? "std" : NULL; }
                else { l->gate = true; at = by_path(s, m, l->on, segs, IN_TYPE, hops + 1); l->gate = false; if (s->steps <= STEPS && s->deep <= DEEP && !hops) { l->value = at.def; l->body = (Node *)(void *)at.mod; l->by_ref = at.builtin != NULL; l->doc = l->doc_end = s->w->stamp; } }
                if (at.mod && at.mod != m) { Meaning f = in_mod(s, at.mod, name, len, sp, hops + 1, false); if (!nothing(f)) return f; }
                else if (at.def && at.def->kind == N_ENUM) { Node *v = variant_named(at.def, name, len); if (v) return means(v); }
                else if (at.builtin) { StrBuf p = {0}; for (Node *g = l->on->first; g; g = g->next) if (name_len(g)) { if (p.len) sb_push_str(&p, "::"); sb_push_len(&p, text_of(g) + g->name, name_len(g)); } sb_push_str(&p, "::"); sb_push_len(&p, name, len); Meaning f = library_path(p.data, p.len); sb_free(&p); if (f.def) return f; }
            }
        }
    }
    return (Meaning){0};
}
static Meaning in_mod(Names *s, Mod *m, const char *name, size_t len, Space sp, int hops, bool own) {
    if (!m || !m->node || tired(s)) return (Meaning){0};
    Node *n = item_in(m->node, name, len, sp); if (n) return means(n);
    if (sp & IN_TYPE) { Mod *k = mod_child(m, name, len); if (k) return (Meaning){.mod = k}; }
    (void)own; return by_uses(s, m, m->node, name, len, sp, hops);
}
/* What follows a `::`. */
static Meaning under(Names *s, Meaning m, const char *name, size_t len, Space sp, int hops);
static Meaning first_name(Names *s, Mod *from, const char *name, size_t len, Space sp, int hops) {
    if (len == 5 && !memcmp(name, "crate", 5)) return (Meaning){.mod = mod_root(from)};
    if (len == 4 && !memcmp(name, "self", 4)) return (Meaning){.mod = from};
    if (len == 5 && !memcmp(name, "super", 5)) return (Meaning){.mod = from ? from->up : NULL};
    Meaning m = in_mod(s, from, name, len, sp, hops, true); if (!nothing(m)) return m;
    if (sp & IN_TYPE) for (Mod *p = s->w->mods ? s->w->mods->next : NULL; p; p = p->next) if (strlen(p->name) == len && !memcmp(p->name, name, len)) return (Meaning){.mod = p};
    return (Meaning){0};
}
/* The only item of the project with this name: the compiler takes it without a `use`. */
static int count_named(Names *s, Mod *m, const char *name, size_t len, Space sp, Node **found) {
    int n = 0; Node *d = m->node ? item_in(m->node, name, len, sp) : NULL; if (tired(s)) return 0;
    if (d) { *found = d; ++n; }
    for (Mod *k = m->first; k; k = k->next) n += count_named(s, k, name, len, sp, found);
    return n;
}
static Meaning anywhere(Names *s, Mod *from, const char *name, size_t len, Space sp) {
    Node *d = NULL; Mod *root = mod_root(from); if (!root) return (Meaning){0};
    int n = count_named(s, root, name, len, sp, &d);
    if (n == 1) return means(d);
    return (Meaning){0};
}
static Meaning by_path(Names *s, Mod *from, Node *path, int count, Space sp, int hops) {
    Meaning m = {0}; int i = 0;
    if (tired(s)) return m;
    for (Node *g = path->first; g && i < count; g = g->next) {
        if (!name_len(g)) continue;
        const char *name = text_of(g) + g->name; size_t len = name_len(g); bool last = i + 1 == count;
        if (!i) {
            m = first_name(s, from, name, len, last ? sp : IN_TYPE, hops);
            if (nothing(m) && from) m = first_name(s, mod_root(from), name, len, last ? sp : IN_TYPE, hops);
            if (nothing(m)) m = prelude(name, len, last ? sp : IN_TYPE);
        } else m = under(s, m, name, len, last ? sp : IN_TYPE, hops);
        ++i; if (nothing(m)) return m;
    }
    return m;
}

/* ---- types ---- */
static Type *type_new(Names *s, TypeKind_ k) { Type *t = arena_alloc(s->a, sizeof(*t)); t->kind = k; return t; }
static Type *type_named(Names *s, const char *name, Node *def, int count) { Type *t = type_new(s, TK_NAMED); t->name = name; t->def = def; t->count = count; if (count) t->args = arena_alloc(s->a, sizeof(Type *) * (size_t)count); return t; }
static Type *type_lib(Names *s, const char *name, Type *one, Type *two) { Type *t = type_named(s, name, library_item(name, strlen(name)), two ? 2 : one ? 1 : 0); if (one) t->args[0] = one; if (two) t->args[1] = two; return t; }
static Type *type_ref(Names *s, Type *of, bool mut) { if (!of) return NULL; Type *t = type_new(s, TK_REF); t->ret = of; t->is_mut = mut; return t; }
static Type *type_list(Names *s, Type *of) { Type *t = type_new(s, TK_LIST); t->ret = of; return t; }
static Type *type_plain(Names *s, const char *name) { Type *t = type_new(s, name[0] == 'b' || name[0] == 'c' || name[0] == 's' ? TK_NAMED : TK_NUMBER); t->name = name; return t; }
static Type *type_unit(Names *s) { return type_new(s, TK_TUPLE); }
static Type *strip(Type *t) { while (t && t->kind == TK_REF) t = t->ret; return t; }
static bool type_is(const Type *t, const char *name) { return t && t->kind == TK_NAMED && t->name && !strcmp(t->name, name); }
static bool is_listed(const Type *t) { return t && (t->kind == TK_LIST || type_is(t, "Vec")); }
static Type *element(Type *t) { t = strip(t); return !t ? NULL : t->kind == TK_LIST ? t->ret : type_is(t, "Vec") && t->count ? t->args[0] : NULL; }
/* What the parameters of an item stand for. */
typedef struct Sub { Node *of[24]; Type *is[24]; int n; Type *self; Node *trait; Type *item; } Sub;
static Type *sub_get(const Sub *b, const Node *g) { for (int i = 0; b && i < b->n; ++i) if (b->of[i] == g) return b->is[i]; return NULL; }
static void sub_put(Sub *b, Node *g, Type *t) { if (!t) return; for (int i = 0; i < b->n; ++i) if (b->of[i] == g) { if (!b->is[i]) b->is[i] = t; return; } if (b->n < 24) { b->of[b->n] = g; b->is[b->n++] = t; } }
static Type *type_from(Names *s, Node *n, const Sub *b);
static Type *self_type(Names *s, Node *at);
static Meaning resolve_in(Names *s, Node *path, int segment, Space sp);

static Type *apply(Names *s, Type *t, const Sub *b) {
    if (!t || !b || ++s->deep > DEEP) { if (t && b) --s->deep; return t; }
    Type *r = t;
    if (t->kind == TK_PARAM) { Type *is = t->def ? sub_get(b, t->def) : b->self; if (is && is != t) r = is; }
    else if (t->ret || t->count) { r = type_new(s, t->kind); *r = *t; r->ret = apply(s, t->ret, b); if (t->count) { r->args = arena_alloc(s->a, sizeof(Type *) * (size_t)t->count); for (int i = 0; i < t->count; ++i) r->args[i] = apply(s, t->args[i], b); } }
    --s->deep; return r;
}
static Type *type_from(Names *s, Node *n, const Sub *b) {
    if (!n || tired(s)) return NULL;
    Type *t = NULL; ++s->deep;
    switch (n->kind) {
    case N_REF: t = type_ref(s, type_from(s, n->type, b), n->is_mut); break;
    case N_SLICE: case N_ARRAY: t = type_list(s, type_from(s, n->type, b)); break;
    case N_TUPLE: { t = type_new(s, TK_TUPLE); for (Node *k = n->first; k; k = k->next) ++t->count; t->args = arena_alloc(s->a, sizeof(Type *) * (size_t)(t->count + 1)); int i = 0; for (Node *k = n->first; k; k = k->next) t->args[i++] = type_from(s, k, b); break; }
    case N_FNTYPE: { t = type_new(s, TK_FN); for (Node *k = n->first; k; k = k->next) t->count += k != n->type; t->args = arena_alloc(s->a, sizeof(Type *) * (size_t)(t->count + 1)); int i = 0; for (Node *k = n->first; k; k = k->next) if (k != n->type) t->args[i++] = type_from(s, k, b); t->ret = n->type ? type_from(s, n->type, b) : type_unit(s); break; }
    case N_DYN: {
        Node *one = n->first, *seg = one && one->kind == N_PATH ? one->last : NULL;
        if (seg && seg->on && (is_(seg, "Fn") || is_(seg, "FnMut") || is_(seg, "FnOnce"))) { t = type_from(s, seg->on, b); if (t) { t->kind = TK_FN; t->ret = seg->type ? type_from(s, seg->type, b) : type_unit(s); } break; }
        t = type_new(s, TK_DYN); t->name = n->op == TOK_IMPL ? "impl" : "dyn"; if (seg) { Meaning m = resolve_in(s, one, -1, IN_TYPE); t->def = m.def; for (Node *k = seg->first; k; k = k->next) if (k->kind == N_BIND) { t->ret = type_from(s, k->type, b); } }
        break;
    }
    case N_PATH: {
        Node *seg = n->last; if (!seg || !name_len(seg)) break;
        if (seg->on && (is_(seg, "Fn") || is_(seg, "FnMut") || is_(seg, "FnOnce"))) { t = type_from(s, seg->on, b); if (t) { t->kind = TK_FN; t->ret = seg->type ? type_from(s, seg->type, b) : type_unit(s); } break; }
        if (n->first == seg && is_(seg, "Self")) { t = b && b->self ? b->self : self_type(s, n); break; }
        if (n->first != seg && b && b->item && is_(seg, "Item")) { t = b->item; break; }
        Meaning m = resolve_in(s, n, -1, IN_TYPE);
        if (m.builtin && !m.def) { if (!strncmp(m.builtin, "std", 3)) break; t = type_plain(s, m.builtin); break; }
        if (!m.def) break;
        if (m.def->kind == N_GENERIC) { t = sub_get(b, m.def); if (!t) { t = type_new(s, TK_PARAM); t->def = m.def; t->name = arena_strndup(s->a, text_of(m.def) + m.def->name, name_len(m.def)); } break; }
        if (m.def->kind == N_ALIAS) {
            if (!m.def->type) break;
            Sub own = {0}; Node *g = m.def->first; for (Node *k = seg->first; k; k = k->next) { while (g && g->kind != N_GENERIC) g = g->next; if (!g) break; sub_put(&own, g, type_from(s, k, b)); g = g->next; }
            if (b) own.self = b->self;
            t = type_from(s, m.def->type, &own); break;
        }
        if (m.def->kind == N_STRUCT || m.def->kind == N_ENUM || m.def->kind == N_TRAIT) {
            int count = 0; for (Node *k = seg->first; k; k = k->next) count += k->kind != N_LIT && k->kind != N_BIND;
            t = type_named(s, arena_strndup(s->a, text_of(m.def) + m.def->name, name_len(m.def)), m.def, count); count = 0;
            for (Node *k = seg->first; k; k = k->next) if (k->kind != N_LIT && k->kind != N_BIND) t->args[count++] = type_from(s, k, b);
            if (m.def->kind == N_TRAIT) t->kind = TK_DYN;
        }
        break;
    }
    case N_HOLE: if (n->op == TOK_BANG) t = type_new(s, TK_NEVER); break;
    default: break;
    }
    --s->deep; return t;
}
/* What the compiler said: `HashMap<String, Point@0:44>`. The files are named by the server, which put their path in its place. */
typedef struct Spell { Names *s; const char *at; LspFile *f; int deep; } Spell;
static bool took(Spell *p, const char *s) { size_t n = strlen(s); while (*p->at == ' ') ++p->at; if (strncmp(p->at, s, n)) return false; p->at += n; return true; }
static Node *def_at(World *w, const char *path, size_t len, uint32_t at, const char *name, size_t n) {
    for (int i = 0; i < w->file_count; ++i) {
        LspFile *f = w->files[i]; if (strlen(f->path) != len || memcmp(f->path, path, len)) continue;
        Node *in = at <= f->len ? lsp_at(f, at) : NULL;
        for (; in; in = in->up) if (item_kind(in->kind) && same_name(in, name, n)) return in;
        for (Node *k = f->root->first; k; k = k->next) if (item_kind(k->kind) && same_name(k, name, n)) return k;  /* moved since */
    }
    return NULL;
}
static Type *spelled(Spell *p) {
    if (++p->deep > 30) return NULL;
    Type *t = NULL; Names *s = p->s;
    if (took(p, "&mut ")) t = type_ref(s, spelled(p), true);
    else if (took(p, "&")) t = type_ref(s, spelled(p), false);
    else if (took(p, "[")) { t = type_list(s, spelled(p)); int in = 1; while (*p->at && in) { in += *p->at == '[' ? 1 : *p->at == ']' ? -1 : 0; ++p->at; } }
    else if (took(p, "(")) { t = type_new(s, TK_TUPLE); t->args = arena_alloc(s->a, sizeof(Type *) * 16); while (*p->at && !took(p, ")")) { Type *one = spelled(p); if (t->count < 16) t->args[t->count++] = one; if (!took(p, ",") && *p->at != ')') return NULL; } }
    else if (took(p, "fn(")) { t = type_new(s, TK_FN); t->args = arena_alloc(s->a, sizeof(Type *) * 16); while (*p->at && !took(p, ")")) { Type *one = spelled(p); if (t->count < 16) t->args[t->count++] = one; if (!took(p, ",") && *p->at != ')') return NULL; } t->ret = took(p, "->") ? spelled(p) : type_unit(s); }
    else if (took(p, "dyn ") || took(p, "impl ")) { t = spelled(p); if (t) t->kind = TK_DYN; while (took(p, "+")) spelled(p); }
    else {
        while (*p->at == ' ') ++p->at;
        const char *n = p->at; size_t len = 0; while (isalnum((unsigned char)n[len]) || n[len] == '_' || (unsigned char)n[len] >= 128) ++len;
        if (!len) return NULL;
        p->at += len; Node *def = NULL;
        if (*p->at == '@') { const char *path = ++p->at; while (*p->at && *p->at != '\x01') ++p->at; size_t pl = (size_t)(p->at - path); uint32_t at = 0; if (*p->at) at = (uint32_t)strtoul(p->at + 1, (char **)(uintptr_t)&p->at, 10); def = def_at(s->w, path, pl, at, n, len); }
        char *name = arena_strndup(s->a, n, len);
        if (!def && builtin_type(n, len) && strcmp(name, "str")) t = type_plain(s, name);
        else { if (!def) def = library_item(n, len); t = type_named(s, name, def, 0); }
        if (took(p, "<")) { t->args = arena_alloc(s->a, sizeof(Type *) * 16); while (*p->at && !took(p, ">")) { const char *was = p->at; Type *one = spelled(p); if (took(p, "=")) { one = spelled(p); t->ret = one; } else if (t->count < 16) t->args[t->count++] = one; took(p, ","); if (p->at == was) return NULL; } }
        else if (took(p, "(")) { t->kind = TK_FN; t->args = arena_alloc(s->a, sizeof(Type *) * 16); while (*p->at && !took(p, ")")) { Type *one = spelled(p); if (t->count < 16) t->args[t->count++] = one; if (!took(p, ",") && *p->at != ')') return NULL; } t->ret = took(p, "->") ? spelled(p) : type_unit(s); }
    }
    --p->deep; return t;
}
Type *names_fact(Names *s, LspFile *f, const char *text) { Spell p = {s, text, f, 0}; return spelled(&p); }
char *names_plain(Arena *a, const char *t) {
    StrBuf b = {0};
    while (*t) { if (*t == '@') { while (*t && *t != '\x01') ++t; if (*t) ++t; while (isdigit((unsigned char)*t)) ++t; } else sb_push_char(&b, *t++); }
    char *r = arena_strndup(a, b.data ? b.data : "", b.len); sb_free(&b); return r;
}
void names_show(StrBuf *b, const Type *t) {
    if (!t || b->len > 4000) { sb_push_str(b, "_"); return; }
    switch (t->kind) {
    case TK_REF: sb_push_str(b, t->is_mut ? "&mut " : "&"); names_show(b, t->ret); return;
    case TK_LIST: sb_push_char(b, '['); names_show(b, t->ret); sb_push_char(b, ']'); return;
    case TK_TUPLE: case TK_FN: sb_push_str(b, t->kind == TK_FN ? "fn(" : "("); for (int i = 0; i < t->count; ++i) { if (i) sb_push_str(b, ", "); names_show(b, t->args[i]); } sb_push_str(b, t->kind == TK_TUPLE && t->count == 1 ? ",)" : ")"); if (t->kind == TK_FN && t->ret && !(t->ret->kind == TK_TUPLE && !t->ret->count)) { sb_push_str(b, " -> "); names_show(b, t->ret); } return;
    case TK_NEVER: sb_push_str(b, "!"); return;
    case TK_DYN: sb_push_str(b, t->name && !strcmp(t->name, "impl") ? "impl " : "dyn "); if (t->def) sb_push_len(b, text_of(t->def) + t->def->name, name_len(t->def)); else sb_push_str(b, t->name ? t->name : "_"); break;
    default: sb_push_str(b, t->name ? t->name : "_");
    }
    if (t->count) { sb_push_char(b, '<'); for (int i = 0; i < t->count; ++i) { if (i) sb_push_str(b, ", "); names_show(b, t->args[i]); } sb_push_char(b, '>'); }
}

/* ---- what the compiler said of a place ---- */
static const Fact *fact_at(const LspFile *f, uint32_t from, uint32_t to) {
    int lo = 0, hi = f->fact_count;
    while (lo < hi) { int mid = (lo + hi) / 2; const Fact *x = &f->facts[mid]; if (x->start < from || (x->start == from && x->end < to)) lo = mid + 1; else hi = mid; }
    return lo < f->fact_count && f->facts[lo].start == from && f->facts[lo].end == to ? &f->facts[lo] : NULL;
}
static Node *call_at(Names *s, const LspFile *f, uint32_t from, uint32_t to, const char *name, size_t len) {
    int lo = 0, hi = f->call_count; Node *only = NULL;
    while (lo < hi) { int mid = (lo + hi) / 2; const Call_ *x = &f->calls[mid]; if (x->start < from || (x->start == from && x->end < to)) lo = mid + 1; else hi = mid; }
    for (; lo < f->call_count && f->calls[lo].start == from && f->calls[lo].end == to; ++lo) {
        const Call_ *c = &f->calls[lo]; if (!strncmp(c->path, "clack/", 6)) continue;
        Node *d = def_at(s->w, c->path, strlen(c->path), c->at, name, len); if (!d || d->kind != N_FN) continue;
        if (only && only != d) return NULL;  /* one for each type of a generic function */
        only = d;
    }
    return only;
}

/* ---- the type of an expression ---- */
static Type *infer(Names *s, Node *n);
Type *names_type(Names *s, Node *n) {
    if (!n || tired(s)) return NULL;
    if (n->kind == N_PAREN) return names_type(s, n->on);
    const Fact *f = n->file->library ? NULL : fact_at(n->file, n->start, n->end);
    if (f) { Type *t = names_fact(s, n->file, f->type); if (t) return t; }
    ++s->deep; Type *t = infer(s, n); --s->deep; return t;
}
/* What a pattern's name is, going down from the type of the whole. */
static Type *through_pattern(Names *s, Node *p, Type *t, Node *want) {
    if (!p || tired(s)) return NULL;
    if (want->start < p->start || want->end > p->end) return NULL;
    if (p == want) return t;
    Type *in = strip(t); bool lent = t && t->kind == TK_REF, mut = lent && t->is_mut; int i = 0, count = 0; Type *r = NULL; ++s->deep;
#define PART(x) (lent && (x) && (x)->kind != TK_REF ? type_ref(s, (x), mut) : (x))
    switch (p->kind) {
    case N_NAME: r = through_pattern(s, p->on, t, want); break;
    case N_POR: for (Node *k = p->first; k && !r; k = k->next) r = through_pattern(s, k, t, want); break;
    case N_PREF: r = through_pattern(s, p->on, t && t->kind == TK_REF ? t->ret : t, want); break;
    case N_PTUPLE:
        if (p->star) { r = through_pattern(s, p->first, t, want); break; }
        for (Node *k = p->first; k; k = k->next) ++count;
        for (Node *k = p->first; k && !r; k = k->next, ++i) { if (k->kind == N_PLIT && k->op == TOK_DOTDOT && in) i = in->count - (count - i) ; r = through_pattern(s, k, in && in->kind == TK_TUPLE && i >= 0 && i < in->count ? PART(in->args[i]) : NULL, want); }
        break;
    case N_PSLICE: for (Node *k = p->first; k && !r; k = k->next) { Type *e = element(in); if (k->kind == N_NAME && k->on && k->on->op == TOK_DOTDOT) r = k == want ? type_ref(s, type_list(s, e), mut) : NULL; else r = through_pattern(s, k, PART(e), want); } break;
    case N_PCALL: case N_PSTRUCT: {
        Meaning m = resolve_in(s, p->on, -1, IN_VALUE); Node *d = m.def; if (!d) m = resolve_in(s, p->on, -1, IN_TYPE), d = m.def;
        if (!d) break;
        Node *owner = d->kind == N_VARIANT ? d->up : d; Sub b = {0}; int g = 0; b.self = in;
        for (Node *k = owner->first; k; k = k->next) if (k->kind == N_GENERIC && name_len(k)) { if (in && in->def == owner && g < in->count) sub_put(&b, k, in->args[g]); ++g; }
        for (Node *k = p->first; k && !r; k = k->next) {
            if (k == p->on) continue;
            Node *field = NULL; int at = 0;
            if (k->kind == N_PFIELD) { for (Node *q = d->first; q && !field; q = q->next) if (q->kind == N_FIELD && same_name(q, text_of(k) + k->name, name_len(k))) field = q; }
            else for (Node *q = d->first; q && !field; q = q->next) if (q->kind == N_FIELD && at++ == i) field = q;
            ++i; Type *is = field ? type_from(s, field->type, &b) : NULL;
            r = through_pattern(s, k->kind == N_PFIELD ? k->on : k, PART(is), want);
        }
        break;
    }
    default: break;
    }
#undef PART
    --s->deep; return r;
}
/* What a loop goes over gives one of these at a time. */
static Type *each_of(Names *s, Type *t) {
    Type *in = strip(t); bool lent = t && t->kind == TK_REF;
    if (!in) return NULL;
    if (in->kind == TK_DYN && in->ret) return in->ret;
    Type *e = element(in);
    if (e) return lent && e->kind != TK_REF ? type_ref(s, e, t->is_mut) : e;
    if ((type_is(in, "Map") || type_is(in, "HashMap") || type_is(in, "BTreeMap")) && in->count > 1) { Type *p = type_new(s, TK_TUPLE); p->count = 2; p->args = arena_alloc(s->a, 2 * sizeof(Type *)); p->args[0] = lent ? type_ref(s, in->args[0], false) : in->args[0]; p->args[1] = lent ? type_ref(s, in->args[1], t->is_mut) : in->args[1]; return p; }
    if (type_is(in, "Range") && in->count) return in->args[0];
    if ((type_is(in, "HashSet") || type_is(in, "BTreeSet") || type_is(in, "VecDeque")) && in->count) return lent ? type_ref(s, in->args[0], false) : in->args[0];
    return NULL;
}
static Node *member_named(Names *s, Type *of, const char *name, size_t len, bool call, Type **self, Node **impl);
static bool unify(Names *s, Node *want, Type *got, Sub *b, const Node *scope);
static Type *closure_param(Names *s, Node *closure, Node *param);
Type *names_type_of_def(Names *s, Node *d) {
    if (!d || tired(s)) return NULL;
    Type *t = NULL; ++s->deep;
    switch (d->kind) {
    case N_NAME: {
        const Fact *f = d->file->library ? NULL : fact_at(d->file, d->start, d->end);
        if (f && (t = names_fact(s, d->file, f->type))) break;
        Node *top = d; while (top->up && (top->up->kind == N_PTUPLE || top->up->kind == N_PCALL || top->up->kind == N_PSTRUCT || top->up->kind == N_PFIELD || top->up->kind == N_PSLICE || top->up->kind == N_POR || top->up->kind == N_PREF || top->up->kind == N_NAME)) top = top->up;
        Node *in = top->up; Type *whole = NULL; if (!in) break;
        if (in->kind == N_LET || in->kind == N_PARAM) whole = in->type && in->type->kind != N_HOLE ? type_from(s, in->type, NULL) : in->kind == N_LET ? names_type(s, in->value) : closure_param(s, in->up, in);
        else if (in->kind == N_ARM) whole = in->up->kind == N_MATCH ? names_type(s, in->up->on) : in->value ? names_type(s, in->value) : NULL;
        else if (in->kind == N_FOR) whole = each_of(s, names_type(s, in->value));
        else if (in->kind == N_INVOKE) whole = in->on && in->on->next ? names_type(s, in->on->next) : NULL;
        t = through_pattern(s, top, whole, d); break;
    }
    case N_PARAM: if (d->self) { t = d->type ? type_from(s, d->type, NULL) : self_type(s, d); if (!d->type && d->by_ref) t = type_ref(s, t, d->is_mut); } else if (d->type) t = type_from(s, d->type, NULL); break;
    case N_CONST: case N_STATIC: case N_FIELD: t = type_from(s, d->type, NULL); break;
    case N_STRUCT: case N_ENUM: { int n = 0; for (Node *k = d->first; k; k = k->next) n += k->kind == N_GENERIC && name_len(k); t = type_named(s, arena_strndup(s->a, text_of(d) + d->name, name_len(d)), d, n); n = 0; for (Node *k = d->first; k; k = k->next) if (k->kind == N_GENERIC && name_len(k)) { Type *g = type_new(s, TK_PARAM); g->def = k; g->name = arena_strndup(s->a, text_of(k) + k->name, name_len(k)); t->args[n++] = g; } break; }
    case N_VARIANT: t = names_type_of_def(s, d->up); break;
    case N_ALIAS: t = type_from(s, d->type, NULL); break;
    case N_FN: { t = type_new(s, TK_FN); for (Node *k = d->first; k; k = k->next) t->count += k->kind == N_PARAM; t->args = arena_alloc(s->a, sizeof(Type *) * (size_t)(t->count + 1)); int i = 0; for (Node *k = d->first; k; k = k->next) if (k->kind == N_PARAM) t->args[i++] = k->self ? names_type_of_def(s, k) : type_from(s, k->type, NULL); t->ret = d->type ? type_from(s, d->type, NULL) : type_unit(s); break; }
    default: break;
    }
    --s->deep; return t;
}
static Type *self_type(Names *s, Node *at) {
    Node *in = at; while (in && in->kind != N_IMPL && in->kind != N_TRAIT) in = in->up;
    if (!in) return NULL;
    if (in->kind == N_IMPL) return type_from(s, in->type, NULL);
    Type *t = type_new(s, TK_PARAM); t->name = "Self"; t->ret = NULL; t->def = NULL; t->args = NULL; Type *d = type_new(s, TK_DYN); *d = *t; d->kind = TK_DYN; d->def = in; return d;
}
/* The parameters of the function or the case that is called, from what it is given. */
static Type *called(Names *s, Node *call, Node *f, Type *self, Node *impl) {
    Sub b = {0}; b.self = self; Node *arg = call->first; while (arg && (arg == call->on || (call->kind == N_METHOD && arg->star && arg != call->on && arg->kind >= N_PATH && arg->kind <= N_HOLE))) arg = arg->next;
    if (impl && self) unify(s, impl->type, self, &b, impl);
    if (f->kind == N_VARIANT || f->kind == N_STRUCT) {
        Node *owner = f->kind == N_VARIANT ? f->up : f;
        for (Node *k = f->first; k; k = k->next) if (k->kind == N_FIELD && arg) { unify(s, k->type, names_type(s, arg), &b, owner); arg = arg->next; }
        return apply(s, names_type_of_def(s, owner), &b);
    }
    if (self && element(self)) b.item = NULL;
    if (self && !b.item) { Type *e = each_of(s, self); b.item = e; }
    Node *g = f->first; for (Node *k = call->kind == N_METHOD ? call->first : call->on && call->on->last ? call->on->last->first : NULL; k; k = k->next) { if (call->kind == N_METHOD && (k == call->on || !k->star)) continue; while (g && !(g->kind == N_GENERIC && name_len(g))) g = g->next; if (!g) break; if (k->kind != N_HOLE) sub_put(&b, g, type_from(s, k, NULL)); g = g->next; }
    for (Node *k = f->first; k; k = k->next) {
        if (k->kind != N_PARAM) continue;
        if (k->self) { if (call->kind == N_CALL && arg) arg = arg->next; continue; }
        if (!arg) break;
        if (arg->kind == N_CLOSURE) {  /* what it gives tells what the function gives */
            Node *want = k->type, *ret = NULL;
            if (want && want->kind == N_PATH && want->last) for (Node *q = f->first; q; q = q->next) if (q->kind == N_GENERIC && same_name(q, text_of(want) + want->last->name, name_len(want->last))) { want = q->first; break; }
            if (want && want->kind == N_DYN) want = want->first;
            if (want && want->kind == N_PATH && want->last) ret = want->last->type;
            if (ret && arg->body) unify(s, ret, names_type(s, arg->body), &b, f);
        } else if (k->type) unify(s, k->type, names_type(s, arg), &b, f);
        arg = arg->next;
    }
    return f->type ? type_from(s, f->type, &b) : type_unit(s);
}
/* What `want`, as it is written, needs its parameters to be for `got`. False if they cannot be the same. */
static bool unify(Names *s, Node *want, Type *got, Sub *b, const Node *scope) {
    if (!want || !got || tired(s)) return true;
    if (want->kind == N_REF) return unify(s, want->type, got->kind == TK_REF ? got->ret : got, b, scope);
    if (want->kind == N_SLICE || want->kind == N_ARRAY) { Type *e = element(got); return e ? unify(s, want->type, e, b, scope) : got->kind != TK_NAMED; }
    if (want->kind == N_TUPLE) { int i = 0; if (got->kind != TK_TUPLE) return false; for (Node *k = want->first; k && i < got->count; k = k->next) if (!unify(s, k, got->args[i++], b, scope)) return false; return true; }
    if (want->kind != N_PATH || !want->last) return true;
    Meaning m = resolve_in(s, want, -1, IN_TYPE);
    if (m.def && m.def->kind == N_GENERIC) { Type *was = sub_get(b, m.def); if (!was) sub_put(b, m.def, got); return true; }
    if (m.builtin) return (got->kind == TK_NUMBER || got->kind == TK_NAMED) && got->name && !strcmp(got->name, m.builtin);
    if (!m.def || got->kind == TK_PARAM) return true;
    if (got->kind == TK_LIST) { if (!is_(m.def, "Vec") || !m.def->file->library) return false; Node *a = want->last->first; return !a || unify(s, a, got->ret, b, scope); }
    if (m.def->kind == N_ALIAS) return true;
    if (got->kind == TK_NAMED && ((!strcmp(got->name, "str") && is_(m.def, "String")) || (!strcmp(got->name, "String") && is_(m.def, "str")))) return true;
    if (got->kind == TK_NAMED && !got->def && got->name && is_(m.def, got->name)) {} else if (got->def != m.def) return false;
    int i = 0; for (Node *a = want->last->first; a; a = a->next) { if (a->kind == N_LIT || a->kind == N_BIND) continue; if (i < got->count && !unify(s, a, got->args[i], b, scope)) return false; ++i; }
    return true;
}
/* A number type, by the bound of `impl<N: Whole__> N`. */
static bool number_fits(const Node *g, const Type *t) {
    if (!t->name) return false;
    bool decimal = *t->name == 'f'; const Node *p = g->first && g->first->kind == N_PATH ? g->first->last : NULL;
    if (!p) return false;
    return is_(p, "Num__") || is_(p, "Native__") || (decimal ? is_(p, "Float__") : is_(p, "Whole__") || is_(p, "Int__"));
}
static bool impl_fits(Names *s, Node *im, Type *t, Sub *b) {
    if (!im->type) return false;
    if (im->type->kind == N_PATH && im->type->last && im->type->first == im->type->last) {
        for (Node *g = im->first; g; g = g->next) if (g->kind == N_GENERIC && same_name(g, text_of(im) + im->type->last->name, name_len(im->type->last))) { if (t->kind == TK_NUMBER && im->file->library && number_fits(g, t)) { sub_put(b, g, t); return true; } return !im->file->library && !g->first; }
        if (t->kind == TK_NUMBER || !t->def) return t->name && is_(im->type->last, t->name);
    }
    if (im->type->kind == N_REF) return false;
    if (im->type->kind == N_PATH) { Meaning m = resolve_in(s, im->type, -1, IN_TYPE); if (!m.def && !m.builtin) return false; }  /* of a type that is not here */
    return unify(s, im->type, t, b, im);
}
/* One step nearer to what is asked: what a reference, a Box, an Arc, a guard or a type with `Deref` stands for. */
static Type *behind(Names *s, Type *t) {
    if (!t) return NULL;
    if (t->kind == TK_REF) return t->ret;
    if (t->kind == TK_NAMED && t->count && t->def && t->def->file->library) {
        static const char *const all[] = {"Box", "Arc", "Rc", "MutexGuard", "RwLockReadGuard", "TaskGuard", "TaskRwLockReadGuard", "Ref", "RefMut", "Cow", "LazyLock", NULL};
        for (int i = 0; all[i]; ++i) if (!strcmp(t->name, all[i])) return t->args[0];
    }
    if (t->kind == TK_NAMED && t->def && !t->def->file->library) for (int i = 0; i < s->w->file_count; ++i) for (Node *im = s->w->files[i]->root->first; im; im = im->next) {
        if (im->kind != N_IMPL || !im->on || im->on->kind != N_PATH || !im->on->last || !is_(im->on->last, "Deref")) continue;
        Sub b = {0}; if (!impl_fits(s, im, t, &b)) continue;
        for (Node *k = im->first; k; k = k->next) if (k->kind == N_ALIAS && is_(k, "Target")) { b.self = t; return type_from(s, k->type, &b); }
    }
    return NULL;
}
typedef bool (*EachImpl)(void *at, Node *impl, Node *trait, Type *self);
/* Every impl for a type, the program's first; and the traits those are of, for what a trait gives by itself. True as soon as `f` says so. */
static bool impls_in(Names *s, Node *in, Type *t, EachImpl f, void *at) {
    for (Node *im = in ? in->first : NULL; im; im = im->next) {
        if (im->kind == N_MOD && im->star) { if (impls_in(s, im, t, f, at)) return true; continue; }
        if (im->kind == N_FN && im->body && !im->body->unread) { if (impls_in(s, im->body, t, f, at)) return true; continue; }
        if (im->kind != N_IMPL) continue;
        Sub b = {0}; if (!impl_fits(s, im, t, &b)) continue;
        Node *trait = NULL; if (im->on) { Meaning m = resolve_in(s, im->on, -1, IN_TYPE); if (m.def && m.def->kind == N_TRAIT) trait = m.def; }
        if (f(at, im, trait, t)) return true;
    }
    return false;
}
static bool each_impl(Names *s, Type *t, EachImpl f, void *at) {
    if (t->kind == TK_DYN && t->def && t->def->kind == N_TRAIT && f(at, NULL, t->def, t)) return true;
    if (t->kind == TK_PARAM && t->def) {  /* a type parameter has what its bounds have */
        Node *owner = t->def->up;
        for (Node *g = owner ? owner->first : NULL; g; g = g->next) {
            if (g->kind != N_GENERIC) continue;
            if (g != t->def && !(g->on && g->on->kind == N_PATH && g->on->last && same_name(g->on->last, text_of(t->def) + t->def->name, name_len(t->def)))) continue;
            for (Node *p = g->first; p; p = p->next) { if (p == g->on || p == g->value || p->kind != N_PATH) continue; Meaning m = resolve_in(s, p, -1, IN_TYPE); if (m.def && m.def->kind == N_TRAIT && f(at, NULL, m.def, t)) return true; }
        }
        return false;
    }
    for (int i = 0; i < s->w->file_count; ++i) if (s->w->files[i]->root && impls_in(s, s->w->files[i]->root, t, f, at)) return true;
    library_files();
    if (!library_heads) {
        library_heads = calloc((size_t)library_impl_count + 1, sizeof(Node *)); if (!library_heads) abort();
        for (int i = 0; i < library_impl_count; ++i) { Node *p = library_impls[i]->type; if (!p || p->kind != N_PATH || !p->last || p->first != p->last || is_(p->last, "String") || is_(p->last, "Vec")) continue; Node *d = library_item(text_of(p) + p->last->name, name_len(p->last)); bool own = false; for (Node *g = library_impls[i]->first; g; g = g->next) own |= g->kind == N_GENERIC && same_name(g, text_of(p) + p->last->name, name_len(p->last)); if (d && !own && (d->kind == N_STRUCT || d->kind == N_ENUM)) library_heads[i] = d; }
    }
    for (int i = 0; i < library_impl_count; ++i) {
        Node *im = library_impls[i]; Sub b = {0}; if (library_heads[i] && (t->kind == TK_NUMBER || (t->def && t->def != library_heads[i]))) continue;
        if (!impl_fits(s, im, t, &b)) continue;
        Node *trait = im->on && im->on->kind == N_PATH && im->on->last ? library_item(text_of(im) + im->on->last->name, name_len(im->on->last)) : NULL; if (trait && trait->kind != N_TRAIT) trait = NULL;
        if (f(at, im, trait, t)) return true;
    }
    if (is_listed(t) || type_is(t, "Range") || type_is(t, "HashMap") || type_is(t, "Map")) { Node *it = library_item("Iterator", 8); if (it && f(at, NULL, it, t)) return true; }  /* a chain is a list here */
    return false;
}
typedef struct Find { const char *name; size_t len; Node *def, *impl; Names *s; int deep; } Find;
static bool trait_has(Find *f, Node *trait) {
    if (!trait || ++f->deep > 12) return false;
    for (Node *k = trait->first; k; k = k->next) if ((k->kind == N_FN || k->kind == N_CONST || k->kind == N_ALIAS) && same_name(k, f->name, f->len)) { f->def = k; f->impl = NULL; return true; }
    for (Node *g = trait->first; g; g = g->next) if (g->kind == N_GENERIC && !name_len(g) && !g->on) for (Node *p = g->first; p; p = p->next) { Meaning m = resolve_in(f->s, p, -1, IN_TYPE); if (m.def && m.def->kind == N_TRAIT && trait_has(f, m.def)) return true; }
    return false;
}
static bool find_in(void *at, Node *impl, Node *trait, Type *self) {
    Find *f = at; (void)self;
    for (Node *k = impl ? impl->first : NULL; k; k = k->next) if ((k->kind == N_FN || k->kind == N_CONST || k->kind == N_ALIAS) && same_name(k, f->name, f->len)) { f->def = k; f->impl = impl; return true; }
    return trait_has(f, trait);
}
/* A field, or a method if `call`. `self` becomes the type that has it. */
static Node *member_named(Names *s, Type *of, const char *name, size_t len, bool call, Type **self, Node **impl) {
    for (int step = 0; of && step < 12; ++step, of = behind(s, of)) {
        if (of->kind == TK_REF) continue;
        if (tired(s)) return NULL;
        if (of->kind == TK_NAMED && of->def && of->def->kind == N_STRUCT && !call) {
            int at = 0; for (Node *k = of->def->first; k; k = k->next) if (k->kind == N_FIELD) { char place[16]; snprintf(place, sizeof(place), "%d", at++); if (k->star ? strlen(place) == len && !memcmp(place, name, len) : same_name(k, name, len)) { if (self) *self = of; return k; } }
        }
        if (call) { Find f = {name, len, NULL, NULL, s, 0}; if (each_impl(s, of, find_in, &f)) { if (self) *self = of; if (impl) *impl = f.impl; return f.def; } }
    }
    return NULL;
}
static Meaning under(Names *s, Meaning m, const char *name, size_t len, Space sp, int hops) {
    if (tired(s)) return (Meaning){0};
    if (m.mod) {
        if (len == 5 && !memcmp(name, "super", 5)) return (Meaning){.mod = m.mod->up};
        return in_mod(s, m.mod, name, len, sp, hops, false);
    }
    if (m.def) {
        if (m.def->kind == N_ENUM) { Node *v = variant_named(m.def, name, len); if (v) return means(v); }
        if (m.def->kind == N_TRAIT) { Find f = {name, len, NULL, NULL, s, 0}; if (trait_has(&f, m.def)) return means(f.def); }
        if (m.def->kind == N_STRUCT || m.def->kind == N_ENUM || m.def->kind == N_ALIAS || m.def->kind == N_GENERIC) {
            Type *t; if (m.def->kind == N_GENERIC) { t = type_new(s, TK_PARAM); t->def = m.def; t->name = "T"; } else t = names_type_of_def(s, m.def);
            if (m.def->kind == N_ALIAS && t && t->def && t->def->kind == N_ENUM) { Node *v = variant_named(t->def, name, len); if (v) return means(v); }
            Node *d = t ? member_named(s, t, name, len, true, NULL, NULL) : NULL; if (d) return means(d);
        }
        return (Meaning){0};
    }
    if (m.builtin) {
        if (builtin_type(m.builtin, strlen(m.builtin))) { Type *t = type_plain(s, m.builtin); Node *d = member_named(s, t, name, len, true, NULL, NULL); return means(d); }
        /* It was found under a longer name: the path so far is a part of that. The last segment that is a module is not kept, so go by its end. */
        return (Meaning){0};
    }
    return (Meaning){0};
}
/* `std::fs::write`, by the whole path as it is written or as a `use` completes it. */
static bool whole_path(Names *s, Mod *from, Node *scope, Node *path, int count, StrBuf *out) {
    Node *g = path->first; if (!g || !name_len(g)) return false;
    const char *first = text_of(g) + g->name; size_t len = name_len(g); bool std = (len == 3 && !memcmp(first, "std", 3)) || (len == 4 && !memcmp(first, "core", 4));
    if (std) sb_push_str(out, "std");
    else {
        bool found = false;
        for (Node *in = scope; in && !found; in = in->up) if ((in->kind == N_BLOCK && in->items) || in->kind == N_FILE || (in->kind == N_MOD && in->star)) for (Node *u = in->first; u && !found; u = u->next) if (u->kind == N_USE) for (Node *l = u->first; l && !found; l = l->next)
            if (l->kind == N_USE && !l->star && l->on && l->on != path && same_name(l, first, len) && l->on->first && s->steps < STEPS && ++s->steps) { int n = 0; for (Node *q = l->on->first; q; q = q->next) n += name_len(q) > 0; found = whole_path(s, from, NULL, l->on, l->self ? n - 1 : n, out); if (!found) out->len = 0; }
        if (!found) { if (path->up && path->up->kind == N_USE) return false; char room[128]; int k = snprintf(room, sizeof(room), "std::%.*s", (int)(len < 100 ? len : 100), first); Meaning m = library_path(room, (size_t)k); if (nothing(m)) return false; sb_push_len(out, room, (size_t)k); }
    }
    int i = 1; for (g = g->next; g && i < count; g = g->next) if (name_len(g)) { sb_push_str(out, "::"); sb_push_len(out, text_of(g) + g->name, name_len(g)); ++i; }
    return true;
}

/* ---- scopes ---- */
static Node *pattern_name(Node *p, const char *s, size_t n) {
    if (!p) return NULL;
    if (p->kind == N_NAME && same_name(p, s, n)) return p;
    if (p->kind == N_PATH || p->kind == N_LIT) return NULL;
    for (Node *k = p->first; k; k = k->next) { Node *f = pattern_name(k, s, n); if (f) return f; }
    return NULL;
}
/* The names that an `if let` in a condition gives to what comes after it. */
static Node *condition_name(Node *c, const char *s, size_t n, uint32_t before) {
    if (!c) return NULL;
    if (c->kind == N_BINARY && c->op == TOK_ANDAND) { Node *f = condition_name(c->value, s, n, before); return f ? f : condition_name(c->on, s, n, before); }
    if (c->kind == N_PAREN) return condition_name(c->on, s, n, before);
    return c->kind == N_LET && c->end <= before ? pattern_name(c->on, s, n) : NULL;
}
static Node *local_name(Names *s, Node *at, const char *name, size_t len, Space sp, Mod *mod, Meaning *other) {
    uint32_t pos = at->start; Node *came = at;
    for (Node *n = at->up; n; came = n, n = n->up) {
        Node *f = NULL;
        if (sp & IN_VALUE) switch (n->kind) {
        case N_BLOCK:
            if (came->held && came->up == n) for (Node *k = came->let; k && !f; k = k->let) f = pattern_name(k->on, name, len);
            else for (Node *k = n->first; k && k->start < pos; k = k->next) if (k->kind == N_LET && k->end <= pos && k != came) { Node *g = pattern_name(k->on, name, len); if (g) f = g; }
            break;
        case N_ARM: if (came != n->on && (came != n->value || (n->up && n->up->kind == N_MATCH))) f = pattern_name(n->on, name, len); if (!f && came == n->body && n->value) f = condition_name(n->value, name, len, pos); break;
        case N_FOR: if (came == n->body || came->kind == N_CLAUSE) f = pattern_name(n->on, name, len); break;
        case N_IF: case N_WHILE: if (came == n->body) f = condition_name(n->on, name, len, pos); break;
        case N_BINARY: if (n->op == TOK_ANDAND && came == n->value) f = condition_name(n->on, name, len, pos); break;
        case N_CLOSURE: if (came == n->body) for (Node *k = n->first; k; k = k->next) if (k->kind == N_PARAM && !f) f = pattern_name(k->on, name, len); break;
        case N_INVOKE: for (Node *k = n->first; k && k != came; k = k->next) if (!f && (k->kind == N_NAME || (k->kind >= N_PCALL && k->kind <= N_PLIT))) f = pattern_name(k, name, len); break;
        case N_FN: for (Node *k = n->first; k; k = k->next) if (k->kind == N_PARAM && !f && came->kind != N_PARAM && came != n->type) f = k->self ? (same_name(k, name, len) ? k : NULL) : pattern_name(k->on, name, len); break;
        default: break;
        }
        if (f) return f;
        if (n->kind == N_FN || n->kind == N_IMPL || n->kind == N_STRUCT || n->kind == N_ENUM || n->kind == N_TRAIT || n->kind == N_ALIAS) for (Node *k = n->first; k; k = k->next) if (k->kind == N_GENERIC && same_name(k, name, len) && ((sp & IN_TYPE) || k->type)) return k;
        if ((n->kind == N_TRAIT || n->kind == N_IMPL) && (sp & IN_TYPE) && came->kind == N_FN && 0) return NULL;
        if (n->kind == N_BLOCK && n->items) {
            Node *d = item_in(n, name, len, sp); if (d) return d;
            Meaning m = by_uses(s, mod, n, name, len, sp, 0); if (!nothing(m)) { *other = m; return NULL; }
        }
        if (n->kind == N_FILE || (n->kind == N_MOD && n->star)) break;
    }
    return NULL;
}
static Meaning resolve_in(Names *s, Node *path, int segment, Space sp) {
    Meaning m = {0}; int count = 0, i = 0; bool gap = false;
    if (!path || path->kind != N_PATH || tired(s)) return m;
    for (Node *g = path->first; g; g = g->next) count += name_len(g) > 0, gap |= !name_len(g) && g != path->first;
    if (gap && segment < 0) return m;
    if (segment >= 0 && segment + 1 < count) { count = segment + 1; sp = IN_TYPE; }
    Mod *mod = path->file->library ? NULL : world_mod_of(s->w, path); ++s->deep;
    for (Node *g = path->first; g && i < count; g = g->next) {
        if (!name_len(g)) {  /* `<T as Trait>::f` */
            if (g == path->first && g->type) { Type *t = type_from(s, g->type, NULL); if (g->value) { m = resolve_in(s, g->value, -1, IN_TYPE); } else if (t) { m.def = t->def; if (!t->def) m.builtin = t->name; } }
            continue;
        }
        const char *name = text_of(g) + g->name; size_t len = name_len(g); bool last = i + 1 == count; Space want = last ? sp : IN_TYPE;
        if (!i && nothing(m)) {
            if (len == 4 && !memcmp(name, "Self", 4)) {
                Node *in = path; while (in && in->kind != N_IMPL && in->kind != N_TRAIT && in->kind != N_STRUCT && in->kind != N_ENUM) in = in->up;
                if (in && in->kind == N_IMPL) { if (in->type && in->type->kind == N_PATH) m = resolve_in(s, in->type, -1, IN_TYPE); else { Type *t = type_from(s, in->type, NULL); if (t) m.def = t->def; } } else m.def = in;
            } else {
                m.def = local_name(s, path, name, len, want, mod, &m);
                if (nothing(m) && path->file->library) { Node *d = library_item(name, len); if (d && fits(d, want)) m = means(d); }
                if (nothing(m)) m = first_name(s, mod, name, len, want, 0);
                if (nothing(m) && !last && mod) m = first_name(s, mod_root(mod), name, len, want, 0);
                if (nothing(m)) m = prelude(name, len, want);
                if (nothing(m) && last) m = anywhere(s, mod, name, len, want);
            }
        } else m = under(s, m, name, len, want, 0);
        ++i;
        if (nothing(m) || (m.builtin && !strncmp(m.builtin, "std", 3))) {
            StrBuf whole = {0}; Meaning f = {0};
            if (whole_path(s, mod, path, path, count, &whole)) {
                f = library_path(whole.data, whole.len);
                if (nothing(f)) {  /* `PathBuf::from`: a type of the library, and what it has */
                    size_t cut = whole.len; while (cut > 2 && whole.data[cut - 1] != ':') --cut;
                    Meaning t = cut > 2 ? library_path(whole.data, cut - 2) : f; if (t.def) f = under(s, t, whole.data + cut, whole.len - cut, sp, 0);
                }
            }
            sb_free(&whole); if (!nothing(f) || !nothing(m)) { m = f; } break;
        }
    }
    --s->deep; return m;
}
/* In which of the two worlds of names a path stands. */
static Space space_of(const Node *path) {
    const Node *u = path->up; if (!u) return IN_ANY;
    switch (u->kind) {
    case N_USE: return IN_ANY;
    case N_STRUCTLIT: return u->on == path ? IN_TYPE : IN_VALUE;
    case N_PSTRUCT: return IN_ANY;
    case N_PCALL: return IN_VALUE;
    case N_GENERIC: case N_IMPL: case N_REF: case N_SLICE: case N_TUPLE: case N_FNTYPE: case N_DYN: case N_BIND: case N_SEG: case N_FIELD: case N_FN: case N_TRAIT: case N_PARAM: return IN_TYPE;
    case N_ARRAY: return u->type == path ? IN_TYPE : IN_VALUE;
    case N_LET: case N_CONST: case N_STATIC: case N_CAST: case N_CLOSURE: case N_ALIAS: return u->type == path ? IN_TYPE : IN_VALUE;
    case N_METHOD: case N_GET: return path->star && u->on != path ? IN_TYPE : IN_VALUE;
    default: return IN_VALUE;
    }
}
Meaning names_of(Names *s, Node *n, int segment) {
    if (n->kind != N_PATH) return (Meaning){0};
    if (n->up && n->up->kind == N_INVOKE && n->up->on == n) {  /* a macro */
        Node *g = n->last; if (!g) return (Meaning){0};
        const char *name = text_of(g) + g->name; bool found; Node *all = s->w->file_count ? s->w->files[0]->root : NULL; Known *was = known(all, name, name_len(g), MACROS, &found);
        if (found && was->is.def) return was->is;
        for (int i = 0; i < s->w->file_count && !found; ++i) for (Node *k = s->w->files[i]->root->first; k; k = k->next) if (k->kind == N_MACRO && same_name(k, name, name_len(g))) { keep(was, all, name, name_len(g), MACROS, means(k)); return means(k); }
        if (!found) keep(was, all, name, name_len(g), MACROS, (Meaning){0});
        for (Node *in = n; in; in = in->up) if (in->kind == N_BLOCK && in->items) for (Node *k = in->first; k; k = k->next) if (k->kind == N_MACRO && same_name(k, text_of(g) + g->name, name_len(g))) return means(k);
        return (Meaning){.builtin = "macro"};
    }
    Space sp = space_of(n);
    if (sp == IN_VALUE && n->first != n->last && segment != 0) {  /* `Type::method(..)`: the compiler may know which */
        Node *c = n->up; int count = 0; for (Node *g = n->first; g; g = g->next) count += name_len(g) > 0;
        if (c && c->kind == N_CALL && c->on == n && (segment < 0 || segment == count - 1) && !n->file->library) { Node *d = call_at(s, n->file, c->start, c->end, text_of(n) + n->last->name, name_len(n->last)); if (d) return means(d); }
    }
    Meaning m = resolve_in(s, n, segment, sp);
    if (nothing(m) && sp == IN_VALUE) m = resolve_in(s, n, segment, IN_TYPE);
    if (!m.def && n->first && n->first == n->last && is_(n->first, "result"))  /* in what a function promises */
        for (Node *c = n->up; c; c = c->up) if (c->kind == N_CLAUSE && is_(c, "ensures")) return (Meaning){.builtin = "result"};
    if (nothing(m)) {
        m.unsure = true; m.why = "nothing here has this name";
    }
    return m;
}

/* ---- the type of an expression that the compiler has not seen ---- */
static Type *value_of(Names *s, Node *path) {
    Meaning m = names_of(s, path, -1); if (m.builtin && !strcmp(m.builtin, "result")) { Node *f = node_fn(path); return f ? type_from(s, f->type, NULL) : NULL; }
    if (!m.def) return NULL;
    if (m.def->kind == N_VARIANT || m.def->kind == N_STRUCT) { Type *t = names_type_of_def(s, m.def); if (t) for (int i = 0; i < t->count; ++i) t->args[i] = NULL; return t; }
    if (m.def->kind == N_ENUM || m.def->kind == N_TRAIT || m.def->kind == N_ALIAS) return NULL;
    return names_type_of_def(s, m.def);
}
static Type *joined(Type *a, Type *b) { return !a || a->kind == TK_NEVER ? b : a; }
static Type *block_type(Names *s, Node *b) {
    read_body(b); if (b->is_async) return NULL;
    Node *l = b->last; if (!l || l->inner_star || l->kind == N_LET || item_kind(l->kind)) return l && (l->kind == N_RETURN || l->kind == N_BREAK) ? type_new(s, TK_NEVER) : type_unit(s);
    return names_type(s, l);
}
static Type *infer(Names *s, Node *n) {
    if (tired(s)) return NULL;
    Type *t, *self = NULL; Node *impl = NULL;
    switch (n->kind) {
    case N_LIT:
        switch (n->op) {
        case TOK_INT_LIT: case TOK_FLOAT_LIT: { const char *e = text_of(n) + n->end; static const char *const all[] = {"i8", "u8", "i16", "u16", "i32", "u32", "i64", "u64", "i128", "u128", "isize", "usize", "f32", "f64", NULL}; for (int i = 0; all[i]; ++i) { size_t k = strlen(all[i]); if (n->end - n->start > k && !memcmp(e - k, all[i], k)) return type_plain(s, all[i]); } return type_plain(s, n->op == TOK_INT_LIT ? "i64" : "f64"); }
        case TOK_STR_LIT: if (text_of(n)[n->start] == 'b') return type_ref(s, type_list(s, type_plain(s, "u8")), false); return type_ref(s, type_named(s, "str", library_item("str", 3), 0), false);
        case TOK_CHAR_LIT: return text_of(n)[n->start] == 'b' ? type_plain(s, "u8") : type_plain(s, "char");
        case TOK_TRUE: case TOK_FALSE: return type_plain(s, "bool");
        default: return NULL;
        }
    case N_PATH: return value_of(s, n);
    case N_PAREN: return names_type(s, n->on);
    case N_UNARY: t = names_type(s, n->on); if (n->op == TOK_AMP) return type_ref(s, t, n->is_mut); if (n->op == TOK_STAR) { Type *in = behind(s, t); return in ? in : t; } return n->op == TOK_BANG && !t ? type_plain(s, "bool") : t;
    case N_BINARY: if (n->op == TOK_ANDAND || n->op == TOK_OROR || n->op == TOK_EQEQ || n->op == TOK_NEQ || n->op == TOK_LT || n->op == TOK_LE || n->op == TOK_GT || n->op == TOK_GE) return type_plain(s, "bool"); t = strip(names_type(s, n->on)); return t ? t : strip(names_type(s, n->value));
    case N_ASSIGN: case N_FOR: case N_WHILE: return type_unit(s);
    case N_RETURN: case N_BREAK: return type_new(s, TK_NEVER);
    case N_LOOP: return NULL;
    case N_CAST: return type_from(s, n->type, NULL);
    case N_RANGE: t = n->on ? names_type(s, n->on) : NULL; if (!t && n->value) t = names_type(s, n->value); return type_lib(s, "Range", strip(t), NULL);
    case N_TUPLELIT: { t = type_new(s, TK_TUPLE); for (Node *k = n->first; k; k = k->next) ++t->count; t->args = arena_alloc(s->a, sizeof(Type *) * (size_t)(t->count + 1)); int i = 0; for (Node *k = n->first; k; k = k->next) t->args[i++] = names_type(s, k); return t; }
    case N_LIST: return type_list(s, n->first ? names_type(s, n->first) : NULL);
    case N_BLOCK: return block_type(s, n);
    case N_IF: if (!n->value) return type_unit(s); return joined(n->body ? names_type(s, n->body) : NULL, names_type(s, n->value));
    case N_MATCH: t = NULL; for (Node *a = n->first; a && (!t || t->kind == TK_NEVER); a = a->next) if (a->kind == N_ARM && a->body) t = names_type(s, a->body); return t;
    case N_STRUCTLIT: {
        Meaning m = resolve_in(s, n->on, -1, IN_TYPE); if (!m.def) m = resolve_in(s, n->on, -1, IN_VALUE);
        if (!m.def) return NULL;
        Node *d = m.def, *owner = d->kind == N_VARIANT ? d->up : d; Sub b = {0}; if (d->kind == N_ALIAS) return names_type_of_def(s, d);
        for (Node *k = n->first; k; k = k->next) if (k->kind == N_INIT && k->value) for (Node *f = d->first; f; f = f->next) if (f->kind == N_FIELD && same_name(f, text_of(k) + k->name, name_len(k))) unify(s, f->type, names_type(s, k->value), &b, owner);
        return apply(s, names_type_of_def(s, owner), &b);
    }
    case N_GET: {
        Type *on = names_type(s, n->on); if (!name_len(n)) return NULL;
        for (Type *k = on; k; k = behind(s, k)) if (k->kind == TK_TUPLE) { long i = strtol(text_of(n) + n->name, NULL, 10); return i >= 0 && i < k->count ? k->args[i] : NULL; }
        Node *d = member_named(s, on, text_of(n) + n->name, name_len(n), false, &self, NULL); if (!d || !self) return NULL;
        Sub b = {0}; b.self = self; int i = 0; for (Node *g = self->def->first; g; g = g->next) if (g->kind == N_GENERIC && name_len(g)) { if (i < self->count) sub_put(&b, g, self->args[i]); ++i; }
        return type_from(s, d->type, &b);
    }
    case N_INDEX: { Type *on = strip(names_type(s, n->on)); if (n->value && n->value->kind == N_RANGE) return on; Type *e = element(on); if (e) return e; if (on && (type_is(on, "Map") || type_is(on, "HashMap")) && on->count > 1) return on->args[1]; return type_is(on, "Json") ? on : NULL; }
    case N_TRY: t = strip(names_type(s, n->on)); return t && t->count && (type_is(t, "Option") || type_is(t, "Result")) ? t->args[0] : NULL;
    case N_AWAIT: t = names_type(s, n->on); if (type_is(t, "JoinHandle")) return type_lib(s, "Result", t->count ? t->args[0] : NULL, type_named(s, "String", library_item("String", 6), 0)); return t;
    case N_CLOSURE: { t = type_new(s, TK_FN); for (Node *k = n->first; k; k = k->next) t->count += k->kind == N_PARAM; t->args = arena_alloc(s->a, sizeof(Type *) * (size_t)(t->count + 1)); int i = 0; for (Node *k = n->first; k; k = k->next) if (k->kind == N_PARAM) t->args[i++] = k->type ? type_from(s, k->type, NULL) : k->on ? names_type_of_def(s, k->on) : NULL; t->ret = n->type ? type_from(s, n->type, NULL) : n->body ? names_type(s, n->body) : NULL; return t; }
    case N_CALL: {
        if (n->on && n->on->kind == N_PATH) {
            Meaning m = names_of(s, n->on, -1);
            if (m.def && (m.def->kind == N_FN || m.def->kind == N_VARIANT || m.def->kind == N_STRUCT)) {
                Node *in = m.def->up; Type *on = NULL;
                if (m.def->kind == N_FN && in && (in->kind == N_IMPL || in->kind == N_TRAIT)) {
                    int count = 0; for (Node *g = n->on->first; g; g = g->next) count += name_len(g) > 0; Meaning o = count > 1 ? resolve_in(s, n->on, count - 2, IN_TYPE) : (Meaning){0};
                    if (o.def && (o.def->kind == N_STRUCT || o.def->kind == N_ENUM || o.def->kind == N_ALIAS)) { on = names_type_of_def(s, o.def); Node *seg = n->on->first; while (seg && seg->next && seg->next->next) seg = seg->next; if (on && seg && seg->first) { int i = 0; for (Node *k = seg->first; k; k = k->next) if (i < on->count) on->args[i++] = type_from(s, k, NULL); } else if (on && o.def->kind != N_ALIAS) for (int i = 0; i < on->count; ++i) on->args[i] = NULL; }
                    else if (o.builtin) on = type_plain(s, o.builtin);
                }
                return called(s, n, m.def, on, in && in->kind == N_IMPL ? in : NULL);
            }
            if (m.def) { t = names_type_of_def(s, m.def); return t && strip(t)->kind == TK_FN ? strip(t)->ret : NULL; }
            return NULL;
        }
        t = strip(names_type(s, n->on)); return t && t->kind == TK_FN ? t->ret : NULL;
    }
    case N_METHOD: {
        const char *name = text_of(n) + n->name; size_t len = name_len(n); if (!len) return NULL;
        Type *on = names_type(s, n->on), *base = strip(on); if (!base) return NULL;
#define IS(x) (len == sizeof(x) - 1 && !memcmp(name, x, len))
        Type *each = each_of(s, on); Node *arg = n->first; while (arg && (arg == n->on || arg->star)) arg = arg->next;
        if (is_listed(base) || type_is(base, "Range")) {  /* a chain is a list to the compiler, too */
            if (IS("iter") || IS("iter_mut")) return type_lib(s, "Vec", type_ref(s, element(base), IS("iter_mut")), NULL);
            if (IS("into_iter")) return type_lib(s, "Vec", each, NULL);
            if (IS("map") || IS("filter_map") || IS("flat_map")) { Type *f = arg ? arg->kind == N_CLOSURE ? (arg->body ? names_type(s, arg->body) : NULL) : names_type(s, arg) : NULL; if (f && arg->kind != N_CLOSURE && f->kind == TK_FN) f = f->ret; if (f && IS("filter_map")) f = type_is(f, "Option") && f->count ? f->args[0] : NULL; if (f && IS("flat_map")) f = element(f); return type_lib(s, "Vec", f, NULL); }
            if (IS("filter") || IS("take") || IS("skip") || IS("rev") || IS("take_while") || IS("skip_while") || IS("step_by") || IS("chain") || IS("inspect") || IS("peekable") || IS("cycle") || IS("by_ref")) return type_lib(s, "Vec", each, NULL);
            if (IS("enumerate") || IS("zip")) { Type *p = type_new(s, TK_TUPLE); p->count = 2; p->args = arena_alloc(s->a, 2 * sizeof(Type *)); p->args[0] = IS("zip") ? each : type_plain(s, "usize"); p->args[1] = IS("zip") ? each_of(s, names_type(s, arg)) : each; return type_lib(s, "Vec", p, NULL); }
            if (IS("cloned") || IS("copied")) return type_lib(s, "Vec", strip(each), NULL);
            if (IS("collect")) { for (Node *k = n->first; k; k = k->next) if (k->star && k != n->on) { Type *c = type_from(s, k, NULL); if (c && c->count == 1 && !c->args[0]) c->args[0] = each; return c; } Node *l = n->up; if (l && l->kind == N_LET && l->type) return type_from(s, l->type, NULL); return type_lib(s, "Vec", each, NULL); }
            if (IS("sum") || IS("product")) return strip(each);
        }
        if (IS("clone") || IS("to_owned")) { if (type_is(base, "str")) return type_named(s, "String", library_item("String", 6), 0); return base; }
        if (IS("to_string")) return type_named(s, "String", library_item("String", 6), 0);
        Node *d = n->file->library ? NULL : call_at(s, n->file, n->start, n->end, name, len);
        if (d) { self = base; impl = d->up && d->up->kind == N_IMPL ? d->up : NULL; } else d = member_named(s, on, name, len, true, &self, &impl);
        if (!d) { Node *f = member_named(s, on, name, len, false, NULL, NULL); Type *is = f ? type_from(s, f->type, NULL) : NULL; return is && is->kind == TK_FN ? is->ret : NULL; }
        return called(s, n, d, self, impl);
#undef IS
    }
    case N_INVOKE: {
        Node *g = n->on ? n->on->last : NULL; if (!g) return NULL;
        if (is_(g, "format") || is_(g, "concat") || is_(g, "stringify")) return type_named(s, "String", library_item("String", 6), 0);
        if (is_(g, "vec")) return type_lib(s, "Vec", n->on->next ? names_type(s, n->on->next) : NULL, NULL);
        if (is_(g, "matches")) return type_plain(s, "bool");
        if (is_(g, "panic") || is_(g, "todo") || is_(g, "unreachable") || is_(g, "unimplemented")) return type_new(s, TK_NEVER);
        if (is_(g, "println") || is_(g, "print") || is_(g, "eprintln") || is_(g, "assert") || is_(g, "assert_eq")) return type_unit(s);
        return NULL;
    }
    default: return NULL;
    }
}
/* What a closure gets, from the function it is given to: `v.iter().map(|x| ..)`. */
static Type *closure_param(Names *s, Node *c, Node *param) {
    Node *call = c ? c->up : NULL; int at = 0, arg = 0; if (!call || (call->kind != N_METHOD && call->kind != N_CALL)) return NULL;
    for (Node *k = c->first; k && k != param; k = k->next) at += k->kind == N_PARAM;
    for (Node *k = call->first; k && k != c; k = k->next) arg += k != call->on && !(k->star && k->kind <= N_HOLE);
    Type *self = NULL; Node *impl = NULL, *d = NULL;
    if (call->kind == N_METHOD) {
        Type *on = names_type(s, call->on), *base = strip(on); const char *name = text_of(call) + call->name; size_t len = name_len(call);
#define IS(x) (len == sizeof(x) - 1 && !memcmp(name, x, len))
        if (is_listed(base) || type_is(base, "Range")) {
            Type *e = each_of(s, on); bool lends = IS("filter") || IS("find") || IS("take_while") || IS("skip_while") || IS("inspect") || IS("max_by_key") || IS("min_by_key") || IS("max_by") || IS("min_by") || IS("partition");
            if (IS("fold")) return at ? e : call->on->next ? names_type(s, call->on->next) : NULL;
            if (lends) return type_ref(s, e, false);
            if (IS("map") || IS("for_each") || IS("any") || IS("all") || IS("filter_map") || IS("flat_map") || IS("position") || IS("find_map") || IS("reduce") || IS("map_while")) return e;
        }
#undef IS
        d = member_named(s, on, name, len, true, &self, &impl);
    } else if (call->on && call->on->kind == N_PATH) d = names_of(s, call->on, -1).def;
    if (!d || d->kind != N_FN) return NULL;
    Sub b = {0}; b.self = self; if (impl && self) unify(s, impl->type, self, &b, impl); if (self) b.item = each_of(s, self);
    int i = 0; for (Node *k = d->first; k; k = k->next) if (k->kind == N_PARAM && !k->self && i++ == arg) {
        Node *want = k->type;
        if (want && want->kind == N_PATH && want->last) for (Node *q = d->first; q; q = q->next) if (q->kind == N_GENERIC) { if (same_name(q, text_of(want) + want->last->name, name_len(want->last))) { want = q->first; break; } if (q->on && q->on->kind == N_PATH && q->on->last && same_name(q->on->last, text_of(want) + want->last->name, name_len(want->last))) { want = q->on->next; break; } }
        if (want && want->kind == N_REF) want = want->type;
        Type *f = want ? type_from(s, want, &b) : NULL; return f && f->kind == TK_FN && at < f->count ? f->args[at] : NULL;
    }
    return NULL;
}

/* ---- the name at a place ---- */
static Node *field_of_struct(Names *s, Node *owner, Node *n) {
    Meaning m = resolve_in(s, owner->on, -1, IN_TYPE); if (!m.def || m.def->kind == N_TRAIT) m = resolve_in(s, owner->on, -1, IN_VALUE);
    Node *d = m.def; if (d && d->kind == N_ALIAS) { Type *t = names_type_of_def(s, d); d = t ? t->def : NULL; }
    int at = 0; if (d) for (Node *f = d->first; f; f = f->next) if (f->kind == N_FIELD) { char place[16]; snprintf(place, sizeof(place), "%d", at++); if (f->star ? is_(n, place) : same_name(f, text_of(n) + n->name, name_len(n))) return f; }
    return NULL;
}
static Node *first_of_or(Node *n) {  /* of `A(x) | B(x)`, the x in A */
    for (Node *u = n->up, *in = n; u; in = u, u = u->up) {
        if (u->kind == N_POR && u->first != in) { Node *f = pattern_name(u->first, text_of(n) + n->name, name_len(n)); if (f) n = f; }
        if (u->kind < N_NAME || u->kind > N_PLIT) break;
    }
    return n;
}
Meaning names_at(Names *s, LspFile *f, uint32_t at, Node **where, uint32_t *from, uint32_t *to) {
    Node *n = lsp_at(f, at); Meaning m = {0};
    while (n && !(name_len(n) && n->name <= at && at <= n->name_end)) n = n->up;
    if (!n) return m;
    *where = n; *from = n->name; *to = n->name_end;
    if (n->kind == N_SEG && n->up && n->up->kind == N_PATH) { int i = 0; for (Node *g = n->up->first; g && g != n; g = g->next) i += name_len(g) > 0; m = names_of(s, n->up, i); }
    else if (n->kind == N_NAME) {
        const char *name = text_of(n) + n->name; m = means(first_of_or(n));
        if ((*name >= 'A' && *name <= 'Z') && !n->on && !n->is_mut && !n->by_ref && !(n->up && n->up->kind == N_PARAM && n->up->type)) {  /* a constant or a case, if there is one */
            Meaning c = {0}; Mod *mod = world_mod_of(s->w, n); Node *d = local_name(s, n, name, name_len(n), IN_VALUE, mod, &c); if (d && (d->kind == N_CONST || d->kind == N_STATIC)) c = means(d);
            if (nothing(c)) c = first_name(s, mod, name, name_len(n), IN_VALUE, 0);
            if (nothing(c)) c = prelude(name, name_len(n), IN_VALUE);
            if (nothing(c)) c = anywhere(s, mod, name, name_len(n), IN_VALUE);
            if (c.def && (c.def->kind == N_CONST || c.def->kind == N_VARIANT || c.def->kind == N_STATIC || c.def->kind == N_STRUCT)) m = c;
        }
    }
    else if (n->kind == N_GET || n->kind == N_METHOD) {
        const char *name = text_of(n) + n->name; size_t len = name_len(n); Type *on = NULL;
        Node *d = n->kind == N_METHOD ? call_at(s, f, n->start, n->end, name, len) : NULL;
        if (!d) { on = names_type(s, n->on); d = on ? member_named(s, on, name, len, n->kind == N_METHOD, NULL, NULL) : NULL; if (!d && n->kind == N_METHOD && on) d = member_named(s, on, name, len, false, NULL, NULL); }
        m = means(d);
        if (!d) { Type *t = strip(on); if (t && t->kind == TK_TUPLE) return (Meaning){.builtin = "part"}; m.unsure = true; m.why = on ? "its type has nothing of this name" : "the type before the dot is not known"; }
    }
    else if (n->kind == N_INIT) m = means(field_of_struct(s, n->up, n));
    else if (n->kind == N_PFIELD) m = means(field_of_struct(s, n->up, n));
    else if (n->kind == N_USE) m = n->on ? names_of(s, n->on, -1) : m;
    else if (n->kind == N_MOD) { Mod *in = world_mod_of(s->w, n->up); m.mod = mod_child(in, text_of(n) + n->name, name_len(n)); m.def = m.mod ? NULL : n; }
    else if (n->kind == N_PARAM) m = means(n->self || !n->on ? n : n->on);
    else if (n->kind == N_BIND || n->kind == N_CLAUSE || n->kind == N_AWAIT || n->kind == N_FOR || n->kind == N_WHILE || n->kind == N_LOOP) m.builtin = "word";
    else m = means(n);
    if ((n->kind == N_INIT || n->kind == N_PFIELD) && !m.def) { m.unsure = true; m.why = "the type has no such field"; }
    return m;
}

/* ---- all that a name could be ---- */
typedef struct All { EachName each; void *at; Type *self; int far; bool calls; Names *s; int deep; } All;
static void give(All *a, Node *n) { a->each(a->at, text_of(n) + n->name, name_len(n), n, NULL, a->self, a->far); }
static void all_of_trait(All *a, Node *trait) {
    if (!trait || ++a->deep > 12) return;
    for (Node *k = trait->first; k; k = k->next) if (k->kind == N_FN || (a->calls && (k->kind == N_CONST || k->kind == N_ALIAS))) give(a, k);
    for (Node *g = trait->first; g; g = g->next) if (g->kind == N_GENERIC && !name_len(g) && !g->on) for (Node *p = g->first; p; p = p->next) { Meaning m = resolve_in(a->s, p, -1, IN_TYPE); if (m.def && m.def->kind == N_TRAIT) all_of_trait(a, m.def); }
    --a->deep;
}
static bool all_in(void *at, Node *impl, Node *trait, Type *self) {
    All *a = at; a->self = self;
    for (Node *k = impl ? impl->first : NULL; k; k = k->next) if (k->kind == N_FN || (a->calls && k->kind == N_CONST)) give(a, k);
    int was = a->far; if (impl && trait && impl->file->library) a->far += 2; else if (!impl) a->far += 1;
    all_of_trait(a, trait); a->far = was; return false;
}
void names_members(Names *s, Type *of, bool calls_only, EachName each, void *at) {
    All a = {each, at, NULL, 0, false, s, 0};
    for (int step = 0; of && step < 12; ++step, of = behind(s, of)) {
        a.self = of; if (of->kind == TK_REF) continue;
        if (!calls_only && of->kind == TK_NAMED && of->def && of->def->kind == N_STRUCT && !(of->def->file->library && !of->def->pub)) for (Node *k = of->def->first; k; k = k->next) if (k->kind == N_FIELD && !k->star && (!of->def->file->library || k->pub)) give(&a, k);
        if (of->kind == TK_TUPLE || (of->def && of->def->star && of->def->kind == N_STRUCT)) { static const char *const nr[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11"}; int n = of->kind == TK_TUPLE ? of->count : 0, i = 0; if (of->def) for (Node *k = of->def->first; k; k = k->next) if (k->kind == N_FIELD && n < 12) a.each(at, nr[n], strlen(nr[n]), k, NULL, of, a.far), ++n; for (; of->kind == TK_TUPLE && i < n && i < 12; ++i) a.each(at, nr[i], strlen(nr[i]), NULL, NULL, of, a.far); }
        each_impl(s, of, all_in, &a); ++a.far;
    }
}
static void all_names(All *a, Node *p) {
    if (!p || p->kind == N_PATH || p->kind == N_LIT) return;
    if (p->kind == N_NAME) give(a, p);
    for (Node *k = p->first; k; k = k->next) all_names(a, k);
}
static void all_conditions(All *a, Node *c, uint32_t before) {
    if (!c) return;
    if (c->kind == N_BINARY && c->op == TOK_ANDAND) { all_conditions(a, c->value, before); all_conditions(a, c->on, before); } else if (c->kind == N_PAREN) all_conditions(a, c->on, before); else if (c->kind == N_LET && c->end <= before) all_names(a, c->on);
}
static void all_items(All *a, Mod *m, Node *in, int hops) {
    if (!in || hops > 4 || tired(a->s)) return;
    for (Node *k = in->first; k; k = k->next) {
        if (k->kind == N_EXTERN) for (Node *f = k->first; f; f = f->next) if (name_len(f)) give(a, f);
        if (item_kind(k->kind) && k->kind != N_IMPL && k->kind != N_USE && k->kind != N_EXTERN && k->kind != N_MOD && name_len(k)) give(a, k);
        if (k->kind != N_USE) continue;
        for (Node *l = k->first; l; l = l->next) {
            if (l->kind != N_USE || !l->on) continue;
            int segs = 0; for (Node *g = l->on->first; g; g = g->next) segs += name_len(g) > 0;
            if (l->star) { Meaning f = by_path(a->s, m, l->on, segs, IN_TYPE, 1); if (f.mod && f.mod != m) { ++a->far; all_items(a, f.mod, f.mod->node, hops + 1); --a->far; } else if (f.def && f.def->kind == N_ENUM) for (Node *v = f.def->first; v; v = v->next) if (v->kind == N_VARIANT) give(a, v); }
            else if (name_len(l)) { Meaning f = names_of(a->s, l->on, -1); a->each(a->at, text_of(l) + l->name, name_len(l), f.def ? f.def : l, f.mod, NULL, a->far); }
        }
    }
    if (m) for (Mod *k = m->first; k; k = k->next) a->each(a->at, k->name, strlen(k->name), NULL, k, NULL, a->far);
}
void names_in_scope(Names *s, Node *at, uint32_t pos, EachName each, void *ctx) {
    All a = {each, ctx, NULL, 0, false, s, 0}; Mod *mod = at->file->library ? NULL : world_mod_of(s->w, at); Node *came = NULL;
    for (Node *n = at; n; came = n, n = n->up) {
        switch (n->kind) {
        case N_BLOCK: {
            Node *lets[512]; int count = 0; for (Node *k = n->first; k && k->start < pos; k = k->next) if (k->kind == N_LET && k->end <= pos && k != came && count < 512) lets[count++] = k;
            while (count) all_names(&a, lets[--count]->on);
            all_items(&a, NULL, n, 0); break;
        }
        case N_ARM: if (came != n->on) all_names(&a, n->on); break;
        case N_FOR: if (came == n->body || !came) all_names(&a, n->on); break;
        case N_IF: case N_WHILE: if (came == n->body) all_conditions(&a, n->on, pos); break;
        case N_BINARY: if (n->op == TOK_ANDAND && came == n->value) all_conditions(&a, n->on, pos); break;
        case N_CLOSURE: for (Node *k = n->first; k; k = k->next) if (k->kind == N_PARAM && k != came) all_names(&a, k->on); break;
        case N_FN: for (Node *k = n->first; k; k = k->next) if (k->kind == N_PARAM && k != came) { if (k->self) give(&a, k); else all_names(&a, k->on); }
            /* fall through */
        case N_IMPL: case N_STRUCT: case N_ENUM: case N_TRAIT: case N_ALIAS: for (Node *k = n->first; k; k = k->next) if (k->kind == N_GENERIC && name_len(k)) give(&a, k); break;
        default: break;
        }
        if (n->kind != N_BLOCK) ++a.far;
        if (n->kind == N_FILE || (n->kind == N_MOD && n->star)) break;
    }
    a.far += 5; if (mod) { all_items(&a, mod, mod->node, 0); Mod *root = mod_root(mod); for (Mod *p = s->w->mods ? s->w->mods->next : NULL; p; p = p->next) if (p != root) a.each(ctx, p->name, strlen(p->name), NULL, p, NULL, a.far + 1); }
}
static void all_library(const char *prefix, EachName each, void *at) {
    size_t n = strlen(prefix); library_files();
    for (int i = 0; i < library_name_count; ++i) {
        const char *p = library_names[i].path; if (strncmp(p, prefix, n) || strncmp(p + n, "::", 2)) continue;
        const char *rest = p + n + 2; size_t len = strcspn(rest, ":"); if (len > 1 && rest[0] == '_' && rest[1] == '_') continue;
        each(at, rest, len, rest[len] ? NULL : library_names[i].def, NULL, NULL, 0);
    }
}
void names_under(Names *s, Node *path, int segments, EachName each, void *ctx) {
    All a = {each, ctx, NULL, 0, true, s, 0}; Meaning m = segments ? resolve_in(s, path, segments - 1, IN_TYPE) : (Meaning){0};
    if (m.mod) { all_items(&a, m.mod, m.mod->node, 0); return; }
    if (m.def && (m.def->kind == N_ENUM)) for (Node *v = m.def->first; v; v = v->next) if (v->kind == N_VARIANT) give(&a, v);
    if (m.def && m.def->kind == N_TRAIT) { all_of_trait(&a, m.def); return; }
    if (m.def || (m.builtin && builtin_type(m.builtin, strlen(m.builtin)))) {
        Type *t; if (m.builtin) t = type_plain(s, m.builtin); else if (m.def->kind == N_GENERIC) { t = type_new(s, TK_PARAM); t->def = m.def; } else t = names_type_of_def(s, m.def);
        if (t) each_impl(s, t, all_in, &a);
        return;
    }
    StrBuf whole = {0}; Mod *mod = world_mod_of(s->w, path);
    if (whole_path(s, mod, path, path, segments, &whole)) all_library(whole.data, each, ctx);
    sb_free(&whole);
}
/* What a call calls. */
Node *names_signature(Names *s, Node *call, Type **self) {
    if (call->kind == N_METHOD) { Type *on = names_type(s, call->on); return on ? member_named(s, on, text_of(call) + call->name, name_len(call), true, self, NULL) : NULL; }
    if (call->kind == N_CALL && call->on && call->on->kind == N_PATH) { Meaning m = names_of(s, call->on, -1); return m.def; }
    return NULL;
}
Meaning names_lookup(Names *s, Node *at, const char *name, size_t len, bool type) {
    Space sp = type ? IN_TYPE : IN_VALUE; Mod *mod = at->file->library ? NULL : world_mod_of(s->w, at); Meaning m = {0};
    Node here = {.kind = N_PATH, .start = at->start, .end = at->start, .up = at->up, .file = at->file};
    m.def = local_name(s, at->up ? at : &here, name, len, sp, mod, &m);
    if (nothing(m)) m = first_name(s, mod, name, len, sp, 0);
    if (nothing(m)) m = prelude(name, len, sp);
    if (nothing(m)) m = anywhere(s, mod, name, len, sp);
    return m;
}
void names_library(void (*each)(void *, const char *, Node *), void *at) {
    library_files();
    for (int i = 0; i < library_name_count; ++i) if (library_names[i].def) each(at, library_names[i].path, library_names[i].def);
}
Node *names_member(Names *s, Type *of, const char *name, size_t len, bool call) { return of ? member_named(s, of, name, len, call, NULL, NULL) : NULL; }
bool names_impls(Names *s, Type *t, bool (*each)(void *, Node *, Node *, Type *), void *at) { return t && each_impl(s, t, each, at); }
Type *names_each_of(Names *s, Type *t) { return each_of(s, t); }
Node *names_init_field(Names *s, Node *n) { return n->up ? field_of_struct(s, n->up, n) : NULL; }
const char *names_said(const LspFile *f, uint32_t from, uint32_t to) { const Fact *x = fact_at(f, from, to); return x ? x->type : NULL; }
bool names_wants_type(const Node *path) { return path->kind == N_PATH && space_of(path) == IN_TYPE; }
