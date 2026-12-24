/* Clack Stage-0 recursive descent parser. Expressions use Pratt binding powers.
 * Tokens are read-only. All AST storage, including names, belongs to the arena. */
#include "clack.h"
#include <ctype.h>
#include <limits.h>
#include <setjmp.h>

#define NEW(p, T) ((T *)arena_alloc((p)->arena, sizeof(T)))
/* Lists in the public AST have a length but no capacity. Grow at powers of 2. */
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

/* The items that stand in a function: each has a name of its own in the module, and `name` where it was written. */
typedef struct Inner {
    struct Inner *up;
    const char *name;
    char *known;
} Inner;
typedef struct Parser {
    Arena *arena;
    DiagList *diags;
    ModuleAst *module;
    const TokenList *tokens;
    int pos, depth;
    Span previous;
    Token split;
    bool has_split;
    Inner *inner;
    int inner_count;
    int exits, lifted;  /* `?` and `return` seen; task bodies and temporaries made */
    Item ***items;    /* where the items of the module being read go, also those that stand in a function */
    int *item_count;
    jmp_buf recovery;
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
    return k == TOK_IDENT || k == TOK_SELF_LOWER || k == TOK_SELF_UPPER || k == TOK_NEW_KW || k == TOK_OLD;
}
static _Noreturn void fail(Parser *p, const char *msg) {
    diag_add(p->diags, DIAG_ERROR, "CL2001", here(p), msg, NULL);
    longjmp(p->recovery, 1);
}
static void enter(Parser *p) {
    if (++p->depth > 256) fail(p, "syntax nesting limit exceeded");
}
static const Token *expect(Parser *p, TokenKind k) {
    if (kind(p) == k) return take(p);
    char msg[128];
    snprintf(msg, sizeof(msg), "expected `%s`, found `%s`", token_kind_name(k), token_kind_name(kind(p)));
    if (k == TOK_SEMI && p->previous.end <= here(p).start) {
        Span at = p->previous;
        at.col += at.end - at.start;
        at.start = at.end;
        diag_add_with_fix(p->diags, DIAG_ERROR, "CL2001", here(p), msg, NULL, at, ";", "insert a semicolon");
        return NULL;
    }
    fail(p, msg);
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
    return kind(p) == TOK_GT || kind(p) == TOK_SHR || kind(p) == TOK_GE;
}
static void close_angle(Parser *p) {
    if (kind(p) == TOK_SHR) split_token(p, TOK_GT);
    else if (kind(p) == TOK_GE) split_token(p, TOK_EQ);
    else expect(p, TOK_GT);
}

/* Canonical token spelling for attributes, imports, and qualified names. */
static char *join_tokens(Parser *p, int from, int to) {
    StrBuf sb = {0};
    for (int i = from; i < to; ++i) {
        const Token *t = &p->tokens->items[i];
        if (t->kind == TOK_AS) sb_push_str(&sb, " as ");
        else sb_push_len(&sb, t->text, t->len);
    }
    char *s = arena_strndup(p->arena, sb.data, sb.len);
    sb_free(&sb);
    return s;
}
static char *known_as(Parser *p, char *n) {
    for (Inner *in = p->inner; in; in = in->up) if (!strcmp(in->name, n)) return in->known;
    return n;
}
/* The name of something that is not an item. It would hide the item from here on, and that is more than a reader should have to work out. */
static char *own_name(Parser *p, char *n) {
    if (known_as(p, n) != n) fail(p, "this is also the name of an item in the same function; give one of them another name");
    return n;
}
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
/* `it` is what the attribute stands on, where that can be a function. */
static Attr attribute(Parser *p, Item *it) {
    Attr a = {.span = here(p)};
    expect(p, TOK_HASH);
    a.is_inner = eat(p, TOK_BANG);
    expect(p, TOK_LBRACKET);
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
        a.arg = join_tokens(p, from, p->pos);
        take(p);
    } else if (eat(p, TOK_EQ)) {
        if (kind(p) == TOK_EOF || kind(p) == TOK_RBRACKET) fail(p, "expected attribute value");
        a.arg = text(p, take(p));
    }
    expect(p, TOK_RBRACKET);
    a.span = through(p, a.span);
    return a;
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
static void item_attr(Item *it, const Attr *a) {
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
    if (!strcmp(s, "repr") && attr_has(a, "C")) it->is_repr_c = true;
    if (!strcmp(s, "copy") || (!strcmp(s, "derive") && attr_has(a, "Copy"))) it->is_copy = true;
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

static void type_args(Parser *p, TypeExpr *type) {
    expect(p, TOK_LT);
    while (!angle_end(p)) {
        TypeExpr *arg = parse_type(p);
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
        ty->is_mut = eat(p, TOK_MUT);
        ty->inner = parse_type(p);
    } else if (eat(p, TOK_LBRACKET)) {
        ty->kind = TY_SLICE;
        ty->inner = parse_type(p);
        if (eat(p, TOK_SEMI)) {
            ty->kind = TY_ARRAY;
            if (kind(p) == TOK_INT_LIT) ty->array_len = take(p)->int_val;
            else { ty->array_len = -1; ty->name = path_name(p); APPEND(p, p->module->arrays, p->module->array_count, ty); }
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
        if (!fn && !comma && ty->arg_count == 1) ty = ty->args[0];
    } else {
        ty->name = eat(p, TOK_BANG) ? arena_strdup(p->arena, "!") : path_name(p);
        ty->kind = !strcmp(ty->name, "_") ? TY_INFER : TY_NAMED;
        if (kind(p) == TOK_LT && (!cast || cast_arguments(p))) type_args(p, ty);
        if (ty->kind == TY_NAMED) APPEND(p, p->module->types, p->module->type_count, ty);
    }
    ty->span = through(p, start);
    --p->depth;
    return ty;
}

static TypeExpr *parse_type(Parser *p) { return type_inner(p, false); }

/* Stage-0 retains parameter names; parse and validate bounds even though the
 * public AST has no separate nodes for them or for where predicates. */
static void bounds(Parser *p) {
    do {
        eat(p, TOK_QUESTION);
        parse_type(p);
        if (eat(p, TOK_LPAREN)) {
            while (kind(p) != TOK_RPAREN) {
                parse_type(p);
                if (!eat(p, TOK_COMMA)) break;
            }
            expect(p, TOK_RPAREN);
            if (eat(p, TOK_ARROW)) parse_type(p);
        }
    } while (eat(p, TOK_PLUS));
}
static void generics(Parser *p, Item *it) {
    if (!eat(p, TOK_LT)) return;
    while (!angle_end(p)) {
        eat(p, TOK_CONST);
        char *param = name(p);
        APPEND(p, it->generics, it->generic_count, param);
        if (eat(p, TOK_COLON)) bounds(p);
        if (eat(p, TOK_EQ)) parse_type(p);
        if (!eat(p, TOK_COMMA)) break;
    }
    close_angle(p);
}
static void where_clause(Parser *p) {
    if (!eat(p, TOK_WHERE)) return;
    do {
        parse_type(p);
        expect(p, TOK_COLON);
        bounds(p);
    } while (eat(p, TOK_COMMA) && is_name(kind(p)));
}

static Param parameter(Parser *p, bool closure) {
    Param param = {.span = here(p)};
    bool ref = eat(p, TOK_AMP);
    param.is_mut = eat(p, TOK_MUT);
    param.is_self = kind(p) == TOK_SELF_LOWER;
    if (ref && !param.is_self) fail(p, "only `self` may have a reference prefix here");
    param.name = own_name(p, name(p));
    if (param.is_self) {
        param.self_ref = ref;
        param.self_mut = param.is_mut;
    }
    if (eat(p, TOK_COLON)) param.type = parse_type(p);
    else if (!closure && !param.is_self) fail(p, "expected `:` and a parameter type");
    param.span = through(p, param.span);
    return param;
}

static int64_t pattern_integer(Parser *p) {
    bool neg = eat(p, TOK_MINUS);
    if (kind(p) != TOK_INT_LIT && kind(p) != TOK_CHAR_LIT) fail(p, "expected integer or character pattern");
    int64_t n = take(p)->int_val;
    return neg ? (int64_t)(0 - (uint64_t)n) : n;
}

static void subpatterns(Parser *p, Pattern *pat, bool fields) {
    TokenKind close = fields ? TOK_RBRACE : TOK_RPAREN;
    int names = 0;
    while (kind(p) != close) {
        Pattern *sub;
        if (fields) {
            if (eat(p, TOK_DOTDOT)) { eat(p, TOK_COMMA); break; }
            Span start = here(p);
            bool mut = eat(p, TOK_MUT);
            char *field = name(p);
            APPEND(p, pat->field_names, names, field);
            if (eat(p, TOK_COLON)) sub = pattern(p);
            else {
                sub = NEW(p, Pattern);
                sub->kind = PAT_IDENT;
                sub->name = own_name(p, field);
                sub->is_mut = mut;
                sub->span = through(p, start);
            }
        } else sub = pattern(p);
        APPEND(p, pat->subpats, pat->sub_count, sub);
        if (!eat(p, TOK_COMMA)) break;
    }
    expect(p, close);
}

static Pattern *pattern(Parser *p) {
    enter(p);
    Pattern *pat = NEW(p, Pattern);
    pat->span = here(p);
    eat(p, TOK_REF);
    pat->is_mut = eat(p, TOK_MUT);
    switch (kind(p)) {
    case TOK_LPAREN:
        take(p);
        pat->kind = PAT_TUPLE;
        subpatterns(p, pat, false);
        break;
    case TOK_CHAR_LIT: case TOK_INT_LIT: case TOK_MINUS:
        pat->kind = PAT_INT;
        pat->int_val = pattern_integer(p);
        if (kind(p) == TOK_DOTDOT || kind(p) == TOK_DOTDOTEQ) {
            pat->kind = PAT_RANGE;
            pat->range_inclusive = take(p)->kind == TOK_DOTDOTEQ;
            pat->range_end = pattern_integer(p);
        }
        break;
    case TOK_TRUE: case TOK_FALSE:
        pat->kind = PAT_BOOL;
        pat->bool_val = take(p)->kind == TOK_TRUE;
        break;
    case TOK_STR_LIT:
        pat->kind = PAT_STR;
        pat->str_val = text(p, take(p));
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
            if (sep) APPEND(p, p->module->pats, p->module->pat_count, pat);
            if (eat(p, TOK_LPAREN)) subpatterns(p, pat, false);
            else if (eat(p, TOK_LBRACE)) subpatterns(p, pat, true);
        } else {
            own_name(p, text(p, &p->tokens->items[from]));
            pat->kind = PAT_IDENT;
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

static Expr *braced_expr(Parser *p) {
    expect(p, TOK_LBRACE);
    Expr *e = expression(p);
    eat(p, TOK_SEMI);
    expect(p, TOK_RBRACE);
    return e;
}

/* The names a pattern gives, in its order. */
static void names_of(Parser *p, const Pattern *pat, char ***names, int *count) {
    if (pat->kind == PAT_IDENT && pat->name) APPEND(p, *names, *count, pat->name);
    for (int i = 0; i < pat->sub_count; ++i) names_of(p, pat->subpats[i], names, count);
}
static Expr *named(Parser *p, char *n, Span at) {
    Expr *e = node(p, EXPR_IDENT, at);
    e->str_val = n;
    APPEND(p, e->path_segs, e->path_len, n);
    return e;
}
static Stmt *let(Parser *p, Pattern *pat, Expr *init, Span at) {
    Stmt *s = NEW(p, Stmt);
    *s = (Stmt){.kind = STMT_LET, .span = at, .let_pat = pat, .let_init = init, .let_mut = pat->is_mut, .has_semi = true};
    return s;
}
static Pattern *plain_pattern(Parser *p, char *n, bool mut, Span at) {
    Pattern *pat = NEW(p, Pattern);
    *pat = (Pattern){.kind = n ? PAT_IDENT : PAT_WILDCARD, .name = n, .is_mut = mut, .span = at};
    return pat;
}
/* `match of { pat => then, _ => other }`, which is what `if let`, `while let` and `let .. else` are short for. */
static Expr *match_one(Parser *p, Pattern *pat, Expr *of, Expr *then, Expr *other, Span at) {
    Expr *e = node(p, EXPR_MATCH, at);
    MatchArm yes = {.pat = pat, .body = then, .span = pat->span}, no = {.pat = plain_pattern(p, NULL, false, at), .body = other, .span = other->span};
    e->cond = of;
    APPEND(p, e->arms, e->arm_count, yes);
    APPEND(p, e->arms, e->arm_count, no);
    return finish(p, e);
}
/* An item in a block can be used in all of the block, also before it. */
static void inner_items(Parser *p) {
    const Token *t = p->tokens->items;
    int deep = 1;
    for (int i = p->pos; t[i].kind != TOK_EOF; ++i) {
        TokenKind k = t[i].kind;
        if (k == TOK_LBRACE || k == TOK_LPAREN || k == TOK_LBRACKET) ++deep;
        else if ((k == TOK_RBRACE || k == TOK_RPAREN || k == TOK_RBRACKET) && !--deep) break;
        if (deep != 1 || (k != TOK_FN && k != TOK_STRUCT && k != TOK_ENUM && k != TOK_TRAIT && k != TOK_CONST && k != TOK_STATIC && k != TOK_TYPE)) continue;
        if (i && t[i-1].kind == TOK_STAR) continue;  /* `*const T` */
        const Token *n = &t[i + 1 + (k == TOK_STATIC && t[i+1].kind == TOK_MUT)];
        if (n->kind != TOK_IDENT) continue;
        Inner *in = NEW(p, Inner);
        size_t size = n->len + 32;
        *in = (Inner){.up = p->inner, .name = text(p, n), .known = arena_alloc(p->arena, size)};
        snprintf(in->known, size, "%s__%d_%d", in->name, p->module->file_id, ++p->inner_count);
        p->inner = in;
    }
}
/* It is an item of the module, with a name that only this block knows. */
static void inner_item(Parser *p) {
    Span at = here(p);
    Item *it = item(p, false);
    if (it->kind == ITEM_MOD) { diag_add(p->diags, DIAG_ERROR, "CL2001", at, "a module cannot stand in a function; put it at the top level of the file", NULL); return; }
    if (it->kind == ITEM_USE) for (int i = 0; i < *p->item_count; ++i) {
        const Item *u = (*p->items)[i];
        if (u->kind != ITEM_USE) continue;
        if (!strcmp(u->use_path, it->use_path)) return;
        const char *a = strrchr(u->use_path, ':'), *b = strrchr(it->use_path, ':');
        if (a && b && !strcmp(a, b)) diag_add(p->diags, DIAG_ERROR, "CL2001", at, "another `use` in this file gives this name to something else; write one of them out where it is used", NULL);
    }
    if (it->kind != ITEM_USE && it->kind != ITEM_IMPL && it->kind != ITEM_EXTERN_BLOCK) it->name = known_as(p, it->name);
    if (it->kind == ITEM_TRAIT) it->trait_name = it->name;
    APPEND(p, *p->items, *p->item_count, it);
}
static Expr *block(Parser *p) {
    enter(p);
    Expr *e = node(p, EXPR_BLOCK, here(p));
    expect(p, TOK_LBRACE);
    Inner *around = p->inner;
    inner_items(p);
    while (kind(p) != TOK_RBRACE && kind(p) != TOK_EOF) {
        if (eat(p, TOK_SEMI)) continue;
        Stmt *s = NEW(p, Stmt);
        s->span = here(p);
        if (eat(p, TOK_LET)) {
            s->kind = STMT_LET;
            s->let_pat = pattern(p);
            s->let_mut = s->let_pat->is_mut;
            if (eat(p, TOK_COLON)) s->let_type = parse_type(p);
            if (eat(p, TOK_EQ)) s->let_init = expression(p);
            else if (!s->let_type) fail(p, "expected `=` and an initializer");
            if (s->let_init && eat(p, TOK_ELSE)) {  /* `let Some(x) = o else { return };` */
                char **names = NULL; int count = 0;
                names_of(p, s->let_pat, &names, &count);
                Expr *all = count == 1 ? NULL : node(p, EXPR_TUPLE, s->span);
                Pattern *to = count == 1 ? NULL : NEW(p, Pattern);
                if (to) { to->kind = PAT_TUPLE; to->span = s->span; }
                for (int i = 0; i < count; ++i) {
                    Expr *one = named(p, names[i], s->span); Pattern *in = plain_pattern(p, names[i], false, s->span);
                    if (count == 1) { all = one; to = in; }
                    else { APPEND(p, all->args, all->arg_count, one); APPEND(p, to->subpats, to->sub_count, in); }
                }
                s->let_init = match_one(p, s->let_pat, s->let_init, all, block(p), s->span);
                s->let_pat = to; s->let_mut = false;
            }
            s->has_semi = expect(p, TOK_SEMI) != NULL;
        } else if (item_start(p)) {
            inner_item(p);
            continue;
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
            if (!s->has_semi && kind(p) == TOK_RBRACE) {
                e->tail_expr = s->expr;
                break;
            }
            if (!s->has_semi && !block_like(s->expr) &&
                !(s->expr->kind == EXPR_MACRO_CALL && s->expr->op == TOK_LBRACE)) expect(p, TOK_SEMI);
        }
        s->span = through(p, s->span);
        APPEND(p, e->stmts, e->stmt_count, s);
    }
    expect(p, TOK_RBRACE);
    p->inner = around;
    --p->depth;
    return finish(p, e);
}

static Expr *path_expr(Parser *p, bool allow_struct);
static void arguments(Parser *p, Expr *e, TokenKind close) {
    while (kind(p) != close) {
        Expr *arg = expression(p);
        APPEND(p, e->args, e->arg_count, arg);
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
            expect(p, TOK_RBRACKET);
        } else {
            if (eat(p, TOK_COMMA)) arguments(p, e, TOK_RBRACKET);
            else expect(p, TOK_RBRACKET);
        }
    }
    return finish(p, e);
}

static void struct_lit(Parser *p, Expr *e) {
    e->kind = EXPR_STRUCT_LIT;
    while (kind(p) != TOK_RBRACE) {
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
static Expr *task_call(Parser *p, const char *what, Expr *arg, Span at) {
    Expr *e = call_of(p, path_to(p, "std", "task", what, at), at);
    if (arg) APPEND(p, e->args, e->arg_count, arg);
    return e;
}
static bool is_task_path(const Expr *e, const char *what) {
    if (!e || e->kind != EXPR_PATH || e->path_len < 2 || e->path_len > 3) return false;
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
    if (body->kind == EXPR_CLOSURE && !body->closure_param_count) body = body->rhs;
    if (body->kind != EXPR_BLOCK || body->stop_scope) {
        Expr *around = node(p, EXPR_BLOCK, body->span);
        around->tail_expr = body;
        body = around;
    }
    body->async_block = body->async_exit = false;
    Item *it = NEW(p, Item);
    it->kind = ITEM_FN;
    it->span = body->span;
    it->name = it->source_name = temporary(p, "task");
    it->body = body;
    Expr *e = node(p, EXPR_CLOSURE, body->span);
    e->rhs = e->then_branch = e->tail_expr = body;
    e->task = it;
    e->task_moves = moves;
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
    call->callee = path_to(p, "std", "task", call->callee->path_segs[call->callee->path_len - 1], call->callee->span);
    call->spawns = true;
    if (!before->stmt_count) return call;
    before->tail_expr = call;
    before->spawns = true;
    return before;
}
/* A handle, or what holds a future, given to timeout, join! or select! is waited for. */
static Expr *awaited(Parser *p, Expr *left);
static Expr *waited_for(Parser *p, Expr *op) {
    if (op->kind == EXPR_UNARY && op->op == TOK_AMP && (op->rhs->kind == EXPR_IDENT || op->rhs->kind == EXPR_FIELD)) op = op->rhs;
    return op->kind == EXPR_IDENT || op->kind == EXPR_FIELD || op->spawns ? awaited(p, op) : op;
}
/* `task::timeout(ms, op)`: a deadline for this thread while op runs. */
static Expr *timed(Parser *p, Expr *call) {
    Span at = call->span;
    Expr *all = node(p, EXPR_BLOCK, at), *op = waited_for(p, call->args[1]);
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
    Expr *all = node(p, EXPR_BLOCK, at), *results = node(p, EXPR_TUPLE, at);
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
    char *handles[32];
    for (int i = 0; i < n; ++i) handles[i] = add_value(p, all, "arm", spawn_of(p, waited_for(p, futures[i]), false, futures[i]->span));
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
        "assert", "debug_assert", "assert_eq", "assert_ne"};
    int at = -1, given = e->arg_count, plain = 0;
    bool some = false;
    for (int i = 0; i < 13; ++i) if (!strcmp(told[i], e->method_name)) at = i < 9 ? 0 : i < 11 ? 1 : 2;
    if (at < 0 || at >= given) return;
    Expr *text = e->args[at];
    if (text->kind != EXPR_STR || !text->str_val || (text->str_len && text->str_len != strlen(text->str_val))) return;
    StrBuf out = {0};
    for (const char *s = text->str_val; *s;) {
        if (*s != '{' || s[1] == '{') { sb_push_len(&out, s, *s == '{' ? 2 : 1); s += *s == '{' ? 2 : 1; continue; }
        sb_push_str(&out, "{");
        size_t n = word(++s);
        if (*s == '}' || *s == ':') ++plain;
        if (n && (s[n] == '}' || s[n] == ':')) { shown_name(p, e, at, given, s, n, &out); some = true; s += n; }
        while (*s && *s != '}') {
            if (*s != ':' && (n = word(s)) && s[n] == '$') { shown_name(p, e, at, given, s, n, &out); some = true; s += n; }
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
static Expr *path_expr(Parser *p, bool allow_struct) {
    Expr *e = node(p, EXPR_IDENT, here(p));
    eat(p, TOK_COLONCOLON);
    char *seg = known_as(p, name(p));
    e->str_val = seg;
    while (eat(p, TOK_COLONCOLON)) {
        if (kind(p) == TOK_LT) {
            TypeExpr args = {0};
            type_args(p, &args);
            e->turbofish = args.arg_count == 1 ? args.args[0] : NULL;
            continue;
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
    if (kind(p) == TOK_BANG && !strcmp(seg, "select") && look(p, 1)->kind == TOK_LBRACE) {
        take(p);
        return finish(p, selected(p, e->span));
    }
    if (eat(p, TOK_BANG)) {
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
    } else if (allow_struct && eat(p, TOK_LBRACE)) struct_lit(p, e);
    if (e->path_len || e->kind == EXPR_STRUCT_LIT) APPEND(p, p->module->paths, p->module->path_count, e);
    return finish(p, e);
}

static Expr *closure(Parser *p, bool allow_struct) {
    Expr *e = node(p, EXPR_CLOSURE, here(p));
    if (!eat(p, TOK_OROR)) {
        expect(p, TOK_PIPE);
        while (kind(p) != TOK_PIPE) {
            Param param = parameter(p, true);
            APPEND(p, e->closure_params, e->closure_param_count, param);
            if (!eat(p, TOK_COMMA)) break;
        }
        expect(p, TOK_PIPE);
    }
    if (eat(p, TOK_ARROW)) e->closure_ret = parse_type(p);
    e->rhs = expr_bp(p, 0, allow_struct);
    e->then_branch = e->rhs;
    e->tail_expr = e->rhs;
    return finish(p, e);
}

static Expr *match_expr(Parser *p) {
    Expr *e = node(p, EXPR_MATCH, take(p)->span);
    e->cond = expr_bp(p, 0, false);
    expect(p, TOK_LBRACE);
    while (kind(p) != TOK_RBRACE) {
        MatchArm arm = {.span = here(p)};
        arm.pat = pattern(p);
        if (eat(p, TOK_IF)) arm.guard = expression(p);
        expect(p, TOK_FATARROW);
        arm.body = expression(p);
        arm.span = through(p, arm.span);
        APPEND(p, e->arms, e->arm_count, arm);
        if (!eat(p, TOK_COMMA) && !block_like(arm.body)) break;
    }
    expect(p, TOK_RBRACE);
    return finish(p, e);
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
        APPEND(p, ahead, count, let(p, pat, named(p, "item__", pat->span), pat->span));
    }
    for (int i = 0; i < body->stmt_count; ++i) APPEND(p, ahead, count, body->stmts[i]);
    body->stmts = ahead; body->stmt_count = count;
    return loop;
}

static Expr *control(Parser *p) {
    enter(p);
    const Token *t = take(p);
    ExprKind k = t->kind == TOK_IF ? EXPR_IF : t->kind == TOK_LOOP ? EXPR_LOOP :
                 t->kind == TOK_FOR ? EXPR_FOR : EXPR_WHILE;
    Expr *e = node(p, k, t->span);
    Pattern *apart = NULL;
    if (k != EXPR_LOOP && k != EXPR_FOR && eat(p, TOK_LET)) {
        Pattern *pat = pattern(p);
        expect(p, TOK_EQ);
        Expr *of = expr_bp(p, 0, false);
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
        if (kind(p) == TOK_LPAREN) apart = pattern(p);
        else e->for_var = own_name(p, name(p));
        expect(p, TOK_IN);
        e->for_iter = expr_bp(p, 0, false);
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
    case TOK_CARETEQ: return BP_ASSIGN;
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
static const char part_is_new[] = "`x[a..b]` is a new value: a change to it would not reach `x`; give it a name with `let mut` first, or change `x` by index";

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
        break;
    case TOK_IDENT:
        if (text_is(t, "async")) {
            bool moves = look(p, 1)->kind == TOK_IDENT && text_is(look(p, 1), "move");
            if (look(p, moves ? 2 : 1)->kind == TOK_LBRACE) {
                take(p);
                if (moves) take(p);
                int before = p->exits;
                e = block(p);
                e->async_block = true;
                e->async_exit = p->exits != before;
                p->exits = before;
                return e;
            }
        }
        if (text_is(t, "move") && (look(p, 1)->kind == TOK_PIPE || look(p, 1)->kind == TOK_OROR)) {
            take(p);
            return closure(p, allow_struct);
        }
        return path_expr(p, allow_struct);
    case TOK_OLD: case TOK_NEW_KW: case TOK_SELF_LOWER:
    case TOK_SELF_UPPER: case TOK_COLONCOLON: return path_expr(p, allow_struct);
    case TOK_LPAREN: return tuple(p);
    case TOK_LBRACKET: return array(p);
    case TOK_LBRACE: return block(p);
    case TOK_IF: case TOK_LOOP: case TOK_WHILE: case TOK_FOR: return control(p);
    case TOK_MATCH: return match_expr(p);
    case TOK_PIPE: case TOK_OROR: return closure(p, allow_struct);
    case TOK_DOTDOT: case TOK_DOTDOTEQ: return range_expr(p, NULL, take(p), allow_struct);
    case TOK_UNSAFE:
        take(p);
        e = node(p, EXPR_UNSAFE, t->span);
        e->then_branch = block(p);
        e->rhs = e->then_branch;
        break;
    case TOK_MINUS: case TOK_PLUS: case TOK_BANG: case TOK_TILDE: case TOK_STAR:
    case TOK_AMP: case TOK_ANDAND:
        e = node(p, EXPR_UNARY, t->span);
        if (t->kind == TOK_ANDAND) { split_token(p, TOK_AMP); e->op = TOK_AMP; }
        else e->op = take(p)->kind;
        e->is_mut_ref = e->op == TOK_AMP && eat(p, TOK_MUT);
        e->rhs = expr_bp(p, BP_PREFIX, allow_struct);
        if (e->is_mut_ref && is_part(e->rhs)) diag_add(p->diags, DIAG_ERROR, "CL3008", finish(p, e)->span, part_is_new, NULL);
        break;
    case TOK_RETURN: case TOK_BREAK: case TOK_CONTINUE:
        take(p);
        if (t->kind == TOK_RETURN) ++p->exits;
        e = node(p, t->kind == TOK_RETURN ? EXPR_RETURN : t->kind == TOK_BREAK ? EXPR_BREAK : EXPR_CONTINUE, t->span);
        if (e->kind != EXPR_CONTINUE && !expr_end(p, allow_struct)) e->rhs = expr_bp(p, 0, allow_struct);
        break;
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
static Expr *postfix(Parser *p, Expr *left, TokenKind op) {
    Expr *e;
    if (op == TOK_LPAREN) {
        e = node(p, EXPR_CALL, left->span);
        e->callee = left;
        int before = p->exits;
        arguments(p, e, TOK_RPAREN);
        if (e->arg_count == 1 && (is_task_path(left, "spawn") || is_task_path(left, "spawn_blocking")))
            return spawned(p, finish(p, e));
        if (e->arg_count == 2 && is_task_path(left, "timeout")) {
            no_exits(p, p->exits != before, finish(p, e));
            return timed(p, finish(p, e));
        }
    } else if (op == TOK_DOT && kind(p) == TOK_IDENT && text_is(look(p, 0), "await") && look(p, 1)->kind != TOK_LPAREN) {
        take(p);
        return awaited(p, left);
    } else if (op == TOK_DOT) {
        e = node(p, EXPR_FIELD, left->span);
        e->lhs = left;
        e->method_name = kind(p) == TOK_INT_LIT ? text(p, take(p)) : name(p);
        e->str_val = e->method_name;
        if (eat(p, TOK_COLONCOLON)) {
            TypeExpr args = {0};
            type_args(p, &args);
        }
        if (eat(p, TOK_LPAREN)) {
            e->kind = EXPR_METHOD_CALL;
            e->callee = left;
            arguments(p, e, TOK_RPAREN);
            if (is_part(left) && clack_mutates_receiver(e->method_name)) diag_add(p->diags, DIAG_ERROR, "CL3008", finish(p, e)->span, part_is_new, NULL);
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
            if (bp == BP_ASSIGN && is_part(left)) diag_add(p->diags, DIAG_ERROR, "CL3008", finish(p, e)->span, part_is_new, NULL);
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
static void function(Parser *p, Item *it) {
    it->kind = ITEM_FN;
    it->name = name(p);
    it->is_total |= p->module->default_total;
    it->is_never_panics |= p->module->default_never_panics;
    generics(p, it);
    expect(p, TOK_LPAREN);
    while (kind(p) != TOK_RPAREN) {
        Param param = parameter(p, false);
        APPEND(p, it->params, it->param_count, param);
        if (!eat(p, TOK_COMMA)) break;
    }
    expect(p, TOK_RPAREN);
    if (eat(p, TOK_ARROW)) it->ret_type = parse_type(p);
    where_clause(p);
    while (kind(p) == TOK_REQUIRES || kind(p) == TOK_ENSURES) {
        bool pre = take(p)->kind == TOK_REQUIRES;
        Expr *clause = braced_expr(p);
        if (pre) APPEND(p, it->requires_clauses, it->requires_count, clause);
        else APPEND(p, it->ensures_clauses, it->ensures_count, clause);
    }
    if (!eat(p, TOK_SEMI)) it->body = block(p);
}

static void fields(Parser *p, StructField **list, int *count, bool tuple_form) {
    TokenKind close = tuple_form ? TOK_RPAREN : TOK_RBRACE;
    while (kind(p) != close) {
        StructField f = {.span = here(p)};
        while (kind(p) == TOK_HASH) attribute(p, NULL);
        f.is_pub = visibility(p);
        f.is_ghost = eat(p, TOK_GHOST);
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
    where_clause(p);
    if (eat(p, TOK_SEMI)) return;
    bool tuple_form = eat(p, TOK_LPAREN);
    if (!tuple_form) expect(p, TOK_LBRACE);
    fields(p, &it->fields, &it->field_count, tuple_form);
    if (tuple_form) { where_clause(p); expect(p, TOK_SEMI); }
}
static void enumeration(Parser *p, Item *it) {
    it->kind = ITEM_ENUM;
    it->name = name(p);
    generics(p, it);
    where_clause(p);
    expect(p, TOK_LBRACE);
    while (kind(p) != TOK_RBRACE) {
        EnumVariant v = {.span = here(p)};
        while (kind(p) == TOK_HASH) attribute(p, NULL);
        v.name = name(p);
        if (eat(p, TOK_LPAREN)) {
            while (kind(p) != TOK_RPAREN) {
                TypeExpr *ty = parse_type(p);
                APPEND(p, v.tuple_types, v.tuple_count, ty);
                if (!eat(p, TOK_COMMA)) break;
            }
            expect(p, TOK_RPAREN);
        } else if (eat(p, TOK_LBRACE)) fields(p, &v.struct_fields, &v.struct_field_count, false);
        v.span = through(p, v.span);
        APPEND(p, it->variants, it->variant_count, v);
        if (!eat(p, TOK_COMMA)) break;
    }
    expect(p, TOK_RBRACE);
}

static void members(Parser *p, Item ***list, int *count, bool foreign) {
    expect(p, TOK_LBRACE);
    while (kind(p) != TOK_RBRACE && kind(p) != TOK_EOF) {
        if (eat(p, TOK_SEMI)) continue;
        if (kind(p) == TOK_HASH && look(p, 1)->kind == TOK_BANG) { attribute(p, NULL); continue; }
        Item *member = item(p, foreign);
        APPEND(p, *list, *count, member);
    }
    expect(p, TOK_RBRACE);
}

static char *impl_type(Parser *p) {
    int from = p->pos;
    TypeExpr *type = parse_type(p);
    if (type->kind == TY_NAMED) return type->name;
    return join_tokens(p, from, p->pos);
}
static void implementation(Parser *p, Item *it, bool trait) {
    if (trait) {
        it->kind = ITEM_TRAIT;
        it->name = it->trait_name = name(p);
        generics(p, it);
        if (eat(p, TOK_COLON)) bounds(p);
    } else {
        it->kind = ITEM_IMPL;
        generics(p, it);
        char *first = impl_type(p);
        if (eat(p, TOK_FOR)) {
            it->trait_name = first;
            it->target_type = impl_type(p);
        } else it->target_type = first;
        it->name = it->target_type;
        if (eat(p, TOK_AS)) it->impl_alias = name(p);
    }
    where_clause(p);
    members(p, &it->methods, &it->method_count, false);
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
    Item *it = NEW(p, Item);
    it->span = here(p);
    while (kind(p) == TOK_HASH) {
        Attr attr = attribute(p, it);
        item_attr(it, &attr);
        APPEND(p, it->attrs, it->attr_count, attr);
    }
    bool contract = it->requires_count || it->ensures_count;
    it->is_pub = visibility(p);
    if (kind(p) == TOK_IDENT && text_is(look(p, 0), "async")) take(p);  /* it runs when it is called */
    eat(p, TOK_UNSAFE);
    if (kind(p) == TOK_CONST && look(p, 1)->kind == TOK_FN) take(p);
    it->is_extern_c = foreign;
    if (eat(p, TOK_EXTERN)) {
        it->is_extern_c = true;
        if (kind(p) == TOK_STR_LIT) it->is_extern_c = text_is(take(p), "C");
        if (kind(p) == TOK_LBRACE) {
            if (contract) fail(p, "a contract attribute belongs on a function");
            it->kind = ITEM_EXTERN_BLOCK;
            it->name = arena_strdup(p->arena, "extern");
            members(p, &it->extern_fns, &it->extern_fn_count, it->is_extern_c);
            it->span = through(p, it->span);
            --p->depth;
            return it;
        }
        if (kind(p) != TOK_FN) fail(p, "expected `fn` or an extern block");
    }
    TokenKind k = kind(p);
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
        if (k == TOK_STATIC) eat(p, TOK_MUT);
        it->name = name(p);
        expect(p, TOK_COLON);
        it->value_type = parse_type(p);
        if (eat(p, TOK_EQ)) it->init_expr = expression(p);
        expect(p, TOK_SEMI);
        break;
    case TOK_TYPE:
        it->kind = ITEM_TYPE_ALIAS;
        it->name = name(p);
        generics(p, it);
        if (eat(p, TOK_COLON)) bounds(p);
        where_clause(p);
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
    it->span = through(p, it->span);
    --p->depth;
    return it;
}

/* Synchronize only at top-level declarations. No partially built item is
 * installed in the module, and the arena owns any abandoned subtrees. */
static void top_level(Parser *p) {
    volatile int start = p->pos;
    if (setjmp(p->recovery)) {
        p->depth = 0;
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
        Attr attr = attribute(p, NULL);
        module_attr(m, &attr);
        APPEND(p, m->inner_attrs, m->inner_attr_count, attr);
    } else {
        Item *it = item(p, false);
        APPEND(p, m->items, m->item_count, it);
    }
}

ModuleAst *clack_parse(Arena *arena, const TokenList *tokens, int file_id,
                       const char *mod_name, DiagList *diags) {
    if (!tokens || !tokens->count || tokens->items[tokens->count-1].kind != TOK_EOF) {
        diag_add(diags, DIAG_ERROR, "CL2001", (Span){file_id,0,0,1,1}, "incomplete token stream", NULL);
        return NULL;
    }
    ModuleAst *m = arena_alloc(arena, sizeof(*m));
    m->file_id = file_id;
    m->name = arena_strdup(arena, mod_name ? mod_name : "root");
    m->rust_dialect = tokens->items[tokens->count-1].int_val != 0;
    Parser p = {.arena = arena, .diags = diags, .module = m, .tokens = tokens, .items = &m->items, .item_count = &m->item_count};
    while (kind(&p) != TOK_EOF) {
        if (!eat(&p, TOK_SEMI)) top_level(&p);
    }
    for (int i = 0; i < m->array_count; ++i) for (int j = 0; j < m->item_count; ++j) {
        const Item *c = m->items[j];
        if (c->kind == ITEM_CONST && !strcmp(c->name, m->arrays[i]->name) && c->init_expr && c->init_expr->kind == EXPR_INT) m->arrays[i]->array_len = c->init_expr->int_val;
    }
    return m;
}
