/* Reads source text into a tree, whatever the text is. The compiler's own parser stops at the first mistake, writes much of what it reads as
 * something else, and keeps no names for later; an editor asks about a text that is half typed. Nothing here reports a mistake: a part that
 * makes no sense is left out, and what is around it is read as if it were not there. */
#include "lsp.h"
#include <ctype.h>

/* ---- the scanner ---- */
static bool id_start(unsigned char c) { return isalpha(c) || c == '_' || c >= 128; }
static bool id_part(unsigned char c) { return id_start(c) || isdigit(c); }
static const struct { const char *s; TokenKind k; } words[] = {
    {"fn", TOK_FN}, {"let", TOK_LET}, {"mut", TOK_MUT}, {"pub", TOK_PUB}, {"struct", TOK_STRUCT}, {"enum", TOK_ENUM}, {"impl", TOK_IMPL}, {"trait", TOK_TRAIT},
    {"type", TOK_TYPE}, {"const", TOK_CONST}, {"static", TOK_STATIC}, {"mod", TOK_MOD}, {"use", TOK_USE}, {"as", TOK_AS}, {"in", TOK_IN}, {"for", TOK_FOR},
    {"while", TOK_WHILE}, {"loop", TOK_LOOP}, {"if", TOK_IF}, {"else", TOK_ELSE}, {"match", TOK_MATCH}, {"return", TOK_RETURN}, {"break", TOK_BREAK},
    {"continue", TOK_CONTINUE}, {"true", TOK_TRUE}, {"false", TOK_FALSE}, {"self", TOK_SELF_LOWER}, {"Self", TOK_SELF_UPPER}, {"unsafe", TOK_UNSAFE},
    {"extern", TOK_EXTERN}, {"where", TOK_WHERE}, {"ref", TOK_REF}
};
static const struct { const char *s; TokenKind k; } marks[] = {  /* the longer ones first */
    {"<<=", TOK_SHLEQ}, {">>=", TOK_SHREQ}, {"..=", TOK_DOTDOTEQ}, {"::", TOK_COLONCOLON}, {"..", TOK_DOTDOT}, {"->", TOK_ARROW}, {"=>", TOK_FATARROW},
    {"&&", TOK_ANDAND}, {"||", TOK_OROR}, {"==", TOK_EQEQ}, {"!=", TOK_NEQ}, {"<=", TOK_LE}, {">=", TOK_GE}, {"<<", TOK_SHL}, {">>", TOK_SHR},
    {"+=", TOK_PLUSEQ}, {"-=", TOK_MINUSEQ}, {"*=", TOK_STAREQ}, {"/=", TOK_SLASHEQ}, {"%=", TOK_PERCENTEQ}, {"&=", TOK_AMPEQ}, {"|=", TOK_PIPEEQ}, {"^=", TOK_CARETEQ},
    {"(", TOK_LPAREN}, {")", TOK_RPAREN}, {"{", TOK_LBRACE}, {"}", TOK_RBRACE}, {"[", TOK_LBRACKET}, {"]", TOK_RBRACKET}, {",", TOK_COMMA}, {";", TOK_SEMI},
    {":", TOK_COLON}, {".", TOK_DOT}, {"#", TOK_HASH}, {"?", TOK_QUESTION}, {"@", TOK_AT}, {"$", TOK_DOLLAR}, {"!", TOK_BANG}, {"+", TOK_PLUS}, {"-", TOK_MINUS},
    {"*", TOK_STAR}, {"/", TOK_SLASH}, {"%", TOK_PERCENT}, {"&", TOK_AMP}, {"|", TOK_PIPE}, {"^", TOK_CARET}, {"~", TOK_TILDE}, {"=", TOK_EQ}, {"<", TOK_LT}, {">", TOK_GT}
};
static void put(Toks *t, uint32_t from, uint32_t to, int kind) {
    if (t->n == t->cap) { t->cap = t->cap ? 2 * t->cap : 256; t->v = realloc(t->v, (size_t)t->cap * sizeof(Tok)); if (!t->v) abort(); }
    t->v[t->n++] = (Tok){from, to, (TokenKind)kind};
}
static uint32_t quoted(const char *s, uint32_t i, uint32_t to, char quote) {  /* from behind the quote; a character ends with its line */
    while (i < to && s[i] != quote) { if (quote == '\'' && s[i] == '\n') return i; i += s[i] == '\\' && i + 1 < to ? 2 : 1; }
    return i < to ? i + 1 : to;
}
void lsp_scan(const char *s, uint32_t from, uint32_t to, bool comments, Toks *out) {
    uint32_t i = from;
    if (!i && to >= 3 && !memcmp(s, "\xef\xbb\xbf", 3)) i = 3;
    if (i + 1 < to && !from && s[i] == '#' && s[i + 1] == '!' && !(i + 2 < to && s[i + 2] == '[')) while (i < to && s[i] != '\n') ++i;
    while (i < to) {
        unsigned char c = (unsigned char)s[i]; uint32_t at = i, left = to - i;
        if (c <= ' ') { ++i; continue; }
        if (c == '/' && left > 1 && s[i + 1] == '/') {
            while (i < to && s[i] != '\n') ++i;
            uint32_t n = i - at; while (n && s[at + n - 1] == '\r') --n;
            if (comments) put(out, at, at + n, n > 2 && s[at + 2] == '/' && !(n > 3 && s[at + 3] == '/') ? TOK_DOC : n > 2 && s[at + 2] == '!' ? TOK_INNER_DOC : TOK_COMMENT);
            continue;
        }
        if (c == '/' && left > 1 && s[i + 1] == '*') {
            int deep = 1; i += 2;
            while (i < to && deep) { if (i + 1 < to && s[i] == '/' && s[i + 1] == '*') { ++deep; i += 2; } else if (i + 1 < to && s[i] == '*' && s[i + 1] == '/') { --deep; i += 2; } else ++i; }
            if (comments) put(out, at, i, i - at > 4 && s[at + 2] == '*' && s[at + 3] != '*' ? TOK_DOC : i - at > 4 && s[at + 2] == '!' ? TOK_INNER_DOC : TOK_COMMENT);
            continue;
        }
        /* r"..", br"..", b"..", c"..", b'.' */
        uint32_t k = i; if ((c == 'b' || c == 'c') && left > 1) ++k;
        if (k < to && s[k] == 'r' && k + 1 < to && (s[k + 1] == '"' || s[k + 1] == '#')) {
            uint32_t j = k + 1, n = 0; while (j < to && s[j] == '#') { ++j; ++n; }
            if (j < to && s[j] == '"') {
                for (++j; j < to; ++j) if (s[j] == '"') { uint32_t m = 0; while (m < n && j + 1 + m < to && s[j + 1 + m] == '#') ++m; if (m == n) { j += n + 1; break; } }
                i = j < to ? j : to; put(out, at, i, TOK_STR_LIT); continue;
            }
        }
        if (s[k] == '"' && (k == i || c != '"')) { i = quoted(s, k + 1, to, '"'); put(out, at, i, TOK_STR_LIT); continue; }
        if (c == 'b' && k > i && s[k] == '\'') { i = quoted(s, k + 1, to, '\''); put(out, at, i, TOK_CHAR_LIT); continue; }
        if (c == '\'') {
            if (left > 1 && id_start((unsigned char)s[i + 1])) {
                uint32_t j = i + 2; while (j < to && id_part((unsigned char)s[j])) ++j;
                if (j >= to || s[j] != '\'') { i = j; put(out, at, i, TOK_LABEL); continue; }
            }
            i = quoted(s, i + 1, to, '\''); put(out, at, i, TOK_CHAR_LIT); continue;
        }
        if (id_start(c)) {
            while (i < to && id_part((unsigned char)s[i])) ++i;
            int kind = TOK_IDENT;
            if (c >= 'S' && i - at < 10) for (size_t w = 0; w < sizeof(words) / sizeof(*words); ++w) if (*words[w].s == (char)c && strlen(words[w].s) == i - at && !memcmp(words[w].s, s + at, i - at)) kind = words[w].k;
            put(out, at, i, kind); continue;
        }
        if (isdigit(c)) {
            bool index = out->n && out->v[out->n - 1].kind == TOK_DOT && out->v[out->n - 1].end == at, decimal = false, based = c == '0' && left > 1 && strchr("xXoObB", s[i + 1]) && s[i + 1];
            while (i < to && (id_part((unsigned char)s[i]) && (unsigned char)s[i] < 128)) { if (!based && (s[i] == 'e' || s[i] == 'E') && i + 1 < to && (s[i + 1] == '-' || s[i + 1] == '+')) { ++i; decimal = true; } ++i; }
            if (!index && !based && i < to && s[i] == '.' && !(i + 1 < to && (s[i + 1] == '.' || id_start((unsigned char)s[i + 1])))) {
                decimal = true; ++i;
                while (i < to && (id_part((unsigned char)s[i]) && (unsigned char)s[i] < 128)) { if ((s[i] == 'e' || s[i] == 'E') && i + 1 < to && (s[i + 1] == '-' || s[i + 1] == '+')) ++i; ++i; }
            }
            if (!based && i - at > 3 && (!memcmp(s + i - 3, "f64", 3) || !memcmp(s + i - 3, "f32", 3))) decimal = true;
            put(out, at, i, decimal ? TOK_FLOAT_LIT : TOK_INT_LIT); continue;
        }
        size_t m = 0, count = sizeof(marks) / sizeof(*marks);
        while (m < count && !(*marks[m].s == (char)c && strlen(marks[m].s) <= left && !memcmp(marks[m].s, s + i, strlen(marks[m].s)))) ++m;
        if (m == count) { ++i; continue; }
        i += (uint32_t)strlen(marks[m].s); put(out, at, i, marks[m].k);
    }
}

/* ---- the reader ---- */
typedef struct Word { uint32_t start, end, doc, doc_end; TokenKind kind; } Word;
typedef struct P { LspFile *f; const char *s; Word *v; int n, i, deep; bool split; } P;
enum { DEEPEST = 160, TALLEST = 2000 };

static TokenKind ahead(const P *p, int k) { return p->i + k < p->n ? p->v[p->i + k].kind : TOK_EOF; }
static TokenKind now(const P *p) { return ahead(p, 0); }
static const Word *word(const P *p) { return &p->v[p->i < p->n ? p->i : p->n]; }
static uint32_t before(const P *p) { return p->i ? p->v[p->i - 1].end : p->v[0].start; }
static bool is_word(const P *p, int k, const char *s) {
    if (p->i + k >= p->n) return false;
    const Word *w = &p->v[p->i + k]; size_t n = strlen(s);
    return w->end - w->start == n && !memcmp(p->s + w->start, s, n);
}
static bool eat(P *p, TokenKind k) { if (now(p) != k) return false; ++p->i; return true; }
static Node *node(P *p, NodeKind k, uint32_t start) { Node *n = arena_alloc(&p->f->mem, sizeof(*n)); n->kind = k; n->start = start; n->end = start; n->file = p->f; return n; }
static Node *hold(Node *in, Node *n) {
    if (!n) return NULL;
    n->up = in; n->next = NULL; n->held = true; n->let = !in->last ? NULL : in->last->kind == N_LET ? in->last : in->last->let;
    if (in->last) in->last->next = n; else in->first = n;
    if (in->tall <= n->tall) in->tall = n->tall + 1;
    in->last = n; return n;
}
static Node *done(P *p, Node *n) { uint32_t e = before(p); n->end = e > n->start ? e : n->start; return n; }
static void named(Node *n, const Word *w) { n->name = w->start; n->name_end = w->end; }
static bool nameable(TokenKind k) { return k == TOK_IDENT || k == TOK_SELF_LOWER || k == TOK_SELF_UPPER; }
/* Past the token here, with all that is in it if it opens something. */
static void skip(P *p) {
    int deep = 0;
    do {
        TokenKind k = now(p);
        if (k == TOK_EOF) return;
        if (k == TOK_LPAREN || k == TOK_LBRACE || k == TOK_LBRACKET) ++deep;
        else if (k == TOK_RPAREN || k == TOK_RBRACE || k == TOK_RBRACKET) --deep;
        ++p->i;
    } while (deep > 0);
}
static void split(P *p, TokenKind rest) {  /* `>>` in a type is two `>` */
    if (!p->split) {}
    p->v[p->i].start++; p->v[p->i].kind = rest;
}
static bool angle(P *p) {
    switch (now(p)) {
    case TOK_GT: ++p->i; return true;
    case TOK_SHR: split(p, TOK_GT); return true;
    case TOK_GE: split(p, TOK_EQ); return true;
    case TOK_SHREQ: split(p, TOK_GE); return true;
    default: return false;
    }
}
static bool at_angle(const P *p) { TokenKind k = now(p); return k == TOK_GT || k == TOK_SHR || k == TOK_GE || k == TOK_SHREQ; }

static Node *type(P *p);
static Node *pattern(P *p);
static Node *expr(P *p, int least, bool literal);
static Node *block(P *p);
static bool item(P *p, Node *in, bool foreign);
static void macro_args(P *p, Node *n, const char *name, size_t len);

static void type_args(P *p, Node *seg) {
    if (now(p) == TOK_SHL) split(p, TOK_LT); else if (!eat(p, TOK_LT)) return;
    if (now(p) == TOK_LT && p->i && p->v[p->i].start == p->v[p->i].end) ++p->i;
    while (now(p) != TOK_EOF && !at_angle(p)) {
        int was = p->i;
        if (eat(p, TOK_LABEL)) {}
        else if (now(p) == TOK_IDENT && ahead(p, 1) == TOK_EQ) { Node *b = node(p, N_BIND, word(p)->start); named(b, word(p)); p->i += 2; b->type = hold(b, type(p)); hold(seg, done(p, b)); }
        else if (now(p) == TOK_INT_LIT || now(p) == TOK_LBRACE) { Node *l = node(p, N_LIT, word(p)->start); l->op = now(p); skip(p); hold(seg, done(p, l)); }
        else hold(seg, type(p));
        if (!eat(p, TOK_COMMA) && !at_angle(p)) { if (p->i == was) return; break; }
    }
    angle(p);
}
/* `a::b<T>::c`; `types`: a `<` needs no `::` before it. */
static Node *path(P *p, bool types) {
    Node *n = node(p, N_PATH, word(p)->start);
    if (now(p) == TOK_LT || now(p) == TOK_SHL) {  /* `<T as Trait>::Item` */
        Node *s = node(p, N_SEG, word(p)->start); s->name = s->name_end = word(p)->start;
        if (now(p) == TOK_SHL) split(p, TOK_LT); else ++p->i;
        s->type = hold(s, type(p));
        if (eat(p, TOK_AS)) s->value = hold(s, type(p));
        angle(p); hold(n, done(p, s));
        if (!eat(p, TOK_COLONCOLON)) return done(p, n);
    }
    eat(p, TOK_COLONCOLON);
    for (;;) {
        if (!nameable(now(p))) {  /* `a::` and nothing yet: a segment without a name */
            if (n->first) { Node *s = node(p, N_SEG, before(p)); s->name = s->name_end = before(p); hold(n, s); }
            break;
        }
        Node *s = hold(n, node(p, N_SEG, word(p)->start)); named(s, word(p)); ++p->i;
        if (types && (now(p) == TOK_LT || now(p) == TOK_SHL)) type_args(p, s);
        else if (types && now(p) == TOK_LPAREN && s->name_end - s->name >= 2 && p->s[s->name] == 'F' && p->s[s->name + 1] == 'n') {  /* `Fn(A) -> B` */
            Node *t = node(p, N_TUPLE, word(p)->start); ++p->i;
            while (now(p) != TOK_RPAREN && now(p) != TOK_EOF) { int was = p->i; hold(t, type(p)); if (!eat(p, TOK_COMMA) || p->i == was) break; }
            eat(p, TOK_RPAREN); s->on = hold(s, done(p, t));
            if (eat(p, TOK_ARROW)) s->type = hold(s, type(p));
        }
        done(p, s);
        if (now(p) != TOK_COLONCOLON) break;
        if (!types && (ahead(p, 1) == TOK_LT || ahead(p, 1) == TOK_SHL)) { ++p->i; type_args(p, s); done(p, s); if (now(p) != TOK_COLONCOLON) break; }
        ++p->i;
    }
    return done(p, n);
}
static void bounds(P *p, Node *in) {
    do {
        if (eat(p, TOK_LABEL)) continue;
        bool open = eat(p, TOK_LPAREN); eat(p, TOK_QUESTION);
        if (now(p) == TOK_FOR) { ++p->i; Node none = {0}; none.file = p->f; type_args(p, &none); }
        if (now(p) == TOK_IDENT || now(p) == TOK_COLONCOLON) hold(in, path(p, true));
        if (open) eat(p, TOK_RPAREN);
    } while (eat(p, TOK_PLUS));
}
static Node *type(P *p) {
    Node *n; uint32_t at = word(p)->start;
    if (++p->deep > DEEPEST) { skip(p); --p->deep; return done(p, node(p, N_HOLE, at)); }
    switch (now(p)) {
    case TOK_ANDAND: { n = node(p, N_REF, at); split(p, TOK_AMP); n->type = hold(n, type(p)); break; }
    case TOK_AMP: n = node(p, N_REF, at); ++p->i; eat(p, TOK_LABEL); n->is_mut = eat(p, TOK_MUT); n->type = hold(n, type(p)); break;
    case TOK_STAR: n = node(p, N_REF, at); n->op = TOK_STAR; ++p->i; if (!eat(p, TOK_CONST)) n->is_mut = eat(p, TOK_MUT); n->type = hold(n, type(p)); break;
    case TOK_LBRACKET:
        n = node(p, N_SLICE, at); ++p->i; n->type = hold(n, type(p));
        if (eat(p, TOK_SEMI)) { n->kind = N_ARRAY; n->value = hold(n, expr(p, 0, true)); }
        eat(p, TOK_RBRACKET); break;
    case TOK_LPAREN: {
        bool comma = false; n = node(p, N_TUPLE, at); ++p->i;
        while (now(p) != TOK_RPAREN && now(p) != TOK_EOF) { int was = p->i; hold(n, type(p)); comma = eat(p, TOK_COMMA); if (!comma || p->i == was) break; }
        eat(p, TOK_RPAREN);
        if (!comma && n->first && n->first == n->last) { Node *in = n->first; in->next = NULL; in->up = NULL; --p->deep; return in; }
        break;
    }
    case TOK_UNSAFE: case TOK_EXTERN: case TOK_FN:
        n = node(p, N_FNTYPE, at);
        eat(p, TOK_UNSAFE); if (eat(p, TOK_EXTERN)) eat(p, TOK_STR_LIT);
        if (eat(p, TOK_FN) && eat(p, TOK_LPAREN)) {
            while (now(p) != TOK_RPAREN && now(p) != TOK_EOF) { int was = p->i; if (now(p) == TOK_IDENT && ahead(p, 1) == TOK_COLON) p->i += 2; hold(n, type(p)); if (!eat(p, TOK_COMMA) || p->i == was) break; }
            eat(p, TOK_RPAREN);
        }
        if (eat(p, TOK_ARROW)) n->type = hold(n, type(p));
        break;
    case TOK_IMPL: n = node(p, N_DYN, at); n->op = TOK_IMPL; ++p->i; bounds(p, n); break;
    case TOK_BANG: n = node(p, N_HOLE, at); n->op = TOK_BANG; ++p->i; break;
    case TOK_IDENT:
        if (is_word(p, 0, "dyn") && (ahead(p, 1) == TOK_IDENT || ahead(p, 1) == TOK_LPAREN || ahead(p, 1) == TOK_FOR)) { n = node(p, N_DYN, at); ++p->i; bounds(p, n); break; }
        if (is_word(p, 0, "_")) { n = node(p, N_HOLE, at); ++p->i; break; }
        /* fall through */
    case TOK_SELF_UPPER: case TOK_SELF_LOWER: case TOK_COLONCOLON: case TOK_LT: case TOK_SHL: n = path(p, true); break;
    default: n = node(p, N_HOLE, before(p));
    }
    --p->deep; return done(p, n);
}

/* ---- patterns ---- */
static bool plain_name(const P *p, const Word *w) { return w->kind == TOK_IDENT && !(w->end - w->start == 1 && p->s[w->start] == '_'); }
static Node *one_pattern(P *p) {
    Node *n; uint32_t at = word(p)->start;
    if (++p->deep > DEEPEST) { skip(p); --p->deep; return done(p, node(p, N_PLIT, at)); }
    switch (now(p)) {
    case TOK_AMP: case TOK_ANDAND: n = node(p, N_PREF, at); if (now(p) == TOK_ANDAND) split(p, TOK_AMP); else { ++p->i; eat(p, TOK_MUT); } n->on = hold(n, one_pattern(p)); break;
    case TOK_LPAREN: case TOK_LBRACKET: {
        TokenKind close = now(p) == TOK_LPAREN ? TOK_RPAREN : TOK_RBRACKET;
        n = node(p, close == TOK_RPAREN ? N_PTUPLE : N_PSLICE, at); ++p->i; bool comma = false;
        while (now(p) != close && now(p) != TOK_EOF) { int was = p->i; hold(n, pattern(p)); comma = eat(p, TOK_COMMA); if (!comma || p->i == was) break; }
        eat(p, close);
        n->star = close == TOK_RPAREN && !comma && n->first && n->first == n->last && n->first->kind != N_PLIT;  /* only brackets around it */
        break;
    }
    case TOK_REF: case TOK_MUT: case TOK_IDENT: case TOK_SELF_UPPER: case TOK_COLONCOLON: case TOK_LT: case TOK_SELF_LOWER: {
        bool by = eat(p, TOK_REF), mut = eat(p, TOK_MUT);
        if (!by && !mut && is_word(p, 0, "_")) { n = node(p, N_PLIT, at); ++p->i; break; }
        if (plain_name(p, word(p)) && ahead(p, 1) != TOK_COLONCOLON && ahead(p, 1) != TOK_LPAREN && ahead(p, 1) != TOK_LBRACE && !(ahead(p, 1) == TOK_BANG && ahead(p, 2) == TOK_LPAREN)) {
            n = node(p, N_NAME, at); named(n, word(p)); ++p->i; n->by_ref = by; n->is_mut = mut;
            if (eat(p, TOK_AT)) n->on = hold(n, one_pattern(p));
            else if (now(p) == TOK_DOTDOT || now(p) == TOK_DOTDOTEQ) { n->kind = N_PLIT; Node *of = node(p, N_PATH, at); Node *s = hold(of, node(p, N_SEG, at)); named(s, &p->v[p->i - 1]); s->end = of->end = s->name_end; hold(n, of); n->name = n->name_end = 0; ++p->i; if (now(p) == TOK_IDENT || now(p) == TOK_INT_LIT || now(p) == TOK_CHAR_LIT || now(p) == TOK_MINUS) hold(n, expr(p, 90, false)); }
            break;
        }
        if (now(p) != TOK_IDENT && now(p) != TOK_SELF_UPPER && now(p) != TOK_COLONCOLON && now(p) != TOK_LT) { n = node(p, N_PLIT, at); if (now(p) == TOK_SELF_LOWER) ++p->i; break; }
        Node *of = path(p, false);
        if (eat(p, TOK_LPAREN)) {
            n = node(p, N_PCALL, at); n->on = hold(n, of);
            while (now(p) != TOK_RPAREN && now(p) != TOK_EOF) { int was = p->i; hold(n, pattern(p)); if (!eat(p, TOK_COMMA) || p->i == was) break; }
            eat(p, TOK_RPAREN);
        } else if (eat(p, TOK_LBRACE)) {
            n = node(p, N_PSTRUCT, at); n->on = hold(n, of);
            while (now(p) != TOK_RBRACE && now(p) != TOK_EOF) {
                int was = p->i;
                if (eat(p, TOK_DOTDOT)) { n->star = true; eat(p, TOK_COMMA); continue; }
                Node *d = node(p, N_PFIELD, word(p)->start); bool r = eat(p, TOK_REF), m = eat(p, TOK_MUT);
                if (now(p) == TOK_IDENT || now(p) == TOK_INT_LIT) {
                    named(d, word(p)); ++p->i;
                    if (eat(p, TOK_COLON)) d->on = hold(d, pattern(p));
                    else { Node *b = node(p, N_NAME, d->name); b->name = d->name; b->name_end = d->name_end; b->by_ref = r; b->is_mut = m; b->star = d->star = true; d->on = hold(d, done(p, b)); }
                    hold(n, done(p, d));
                }
                if (!eat(p, TOK_COMMA) && p->i == was) { if (now(p) == TOK_LBRACE || now(p) == TOK_FATARROW || now(p) == TOK_SEMI) break; skip(p); }
            }
            eat(p, TOK_RBRACE);
        } else {
            n = node(p, N_PCALL, at); n->star = true; n->on = hold(n, of);
            if (now(p) == TOK_DOTDOT || now(p) == TOK_DOTDOTEQ) { ++p->i; if (now(p) == TOK_IDENT || now(p) == TOK_INT_LIT || now(p) == TOK_CHAR_LIT || now(p) == TOK_MINUS) hold(n, expr(p, 90, false)); }
        }
        break;
    }
    case TOK_DOTDOT: case TOK_DOTDOTEQ: n = node(p, N_PLIT, at); n->op = now(p); ++p->i; if (now(p) == TOK_INT_LIT || now(p) == TOK_CHAR_LIT || now(p) == TOK_MINUS || now(p) == TOK_IDENT) hold(n, expr(p, 90, false)); break;
    case TOK_MINUS: case TOK_INT_LIT: case TOK_FLOAT_LIT: case TOK_CHAR_LIT: case TOK_STR_LIT: case TOK_TRUE: case TOK_FALSE:
        n = node(p, N_PLIT, at); eat(p, TOK_MINUS); n->op = now(p); if (now(p) != TOK_EOF) ++p->i;
        if (now(p) == TOK_DOTDOT || now(p) == TOK_DOTDOTEQ) { ++p->i; if (now(p) == TOK_INT_LIT || now(p) == TOK_CHAR_LIT || now(p) == TOK_MINUS || now(p) == TOK_IDENT) hold(n, expr(p, 90, false)); }
        break;
    default: n = node(p, N_PLIT, before(p));
    }
    --p->deep; return done(p, n);
}
static Node *pattern(P *p) {
    uint32_t at = word(p)->start; eat(p, TOK_PIPE);
    Node *n = one_pattern(p);
    if (now(p) != TOK_PIPE) return n;
    Node *all = node(p, N_POR, at); hold(all, n);
    while (eat(p, TOK_PIPE)) hold(all, one_pattern(p));
    return done(p, all);
}

/* ---- expressions ---- */
static Node *list(P *p, Node *n, TokenKind close) {  /* what stands between brackets, behind the first */
    while (now(p) != close && now(p) != TOK_EOF && now(p) != TOK_SEMI && now(p) != TOK_RBRACE) {
        int was = p->i;
        while (now(p) == TOK_HASH && ahead(p, 1) == TOK_LBRACKET) { ++p->i; skip(p); }
        hold(n, expr(p, 0, true));
        if (!eat(p, TOK_COMMA)) { if (now(p) == close || p->i == was || now(p) == TOK_EOF) break; }
    }
    if (now(p) == close) ++p->i;
    return n;
}
static void clauses(P *p, Node *n) {
    while ((is_word(p, 0, "requires") || is_word(p, 0, "ensures") || is_word(p, 0, "invariant")) && ahead(p, 1) == TOK_LBRACE) {
        Node *c = node(p, N_CLAUSE, word(p)->start); named(c, word(p)); ++p->i;
        c->body = hold(c, block(p)); hold(n, done(p, c));
    }
}
static Node *condition(P *p) { return expr(p, 0, false); }
static Node *if_expr(P *p) {
    Node *n = node(p, N_IF, word(p)->start); ++p->i;
    n->on = hold(n, condition(p));
    if (now(p) == TOK_LBRACE) n->body = hold(n, block(p));
    if (eat(p, TOK_ELSE)) {
        if (now(p) == TOK_IF && ++p->deep <= DEEPEST) { n->value = hold(n, if_expr(p)); --p->deep; }
        else if (now(p) == TOK_LBRACE) n->value = hold(n, block(p));
    }
    return done(p, n);
}
static Node *match_expr(P *p) {
    Node *n = node(p, N_MATCH, word(p)->start); ++p->i;
    n->on = hold(n, condition(p));
    if (!eat(p, TOK_LBRACE)) return done(p, n);
    while (now(p) != TOK_RBRACE && now(p) != TOK_EOF) {
        int was = p->i;
        while (now(p) == TOK_HASH && ahead(p, 1) == TOK_LBRACKET) { ++p->i; skip(p); }
        Node *a = node(p, N_ARM, word(p)->start);
        a->on = hold(a, pattern(p));
        if (eat(p, TOK_IF)) a->value = hold(a, expr(p, 0, true));
        bool arrow = eat(p, TOK_FATARROW);
        if (arrow && now(p) != TOK_RBRACE) a->body = hold(a, expr(p, 0, true));
        hold(n, done(p, a));
        if (!eat(p, TOK_COMMA) && p->i == was) skip(p);
    }
    eat(p, TOK_RBRACE); return done(p, n);
}
static Node *closure(P *p) {
    Node *n = node(p, N_CLOSURE, word(p)->start);
    if (is_word(p, 0, "async")) { n->is_async = true; ++p->i; }
    if (is_word(p, 0, "move")) ++p->i;
    if (!eat(p, TOK_OROR) && eat(p, TOK_PIPE)) {
        while (now(p) != TOK_PIPE && now(p) != TOK_EOF) {
            int was = p->i; Node *a = node(p, N_PARAM, word(p)->start);
            a->on = hold(a, one_pattern(p)); if (a->on && a->on->kind == N_NAME) { a->name = a->on->name; a->name_end = a->on->name_end; }
            if (eat(p, TOK_COLON)) a->type = hold(a, type(p));
            hold(n, done(p, a));
            if (!eat(p, TOK_COMMA) && now(p) != TOK_PIPE) { if (p->i == was) break; if (now(p) == TOK_RPAREN || now(p) == TOK_SEMI) break; }
        }
        eat(p, TOK_PIPE);
    }
    if (eat(p, TOK_ARROW)) n->type = hold(n, type(p));
    if (now(p) != TOK_RPAREN && now(p) != TOK_COMMA && now(p) != TOK_SEMI && now(p) != TOK_EOF) n->body = hold(n, expr(p, 0, true));
    return done(p, n);
}
/* `{name}` and `{name:?}` in the text of a print or a format: the name of a variable. */
static void embedded(P *p, Node *in, const Word *w) {
    const char *s = p->s; uint32_t i = w->start; while (i < w->end && s[i] != '"') ++i;
    for (++i; i + 1 < w->end; ++i) {
        if (s[i] == '\\') { ++i; continue; }
        if (s[i] == '}' ) { continue; }
        if (s[i] != '{') continue;
        if (s[i + 1] == '{') { ++i; continue; }
        for (int part = 0; i < w->end && s[i] != '}' && part < 4; ++part) {  /* the name, and then widths like `:>w$.p$` */
            uint32_t from = i + 1; if (!part && !(id_start((unsigned char)s[from]))) { while (i < w->end && s[i] != ':' && s[i] != '}') ++i; }
            else if (!part) {
                uint32_t to = from; while (to < w->end && id_part((unsigned char)s[to])) ++to;
                if (s[to] != ':' && s[to] != '}') return;
                Word name = {.start = from, .end = to, .kind = TOK_IDENT}; Node *n = node(p, N_PATH, from), *g = hold(n, node(p, N_SEG, from));
                named(g, &name); g->end = n->end = to; n->op = TOK_STR_LIT; hold(in, n); i = to;
            }
            if (s[i] != ':' && !part) break;
            uint32_t k = i; while (k < w->end && s[k] != '$' && s[k] != '}' && s[k] != '"') ++k;
            if (s[k] != '$') { i = k; break; }
            uint32_t b = k; while (b > i && id_part((unsigned char)s[b - 1])) --b;
            while (b < k && isdigit((unsigned char)s[b])) ++b;  /* `0w$`: a zero before the width */
            if (b < k) { Word name = {.start = b, .end = k, .kind = TOK_IDENT}; Node *n = node(p, N_PATH, b), *g = hold(n, node(p, N_SEG, b)); named(g, &name); g->end = n->end = k; n->op = TOK_STR_LIT; hold(in, n); }
            i = k; if (s[i] == '$') ++i;
            if (s[i] == '}') break;
            --i;
        }
    }
}
static bool says(const char *name, size_t len, const char *const *all) { for (; *all; ++all) if (strlen(*all) == len && !memcmp(*all, name, len)) return true; return false; }
static void macro_args(P *p, Node *n, const char *name, size_t len) {
    static const char *const formats[] = {"println", "print", "eprintln", "eprint", "format", "panic", "write", "writeln", "assert", "assert_eq", "assert_ne", "debug_assert", "debug_assert_eq", "debug_assert_ne", "todo", "unimplemented", "unreachable", "anyhow", "bail", "ensure", "info", "warn", "error", "debug", "trace", NULL};
    static const char *const looks[] = {"matches", NULL};
    TokenKind open = now(p), close = open == TOK_LPAREN ? TOK_RPAREN : open == TOK_LBRACE ? TOK_RBRACE : open == TOK_LBRACKET ? TOK_RBRACKET : TOK_EOF;
    if (close == TOK_EOF) return;
    bool texts = says(name, len, formats), look = says(name, len, looks); int at = 0;
    int from = p->i, deep = 0, to = p->i;  /* a macro ends where its bracket does, whatever is in it */
    for (; to < p->n; ++to) { TokenKind k = p->v[to].kind; if (k == TOK_LPAREN || k == TOK_LBRACE || k == TOK_LBRACKET) ++deep; else if (k == TOK_RPAREN || k == TOK_RBRACE || k == TOK_RBRACKET) if (!--deep) break; }
    int end = p->n; Word was_end = p->v[to]; bool closed = to < p->n;
    p->n = to; if (closed) p->v[to] = (Word){.start = was_end.start, .end = was_end.start, .kind = TOK_EOF};
    ++p->i; (void)from;
    while (p->i < p->n) {
        int was = p->i;
        if (texts && now(p) == TOK_STR_LIT) embedded(p, n, word(p));
        if (look && at == 1) { hold(n, pattern(p)); if (eat(p, TOK_IF)) hold(n, expr(p, 0, true)); }
        else if (now(p) == TOK_LET || now(p) == TOK_FN || now(p) == TOK_STRUCT || now(p) == TOK_STATIC || (now(p) == TOK_PUB)) { if (!item(p, n, false)) hold(n, expr(p, 0, true)); }
        else {
            Node *e = expr(p, 0, true); hold(n, e);
            if (now(p) == TOK_FATARROW && ++p->i < p->n) {  /* `x = work() => body` of select!: x is a name in the body */
                Node *a = node(p, N_ARM, e->start); n->last = n->first == e ? NULL : n->first; if (!n->last) n->first = NULL; else { while (n->last->next != e) n->last = n->last->next; n->last->next = NULL; }
                if (e->kind == N_ASSIGN && e->on && e->on->kind == N_PATH && e->on->first && e->on->first == e->on->last) { Node *b = node(p, N_NAME, e->on->start); b->name = e->on->first->name; b->name_end = e->on->first->name_end; b->end = b->name_end; a->on = hold(a, b); a->value = hold(a, e->value); }
                else hold(a, e);
                a->body = hold(a, expr(p, 0, true)); hold(n, done(p, a));
            }
        }
        if (eat(p, TOK_COMMA)) ++at; else if (!eat(p, TOK_SEMI) && !eat(p, TOK_COLON) && !eat(p, TOK_FATARROW) && p->i == was) skip(p);
        if (p->i > p->n) p->i = p->n;
    }
    p->n = end; if (closed) p->v[to] = was_end;
    p->i = to < end ? to + 1 : end;
}
static void struct_fields(P *p, Node *n) {
    ++p->i;
    while (now(p) != TOK_RBRACE && now(p) != TOK_EOF) {
        int was = p->i;
        while (now(p) == TOK_HASH && ahead(p, 1) == TOK_LBRACKET) { ++p->i; skip(p); }
        if (eat(p, TOK_DOTDOT)) { if (now(p) != TOK_RBRACE) n->value = hold(n, expr(p, 0, true)); }
        else if (now(p) == TOK_IDENT || now(p) == TOK_INT_LIT) {
            Node *d = node(p, N_INIT, word(p)->start); named(d, word(p)); ++p->i;
            if (eat(p, TOK_COLON)) { if (now(p) != TOK_COMMA && now(p) != TOK_RBRACE) d->value = hold(d, expr(p, 0, true)); }
            else { Node *v = node(p, N_PATH, d->name), *g = hold(v, node(p, N_SEG, d->name)); g->name = d->name; g->name_end = d->name_end; g->end = v->end = d->name_end; d->star = v->star = true; d->value = hold(d, v); }
            hold(n, done(p, d));
        }
        if (!eat(p, TOK_COMMA) && p->i == was) { if (now(p) == TOK_SEMI) break; skip(p); }
    }
    eat(p, TOK_RBRACE);
}
/* Whether `{` here begins the fields of a struct: `Name {`, where a block could follow, too. */
static bool fields_follow(const P *p) {
    TokenKind a = ahead(p, 1), b = ahead(p, 2);
    return a == TOK_RBRACE || a == TOK_DOTDOT || a == TOK_HASH || ((a == TOK_IDENT || a == TOK_INT_LIT) && (b == TOK_COLON || b == TOK_COMMA || b == TOK_RBRACE));
}
static Node *prefix(P *p, bool literal) {
    uint32_t at = word(p)->start; Node *n; TokenKind k = now(p);
    switch (k) {
    case TOK_INT_LIT: case TOK_FLOAT_LIT: case TOK_STR_LIT: case TOK_CHAR_LIT: case TOK_TRUE: case TOK_FALSE: n = node(p, N_LIT, at); n->op = k; ++p->i; return done(p, n);
    case TOK_MINUS: case TOK_BANG: case TOK_STAR: n = node(p, N_UNARY, at); n->op = k; ++p->i; n->on = hold(n, expr(p, 80, literal)); return done(p, n);
    case TOK_AMP: case TOK_ANDAND: n = node(p, N_UNARY, at); n->op = TOK_AMP; if (k == TOK_ANDAND) split(p, TOK_AMP); else ++p->i; n->is_mut = eat(p, TOK_MUT); n->on = hold(n, expr(p, 80, literal)); return done(p, n);
    case TOK_DOTDOT: case TOK_DOTDOTEQ: n = node(p, N_RANGE, at); n->op = k; ++p->i; k = now(p); if (k != TOK_RPAREN && k != TOK_RBRACKET && k != TOK_COMMA && k != TOK_SEMI && k != TOK_EOF && k != TOK_LBRACE && k != TOK_RBRACE) n->value = hold(n, expr(p, 6, literal)); return done(p, n);
    case TOK_LPAREN: {
        n = node(p, N_TUPLELIT, at); ++p->i; bool comma = false;
        while (now(p) != TOK_RPAREN && now(p) != TOK_EOF && now(p) != TOK_SEMI && now(p) != TOK_RBRACE) { int was = p->i; hold(n, expr(p, 0, true)); comma = eat(p, TOK_COMMA); if (!comma || p->i == was) break; }
        eat(p, TOK_RPAREN);
        if (!comma && n->first && n->first == n->last) { n->kind = N_PAREN; n->on = n->first; }
        return done(p, n);
    }
    case TOK_LBRACKET:
        n = node(p, N_LIST, at); ++p->i;
        if (now(p) != TOK_RBRACKET) { hold(n, expr(p, 0, true)); if (eat(p, TOK_SEMI)) { n->star = true; n->value = hold(n, expr(p, 0, true)); eat(p, TOK_RBRACKET); return done(p, n); } eat(p, TOK_COMMA); }
        list(p, n, TOK_RBRACKET); return done(p, n);
    case TOK_LBRACE: return block(p);
    case TOK_IF: return if_expr(p);
    case TOK_MATCH: return match_expr(p);
    case TOK_LET: n = node(p, N_LET, at); n->star = true; ++p->i; n->on = hold(n, pattern(p)); if (eat(p, TOK_EQ)) n->value = hold(n, expr(p, 25, false)); return done(p, n);
    case TOK_LABEL: {
        uint32_t from = at, name = word(p)->start, name_end = word(p)->end; ++p->i;
        if (eat(p, TOK_COLON) && (now(p) == TOK_FOR || now(p) == TOK_WHILE || now(p) == TOK_LOOP || now(p) == TOK_LBRACE)) { n = prefix(p, literal); n->start = from; if (n->kind != N_BLOCK) { n->name = name; n->name_end = name_end; } return n; }
        n = node(p, N_LIT, at); return done(p, n);
    }
    case TOK_FOR: n = node(p, N_FOR, at); ++p->i; n->on = hold(n, pattern(p)); if (eat(p, TOK_IN)) n->value = hold(n, condition(p)); clauses(p, n); if (now(p) == TOK_LBRACE) n->body = hold(n, block(p)); return done(p, n);
    case TOK_WHILE: n = node(p, N_WHILE, at); ++p->i; n->on = hold(n, condition(p)); clauses(p, n); if (now(p) == TOK_LBRACE) n->body = hold(n, block(p)); return done(p, n);
    case TOK_LOOP: n = node(p, N_LOOP, at); ++p->i; clauses(p, n); if (now(p) == TOK_LBRACE) n->body = hold(n, block(p)); return done(p, n);
    case TOK_UNSAFE: ++p->i; if (now(p) == TOK_LBRACE) { n = block(p); n->start = at; n->is_unsafe = true; return n; } return done(p, node(p, N_LIT, at));
    case TOK_PIPE: case TOK_OROR: return closure(p);
    case TOK_RETURN: case TOK_BREAK: case TOK_CONTINUE:
        n = node(p, k == TOK_RETURN ? N_RETURN : N_BREAK, at); ++p->i; if (k != TOK_RETURN) eat(p, TOK_LABEL); k = now(p);
        if (n->kind != N_BREAK || p->v[p->i - 1].kind != TOK_CONTINUE) if (k != TOK_SEMI && k != TOK_RBRACE && k != TOK_RPAREN && k != TOK_COMMA && k != TOK_EOF && k != TOK_RBRACKET && k != TOK_ELSE && !(k == TOK_LBRACE && !literal)) n->value = hold(n, expr(p, 0, literal));
        return done(p, n);
    case TOK_IDENT:
        if (is_word(p, 0, "move") && (ahead(p, 1) == TOK_PIPE || ahead(p, 1) == TOK_OROR)) return closure(p);
        if (is_word(p, 0, "async") && (ahead(p, 1) == TOK_PIPE || ahead(p, 1) == TOK_OROR || (is_word(p, 1, "move") && ahead(p, 2) != TOK_LBRACE))) return closure(p);
        if (is_word(p, 0, "async") && (ahead(p, 1) == TOK_LBRACE || is_word(p, 1, "move"))) { ++p->i; if (is_word(p, 0, "move")) ++p->i; n = block(p); n->start = at; n->is_async = true; return n; }
        if ((is_word(p, 0, "old") || is_word(p, 0, "new")) && ahead(p, 1) == TOK_LPAREN) {}  /* `old(x)` in a contract: a call of something that is no function */
        /* fall through */
    case TOK_SELF_LOWER: case TOK_SELF_UPPER: case TOK_COLONCOLON: case TOK_LT: {
        Node *of = path(p, false);
        if (!of->first) { if (now(p) != TOK_EOF) ++p->i; return done(p, of); }
        if (now(p) == TOK_BANG && (ahead(p, 1) == TOK_LPAREN || ahead(p, 1) == TOK_LBRACE || ahead(p, 1) == TOK_LBRACKET)) {
            ++p->i; n = node(p, N_INVOKE, at); n->on = hold(n, of); n->op = now(p);
            macro_args(p, n, p->s + of->last->name, of->last->name_end - of->last->name); return done(p, n);
        }
        if (now(p) == TOK_LBRACE && of->last->name < of->last->name_end && (literal ? (isupper((unsigned char)p->s[of->last->name]) || fields_follow(p)) : false)) {
            n = node(p, N_STRUCTLIT, at); n->on = hold(n, of); struct_fields(p, n); return done(p, n);
        }
        return of;
    }
    default: return node(p, N_LIT, at < before(p) ? at : before(p));  /* nothing here: an empty one */
    }
}
static int binds(TokenKind k, int *right) {
    int l;
    switch (k) {
    case TOK_EQ: case TOK_PLUSEQ: case TOK_MINUSEQ: case TOK_STAREQ: case TOK_SLASHEQ: case TOK_PERCENTEQ: case TOK_AMPEQ: case TOK_PIPEEQ: case TOK_CARETEQ: case TOK_SHLEQ: case TOK_SHREQ: *right = 2; return 3;
    case TOK_DOTDOT: case TOK_DOTDOTEQ: *right = 6; return 5;
    case TOK_OROR: l = 10; break;
    case TOK_ANDAND: l = 20; break;
    case TOK_EQEQ: case TOK_NEQ: case TOK_LT: case TOK_LE: case TOK_GT: case TOK_GE: l = 30; break;
    case TOK_PIPE: l = 40; break;
    case TOK_CARET: l = 45; break;
    case TOK_AMP: l = 50; break;
    case TOK_SHL: case TOK_SHR: l = 55; break;
    case TOK_PLUS: case TOK_MINUS: l = 60; break;
    case TOK_STAR: case TOK_SLASH: case TOK_PERCENT: l = 70; break;
    case TOK_AS: l = 75; break;
    default: return -1;
    }
    *right = l + 1; return l;
}
static Node *around(P *p, NodeKind k, Node *left) { Node *n = node(p, k, left->start); hold(n, left); n->on = left; return n; }
static Node *expr_from(P *p, Node *left, int least, bool literal) {
    for (;;) {
        TokenKind k = now(p); Node *n;
        /* `a.b().b()..`, `1 + 1 + ..`: each step is around the one before, and who looks at the tree goes down all of them */
        if (left->tall > TALLEST) { uint32_t end = left->end; left = node(p, N_LIT, left->start); left->end = end; }
        if (k == TOK_DOT) {
            ++p->i;
            if (is_word(p, 0, "await") && ahead(p, 1) != TOK_LPAREN) { n = around(p, N_AWAIT, left); named(n, word(p)); ++p->i; left = done(p, n); continue; }
            n = around(p, N_GET, left);
            /* `x.` before a new line: the name of the next statement is none of x */
            bool line = p->i < p->n && memchr(p->s + before(p), '\n', word(p)->start - before(p)) != NULL;
            bool other = line && (ahead(p, 1) == TOK_EQ || ahead(p, 1) == TOK_COLONCOLON || ahead(p, 1) == TOK_DOT || ahead(p, 1) == TOK_BANG || (ahead(p, 1) != TOK_LPAREN && ahead(p, 1) != TOK_SEMI && ahead(p, 1) != TOK_RBRACE && ahead(p, 1) != TOK_QUESTION));
            if ((now(p) == TOK_IDENT && !other) || now(p) == TOK_INT_LIT) { named(n, word(p)); ++p->i; }
            else if (now(p) == TOK_FLOAT_LIT) {  /* `t.0.1` */
                const Word w = *word(p); uint32_t dot = w.start; while (dot < w.end && p->s[dot] != '.') ++dot;
                n->name = w.start; n->name_end = dot; ++p->i; done(p, n); n->end = dot;
                if (dot + 1 < w.end) { left = n; n = around(p, N_GET, left); n->name = dot + 1; n->name_end = w.end; }
            } else { n->name = n->name_end = before(p); left = done(p, n); continue; }
            if (now(p) == TOK_COLONCOLON && (ahead(p, 1) == TOK_LT || ahead(p, 1) == TOK_SHL)) { ++p->i; type_args(p, n); for (Node *t = n->first; t; t = t->next) if (t != n->on) t->star = true; }
            if (now(p) == TOK_LPAREN) { ++p->i; n->kind = N_METHOD; list(p, n, TOK_RPAREN); }
            left = done(p, n); continue;
        }
        if (k == TOK_LPAREN) { n = around(p, N_CALL, left); ++p->i; list(p, n, TOK_RPAREN); left = done(p, n); continue; }
        if (k == TOK_LBRACKET) { n = around(p, N_INDEX, left); ++p->i; n->value = hold(n, expr(p, 0, true)); eat(p, TOK_RBRACKET); left = done(p, n); continue; }
        if (k == TOK_QUESTION) { n = around(p, N_TRY, left); ++p->i; left = done(p, n); continue; }
        int right, l = binds(k, &right);
        if (l < 0 || l < least) return left;
        ++p->i;
        if (k == TOK_AS) { n = around(p, N_CAST, left); n->type = hold(n, type(p)); }
        else if (l == 5) { n = around(p, N_RANGE, left); n->op = k; k = now(p); if (k != TOK_RPAREN && k != TOK_RBRACKET && k != TOK_COMMA && k != TOK_SEMI && k != TOK_EOF && k != TOK_LBRACE && k != TOK_RBRACE && k != TOK_FATARROW) n->value = hold(n, expr(p, right, literal)); }
        else { n = around(p, l == 3 ? N_ASSIGN : N_BINARY, left); n->op = k; n->value = hold(n, expr(p, right, literal)); }
        left = done(p, n);
    }
}
static Node *expr(P *p, int least, bool literal) {
    if (++p->deep > DEEPEST) { uint32_t at = word(p)->start; skip(p); --p->deep; return done(p, node(p, N_LIT, at)); }
    Node *n = expr_from(p, prefix(p, literal), least, literal);
    --p->deep; return n;
}

/* ---- blocks ---- */
static uint32_t column(const char *s, uint32_t at, bool *first) {
    uint32_t b = at, c = 0; while (b && s[b - 1] != '\n') --b;
    while (s[b + c] == ' ' || s[b + c] == '\t') ++c;
    *first = b + c == at; return c;
}
/* The `}` that ends what the `{` at `i` begins. One that is not typed yet is where an item begins that stands no further right. */
static int block_end(const P *p, int i) {
    bool first; uint32_t in = column(p->s, p->v[i].start, &first); int deep = 0;
    for (int k = i; k < p->n; ++k) {
        TokenKind t = p->v[k].kind;
        if (t == TOK_LBRACE) ++deep; else if (t == TOK_RBRACE) { if (!--deep) return k; }
        else if (k > i && (t == TOK_FN || t == TOK_PUB || t == TOK_STRUCT || t == TOK_ENUM || t == TOK_IMPL || t == TOK_TRAIT || t == TOK_MOD || t == TOK_USE || t == TOK_CONST || t == TOK_STATIC || t == TOK_HASH)) {
            uint32_t c = column(p->s, p->v[k].start, &first); if (first && c <= in) return -k;
        }
    }
    return -p->n;
}
static bool stands_alone(const Node *n) { return n->kind == N_IF || n->kind == N_MATCH || n->kind == N_FOR || n->kind == N_WHILE || n->kind == N_LOOP || (n->kind == N_BLOCK) || (n->kind == N_INVOKE && n->op == TOK_LBRACE); }
static void statements(P *p, Node *n) {
    while (now(p) != TOK_RBRACE && now(p) != TOK_EOF) {
        int was = p->i;
        if (eat(p, TOK_SEMI)) continue;
        if (now(p) == TOK_LET) {
            Node *l = node(p, N_LET, word(p)->start); ++p->i;
            l->on = hold(l, pattern(p));
            if (eat(p, TOK_COLON)) l->type = hold(l, type(p));
            if (eat(p, TOK_EQ)) l->value = hold(l, expr(p, 0, true));
            if (eat(p, TOK_ELSE) && now(p) == TOK_LBRACE) l->body = hold(l, block(p));
            eat(p, TOK_SEMI); hold(n, done(p, l));
        } else if (item(p, n, false)) n->items = true;
        else {
            if (now(p) == TOK_HASH && (ahead(p, 1) == TOK_LBRACKET || ahead(p, 1) == TOK_BANG)) { ++p->i; eat(p, TOK_BANG); skip(p); continue; }
            Node *e = prefix(p, true);
            if (!stands_alone(e) || now(p) == TOK_DOT || now(p) == TOK_QUESTION) e = expr_from(p, e, 0, true);
            hold(n, e);
            e->inner_star = now(p) == TOK_SEMI;  /* what it gives is not what the block gives */
            eat(p, TOK_SEMI);
        }
        if (p->i == was) { if (now(p) == TOK_LBRACE) skip(p); else ++p->i; }
    }
}
static Node *block(P *p) {
    Node *n = node(p, N_BLOCK, word(p)->start);
    if (now(p) != TOK_LBRACE) return n;
    if (++p->deep > DEEPEST) { skip(p); --p->deep; return done(p, n); }
    ++p->i; statements(p, n); eat(p, TOK_RBRACE); --p->deep;
    return done(p, n);
}
static Node *later(P *p) {  /* the body of a function: read when somebody looks into it */
    Node *n = node(p, N_BLOCK, word(p)->start); int end = block_end(p, p->i);
    n->unread = true; p->f->has_unread = true;
    if (end >= 0) { n->end = p->v[end].end; p->i = end + 1; }
    else { end = -end; n->end = end > p->i ? p->v[end - 1].end : n->start; p->i = end; if (end >= p->n) n->end = p->v[p->n].start; else { uint32_t e = p->v[end].start; while (e > n->end && p->s[e - 1] != '\n') --e; n->end = e > n->end ? e : n->end; } }
    return n;
}

/* ---- items ---- */
static void generics(P *p, Node *n) {
    if (!eat(p, TOK_LT)) return;
    while (now(p) != TOK_EOF && !at_angle(p)) {
        int was = p->i;
        if (eat(p, TOK_LABEL)) { if (eat(p, TOK_COLON)) while (eat(p, TOK_LABEL) || eat(p, TOK_PLUS)) {} }
        else {
            Node *g = node(p, N_GENERIC, word(p)->start); bool number = eat(p, TOK_CONST);
            if (now(p) == TOK_IDENT) { named(g, word(p)); ++p->i; if (eat(p, TOK_COLON)) { if (number) g->type = hold(g, type(p)); else bounds(p, g); } if (eat(p, TOK_EQ)) g->value = hold(g, type(p)); hold(n, done(p, g)); }
        }
        if (!eat(p, TOK_COMMA) && !at_angle(p)) { if (p->i == was) break; if (now(p) == TOK_LPAREN || now(p) == TOK_LBRACE) break; }
    }
    angle(p);
}
static void where(P *p, Node *n) {
    if (!eat(p, TOK_WHERE)) return;
    while (now(p) != TOK_LBRACE && now(p) != TOK_SEMI && now(p) != TOK_EOF && !is_word(p, 0, "requires") && !is_word(p, 0, "ensures")) {
        int was = p->i;
        if (eat(p, TOK_LABEL)) { if (eat(p, TOK_COLON)) while (eat(p, TOK_LABEL) || eat(p, TOK_PLUS)) {} }
        else { Node *g = node(p, N_GENERIC, word(p)->start); g->on = hold(g, type(p)); if (eat(p, TOK_COLON)) bounds(p, g); hold(n, done(p, g)); }
        if (!eat(p, TOK_COMMA) || p->i == was) break;
    }
}
static void parameters(P *p, Node *f) {
    if (!eat(p, TOK_LPAREN)) return;
    while (now(p) != TOK_RPAREN && now(p) != TOK_EOF && now(p) != TOK_LBRACE && now(p) != TOK_SEMI) {
        int was = p->i; Node *a = node(p, N_PARAM, word(p)->start);
        while (now(p) == TOK_HASH && ahead(p, 1) == TOK_LBRACKET) { ++p->i; skip(p); }
        if (eat(p, TOK_DOTDOT)) { eat(p, TOK_DOT); a->star = true; hold(f, done(p, a)); continue; }
        int k = 0; if (ahead(p, k) == TOK_AMP) { ++k; if (ahead(p, k) == TOK_LABEL) ++k; } if (ahead(p, k) == TOK_MUT) ++k;
        if (ahead(p, k) == TOK_SELF_LOWER) {
            a->by_ref = eat(p, TOK_AMP); eat(p, TOK_LABEL); a->is_mut = eat(p, TOK_MUT); a->self = true; named(a, word(p)); ++p->i;
            if (eat(p, TOK_COLON)) a->type = hold(a, type(p));
        } else {
            a->on = hold(a, one_pattern(p)); if (a->on->kind == N_NAME) { a->name = a->on->name; a->name_end = a->on->name_end; }
            if (eat(p, TOK_COLON)) a->type = hold(a, type(p));
        }
        if (p->i > was) hold(f, done(p, a));
        if (!eat(p, TOK_COMMA) && now(p) != TOK_RPAREN) { if (p->i == was) skip(p); }
    }
    eat(p, TOK_RPAREN);
}
static void fields(P *p, Node *n, bool tuple) {
    TokenKind close = tuple ? TOK_RPAREN : TOK_RBRACE; ++p->i;
    while (now(p) != close && now(p) != TOK_EOF) {
        int was = p->i; const Word *first = word(p);
        while (now(p) == TOK_HASH && ahead(p, 1) == TOK_LBRACKET) { ++p->i; skip(p); }
        Node *d = node(p, N_FIELD, word(p)->start); d->doc = first->doc; d->doc_end = first->doc_end;
        if (eat(p, TOK_PUB)) { d->pub = true; if (now(p) == TOK_LPAREN && ahead(p, 2) == TOK_RPAREN) skip(p); }
        if (is_word(p, 0, "ghost") && ahead(p, 1) != TOK_COLON) ++p->i;
        if (tuple) { d->star = true; d->type = hold(d, type(p)); hold(n, done(p, d)); }
        else if (now(p) == TOK_IDENT) { named(d, word(p)); ++p->i; if (eat(p, TOK_COLON)) d->type = hold(d, type(p)); else if (now(p) == TOK_LBRACE) skip(p); hold(n, done(p, d)); }
        if (!eat(p, TOK_COMMA) && now(p) != close) { if (now(p) == TOK_FN || now(p) == TOK_STRUCT || now(p) == TOK_IMPL || now(p) == TOK_ENUM) return; if (p->i == was) skip(p); }
    }
    eat(p, close);
}
static void use_tree(P *p, Node *in, Node **prefix_, int count) {  /* one N_USE for each name; the segments before a `{` are in each of them */
    Node *segs[64]; int n = count < 60 ? count : 60; memcpy(segs, prefix_, sizeof(*segs) * (size_t)n);
    uint32_t at = word(p)->start; bool star = false, open = false; const Word *as = NULL;
    if (++p->deep > DEEPEST) { skip(p); --p->deep; return; }
    eat(p, TOK_COLONCOLON);
    for (;;) {
        if (eat(p, TOK_STAR)) { star = true; break; }
        if (eat(p, TOK_LBRACE)) {
            while (now(p) != TOK_RBRACE && now(p) != TOK_EOF && now(p) != TOK_SEMI) { int was = p->i; use_tree(p, in, segs, n); if (!eat(p, TOK_COMMA) && p->i == was) break; }
            eat(p, TOK_RBRACE); --p->deep; return;
        }
        if (!nameable(now(p))) { open = true; break; }
        if (n < 60) { Node *s = node(p, N_SEG, word(p)->start); named(s, word(p)); s->end = s->name_end; segs[n++] = s; }
        ++p->i;
        if (!eat(p, TOK_COLONCOLON)) { if (eat(p, TOK_AS) && now(p) == TOK_IDENT) { as = word(p); ++p->i; } break; }
    }
    --p->deep;
    if (!n) return;
    Node *u = node(p, N_USE, at), *of = node(p, N_PATH, segs[0]->start); u->star = star;
    for (int i = 0; i < n; ++i) { Node *s = node(p, N_SEG, segs[i]->start); *s = *segs[i]; hold(of, s); }
    if (open) { Node *s = node(p, N_SEG, before(p)); s->name = s->name_end = before(p); hold(of, s); }
    of->end = segs[n - 1]->end; if (open || star) of->end = before(p);
    u->on = hold(u, of);
    if (!star && !open) {
        const Node *last = of->last; bool me = node_is(p->s, last, "self") && n > 1; if (me) last = segs[n - 2];
        u->name = as ? as->start : last->name; u->name_end = as ? as->end : last->name_end; u->by_ref = as != NULL; u->self = me;
    }
    hold(in, done(p, u));
    if (u->start > of->start && count) u->start = at;
}
static bool item_ahead(const P *p) {
    int k = p->i;
    while (k + 1 < p->n && p->v[k].kind == TOK_HASH && p->v[k + 1].kind == TOK_LBRACKET) {
        int deep = 0; for (++k; k < p->n; ++k) { TokenKind t = p->v[k].kind; if (t == TOK_LBRACKET || t == TOK_LPAREN || t == TOK_LBRACE) ++deep; else if (t == TOK_RBRACKET || t == TOK_RPAREN || t == TOK_RBRACE) if (!--deep) break; }
        ++k;
    }
    P q = *p; q.i = k;
    switch (now(&q)) {
    case TOK_PUB: case TOK_STRUCT: case TOK_ENUM: case TOK_IMPL: case TOK_TRAIT: case TOK_MOD: case TOK_USE: case TOK_STATIC: case TOK_FN: return true;
    case TOK_TYPE: return ahead(&q, 1) == TOK_IDENT;
    case TOK_CONST: return ahead(&q, 1) == TOK_IDENT || ahead(&q, 1) == TOK_FN || ahead(&q, 1) == TOK_UNSAFE || ahead(&q, 1) == TOK_EXTERN;
    case TOK_EXTERN: return true;
    case TOK_UNSAFE: return ahead(&q, 1) == TOK_FN || ahead(&q, 1) == TOK_EXTERN || ahead(&q, 1) == TOK_IMPL || ahead(&q, 1) == TOK_TRAIT;
    case TOK_IDENT: return (is_word(&q, 0, "async") && ahead(&q, 1) == TOK_FN) || (is_word(&q, 0, "macro_rules") && ahead(&q, 1) == TOK_BANG);
    default: return false;
    }
}
static void members(P *p, Node *n, bool foreign) {
    if (!eat(p, TOK_LBRACE)) return;
    while (now(p) != TOK_RBRACE && now(p) != TOK_EOF) {
        int was = p->i;
        if (now(p) == TOK_HASH && ahead(p, 1) == TOK_BANG) { p->i += 2; skip(p); continue; }
        if (!item(p, n, foreign) && p->i == was) skip(p);
    }
    eat(p, TOK_RBRACE);
}
static bool item(P *p, Node *in, bool foreign) {
    if (!item_ahead(p) || ++p->deep > DEEPEST) { if (p->deep > DEEPEST) --p->deep; return false; }
    Node *n = node(p, N_FN, word(p)->start); n->doc = word(p)->doc; n->doc_end = word(p)->doc_end;
    while (now(p) == TOK_HASH) {
        int from = p->i + 2; bool pre = is_word(p, 2, "requires"), post = is_word(p, 2, "ensures");
        if (is_word(p, 2, "test") || is_word(p, 2, "tokio")) n->is_test = true;
        if ((pre || post) && ahead(p, 3) == TOK_LPAREN) { Node *c = node(p, N_CLAUSE, p->v[from].start); named(c, &p->v[from]); p->i += 4; c->body = hold(c, expr(p, 0, true)); eat(p, TOK_COMMA); eat(p, TOK_RPAREN); hold(n, done(p, c)); eat(p, TOK_RBRACKET); }
        else { ++p->i; skip(p); }
        if (word(p)->doc != word(p)->doc_end && n->doc == n->doc_end) { n->doc = word(p)->doc; n->doc_end = word(p)->doc_end; }
    }
    if (eat(p, TOK_PUB)) { n->pub = true; if (now(p) == TOK_LPAREN && ahead(p, 1) != TOK_RPAREN) skip(p); }
    for (;;) {
        if (is_word(p, 0, "async") && ahead(p, 1) == TOK_FN) { n->is_async = true; ++p->i; }
        else if (now(p) == TOK_UNSAFE) { n->is_unsafe = true; ++p->i; }
        else if (now(p) == TOK_CONST && (ahead(p, 1) == TOK_FN || ahead(p, 1) == TOK_UNSAFE || ahead(p, 1) == TOK_EXTERN)) ++p->i;
        else if (now(p) == TOK_EXTERN && (ahead(p, 1) == TOK_FN || (ahead(p, 1) == TOK_STR_LIT && ahead(p, 2) == TOK_FN))) { p->i += ahead(p, 1) == TOK_FN ? 1 : 2; }
        else break;
    }
    TokenKind k = now(p); hold(in, n);
    if (is_word(p, 0, "macro_rules")) { n->kind = N_MACRO; p->i += 2; if (now(p) == TOK_IDENT) { named(n, word(p)); ++p->i; } n->on = node(p, N_LIT, word(p)->start); skip(p); done(p, n->on); eat(p, TOK_SEMI); done(p, n); --p->deep; return true; }
    if (k == TOK_EOF || (k != TOK_FN && k != TOK_STRUCT && k != TOK_ENUM && k != TOK_IMPL && k != TOK_TRAIT && k != TOK_CONST && k != TOK_STATIC && k != TOK_TYPE && k != TOK_MOD && k != TOK_USE && k != TOK_EXTERN)) { n->kind = N_LIT; done(p, n); --p->deep; return true; }  /* `pub` and nothing yet */
    ++p->i;
    if (k != TOK_IMPL && k != TOK_USE && k != TOK_EXTERN) {
        if (k == TOK_STATIC) n->is_mut = eat(p, TOK_MUT);
        if (now(p) == TOK_IDENT) { named(n, word(p)); ++p->i; } else n->name = n->name_end = before(p);
    }
    switch (k) {
    case TOK_FN:
        generics(p, n); parameters(p, n); if (eat(p, TOK_ARROW)) n->type = hold(n, type(p));
        where(p, n); clauses(p, n);
        if (now(p) == TOK_LBRACE) n->body = hold(n, later(p)); else eat(p, TOK_SEMI);
        break;
    case TOK_STRUCT: n->kind = N_STRUCT; generics(p, n); where(p, n); if (now(p) == TOK_LBRACE) fields(p, n, false); else if (now(p) == TOK_LPAREN) { n->star = true; fields(p, n, true); where(p, n); eat(p, TOK_SEMI); } else eat(p, TOK_SEMI); break;
    case TOK_ENUM:
        n->kind = N_ENUM; generics(p, n); where(p, n);
        if (eat(p, TOK_LBRACE)) {
            while (now(p) != TOK_RBRACE && now(p) != TOK_EOF) {
                int was = p->i; const Word *first = word(p);
                while (now(p) == TOK_HASH && ahead(p, 1) == TOK_LBRACKET) { ++p->i; skip(p); }
                if (now(p) == TOK_IDENT) {
                    Node *v = node(p, N_VARIANT, word(p)->start); v->doc = first->doc; v->doc_end = first->doc_end; named(v, word(p)); ++p->i;
                    if (now(p) == TOK_LPAREN) { v->star = true; fields(p, v, true); } else if (now(p) == TOK_LBRACE) { v->inner_star = true; fields(p, v, false); }
                    if (eat(p, TOK_EQ)) v->value = hold(v, expr(p, 0, true));
                    hold(n, done(p, v));
                }
                if (!eat(p, TOK_COMMA) && now(p) != TOK_RBRACE) { if (now(p) == TOK_FN || now(p) == TOK_IMPL || now(p) == TOK_STRUCT) break; if (p->i == was) skip(p); }
            }
            eat(p, TOK_RBRACE);
        }
        break;
    case TOK_IMPL:
        n->kind = N_IMPL; generics(p, n); eat(p, TOK_BANG); n->type = type(p);
        if (eat(p, TOK_FOR)) { n->on = hold(n, n->type); n->type = type(p); }
        hold(n, n->type); if (eat(p, TOK_AS) && now(p) == TOK_IDENT) { named(n, word(p)); ++p->i; }
        where(p, n); members(p, n, false); break;
    case TOK_TRAIT: n->kind = N_TRAIT; generics(p, n); if (eat(p, TOK_COLON)) { Node *g = node(p, N_GENERIC, word(p)->start); bounds(p, g); hold(n, done(p, g)); } where(p, n); members(p, n, false); break;
    case TOK_CONST: case TOK_STATIC: n->kind = k == TOK_CONST ? N_CONST : N_STATIC; if (eat(p, TOK_COLON)) n->type = hold(n, type(p)); if (eat(p, TOK_EQ)) n->value = hold(n, expr(p, 0, true)); eat(p, TOK_SEMI); break;
    case TOK_TYPE: n->kind = N_ALIAS; generics(p, n); if (eat(p, TOK_COLON)) bounds(p, n); if (eat(p, TOK_EQ)) n->type = hold(n, type(p)); eat(p, TOK_SEMI); break;
    case TOK_MOD: n->kind = N_MOD; if (now(p) == TOK_LBRACE) { n->star = true; members(p, n, false); } else eat(p, TOK_SEMI); break;
    case TOK_USE: n->kind = N_USE; n->inner_star = true; use_tree(p, n, NULL, 0); eat(p, TOK_SEMI); break;
    default: n->kind = N_EXTERN; eat(p, TOK_STR_LIT); if (now(p) == TOK_IDENT) { ++p->i; eat(p, TOK_SEMI); } else members(p, n, true); break;
    }
    done(p, n); (void)foreign; --p->deep; return true;
}

/* ---- files ---- */
/* The tokens without the comments; each knows the one that is said right before it. */
static Word *take_words(LspFile *f, uint32_t from, uint32_t to, int *count) {
    Toks t = {0}; lsp_scan(f->text, from, to, true, &t);
    Word *v = malloc(sizeof(Word) * (size_t)(t.n + 1)); int n = 0; if (!v) abort();
    uint32_t doc = 0, doc_end = 0; bool real = false;
    for (int i = 0; i < t.n; ++i) {
        int k = (int)t.v[i].kind;
        if (k == TOK_DOC || k == TOK_COMMENT) {
            uint32_t gap = i ? t.v[i - 1].end : from; int lines = 0; for (uint32_t c = gap; c < t.v[i].start; ++c) lines += f->text[c] == '\n';
            bool own = !i || lines > 0 || !gap;  /* one behind something on its line is about that */
            if (!own) { doc = doc_end = 0; continue; }
            if (doc == doc_end || lines > 1 || (k == TOK_DOC && !real)) { doc = t.v[i].start; real = k == TOK_DOC; }
            if (k == TOK_DOC || !real) doc_end = t.v[i].end;
            continue;
        }
        if (k == TOK_INNER_DOC) { doc = doc_end = 0; continue; }
        int lines = 0; if (doc != doc_end) for (uint32_t c = doc_end; c < t.v[i].start; ++c) lines += f->text[c] == '\n';
        if (lines > 1) doc = doc_end = 0;
        v[n++] = (Word){t.v[i].start, t.v[i].end, doc, doc_end, (TokenKind)k}; doc = doc_end = 0; real = false;
    }
    free(t.v);
    v[n] = (Word){.start = to, .end = to, .kind = TOK_EOF};
    *count = n; return v;
}
void lsp_read_file(LspFile *f) {
    arena_free(&f->mem); arena_init(&f->mem); f->has_unread = false; ++f->serial;
    int lines = 1; for (uint32_t i = 0; i < f->len; ++i) lines += f->text[i] == '\n';
    f->lines = realloc(f->lines, sizeof(uint32_t) * (size_t)lines); if (!f->lines) abort();
    f->line_count = 0; f->lines[f->line_count++] = 0;
    for (uint32_t i = 0; i < f->len; ++i) if (f->text[i] == '\n') f->lines[f->line_count++] = i + 1;
    P p = {.f = f, .s = f->text}; p.v = take_words(f, 0, f->len, &p.n); Word *all = p.v;
    f->root = node(&p, N_FILE, 0);
    while (now(&p) != TOK_EOF) {
        int was = p.i;
        if (now(&p) == TOK_HASH && ahead(&p, 1) == TOK_BANG) { p.i += 2; skip(&p); continue; }
        if (!item(&p, f->root, false)) {
            if (now(&p) == TOK_IDENT && ahead(&p, 1) == TOK_BANG) { hold(f->root, prefix(&p, true)); eat(&p, TOK_SEMI); }  /* a macro that makes items */
            else ++p.i;
        }
        if (p.i == was) ++p.i;
    }
    f->root->end = f->len; free(all);
}
void lsp_read_body(LspFile *f, Node *b) {
    if (!b->unread) return;
    b->unread = false;
    P p = {.f = f, .s = f->text}; p.v = take_words(f, b->start, b->end, &p.n); Word *all = p.v;
    if (eat(&p, TOK_LBRACE)) while (now(&p) != TOK_EOF) { statements(&p, b); if (now(&p) == TOK_RBRACE) ++p.i; }
    free(all);
}
Node *lsp_at(LspFile *f, uint32_t at) {
    Node *n = f->root;
    for (;;) {
        if (n->unread) lsp_read_body(f, n);
        Node *in = NULL;
        /* A name in a text stands before the text. */
        for (Node *k = n->first; k; k = k->next) { if (k->start <= at && at < k->end) { if (!(k->kind == N_LIT && in && at < in->end)) in = k; } else if (k->end == at && !in && k->end >= k->start) in = k; }
        if (!in) return n;
        n = in;
    }
}
