/* What is decided on the tokens of a Rust program: `cfg`, `macro_rules!`, and the macros that give a constant.
 * Nothing here runs for a program that has no `#[cfg]` and no macro. */
#include "package.h"
#include "slice.h"

ClackCfg clack_cfg;

static bool is_text(const Token *t, const char *s) { return strlen(s) == t->len && !memcmp(t->text, s, t->len); }
static bool opens(TokenKind k) { return k == TOK_LPAREN || k == TOK_LBRACE || k == TOK_LBRACKET; }
static bool closes(TokenKind k) { return k == TOK_RPAREN || k == TOK_RBRACE || k == TOK_RBRACKET; }

int clack_tree_end(const Token *t, int i) {
    int deep = 0;
    do {
        if (t[i].kind == TOK_EOF) return i;
        if (opens(t[i].kind)) ++deep;
        else if (closes(t[i].kind)) --deep;
        ++i;
    } while (deep > 0);
    return i;
}

/* ---- cfg ---- */
static bool listed(const char *list, const Token *name) {
    for (const char *s = list; s && *s; ) {
        size_t n = strcspn(s, ",");
        if (n == name->len && !memcmp(s, name->text, n)) return true;
        s += n + (s[n] == ',');
    }
    return false;
}
const char *clack_cfg_os(void) {
    const char *target = clack_cfg.target ? clack_cfg.target : clack_default_target();
    if (!strncmp(target, "wasm32", 6)) return strstr(target, "wasi") ? "wasi" : "unknown";
    return strstr(target, "darwin") ? "macos" : strstr(target, "windows") ? "windows" : "linux";
}
static const Package *in_which_package(void);
static bool setting(const Token *key, const Token *value) {
    const char *target = clack_cfg.target ? clack_cfg.target : clack_default_target();
    bool mac = strstr(target, "darwin") != NULL, win = strstr(target, "windows") != NULL;
    if (is_text(key, "feature")) {  /* a package sees its own `default`, and nothing of the project */
        const Package *k = in_which_package();
        return k ? k->features && listed(k->features, value) : !clack_cfg.in_package && listed(clack_cfg.features, value);
    }
    if (is_text(key, "target_os")) return is_text(value, clack_cfg_os());
    if (is_text(key, "target_family")) return is_text(value, !strncmp(target, "wasm32", 6) ? "wasm" : win ? "windows" : "unix");
    if (is_text(key, "target_arch")) return value->len == strcspn(target, "-") && !memcmp(value->text, target, value->len);
    if (is_text(key, "target_vendor")) return is_text(value, mac ? "apple" : win ? "pc" : "unknown");
    if (is_text(key, "target_env")) return is_text(value, strstr(target, "msvc") ? "msvc" : strstr(target, "gnu") ? "gnu" : "");
    if (is_text(key, "target_pointer_width")) return is_text(value, "64");
    if (is_text(key, "target_endian")) return is_text(value, "little");
    return false;
}
bool clack_cfg_holds(const Token *t, int *i) {
    const Token *name = &t[*i];
    if (name->kind == TOK_EOF || closes(name->kind)) return false;
    ++*i;
    if (t[*i].kind == TOK_LPAREN) {
        bool all = is_text(name, "all"), negate = is_text(name, "not"), result = all;
        for (++*i; t[*i].kind != TOK_RPAREN && t[*i].kind != TOK_EOF; ) {
            int before = *i;
            bool one = clack_cfg_holds(t, i);
            result = all ? result && one : result || one;
            if (t[*i].kind == TOK_COMMA || *i == before) ++*i;
        }
        if (t[*i].kind == TOK_RPAREN) ++*i;
        return negate ? !result : (all || is_text(name, "any")) && result;
    }
    if (t[*i].kind == TOK_EQ && t[*i + 1].kind == TOK_STR_LIT) {
        *i += 2;
        return setting(name, &t[*i - 1]);
    }
    if (is_text(name, "true") || is_text(name, "false")) return name->kind == TOK_TRUE;
    if (is_text(name, "test")) return clack_cfg.test && !clack_cfg.in_package;
    if (is_text(name, "debug_assertions")) return !clack_cfg.release;
    bool win = strstr(clack_cfg.target ? clack_cfg.target : clack_default_target(), "windows") != NULL;
    if (is_text(name, "unix")) return !win && strncmp(clack_cfg.target ? clack_cfg.target : "", "wasm32", 6);
    return win && is_text(name, "windows");
}

/* ---- macro_rules ---- */
enum { DEPTH = 8, OUTPUT_LIMIT = 1 << 20 };
typedef struct Bind {
    const Token *name;
    int depth, idx[DEPTH];
    int from, to;
    bool wrap;             /* an expression of more than one token tree stays one thing where it is put */
    struct Bind *next;
} Bind;
typedef struct Expansion {
    Arena *arena;
    const Token *m, *in;   /* the rules and what the macro was called with */
    Bind *binds, *vars;    /* what was matched; what the matcher names, and how deeply */
    TokenList *out;
    ClackRename *renames;
    int serial;
    const char *crate, *error;
} Expansion;

static bool same(const Token *a, const Token *b) { return a->kind == b->kind && a->len == b->len && !memcmp(a->text, b->text, a->len); }
static bool same_name(const Token *a, const Token *b) { return a->len == b->len && !memcmp(a->text, b->text, a->len); }
static bool word_token(const Token *t) { return t->kind == TOK_IDENT || (t->kind >= TOK_FN && t->kind <= TOK_NEW_KW); }

/* Past `<..>` when t[i] is `<`. */
static int angles(const Token *t, int i, int to) {
    int deep = 0;
    while (i < to) {
        TokenKind k = t[i].kind;
        if (opens(k)) { i = clack_tree_end(t, i); continue; }
        if (k == TOK_LT) ++deep; else if (k == TOK_SHL) deep += 2;
        else if (k == TOK_GT) --deep; else if (k == TOK_SHR) deep -= 2;
        ++i;
        if (deep <= 0) break;
    }
    return i;
}
/* Where a fragment of this kind that starts at `a` ends; -1 if there is none. */
static int fragment(const Token *t, const Token *kind, int a, int to, bool *known) {
    *known = true;
    if (is_text(kind, "vis")) {
        if (a < to && t[a].kind == TOK_PUB) return a + 1 < to && t[a + 1].kind == TOK_LPAREN ? clack_tree_end(t, a + 1) : a + 1;
        return a;
    }
    if (a >= to) return -1;
    if (is_text(kind, "tt")) return closes(t[a].kind) ? -1 : clack_tree_end(t, a);
    if (is_text(kind, "ident")) return word_token(&t[a]) && !is_text(&t[a], "_") ? a + 1 : -1;
    if (is_text(kind, "block")) return t[a].kind == TOK_LBRACE ? clack_tree_end(t, a) : -1;
    if (is_text(kind, "literal")) {
        int i = a + (t[a].kind == TOK_MINUS);
        TokenKind k = i < to ? t[i].kind : TOK_EOF;
        return k == TOK_INT_LIT || k == TOK_FLOAT_LIT || k == TOK_STR_LIT || k == TOK_CHAR_LIT || k == TOK_TRUE || k == TOK_FALSE ? i + 1 : -1;
    }
    if (is_text(kind, "item")) {
        for (int i = a; i < to; ) {
            if (t[i].kind == TOK_SEMI) return i + 1;
            if (t[i].kind == TOK_LBRACE) return clack_tree_end(t, i);
            i = clack_tree_end(t, i);
        }
        return -1;
    }
    if (is_text(kind, "meta")) {
        int i = a + 1;
        while (i + 1 < to && t[i].kind == TOK_COLONCOLON) i += 2;
        if (i < to && opens(t[i].kind)) return clack_tree_end(t, i);
        if (i < to && t[i].kind == TOK_EQ) return clack_tree_end(t, i + 1);
        return i;
    }
    bool expr = is_text(kind, "expr") || is_text(kind, "expr_2021") || is_text(kind, "stmt");
    bool type = is_text(kind, "ty") || is_text(kind, "path"), pat = is_text(kind, "pat") || is_text(kind, "pat_param");
    if (!expr && !type && !pat) { *known = false; return -1; }
    int i = a;
    while (i < to) {
        TokenKind k = t[i].kind;
        if (k == TOK_COMMA || k == TOK_SEMI || k == TOK_FATARROW || closes(k)) break;
        if (pat && (k == TOK_EQ || k == TOK_IF || k == TOK_IN || (k == TOK_PIPE && is_text(kind, "pat_param")))) break;
        if (type && (k == TOK_EQ || k == TOK_PIPE || k == TOK_COLON || k == TOK_GT || k == TOK_SHR || k == TOK_AS || (k == TOK_LBRACE && i > a))) break;
        if (type && (k == TOK_LT || k == TOK_SHL)) { i = angles(t, i, to); continue; }
        if (k == TOK_COLONCOLON && i + 1 < to && t[i + 1].kind == TOK_LT) { i = angles(t, i + 1, to); continue; }
        if (expr && k == TOK_AS) {  /* the commas of `as Map<K, V>` are in the type */
            for (++i; i < to && (word_token(&t[i]) || t[i].kind == TOK_COLONCOLON); ++i) {}
            if (i < to && t[i].kind == TOK_LT) i = angles(t, i, to);
            continue;
        }
        if (expr && k == TOK_PIPE) {  /* the commas of `|a, b|` are in the closure */
            TokenKind before = i == a ? TOK_EOF : t[i - 1].kind;
            if (i == a || (before >= TOK_EQ && before <= TOK_CARETEQ) || (i > a && is_text(&t[i - 1], "move"))) {
                for (++i; i < to && t[i].kind != TOK_PIPE; i = clack_tree_end(t, i)) {}
                if (i < to) ++i;
                continue;
            }
        }
        i = clack_tree_end(t, i);
    }
    return i > a ? i : -1;
}

/* `$( .. ) sep? op` at i: where the group ends, the separator, the operator; returns what comes after. */
static int repetition(const Token *t, int i, int *end, const Token **sep, TokenKind *op) {
    int k = clack_tree_end(t, i + 1);
    *end = k - 1;
    *sep = NULL;
    if (t[k].kind != TOK_STAR && t[k].kind != TOK_PLUS && t[k].kind != TOK_QUESTION) *sep = &t[k++];
    else if (t[k].kind == TOK_QUESTION && (t[k + 1].kind == TOK_STAR || t[k + 1].kind == TOK_PLUS)) *sep = &t[k++];
    *op = t[k].kind;
    return k + 1;
}

static bool match(Expansion *x, int i, int j, int *pos, int to, int depth, int *idx) {
    const Token *m = x->m, *in = x->in;
    while (i < j && !x->error) {
        if (m[i].kind == TOK_DOLLAR && m[i + 1].kind == TOK_LPAREN) {
            int end, count = 0;
            const Token *sep; TokenKind op;
            int after = repetition(m, i, &end, &sep, &op);
            if (depth >= DEPTH) { x->error = "a macro pattern repeats too deeply"; return false; }
            for (;;) {
                Bind *kept = x->binds;
                int at = *pos;
                if (count && sep) {
                    if (at >= to || !same(&in[at], sep)) break;
                    ++at;
                }
                int from = at;
                idx[depth] = count;
                if (at >= to || !match(x, i + 2, end, &at, to, depth + 1, idx) || at == from) { x->binds = kept; break; }
                *pos = at;
                ++count;
                if (op == TOK_QUESTION) break;
            }
            if (op == TOK_PLUS && !count) return false;
            i = after;
            continue;
        }
        if (m[i].kind == TOK_DOLLAR && i + 3 < j && word_token(&m[i + 1]) && m[i + 2].kind == TOK_COLON) {
            bool known;
            int end = fragment(in, &m[i + 3], *pos, to, &known);
            if (!known) { x->error = "a macro pattern asks for a kind of fragment that is not known: ident, expr, literal, ty, tt, pat, block, stmt, path, vis, meta and item are"; return false; }
            if (end < 0) return false;
            Bind *b = arena_alloc(x->arena, sizeof(*b));
            *b = (Bind){.name = &m[i + 1], .depth = depth, .from = *pos, .to = end, .next = x->binds};
            memcpy(b->idx, idx, sizeof(b->idx));
            b->wrap = (is_text(&m[i + 3], "expr") || is_text(&m[i + 3], "expr_2021")) && end > *pos && clack_tree_end(in, *pos) < end;
            x->binds = b;
            *pos = end;
            i += 4;
            continue;
        }
        if (*pos >= to) return false;
        if (opens(m[i].kind)) {
            if (in[*pos].kind != m[i].kind) return false;
            int mine = clack_tree_end(m, i), theirs = clack_tree_end(in, *pos), at = *pos + 1;
            if (!match(x, i + 1, mine - 1, &at, theirs - 1, depth, idx) || at != theirs - 1) return false;
            *pos = theirs;
            i = mine;
            continue;
        }
        if (!same(&m[i], &in[*pos])) return false;
        ++i; ++*pos;
    }
    return !x->error;
}

static void declared(Expansion *x, int i, int j, int depth) {
    const Token *m = x->m;
    for (; i < j; ++i) {
        if (m[i].kind == TOK_DOLLAR && m[i + 1].kind == TOK_LPAREN) {
            int end; const Token *sep; TokenKind op;
            int after = repetition(m, i, &end, &sep, &op);
            declared(x, i + 2, end, depth + 1);
            i = after - 1;
        } else if (m[i].kind == TOK_DOLLAR && i + 3 < j && m[i + 2].kind == TOK_COLON) {
            Bind *v = arena_alloc(x->arena, sizeof(*v));
            *v = (Bind){.name = &m[i + 1], .depth = depth, .next = x->vars};
            x->vars = v;
            i += 3;
        }
    }
}
static const Bind *var(const Expansion *x, const Token *name) {
    for (const Bind *v = x->vars; v; v = v->next) if (same_name(v->name, name)) return v;
    return NULL;
}

static void put(Expansion *x, Token t) {
    TokenList *out = x->out;
    if (out->count == out->cap) {
        if (out->cap >= OUTPUT_LIMIT) { x->error = "a macro gives too many tokens"; return; }
        int cap = out->cap ? 2 * out->cap : 64;
        Token *items = arena_alloc(x->arena, (size_t)cap * sizeof(*items));
        if (out->count) memcpy(items, out->items, (size_t)out->count * sizeof(*items));
        out->items = items; out->cap = cap;
    }
    out->items[out->count++] = t;
}
enum { MARKED = 1 };
static void put_mark(Expansion *x, TokenKind kind, Span at) {
    const char *s = token_kind_name(kind);
    put(x, (Token){.kind = kind, .span = at, .text = s, .len = strlen(s), .int_val = MARKED});  /* no `(` of the program: `stringify!` leaves it out */
}

/* A variable that the macro's own text makes must not take the place of one of the caller's, nor the other way round. */
static void made_name(Expansion *x, const Token *m, int i) {
    const Token *t = &m[i];
    TokenKind next = m[i + 1].kind;
    if (t->kind != TOK_IDENT || m[i - 1].kind == TOK_DOLLAR || next == TOK_LPAREN || next == TOK_COLONCOLON || next == TOK_LBRACE ||
        next == TOK_BANG || m[i - 1].kind == TOK_COLONCOLON || is_text(t, "_") || (*t->text >= 'A' && *t->text <= 'Z')) return;
    for (ClackRename *r = x->renames; r; r = r->next) if (strlen(r->from) == t->len && !memcmp(r->from, t->text, t->len)) return;
    ClackRename *r = arena_alloc(x->arena, sizeof(*r));
    char *to = arena_alloc(x->arena, t->len + 24);
    snprintf(to, t->len + 24, "%.*s__m%d", (int)t->len, t->text, x->serial);
    *r = (ClackRename){.from = arena_strndup(x->arena, t->text, t->len), .to = to, .serial = x->serial, .next = x->renames};
    x->renames = r;
}
static void made_names(Expansion *x, int from, int to) {
    const Token *m = x->m;
    for (int i = from; i < to; ++i) {
        if (m[i].kind == TOK_LET || m[i].kind == TOK_FOR) {
            for (int j = i + 1; j < to && m[j].kind != TOK_EQ && m[j].kind != TOK_COLON && m[j].kind != TOK_IN && m[j].kind != TOK_SEMI; ++j) made_name(x, m, j);
        } else if (m[i].kind == TOK_FATARROW) {
            int deep = 0;
            for (int j = i - 1; j > from; --j) {
                TokenKind k = m[j].kind;
                if (k == TOK_RPAREN) ++deep;
                else if (k == TOK_LPAREN) --deep;
                else if (!deep && (k == TOK_COMMA || k == TOK_LBRACE || k == TOK_RBRACE)) break;
                made_name(x, m, j);
            }
        }
    }
}

static void transcribe(Expansion *x, int i, int j, int depth, int *idx) {
    const Token *m = x->m;
    for (; i < j && !x->error; ++i) {
        const Token *t = &m[i];
        if (t->kind == TOK_DOLLAR && i + 1 < j && m[i + 1].kind == TOK_LPAREN) {
            int end, count = -1;
            const Token *sep; TokenKind op;
            int after = repetition(m, i, &end, &sep, &op);
            for (int k = i + 2; k < end; ++k) {
                if (m[k].kind != TOK_DOLLAR || !word_token(&m[k + 1])) continue;
                const Bind *v = var(x, &m[k + 1]);
                if (!v || v->depth <= depth) continue;
                int n = 0;
                for (const Bind *b = x->binds; b; b = b->next)
                    if (same_name(b->name, v->name) && !memcmp(b->idx, idx, (size_t)depth * sizeof(int)) && b->idx[depth] >= n) n = b->idx[depth] + 1;
                if (count >= 0 && n != count && v->depth == depth + 1) { x->error = "two fragments in one repetition of a macro were matched different numbers of times"; return; }
                if (n > count) count = n;
            }
            if (count < 0) { x->error = "a macro repeats text in which no fragment repeats"; return; }
            for (int c = 0; c < count && !x->error; ++c) {
                if (c && sep) put(x, *sep);
                idx[depth] = c;
                transcribe(x, i + 2, end, depth + 1, idx);
                if (x->out->count >= OUTPUT_LIMIT) x->error = "a macro gives too many tokens";
            }
            idx[depth] = 0;
            i = after - 1;
            continue;
        }
        if (t->kind == TOK_DOLLAR && i + 1 < j) {
            const Token *name = &m[i + 1];
            if (name->kind == TOK_DOLLAR) { put(x, *name); ++i; continue; }
            if (is_text(name, "crate")) { Token to = *name; if (x->crate) { to.text = x->crate; to.len = strlen(x->crate); } put(x, to); ++i; continue; }
            const Bind *v = word_token(name) ? var(x, name) : NULL;
            if (v) {
                if (v->depth > depth) { x->error = "a fragment that repeats is used outside a repetition"; return; }
                const Bind *b = x->binds;
                while (b && !(same_name(b->name, name) && !memcmp(b->idx, idx, (size_t)v->depth * sizeof(int)))) b = b->next;
                if (!b) { x->error = "a fragment of a macro has no match here"; return; }
                if (b->wrap) put_mark(x, TOK_LPAREN, x->in[b->from].span);
                for (int k = b->from; k < b->to; ++k) put(x, x->in[k]);
                if (b->wrap) put_mark(x, TOK_RPAREN, x->in[b->to - 1].span);
                ++i;
                continue;
            }
        }
        Token out = *t;
        if (t->kind == TOK_STR_LIT) out.int_val = x->serial;  /* `{name}` in it means the macro's own `name` */
        if (t->kind == TOK_IDENT && m[i - 1].kind != TOK_DOT && m[i - 1].kind != TOK_COLONCOLON && m[i + 1].kind != TOK_COLONCOLON && m[i + 1].kind != TOK_LPAREN &&
            !(m[i + 1].kind == TOK_COLON && (m[i - 1].kind == TOK_LBRACE || m[i - 1].kind == TOK_COMMA)))
            for (const ClackRename *r = x->renames; r; r = r->next) if (is_text(t, r->from)) { out.text = r->to; out.len = strlen(r->to); break; }
        put(x, out);
    }
}

const char *clack_macro_expand(Arena *arena, const ClackMacro *macro, const Token *in, int from, int to,
                               int serial, TokenList *out, ClackRename **renames) {
    Expansion x = {.arena = arena, .m = macro->tokens, .in = in, .out = out, .serial = serial, .crate = macro->crate};
    *out = (TokenList){0};
    for (int i = macro->from; i < macro->to && !x.error; ) {
        if (!opens(x.m[i].kind)) return "a rule of macro_rules! is `(pattern) => { text };`";
        int matcher = clack_tree_end(x.m, i);
        if (x.m[matcher].kind != TOK_FATARROW || !opens(x.m[matcher + 1].kind)) return "a rule of macro_rules! is `(pattern) => { text };`";
        int end = clack_tree_end(x.m, matcher + 1), pos = from, idx[DEPTH] = {0};
        x.binds = x.vars = NULL;
        if (match(&x, i + 1, matcher - 1, &pos, to, 0, idx) && pos == to) {
            declared(&x, i + 1, matcher - 1, 0);
            made_names(&x, matcher + 2, end - 1);
            transcribe(&x, matcher + 2, end - 1, 0, idx);
            Span at = x.m[end - 1].span;
            put(&x, (Token){.kind = TOK_EOF, .span = at, .text = "", .len = 0});
            *renames = x.renames;
            return x.error;
        }
        i = end + (x.m[end].kind == TOK_SEMI);
    }
    return x.error ? x.error : "no rule of this macro matches what it is given";
}

/* ---- Macros of other files ---- */
typedef struct Uses { int file; TokenList list; struct Uses *next; } Uses;
typedef struct Export { int package; ClackMacro *macro; struct Export *next; } Export;
static struct { Arena *arena; SourceSet *ss; const PackageSet *packages; const char *entry; Export *all; bool *seen; Uses *uses; } exports;
void clack_exports_of(Arena *arena, SourceSet *ss, const PackageSet *packages, const char *entry) {
    size_t n = sizeof(bool) * (size_t)(packages && packages->n ? packages->n : 1);
    exports.arena = arena; exports.ss = ss; exports.packages = packages; exports.entry = entry; exports.all = NULL; exports.uses = NULL;
    exports.seen = memset(arena_alloc(arena, n), 0, n);
}
static int file_of(const char *path, bool bundled) {
    for (int i = 0; i < exports.ss->count; ++i) if (!strcmp(exports.ss->files[i].path, path)) return i;
    return !bundled && clack_file_exists(path) ? sourceset_load(exports.ss, path) : -1;
}
/* What the file has for others, and the files of its modules. `dir`: the folder these are in. `all`: `#[macro_use]` stands before its `mod`. */
static void exports_in(int package, int file, const char *dir, bool all, int depth) {
    TokenList list = {0}; DiagList unsaid = {0};  /* what is wrong with the file is said when it is read */
    const SourceFile *sf = &exports.ss->files[file];
    bool ok = depth < 32 && clack_lex(exports.arena, sf, sf->is_rust_dialect, &list, &unsaid), exported = false, uses = false, built = true;
    diag_free(&unsaid);
    for (int i = 0; ok && i < list.count; ++i) {
        const Token *t = &list.items[i];
        if (t->kind == TOK_HASH && t[1].kind == TOK_LBRACKET) {
            int at = i + 4;
            exported |= is_text(&t[2], "macro_export"); uses |= is_text(&t[2], "macro_use");
            if (is_text(&t[2], "cfg") && t[3].kind == TOK_LPAREN && !clack_cfg_holds(list.items, &at)) built = false;
            i = clack_tree_end(list.items, i + 1) - 1;
            continue;
        }
        if (t->kind == TOK_IDENT && is_text(t, "macro_rules") && t[1].kind == TOK_BANG && t[2].kind == TOK_IDENT && opens(t[3].kind)) {
            int end = clack_tree_end(list.items, i + 3), n = end - i - 3;
            if (built && (exported || all)) {
                Token *copy = arena_alloc(exports.arena, sizeof(Token) * (size_t)n); memcpy(copy, &t[3], sizeof(Token) * (size_t)n);
                ClackMacro *m = arena_alloc(exports.arena, sizeof(*m)); Export *e = arena_alloc(exports.arena, sizeof(*e));
                *m = (ClackMacro){.name = arena_strndup(exports.arena, t[2].text, t[2].len), .tokens = copy, .from = 1, .to = n - 1};
                *e = (Export){package, m, exports.all}; exports.all = e;
            }
            i = end - 1;
        } else if (t->kind == TOK_MOD && t[1].kind == TOK_IDENT && t[2].kind == TOK_SEMI && built) {
            static const char *const suffix[] = {".clack", ".cl", ".rt", ".rs", "/mod.clack", "/mod.cl", "/mod.rs"};
            char base[4096], path[4096], name[256]; int id = -1;
            snprintf(name, sizeof(name), "%.*s", (int)t[1].len, t[1].text);
            clack_path_join_buf(dir, name, base, sizeof(base));
            for (int k = 0; k < 7 && id < 0; ++k) if (snprintf(path, sizeof(path), "%s%s", base, suffix[k]) < (int)sizeof(path)) id = file_of(path, package && exports.packages->v[package].bundle);
            if (id >= 0) exports_in(package, id, base, all || uses, depth + 1);
        }
        if (t->kind == TOK_PUB && t[1].kind == TOK_LPAREN) i = clack_tree_end(list.items, i + 1) - 1;
        if (t->kind != TOK_PUB) { exported = uses = false; built = true; }
    }
    clack_token_list_free(&list);
}
const ClackMacro *clack_exported(Arena *arena, const char *alias, const char *name) {
    if (!exports.ss) return NULL;
    int from = clack_cfg.package, of = -1; const PackageSet *set = exports.packages; bool own = !strcmp(alias, "crate");
    if (from && (!set || from >= set->n)) return NULL;  /* what the compiler adds itself */
    if (own) of = from;
    else if (set && from < set->n) for (int i = 0; i < set->v[from].use_count; ++i) if (!strcmp(set->v[from].uses[i].alias, alias)) of = set->v[from].uses[i].to;
    if (of < 0 || (of && of >= set->n)) return NULL;
    if (!exports.seen[of]) {
        exports.seen[of] = true;
        char dir[4096]; const char *entry = of ? set->v[of].entry : exports.entry;
        if (!of) clack_dirname(entry, dir, sizeof(dir));
        int id = file_of(entry, of && set->v[of].bundle);
        if (id >= 0) exports_in(of, id, of ? set->v[of].dir : dir, false, 0);
    }
    for (const Export *e = exports.all; e; e = e->next) if (e->package == of && !strcmp(e->macro->name, name)) {
        ClackMacro *m = arena_alloc(arena, sizeof(*m)); *m = *e->macro;
        m->crate = own ? NULL : arena_strdup(arena, alias);
        return m;
    }
    return NULL;
}

/* The `use` lines of a file that was read before, for what `use super::*` finds there. */
static const TokenList *uses_in(int file) {
    for (const Uses *u = exports.uses; u; u = u->next) if (u->file == file) return &u->list;
    TokenList list = {0}; DiagList unsaid = {0}; const SourceFile *sf = &exports.ss->files[file];
    Uses *u = arena_alloc(exports.arena, sizeof(*u)); *u = (Uses){.file = file, .next = exports.uses}; exports.uses = u;
    if (clack_lex(exports.arena, sf, sf->is_rust_dialect, &list, &unsaid) && list.count) {
        u->list.items = arena_alloc(exports.arena, sizeof(Token) * (size_t)list.count);
        for (int i = 0; i < list.count; ++i) for (bool in = list.items[i].kind == TOK_USE; in && i < list.count; ++i) { u->list.items[u->list.count++] = list.items[i]; if (list.items[i].kind == TOK_SEMI) break; }
    }
    diag_free(&unsaid); clack_token_list_free(&list);
    return &u->list;
}
/* The file of the module `name` in the folder `dir`, of those that were read. */
static int module_file(const char *dir, const char *name) {
    static const char *const suffix[] = {".clack", ".cl", ".rt", ".rs", "/mod.clack", "/mod.cl", "/mod.rs"};
    char base[4096], path[4096]; clack_path_join_buf(dir, name, base, sizeof(base));
    for (int k = 0; k < 7; ++k) if (snprintf(path, sizeof(path), "%s%s", base, suffix[k]) < (int)sizeof(path)) for (int i = 0; i < exports.ss->count; ++i) if (!strcmp(exports.ss->files[i].path, path)) return i;
    return -1;
}
static const char *file_part(const char *path) { const char *at = path; for (const char *c = path; *c; ++c) if (*c == '/' || *c == '\\') at = c + 1; return at; }
static int entry_file(void) {
    int from = clack_cfg.package; const char *entry = from ? exports.packages->v[from].entry : exports.entry;
    for (int i = 0; i < exports.ss->count; ++i) if (!strcmp(exports.ss->files[i].path, entry)) return i;
    return -1;
}
/* The file of the module that `file` stands in: `a/b.clack` is one of `a.clack`, and the rest are of the entry. */
static int file_above(int file) {
    char dir[4096], up[4096]; const char *path = exports.ss->files[file].path, *name;
    clack_dirname(path, dir, sizeof(dir));
    if (!strncmp(file_part(path), "mod.", 4)) { snprintf(up, sizeof(up), "%s", dir); clack_dirname(up, dir, sizeof(dir)); }
    name = file_part(dir); clack_dirname(dir, up, sizeof(up));
    int of = module_file(up, name); return of >= 0 && of != file ? of : entry_file();
}
static const ClackMacro *used_in(Arena *arena, const TokenList *file, int file_id, const char *n, int depth) {
    const Token *t = file->items; bool usual = exports.ss && file_id >= 0 && file_id < exports.ss->count && !(clack_cfg.package && (!exports.packages || clack_cfg.package >= exports.packages->n));
    for (int i = 0; i + 3 < file->count; ++i) {
        if (t[i].kind != TOK_USE) continue;
        int from = i + 1 + (t[i + 1].kind == TOK_COLONCOLON), end = from;
        while (end < file->count && t[end].kind != TOK_SEMI && t[end].kind != TOK_EOF) ++end;
        i = end;
        if (t[from + 1].kind != TOK_COLONCOLON) continue;
        const char *of = arena_strndup(arena, t[from].text, t[from].len), *is = NULL;
        for (int k = from + 2; k < end && !is; ++k) {
            if (t[k].kind == TOK_STAR) is = n;
            if (!is_text(&t[k], n) || t[k + 1].kind == TOK_AS || t[k + 1].kind == TOK_COLONCOLON) continue;
            is = t[k - 1].kind == TOK_AS && k > from + 3 ? arena_strndup(arena, t[k - 2].text, t[k - 2].len) : n;
        }
        if (!is) continue;
        const ClackMacro *m = clack_exported(arena, of, is);
        if (m) return m;
        /* A module of this program: what that one uses. */
        if (!usual || depth > 8) continue;
        int at = !strcmp(of, "super") ? file_above(file_id) : !strcmp(of, "crate") ? entry_file() : !strcmp(of, "self") ? file_id : -1, k = from + 2;
        for (; at >= 0 && k + 1 < end && t[k + 1].kind == TOK_COLONCOLON; k += 2) {
            if (is_text(&t[k], "super")) { at = file_above(at); continue; }
            const char *name = arena_strndup(arena, t[k].text, t[k].len), *path = exports.ss->files[at].path; char dir[4096], in[4096];
            clack_dirname(path, dir, sizeof(dir)); snprintf(in, sizeof(in), "%s", file_part(path)); char *dot = strrchr(in, '.'); if (dot) *dot = 0;
            if (at != entry_file() && strcmp(in, "mod")) { char below[4096]; clack_path_join_buf(dir, in, below, sizeof(below)); snprintf(dir, sizeof(dir), "%s", below); }
            at = module_file(dir, name);
        }
        if (at >= 0 && at != file_id && (m = used_in(arena, uses_in(at), at, is, depth + 1))) return m;
    }
    return NULL;
}
/* `use a::{name, b as c};` in this file: the macro of another package or module that `name` is here, or in a module that `use super::*` and its like name. */
const ClackMacro *clack_macro_used(Arena *arena, const TokenList *file, int file_id, const char *name) {
    const ClackMacro *m = used_in(arena, file, file_id, name, 0);
    return m ? m : clack_exported(arena, "crate", name);
}

/* ---- Macros that give a constant ---- */
char *clack_stringify(Arena *arena, const Token *t, int from, int to) {
    StrBuf sb = {0}; const Token *last = NULL;
    for (int i = from; i < to; ++i) {
        if ((t[i].kind == TOK_LPAREN || t[i].kind == TOK_RPAREN) && t[i].int_val == MARKED) continue;
        if (last && t[i].span.start != last->span.end) sb_push_char(&sb, ' ');
        last = &t[i];
        const SourceFile *of = exports.ss && t[i].span.file_id >= 0 && t[i].span.file_id < exports.ss->count ? &exports.ss->files[t[i].span.file_id] : NULL;
        bool quoted = t[i].kind == TOK_STR_LIT || t[i].kind == TOK_CHAR_LIT || (of && of->data && (size_t)t[i].span.start + 1 < of->len && !strncmp(of->data + t[i].span.start, "b'", 2));
        if (quoted && of && of->data && t[i].span.start < t[i].span.end && (size_t)t[i].span.end <= of->len) sb_push_len(&sb, of->data + t[i].span.start, (size_t)(t[i].span.end - t[i].span.start));  /* as it is written */
        else if (t[i].kind == TOK_STR_LIT) sb_push_json_str(&sb, arena_strndup(arena, t[i].text, t[i].len));
        else if (t[i].kind == TOK_CHAR_LIT) { sb_push_char(&sb, '\''); sb_push_len(&sb, t[i].text, t[i].len); sb_push_char(&sb, '\''); }
        else sb_push_len(&sb, t[i].text, t[i].len);
    }
    char *s = arena_strndup(arena, sb.data ? sb.data : "", sb.len);
    sb_free(&sb);
    return s;
}

/* The words of one token, as the program has them. */
static void push_token(StrBuf *sb, Arena *arena, const Token *t) {
    const SourceFile *of = exports.ss && t->span.file_id >= 0 && t->span.file_id < exports.ss->count ? &exports.ss->files[t->span.file_id] : NULL;
    bool there = of && of->data && t->span.start < t->span.end && (size_t)t->span.end <= of->len;
    bool quoted = t->kind == TOK_STR_LIT || t->kind == TOK_CHAR_LIT || (there && (size_t)t->span.start + 1 < of->len && !strncmp(of->data + t->span.start, "b'", 2));
    if (quoted && there) sb_push_len(sb, of->data + t->span.start, (size_t)(t->span.end - t->span.start));
    else if (t->kind == TOK_STR_LIT) sb_push_json_str(sb, arena_strndup(arena, t->text, t->len));
    else if (t->kind == TOK_CHAR_LIT) { sb_push_char(sb, '\''); sb_push_len(sb, t->text, t->len); sb_push_char(sb, '\''); }
    else sb_push_len(sb, t->text, t->len);
}
static bool ends_value(TokenKind k) {
    return k == TOK_IDENT || (k >= TOK_INT_LIT && k <= TOK_STR_LIT) || k == TOK_CHAR_LIT || k == TOK_TRUE || k == TOK_FALSE || k == TOK_SELF_LOWER || k == TOK_SELF_UPPER ||
        (k >= TOK_REQUIRES && k <= TOK_NEW_KW) || k == TOK_RPAREN || k == TOK_RBRACKET || k == TOK_RBRACE || k == TOK_QUESTION;
}
/* An expression as rustc writes it in `assertion failed: ..`: on one line, with its own spaces around what joins two values. */
char *clack_as_written(Arena *arena, const Token *t, int from, int to) {
    StrBuf sb = {0}; const Token *a = NULL;
    int types = 0, raw = 0; bool params = false, binary = false, prefix = false, tight_ = false, ended = false;  /* open `<` of `::<`; between the `|` of a closure; what the last token was */
    for (int i = from; i < to; ++i) {
        const Token *b = &t[i];
        if ((b->kind == TOK_LPAREN || b->kind == TOK_RPAREN) && b->int_val == MARKED) continue;
        bool same = a && a->span.file_id == b->span.file_id, gap = a && (!same || b->span.start != a->span.end), broken = same && b->span.line != a->span.line, after = a && !binary && !prefix && ends_value(a->kind);
        if (b->kind == TOK_COMMA && i + 1 < to && t[i + 1].span.line != b->span.line && (t[i + 1].kind == TOK_RPAREN || t[i + 1].kind == TOK_RBRACKET || t[i + 1].kind == TOK_RBRACE)) continue;  /* the last one of a list on lines of its own */
        bool joins = false, unary = false, opens = false, closes = false, tight = false;
        if (b->kind == TOK_LT && a && (a->kind == TOK_COLONCOLON || types)) { ++types; opens = true; }
        else if (types && (b->kind == TOK_GT || b->kind == TOK_SHR)) { types -= b->kind == TOK_SHR && types > 1 ? 2 : 1; closes = true; }
        else if (b->kind == TOK_PIPE) { if (params) { params = false; closes = true; } else if (after) joins = true; else { params = true; opens = true; } }
        else if (types && (b->kind == TOK_AMP || b->kind == TOK_STAR)) unary = true;
        else if (b->kind == TOK_AMP || b->kind == TOK_STAR || b->kind == TOK_MINUS || b->kind == TOK_ANDAND) { if (after) joins = true; else unary = true; }
        else if (b->kind == TOK_BANG) { if (a && a->kind == TOK_IDENT && !gap) tight = true; else unary = true; }
        else if (b->kind == TOK_OROR) joins = after;
        else joins = b->kind == TOK_ARROW || b->kind == TOK_FATARROW || (b->kind >= TOK_PLUS && b->kind <= TOK_SHREQ && b->kind != TOK_TILDE);
        bool space = gap;
        /* What a macro is given is no expression yet: there the program's own spaces stay. */
        if (raw || (tight_ && (b->kind == TOK_LPAREN || b->kind == TOK_LBRACKET || b->kind == TOK_LBRACE))) {
            if (raw ? gap : b->kind == TOK_LBRACE) sb_push_char(&sb, ' ');
            raw += b->kind == TOK_LPAREN || b->kind == TOK_LBRACKET || b->kind == TOK_LBRACE ? 1 : b->kind == TOK_RPAREN || b->kind == TOK_RBRACKET || b->kind == TOK_RBRACE ? -1 : 0;
            push_token(&sb, arena, b); a = b; binary = prefix = tight_ = params = ended = false; types = 0;
            continue;
        }
        if (!a) space = false;
        else if (a->kind == TOK_COMMA || a->kind == TOK_SEMI || ended) space = true;
        else if (b->kind == TOK_COMMA || b->kind == TOK_SEMI || b->kind == TOK_DOT || b->kind == TOK_QUESTION || b->kind == TOK_RPAREN || b->kind == TOK_RBRACKET || b->kind == TOK_COLON || b->kind == TOK_COLONCOLON) space = false;
        else if (a->kind == TOK_LPAREN || a->kind == TOK_LBRACKET || a->kind == TOK_DOT || a->kind == TOK_COLONCOLON || prefix || tight) space = false;
        else if (b->kind == TOK_RBRACE || a->kind == TOK_LBRACE) space = !(a->kind == TOK_LBRACE && b->kind == TOK_RBRACE);
        else if (a->kind == TOK_DOTDOT || a->kind == TOK_DOTDOTEQ || b->kind == TOK_DOTDOT || b->kind == TOK_DOTDOTEQ) space = false;
        else if (binary || joins || a->kind == TOK_COLON) space = true;
        else if (closes || (opens && b->kind == TOK_LT)) space = false;
        else if ((b->kind == TOK_LPAREN || b->kind == TOK_LBRACKET) && after && !broken) space = false;
        if (space) sb_push_char(&sb, ' ');
        push_token(&sb, arena, b);
        a = b; binary = joins; prefix = unary || opens; tight_ = tight; ended = closes && b->kind == TOK_PIPE;
    }
    char *s = arena_strndup(arena, sb.data ? sb.data : "", sb.len);
    sb_free(&sb);
    return s;
}

static Expr *node(Arena *a, ExprKind kind, Span at) {
    Expr *e = arena_alloc(a, sizeof(*e));
    e->kind = kind;
    e->span = at;
    return e;
}
static Expr *text_expr(Arena *a, const char *s, size_t n, Span at) {
    Expr *e = node(a, EXPR_STR, at);
    e->str_val = arena_strndup(a, s, n);
    e->str_len = n;
    return e;
}
static const Package *in_which_package(void) {
    const PackageSet *set = exports.packages;
    return set && clack_cfg.package > 0 && clack_cfg.package < set->n ? &set->v[clack_cfg.package] : NULL;
}
static const char *from_project(const char *name) {
    const Package *k = in_which_package();
    if (k) {
        if (!strcmp(name, "CARGO_PKG_NAME")) return k->name;
        if (!strcmp(name, "CARGO_PKG_VERSION")) return k->says_version ? k->says_version : "0.0.0";
        if (!strcmp(name, "CARGO_MANIFEST_DIR") && k->root) return k->root;
    }
    if (!strcmp(name, "CARGO_PKG_NAME")) return clack_cfg.pkg_name;
    if (!strcmp(name, "CARGO_PKG_VERSION")) return clack_cfg.pkg_version;
    if (!strcmp(name, "CARGO_MANIFEST_DIR")) return clack_cfg.pkg_dir;
    return NULL;
}
/* What `include_str!` in a `concat!` reads: elsewhere the code generator reads it. */
static Expr *included(Arena *a, Expr *e) {
    if (e->kind != EXPR_MACRO_CALL || strcmp(e->method_name, "include_str") || e->arg_count != 1 || e->args[0]->kind != EXPR_STR || !clack_cfg.file) return e;
    const char *path = e->args[0]->str_val;
    char dir[4096], joined_path[8192];
    if (*path != '/' && *path != '\\' && !(*path && path[1] == ':')) {
        clack_dirname(clack_cfg.file, dir, sizeof(dir));
        clack_path_join_buf(dir, path, joined_path, sizeof(joined_path));
        path = joined_path;
    }
    size_t len = 0;
    char *data = clack_read_file_all(path, &len);
    if (!data) return e;
    Expr *r = text_expr(a, data, len, e->span);
    free(data);
    return r;
}
/* One part of `concat!`. */
static bool joined(StrBuf *sb, const Expr *e) {
    bool minus = e->kind == EXPR_UNARY && e->op == TOK_MINUS;
    if (minus) { sb_push_char(sb, '-'); e = e->rhs; }
    if (e->kind == EXPR_INT) { sb_printf(sb, "%llu", (unsigned long long)e->int_val); return true; }
    if (e->kind == EXPR_FLOAT) {
        char s[40];
        for (int digits = 1; digits <= 17; ++digits) {
            snprintf(s, sizeof(s), "%.*g", digits, e->float_val);
            if (strtod(s, NULL) == e->float_val) break;
        }
        sb_push_str(sb, s);
        return true;
    }
    if (minus) return false;
    if (e->kind == EXPR_BOOL) { sb_push_str(sb, e->bool_val ? "true" : "false"); return true; }
    if (e->kind == EXPR_STR || e->kind == EXPR_CHAR) { sb_push_len(sb, e->str_val, e->str_len); return true; }
    return false;
}

/* A macro whose value is known once its arguments are read. `at` is where it was called. Returns `e` if it is none of these. */
Expr *clack_builtin(Arena *a, Expr *e, Span at, const char **error) {
    const char *n = e->method_name;
    if (!strcmp(n, "line") || !strcmp(n, "column")) {
        Expr *r = node(a, EXPR_INT, e->span);
        r->int_val = *n == 'l' ? at.line : at.col;
        r->num_suffix = "u32";
        return r;
    }
    if (!strcmp(n, "concat")) {
        StrBuf sb = {0};
        for (int i = 0; i < e->arg_count; ++i) if (!joined(&sb, included(a, e->args[i]))) *error = "concat! joins literals only";
        Expr *r = text_expr(a, sb.data ? sb.data : "", sb.len, e->span);
        sb_free(&sb);
        return r;
    }
    if (!strcmp(n, "env") || !strcmp(n, "option_env")) {
        if (!e->arg_count || e->args[0]->kind != EXPR_STR) { *error = "env! takes the name of a variable as a string"; return e; }
        const char *value = getenv(e->args[0]->str_val);
        if (!value) value = from_project(e->args[0]->str_val);
        clack_cfg.read_outside = true; clack_slice_outside("env", e->args[0]->str_val, true);
        if (*n == 'e') {
            if (!value) { *error = e->arg_count > 1 && e->args[1]->kind == EXPR_STR ? e->args[1]->str_val : "env!: this environment variable is not set when the program is built"; return e; }
            return text_expr(a, value, strlen(value), e->span);
        }
        Expr *callee = node(a, EXPR_IDENT, e->span);
        callee->str_val = value ? "Some" : "None";
        if (!value) return callee;
        Expr *r = node(a, EXPR_CALL, e->span);
        r->callee = callee;
        r->args = arena_alloc(a, sizeof(Expr *));
        r->args[r->arg_count++] = text_expr(a, value, strlen(value), e->span);
        return r;
    }
    if (!strcmp(n, "compile_error")) {
        *error = e->arg_count && e->args[0]->kind == EXPR_STR ? e->args[0]->str_val : "compile_error!";
        return e;
    }
    if (!strcmp(n, "include_str")) clack_cfg.read_outside = true;
    if (!strcmp(n, "include_bytes")) {
        clack_cfg.read_outside = true;
        e->method_name = "include_str";
        if (e->callee) e->callee->str_val = "include_str";
        e->str_val = "include_str";
        Expr *r = node(a, EXPR_METHOD_CALL, e->span);
        r->callee = e;
        r->method_name = r->str_val = "as_bytes";
        return r;
    }
    return e;
}
