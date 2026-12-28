/* Clack Stage-0 recursive descent parser. Expressions use Pratt binding powers.
 * Tokens are read-only. All AST storage, including names, belongs to the arena. */
#include "clack.h"
#include <ctype.h>
#include <limits.h>
#include <setjmp.h>

#define NEW(p, T) ((T *)arena_alloc((p)->arena, sizeof(T)))
/* Lists in the public AST have a length but no capacity. Grow at powers of 2. */
/* `c.to_uppercase()`, whose letters are gone through one by one in Rust. */
static bool cased(const Expr *e) { return e && e->kind == EXPR_METHOD_CALL && !e->arg_count && e->method_name && (!strcmp(e->method_name, "to_uppercase") || !strcmp(e->method_name, "to_lowercase")); }
static void *grow(Arena *arena, void *old, int count, size_t width) {
    if (count && (count & (count - 1))) return old;
    if (count > INT_MAX/2 || (size_t)count > SIZE_MAX / 2 / width) abort();
    void *items = arena_alloc(arena, (count ? 2 * (size_t)count : 1) * width);
    if (count) memcpy(items, old, (size_t)count * width);
    return items;
}
#define APPEND(p, list, count, value) do { \
    (list) = grow((p)->arena, (list), (count), sizeof(*(list))); \
    (list)[(count)] = (value); \
    ++(count); \
} while (0)

#define APPENDTO(arena, list, count, value) do { (list) = grow((arena), (list), (count), sizeof(*(list))); (list)[(count)] = (value); ++(count); } while (0)
/* The names a `use` gives, and what each stands for: `a::{b, c as d}` gives b for a::b and d for a::c. */
typedef struct Leaf { const char *name, *path; struct Leaf *next; } Leaf;
/* The items that stand in a function: each has a name of its own in the module, and `name` where it was written. So has what a
 * `use` in a function brings in (`path`), where the file gives that name to something else, too. */
typedef struct Inner {
    struct Inner *up;
    const char *name;
    char *known;
    const char *path;
    bool constant;  /* a `const`: in a pattern it is its value */
} Inner;
typedef struct TypeParam { struct TypeParam *up; const char *name; bool lasts; /* `T: 'static` */ } TypeParam;
typedef struct Parser {
    TypeParam *params, *lifetimes;  /* those that are known here */
    Arena *arena;
    DiagList *diags;
    ModuleAst *module;
    const TokenList *tokens, *file;  /* `file`: all of the file, also where the tokens of a macro are read */
    int pos, depth;
    Span previous;
    uint32_t prev_end_line;
    Token split;
    bool has_split;
    Inner *inner;
    int inner_count;
    Leaf *of_c; const TokenList *of_c_in;    /* the variables of C that these tokens declare */
    Leaf *given; const TokenList *given_in;  /* every name that a `use` or an item gives in these tokens */
    int exits, lifted;  /* `?` and `return` seen; task bodies and temporaries made */
    int arms;           /* the join! or select! whose arms are made */
    Item ***items;    /* where the items of the module being read go, also those that stand in a function */
    int *item_count;
    jmp_buf recovery;
    ClackMacro *macros;     /* the macro_rules! that can be called here */
    ClackRename *renames;   /* what expansions have named apart */
    Span call;              /* where the outermost macro being expanded was called */
    int expanding, expansions;
    int including;          /* how many of those only read another file: what is written there has a line of its own */
    bool gone;              /* `#![cfg(..)]` leaves the file out */
    int in_unsafe;  /* how many `unsafe` blocks are open */
    struct Closure_ { const char *name; struct Closure_ *up; } *closures;  /* the names that closures have here */
    struct Future_ { const char *name; bool waits; struct Future_ *up; } *futures;  /* names of `async` blocks that have not run yet; not `waits`: something else by that name */
    TokenKind local_end;    /* in thread_local!: what closes it; TOK_EOF elsewhere */
    bool foreign;           /* in `extern "C"`, where an `fn` is one of C */
} Parser;

static const Token *look(Parser *p, int offset) {
    if (p->has_split && offset-- == 0) return &p->split;
    if (offset >= p->tokens->count - p->pos) return &p->tokens->items[p->tokens->count-1];
    return &p->tokens->items[p->pos + offset];
}
static TokenKind kind(Parser *p) { return look(p, 0)->kind; }
static Span here(Parser *p) { return look(p, 0)->span; }
static Span through(Parser *p, Span first) {
    first.end = p->previous.end;
    return first;
}
static const Token *take(Parser *p) {
    const Token *t = look(p, 0);
    if (p->has_split) p->has_split = false;
    else if (t->kind != TOK_EOF) ++p->pos;
    p->previous = t->span;
    p->prev_end_line = t->end_line ? t->end_line : t->span.line;
    return t;
}
static bool eat(Parser *p, TokenKind k) {
    if (kind(p) != k) return false;
    take(p);
    return true;
}
static bool text_is(const Token *t, const char *name) {
    return strlen(name) == t->len && !memcmp(t->text, name, t->len);
}
static char *text(Parser *p, const Token *t) {
    return arena_strndup(p->arena, t->text, t->len);
}
static bool is_name(TokenKind k) {
    return k == TOK_IDENT || k == TOK_SELF_LOWER || k == TOK_SELF_UPPER || k == TOK_NEW_KW || k == TOK_OLD || k == TOK_GHOST;
}
/* A raw string that ended too early, where the rest of its text is read as a program; NULL if that is not it. */
static const char *raw_note(Parser *p) {
    const Token *was = p->pos ? &p->tokens->items[p->pos - 1] : NULL;
    if (!was || p->has_split || was->kind != TOK_STR_LIT || !was->raw || here(p).line != p->prev_end_line) return NULL;
    TokenKind k = kind(p);
    return k < TOK_LPAREN || (here(p).start == was->span.end && (k == TOK_HASH || k == TOK_SLASH || k == TOK_GT || k == TOK_LT)) ? clack_raw_note(was->raw, p->prev_end_line) : NULL;
}
static _Noreturn void fail(Parser *p, const char *msg) {
    diag_add(p->diags, DIAG_ERROR, "CL2001", here(p), msg, raw_note(p));
    longjmp(p->recovery, 1);
}
static void enter(Parser *p) {
    if (++p->depth > 256) fail(p, "syntax nesting limit exceeded");
}
static const Token *expect(Parser *p, TokenKind k) {
    if (kind(p) == k) return take(p);
    char msg[128];
    snprintf(msg, sizeof(msg), "expected `%s`, found `%s`", token_kind_name(k), token_kind_name(kind(p)));
    if (k == TOK_SEMI && p->previous.end <= here(p).start && !raw_note(p)) {
        Span at = p->previous;
        at.col += at.end - at.start;
        at.start = at.end;
        uint32_t end_line = p->prev_end_line ? p->prev_end_line : at.line;
        if (here(p).line > end_line || kind(p) == TOK_RBRACE || kind(p) == TOK_EOF)
            diag_add_with_fix(p->diags, DIAG_ERROR, "CL2001", here(p), msg, NULL, at, ";", "insert a semicolon");
        else
            diag_add_with_suggestion(p->diags, DIAG_ERROR, "CL2001", here(p), msg, NULL, at, ";", "insert a semicolon");
        return NULL;
    }
    fail(p, msg);
}
/* `import std::fs;`, as in many other languages. */
static void no_import(Parser *p) {
    TokenKind next = look(p, 1)->kind;
    if (kind(p) != TOK_IDENT || !text_is(look(p, 0), "import") || !(next == TOK_IDENT || next == TOK_SELF_LOWER || next == TOK_LBRACE || next == TOK_STR_LIT)) return;
    int i = 1;
    while (look(p, i)->kind == TOK_IDENT && look(p, i + 1)->kind == TOK_COLONCOLON) i += 2;
    bool path = next != TOK_STR_LIT && next != TOK_LBRACE && (look(p, i)->kind == TOK_SEMI || look(p, i + 1)->kind == TOK_SEMI || look(p, i)->kind == TOK_LBRACE || look(p, i)->kind == TOK_STAR);
    const char *note = "`use std::fs;` brings a name in, and `std::fs::write(..)` needs no `use` at all.";
    if (path) diag_add_with_fix(p->diags, DIAG_ERROR, "CL2001", here(p), "this is `use` here, not `import`", note, here(p), "use", "write");
    else diag_add(p->diags, DIAG_ERROR, "CL2001", here(p), "this is `use` here, not `import`", note);
    longjmp(p->recovery, 1);
}
static char *name(Parser *p) {
    if (!is_name(kind(p))) fail(p, "expected an identifier");
    return text(p, take(p));
}

/* In a type context Vec<Vec<T>> and Vec<T>=... consume just one `>`.
 * Lexical `&&` likewise represents two nested references here. */
static void split_token(Parser *p, TokenKind remainder) {
    p->split = *take(p);
    p->previous.end--;
    p->split.span.start++;
    p->split.span.col++;
    p->split.text++;
    p->split.len--;
    p->split.kind = remainder;
    p->has_split = true;
}
static bool angle_end(Parser *p) {
    return kind(p) == TOK_GT || kind(p) == TOK_SHR || kind(p) == TOK_GE || kind(p) == TOK_SHREQ;
}
static void close_angle(Parser *p) {
    if (kind(p) == TOK_SHR) split_token(p, TOK_GT);
    else if (kind(p) == TOK_GE) split_token(p, TOK_EQ);
    else if (kind(p) == TOK_SHREQ) split_token(p, TOK_GE);
    else expect(p, TOK_GT);
}

/* Canonical token spelling for attributes, imports, and qualified names. */
static char *spelled_tokens(Parser *p, int from, int to, bool quotes) {
    StrBuf sb = {0};
    for (int i = from; i < to; ++i) {
        const Token *t = &p->tokens->items[i];
        if (t->kind == TOK_AS) sb_push_str(&sb, " as ");
        else if (quotes && t->kind == TOK_STR_LIT) { sb_push_char(&sb, '"'); sb_push_len(&sb, t->text, t->len); sb_push_char(&sb, '"'); }
        else sb_push_len(&sb, t->text, t->len);
    }
    char *s = arena_strndup(p->arena, sb.data, sb.len);
    sb_free(&sb);
    return s;
}
static char *join_tokens(Parser *p, int from, int to) { return spelled_tokens(p, from, to, false); }
static char *known_as(Parser *p, char *n) {
    for (Inner *in = p->inner; in; in = in->up) if (!strcmp(in->name, n)) return in->known;
    return n;
}
/* The name of something that is not an item. It would hide the item from here on, and that is more than a reader should have to work out. */
static char *own_name(Parser *p, char *n) {
    for (Inner *in = p->inner; in; in = in->up) if (!strcmp(in->name, n)) { if (in->path) return in->known; break; }
    if (known_as(p, n) != n) fail(p, "this is also the name of an item in the same function; give one of them another name");
    return n;
}
static bool inner_constant(Parser *p, const char *known) { for (Inner *in = p->inner; in; in = in->up) if (!strcmp(in->known, known)) return in->constant; return false; }
static char *path_name(Parser *p) {
    int from = p->pos;
    char *first = name(p), *known = known_as(p, first);
    if (kind(p) != TOK_COLONCOLON) return known;
    while (kind(p) == TOK_COLONCOLON && is_name(look(p, 1)->kind)) {
        take(p); take(p);
    }
    if (known == first) return join_tokens(p, from, p->pos);
    char *rest = join_tokens(p, from + 1, p->pos), *whole = arena_alloc(p->arena, strlen(known) + strlen(rest) + 1);
    strcpy(whole, known);
    return strcat(whole, rest);
}

static Expr *expression(Parser *p);
/* Past the token tree here. */
static void skip_tree(Parser *p) {
    if (kind(p) == TOK_EOF) return;
    int end = clack_tree_end(p->tokens->items, p->pos);
    do take(p); while (p->pos < end);
}
static void attribute_body(Parser *p, Attr *out, Item *it);
/* `it` is what the attribute stands on, where that can be a function. */
static Attr attribute(Parser *p, Item *it) {
    Attr a = {.span = here(p)};
    expect(p, TOK_HASH);
    a.is_inner = eat(p, TOK_BANG);
    expect(p, TOK_LBRACKET);
    attribute_body(p, &a, it);
    expect(p, TOK_RBRACKET);
    a.span = through(p, a.span);
    return a;
}
static void attribute_body(Parser *p, Attr *out, Item *it) {
    Attr a = *out;
    if (kind(p) != TOK_IDENT && (kind(p) < TOK_FN || kind(p) > TOK_NEW_KW))
        fail(p, "expected attribute name");
    int from = p->pos;
    take(p);
    while (eat(p, TOK_COLONCOLON)) name(p);
    a.name = join_tokens(p, from, p->pos);
    bool pre = !strcmp(a.name, "requires"), loop = !strcmp(a.name, "invariant");
    if (pre || loop || !strcmp(a.name, "ensures")) {  /* `#[ensures(e)]` is `ensures { e }` */
        if (loop) fail(p, "`invariant` belongs to a loop: `while condition invariant { .. } { .. }`");
        if (a.is_inner || !it) fail(p, "a contract attribute belongs on a function");
        expect(p, TOK_LPAREN);
        from = p->pos;
        Expr *clause = expression(p);
        a.arg = join_tokens(p, from, p->pos);
        eat(p, TOK_COMMA);
        expect(p, TOK_RPAREN);
        if (pre) APPEND(p, it->requires_clauses, it->requires_count, clause);
        else APPEND(p, it->ensures_clauses, it->ensures_count, clause);
    } else if (eat(p, TOK_LPAREN)) {
        from = p->pos;
        int nested = 0;
        while (nested || kind(p) != TOK_RPAREN) {
            if (kind(p) == TOK_EOF || kind(p) == TOK_RBRACKET) fail(p, "unterminated attribute argument");
            if (kind(p) == TOK_LPAREN) nested++;
            if (kind(p) == TOK_RPAREN) nested--;
            take(p);
        }
        a.arg = spelled_tokens(p, from, p->pos, !strcmp(a.name, "serde"));  /* a name in quotes may have a comma in it */
        take(p);
    } else if (eat(p, TOK_EQ)) {
        if (kind(p) == TOK_EOF || kind(p) == TOK_RBRACKET) fail(p, "expected attribute value");
        a.arg = text(p, look(p, 0));
        while (kind(p) != TOK_EOF && kind(p) != TOK_RBRACKET && kind(p) != TOK_COMMA && kind(p) != TOK_RPAREN) skip_tree(p);
    }
    *out = a;
}

static bool attr_has(const Attr *a, const char *word) {
    for (const char *s = a->arg; s && *s; ) {
        size_t n = strcspn(s, ",");
        if (strlen(word) == n && !memcmp(s, word, n)) return true;
        s = s[n] ? s + n + 1 : NULL;
    }
    return false;
}
static void module_attr(ModuleAst *m, const Attr *a) {
    if (!strcmp(a->name, "dialect") && (attr_has(a, "Rust") || attr_has(a, "rust"))) m->rust_dialect = true;
    if (!strcmp(a->name, "strict_linear") || (!strcmp(a->name, "linear") && attr_has(a, "strict"))) m->strict_linear = true;
    if (!strcmp(a->name, "default_total") || !strcmp(a->name, "total") ||
        (!strcmp(a->name, "default") && attr_has(a, "total"))) m->default_total = true;
    if (!strcmp(a->name, "default_never_panics") || !strcmp(a->name, "never_panics") ||
        (!strcmp(a->name, "default") && attr_has(a, "never_panics"))) m->default_never_panics = true;
    if (!strcmp(a->name, "forbid") && attr_has(a, "unsafe_code")) m->forbid_unsafe = true;
}
static void item_attr(Parser *p, Item *it, const Attr *a) {
    const char *s = a->name;
    if (!strcmp(s, "total")) it->is_total = true;
    if (!strcmp(s, "never_panics")) it->is_never_panics = true;
    if (!strcmp(s, "unconfined")) it->is_unconfined = true;
    if (!strcmp(s, "pure")) it->is_pure = true;
    if (!strcmp(s, "test") || !strcmp(s, "tokio::test")) it->is_test = true;
    if (!strcmp(s, "bench")) it->is_bench = true;
    if (!strcmp(s, "no_mangle")) it->is_no_mangle = true;
    if (!strcmp(s, "axiom")) it->is_axiom = true;
    if (!strcmp(s, "linear")) it->is_linear = true;
    if (!strcmp(s, "derive") && (attr_has(a, "Default") || attr_has(a, "PartialOrd") || attr_has(a, "Ord"))) p->module->abstract = true;
    if (!strcmp(s, "repr") && attr_has(a, "C")) it->is_repr_c = true;
    static const char *const widths[] = {"u8","i8","u16","i16","u32","i32","u64","i64","usize","isize",NULL};
    for (int i = 0; widths[i] && !strcmp(s, "repr"); ++i) if (attr_has(a, widths[i])) it->repr = widths[i];
    if (!strcmp(s, "copy") || (!strcmp(s, "derive") && attr_has(a, "Copy"))) it->is_copy = true;
}
/* One attribute of an item, a field or a variant, added to its list. `cfg_attr(c, a, b)` is `#[a] #[b]` where c holds and nothing where it does not. */
static void one_attribute(Parser *p, Item *it, Attr **list, int *count) {
    const Token *t = p->tokens->items + p->pos;
    bool inner = t[1].kind == TOK_BANG;
    t += inner;
    if (t[1].kind != TOK_LBRACKET || !text_is(&t[2], "cfg_attr") || t[3].kind != TOK_LPAREN) {
        Attr a = attribute(p, it);
        APPEND(p, *list, *count, a);
        return;
    }
    for (int i = 0; i < 4 + inner; ++i) take(p);
    int at = p->pos;
    bool holds = clack_cfg_holds(p->tokens->items, &at);
    while (p->pos < at) take(p);
    while (eat(p, TOK_COMMA) && kind(p) != TOK_RPAREN) {
        if (holds) {
            Attr a = {.span = here(p), .is_inner = inner};
            attribute_body(p, &a, it);
            a.span = through(p, a.span);
            APPEND(p, *list, *count, a);
        } else while (kind(p) != TOK_COMMA && kind(p) != TOK_RPAREN && kind(p) != TOK_EOF) skip_tree(p);
    }
    expect(p, TOK_RPAREN);
    expect(p, TOK_RBRACKET);
}
static void item_attribute(Parser *p, Item *it) {
    int before = it->attr_count;
    one_attribute(p, it, &it->attrs, &it->attr_count);
    for (int i = before; i < it->attr_count; ++i) item_attr(p, it, &it->attrs[i]);
}

static TypeExpr *parse_type(Parser *p);
static Pattern *pattern(Parser *p);
static Expr *parse_bp(Parser *p, int min_bp, bool allow_struct, bool statement);
static Expr *expr_bp(Parser *p, int min_bp, bool allow_struct) {
    return parse_bp(p, min_bp, allow_struct, false);
}
static Expr *expression(Parser *p) { return expr_bp(p, 0, true); }
static Expr *block(Parser *p);
static Item *item(Parser *p, bool foreign);
enum { BP_AND_LINK = 5 };  /* one above `&&`: a link of a chain ends there */

static bool is_param(Parser *p, const char *n) {
    for (TypeParam *t = p->params; t; t = t->up) if (!strcmp(t->name, n)) return true;
    return false;
}
static void add_param(Parser *p, TypeParam **list, const char *n) {
    TypeParam *t = NEW(p, TypeParam);
    *t = (TypeParam){*list, n, false}; *list = t;
}
/* What a reference to another lifetime would mean is worked out by the borrow checker from what the function does, so the names say nothing it
 * needs. They must exist all the same. */
static bool lifetime(Parser *p) {
    if (kind(p) != TOK_LABEL) return false;
    const char *n = text(p, look(p, 0));
    bool known = !strcmp(n, "'static") || !strcmp(n, "'_");
    for (TypeParam *t = p->lifetimes; t && !known; t = t->up) known = !strcmp(t->name, n);
    if (!known) diag_add(p->diags, DIAG_ERROR, "CL3005", here(p), "undeclared lifetime; name it in the `<..>` of the function or type", n);
    take(p);
    return true;
}
static TypeExpr *trait_type(Parser *p);
/* `A + B + 'a`, as after `T:`, `impl` and `dyn`. */
/* A trait that only says something of a type, and has nothing that could be called. */
static bool marks(const TypeExpr *t) {
    static const char *const all[] = {"Send", "Sync", "Unpin", "UnwindSafe", "RefUnwindSafe"};
    const char *n = t->kind == TY_NAMED && t->name ? strrchr(t->name, ':') : NULL; n = n ? n + 1 : t->name;
    for (size_t i = 0; n && i < sizeof(all) / sizeof(*all); ++i) if (!strcmp(n, all[i])) return true;
    return false;
}
static void trait_list(Parser *p, TypeExpr *into) {
    bool outlives = false, lasts = false;
    do {
        if (kind(p) != TOK_IDENT && kind(p) != TOK_LABEL && kind(p) != TOK_QUESTION && kind(p) != TOK_LPAREN && kind(p) != TOK_FOR && kind(p) != TOK_COLONCOLON) break;
        bool always = kind(p) == TOK_LABEL && text_is(look(p, 0), "'static");
        if (lifetime(p)) { outlives = true; lasts |= always; continue; }
        bool around = eat(p, TOK_LPAREN);
        bool loose = eat(p, TOK_QUESTION);  /* `?Sized` asks for nothing */
        TypeExpr *t = trait_type(p);
        if (around) expect(p, TOK_RPAREN);
        if (!loose) APPEND(p, into->args, into->arg_count, t); else into->any_size = true;
        p->module->abstract |= !clack_callable(t) && strcmp(t->name, "Send") && strcmp(t->name, "Sync");
    } while (eat(p, TOK_PLUS));
    into->lasts = lasts; if (into->kind == TY_DYN) into->outlives = outlives && !lasts;
    for (int i = 0; i < into->arg_count; ++i) {
        into->args[i]->outlives = outlives;
        if (i && clack_callable(into->args[i])) { TypeExpr *t = into->args[0]; into->args[0] = into->args[i]; into->args[i] = t; }  /* `Send + Fn()` */
    }
}
static Expr *braced_expr(Parser *p);
static void type_args(Parser *p, TypeExpr *type) {
    if (kind(p) == TOK_SHL) split_token(p, TOK_LT); else expect(p, TOK_LT);  /* `Vec<<T as Trait>::Item>` */
    while (!angle_end(p)) {
        if (kind(p) == TOK_LABEL) { if (text_is(look(p, 0), "'static")) type->lasts = true; else type->outlives = true; }  /* `State<'static, T>` */
        if (lifetime(p)) { if (!eat(p, TOK_COMMA)) break; continue; }
        TypeExpr *arg;
        if (kind(p) == TOK_IDENT && look(p, 1)->kind == TOK_EQ) {  /* `Item = T` */
            arg = NEW(p, TypeExpr);
            arg->kind = TY_BIND; arg->span = here(p); arg->name = name(p);
            take(p); arg->inner = parse_type(p);
        } else if (kind(p) == TOK_INT_LIT) {  /* what a `const N: usize` stands for */
            arg = NEW(p, TypeExpr); char *n = arena_alloc(p->arena, 24);
            *arg = (TypeExpr){.kind = TY_NAMED, .span = here(p), .name = n}; snprintf(n, 24, "%lld", (long long)take(p)->int_val);
        } else if (kind(p) == TOK_LBRACE) {  /* `Buf<{ N + 1 }>` */
            arg = NEW(p, TypeExpr); *arg = (TypeExpr){.kind = TY_NAMED, .span = here(p), .name = "this one", .array_len = -1}; arg->length = braced_expr(p);
            APPEND(p, p->module->arrays, p->module->array_count, arg);
        } else arg = parse_type(p);
        APPEND(p, type->args, type->arg_count, arg);
        if (!eat(p, TOK_COMMA)) break;
    }
    close_angle(p);
}

/* A comparison can immediately follow `as T`. Only commit to generic
 * arguments in that position if an angle list closes before the boundary. */
static bool cast_arguments(Parser *p) {
    int depth = 1;
    for (int i = 1; ; ++i) {
        switch (look(p, i)->kind) {
        case TOK_LT: ++depth; break;
        case TOK_SHL: depth += 2; break;
        case TOK_SHR: depth -= 2; break;
        case TOK_GT: case TOK_GE: --depth; break;
        case TOK_EOF: case TOK_LBRACE: case TOK_RBRACE: case TOK_SEMI:
        case TOK_FATARROW: case TOK_OROR: case TOK_EQEQ: case TOK_NEQ: return false;
        default: break;
        }
        if (depth <= 0) return true;
    }
}

static TypeExpr *type_inner(Parser *p, bool cast) {
    enter(p);
    TypeExpr *ty = NEW(p, TypeExpr);
    Span start = here(p);
    if (kind(p) == TOK_AMP || kind(p) == TOK_ANDAND) {
        if (!eat(p, TOK_AMP)) split_token(p, TOK_AMP);
        ty->kind = TY_REF;
        ty->lasts = kind(p) == TOK_LABEL && text_is(look(p, 0), "'static");
        ty->outlives = lifetime(p);
        ty->is_mut = eat(p, TOK_MUT);
        ty->inner = parse_type(p);
        if (ty->inner->kind == TY_NAMED && ty->inner->name && !strcmp(ty->inner->name, "Vec")) p->module->abstract = true;  /* it says what the numbers of `vec![1, 2]` are */
    } else if (kind(p) == TOK_STAR && (look(p, 1)->kind == TOK_CONST || look(p, 1)->kind == TOK_MUT)) {
        take(p); take(p);
        int known = p->module->type_count;
        TypeExpr *to = parse_type(p);
        size_t n = to->name ? strlen(to->name) : 0;
        /* C's own types have no other name here; any other that is written has to be there. */
        if (n && (!strncmp(to->name, "std::", 5) || !strncmp(to->name, "core::", 6) || (n >= 6 && !strcmp(to->name + n - 6, "c_void")))) p->module->type_count = known;
        ty->kind = TY_NAMED;
        ty->name = "usize";
        ty->raw = true;
        ty->points = to;
        p->module->abstract = p->module->raw = true;  /* what is behind it is found by its type */
    } else if (kind(p) == TOK_EXTERN || kind(p) == TOK_UNSAFE) {  /* `unsafe extern "C" fn(..)` */
        take(p);
        eat(p, TOK_EXTERN);
        eat(p, TOK_STR_LIT);
        if (kind(p) != TOK_FN && kind(p) != TOK_EXTERN) fail(p, "expected `fn` in this type");
        ty = parse_type(p);
    } else if (eat(p, TOK_LBRACKET)) {
        ty->kind = TY_SLICE;
        ty->inner = parse_type(p);
        if (eat(p, TOK_SEMI)) {
            ty->kind = TY_ARRAY;
            if (kind(p) == TOK_INT_LIT && look(p, 1)->kind == TOK_RBRACKET) ty->array_len = take(p)->int_val;
            else if (kind(p) == TOK_IDENT && look(p, 1)->kind == TOK_RBRACKET && is_param(p, text(p, look(p, 0)))) {
                TypeExpr *n = NEW(p, TypeExpr); *n = (TypeExpr){.kind = TY_PARAM, .span = here(p)}; n->name = name(p); APPEND(p, ty->args, ty->arg_count, n);
            }
            else {
                ty->array_len = -1; ty->length = expression(p); APPEND(p, p->module->arrays, p->module->array_count, ty);
                const Expr *n = ty->length; ty->name = (n->kind == EXPR_IDENT || n->kind == EXPR_PATH) && n->str_val ? n->str_val : "this one";
            }
        }
        expect(p, TOK_RBRACKET);
    } else if (kind(p) == TOK_FN || kind(p) == TOK_LPAREN) {
        bool fn = eat(p, TOK_FN), comma = false;
        ty->kind = fn ? TY_FN : TY_TUPLE;
        expect(p, TOK_LPAREN);
        while (kind(p) != TOK_RPAREN) {
            TypeExpr *arg = parse_type(p);
            APPEND(p, ty->args, ty->arg_count, arg);
            if (!eat(p, TOK_COMMA)) break;
            comma = true;
        }
        expect(p, TOK_RPAREN);
        if (fn && eat(p, TOK_ARROW)) ty->inner = parse_type(p);
        p->module->callables += fn && !p->foreign;
        if (!fn && !comma && ty->arg_count == 1) ty = ty->args[0];
    } else if (kind(p) == TOK_IMPL || (kind(p) == TOK_IDENT && text_is(look(p, 0), "dyn") && (look(p, 1)->kind == TOK_IDENT || look(p, 1)->kind == TOK_LPAREN || look(p, 1)->kind == TOK_FOR))) {
        ty->kind = take(p)->kind == TOK_IMPL ? TY_IMPL : TY_DYN;
        ty->span = start;
        trait_list(p, ty);
        if (!ty->arg_count) fail(p, "expected a trait");
        if (ty->kind == TY_DYN) {  /* `dyn A + Send` goes wherever a `dyn A` does: one type */
            int n = 0;
            for (int i = 0; i < ty->arg_count; ++i) if (!marks(ty->args[i])) ty->args[n++] = ty->args[i];
            if (n) ty->arg_count = n;
        }
        p->module->callables += clack_to_call(ty);
    } else if (eat(p, TOK_LT)) {  /* `<T as Trait>::Item` */
        ty->kind = TY_ASSOC;
        ty->inner = parse_type(p);
        if (eat(p, TOK_AS)) ty->of_trait = trait_type(p);
        close_angle(p); expect(p, TOK_COLONCOLON);
        ty->name = name(p);
        p->module->abstract = true;
    } else if (is_name(kind(p)) && is_param(p, text(p, look(p, 0)))) {
        ty->kind = TY_PARAM; ty->name = name(p);
        while (eat(p, TOK_COLONCOLON)) {
            TypeExpr *of = NEW(p, TypeExpr); *of = *ty; of->span = through(p, start);
            *ty = (TypeExpr){.kind = TY_ASSOC, .inner = of, .name = name(p)};
        }
    } else if (kind(p) == TOK_SELF_UPPER && look(p, 1)->kind == TOK_COLONCOLON) {
        take(p); take(p);
        ty->kind = TY_ASSOC; ty->name = name(p);
        ty->inner = NEW(p, TypeExpr);
        *ty->inner = (TypeExpr){.kind = TY_NAMED, .name = "Self", .span = start};
        p->module->abstract = true;
    } else {
        ty->name = eat(p, TOK_BANG) ? arena_strdup(p->arena, "!") : path_name(p);
        ty->kind = !strcmp(ty->name, "_") ? TY_INFER : TY_NAMED;
        if ((kind(p) == TOK_LT && (!cast || cast_arguments(p))) || (kind(p) == TOK_SHL && !cast)) type_args(p, ty);
        if (!strcmp(ty->name, "Box") || ((!strcmp(ty->name, "Option") || !strcmp(ty->name, "Vec")) && ty->arg_count == 1 && ty->args[0]->kind == TY_REF && (ty->name[0] == 'O' || !ty->args[0]->inner || ty->args[0]->inner->kind != TY_NAMED || strcmp(ty->args[0]->inner->name, "str")))) p->module->abstract = true;  /* `v.last()` lends there */
        static const char *const kept[] = {"Chars", "CharIndices", "Bytes", "Lines", "SplitWhitespace", "SplitAsciiWhitespace", "Split", "SplitN", "RSplit", "Iter", "IterMut", "IntoIter", "Drain", "Peekable", "Enumerate"};
        const char *cut = strrchr(ty->name, ':'), *own = cut ? cut + 1 : ty->name;
        for (size_t i = 0; i < sizeof(kept) / sizeof(*kept); ++i) if (!strcmp(own, kept[i])) p->module->abstract = true;  /* iterators_kept.h says what these are */
        if (ty->kind == TY_NAMED) APPEND(p, p->module->types, p->module->type_count, ty);
    }
    ty->span = through(p, start);
    --p->depth;
    return ty;
}

static TypeExpr *parse_type(Parser *p) { return type_inner(p, false); }

/* A trait where one is asked for: `Name<A, Item = B>` or `Fn(A, B) -> C`, whose arguments are a tuple and whose `inner` is what it returns. */
static TypeExpr *trait_type(Parser *p) {
    if (eat(p, TOK_FOR)) {  /* `for<'a> Fn(&'a T)` */
        expect(p, TOK_LT);
        while (kind(p) == TOK_LABEL) { add_param(p, &p->lifetimes, text(p, take(p))); if (!eat(p, TOK_COMMA)) break; }
        close_angle(p);
    }
    TypeExpr *t = NEW(p, TypeExpr);
    t->kind = TY_NAMED; t->span = here(p);
    t->name = path_name(p);
    if (!strcmp(t->name, "DeserializeOwned") || !strcmp(t->name, "serde::de::DeserializeOwned") || !strcmp(t->name, "de::DeserializeOwned")) t->name = "Deserialize";  /* nothing that is read is borrowed */
    APPEND(p, p->module->trait_refs, p->module->trait_ref_count, t);
    if (kind(p) == TOK_LT || kind(p) == TOK_SHL) type_args(p, t);
    else if (eat(p, TOK_LPAREN)) {
        TypeExpr *all = NEW(p, TypeExpr);
        all->kind = TY_TUPLE; all->span = t->span;
        while (kind(p) != TOK_RPAREN) {
            TypeExpr *one = parse_type(p);
            APPEND(p, all->args, all->arg_count, one);
            if (!eat(p, TOK_COMMA)) break;
        }
        expect(p, TOK_RPAREN);
        APPEND(p, t->args, t->arg_count, all);
        if (eat(p, TOK_ARROW)) t->inner = parse_type(p);
    }
    t->span = through(p, t->span);
    return t;
}
static void bounds(Parser *p, Item *it, TypeExpr *of) {
    TypeExpr all = {0};
    trait_list(p, &all);
    if (all.lasts && of->name) for (TypeParam *t = p->params; t; t = t->up) if (!strcmp(t->name, of->name)) { t->lasts = true; break; }
    if (all.any_size && of->name) APPEND(p, it->any_size, it->any_size_count, of->name);
    for (int i = 0; i < all.arg_count; ++i) {
        struct Bound b = {of, all.args[i]};
        p->module->callables += clack_callable(all.args[i]);
        APPEND(p, it->bounds, it->bound_count, b);
    }
}
static void generics(Parser *p, Item *it) {
    if (!eat(p, TOK_LT)) return;
    for (int i = 0, deep = 0; deep >= 0; ++i) {  /* a bound may name a parameter that comes after it */
        TokenKind k = look(p, i)->kind;
        if (k == TOK_EOF || k == TOK_LBRACE) break;
        if (k == TOK_LT || k == TOK_LPAREN || k == TOK_LBRACKET) ++deep;
        if (k == TOK_GT || k == TOK_RPAREN || k == TOK_RBRACKET) --deep;
        if (k == TOK_SHR) deep -= 2;
        if (k == TOK_SHL) deep += 2;
        if (deep || (i && look(p, i-1)->kind != TOK_COMMA)) continue;
        if (k == TOK_IDENT) add_param(p, &p->params, text(p, look(p, i)));
        if (k == TOK_CONST && look(p, i+1)->kind == TOK_IDENT) add_param(p, &p->params, text(p, look(p, i+1)));
        if (k == TOK_LABEL) add_param(p, &p->lifetimes, text(p, look(p, i)));
    }
    while (!angle_end(p)) {
        if (lifetime(p)) {
            if (eat(p, TOK_COLON)) while (lifetime(p) && eat(p, TOK_PLUS)) {}
            if (!eat(p, TOK_COMMA)) break;
            continue;
        }
        bool number = eat(p, TOK_CONST);  /* `const N: usize` */
        TypeExpr *of = NEW(p, TypeExpr);
        *of = (TypeExpr){.kind = TY_PARAM, .span = here(p)};
        of->name = name(p);
        for (int i = 0; i < it->generic_count; ++i) if (!strcmp(it->generics[i], of->name)) fail(p, "this type parameter is there twice");
        TypeExpr *otherwise = NULL; int count = it->generic_count;
        APPEND(p, it->generics, it->generic_count, of->name);
        if (number) {
            expect(p, TOK_COLON);
            if (kind(p) != TOK_IDENT || strcmp(text(p, look(p, 0)), "usize")) fail(p, "a number as a parameter is a `usize`");
            take(p);
            TypeExpr *is = NEW(p, TypeExpr); *is = (TypeExpr){.kind = TY_NAMED, .name = "Length__", .span = of->span};
            struct Bound b = {of, is}; APPEND(p, it->bounds, it->bound_count, b);
            if (kind(p) == TOK_EQ) fail(p, "a number as a parameter has no default; write it where the type is used");
        } else if (eat(p, TOK_COLON)) bounds(p, it, of);
        if (eat(p, TOK_EQ)) otherwise = parse_type(p);
        APPEND(p, it->generic_defaults, count, otherwise);
        if (!eat(p, TOK_COMMA)) break;
    }
    close_angle(p);
}
static void where_clause(Parser *p, Item *it) {
    if (!eat(p, TOK_WHERE)) return;
    do {
        if (lifetime(p)) { expect(p, TOK_COLON); while (lifetime(p) && eat(p, TOK_PLUS)) {} continue; }
        if (kind(p) == TOK_FOR) fail(p, "write `for<'a>` before the trait");
        TypeExpr *of = parse_type(p);
        expect(p, TOK_COLON);
        bounds(p, it, of);
    } while (eat(p, TOK_COMMA) && (is_name(kind(p)) || kind(p) == TOK_LABEL || kind(p) == TOK_LT || kind(p) == TOK_AMP || kind(p) == TOK_LBRACKET || kind(p) == TOK_LPAREN));
}

static Param parameter(Parser *p, bool closure) {
    Param param = {.span = here(p)};
    bool ref = eat(p, TOK_AMP);
    param.lasts = ref && kind(p) == TOK_LABEL && text_is(look(p, 0), "'static");
    if (ref) lifetime(p);
    param.is_mut = eat(p, TOK_MUT);
    param.is_self = kind(p) == TOK_SELF_LOWER;
    if (ref && !param.is_self) fail(p, "only `self` may have a reference prefix here");
    param.name = own_name(p, name(p));
    if (param.is_self) {
        param.self_ref = ref;
        param.self_mut = param.is_mut && param.self_ref;  /* `mut self` is a value of its own */
    }
    if (eat(p, TOK_COLON)) param.type = parse_type(p);
    else if (!closure && !param.is_self) fail(p, "expected `:` and a parameter type");
    param.span = through(p, param.span);
    return param;
}

/* Whether what starts here is left out: one of its attributes is a `cfg` that does not hold. */
static bool unbuilt(const Parser *p) {
    if (p->has_split) return false;
    const Token *t = p->tokens->items;
    for (int i = p->pos; t[i].kind == TOK_HASH && t[i+1].kind == TOK_LBRACKET; i = clack_tree_end(t, i + 1)) {
        int at = i + 4;
        if (text_is(&t[i+2], "cfg") && t[i+3].kind == TOK_LPAREN && !clack_cfg_holds(t, &at)) return true;
    }
    return false;
}
/* A field, variant, parameter, argument or match arm that is left out, with its comma. */
static void skip_unbuilt(Parser *p, bool types) {
    while (unbuilt(p)) {
        int angle = 0;
        while (kind(p) == TOK_HASH) { take(p); skip_tree(p); }
        while (kind(p) != TOK_EOF && kind(p) != TOK_RPAREN && kind(p) != TOK_RBRACE && kind(p) != TOK_RBRACKET && (angle > 0 || kind(p) != TOK_COMMA)) {
            TokenKind k = kind(p);
            if (types) angle += k == TOK_LT ? 1 : k == TOK_SHL ? 2 : k == TOK_GT ? -1 : k == TOK_SHR ? -2 : 0;
            bool body = k == TOK_FATARROW;
            skip_tree(p);
            if (body && kind(p) == TOK_LBRACE) { skip_tree(p); break; }
        }
        eat(p, TOK_COMMA);
    }
}
static void skip_attributes(Parser *p) {
    while (kind(p) == TOK_HASH) attribute(p, NULL);
}

static int64_t pattern_integer(Parser *p) {
    bool neg = eat(p, TOK_MINUS);
    if (kind(p) != TOK_INT_LIT && kind(p) != TOK_CHAR_LIT) fail(p, "expected integer or character pattern");
    int64_t n = take(p)->int_val;
    return neg ? (int64_t)(0 - (uint64_t)n) : n;
}

static Pattern *single_pattern(Parser *p);
static Expr *path_expr(Parser *p, bool allow_struct);
static Expr *pattern_number(Parser *p);
/* From the `..` on: `a..=b`, `a..b`, `a..`. */
static void pattern_range(Parser *p, Pattern *pat) {
    pat->kind = PAT_RANGE;
    pat->range_inclusive = take(p)->kind == TOK_DOTDOTEQ;
    if (kind(p) == TOK_IDENT && !text_is(look(p, 0), "if")) pat->value_end = path_expr(p, false);
    else if (kind(p) == TOK_INT_LIT || kind(p) == TOK_CHAR_LIT || kind(p) == TOK_MINUS || pat->range_inclusive) pat->range_end = pattern_integer(p);  /* an `..=` needs an end */
    else pat->to_open = true;
}
static void subpatterns(Parser *p, Pattern *pat, bool fields) {
    TokenKind close = fields ? TOK_RBRACE : TOK_RPAREN;
    int names = 0;
    while (kind(p) != close) {
        Pattern *sub;
        if (fields) {
            if (eat(p, TOK_DOTDOT)) { eat(p, TOK_COMMA); pat->has_rest = true; break; }
            Span start = here(p);
            int by_ref = eat(p, TOK_REF) ? 1 : 0;
            bool mut = eat(p, TOK_MUT);
            if (by_ref && mut) by_ref = 2;
            char *field = name(p);
            APPEND(p, pat->field_names, names, field);
            if (eat(p, TOK_COLON)) sub = pattern(p);
            else {
                sub = NEW(p, Pattern);
                sub->kind = PAT_IDENT;
                sub->name = own_name(p, field);
                sub->is_mut = mut && !by_ref;
                sub->by_ref = by_ref;
                sub->span = through(p, start);
            }
        } else if (kind(p) == TOK_DOTDOT) {
            sub = NEW(p, Pattern);
            sub->kind = PAT_REST;
            sub->span = take(p)->span;
        } else sub = pattern(p);
        if (sub->by_ref > pat->by_ref) pat->by_ref = sub->by_ref;
        APPEND(p, pat->subpats, pat->sub_count, sub);
        if (!eat(p, TOK_COMMA)) break;
    }
    expect(p, close);
}

/* The names a pattern gives, in its order; of `a | b` those of `a`, which gives the same as `b`. */
static void names_of(Parser *p, const Pattern *pat, char ***names, int *count) {
    /* A name with a capital may be a constant or a variant, which only the checker can tell. */
    if ((pat->kind == PAT_AT || (pat->kind == PAT_IDENT && pat->name && !(pat->name[0] >= 'A' && pat->name[0] <= 'Z'))) && pat->name)
        APPEND(p, *names, *count, pat->name);
    for (int i = 0; i < pat->sub_count && !(i && pat->kind == PAT_OR); ++i) names_of(p, pat->subpats[i], names, count);
}
static Pattern *pattern(Parser *p) {
    Span at = here(p);
    eat(p, TOK_PIPE);
    Pattern *first = single_pattern(p);
    if (kind(p) != TOK_PIPE) return first;
    Pattern *any = NEW(p, Pattern);
    any->kind = PAT_OR;
    any->span = at;
    any->by_ref = first->by_ref;
    APPEND(p, any->subpats, any->sub_count, first);
    char **names = NULL; int count = 0;
    names_of(p, first, &names, &count);
    while (eat(p, TOK_PIPE)) {
        Pattern *next = single_pattern(p);
        if (next->by_ref > any->by_ref) any->by_ref = next->by_ref;
        APPEND(p, any->subpats, any->sub_count, next);
        char **other = NULL; int n = 0, found = 0;
        names_of(p, next, &other, &n);
        for (int i = 0; i < count; ++i) for (int k = 0; k < n; ++k) if (!strcmp(names[i], other[k])) { ++found; break; }
        if (n != count || found != count) diag_add(p->diags, DIAG_ERROR, "CL2001", through(p, at), "each side of `|` gives the same names", NULL);
    }
    any->span = through(p, at);
    return any;
}
static Pattern *single_pattern(Parser *p) {
    enter(p);
    Pattern *pat = NEW(p, Pattern);
    pat->span = here(p);
    pat->by_ref = eat(p, TOK_REF) ? 1 : 0;
    pat->is_mut = eat(p, TOK_MUT);
    if (pat->by_ref && pat->is_mut) { pat->by_ref = 2; pat->is_mut = false; }
    switch (kind(p)) {
    case TOK_AMP: case TOK_ANDAND:
        if (!eat(p, TOK_AMP)) split_token(p, TOK_AMP);
        eat(p, TOK_MUT);
        pat->kind = PAT_REF;
        APPEND(p, pat->subpats, pat->sub_count, single_pattern(p));
        break;
    case TOK_LBRACKET:
        take(p);
        pat->kind = PAT_SLICE;
        while (kind(p) != TOK_RBRACKET) {
            Pattern *part;
            if (kind(p) == TOK_DOTDOT) { part = NEW(p, Pattern); part->kind = PAT_REST; part->span = take(p)->span; }
            else part = pattern(p);
            if (part->by_ref > pat->by_ref) pat->by_ref = part->by_ref;
            APPEND(p, pat->subpats, pat->sub_count, part);
            if (!eat(p, TOK_COMMA)) break;
        }
        expect(p, TOK_RBRACKET);
        break;
    case TOK_LPAREN:
        take(p);
        pat->kind = PAT_TUPLE;
        subpatterns(p, pat, false);
        if (pat->sub_count == 1 && pat->subpats[0]->kind != PAT_REST && p->tokens->items[p->pos-2].kind != TOK_COMMA) pat = pat->subpats[0];  /* `(a | b)` */
        break;
    case TOK_CHAR_LIT: case TOK_INT_LIT: case TOK_MINUS: case TOK_FLOAT_LIT:
        pat->kind = PAT_INT;
        if (kind(p) == TOK_FLOAT_LIT || (kind(p) == TOK_MINUS && look(p, 1)->kind == TOK_FLOAT_LIT)) { pat->kind = PAT_VALUE; pat->value = pattern_number(p); break; }
        pat->int_val = pattern_integer(p);
        if (kind(p) == TOK_DOTDOT || kind(p) == TOK_DOTDOTEQ) pattern_range(p, pat);
        break;
    case TOK_DOTDOTEQ: case TOK_DOTDOT:
        pat->from_open = true; pattern_range(p, pat);
        break;
    case TOK_TRUE: case TOK_FALSE:
        pat->kind = PAT_BOOL;
        pat->bool_val = take(p)->kind == TOK_TRUE;
        break;
    case TOK_STR_LIT:
        pat->kind = PAT_STR;
        pat->str_len = look(p, 0)->len; pat->str_val = text(p, take(p));
        break;
    default: {
        int from = p->pos;
        char *path = path_name(p);
        char *sep = strrchr(path, ':');
        pat->name = path;
        if (!strcmp(path, "_")) pat->kind = PAT_WILDCARD;
        else if (sep || kind(p) == TOK_LPAREN || kind(p) == TOK_LBRACE || !strcmp(path, "None")) {
            pat->kind = PAT_ENUM;
            if (sep) { sep[-1] = 0; pat->variant = sep + 1; }
            else pat->variant = path;
            APPEND(p, p->module->pats, p->module->pat_count, pat);
            if (sep && kind(p) != TOK_LPAREN && kind(p) != TOK_LBRACE) { p->pos = from; pat->value = path_expr(p, false); }  /* perhaps a constant */
            if (kind(p) == TOK_DOTDOT || kind(p) == TOK_DOTDOTEQ) pattern_range(p, pat);
            else if (eat(p, TOK_LPAREN)) subpatterns(p, pat, false);
            else if (eat(p, TOK_LBRACE)) subpatterns(p, pat, true);
        } else {
            if (!inner_constant(p, path)) own_name(p, text(p, &p->tokens->items[from]));
            pat->kind = PAT_IDENT;
            if (*path >= 'A' && *path <= 'Z') APPEND(p, p->module->pats, p->module->pat_count, pat);  /* perhaps a variant */
            if (kind(p) == TOK_DOTDOT || kind(p) == TOK_DOTDOTEQ) { p->pos = from; pat->value = path_expr(p, false); pattern_range(p, pat); }
            else if (eat(p, TOK_AT)) {
                Pattern *sub = NEW(p, Pattern);
                if (kind(p) == TOK_DOTDOT) { sub->kind = PAT_REST; sub->span = take(p)->span; }
                else sub = single_pattern(p);
                pat->kind = PAT_AT;
                if (sub->by_ref > pat->by_ref) pat->by_ref = sub->by_ref;
                APPEND(p, pat->subpats, pat->sub_count, sub);
            }
        }
        break;
    }
    }
    pat->span = through(p, pat->span);
    --p->depth;
    return pat;
}

static Expr *node(Parser *p, ExprKind k, Span start) {
    Expr *e = NEW(p, Expr);
    e->kind = k;
    e->span = start;
    return e;
}
static Expr *finish(Parser *p, Expr *e) {
    e->span = through(p, e->span);
    return e;
}
static bool block_like(const Expr *e) {
    switch (e->kind) {
    case EXPR_BLOCK: case EXPR_IF: case EXPR_MATCH: case EXPR_WHILE:
    case EXPR_LOOP: case EXPR_FOR: case EXPR_UNSAFE: return true;
    default: return false;
    }
}
static bool item_start(Parser *p) {
    switch (kind(p)) {
    case TOK_HASH: case TOK_PUB: case TOK_FN: case TOK_STRUCT: case TOK_ENUM:
    case TOK_IMPL: case TOK_TRAIT: case TOK_CONST: case TOK_STATIC: case TOK_TYPE:
    case TOK_USE: case TOK_MOD: case TOK_EXTERN: return true;
    case TOK_UNSAFE: return look(p, 1)->kind != TOK_LBRACE;
    case TOK_IDENT: return text_is(look(p, 0), "async") && (look(p, 1)->kind == TOK_FN || look(p, 1)->kind == TOK_UNSAFE);
    default: return false;
    }
}

static Expr *expr_bp(Parser *p, int min_bp, bool allow_struct);
static Expr *pattern_number(Parser *p) { return expr_bp(p, 1000, false); }  /* `1.5` or `-1.5`, and nothing after it */

static Expr *braced_expr(Parser *p) {
    expect(p, TOK_LBRACE);
    Expr *e = expression(p);
    eat(p, TOK_SEMI);
    expect(p, TOK_RBRACE);
    return e;
}

static Expr *named(Parser *p, char *n, Span at) {
    Expr *e = node(p, EXPR_IDENT, at);
    e->str_val = n;
    APPEND(p, e->path_segs, e->path_len, n);
    return e;
}
static Pattern *named_or(Pattern *pat);
static void by_match(Parser *p, Stmt *s, Expr *other);
static char *temporary(Parser *p, const char *what);
static Stmt *let(Parser *p, Pattern *pat, Expr *init, Span at) {
    Stmt *s = NEW(p, Stmt);
    *s = (Stmt){.kind = STMT_LET, .span = at, .let_pat = pat, .let_init = init, .let_mut = pat->is_mut, .has_semi = true};
    if (named_or(pat)) by_match(p, s, NULL);
    return s;
}
static Pattern *plain_pattern(Parser *p, char *n, bool mut, Span at) {
    Pattern *pat = NEW(p, Pattern);
    *pat = (Pattern){.kind = n ? PAT_IDENT : PAT_WILDCARD, .name = n, .is_mut = mut, .span = at};
    return pat;
}
/* `match x { Some(ref mut a) => .. }` is `match &mut x { Some(a) => .. }`. */
static Expr *lent_for(Parser *p, const Pattern *pat, Expr *of) {
    /* `v.as_slice()` and `v.as_mut_slice()` that a `[..]` pattern takes apart are `&v` and `&mut v`. */
    if (pat->kind == PAT_SLICE && of && of->kind == EXPR_METHOD_CALL && !of->arg_count && (!strcmp(of->method_name, "as_slice") || !strcmp(of->method_name, "as_mut_slice"))) {
        Expr *e = node(p, EXPR_UNARY, of->span);
        e->op = TOK_AMP;
        e->is_mut_ref = of->method_name[3] == 'm';
        e->rhs = of->callee ? of->callee : of->lhs;
        return e;
    }
    if (!pat->by_ref || !of || (of->kind == EXPR_UNARY && of->op == TOK_AMP)) return of;
    Expr *e = node(p, EXPR_UNARY, of->span);
    e->op = TOK_AMP;
    e->is_mut_ref = pat->by_ref == 2;
    e->rhs = of;
    return e;
}
static bool makes_value(const Expr *e) { return e && (e->kind == EXPR_CALL || e->kind == EXPR_METHOD_CALL || e->kind == EXPR_STRUCT_LIT || e->kind == EXPR_TUPLE); }
static bool gives_names(const Pattern *pat) {
    if (pat->kind == PAT_IDENT || pat->kind == PAT_AT) return true;
    for (int i = 0; i < pat->sub_count; ++i) if (gives_names(pat->subpats[i])) return true;
    return false;
}
/* The first `a | b` with names in it, at any depth. */
static Pattern *named_or(Pattern *pat) {
    if (pat->kind == PAT_OR && gives_names(pat)) return pat;
    for (int i = 0; i < pat->sub_count; ++i) {
        Pattern *found = named_or(pat->subpats[i]);
        if (found) return found;
    }
    return NULL;
}
/* `pat` with `side` where `any` stands. */
static Pattern *with_side(Parser *p, Pattern *pat, const Pattern *any, Pattern *side) {
    if (pat == any) return side;
    for (int i = 0; i < pat->sub_count; ++i) {
        Pattern *sub = with_side(p, pat->subpats[i], any, side);
        if (sub == pat->subpats[i]) continue;
        Pattern *one = NEW(p, Pattern);
        *one = *pat;
        one->subpats = arena_alloc(p->arena, sizeof(*one->subpats) * (size_t)pat->sub_count);
        memcpy(one->subpats, pat->subpats, sizeof(*one->subpats) * (size_t)pat->sub_count);
        one->subpats[i] = sub;
        return one;
    }
    return pat;
}
static bool mut_name(const Pattern *pat, const char *name) {
    if (pat->name && pat->is_mut && !strcmp(pat->name, name)) return true;
    for (int i = 0; i < pat->sub_count; ++i) if (mut_name(pat->subpats[i], name)) return true;
    return false;
}
/* An arm whose `a | b` gives names is one arm for `a` and one for `b`, with the same guard and body, tried in this order. */
static void add_arm(Parser *p, Expr *match, MatchArm arm) {
    Pattern *pat = arm.pat, *any = named_or(pat);
    if (!any) { APPEND(p, match->arms, match->arm_count, arm); return; }
    for (int i = 0; i < any->sub_count; ++i) {
        if (match->arm_count >= 1024) { diag_add(p->diags, DIAG_ERROR, "CL2001", pat->span, "too many ways through the `|` of this pattern; write it as several arms", NULL); return; }
        arm.pat = with_side(p, pat, any, any->subpats[i]);
        add_arm(p, match, arm);
    }
}
/* `match of { pat => then, _ => other }`, which is what `if let`, `while let` and `let .. else` are short for. */
static Expr *match_one(Parser *p, Pattern *pat, Expr *of, Expr *then, Expr *other, Span at) {
    Expr *e = node(p, EXPR_MATCH, at);
    MatchArm yes = {.pat = pat, .body = then, .span = pat->span}, no = {.pat = plain_pattern(p, NULL, false, at), .body = other, .span = other->span};
    e->cond = lent_for(p, pat, of);
    add_arm(p, e, yes);
    add_arm(p, e, no);
    return finish(p, e);
}
/* `let Some(x) = o else { return };` is `let x = match o { Some(x) => x, _ => { return } };`, and `let (Ok(n) | Err(n)) = r;` is the
 * same without the last arm. */
static void by_match(Parser *p, Stmt *s, Expr *other) {
    char **names = NULL; int count = 0;
    names_of(p, s->let_pat, &names, &count);
    Expr *all = count == 1 ? NULL : node(p, EXPR_TUPLE, s->span);
    Pattern *to = count == 1 ? NULL : NEW(p, Pattern);
    if (to) { to->kind = PAT_TUPLE; to->span = s->span; }
    for (int i = 0; i < count; ++i) {
        Expr *one = named(p, names[i], s->span); Pattern *in = plain_pattern(p, names[i], mut_name(s->let_pat, names[i]), s->span);
        if (count == 1) { all = one; to = in; }
        else { APPEND(p, all->args, all->arg_count, one); APPEND(p, to->subpats, to->sub_count, in); }
    }
    if (other) { s->let_init = match_one(p, s->let_pat, s->let_init, all, other, s->span); s->let_init->let_else = true; }
    else {
        Expr *one = node(p, EXPR_MATCH, s->span);
        one->cond = s->let_init;
        add_arm(p, one, (MatchArm){.pat = s->let_pat, .body = all, .span = s->span});
        s->let_init = finish(p, one);
    }
    s->let_pat = to; s->let_mut = to->is_mut;
}
static void leaves(Parser *p, const char *before, const char *tree, size_t len, Leaf **all) {
    const char *open = memchr(tree, '{', len);
    if (open) {
        size_t lead = strlen(before) + (size_t)(open - tree) + 1;
        char *prefix = arena_alloc(p->arena, lead);
        snprintf(prefix, lead, "%s%.*s", before, (int)(open - tree), tree);
        int depth = 0;
        for (const char *c = open + 1, *from = c; c < tree + len; ++c) {
            if (*c == '{') ++depth;
            if (depth ? *c == '}' : *c == ',' || *c == '}') {
                if (depth) { --depth; continue; }
                if (c > from) leaves(p, prefix, from, (size_t)(c - from), all);
                if (*c == '}') break;
                from = c + 1;
            }
        }
        return;
    }
    char *path = arena_alloc(p->arena, strlen(before) + len + 1);
    sprintf(path, "%s%.*s", before, (int)len, tree);
    char *alias = strstr(path, " as ");
    if (alias) { *alias = 0; alias += 4; }
    size_t n = strlen(path);
    if (n > 6 && !strcmp(path + n - 6, "::self")) path[n - 6] = 0;
    const char *colon = strrchr(path, ':');
    Leaf *leaf = NEW(p, Leaf);
    *leaf = (Leaf){alias ? alias : colon ? colon + 1 : path, path, *all};
    *all = leaf;
}
/* Two paths of the standard library may lead to one thing: `std::os::unix::io` is `std::os::fd`, and `core` is a part of `std`. */
static bool same_thing(const char *a, const char *b) {
    const char *p[2] = {a, b};
    for (int i = 0; i < 2; ++i) {
        if (!strncmp(p[i], "core::", 6) || !strncmp(p[i], "std::", 5)) p[i] = strchr(p[i], ':'); else return !strcmp(a, b);
        if (!strncmp(p[i], "::os::unix::io::", 16)) p[i] += 14; else if (!strncmp(p[i], "::os::fd::", 10)) p[i] += 8;
        else if (strstr(p[i], "::os::")) return !strcmp(a, b);
    }
    return !strcmp(p[0], p[1]);
}
/* `use E::*` of an enum in these tokens gives each of its variants. */
static void leaves_of_enum(Parser *p, const Leaf *star, Leaf **all) {
    size_t n = strlen(star->path);
    if (strcmp(star->name, "*") || n < 4) return;
    char *of = arena_strndup(p->arena, star->path, n - 3);
    const char *colon = strrchr(of, ':'), *last = colon ? colon + 1 : of;
    const Token *t = p->tokens->items;
    for (int i = 0; t[i].kind != TOK_EOF; ++i) {
        if (t[i].kind != TOK_ENUM || !text_is(&t[i+1], last)) continue;
        for (i += 2; t[i].kind != TOK_LBRACE; ++i) if (t[i].kind == TOK_EOF || t[i].kind == TOK_SEMI) return;
        int end = clack_tree_end(t, i);
        for (int k = i + 1; k < end; ) {
            while (t[k].kind == TOK_HASH) k = clack_tree_end(t, k + 1);
            if (k >= end || t[k].kind != TOK_IDENT) return;
            Leaf *leaf = NEW(p, Leaf);
            char *name = text(p, &t[k]), *path = arena_alloc(p->arena, n + t[k].len + 1);
            sprintf(path, "%s::%s", of, name);
            *leaf = (Leaf){name, path, *all};
            *all = leaf;
            while (k < end && t[k].kind != TOK_COMMA) k = clack_tree_end(t, k);
            ++k;
        }
        return;
    }
}
static void leaves_of_use(Parser *p, const char *tree, Leaf **all) {
    Leaf *was = *all;
    leaves(p, "", tree, strlen(tree), all);
    for (const Leaf *l = *all, *end = was; l != end; l = l->next) leaves_of_enum(p, l, all);
}
static bool item_word(TokenKind k) {
    return k == TOK_FN || k == TOK_STRUCT || k == TOK_ENUM || k == TOK_TRAIT || k == TOK_CONST || k == TOK_STATIC || k == TOK_TYPE;
}
static char *use_written(Parser *p, int at) {
    int end = at;
    while (p->tokens->items[end].kind != TOK_SEMI && p->tokens->items[end].kind != TOK_EOF) ++end;
    return join_tokens(p, at, end);
}
/* `static NAME: T;`, which has no value here: a variable of C. `static NAME:Vec<T>=..` has one. */
static bool variable_of_c(Parser *p, const char *n) {
    if (p->of_c_in != p->tokens) {
        const Token *t = p->tokens->items;
        p->of_c = NULL; p->of_c_in = p->tokens;
        for (int i = 0; t[i].kind != TOK_EOF; ++i) {
            if (t[i].kind != TOK_STATIC) continue;
            int at = i + 1 + (t[i+1].kind == TOK_MUT), end = at + 1;
            if (t[at].kind != TOK_IDENT || t[end].kind != TOK_COLON) continue;
            while (t[end].kind != TOK_SEMI && t[end].kind != TOK_EQ && t[end].kind != TOK_GE && t[end].kind != TOK_SHREQ && t[end].kind != TOK_RBRACE && t[end].kind != TOK_EOF) end = clack_tree_end(t, end);
            if (t[end].kind != TOK_SEMI) continue;
            Leaf *it = NEW(p, Leaf);
            *it = (Leaf){text(p, &t[at]), "", p->of_c};
            p->of_c = it;
        }
    }
    for (const Leaf *l = p->of_c; l; l = l->next) if (!strcmp(l->name, n)) return true;
    return false;
}
/* Whether the file gives this name to something else, too: by another `use`, or as an item. */
static bool given_twice(Parser *p, const Leaf *leaf) {
    if (p->given_in != p->tokens) {
        const Token *t = p->tokens->items;
        p->given = NULL; p->given_in = p->tokens;
        for (int i = 0; t[i].kind != TOK_EOF; ++i) {
            if (t[i].kind == TOK_USE) leaves_of_use(p, use_written(p, i + 1), &p->given);
            else if (item_word(t[i].kind) && t[i+1].kind == TOK_IDENT && !(i && t[i-1].kind == TOK_STAR)) {
                Leaf *it = NEW(p, Leaf);
                *it = (Leaf){text(p, &t[i+1]), "", p->given};
                p->given = it;
            }
        }
    }
    for (const Leaf *l = p->given; l; l = l->next) if (!strcmp(l->name, leaf->name) && !same_thing(l->path, leaf->path)) return true;
    return false;
}
/* An item in a block can be used in all of the block, also before it. */
static void inner_items(Parser *p) {
    const Token *t = p->tokens->items;
    const Inner *first = p->inner;
    int deep = 1;
    for (int i = p->pos; t[i].kind != TOK_EOF; ++i) {
        TokenKind k = t[i].kind;
        if (k == TOK_LBRACE || k == TOK_LPAREN || k == TOK_LBRACKET) ++deep;
        else if ((k == TOK_RBRACE || k == TOK_RPAREN || k == TOK_RBRACKET) && !--deep) break;
        if (deep == 1 && k == TOK_USE) {
            Leaf *mine = NULL;
            leaves_of_use(p, use_written(p, i + 1), &mine);
            for (const Leaf *l = mine; l; l = l->next) {
                if (!strcmp(l->name, "_") || !strcmp(l->name, "*") || !given_twice(p, l)) continue;
                Inner *in = NEW(p, Inner);
                size_t size = strlen(l->name) + 32;
                *in = (Inner){.up = p->inner, .name = l->name, .known = arena_alloc(p->arena, size), .path = l->path};
                snprintf(in->known, size, "%s__%d_%d", in->name, p->module->file_id, ++p->inner_count);
                p->inner = in;
            }
            continue;
        }
        if (deep != 1 || !item_word(k)) continue;
        if (i && t[i-1].kind == TOK_STAR) continue;  /* `*const T` */
        const Token *n = &t[i + 1 + (k == TOK_STATIC && t[i+1].kind == TOK_MUT)];
        if (n->kind != TOK_IDENT) continue;
        Inner *had = p->inner;
        while (had != first && !text_is(n, had->name)) had = had->up;
        if (had != first) continue;  /* the other side of a `cfg` */
        Inner *in = NEW(p, Inner);
        size_t size = n->len + 32;
        *in = (Inner){.up = p->inner, .name = text(p, n), .known = arena_alloc(p->arena, size), .constant = k == TOK_CONST};
        snprintf(in->known, size, "%s__%d_%d", in->name, p->module->file_id, ++p->inner_count);
        p->inner = in;
    }
}
/* It is an item of the module, with a name that only this block knows. */
static void inner_item(Parser *p) {
    Span at = here(p);
    Item *it = item(p, false);
    if (it->kind == ITEM_MOD) { diag_add(p->diags, DIAG_ERROR, "CL2001", at, "a module cannot stand in a function; put it at the top level of the file", NULL); return; }
    if (it->kind == ITEM_USE) {  /* the `use` lines of all blocks are those of the module; a name that means more than one thing in the file is another there */
        Leaf *mine = NULL;
        bool apart = false;
        leaves_of_use(p, it->use_path, &mine);
        for (const Leaf *l = mine; l; l = l->next) for (const Inner *in = p->inner; in; in = in->up) {
            if (!in->path || strcmp(in->name, l->name) || strcmp(in->path, l->path)) continue;
            Item *one = NEW(p, Item);
            size_t size = strlen(l->path) + strlen(in->known) + 5;
            *one = *it;
            one->name = one->use_path = arena_alloc(p->arena, size);
            snprintf(one->use_path, size, "%s as %s", l->path, in->known);
            APPEND(p, *p->items, *p->item_count, one);
            apart = true;
            break;
        }
        for (const Leaf *l = mine; l && apart; l = l->next) {
            bool done = false;
            for (const Inner *in = p->inner; in && !done; in = in->up) done = in->path && !strcmp(in->name, l->name) && !strcmp(in->path, l->path);
            const char *colon = strrchr(l->path, ':');
            if (done) continue;
            Item *one = NEW(p, Item);
            size_t size = strlen(l->path) + strlen(l->name) + 5;
            *one = *it;
            one->name = one->use_path = arena_alloc(p->arena, size);
            snprintf(one->use_path, size, strcmp(colon ? colon + 1 : l->path, l->name) ? "%s as %s" : "%s", l->path, l->name);
            APPEND(p, *p->items, *p->item_count, one);
        }
        if (apart) return;
        for (int i = 0; i < *p->item_count; ++i) if ((*p->items)[i]->kind == ITEM_USE && !strcmp((*p->items)[i]->use_path, it->use_path)) return;
    }
    if (it->kind != ITEM_USE && it->kind != ITEM_IMPL && it->kind != ITEM_EXTERN_BLOCK) it->name = known_as(p, it->name);
    if (it->kind == ITEM_TRAIT) it->trait_name = it->name;
    APPEND(p, *p->items, *p->item_count, it);
}
static void statements(Parser *p, Expr *e);
static void drop_statements(Parser *p);
static void items_until_end(Parser *p, Item ***list, int *count);
typedef struct Mark { int types, arrays, repeats, paths, pats, items, diags, errors, warnings; ClackMacro *macros; Inner *inner; } Mark;
static Mark mark_here(const Parser *p) {
    const ModuleAst *m = p->module;
    return (Mark){m->type_count, m->array_count, m->repeat_count, m->path_count, m->pat_count, *p->item_count, p->diags->count, p->diags->error_count, p->diags->warning_count, p->macros, p->inner};
}
static void forget(Parser *p, Mark k) {
    ModuleAst *m = p->module;
    m->type_count = k.types; m->array_count = k.arrays; m->repeat_count = k.repeats; m->path_count = k.paths; m->pat_count = k.pats;
    *p->item_count = k.items;  /* a `static` in a function that is left out */
    p->diags->count = k.diags; p->diags->error_count = k.errors; p->diags->warning_count = k.warnings;
    p->macros = k.macros; p->inner = k.inner;
}

/* ---- macro_rules! and other macros that are not expressions ---- */
typedef struct Stream { const TokenList *tokens; int pos; bool has_split; Token split; } Stream;
static Stream read_from(Parser *p, const TokenList *tokens) {
    Stream was = {p->tokens, p->pos, p->has_split, p->split};
    p->tokens = tokens; p->pos = 0; p->has_split = false;
    return was;
}
static void read_back(Parser *p, Stream was) {
    p->tokens = was.tokens; p->pos = was.pos; p->has_split = was.has_split; p->split = was.split;
}
static ClackMacro *macro_named(const Parser *p, const char *n) {
    ClackMacro *m = p->macros;
    while (m && strcmp(m->name, n)) m = m->up;
    return m;
}
/* The file that an `include!` at this place stands for, or NULL where there is none. */
static const ClackMacro *included(Parser *p, Span at) {
    for (const Included *i = p->module->included; i; i = i->next) if (i->site.file_id == at.file_id && i->site.start == at.start) {
        ClackMacro *m = NEW(p, ClackMacro); *m = (ClackMacro){.name = "include", .file = i->read}; return m;
    }
    return NULL;
}
/* `n` tokens before the delimiter, as macro_head says: `name!`, or `package::name!`. */
static const ClackMacro *macro_called(Parser *p, int n) {
    const Token *t = p->tokens->items + p->pos;
    if (n == 5) { ++t; --n; }
    if (n != 2 && n != 4) return NULL;
    const char *called = text(p, &t[n - 2]);
    if (n == 2 && !strcmp(called, "include")) return included(p, t[0].span);
    if (n == 4) return clack_exported(p->arena, text(p, &t[0]), called);
    static const char *const known[] = {"println","print","eprintln","eprint","format","vec","write","writeln","panic","assert","assert_eq","assert_ne","macro_rules",NULL};
    const ClackMacro *m = macro_named(p, called);
    for (int i = 0; !m && known[i]; ++i) if (!strcmp(called, known[i])) return NULL;
    return m ? m : clack_macro_used(p->arena, p->file, p->module->file_id, called);
}
/* `name!` followed by a delimiter, or a path and `!`: how many tokens stand before the delimiter. 0 if this is none. */
static int macro_head(const Parser *p) {
    if (p->has_split) return 0;
    const Token *t = p->tokens->items;
    int i = p->pos;
    if (t[i].kind == TOK_COLONCOLON) ++i;
    while (t[i].kind == TOK_IDENT && t[i+1].kind == TOK_COLONCOLON) i += 2;
    if (t[i].kind != TOK_IDENT || t[i+1].kind != TOK_BANG) return 0;
    TokenKind k = t[i+2].kind;
    if (k != TOK_LPAREN && k != TOK_LBRACE && k != TOK_LBRACKET && !(text_is(&t[i], "macro_rules") && k == TOK_IDENT)) return 0;
    return i + 2 - p->pos;
}
static bool defines_macro(const Parser *p) {
    int n = macro_head(p);
    return n == 2 && text_is(&p->tokens->items[p->pos], "macro_rules") && p->tokens->items[p->pos + 2].kind == TOK_IDENT;
}
static void define_macro(Parser *p) {
    take(p); take(p);
    ClackMacro *m = NEW(p, ClackMacro);
    m->name = name(p);
    if (kind(p) != TOK_LBRACE && kind(p) != TOK_LPAREN && kind(p) != TOK_LBRACKET) fail(p, "expected the rules of the macro");
    m->tokens = p->tokens->items;
    m->from = p->pos + 1;
    skip_tree(p);
    m->to = p->pos - 1;
    m->up = p->macros;
    p->macros = m;
    eat(p, TOK_SEMI);
}
/* Reads the delimited arguments here and gives the tokens of what the macro stands for. */
static const TokenList *expansion(Parser *p, const ClackMacro *m, Span at) {
    if (p->expanding >= 64 || ++p->expansions > 10000) fail(p, "a macro calls itself without end");
    if (kind(p) != TOK_LPAREN && kind(p) != TOK_LBRACE && kind(p) != TOK_LBRACKET) fail(p, "expected a delimited macro argument list");
    if (p->expanding == p->including) p->call = at;
    int from = p->pos + 1;
    const Token *in = p->tokens->items;
    skip_tree(p);
    if (m->file) { ++p->including; return m->file; }
    TokenList *out = NEW(p, TokenList);
    ClackRename *renames = NULL;
    const char *error = clack_macro_expand(p->arena, m, in, from, p->pos - 1, p->expansions, out, &renames);
    if (error) {
        diag_add(p->diags, DIAG_ERROR, "CL2002", at, error, m->name);
        longjmp(p->recovery, 1);
    }
    while (renames) {
        ClackRename *next = renames->next;
        renames->next = p->renames; p->renames = renames;
        renames = next;
    }
    return out;
}
static void expansion_done(Parser *p, Stream was) {
    if (kind(p) != TOK_EOF) fail(p, "a macro gave more than can stand where it was called");
    for (const Included *i = p->module->included; i; i = i->next) if (i->read == p->tokens) { --p->including; break; }
    read_back(p, was);
    --p->expanding;
}
/* `thread_local! { static N: T = init; }`. The last `;` may be left out. */
static void per_thread(Parser *p, Item ***list, int *count) {
    TokenKind k = take(p)->kind, end = k == TOK_LBRACE ? TOK_RBRACE : k == TOK_LPAREN ? TOK_RPAREN : TOK_RBRACKET;
    p->module->abstract = p->module->per_thread = true;
    while (kind(p) != end && kind(p) != TOK_EOF) {
        p->local_end = end;
        Item *it = item(p, false);
        p->local_end = TOK_EOF;
        if (it->kind != ITEM_STATIC || !it->init_expr || it->is_mut_static) { diag_add(p->diags, DIAG_ERROR, "CL2001", it->span, "thread_local! holds `static NAME: Type = value;`", NULL); return; }
        it->per_thread = true;
        APPEND(p, *list, *count, it);
    }
    expect(p, end);
}
/* A macro where an item can stand. */
static void item_macro(Parser *p, Item ***list, int *count) {
    Span at = here(p);
    if (defines_macro(p)) { define_macro(p); return; }
    int n = macro_head(p);
    char *called = text(p, &p->tokens->items[p->pos + n - 2]);
    const ClackMacro *m = macro_called(p, n);
    for (int i = 0; i < n; ++i) take(p);
    if (m) {
        Stream was = read_from(p, expansion(p, m, through(p, at)));
        ++p->expanding;
        items_until_end(p, list, count);
        expansion_done(p, was);
    } else {
        const Token *first = look(p, 1);
        if (!strcmp(called, "thread_local")) { per_thread(p, list, count); eat(p, TOK_SEMI); return; }
        const char *why = !strcmp(called, "compile_error") && first->kind == TOK_STR_LIT ? text(p, first)
                        : !strcmp(called, "include") ? "there is no such file: `include!` takes its path as a text, from the folder of the file it is in" : "no macro_rules! of this name is defined above";
        diag_add(p->diags, DIAG_ERROR, "CL2002", at, why, called);
        skip_tree(p);
    }
    eat(p, TOK_SEMI);
}
static Expr *call_of(Parser *p, Expr *callee, Span at);
/* `#[link_section = ".init_array"] static F: extern "C" fn() = f;`: the system calls what is in this section before `main`. A static has no
 * section here, so a function of its own calls it, which the C compiler puts there. */
static void starts_program(Parser *p, const Item *it, Item ***list, int *count) {
    static const char *const sections[] = {"__mod_init_func", ".init_array", ".CRT$XCU", ".ctors"};
    bool early = false;
    for (int i = 0; it->kind == ITEM_STATIC && i < it->attr_count; ++i)
        for (int k = 0; k < 4 && it->attrs[i].arg && !strcmp(it->attrs[i].name, "link_section"); ++k) early |= strstr(it->attrs[i].arg, sections[k]) != NULL;
    if (!early) return;
    if (!it->value_type || it->value_type->kind != TY_FN) {
        diag_add(p->diags, DIAG_ERROR, "CL2001", it->span, "what runs before `main` is one function: `static NAME: extern \"C\" fn() = name;`", NULL);
        return;
    }
    Item *fn = NEW(p, Item);
    fn->kind = ITEM_FN;
    fn->span = it->span;
    fn->is_start = true;
    fn->name = temporary(p, "start");
    fn->body = node(p, EXPR_BLOCK, it->span);
    Expr *called = named(p, it->name, it->span);
    APPEND(p, p->module->callees, p->module->callee_count, called);
    fn->body->tail_expr = call_of(p, called, it->span);
    APPEND(p, *list, *count, fn);
}
/* The next item of a list, unless it is left out or is a macro. */
static void next_item(Parser *p, Item ***list, int *count, bool foreign) {
    if (eat(p, TOK_SEMI)) return;
    if (unbuilt(p)) {
        Mark k = mark_here(p);
        while (kind(p) == TOK_HASH) attribute(p, NULL);
        if (macro_head(p)) { int n = macro_head(p) + defines_macro(p); for (int i = 0; i < n; ++i) take(p); skip_tree(p); eat(p, TOK_SEMI); }
        else item(p, foreign);
        forget(p, k);
        return;
    }
    int attrs = p->pos;
    const Token *t = p->tokens->items;
    while (t[attrs].kind == TOK_HASH && t[attrs+1].kind == TOK_LBRACKET) attrs = clack_tree_end(t, attrs + 1);
    int was = p->pos;
    p->pos = attrs;
    bool macro = macro_head(p) != 0;
    p->pos = was;
    if (macro) { skip_attributes(p); item_macro(p, list, count); return; }
    Item *it = item(p, foreign);
    APPEND(p, *list, *count, it);
    starts_program(p, it, list, count);
}
static void items_until_end(Parser *p, Item ***list, int *count) {
    while (kind(p) != TOK_EOF) next_item(p, list, count, false);
}

static Expr *block(Parser *p) {
    enter(p);
    Expr *e = node(p, EXPR_BLOCK, here(p));
    expect(p, TOK_LBRACE);
    Inner *around = p->inner;
    ClackMacro *macros = p->macros;
    struct Future_ *futures = p->futures;
    inner_items(p);
    statements(p, e);
    expect(p, TOK_RBRACE);
    p->inner = around;
    p->futures = futures;
    p->macros = macros;
    --p->depth;
    return finish(p, e);
}

static Expr *path_expr(Parser *p, bool allow_struct);
/* The names of this pattern are from here on that of an `async` block, or of anything but one. */
static void binds_again(Parser *p, const Pattern *pat, bool waits) {
    if ((pat->kind == PAT_IDENT || pat->kind == PAT_AT) && pat->name) { struct Future_ *f = NEW(p, struct Future_); *f = (struct Future_){pat->name, waits, p->futures}; p->futures = f; }
    for (int i = 0; i < pat->sub_count; ++i) binds_again(p, pat->subpats[i], false);
}
/* One statement of the block `e`, or its value. */
static void statement(Parser *p, Expr *e) {
    if (kind(p) == TOK_HASH) {  /* `#[allow(..)] let x`: the attributes of a statement that is no item */
        const Token *t = p->tokens->items;
        int i = p->pos;
        while (t[i].kind == TOK_HASH && t[i+1].kind == TOK_LBRACKET) i = clack_tree_end(t, i + 1);
        int was = p->pos;
        p->pos = i;
        if (!item_start(p)) { p->pos = was; skip_attributes(p); }
        else p->pos = was;
    }
    if (defines_macro(p)) { define_macro(p); return; }
    no_import(p);
    int head = macro_head(p);
    if (head) {
        const ClackMacro *m = macro_called(p, head);
        if (m) {
            const Token *t = p->tokens->items;
            TokenKind after = t[clack_tree_end(t, p->pos + head)].kind;
            if (t[p->pos + head].kind == TOK_LBRACE || after == TOK_SEMI || after == TOK_RBRACE || after == TOK_EOF) {
                Span at = here(p);
                for (int i = 0; i < head; ++i) take(p);
                Stream was = read_from(p, expansion(p, m, at));
                ++p->expanding;
                inner_items(p);
                statements(p, e);
                expansion_done(p, was);
                bool semi = eat(p, TOK_SEMI);
                if (e->tail_expr && (semi || (kind(p) != TOK_RBRACE && kind(p) != TOK_EOF))) {
                    Stmt *s = NEW(p, Stmt);
                    *s = (Stmt){.kind = STMT_EXPR, .span = e->tail_expr->span, .expr = e->tail_expr, .has_semi = true};
                    APPEND(p, e->stmts, e->stmt_count, s);
                    e->tail_expr = NULL;
                }
                return;
            }
        }
    }
    Stmt *s = NEW(p, Stmt);
    s->span = here(p);
    if (eat(p, TOK_LET)) {
        s->kind = STMT_LET;
        s->let_pat = pattern(p);
        s->let_mut = s->let_pat->is_mut;
        p->module->abstract |= s->let_pat->kind == PAT_SLICE;  /* how many there are is said by a type */
        if (eat(p, TOK_COLON)) s->let_type = parse_type(p);
        if (eat(p, TOK_EQ)) {
            s->let_init = expression(p);
            p->module->keeps_chars |= s->let_init && s->let_init->kind == EXPR_METHOD_CALL && !strcmp(s->let_init->method_name, "chars");
        } else {  /* `let x;`: what is put there later says the type */
            bool names = s->let_pat->kind == PAT_TUPLE && !s->let_type;
            for (int i = 0; names && i < s->let_pat->sub_count; ++i) names = s->let_pat->subpats[i]->kind == PAT_IDENT;
            if (names && s->let_pat->sub_count && kind(p) == TOK_SEMI) {  /* `let (a, b);`: one after the other */
                for (int i = 0; i < s->let_pat->sub_count; ++i) { Stmt *one = let(p, s->let_pat->subpats[i], NULL, s->let_pat->subpats[i]->span); APPEND(p, e->stmts, e->stmt_count, one); }
                p->module->abstract = true; take(p); return;
            }
            if (s->let_pat->kind != PAT_IDENT) fail(p, "expected `=` and an initializer");
            p->module->abstract |= !s->let_type;
        }
        s->let_init = lent_for(p, s->let_pat, s->let_init);
        bool later = s->let_init && s->let_init->kind == EXPR_BLOCK && s->let_init->async_block && !s->let_init->awaited && !s->let_type && s->let_pat->kind == PAT_IDENT && s->let_pat->name;
        if (later) {  /* it runs where it is waited for: it is a closure until then */
            Expr *run = node(p, EXPR_CLOSURE, s->let_init->span), *does = s->let_init;
            run->moves = does->moves; does->async_block = does->here = does->moves = false;
            run->rhs = does; s->let_init = run; s->let_mut = s->let_pat->is_mut = true; p->module->abstract = true;
        }
        if (later || p->futures) binds_again(p, s->let_pat, later);
        Expr *of = s->let_init && s->let_init->kind == EXPR_METHOD_CALL && !s->let_init->arg_count && !strcmp(s->let_init->method_name, "clone") ? (s->let_init->callee ? s->let_init->callee : s->let_init->lhs) : s->let_init;
        if (of && of->kind == EXPR_IDENT && of->str_val) for (struct Closure_ *c = p->closures; c; c = c->up) p->module->abstract |= !strcmp(c->name, of->str_val);  /* `let g = f;`: a value */
        if (of && of->kind == EXPR_CLOSURE && s->let_pat && s->let_pat->kind == PAT_IDENT) { struct Closure_ *c = arena_alloc(p->arena, sizeof(*c)); *c = (struct Closure_){s->let_pat->name, p->closures}; p->closures = c; }
        Expr *other = s->let_init && eat(p, TOK_ELSE) ? block(p) : NULL;
        if (other && !s->let_type && s->let_init->kind == EXPR_UNARY && s->let_init->op == TOK_AMP && makes_value(s->let_init->rhs)) {  /* `let Some(x) = &made() else { .. }`: what is made stays until the block ends */
            char *made = temporary(p, "made"); APPEND(p, e->stmts, e->stmt_count, let(p, plain_pattern(p, made, false, s->span), s->let_init, s->span)); s->let_init = named(p, made, s->span);
        }
        if (other || (s->let_init && named_or(s->let_pat))) by_match(p, s, other);
        s->has_semi = expect(p, TOK_SEMI) != NULL;
    } else if (item_start(p)) {
        inner_item(p);
        return;
    } else if (kind(p) == TOK_IDENT && text_is(look(p, 0), "prove") &&
               look(p, 1)->kind == TOK_BANG && look(p, 2)->kind == TOK_LBRACE) {
        take(p); take(p);
        s->kind = STMT_PROVE;
        s->expr = braced_expr(p);
        s->has_semi = eat(p, TOK_SEMI);
    } else {
        s->kind = STMT_EXPR;
        s->expr = parse_bp(p, 0, true, true);
        s->has_semi = eat(p, TOK_SEMI);
        if (!s->has_semi) drop_statements(p);
        if (!s->has_semi && (kind(p) == TOK_RBRACE || kind(p) == TOK_EOF)) {
            e->tail_expr = s->expr;
            return;
        }
        if (!s->has_semi && !block_like(s->expr) &&
            !(s->expr->kind == EXPR_MACRO_CALL && s->expr->op == TOK_LBRACE)) expect(p, TOK_SEMI);
    }
    s->span = through(p, s->span);
    APPEND(p, e->stmts, e->stmt_count, s);
}
static void drop_statements(Parser *p) {
    while (unbuilt(p)) {
        Mark k = mark_here(p);
        Expr *gone = node(p, EXPR_BLOCK, here(p));
        skip_attributes(p);
        statement(p, gone);
        eat(p, TOK_SEMI);
        forget(p, k);
    }
}
static void statements(Parser *p, Expr *e) {
    for (;;) {
        drop_statements(p);
        if (kind(p) == TOK_RBRACE || kind(p) == TOK_EOF) return;
        if (!eat(p, TOK_SEMI)) statement(p, e);
    }
}

/* `f(unsafe { made().part() })`: what is made in there lasts as long as the call. */
static void lasts_with_call(Expr *e) {
    for (; e && (e->kind == EXPR_BLOCK || e->kind == EXPR_UNSAFE) && !e->stmt_count && !e->async_block && !e->here; e = e->tail_expr ? e->tail_expr : e->then_branch) {
        if (!e->tail_expr && !e->then_branch) return;
        e->loose = true;
    }
}
static void arguments(Parser *p, Expr *e, TokenKind close) {
    int from = p->pos;
    while (kind(p) != close) {
        skip_unbuilt(p, false);
        if (kind(p) == close) break;
        skip_attributes(p);
        Expr *arg = expression(p);
        if (e->kind != EXPR_MACRO_CALL) lasts_with_call(arg);
        APPEND(p, e->args, e->arg_count, arg);
        if (e->arg_count == 1 && e->kind == EXPR_MACRO_CALL && (!strcmp(e->method_name, "assert") || !strcmp(e->method_name, "debug_assert"))) e->label = clack_as_written(p->arena, p->tokens->items, from, p->pos);
        if (e->kind == EXPR_MACRO_CALL && close == TOK_RBRACKET && e->arg_count == 1 && eat(p, TOK_SEMI)) {
            Expr *repeat = node(p, EXPR_ARRAY_REPEAT, arg->span);
            repeat->lhs = arg;
            repeat->rhs = expression(p);
            e->args[0] = finish(p, repeat);
            break;
        }
        if (!eat(p, TOK_COMMA)) break;
    }
    expect(p, close);
}

static Expr *tuple(Parser *p) {
    Expr *e = node(p, EXPR_TUPLE, take(p)->span);
    if (!eat(p, TOK_RPAREN)) {
        Expr *first = expression(p);
        if (eat(p, TOK_RPAREN)) { first->span = e->span; return finish(p, first); }
        APPEND(p, e->args, e->arg_count, first);
        expect(p, TOK_COMMA);
        arguments(p, e, TOK_RPAREN);
    }
    return finish(p, e);
}

static Expr *array(Parser *p) {
    Expr *e = node(p, EXPR_ARRAY_LIT, take(p)->span);
    if (!eat(p, TOK_RBRACKET)) {
        Expr *first = expression(p);
        APPEND(p, e->args, e->arg_count, first);
        if (eat(p, TOK_SEMI)) {
            e->kind = EXPR_ARRAY_REPEAT;
            e->arg_count = 0;
            e->lhs = first;
            e->rhs = expression(p);
            if (e->rhs->kind != EXPR_INT && !(e->rhs->kind == EXPR_IDENT && e->rhs->str_val && is_param(p, e->rhs->str_val))) APPEND(p, p->module->repeats, p->module->repeat_count, e);
            expect(p, TOK_RBRACKET);
        } else {
            if (eat(p, TOK_COMMA)) arguments(p, e, TOK_RBRACKET);
            else expect(p, TOK_RBRACKET);
            int lists = 0;  /* `[&["a", "b"], more]`: what the other is says how long they may be */
            for (int i = 0; i < e->arg_count; ++i) lists += e->args[i]->kind == EXPR_UNARY && e->args[i]->op == TOK_AMP && e->args[i]->rhs && e->args[i]->rhs->kind == EXPR_ARRAY_LIT;
            if (lists && lists < e->arg_count) p->module->abstract = true;
        }
    }
    return finish(p, e);
}

static void struct_lit(Parser *p, Expr *e) {
    e->kind = EXPR_STRUCT_LIT;
    while (kind(p) != TOK_RBRACE) {
        skip_unbuilt(p, false);
        if (kind(p) == TOK_RBRACE) break;
        skip_attributes(p);
        if (eat(p, TOK_DOTDOT)) {
            e->rhs = expression(p);
            eat(p, TOK_COMMA);
            break;
        }
        FieldInit f = {.span = here(p)};
        f.name = name(p);
        if (eat(p, TOK_COLON)) f.value = expression(p);
        else {
            f.value = node(p, EXPR_IDENT, f.span);
            f.value->str_val = known_as(p, f.name);
        }
        f.span = through(p, f.span);
        APPEND(p, e->fields, e->field_count, f);
        if (!eat(p, TOK_COMMA)) break;
    }
    expect(p, TOK_RBRACE);
}


/* ---- async, .await and std::task ----
 * There is no event loop: an `async fn` is a function and `.await` waits where it stands. What has to run beside the
 * caller (spawn, join!, select!) becomes a function of its own, run by a thread. */
static Expr *call_of(Parser *p, Expr *callee, Span at) {
    Expr *e = node(p, EXPR_CALL, at);
    e->callee = callee;
    return e;
}
/* `std::task::what`, which needs no `use`. */
static Expr *path_to(Parser *p, const char *first, const char *second, const char *third, Span at) {
    const char *part[] = {first, second, third};
    Expr *e = node(p, EXPR_PATH, at);
    StrBuf path = {0};
    for (int i = 0; i < 3 && part[i]; ++i) {
        APPEND(p, e->path_segs, e->path_len, arena_strdup(p->arena, part[i]));
        if (i) sb_push_str(&path, "::");
        sb_push_str(&path, part[i]);
    }
    e->str_val = arena_strdup(p->arena, path.data);
    sb_free(&path);
    APPEND(p, p->module->paths, p->module->path_count, e);
    return e;
}
static bool is_word(char c) { return isalnum((unsigned char)c) || c == '_'; }
static Expr *task_call(Parser *p, const char *what, Expr *arg, Span at) {
    Expr *e = call_of(p, path_to(p, "std", "task", what, at), at);
    if (arg) APPEND(p, e->args, e->arg_count, arg);
    return e;
}
static bool is_task_path(const Parser *p, const Expr *e, const char *what) {
    if (e && e->kind == EXPR_IDENT && !e->path_len && e->str_val && !strcmp(e->str_val, what)) {  /* after `use std::task::timeout;` */
        for (int i = 0; i < p->module->item_count; ++i) { const Item *u = p->module->items[i]; const char *at = u->kind == ITEM_USE && u->use_path && !strncmp(u->use_path, "std::", 5) && strstr(u->use_path, "task::") ? strstr(u->use_path, what) : NULL; size_t n = strlen(what); if (at && !is_word(at[-1]) && !is_word(at[n])) return true; }
        return false;
    }
    if (!e || e->kind != EXPR_PATH || e->path_len < 2 || e->path_len > 3) return false;
    if (e->path_len == 2 && !strcmp(e->path_segs[0], "time") && !strcmp(e->path_segs[1], what)) for (int i = 0; i < p->module->item_count; ++i) { const Item *u = p->module->items[i]; if (u->kind == ITEM_USE && u->use_path && !strncmp(u->use_path, "std::", 5) && (strstr(u->use_path, "task as time") || strstr(u->use_path, "self as time"))) return true; }
    return !strcmp(e->path_segs[e->path_len - 2], "task") && !strcmp(e->path_segs[e->path_len - 1], what);
}
static char *temporary(Parser *p, const char *what) {
    char *n = arena_alloc(p->arena, 40);
    snprintf(n, 40, "cl_%s%d_%d", what, p->module->file_id, ++p->lifted);
    return n;
}
static void add_let(Parser *p, Expr *block, Pattern *pat, Expr *init) {
    APPEND(p, block->stmts, block->stmt_count, let(p, pat, init, init->span));
}
static void do_first(Parser *p, Expr *block, Expr *what) {
    Stmt *s = NEW(p, Stmt);
    *s = (Stmt){.kind = STMT_EXPR, .span = what->span, .has_semi = true, .expr = what};
    APPEND(p, block->stmts, block->stmt_count, s);
}
static char *add_value(Parser *p, Expr *block, const char *what, Expr *init) {
    char *n = temporary(p, what);
    add_let(p, block, plain_pattern(p, n, false, init->span), init);
    return n;
}
/* The body of a task: what was in the block or the closure, or the call that was written. */
static Expr *lift(Parser *p, Expr *body, bool moves) {
    TypeExpr *gives = body->kind == EXPR_CLOSURE && !body->closure_param_count ? body->closure_ret : NULL;
    if (body->kind == EXPR_CLOSURE && !body->closure_param_count) body = body->rhs;
    if (body->kind != EXPR_BLOCK || body->stop_scope) {
        Expr *around = node(p, EXPR_BLOCK, body->span);
        around->tail_expr = body;
        body = around;
    }
    bool block_ = body->async_block;
    body->async_block = body->here = false;  /* they leave the function it becomes */
    Item *it = NEW(p, Item);
    it->kind = ITEM_FN;
    it->span = body->span;
    it->name = it->source_name = temporary(p, "task");
    it->body = body;
    it->ret_type = gives;
    Expr *e = node(p, EXPR_CLOSURE, body->span);
    e->rhs = e->then_branch = e->tail_expr = body;
    e->task = it;
    e->task_moves = e->moves = moves;
    if (!moves) { e->moves = body->moves; e->arm_group = p->arms; e->arm_block = block_; }
    return e;
}
static Expr *spawn_of(Parser *p, Expr *body, bool moves, Span at) {
    Expr *e = task_call(p, "spawn", lift(p, body, moves), at);
    e->spawns = true;
    return e;
}
/* `?` and `return` belong to the function around, and what stands here runs in a function of its own. */
static void no_exits(Parser *p, bool some, Expr *at) {
    if (some) diag_add(p->diags, DIAG_ERROR, "CL2001", at->span, "`?` and `return` cannot stand here, outside of an `async` block",
        "Take the value out before, or write `async { .. }` around it: they go to the end of that block then.");
}
/* `task::spawn(work(a.clone()))`: the arguments are worked out here, as they are where a future is made, and the call
 * runs in the task. */
static Expr *spawned(Parser *p, Expr *call) {
    Expr *arg = call->args[0], *before = node(p, EXPR_BLOCK, call->span);
    if (arg->kind == EXPR_IDENT || arg->kind == EXPR_PATH) arg = call_of(p, arg, arg->span);
    else if ((arg->kind == EXPR_CALL || arg->kind == EXPR_METHOD_CALL) && !arg->spawns)
        for (int i = 0; i < arg->arg_count; ++i) {
            Expr *a = arg->args[i];
            if (a->kind == EXPR_INT || a->kind == EXPR_STR || a->kind == EXPR_BOOL || a->kind == EXPR_FLOAT ||
                a->kind == EXPR_CHAR || a->kind == EXPR_IDENT || a->kind == EXPR_PATH || a->kind == EXPR_CLOSURE ||
                (a->kind == EXPR_UNARY && a->op == TOK_AMP)) continue;
            arg->args[i] = named(p, add_value(p, before, "arg", a), a->span);
        }
    bool leaves = false;
    for (Expr *e = arg->kind == EXPR_BLOCK || arg->kind == EXPR_CLOSURE ? NULL : arg; e && !leaves; e = e->callee ? e->callee : e->lhs)
        leaves = e->kind == EXPR_TRY || e->kind == EXPR_RETURN;
    no_exits(p, leaves, arg);
    call->args[0] = lift(p, arg, true);
    call->callee = path_to(p, "std", "task", call->callee->path_len ? call->callee->path_segs[call->callee->path_len - 1] : call->callee->str_val, call->callee->span);
    call->spawns = true;
    if (!before->stmt_count) return call;
    before->tail_expr = call;
    before->spawns = true;
    return before;
}
/* A handle, or what holds a future, given to timeout, join! or select! is waited for. */
static Expr *awaited(Parser *p, Expr *left);
static Expr *waited_for(Parser *p, Expr *op) {
    if (op->kind == EXPR_UNARY && op->op == TOK_AMP && op->rhs->kind == EXPR_UNARY && op->rhs->op == TOK_STAR) {  /* `&mut *lent` */
        Expr *of = op->rhs->rhs;
        if (of->kind == EXPR_IDENT || of->kind == EXPR_FIELD) op = of;
    }
    if (op->kind == EXPR_UNARY && op->op == TOK_AMP && (op->rhs->kind == EXPR_IDENT || op->rhs->kind == EXPR_FIELD)) op = op->rhs;
    return op->kind == EXPR_IDENT || op->kind == EXPR_FIELD || op->spawns ? awaited(p, op) : op;
}
/* The arguments of a future are worked out where it is made, so a `?` among them belongs to the function around. */
static void arguments_first(Parser *p, Expr *before, Expr *arg) {
    if ((arg->kind != EXPR_CALL && arg->kind != EXPR_METHOD_CALL) || arg->spawns) return;
    for (int i = 0; i < arg->arg_count; ++i) {
        Expr *a = arg->args[i];
        if (a->kind == EXPR_INT || a->kind == EXPR_STR || a->kind == EXPR_BOOL || a->kind == EXPR_FLOAT ||
            a->kind == EXPR_CHAR || a->kind == EXPR_IDENT || a->kind == EXPR_PATH || a->kind == EXPR_CLOSURE) continue;
        arg->args[i] = named(p, add_value(p, before, "arg", a), a->span);
    }
}
/* `task::timeout(ms, op)`: a deadline for this thread while op runs. */
static Expr *timed(Parser *p, Expr *call, bool exits) {
    Span at = call->span;
    Expr *all = node(p, EXPR_BLOCK, at);
    if (exits) {
        Expr *of = call->args[1];
        arguments_first(p, all, of);
        bool leaves = false;
        for (Expr *e = of->kind == EXPR_BLOCK || of->kind == EXPR_CLOSURE ? NULL : of; e && !leaves; e = e->callee ? e->callee : e->lhs)
            leaves = e->kind == EXPR_TRY || e->kind == EXPR_RETURN;
        no_exits(p, leaves || of->kind == EXPR_BLOCK, of);
    }
    Expr *op = waited_for(p, call->args[1]);
    do_first(p, all, task_call(p, "__deadline_push", call->args[0], at));
    if (op->stop_scope) {
        Expr *around = node(p, EXPR_BLOCK, op->span);
        around->tail_expr = op;
        op = around;
    }
    op->stop_scope = true;
    char *value = add_value(p, all, "timed", op);
    Expr *choose = node(p, EXPR_IF, at), *late = node(p, EXPR_BLOCK, at), *on_time = node(p, EXPR_BLOCK, at);
    choose->cond = task_call(p, "__deadline_pop", NULL, at);
    Expr *why = node(p, EXPR_STR, at);
    why->str_val = "deadline has elapsed";
    why->str_len = strlen(why->str_val);
    Expr *text = call_of(p, path_to(p, "String", "from", NULL, at), at);
    APPEND(p, text->args, text->arg_count, why);
    Expr *err = call_of(p, named(p, "Err", at), at), *ok = call_of(p, named(p, "Ok", at), at);
    APPEND(p, err->args, err->arg_count, text);
    APPEND(p, ok->args, ok->arg_count, named(p, value, at));
    late->tail_expr = err;
    on_time->tail_expr = ok;
    choose->then_branch = late;
    choose->else_branch = on_time;
    all->tail_expr = choose;
    return all;
}
/* `join!(a, b)`: each in a task of its own, then all results. */
static Expr *joined(Parser *p, Expr *macro) {
    Span at = macro->span;
    p->module->abstract = true;  /* generic.c finds out what the arms use, and how */
    Expr *all = node(p, EXPR_BLOCK, at), *results = node(p, EXPR_TUPLE, at);
    p->arms = ++p->lifted;
    for (int i = 0; i < macro->arg_count; ++i) {
        char *n = add_value(p, all, "join", spawn_of(p, waited_for(p, macro->args[i]), false, macro->args[i]->span));
        APPEND(p, results->args, results->arg_count, task_call(p, i + 1 < macro->arg_count ? "__part" : "__output", named(p, n, at), at));
    }
    all->tail_expr = results;
    all->awaited = true;
    return all;
}
/* `select! { x = a => .., _ = b => .. }`: the arms run in tasks; the first that takes something or finishes wins and the
 * others are stopped before its branch runs. */
static Expr *selected(Parser *p, Span at) {
    p->module->abstract = true;
    Expr *all = node(p, EXPR_BLOCK, at);
    Pattern *pats[32];
    Expr *futures[32], *bodies[32];
    int n = 0;
    expect(p, TOK_LBRACE);
    Expr *in_order = node(p, EXPR_BOOL, at);
    if (kind(p) == TOK_IDENT && text_is(look(p, 0), "biased")) { take(p); expect(p, TOK_SEMI); in_order->bool_val = true; }
    while (kind(p) != TOK_RBRACE) {
        if (n == 32) fail(p, "select! takes at most 32 arms");
        pats[n] = pattern(p);
        expect(p, TOK_EQ);
        int before = p->exits;
        futures[n] = expression(p);
        no_exits(p, p->exits != before, futures[n]);
        if (kind(p) != TOK_FATARROW) fail(p, "expected `=>`; select! has no guards");
        take(p);
        bodies[n] = expression(p);
        ++n;
        if (!eat(p, TOK_COMMA) && !block_like(bodies[n - 1])) break;
    }
    expect(p, TOK_RBRACE);
    if (!n) fail(p, "select! needs an arm");
    do_first(p, all, task_call(p, "__select_begin", in_order, at));
    p->arms = ++p->lifted;
    char *handles[32];
    for (int i = 0; i < n; ++i) {
        Expr *arm = spawn_of(p, waited_for(p, futures[i]), false, futures[i]->span);
        arm->args[0]->stop_scope = true;
        handles[i] = add_value(p, all, "arm", arm);
    }
    Expr *wait = task_call(p, "__select_wait", NULL, at);
    wait->awaited = true;
    char *winner = add_value(p, all, "winner", wait);
    Expr *choose = NULL;
    for (int i = n - 1; i >= 0; --i) {
        Expr *branch = node(p, EXPR_BLOCK, bodies[i]->span);
        add_let(p, branch, pats[i], task_call(p, "__output", named(p, handles[i], at), at));
        branch->tail_expr = bodies[i];
        if (!choose) { choose = branch; continue; }
        Expr *test = node(p, EXPR_IF, at), *is = node(p, EXPR_BINARY, at), *index = node(p, EXPR_INT, at);
        index->int_val = i;
        is->lhs = named(p, winner, at);
        is->op = TOK_EQEQ;
        is->rhs = index;
        test->cond = is;
        test->then_branch = branch;
        test->else_branch = choose;
        choose = test;
    }
    all->tail_expr = choose;
    return all;
}
/* `x.await` */
static Expr *awaited(Parser *p, Expr *left) {
    if (!left->spawns && !left->awaited &&
        (left->kind == EXPR_CALL || left->kind == EXPR_METHOD_CALL || left->kind == EXPR_BLOCK)) {
        left->awaited = true;
        return left;
    }
    Expr *e = task_call(p, "__await", left, left->span);
    e->awaited = true;
    return e;
}
static size_t word(const char *s) {
    size_t n = 0;
    while (isalnum((unsigned char)s[n]) || s[n] == '_' || (unsigned char)s[n] > 127) ++n;
    return n && !isdigit((unsigned char)*s) ? n : 0;
}
/* Which argument a name in a text is; one that is not there yet is added. */
static void shown_name(Parser *p, Expr *e, int at, int given, const char *s, size_t n, StrBuf *out) {
    char *key = arena_strndup(p->arena, s, n);
    for (const ClackRename *r = p->renames; r; r = r->next)
        if (r->serial == e->args[at]->int_val && !strcmp(r->from, key)) { key = arena_strdup(p->arena, r->to); break; }
    int k = at + 1;
    for (; k < e->arg_count; ++k) {
        const Expr *a = e->args[k];
        if (k >= given ? !strcmp(a->for_var, key) : a->kind == EXPR_ASSIGN && a->op == TOK_EQ && a->lhs->kind == EXPR_IDENT && !strcmp(a->lhs->str_val, key)) break;
    }
    if (k == e->arg_count) {
        Expr *one = named(p, known_as(p, key), e->args[at]->span);
        one->for_var = key;
        APPEND(p, e->args, e->arg_count, one);
    }
    char index[16];
    snprintf(index, sizeof(index), "%d", k - at - 1);
    sb_push_str(out, index);
}
/* `println!("{n}")` is `println!("{0}", n)`: from here on a name in the text is an argument like any other. `n = 3` as an argument gives one. */
static void names_in_text(Parser *p, Expr *e) {
    static const char *const told[] = {"println", "print", "eprintln", "eprint", "format", "panic", "unreachable", "todo", "unimplemented",
        "assert", "debug_assert", "write", "writeln", "assert_eq", "assert_ne"};
    int at = -1, given = e->arg_count, plain = 0;
    bool some = false;
    for (int i = 0; i < 15; ++i) if (!strcmp(told[i], e->method_name)) at = i < 9 ? 0 : i < 13 ? 1 : 2;
    if (at < 0 || at >= given) return;
    Expr *text = e->args[at];
    if (text->kind != EXPR_STR || !text->str_val) return;
    const char *over = text->str_val + (text->str_len ? text->str_len : strlen(text->str_val));  /* a text may have a zero in it */
    StrBuf out = {0};
    bool stars = strstr(text->str_val, ".*") != NULL;  /* `{:.*}` takes two: first how many decimals. Then every argument gets its number written */
    int next = 0;
    for (const char *s = text->str_val; s < over;) {
        if (*s != '{' || s[1] == '{') { sb_push_len(&out, s, *s == '{' ? 2 : 1); s += *s == '{' ? 2 : 1; continue; }
        sb_push_str(&out, "{");
        size_t n = word(++s);
        if (*s == '}' || *s == ':') ++plain;
        int decimals = -1;
        if (stars) { const char *end = strchr(s, '}'), *star = strstr(s, ".*"); if (end && star && star < end) decimals = next++; }
        if (n && (s[n] == '}' || s[n] == ':')) { shown_name(p, e, at, given, s, n, &out); some = true; s += n; }
        else if (stars && (*s == '}' || *s == ':')) { sb_printf(&out, "%d", next++); some = true; }
        while (s < over && *s != '}') {
            if (decimals >= 0 && *s == '.' && s[1] == '*') { sb_printf(&out, ".%d$", decimals); s += 2; }
            else if (*s != ':' && (n = word(s)) && s[n] == '$') { shown_name(p, e, at, given, s, n, &out); some = true; s += n; }
            else sb_push_len(&out, s++, 1);
        }
    }
    if (some && plain <= given - at - 1) {
        for (int k = at + 1; k < given; ++k) if (e->args[k]->kind == EXPR_ASSIGN && e->args[k]->op == TOK_EQ) e->args[k] = e->args[k]->rhs;
        text->str_val = arena_strndup(p->arena, out.data ? out.data : "", out.len);
        if (text->str_len) text->str_len = out.len;
    } else e->arg_count = given;
    sb_free(&out);
}
static char *join_path(Parser *p, const Expr *e) {
    StrBuf path = {0};
    for (int i = 0; i < e->path_len; ++i) { if (i) sb_push_str(&path, "::"); sb_push_str(&path, e->path_segs[i]); }
    char *s = arena_strndup(p->arena, path.data, path.len);
    sb_free(&path);
    return s;
}
static Expr *flag(Parser *p, bool value, Span at) {
    Expr *e = node(p, EXPR_BOOL, at);
    e->bool_val = value;
    return e;
}
static Expr *matches_macro(Parser *p, Span at);
/* `json!({ "key": value, .. })` calls what serde_json makes of it: an object of keys and values by turns, a list, null, or any value. */
static Expr *json_call(Parser *p, char *what, Span at) {
    Expr *e = node(p, EXPR_CALL, at), *f = node(p, EXPR_PATH, at);
    APPEND(p, f->path_segs, f->path_len, "serde_json");
    APPEND(p, f->path_segs, f->path_len, what);
    size_t n = strlen(what) + sizeof("serde_json::");
    f->str_val = arena_alloc(p->arena, n);
    snprintf(f->str_val, n, "serde_json::%s", what);
    e->callee = f;
    return e;
}
static Expr *json_value(Parser *p) {
    Span at = here(p);
    bool object = kind(p) == TOK_LBRACE;
    if (object || kind(p) == TOK_LBRACKET) {
        TokenKind close = object ? TOK_RBRACE : TOK_RBRACKET;
        Expr *e = json_call(p, object ? "object__" : "array__", at);
        take(p);
        while (kind(p) != close) {
            if (object) { Expr *key = expression(p); expect(p, TOK_COLON); APPEND(p, e->args, e->arg_count, key); }
            Expr *value = json_value(p);
            APPEND(p, e->args, e->arg_count, value);
            if (!eat(p, TOK_COMMA)) break;
        }
        expect(p, close);
        return finish(p, e);
    }
    if (kind(p) == TOK_IDENT && !strcmp(text(p, look(p, 0)), "null")) { take(p); return finish(p, json_call(p, "null__", at)); }
    Expr *e = json_call(p, "value__", at), *value = expression(p);
    APPEND(p, e->args, e->arg_count, value);
    return finish(p, e);
}
static Expr *json_macro(Parser *p) {
    TokenKind open = kind(p), close = open == TOK_LPAREN ? TOK_RPAREN : open == TOK_LBRACE ? TOK_RBRACE : TOK_RBRACKET;
    if (open != TOK_LPAREN && open != TOK_LBRACE && open != TOK_LBRACKET) fail(p, "expected a delimited macro argument list");
    take(p);
    Expr *e = json_value(p);
    eat(p, TOK_COMMA);
    expect(p, close);
    return e;
}
static Expr *expanded_expr(Parser *p, const ClackMacro *m, Span at) {
    Stream was = read_from(p, expansion(p, m, at));
    ++p->expanding;
    Expr *e = expression(p);
    eat(p, TOK_SEMI);
    expansion_done(p, was);
    return e;
}
/* `stringify!` and `cfg!` take their argument as it is written. */
static Expr *raw_macro(Parser *p, Span at, bool cfg) {
    if (kind(p) != TOK_LPAREN && kind(p) != TOK_LBRACE && kind(p) != TOK_LBRACKET) fail(p, "expected a delimited macro argument list");
    Expr *e = node(p, cfg ? EXPR_BOOL : EXPR_STR, at);
    int from = p->pos + 1;
    skip_tree(p);
    if (cfg) e->bool_val = clack_cfg_holds(p->tokens->items, &from);
    else {
        e->str_val = clack_stringify(p->arena, p->tokens->items, from, p->pos - 1);
        e->str_len = strlen(e->str_val);
    }
    return finish(p, e);
}
static Expr *built_in(Parser *p, Expr *e) {
    if (!strcmp(e->method_name, "write") || !strcmp(e->method_name, "writeln")) {  /* `to.write_fmt(format!(..))`, as in Rust */
        bool line = e->method_name[5] == 'l';
        if (!e->arg_count || (!line && e->arg_count < 2)) fail(p, "write! takes where to write, then the text");
        Expr *made = node(p, EXPR_MACRO_CALL, e->span), *call = node(p, EXPR_METHOD_CALL, e->span);
        made->method_name = made->str_val = "format";
        made->op = TOK_LPAREN;
        for (int i = 1; i < e->arg_count; ++i) APPEND(p, made->args, made->arg_count, e->args[i]);
        if (line) {
            if (!made->arg_count) {
                Expr *empty = node(p, EXPR_STR, e->span);
                empty->str_val = "";
                APPEND(p, made->args, made->arg_count, empty);
            }
            Expr *t = made->args[0];
            if (t->kind != EXPR_STR) fail(p, "writeln! needs its text written out");
            size_t len = t->str_len;
            char *with = arena_alloc(p->arena, len + 2);
            if (len) memcpy(with, t->str_val, len);
            with[len] = '\n';
            t->str_val = with; t->str_len = len + 1;
        }
        made->span = e->span;
        call->callee = e->args[0];
        call->method_name = call->str_val = "write_fmt";
        APPEND(p, call->args, call->arg_count, made);
        return call;
    }
    if (!strcmp(e->method_name, "dbg") && e->arg_count == 1) {  /* shows the value and gives it back */
        Span at = p->expanding > p->including ? p->call : e->span;
        char where[32];
        snprintf(where, sizeof(where), "[line %u] ", at.line);
        Expr *all = node(p, EXPR_BLOCK, e->span), *show = node(p, EXPR_MACRO_CALL, e->span), *form = node(p, EXPR_STR, e->span), *head = node(p, EXPR_STR, e->span);
        show->method_name = show->str_val = "eprintln";
        show->op = TOK_LPAREN;
        form->str_val = "{}{:?}"; form->str_len = 6;
        head->str_val = arena_strdup(p->arena, where); head->str_len = strlen(where);
        char *value = "dbg__";
        APPEND(p, show->args, show->arg_count, form);
        APPEND(p, show->args, show->arg_count, head);
        APPEND(p, show->args, show->arg_count, named(p, value, e->span));
        Stmt *keep = let(p, plain_pattern(p, value, false, e->span), e->args[0], e->span), *print = NEW(p, Stmt);
        *print = (Stmt){.kind = STMT_EXPR, .span = e->span, .expr = show, .has_semi = true};
        APPEND(p, all->stmts, all->stmt_count, keep);
        APPEND(p, all->stmts, all->stmt_count, print);
        all->tail_expr = named(p, value, e->span);
        return all;
    }
    const char *error = NULL;
    Expr *r = clack_builtin(p->arena, e, p->expanding > p->including ? p->call : e->span, &error);
    if (error) diag_add(p->diags, DIAG_ERROR, "CL2002", e->span, error, NULL);
    return r;
}
static bool of_language(const char *n) {
    static const char *const all[] = {"i64","usize","i32","u8","u64","u32","f64","char","f32","i8","i16","i128","isize","u16","u128",NULL};
    for (int i = 0; all[i]; ++i) if (!strcmp(n, all[i])) return true;
    return false;
}
/* A method that is written in Clack takes the library, and with it the stage that knows types with parameters (generic.c). */
static void library_name(Parser *p, const char *name) {
    int k = name ? clack_library_method(name) : 0;
    if (k) p->module->methods = true;
    if (k > 1) p->module->abstract = true;
}
static Expr *path_expr(Parser *p, bool allow_struct) {
    Expr *e = node(p, EXPR_IDENT, here(p));
    char *seg;
    int type_ends = 1;  /* the parts of the path that name the type */
    if (eat(p, TOK_LT)) {  /* `<T as Trait>::f` */
        e->on_type = parse_type(p);
        seg = e->on_type->name ? e->on_type->name : "_";
        if (e->on_type->kind == TY_ASSOC && eat(p, TOK_AS)) e->on_trait = trait_type(p);
        else if (eat(p, TOK_AS)) { TypeExpr *t = NEW(p, TypeExpr), *of = e->on_type; *t = *of; t->of_trait = trait_type(p); e->on_type = t; if (t->kind == TY_NAMED) APPEND(p, p->module->types, p->module->type_count, t); }
        close_angle(p);
        if (kind(p) != TOK_COLONCOLON) fail(p, "expected `::`");
        p->module->abstract = true;
    } else {
        eat(p, TOK_COLONCOLON);
        seg = known_as(p, name(p));
        if (kind(p) == TOK_COLONCOLON && is_param(p, seg)) {
            e->on_type = NEW(p, TypeExpr);
            *e->on_type = (TypeExpr){.kind = TY_PARAM, .name = seg, .span = e->span};
        }
        if (!strcmp(seg, "Box")) p->module->abstract = true;
    }
    e->str_val = seg;
    while (eat(p, TOK_COLONCOLON)) {
        if (kind(p) == TOK_IDENT && (!strcmp(text(p, look(p, 0)), "try_from") || !strcmp(text(p, look(p, 0)), "successors") || (!strcmp(text(p, look(p, 0)), "from_fn") && !strcmp(seg, "array")) || !strncmp(text(p, look(p, 0)), "from_raw_parts", 14))) p->module->abstract = true;
        if (kind(p) == TOK_LT || kind(p) == TOK_SHL) {
            TypeExpr args = {0};
            type_args(p, &args);
            if (kind(p) != TOK_COLONCOLON) { if (args.arg_count == 1) e->made_type = args.args[0]; e->targs = args.args; e->targ_count = args.arg_count; continue; }
            e->on_type = NEW(p, TypeExpr);
            *e->on_type = (TypeExpr){.kind = TY_NAMED, .name = e->path_len ? join_path(p, e) : seg, .args = args.args, .arg_count = args.arg_count, .span = e->span};
            APPEND(p, p->module->types, p->module->type_count, e->on_type);
            type_ends = e->path_len ? e->path_len : 1;
            continue;
        }
        if (e->on_type && e->path_len > type_ends) {  /* `T::Item::f` */
            TypeExpr *t = NEW(p, TypeExpr);
            *t = (TypeExpr){.kind = TY_ASSOC, .inner = e->on_type, .name = seg, .span = e->span};
            e->on_type = t;
        }
        if (!e->path_len) APPEND(p, e->path_segs, e->path_len, e->str_val);
        seg = name(p);
        APPEND(p, e->path_segs, e->path_len, seg);
    }
    if (e->path_len) {
        e->kind = EXPR_PATH;
        StrBuf path = {0};
        for (int i = 0; i < e->path_len; ++i) {
            if (i) sb_push_str(&path, "::");
            sb_push_str(&path, e->path_segs[i]);
        }
        e->str_val = arena_strdup(p->arena, path.data);
        sb_free(&path);
    }
    const ClackMacro *theirs = kind(p) == TOK_BANG && e->path_len == 2 ? clack_exported(p->arena, e->path_segs[0], seg) : NULL;
    if (theirs) { take(p); return expanded_expr(p, theirs, e->span); }
    if (!strcmp(seg, "json") && kind(p) == TOK_BANG) { take(p); return json_macro(p); }
    if (kind(p) == TOK_BANG && !strcmp(seg, "select") && look(p, 1)->kind == TOK_LBRACE) {
        take(p);
        return finish(p, selected(p, e->span));
    }
    if (!strcmp(seg, "matches") && kind(p) == TOK_BANG && look(p, 1)->kind == TOK_LPAREN) return matches_macro(p, e->span);
    if (eat(p, TOK_BANG)) {
        const ClackMacro *m = e->path_len ? NULL : !strcmp(seg, "include") ? included(p, e->span) : macro_named(p, seg);
        if (m) return expanded_expr(p, m, e->span);
        static const char *const built_ins[] = {"stringify","cfg","format","println","print","eprintln","eprint","vec","write","writeln","panic","assert","assert_eq","assert_ne","debug_assert","debug_assert_eq","debug_assert_ne","unreachable","todo","unimplemented","env","option_env","concat","include_str","include_bytes","line","column","file","module_path","format_args","join","matches","select",NULL};
        bool built = e->path_len != 0;
        for (int i = 0; !built && built_ins[i]; ++i) built = !strcmp(built_ins[i], seg);
        if (!built && (m = clack_macro_used(p->arena, p->file, p->module->file_id, seg))) return expanded_expr(p, m, e->span);
        if (!strcmp(seg, "stringify") || !strcmp(seg, "cfg")) return raw_macro(p, e->span, *seg == 'c');
        if (!strncmp(seg, "debug_assert_", 13)) e->debug_only = true;
        if (!strcmp(seg, "debug_assert_eq")) seg = "assert_eq", e->str_val = seg;
        if (!strcmp(seg, "debug_assert_ne")) seg = "assert_ne", e->str_val = seg;
        if (!strcmp(seg, "format_args")) seg = "format", e->str_val = seg;
        e->kind = EXPR_MACRO_CALL;
        e->method_name = seg;
        e->op = kind(p);
        int before = p->exits;
        if (eat(p, TOK_LPAREN)) arguments(p, e, TOK_RPAREN);
        else if (eat(p, TOK_LBRACE)) arguments(p, e, TOK_RBRACE);
        else if (eat(p, TOK_LBRACKET)) arguments(p, e, TOK_RBRACKET);
        else fail(p, "expected a delimited macro argument list");
        names_in_text(p, e);
        if (!strcmp(seg, "join") && e->op == TOK_LPAREN) {
            no_exits(p, p->exits != before, e);
            return joined(p, finish(p, e));
        }
        return built_in(p, finish(p, e));
    } else if (allow_struct && eat(p, TOK_LBRACE)) struct_lit(p, e);
    if (e->kind == EXPR_IDENT && !e->path_len) for (struct Future_ *f = p->futures; f; f = f->up) if (!strcmp(f->name, seg)) { if (f->waits) { Expr *run = call_of(p, finish(p, e), e->span); run->named_later = true; return finish(p, run); } break; }
    if (e->path_len > 1 && !strcmp(seg, "leak")) library_name(p, seg);
    if (e->path_len == 2 && !strcmp(e->path_segs[0], "Default")) p->module->abstract = true;  /* what is wanted says of which type */
    if (e->path_len == 2 && of_language(e->path_segs[0])) { if (!strcmp(seg, "from") || !strcmp(seg, "try_from")) p->module->abstract = true; library_name(p, seg); }
    if (e->path_len || e->kind == EXPR_STRUCT_LIT || (e->kind == EXPR_IDENT && *seg >= 'A' && *seg <= 'Z')) APPEND(p, p->module->paths, p->module->path_count, e);
    if (e->kind == EXPR_IDENT && !e->path_len && kind(p) != TOK_LPAREN && variable_of_c(p, seg)) return finish(p, call_of(p, finish(p, e), e->span));
    return finish(p, e);
}

/* `matches!(x, a | b if c)` is `match x { a | b if c => true, _ => false }` that takes nothing out of x. */
static Expr *matches_macro(Parser *p, Span at) {
    take(p); take(p);
    Expr *e = node(p, EXPR_MATCH, at);
    e->peeks = true;
    e->cond = expression(p);
    expect(p, TOK_COMMA);
    MatchArm yes = {.span = here(p), .body = flag(p, true, at)}, no = {.span = at, .pat = plain_pattern(p, NULL, false, at), .body = flag(p, false, at)};
    yes.pat = pattern(p);
    if (eat(p, TOK_IF)) yes.guard = expression(p);
    eat(p, TOK_COMMA);
    expect(p, TOK_RPAREN);
    e->cond = lent_for(p, yes.pat, e->cond);
    add_arm(p, e, yes);
    add_arm(p, e, no);
    return finish(p, e);
}
static Expr *closure(Parser *p, bool allow_struct) {
    Expr *e = node(p, EXPR_CLOSURE, here(p)); e->in_unsafe = p->in_unsafe > 0;
    if (kind(p) == TOK_IDENT) { take(p); e->moves = true; }
    if (!eat(p, TOK_OROR)) {
        expect(p, TOK_PIPE);
        while (kind(p) != TOK_PIPE) {
            Param param = {.span = here(p)};
            param.pat = single_pattern(p);
            param.name = param.pat->name;
            if (eat(p, TOK_COLON)) param.type = parse_type(p);
            param.span = through(p, param.span);
            APPEND(p, e->closure_params, e->closure_param_count, param);
            if (!eat(p, TOK_COMMA)) break;
        }
        expect(p, TOK_PIPE);
    }
    if (eat(p, TOK_ARROW)) e->closure_ret = parse_type(p);
    int before = p->exits;
    e->rhs = expr_bp(p, 0, allow_struct);
    p->exits = before;  /* a `?` in it leaves only the closure */
    return finish(p, e);
}
/* `async { .. }`, `async move { .. }` and `async |x| ..`; NULL where `async` is only a name. */
static Expr *async_expr(Parser *p, bool allow_struct) {
    int moves = look(p, 1)->kind == TOK_IDENT && text_is(look(p, 1), "move");
    TokenKind next = look(p, 1 + moves)->kind;
    if (next == TOK_PIPE || next == TOK_OROR) { take(p); return closure(p, allow_struct); }
    if (next != TOK_LBRACE) return NULL;
    take(p);
    if (moves) take(p);
    int before = p->exits;
    Expr *e = block(p);
    e->async_block = true;
    e->moves = moves;
    e->here = p->exits != before;
    p->exits = before;
    return e;
}

static Expr *copied_place(Parser *p, const Expr *e);
static bool is_place(const Expr *e);
/* `match x { Some(ref a) if a == b => .., Some(a) => .. }`: the first arm lends, and the second takes. One `match` for each. */
static Expr *lent_then_taken(Parser *p, Expr *e) {
    int lent = 0;
    while (lent < e->arm_count && e->arms[lent].pat->by_ref && e->arms[lent].guard) ++lent;
    if (!lent || lent == e->arm_count || e->cond->kind != EXPR_UNARY || e->cond->op != TOK_AMP) return e;
    bool names = false;
    for (int i = lent; i < e->arm_count; ++i) { if (e->arms[i].pat->by_ref) return e; names |= gives_names(e->arms[i].pat); }
    Expr *again = names && is_place(e->cond->rhs) ? copied_place(p, e->cond->rhs) : NULL, *whole = e;
    if (!again && names && makes_value(e->cond->rhs)) {  /* `match made() { made => match made { .. } }` */
        char *made = temporary(p, "made"); whole = node(p, EXPR_MATCH, e->span); whole->cond = e->cond->rhs;
        add_arm(p, whole, (MatchArm){.pat = plain_pattern(p, made, e->cond->is_mut_ref, e->span), .body = e, .span = e->span});
        e->cond->rhs = named(p, made, e->span); again = named(p, made, e->span);
    }
    if (!again) return e;
    Expr *rest = node(p, EXPR_MATCH, e->span);
    rest->cond = again;
    for (int i = lent; i < e->arm_count; ++i) APPEND(p, rest->arms, rest->arm_count, e->arms[i]);
    e->arm_count = lent;
    Pattern *any = NEW(p, Pattern);
    *any = (Pattern){.kind = PAT_WILDCARD, .span = e->span};
    MatchArm other = {.pat = any, .body = finish(p, rest), .span = e->span};
    APPEND(p, e->arms, e->arm_count, other);
    if (whole != e) { finish(p, e); finish(p, whole); }
    return whole;
}
static Expr *match_expr(Parser *p) {
    Expr *e = node(p, EXPR_MATCH, take(p)->span);
    e->cond = expr_bp(p, 0, false);
    expect(p, TOK_LBRACE);
    while (kind(p) != TOK_RBRACE) {
        skip_unbuilt(p, false);
        if (kind(p) == TOK_RBRACE) break;
        skip_attributes(p);
        MatchArm arm = {.span = here(p)};
        arm.pat = pattern(p);
        if (eat(p, TOK_IF)) arm.guard = expression(p);
        expect(p, TOK_FATARROW);
        arm.body = parse_bp(p, 0, true, true);  /* an arm that is a block ends at its `}`: `(a, b)` and `[..]` after it are patterns */
        arm.span = through(p, arm.span);
        e->cond = lent_for(p, arm.pat, e->cond);
        add_arm(p, e, arm);
        if (!eat(p, TOK_COMMA) && !block_like(arm.body)) break;
    }
    expect(p, TOK_RBRACE);
    return finish(p, lent_then_taken(p, e));
}

/* `for (i, x) in list.enumerate() { .. }` counts in a variable of its own; any other pattern takes apart what the loop gives. */
static Expr *loop_apart(Parser *p, Expr *loop, Pattern *pat) {
    Expr *iter = loop->for_iter, *body = loop->then_branch;
    Stmt **ahead = NULL; int count = 0;
    if (iter->kind == EXPR_METHOD_CALL && iter->method_name && !strcmp(iter->method_name, "enumerate") && !iter->arg_count && pat->sub_count == 2 &&
        (pat->subpats[1]->kind == PAT_IDENT || pat->subpats[1]->kind == PAT_WILDCARD)) {
        char *at = "at__", *item = pat->subpats[1]->name ? pat->subpats[1]->name : "item__";
        Expr *start = node(p, EXPR_INT, pat->span), *next = node(p, EXPR_ASSIGN, pat->span);
        start->num_suffix = "usize";
        next->lhs = named(p, at, pat->span); next->op = TOK_PLUSEQ;
        next->rhs = node(p, EXPR_INT, pat->span); next->rhs->int_val = 1;
        APPEND(p, ahead, count, let(p, pat->subpats[0], named(p, at, pat->span), pat->span));
        Stmt *add = NEW(p, Stmt);
        *add = (Stmt){.kind = STMT_EXPR, .span = pat->span, .expr = next, .has_semi = true};
        APPEND(p, ahead, count, add);
        loop->for_var = item;
        loop->for_iter = iter->callee;
        Expr *all = node(p, EXPR_BLOCK, loop->span);
        APPEND(p, all->stmts, all->stmt_count, let(p, plain_pattern(p, at, true, pat->span), start, pat->span));
        all->tail_expr = loop;
        loop = finish(p, all);
    } else {
        loop->for_var = "item__";
        APPEND(p, ahead, count, let(p, pat, lent_for(p, pat, named(p, "item__", pat->span)), pat->span));
    }
    for (int i = 0; i < body->stmt_count; ++i) APPEND(p, ahead, count, body->stmts[i]);
    body->stmts = ahead; body->stmt_count = count;
    return loop;
}

static Expr *control(Parser *p);
/* Whether the condition at hand is a chain: a `let` and a `&&`, as in `a && let P = b` or `let P = a && b`. */
static bool chained(Parser *p) {
    int deep = 0;
    bool pattern = false, let = false, and = false;
    for (int i = 0; look(p, i)->kind != TOK_EOF; ++i) {
        TokenKind k = look(p, i)->kind;
        if (k == TOK_LPAREN || k == TOK_LBRACKET || (pattern && k == TOK_LBRACE)) ++deep;
        else if (k == TOK_RPAREN || k == TOK_RBRACKET || (pattern && k == TOK_RBRACE)) --deep;
        else if (deep) continue;
        else if (k == TOK_LET) pattern = let = true;
        else if (k == TOK_EQ) pattern = false;
        else if (k == TOK_ANDAND && !pattern) and = true;
        else if (k == TOK_LBRACE || k == TOK_SEMI) break;
    }
    return let && and;
}
/* The links from here on, around `inner`: a `let` is a match and anything else an `if`, each doing nothing when it does not fit. */
static Expr *links(Parser *p, Expr **body, bool loops, Span at) {
    Pattern *pat = NULL;
    if (eat(p, TOK_LET)) { pat = pattern(p); expect(p, TOK_EQ); }
    Expr *of = expr_bp(p, BP_AND_LINK, false), *inner;
    if (eat(p, TOK_ANDAND)) inner = links(p, body, loops, at);
    else {
        if (loops && eat(p, TOK_INVARIANT)) braced_expr(p);
        Expr *then = block(p);
        inner = node(p, EXPR_BLOCK, at);
        if (loops) {  /* the body, then the next round */
            Stmt *s = NEW(p, Stmt);
            *s = (Stmt){.kind = STMT_EXPR, .span = then->span, .expr = then, .has_semi = true};
            APPEND(p, inner->stmts, inner->stmt_count, s);
            inner->tail_expr = node(p, EXPR_CONTINUE, at);
        } else {
            inner->tail_expr = node(p, EXPR_BREAK, at);
            inner->tail_expr->label = "'chain__";
            inner->tail_expr->rhs = then;
        }
        *body = then;
    }
    if (pat) return match_one(p, pat, of, inner, node(p, EXPR_BLOCK, at), at);
    Expr *e = node(p, EXPR_IF, at);
    e->cond = of;
    e->then_branch = inner;
    return finish(p, e);
}
/* `if a && let .. { x } else { y }` is `'c: { if a { match .. { P => break 'c x, _ => {} } } y }`, and a `while` of that kind
 * a `loop` that goes on from the innermost of them and breaks otherwise. */
static Expr *chain(Parser *p, ExprKind k, Span at) {
    Expr *body = NULL;
    Stmt *s = NEW(p, Stmt);
    *s = (Stmt){.kind = STMT_EXPR, .span = at, .expr = links(p, &body, k == EXPR_WHILE, at), .has_semi = true};
    Expr *e = node(p, EXPR_LOOP, at);
    e->then_branch = node(p, EXPR_BLOCK, at);
    APPEND(p, e->then_branch->stmts, e->then_branch->stmt_count, s);
    Expr *out = node(p, EXPR_BREAK, at);
    if (k == EXPR_IF) {
        out->label = e->label = "'chain__";
        e->labelled_block = true;
        out->rhs = !eat(p, TOK_ELSE) ? node(p, EXPR_BLOCK, at) : kind(p) == TOK_IF ? control(p) : block(p);
    }
    e->then_branch->tail_expr = out;
    return finish(p, e);
}
static Expr *control(Parser *p) {
    enter(p);
    const Token *t = take(p);
    ExprKind k = t->kind == TOK_IF ? EXPR_IF : t->kind == TOK_LOOP ? EXPR_LOOP :
                 t->kind == TOK_FOR ? EXPR_FOR : EXPR_WHILE;
    Expr *e = node(p, k, t->span);
    Pattern *apart = NULL;
    if (k != EXPR_LOOP && k != EXPR_FOR && chained(p)) {
        --p->depth;
        return chain(p, k, t->span);
    }
    if (k != EXPR_LOOP && k != EXPR_FOR && eat(p, TOK_LET)) {
        Pattern *pat = pattern(p);
        expect(p, TOK_EQ);
        Expr *of = expr_bp(p, BP_AND_LINK, false);
        if (k == EXPR_WHILE && eat(p, TOK_INVARIANT)) e->invariant_expr = braced_expr(p);
        Expr *then = block(p), *other;
        if (k == EXPR_IF) other = !eat(p, TOK_ELSE) ? node(p, EXPR_BLOCK, t->span) : kind(p) == TOK_IF ? control(p) : block(p);
        else other = node(p, EXPR_BREAK, t->span);
        Expr *match = match_one(p, pat, of, then, other, t->span);
        --p->depth;
        if (k == EXPR_IF) return match;
        e->kind = EXPR_LOOP;
        e->then_branch = node(p, EXPR_BLOCK, t->span);
        e->then_branch->tail_expr = match;
        return finish(p, e);
    }
    if (k == EXPR_FOR) {
        if (kind(p) == TOK_IDENT && look(p, 1)->kind == TOK_IN) e->for_var = own_name(p, name(p));
        else apart = pattern(p);
        expect(p, TOK_IN);
        e->for_iter = expr_bp(p, 0, false);
        if (e->for_iter && e->for_iter->kind == EXPR_RANGE && !e->for_iter->lhs) diag_add(p->diags, DIAG_ERROR, "CL2001", e->for_iter->span, "a loop over a range has to know where the range starts", "Write `0..n`.");
        if (cased(e->for_iter)) p->module->abstract = true;
    } else if (k == EXPR_WHILE || k == EXPR_IF) {
        if (k == EXPR_WHILE && eat(p, TOK_INVARIANT)) e->invariant_expr = braced_expr(p);
        e->cond = expr_bp(p, 0, false);
    }
    if (k != EXPR_IF && !e->invariant_expr && eat(p, TOK_INVARIANT)) e->invariant_expr = braced_expr(p);
    e->then_branch = block(p);
    if (k == EXPR_IF && eat(p, TOK_ELSE))
        e->else_branch = kind(p) == TOK_IF ? control(p) : block(p);
    --p->depth;
    finish(p, e);
    return apart ? loop_apart(p, e, apart) : e;
}

/* Binding powers increase with precedence. Postfix expressions bind most
 * tightly. Assignment associates to the right, all binary operators to left. */
enum {
    BP_ASSIGN = 1, BP_RANGE, BP_OR, BP_AND, BP_COMPARE, BP_BITOR, BP_XOR,
    BP_BITAND, BP_SHIFT, BP_ADD, BP_MUL, BP_CAST, BP_PREFIX, BP_POSTFIX
};
static int binding(TokenKind op) {
    switch (op) {
    case TOK_EQ: case TOK_PLUSEQ: case TOK_MINUSEQ: case TOK_STAREQ:
    case TOK_SLASHEQ: case TOK_PERCENTEQ: case TOK_AMPEQ: case TOK_PIPEEQ:
    case TOK_CARETEQ: case TOK_SHLEQ: case TOK_SHREQ: return BP_ASSIGN;
    case TOK_DOTDOT: case TOK_DOTDOTEQ: return BP_RANGE;
    case TOK_OROR: return BP_OR;
    case TOK_ANDAND: return BP_AND;
    case TOK_EQEQ: case TOK_NEQ: case TOK_LT: case TOK_LE: case TOK_GT: case TOK_GE: return BP_COMPARE;
    case TOK_PIPE: return BP_BITOR;
    case TOK_CARET: return BP_XOR;
    case TOK_AMP: return BP_BITAND;
    case TOK_SHL: case TOK_SHR: return BP_SHIFT;
    case TOK_PLUS: case TOK_MINUS: return BP_ADD;
    case TOK_STAR: case TOK_SLASH: case TOK_PERCENT: return BP_MUL;
    case TOK_AS: return BP_CAST;
    case TOK_LPAREN: case TOK_LBRACKET: case TOK_DOT: case TOK_QUESTION: return BP_POSTFIX;
    default: return -1;
    }
}
static bool expr_end(Parser *p, bool allow_struct) {
    switch (kind(p)) {
    case TOK_EOF: case TOK_RBRACE: case TOK_RPAREN: case TOK_RBRACKET:
    case TOK_COMMA: case TOK_SEMI: case TOK_FATARROW: case TOK_INVARIANT: return true;
    case TOK_LBRACE: return !allow_struct;
    default: return false;
    }
}
static Expr *range_expr(Parser *p, Expr *left, const Token *op, bool allow_struct) {
    Expr *e = node(p, EXPR_RANGE, left ? left->span : op->span);
    e->op = op->kind;
    e->range_inclusive = op->kind == TOK_DOTDOTEQ;
    e->lhs = left;
    if (e->range_inclusive || !expr_end(p, allow_struct)) e->rhs = expr_bp(p, BP_RANGE + 1, allow_struct);
    return finish(p, e);
}

static bool is_part(const Expr *e) {
    while (e && (e->kind == EXPR_FIELD || e->kind == EXPR_INDEX)) e = e->lhs;
    return e && e->of_range;
}
/* What can be named twice without doing anything twice. */
static bool is_place(const Expr *e) {
    while (e && (e->kind == EXPR_FIELD || (e->kind == EXPR_INDEX && e->rhs && (e->rhs->kind == EXPR_INT || (e->rhs->kind == EXPR_IDENT && e->rhs->path_len < 2))))) e = e->lhs;
    return e && e->kind == EXPR_IDENT && e->path_len < 2;
}
static Expr *copied_place(Parser *p, const Expr *e) {
    Expr *c = NEW(p, Expr); *c = *e;
    if (e->lhs) c->lhs = copied_place(p, e->lhs);
    if (e->rhs) c->rhs = copied_place(p, e->rhs);
    if (e->kind == EXPR_IDENT && e->path_len) { c->path_segs = NULL; c->path_len = 0; APPEND(p, c->path_segs, c->path_len, e->path_segs[0]); APPEND(p, p->module->paths, p->module->path_count, c); }
    return c;
}
/* `&mut x[a..b]`: the part of x itself, to be changed; a place behind a part, `x[a..b][i]`, is reached through that. */
static Expr *lent_part(Parser *p, Expr *part) {
    Expr *e = node(p, EXPR_UNARY, part->span);
    e->op = TOK_AMP; e->is_mut_ref = e->in_place = true; e->rhs = part; return finish(p, e);
}
static void through_part(Parser *p, Expr *e) {
    while (e->lhs && !e->lhs->of_range) e = e->lhs;
    if (e->lhs) e->lhs = lent_part(p, e->lhs);
}
/* What changes a list, and is no method that a text has as well. */
static bool changes_part(const char *n) {
    static const char *const all[] = {"sort_by", "sort_by_key", "sort_by_cached_key", "sort_unstable_by", "sort_unstable_by_key", "select_nth_unstable", "fill", "fill_with", "copy_from_slice", "clone_from_slice", "swap_with_slice", "copy_within",
        "copy_within__", "rotate_left", "rotate_right", "first_mut", "last_mut", "split_first_mut", "split_last_mut", "split_at_mut", "chunks_mut", "chunks_exact_mut", "rchunks_mut", "split_mut", "get_mut__", NULL};
    for (int i = 0; all[i]; ++i) if (!strcmp(all[i], n)) return true;
    return clack_mutates_receiver(n);
}

static Expr *prefix(Parser *p, bool allow_struct) {
    const Token *t = look(p, 0);
    Expr *e;
    switch (t->kind) {
    case TOK_INT_LIT: case TOK_CHAR_LIT: case TOK_FLOAT_LIT: case TOK_STR_LIT:
    case TOK_TRUE: case TOK_FALSE:
        take(p);
        e = node(p, t->kind == TOK_INT_LIT ? EXPR_INT : t->kind == TOK_CHAR_LIT ? EXPR_CHAR :
                 t->kind == TOK_FLOAT_LIT ? EXPR_FLOAT : t->kind == TOK_STR_LIT ? EXPR_STR : EXPR_BOOL,
                 t->span);
        e->int_val = t->int_val;
        e->float_val = t->float_val;
        e->bool_val = t->kind == TOK_TRUE;
        if (t->num_suffix) e->num_suffix = (char *)t->num_suffix;
        if (e->kind == EXPR_STR || e->kind == EXPR_CHAR) {
            e->str_val = text(p, t);
            e->str_len = t->len;
        }
        if (t->kind == TOK_STR_LIT && t->num_suffix) {  /* `b".."` is "..".as_bytes(), and `c".."` has a zero byte at its end */
            if (*t->num_suffix == 'c') {
                char *ended = arena_alloc(p->arena, t->len + 1);
                if (t->len) memcpy(ended, t->text, t->len);
                e->str_val = ended; e->str_len = t->len + 1;
            }
            Expr *bytes = node(p, EXPR_METHOD_CALL, t->span);
            e->num_suffix = NULL;
            bytes->callee = finish(p, e);
            bytes->method_name = bytes->str_val = "as_bytes";
            e = bytes;
            if (*t->num_suffix == 'b') { bytes->num_suffix = "b"; e = node(p, EXPR_UNARY, t->span); e->op = TOK_AMP; e->rhs = finish(p, bytes); }  /* .. which is a `&` */
        }
        break;
    case TOK_IDENT: case TOK_OLD: case TOK_GHOST: case TOK_NEW_KW: case TOK_SELF_LOWER:
    case TOK_SELF_UPPER: case TOK_COLONCOLON: case TOK_LT:
        if (text_is(t, "async") && (e = async_expr(p, allow_struct))) return e;
        if (text_is(t, "move") && (look(p, 1)->kind == TOK_PIPE || look(p, 1)->kind == TOK_OROR)) return closure(p, allow_struct);
        return path_expr(p, allow_struct);
    case TOK_LPAREN: return tuple(p);
    case TOK_LBRACKET: return array(p);
    case TOK_LBRACE: return block(p);
    case TOK_IF: case TOK_LOOP: case TOK_WHILE: case TOK_FOR: return control(p);
    case TOK_MATCH: return match_expr(p);
    case TOK_PIPE: case TOK_OROR: return closure(p, allow_struct);
    case TOK_DOTDOT: case TOK_DOTDOTEQ: return range_expr(p, NULL, take(p), allow_struct);
    case TOK_CONST:
        if (look(p, 1)->kind != TOK_LBRACE) fail(p, "expected an expression");
        take(p);
        return block(p);
    case TOK_UNSAFE:
        take(p);
        e = node(p, EXPR_UNSAFE, t->span);
        ++p->in_unsafe;
        e->then_branch = block(p);
        --p->in_unsafe;
        e->rhs = e->then_branch;
        break;
    case TOK_MINUS: case TOK_PLUS: case TOK_BANG: case TOK_TILDE: case TOK_STAR:
    case TOK_AMP: case TOK_ANDAND:
        e = node(p, EXPR_UNARY, t->span);
        if (t->kind == TOK_ANDAND) { split_token(p, TOK_AMP); e->op = TOK_AMP; }
        else e->op = take(p)->kind;
        e->is_mut_ref = e->op == TOK_AMP && eat(p, TOK_MUT);
        e->rhs = expr_bp(p, BP_PREFIX, allow_struct);
        if (e->is_mut_ref && is_part(e->rhs)) {
            finish(p, e);
            if (e->rhs->of_range) e->in_place = true; else through_part(p, e->rhs);
        }
        break;
    case TOK_RETURN: case TOK_BREAK: case TOK_CONTINUE:
        take(p);
        if (t->kind == TOK_RETURN) ++p->exits;
        e = node(p, t->kind == TOK_RETURN ? EXPR_RETURN : t->kind == TOK_BREAK ? EXPR_BREAK : EXPR_CONTINUE, t->span);
        if (e->kind != EXPR_RETURN && kind(p) == TOK_LABEL) e->label = text(p, take(p));
        if (e->kind != EXPR_CONTINUE && !expr_end(p, allow_struct)) e->rhs = expr_bp(p, 0, allow_struct);
        break;
    case TOK_LABEL: {
        char *label = text(p, take(p));
        expect(p, TOK_COLON);
        if (kind(p) == TOK_LBRACE) {  /* `'a: { .. }` is `'a: loop { break 'a { .. } }` that `break` and `continue` without a label pass */
            Expr *out = node(p, EXPR_BREAK, t->span);
            out->label = label;
            e = node(p, EXPR_LOOP, t->span);
            e->labelled_block = true;
            e->then_branch = node(p, EXPR_BLOCK, t->span);
            out->rhs = block(p);
            e->then_branch->tail_expr = out;
        } else if (kind(p) == TOK_LOOP || kind(p) == TOK_WHILE || kind(p) == TOK_FOR) {
            e = control(p);
            Expr *loop = e;
            while (loop->kind == EXPR_BLOCK) loop = loop->tail_expr;  /* `for (i, x) in v.iter().enumerate()` */
            loop->label = label;
        } else fail(p, "a label stands before a loop or a block");
        e->label = e->kind == EXPR_BLOCK ? NULL : label;
        break;
    }
    default: fail(p, "expected an expression");
    }
    return finish(p, e);
}

/* `x[a..b]` gives a new text or list, so it is the same as x.slice(a, b). */
static Expr *part_of_it(Parser *p, Expr *left, Expr *range) {
    Expr *e = node(p, EXPR_METHOD_CALL, left->span), *from = range->lhs, *to = range->rhs;
    e->callee = left;
    e->method_name = e->str_val = "slice";
    e->of_range = true;
    if (!from) from = node(p, EXPR_INT, range->span);
    if (to && range->range_inclusive) {
        Expr *next = node(p, EXPR_BINARY, to->span);
        next->lhs = to; next->op = TOK_PLUS;
        next->rhs = node(p, EXPR_INT, to->span); next->rhs->int_val = 1;
        to = next;
    }
    APPEND(p, e->args, e->arg_count, from);
    if (to) APPEND(p, e->args, e->arg_count, to);
    return e;
}
/* `v.drain(a..b)` is `v.drain__(a, b, 0)`: 1 for `a..=b`, 2 for `a..`. */
static void by_range(Parser *p, Expr *e) {
    static const char *const those[][2] = {{"get","get__"},{"get_mut","get_mut__"},{"drain","drain__"},{"splice","splice__"},{"replace_range","replace_range__"},{"extend_from_within","extend_from_within__"},{"copy_within","copy_within__"},{"extract_if","extract_if__"},{NULL,NULL}};
    Expr *r = e->arg_count ? e->args[0] : NULL, **rest = e->args; int more = e->arg_count - 1;
    if (!r || r->kind != EXPR_RANGE) return;
    for (int i = 0; those[i][0]; ++i) if (!strcmp(e->method_name, those[i][0])) {
        Expr *zero = node(p, EXPR_INT, r->span), *over = node(p, EXPR_INT, r->span);
        over->int_val = !r->rhs ? 2 : r->range_inclusive;
        e->args = NULL; e->arg_count = 0;
        APPEND(p, e->args, e->arg_count, r->lhs ? r->lhs : zero);
        APPEND(p, e->args, e->arg_count, r->rhs ? r->rhs : zero);
        APPEND(p, e->args, e->arg_count, over);
        for (int k = 0; k < more; ++k) APPEND(p, e->args, e->arg_count, rest[k + 1]);
        e->method_name = e->str_val = (char *)those[i][1];
        library_name(p, e->method_name);
        return;
    }
}
/* `(a..=b).contains(&x)` is `{ let in__ = &x; *in__ >= a && *in__ <= b }`. */
static Expr *in_range(Parser *p, Expr *range, Expr *x) {
    Span at = range->span; Expr *b = node(p, EXPR_BLOCK, at), *all = NULL; char *n = arena_strdup(p->arena, "in__");
    APPEND(p, b->stmts, b->stmt_count, let(p, plain_pattern(p, n, false, at), x, at));
    for (int i = 0; i < 2; ++i) {
        Expr *end = i ? range->rhs : range->lhs, *is, *it; if (!end) continue;
        it = node(p, EXPR_UNARY, at); it->op = TOK_STAR; it->rhs = named(p, n, at);
        is = node(p, EXPR_BINARY, at); is->op = !i ? TOK_GE : range->range_inclusive ? TOK_LE : TOK_LT; is->lhs = it; is->rhs = end;
        if (all) { Expr *both = node(p, EXPR_BINARY, at); both->op = TOK_ANDAND; both->lhs = all; both->rhs = is; all = both; } else all = is;
    }
    if (!all) { all = node(p, EXPR_BOOL, at); all->bool_val = true; }
    b->tail_expr = all;
    return b;
}
static Expr *postfix(Parser *p, Expr *left, TokenKind op) {
    Expr *e;
    if (op == TOK_LPAREN) {
        e = node(p, EXPR_CALL, left->span);
        e->callee = left;
        if (left->kind == EXPR_IDENT || left->kind == EXPR_PATH) APPEND(p, p->module->callees, p->module->callee_count, left);
        int before = p->exits;
        arguments(p, e, TOK_RPAREN);
        const char *f = left->path_len ? left->path_segs[left->path_len - 1] : left->kind == EXPR_IDENT ? left->str_val : NULL;
        if (f && e->arg_count == 1 && !strcmp(f, "spawn")) p->module->abstract = true;  /* a thread with a closure */
        if (e->arg_count == 1 && (is_task_path(p, left, "spawn") || is_task_path(p, left, "spawn_blocking")))
            return spawned(p, finish(p, e));
        finish(p, e);
        if (e->arg_count == 1 && is_task_path(p, left, "block_on")) return awaited(p, e->args[0]);
        if (e->arg_count == 2 && is_task_path(p, left, "timeout_at")) {
            e->args[0] = task_call(p, "until__", e->args[0], e->args[0]->span);
            return timed(p, finish(p, e), p->exits != before);
        }
        if (e->arg_count == 2 && is_task_path(p, left, "timeout")) {
            return timed(p, finish(p, e), p->exits != before);
        }
    } else if (op == TOK_DOT && kind(p) == TOK_IDENT && text_is(look(p, 0), "await") && look(p, 1)->kind != TOK_LPAREN) {
        take(p);
        return awaited(p, left);
    } else if (op == TOK_DOT) {
        e = node(p, EXPR_FIELD, left->span);
        e->lhs = left;
        e->method_name = kind(p) == TOK_INT_LIT ? text(p, take(p)) : name(p);
        e->str_val = e->method_name;
        if (!strcmp(e->method_name, "try_into") || !strcmp(e->method_name, "sum") || !strcmp(e->method_name, "product") || !strcmp(e->method_name, "collect") || !strcmp(e->method_name, "flat_map") || !strcmp(e->method_name, "try_for_each") || !strcmp(e->method_name, "extend") || cased(left)) p->module->abstract = true;  /* what is asked for says what is in the list */
        if (eat(p, TOK_COLONCOLON)) {
            TypeExpr args = {0};
            type_args(p, &args);
            e->targs = args.args; e->targ_count = args.arg_count;
            p->module->abstract = true;
        }
        if (!strcmp(e->method_name, "into") || (!strcmp(e->method_name, "map") && e->callee && e->callee->kind == EXPR_ARRAY_LIT)) p->module->abstract = true;
        if ((*e->method_name < '0' || *e->method_name > '9') && eat(p, TOK_LPAREN)) {
            e->kind = EXPR_METHOD_CALL;
            e->callee = left;
            if (!strcmp(e->method_name, "as_str") && ((p->module->keeps_chars && left->kind == EXPR_IDENT) || (left->kind == EXPR_METHOD_CALL && !strcmp(left->method_name, "chars")))) { library_name(p, "len_utf8"); p->module->abstract = true; }  /* rest_of_text.h */
            library_name(p, e->method_name); if (!strcmp(e->method_name, "cast") || (!strcmp(e->method_name, "as_bytes") && left->kind != EXPR_STR)) p->module->abstract = true;
            arguments(p, e, TOK_RPAREN);
            if (e->arg_count == 1 && strlen(e->method_name) == 2 && strstr("eq ne lt le gt ge", e->method_name)) p->module->abstract = true;  /* `n.eq(&0)` */
            if (e->arg_count == 1) {  /* of a JoinSet or a Runtime: what they are given is a task by then */
                Expr *arg = e->args[0]; bool work = !strcmp(e->method_name, "spawn") && arg->kind == EXPR_BLOCK && arg->async_block;
                if (work || (!strcmp(e->method_name, "spawn_blocking") && arg->kind == EXPR_CLOSURE)) { e->args[0] = finish(p, spawn_of(p, arg, true, arg->span)); p->module->abstract = true; }
                else if (!strcmp(e->method_name, "block_on")) e->args[0] = awaited(p, arg);
            }
            by_range(p, e);
            if (!strcmp(e->method_name, "split") && e->arg_count == 1 && e->args[0]->kind == EXPR_CLOSURE) library_name(p, "split_by__");  /* perhaps of a list */
            if (!strcmp(e->method_name, "rev") || !strcmp(e->method_name, "next_back")) library_name(p, "from_end__");
            if (!strcmp(e->method_name, "next_back")) p->module->abstract = true;
            if (left->kind == EXPR_RANGE && e->arg_count == 1 && !strcmp(e->method_name, "contains")) return finish(p, in_range(p, left, e->args[0]));
            finish(p, e);
            if (is_part(left) && changes_part(e->method_name)) { if (left->of_range) { e->callee = lent_part(p, left); if (e->lhs) e->lhs = e->callee; } else through_part(p, left); }
            if (left && left->kind == EXPR_RANGE && left->lhs && left->rhs && !e->arg_count && e->method_name && !strcmp(e->method_name, "rev")) {
                left->reversed = !left->reversed;
                left->span = finish(p, e)->span;
                return left;
            }
        }
    } else if (op == TOK_LBRACKET) {
        e = node(p, EXPR_INDEX, left->span);
        e->lhs = left;
        e->rhs = expression(p);
        expect(p, TOK_RBRACKET);
        if (e->rhs->kind == EXPR_RANGE) e = part_of_it(p, left, e->rhs);
    } else {
        ++p->exits;
        e = node(p, EXPR_TRY, left->span);
        e->lhs = left;
    }
    return finish(p, e);
}

/* The left side of `(a, b.c, _) = ..` as a pattern of new names; what is to be put where goes to `puts`, in order. */
static Pattern *taken_apart(Parser *p, Expr *to, Expr *puts) {
    if (to->kind == EXPR_IDENT && to->str_val && to->path_len < 2 && !strcmp(to->str_val, "_")) return plain_pattern(p, NULL, false, to->span);
    if (to->kind == EXPR_TUPLE || to->kind == EXPR_ARRAY_LIT) {
        Pattern *all = NEW(p, Pattern);
        *all = (Pattern){.kind = to->kind == EXPR_TUPLE ? PAT_TUPLE : PAT_SLICE, .span = to->span};
        for (int i = 0; i < to->arg_count; ++i) {
            Expr *e = to->args[i]; Pattern *sub;
            if (e->kind == EXPR_RANGE && !e->lhs && !e->rhs && !e->range_inclusive) { sub = NEW(p, Pattern); *sub = (Pattern){.kind = PAT_REST, .span = e->span}; }
            else sub = taken_apart(p, e, puts);
            APPEND(p, all->subpats, all->sub_count, sub);
        }
        return all;
    }
    char *n = temporary(p, "part");
    Expr *put = node(p, EXPR_ASSIGN, to->span);
    put->op = TOK_EQ; put->lhs = to; put->rhs = named(p, n, to->span);
    if (is_part(to) && !to->of_range) through_part(p, to);
    Stmt *s = NEW(p, Stmt);
    *s = (Stmt){.kind = STMT_EXPR, .span = to->span, .expr = finish(p, put), .has_semi = true};
    APPEND(p, puts->stmts, puts->stmt_count, s);
    return plain_pattern(p, n, false, to->span);
}
/* `(a, b) = (b, a)` is `{ let (x, y) = (b, a); a = x; b = y; }`: all of the right side is there before anything is changed. */
static Expr *assign_parts(Parser *p, Expr *to, Expr *from) {
    Expr *puts = node(p, EXPR_BLOCK, to->span), *e = node(p, EXPR_BLOCK, to->span);
    Pattern *pat = taken_apart(p, to, puts);
    p->module->abstract = true;  /* the places say the types of the parts */
    APPEND(p, e->stmts, e->stmt_count, let(p, pat, from, to->span));
    for (int i = 0; i < puts->stmt_count; ++i) APPEND(p, e->stmts, e->stmt_count, puts->stmts[i]);
    return finish(p, e);
}

static Expr *parse_bp(Parser *p, int min_bp, bool allow_struct, bool statement) {
    enter(p);
    Expr *left = prefix(p, allow_struct);
    /* At statement level a closing brace is an implicit terminator. A dot
     * or ? continues the expression; parentheses also opt out of this rule. */
    if (statement && block_like(left) && p->tokens->items[p->pos-1].kind == TOK_RBRACE &&
        kind(p) != TOK_DOT && kind(p) != TOK_QUESTION) {
        --p->depth;
        return left;
    }
    int bp;
    while ((bp = binding(kind(p))) >= min_bp) {
        const Token *op = take(p);
        if (bp == BP_POSTFIX) left = postfix(p, left, op->kind);
        else if (bp == BP_RANGE) left = range_expr(p, left, op, allow_struct);
        else {
            Expr *e = node(p, bp == BP_ASSIGN ? EXPR_ASSIGN : bp == BP_CAST ? EXPR_CAST : EXPR_BINARY,
                           left->span);
            e->lhs = left;
            e->op = op->kind;
            if (bp == BP_CAST) e->cast_type = type_inner(p, true);
            else e->rhs = expr_bp(p, bp + (bp != BP_ASSIGN), allow_struct);
            if (op->kind == TOK_EQ && (left->kind == EXPR_TUPLE || left->kind == EXPR_ARRAY_LIT)) { left = assign_parts(p, left, e->rhs); continue; }
            if (bp == BP_ASSIGN && is_part(left) && !left->of_range) through_part(p, left);
            left = finish(p, e);
        }
    }
    --p->depth;
    return left;
}

static bool visibility(Parser *p) {
    if (!eat(p, TOK_PUB)) return false;
    if (eat(p, TOK_LPAREN)) {
        eat(p, TOK_IN);
        path_name(p);
        expect(p, TOK_RPAREN);
    }
    return true;
}
/* Whether a type parameter is in there. */
static bool open_type(Parser *p, const TypeExpr *t) {
    if (!t) return false;
    if (t->kind == TY_PARAM || t->kind == TY_IMPL || t->kind == TY_ASSOC || t->kind == TY_INFER || open_type(p, t->inner)) return true;
    for (TypeParam *of = t->kind == TY_NAMED && t->name ? p->params : NULL; of; of = of->up) if (!strcmp(of->name, t->name)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (open_type(p, t->args[i])) return true;
    return false;
}
/* Whether all that a value of this type refers to is there as long as the program runs, because a `T: 'static` says so: 1; 0: it says nothing
 * of it; -1: something in there is only lent. */
static int says_static(Parser *p, const TypeExpr *t) {
    if (!t) return 0;
    if (t->kind == TY_IMPL) return t->lasts ? 1 : -1;
    if (t->kind == TY_DYN) return t->outlives ? -1 : 1;  /* `Box<dyn Fn()>`: 'static, unless something else is said */
    if (t->kind == TY_FN || t->kind == TY_FNITEM) return 0;
    if ((t->kind == TY_REF && !t->lasts) || t->kind == TY_ASSOC || t->kind == TY_INFER || (t->kind == TY_NAMED && t->outlives)) return -1;
    for (TypeParam *of = t->name && (t->kind == TY_PARAM || t->kind == TY_NAMED) ? p->params : NULL; of; of = of->up) if (!strcmp(of->name, t->name)) return of->lasts ? 1 : -1;
    int all = t->kind == TY_REF ? 1 : 0, in = t->inner ? says_static(p, t->inner) : 0;
    if (in < 0) return -1;
    all |= in;
    for (int i = 0; i < t->arg_count; ++i) { if ((in = says_static(p, t->args[i])) < 0) return -1; all |= in; }
    return all;
}
static void function(Parser *p, Item *it) {
    it->kind = ITEM_FN;
    it->name = name(p);
    it->is_total |= p->module->default_total;
    it->is_never_panics |= p->module->default_never_panics;
    generics(p, it);
    expect(p, TOK_LPAREN);
    Stmt **apart = NULL; int apart_count = 0;
    while (kind(p) != TOK_RPAREN) {
        skip_unbuilt(p, true);
        if (kind(p) == TOK_RPAREN) break;
        skip_attributes(p);
        if (p->foreign && it->param_count && kind(p) == TOK_DOTDOT && look(p, 1)->kind == TOK_DOT) {  /* `...`, as `open` has it in C */
            take(p); take(p); it->is_variadic = true; break;
        }
        Param param;
        TokenKind next = look(p, 1)->kind;
        if (kind(p) == TOK_LPAREN || kind(p) == TOK_LBRACKET || (kind(p) == TOK_AMP && next == TOK_LPAREN) || (kind(p) == TOK_IDENT && (next == TOK_LBRACE || next == TOK_LPAREN || next == TOK_COLONCOLON))) {
            Pattern *pat = pattern(p);  /* `(a, b): (i64, i64)`, `P { x, .. }: P`: a parameter of its own, taken apart first thing */
            expect(p, TOK_COLON);
            char *known = arena_alloc(p->arena, 16);
            snprintf(known, 16, "arg__%d", it->param_count);
            param = (Param){.name = known, .type = parse_type(p), .span = pat->span};
            APPEND(p, apart, apart_count, let(p, pat, lent_for(p, pat, named(p, known, pat->span)), pat->span));
        } else param = parameter(p, false);
        APPEND(p, it->params, it->param_count, param);
        if (!eat(p, TOK_COMMA)) break;
    }
    expect(p, TOK_RPAREN);
    if (eat(p, TOK_ARROW)) it->ret_type = parse_type(p);
    where_clause(p, it);
    it->gives_lasting = it->ret_type && it->ret_type->kind == TY_NAMED && it->ret_type->lasts && !it->ret_type->outlives;
    for (int i = 0; i < it->param_count; ++i) if (it->params[i].type) { it->params[i].lasts = says_static(p, it->params[i].type) > 0; it->params[i].said = !open_type(p, it->params[i].type); }
    while (kind(p) == TOK_REQUIRES || kind(p) == TOK_ENSURES) {
        bool pre = take(p)->kind == TOK_REQUIRES;
        Expr *clause = braced_expr(p);
        if (pre) APPEND(p, it->requires_clauses, it->requires_count, clause);
        else APPEND(p, it->ensures_clauses, it->ensures_count, clause);
    }
    if (!eat(p, TOK_SEMI)) it->body = block(p);
    if (it->body && apart_count) {
        for (int i = 0; i < it->body->stmt_count; ++i) APPEND(p, apart, apart_count, it->body->stmts[i]);
        it->body->stmts = apart; it->body->stmt_count = apart_count;
    }
}

static void fields(Parser *p, StructField **list, int *count, bool tuple_form) {
    TokenKind close = tuple_form ? TOK_RPAREN : TOK_RBRACE;
    while (kind(p) != close) {
        skip_unbuilt(p, true);
        if (kind(p) == close) break;
        StructField f = {.span = here(p)};
        while (kind(p) == TOK_HASH) one_attribute(p, NULL, &f.attrs, &f.attr_count);
        f.is_pub = visibility(p);
        f.is_ghost = look(p, 1)->kind != TOK_COLON && eat(p, TOK_GHOST);
        if (tuple_form) {
            char index[32];
            snprintf(index, sizeof(index), "%d", *count);
            f.name = arena_strdup(p->arena, index);
        } else {
            f.name = name(p);
            expect(p, TOK_COLON);
        }
        if (f.is_ghost && kind(p) == TOK_LBRACE) f.ghost_inv = braced_expr(p);
        else f.type = parse_type(p);
        f.span = through(p, f.span);
        APPEND(p, *list, *count, f);
        if (!eat(p, TOK_COMMA)) break;
    }
    expect(p, close);
}
static void structure(Parser *p, Item *it) {
    it->kind = ITEM_STRUCT;
    it->name = name(p);
    generics(p, it);
    where_clause(p, it);
    if (eat(p, TOK_SEMI)) { it->is_unit = true; return; }
    bool tuple_form = eat(p, TOK_LPAREN);
    if (!tuple_form) expect(p, TOK_LBRACE);
    fields(p, &it->fields, &it->field_count, tuple_form);
    it->no_parts = tuple_form && !it->field_count;
    if (tuple_form) { where_clause(p, it); expect(p, TOK_SEMI); }
}
static void enumeration(Parser *p, Item *it) {
    it->kind = ITEM_ENUM;
    it->name = name(p);
    generics(p, it);
    where_clause(p, it);
    expect(p, TOK_LBRACE);
    while (kind(p) != TOK_RBRACE) {
        skip_unbuilt(p, true);
        if (kind(p) == TOK_RBRACE) break;
        EnumVariant v = {.span = here(p)};
        while (kind(p) == TOK_HASH) one_attribute(p, NULL, &v.attrs, &v.attr_count);
        for (int i = 0; i < v.attr_count; ++i) v.is_default |= !strcmp(v.attrs[i].name, "default");
        v.name = name(p);
        if (eat(p, TOK_LPAREN)) {
            while (kind(p) != TOK_RPAREN) {
                TypeExpr *ty = parse_type(p);
                APPEND(p, v.tuple_types, v.tuple_count, ty);
                if (!eat(p, TOK_COMMA)) break;
            }
            expect(p, TOK_RPAREN);
        } else if (eat(p, TOK_LBRACE)) fields(p, &v.struct_fields, &v.struct_field_count, false);
        if (eat(p, TOK_EQ)) { v.value = expression(p); it->numbered = true; }
        v.span = through(p, v.span);
        APPEND(p, it->variants, it->variant_count, v);
        if (!eat(p, TOK_COMMA)) break;
    }
    expect(p, TOK_RBRACE);
}

/* `#![cfg(..)]` that does not hold: the module it stands in is empty. */
static bool inner_unbuilt(const Parser *p) {
    const Token *t = p->tokens->items + p->pos;
    int at = 5;
    return t[2].kind == TOK_LBRACKET && text_is(&t[3], "cfg") && t[4].kind == TOK_LPAREN && !clack_cfg_holds(t, &at);
}
static void next_item(Parser *p, Item ***list, int *count, bool foreign);
static void members(Parser *p, Item ***list, int *count, bool foreign) {
    expect(p, TOK_LBRACE);
    ClackMacro *macros = p->macros;
    int before = *count;
    while (kind(p) != TOK_RBRACE && kind(p) != TOK_EOF) {
        if (kind(p) == TOK_HASH && look(p, 1)->kind == TOK_BANG) {
            if (!inner_unbuilt(p)) { attribute(p, NULL); continue; }
            *count = before;
            for (int deep = 0; kind(p) != TOK_EOF && (deep || kind(p) != TOK_RBRACE);) { TokenKind k = take(p)->kind; deep += k == TOK_LBRACE ? 1 : k == TOK_RBRACE ? -1 : 0; }
            break;
        }
        next_item(p, list, count, foreign);
    }
    expect(p, TOK_RBRACE);
    p->macros = macros;
}

static char *impl_type(Parser *p, TypeExpr **whole) {
    int from = p->pos;
    TypeExpr *type = *whole = parse_type(p);
    if (type->kind == TY_NAMED) return type->name;
    return join_tokens(p, from, p->pos);
}
static void implementation(Parser *p, Item *it, bool trait) {
    if (trait) {
        it->kind = ITEM_TRAIT;
        it->name = it->trait_name = name(p);
        generics(p, it);
        TypeExpr *self = NEW(p, TypeExpr);
        *self = (TypeExpr){.kind = TY_NAMED, .name = "Self", .span = it->span};
        if (eat(p, TOK_COLON)) bounds(p, it, self);
        p->module->abstract = true;
    } else {
        it->kind = ITEM_IMPL;
        generics(p, it);
        char *first = impl_type(p, &it->target_ref);
        if (eat(p, TOK_FOR)) {
            it->trait_name = first;
            it->trait_ref = it->target_ref;
            if (it->trait_ref->kind != TY_NAMED) fail(p, "expected a trait");
            --p->module->type_count;  /* it is not a type */
            APPEND(p, p->module->trait_refs, p->module->trait_ref_count, it->trait_ref);
            p->module->abstract = true;
            it->target_type = impl_type(p, &it->target_ref);
        } else it->target_type = first;
        it->name = it->target_type;
        if (eat(p, TOK_AS)) it->impl_alias = name(p);
    }
    where_clause(p, it);
    members(p, &it->methods, &it->method_count, false);
    for (int i = 0; i < it->method_count; ++i) p->module->abstract |= it->methods[i]->kind == ITEM_CONST;
    /* Whoever can use the trait can use what it asks for: no `pub` is written there. */
    if (trait || it->trait_name) for (int i = 0; i < it->method_count; ++i) it->methods[i]->is_pub = true;
}

static void use_tree(Parser *p) {
    enter(p);
    eat(p, TOK_COLONCOLON);
    for (;;) {
        if (eat(p, TOK_STAR)) break;
        if (eat(p, TOK_LBRACE)) {
            while (kind(p) != TOK_RBRACE) {
                use_tree(p);
                if (!eat(p, TOK_COMMA)) break;
            }
            expect(p, TOK_RBRACE);
            break;
        }
        name(p);
        if (!eat(p, TOK_COLONCOLON)) {
            if (eat(p, TOK_AS)) name(p);
            break;
        }
    }
    --p->depth;
}

static Item *item(Parser *p, bool foreign) {
    enter(p);
    TypeParam *params = p->params, *lifetimes = p->lifetimes;
    Item *it = NEW(p, Item);
    it->span = here(p);
    while (kind(p) == TOK_HASH) item_attribute(p, it);
    bool contract = it->requires_count || it->ensures_count;
    it->is_pub = visibility(p);
    if (kind(p) == TOK_IDENT && text_is(look(p, 0), "async")) { take(p); it->is_async = true; }  /* it runs when it is called, or when it is waited for: later_ in generic.c */
    it->is_unsafe = eat(p, TOK_UNSAFE);
    if (kind(p) == TOK_CONST && look(p, 1)->kind == TOK_FN) take(p);
    it->is_extern_c = foreign;
    if (eat(p, TOK_EXTERN)) {
        it->is_extern_c = true;
        if (kind(p) == TOK_STR_LIT) it->is_extern_c = text_is(take(p), "C");
        if (kind(p) == TOK_LBRACE) {
            if (contract) fail(p, "a contract attribute belongs on a function");
            it->kind = ITEM_EXTERN_BLOCK;
            it->name = arena_strdup(p->arena, "extern");
            p->foreign = true;
            members(p, &it->extern_fns, &it->extern_fn_count, it->is_extern_c);
            p->foreign = false;
            it->span = through(p, it->span);
            --p->depth;
            return it;
        }
        if (kind(p) != TOK_FN) fail(p, "expected `fn` or an extern block");
    }
    TokenKind k = kind(p);
    no_import(p);
    if (!item_start(p)) fail(p, "expected an item declaration");
    if (k != TOK_FN && contract) fail(p, "a contract attribute belongs on a function");
    take(p);
    switch (k) {
    case TOK_FN: function(p, it); break;
    case TOK_STRUCT: structure(p, it); break;
    case TOK_ENUM: enumeration(p, it); break;
    case TOK_IMPL: case TOK_TRAIT: implementation(p, it, k == TOK_TRAIT); break;
    case TOK_CONST: case TOK_STATIC:
        it->kind = k == TOK_CONST ? ITEM_CONST : ITEM_STATIC;
        if (k == TOK_STATIC && eat(p, TOK_MUT)) it->is_mut_static = true;
        it->name = name(p);
        expect(p, TOK_COLON);
        it->value_type = parse_type(p);
        if (eat(p, TOK_EQ)) {
            if (p->local_end != TOK_EOF && kind(p) == TOK_CONST && look(p, 1)->kind == TOK_LBRACE) take(p);  /* `const { .. }` */
            it->init_expr = expression(p);
        }
        if (p->local_end == TOK_EOF || kind(p) != p->local_end) expect(p, TOK_SEMI);
        if (foreign && it->kind == ITEM_STATIC) {
            if (it->init_expr) fail(p, "a variable of C has its value there");
            it->kind = ITEM_FN; it->is_c_static = true; it->ret_type = it->value_type; it->value_type = NULL; it->is_mut_static = false;
        }
        break;
    case TOK_TYPE:
        it->kind = ITEM_TYPE_ALIAS;
        it->name = name(p);
        generics(p, it);
        if (eat(p, TOK_COLON)) {
            TypeExpr *of = NEW(p, TypeExpr);
            *of = (TypeExpr){.kind = TY_NAMED, .name = it->name, .span = it->span};
            bounds(p, it, of);
        }
        where_clause(p, it);
        if (eat(p, TOK_EQ)) it->value_type = parse_type(p);
        expect(p, TOK_SEMI);
        break;
    case TOK_MOD:
        it->kind = ITEM_MOD;
        it->name = name(p);
        it->mod_is_external = eat(p, TOK_SEMI);
        if (!it->mod_is_external) {
            Item ***items = p->items; int *count = p->item_count;
            p->items = &it->mod_items; p->item_count = &it->mod_item_count;
            members(p, &it->mod_items, &it->mod_item_count, false);
            p->items = items; p->item_count = count;
        }
        break;
    case TOK_USE: {
        it->kind = ITEM_USE;
        int from = p->pos;
        use_tree(p);
        it->name = it->use_path = join_tokens(p, from, p->pos);
        expect(p, TOK_SEMI);
        break;
    }
    default: fail(p, "expected an item declaration");
    }
    p->params = params; p->lifetimes = lifetimes;
    if (it->kind != ITEM_FN) p->module->abstract |= it->generic_count > 0;  /* of a function once it is known which of them are closures */
    it->span = through(p, it->span);
    --p->depth;
    return it;
}

/* Synchronize only at top-level declarations. No partially built item is
 * installed in the module, and the arena owns any abandoned subtrees. */
static void top_level(Parser *p) {
    volatile int start = p->pos;
    const TokenList *volatile source = p->tokens;
    if (setjmp(p->recovery)) {
        p->tokens = source;
        p->expanding = p->including = 0;
        p->depth = 0;
        p->params = p->lifetimes = NULL;
        p->has_split = false;
        p->inner = NULL; p->items = &p->module->items; p->item_count = &p->module->item_count;
        p->pos = start;
        int braces = 0;
        do {
            TokenKind k = take(p)->kind;
            if (k == TOK_LBRACE) ++braces;
            if (k == TOK_RBRACE && braces) --braces;
        } while (kind(p) != TOK_EOF && (braces || !item_start(p)));
        return;
    }
    ModuleAst *m = p->module;
    if (kind(p) == TOK_HASH && look(p, 1)->kind == TOK_BANG) {
        p->gone |= inner_unbuilt(p);
        int before = m->inner_attr_count;
        one_attribute(p, NULL, &m->inner_attrs, &m->inner_attr_count);
        for (int i = before; i < m->inner_attr_count; ++i) module_attr(m, &m->inner_attrs[i]);
    } else next_item(p, &m->items, &m->item_count, false);
}

/* A file read again under other names has about as many tokens as before: room for them is made once. */
static void room(Arena *arena, TokenList *out, int n) { out->cap = n + n / 16 + 16; out->count = 0; out->items = arena_alloc(arena, sizeof(*out->items) * (size_t)out->cap); }
static void put(Arena *arena, TokenList *out, Token t) {
    if (out->count == out->cap) { TokenList old = *out; room(arena, out, 2 * old.count); memcpy(out->items, old.items, sizeof(*old.items) * (size_t)old.count); out->count = old.count; }
    out->items[out->count++] = t;
}
/* Names of tokio, as std::task and the rest of the library have them: `tokio::sync::mpsc` is `std::task::mpsc`. The same for tauri::async_runtime. */
static bool token_is(const TokenList *t, int i, const char *s) { return i < t->count && t->items[i].len == strlen(s) && !memcmp(t->items[i].text, s, t->items[i].len); }
static void put_word(Arena *arena, TokenList *out, const Token *at, TokenKind k, const char *s) { Token t = *at; t.kind = k; t.text = arena_strdup(arena, s); t.len = strlen(s); put(arena, out, t); }
static int task_name(Arena *arena, const TokenList *in, int i, TokenList *out) {  /* what follows `tokio::`; the next token */
    const Token *at = &in->items[i]; bool more = in->items[i + 1].kind == TOK_COLONCOLON;
    if (token_is(in, i, "time") && more && in->items[i + 2].kind == TOK_LBRACE) {  /* `time::{self, Duration}` */
        put_word(arena, out, at, TOK_IDENT, "task");
        do {
            ++i; put(arena, out, in->items[i]);
            if (token_is(in, i, "self") && in->items[i + 1].kind != TOK_AS) { put_word(arena, out, at, TOK_AS, "as"); put_word(arena, out, at, TOK_IDENT, "time"); }
        } while (in->items[i].kind != TOK_RBRACE && in->items[i].kind != TOK_EOF);
        return i + 1;
    }
    if (token_is(in, i, "sync") || token_is(in, i, "task") || (token_is(in, i, "time") && more)) put_word(arena, out, at, TOK_IDENT, "task");
    else if (token_is(in, i, "time")) { put_word(arena, out, at, TOK_IDENT, "task"); put_word(arena, out, at, TOK_AS, "as"); put_word(arena, out, at, TOK_IDENT, "time"); }
    else if (token_is(in, i, "process") || token_is(in, i, "fs") || token_is(in, i, "io")) put(arena, out, *at);
    else { put_word(arena, out, at, TOK_IDENT, "task"); put_word(arena, out, at, TOK_COLONCOLON, "::"); put(arena, out, *at); }
    return i + 1;
}
static const TokenList *task_names(Arena *arena, const TokenList *in) {
    bool any = false;
    for (int i = 0; i + 2 < in->count && !any; ++i) any = in->items[i].kind == TOK_IDENT && (token_is(in, i, "tokio") || token_is(in, i, "async_runtime"));
    if (!any) return in;
    TokenList *out = arena_alloc(arena, sizeof(*out)); *out = *in; room(arena, out, in->count);
    for (int i = 0; i < in->count;) {
        const Token *t = &in->items[i];
        bool root = t->kind == TOK_IDENT && !(i && in->items[i - 1].kind == TOK_DOT) && i + 2 < in->count && in->items[i + 1].kind == TOK_COLONCOLON;
        if (root && token_is(in, i, "tauri") && token_is(in, i + 2, "async_runtime")) { put_word(arena, out, t, TOK_IDENT, "std"); put_word(arena, out, t, TOK_COLONCOLON, "::"); put_word(arena, out, t, TOK_IDENT, "task"); i += 3; continue; }
        if (!root || !token_is(in, i, "tokio") || token_is(in, i + 2, "main") || token_is(in, i + 2, "test")) { put(arena, out, *t); ++i; continue; }
        put_word(arena, out, t, TOK_IDENT, "std"); put(arena, out, in->items[i + 1]); i += 2;
        if (in->items[i].kind != TOK_LBRACE) { i = task_name(arena, in, i, out); continue; }
        int deep = 0;
        do {
            TokenKind k = in->items[i].kind; bool first = deep == 1 && (in->items[i - 1].kind == TOK_LBRACE || in->items[i - 1].kind == TOK_COMMA);
            if (first && k == TOK_IDENT) { i = task_name(arena, in, i, out); continue; }
            deep += k == TOK_LBRACE ? 1 : k == TOK_RBRACE ? -1 : 0; put(arena, out, in->items[i]); ++i;
        } while (deep && i < in->count);
    }
    return out;
}

/* `to_vec(&v)` after `use serde_json::to_vec;` is `serde_json::to_vec(&v)`, unless the file has a function of that name itself. */
static const TokenList *serde_calls(Arena *arena, const TokenList *in) {
    static const char *const fns[] = {"from_str", "from_slice", "from_value", "from_reader", "to_string", "to_string_pretty", "to_vec", "to_vec_pretty", "to_value", "to_writer", "to_writer_pretty"};
    enum { N = sizeof(fns) / sizeof(*fns) };
    Token as[N] = {{0}}; bool any = false;
    for (int i = 0; i + 3 < in->count; ++i) {
        if (in->items[i].kind != TOK_USE || !token_is(in, i + 1, "serde_json")) continue;
        for (int k = i + 3; k < in->count && in->items[k].kind != TOK_SEMI; ++k) for (int q = 0; q < N; ++q)
            if (in->items[k].kind == TOK_IDENT && token_is(in, k, fns[q])) { as[q] = in->items[in->items[k + 1].kind == TOK_AS ? k + 2 : k]; any = true; }
    }
    if (!any) return in;
    for (int i = 1; i < in->count; ++i) for (int q = 0; q < N; ++q)
        if (as[q].text && in->items[i - 1].kind == TOK_FN && in->items[i].len == as[q].len && !memcmp(in->items[i].text, as[q].text, as[q].len)) as[q].text = NULL;
    TokenList *out = arena_alloc(arena, sizeof(*out)); *out = *in; room(arena, out, in->count); bool use = false;
    for (int i = 0; i < in->count; ++i) {
        const Token *t = &in->items[i]; int is = -1; use = t->kind == TOK_USE || (use && t->kind != TOK_SEMI);
        TokenKind before = i ? in->items[i - 1].kind : TOK_EOF, after = i + 1 < in->count ? in->items[i + 1].kind : TOK_EOF;
        if (t->kind == TOK_IDENT && !use && before != TOK_DOT && before != TOK_COLONCOLON && (after == TOK_LPAREN || after == TOK_COLONCOLON))
            for (int q = 0; q < N; ++q) if (as[q].text && t->len == as[q].len && !memcmp(t->text, as[q].text, t->len)) is = q;
        if (is < 0) { put(arena, out, *t); continue; }
        put_word(arena, out, t, TOK_IDENT, "serde_json"); put_word(arena, out, t, TOK_COLONCOLON, "::"); put_word(arena, out, t, TOK_IDENT, fns[is]);
    }
    return out;
}
/* `serde_json::value::Value`, `serde_json::de::from_str`: the modules of serde_json, whose names are all at the top here. */
static const TokenList *serde_names(Arena *arena, const TokenList *in) {
    static const char *const mods[] = {"value", "de", "ser", "map", "error", "number"};
    TokenList *out = NULL;
    for (int i = 0; i < in->count; ++i) {
        const Token *t = &in->items[i]; bool some = false;
        if (i > 1 && i + 1 < in->count && t->kind == TOK_IDENT && in->items[i - 1].kind == TOK_COLONCOLON && in->items[i + 1].kind == TOK_COLONCOLON && token_is(in, i - 2, "serde_json") && !(i > 2 && in->items[i - 3].kind == TOK_DOT))
            for (int k = 0; k < 6; ++k) some |= token_is(in, i, mods[k]);
        if (some && !out) { out = arena_alloc(arena, sizeof(*out)); *out = *in; room(arena, out, in->count); for (int k = 0; k < i; ++k) put(arena, out, in->items[k]); }
        if (some) ++i; else if (out) put(arena, out, *t);
    }
    return serde_calls(arena, out ? out : in);
}

/* A program whose `main` gives a Result says why it failed: `Error: ` and the error. The program begins in a function that calls `main` and does
 * that, so that `main` itself, called by the program, says nothing. An error that is a text is printed as it is: codegen_c.c. */
void clack_says_why(Arena *arena, ModuleAst *m, DiagList *diags) {
    Parser p = {.arena = arena, .diags = diags, .module = m};
    for (int i = 0; i < m->item_count; ++i) {
        const Item *it = m->items[i]; const TypeExpr *t = it->ret_type;
        if (it->kind != ITEM_FN || strcmp(it->name, "main") || !it->body || it->param_count || it->generic_count || !t || t->kind != TY_NAMED) continue;
        if (!t->arg_count && islower((unsigned char)*t->name) && !strchr(t->name, ':')) continue;  /* a number */
        if (t->arg_count == 2 && t->args[1]->kind == TY_NAMED && !strcmp(t->args[1]->name, "String")) continue;
        Span at = it->span;
        Item *first = NEW(&p, Item);
        *first = *it;
        first->name = temporary(&p, "first"); first->is_pub = false; first->is_entry = true; first->requires_count = first->ensures_count = 0;
        Expr *run = named(&p, "main", at); APPEND(&p, m->callees, m->callee_count, run);
        run = call_of(&p, run, at);
        if (it->is_async) run = awaited(&p, run);
        Expr *say = call_of(&p, path_to(&p, "std", "process", "main_ended", at), at);
        APPEND(&p, say->args, say->arg_count, run);
        first->body = node(&p, EXPR_BLOCK, at); first->body->tail_expr = say;
        APPEND(&p, m->items, m->item_count, first);
        return;
    }
}
ModuleAst *clack_parse(Arena *arena, const TokenList *tokens, int file_id,
                       const char *mod_name, DiagList *diags) {
    if (!tokens || !tokens->count || tokens->items[tokens->count-1].kind != TOK_EOF) {
        diag_add(diags, DIAG_ERROR, "CL2001", (Span){file_id,0,0,1,1}, "incomplete token stream", NULL);
        return NULL;
    }
    Included *files = tokens->included;
    tokens = serde_names(arena, task_names(arena, tokens));
    ModuleAst *m = arena_alloc(arena, sizeof(*m));
    m->included = files;
    for (Included *i = files; i; i = i->next) i->read = serde_names(arena, task_names(arena, &i->tokens));
    m->file_id = file_id;
    m->name = arena_strdup(arena, mod_name ? mod_name : "root");
    m->rust_dialect = tokens->items[tokens->count-1].int_val != 0;
    for (int i = 0; i < tokens->count && !m->serde; ++i) m->serde = (tokens->items[i].len == 10 || tokens->items[i].len == 5) && !memcmp(tokens->items[i].text, "serde_json", tokens->items[i].len);
    for (const Included *f = files; f; f = f->next) for (int i = 0; i < f->read->count && !m->serde; ++i) m->serde = f->read->items[i].kind == TOK_IDENT && (token_is(f->read, i, "serde_json") || token_is(f->read, i, "serde"));
    for (int i = 0; m->serde && mod_name && i < tokens->count; ++i) {
        const Token *t = &tokens->items[i];
        if (t->len == 12 && (!memcmp(t->text, "JsonWriter__", 12) || !memcmp(t->text, "JsonReader__", 12))) diag_add(diags, DIAG_ERROR, "CL3003", t->span, "this name is kept for the language", NULL);
    }
    Parser p = {.arena = arena, .diags = diags, .module = m, .tokens = tokens, .file = tokens, .local_end = TOK_EOF, .items = &m->items, .item_count = &m->item_count};
    while (kind(&p) != TOK_EOF && !p.gone) {
        if (!eat(&p, TOK_SEMI)) top_level(&p);
    }
    if (p.gone) m->item_count = 0;
    for (int i = 0; i < m->array_count; ++i) for (int j = 0; j < m->item_count; ++j) {
        const Item *c = m->items[j];
        if (c->kind == ITEM_CONST && !strcmp(c->name, m->arrays[i]->name) && c->init_expr && c->init_expr->kind == EXPR_INT) m->arrays[i]->array_len = c->init_expr->int_val;
    }
    return m;
}
