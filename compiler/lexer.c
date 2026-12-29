#include "slice.h"
#include <inttypes.h>
#include <limits.h>
#include <errno.h>
#include <math.h>

/* Keep spelling in one table for diagnostics and maximal-munch scanning. */
static const char *const names[] = {
    "end of file", "identifier", "integer", "float", "string", "label", "character",
    "fn", "let", "mut", "pub", "struct", "enum", "impl", "trait",
    "type", "const", "static", "mod", "use", "as", "in", "for",
    "while", "loop", "if", "else", "match", "return", "break", "continue",
    "true", "false", "self", "Self", "unsafe", "extern", "where", "ref",
    "requires", "ensures", "invariant", "ghost", "old", "new",
    "(", ")", "{", "}", "[", "]", ",", ";", ":", "::", ".", "..", "..=",
    "->", "=>", "#", "?", "@", "$", "!", "+", "-", "*", "/", "%",
    "&", "|", "^", "~", "&&", "||", "=", "==", "!=", "<", "<=", ">", ">=",
    "<<", ">>", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>="
};
_Static_assert(sizeof(names)/sizeof(*names) == TOK_SHREQ + 1, "incomplete token table");

const char *token_kind_name(TokenKind k) {
    return (unsigned)k <= TOK_SHREQ ? names[k] : "unknown token";
}

void clack_token_list_free(TokenList *tl) {
    if (!tl) return;
    for (Included *i = tl->included; i; i = i->next) free(i->tokens.items);
    free(tl->items);
    *tl = (TokenList){0};
}

/* Reject Trojan Source bidirectional override/isolate controls and mid-file BOM. */
static void check_disallowed_unicode(const SourceFile *sf, size_t start_pos, DiagList *diags) {
    uint32_t line = 1, col = 1;
    for (size_t i = start_pos; i < sf->len; ) {
        unsigned char c = (unsigned char)sf->data[i];
        if (c < 0x80) {
            if (c == '\n') { ++line; col = 1; } else ++col;
            ++i;
            continue;
        }
        uint32_t cp = 0;
        size_t step = 1;
        if ((c & 0xe0) == 0xc0 && i + 1 < sf->len && ((unsigned char)sf->data[i+1] & 0xc0) == 0x80) {
            cp = ((uint32_t)(c & 0x1f) << 6) | ((unsigned char)sf->data[i+1] & 0x3f);
            step = 2;
        } else if ((c & 0xf0) == 0xe0 && i + 2 < sf->len &&
                   ((unsigned char)sf->data[i+1] & 0xc0) == 0x80 &&
                   ((unsigned char)sf->data[i+2] & 0xc0) == 0x80) {
            cp = ((uint32_t)(c & 0x0f) << 12) | ((uint32_t)((unsigned char)sf->data[i+1] & 0x3f) << 6) |
                 ((unsigned char)sf->data[i+2] & 0x3f);
            step = 3;
        } else if ((c & 0xf8) == 0xf0 && i + 3 < sf->len) {
            cp = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)((unsigned char)sf->data[i+1] & 0x3f) << 12) |
                 ((uint32_t)((unsigned char)sf->data[i+2] & 0x3f) << 6) | ((unsigned char)sf->data[i+3] & 0x3f);
            step = 4;
        }
        bool bad = (cp >= 0x202a && cp <= 0x202e) || (cp >= 0x2066 && cp <= 0x2069) ||
                   cp == 0x200e || cp == 0x200f || cp == 0x061c || cp == 0xfeff;
        if (bad) {
            Span sp = {sf->id, (uint32_t)i, (uint32_t)(i + step), line, col};
            diag_add(diags, DIAG_ERROR, "CL1002", sp,
                     "disallowed bidirectional or invisible Unicode control character",
                     "Use explicit \\u{...} escapes in string literals instead of raw bidi controls.");
            return;
        }
        ++col;
        i += step;
    }
}

typedef struct Lexer {
    Arena *arena;
    const SourceFile *sf;
    TokenList *out;
    DiagList *diags;
    bool rust;
    size_t pos;
    uint32_t line, col;
    Token tok;
    uint32_t bad_line;       /* the last one with an error: what else is wrong there mostly comes of the first */
    uint32_t raw_line;       /* where a raw string ended, and more of its text seems to follow */
    uint8_t raw_marks;
} Lexer;

static unsigned char peek(Lexer *l, size_t ahead) {
    return ahead < l->sf->len - l->pos ? (unsigned char)l->sf->data[l->pos + ahead] : 0;
}

static unsigned char next(Lexer *l) {
    if (l->pos == l->sf->len) return 0;
    unsigned char c = (unsigned char)l->sf->data[l->pos++];
    if (c == '\n') { ++l->line; l->col = 1; }
    else if ((c & 0xc0) != 0x80) ++l->col;
    return c;
}

/* `r#"<a href="#x">"#` ends at the first `"#`. */
const char *clack_raw_note(int marks, uint32_t line) {
    static char note[200];
    char have[16] = {0}, more[16] = {0};
    if (marks > 12) marks = 12;
    memset(have, '#', (size_t)marks); memset(more, '#', (size_t)marks + 1);
    snprintf(note, sizeof(note), "The raw string before this, in line %" PRIu32 ", ended at its first `\"%s`. For a text with `\"%s` in it, write `r%s\"..\"%s`.", line, have, have, more, more);
    return note;
}
static void error_note(Lexer *l, const char *msg, const char *note) {
    Span sp = l->tok.span;
    if (l->bad_line == sp.line) return;
    l->bad_line = sp.line;
    sp.end = (uint32_t)l->pos;
    if (!note && l->raw_marks) {
        note = clack_raw_note(l->raw_marks, l->raw_line);
        if (!strcmp(msg, "unexpected character")) msg = "unexpected character (raw string may have ended early)";
        else if (!strcmp(msg, "unterminated string")) msg = "unterminated string (raw string may have ended early)";
    }
    diag_add(l->diags, DIAG_ERROR, "CL1001", sp, msg, note);
}
static void error(Lexer *l, const char *msg) { error_note(l, msg, NULL); }

static void emit(Lexer *l, TokenKind kind) {
    TokenList *out = l->out;
    if (out->count == out->cap) {
        if (out->cap > INT_MAX / 2) abort();
        out->cap = out->cap ? out->cap * 2 : 128;
        if ((size_t)out->cap > SIZE_MAX / sizeof(Token)) abort();
        out->items = realloc(out->items, (size_t)out->cap * sizeof(Token));
        if (!out->items) abort();
    }
    Token *t = &l->tok;
    t->kind = kind;
    t->span.end = (uint32_t)l->pos;
    t->end_line = l->line;
    if (!t->text) {
        t->len = l->pos - t->span.start;
        t->text = l->sf->data ? l->sf->data + t->span.start : "";
    }
    out->items[out->count++] = *t;
    /* Inline dialect selection takes effect before lexing subsequent items.
     * Match tokens, not a substring in comments or strings. */
    if (!l->rust && kind == TOK_RBRACKET && out->count >= 8) {
        const Token *a = out->items + out->count - 8;
        if (a[0].kind == TOK_HASH && a[1].kind == TOK_BANG && a[2].kind == TOK_LBRACKET &&
            a[3].kind == TOK_IDENT && a[3].len == 7 && !memcmp(a[3].text, "dialect", 7) &&
            a[4].kind == TOK_LPAREN && a[5].len == 4 &&
            (!memcmp(a[5].text, "Rust", 4) || !memcmp(a[5].text, "rust", 4)) &&
            a[6].kind == TOK_RPAREN) l->rust = true;
    }
}

static bool space(unsigned char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
static bool digit(unsigned char c) { return c >= '0' && c <= '9'; }
static bool ident_start(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 128;
}
static bool ident_char(unsigned char c) { return ident_start(c) || digit(c); }
static unsigned digit_value(unsigned char c) {
    if (digit(c)) return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 16;
}

static void identifier(Lexer *l) {
    while (ident_char(peek(l, 0))) next(l);
    size_t start = l->tok.span.start, n = l->pos - start;
    const char *s = l->sf->data + start;
    for (int k = TOK_FN; k <= (l->rust ? TOK_REF : TOK_NEW_KW); ++k) {
        if (*names[k] == *s && strlen(names[k]) == n && !memcmp(s, names[k], n)) {
            emit(l, (TokenKind)k);
            return;
        }
    }
    emit(l, TOK_IDENT);
}

/* `'name` with no closing quote after it is a label or a lifetime; `'a'` is a character. */
static bool label(Lexer *l) {
    if (!ident_start(peek(l, 1))) return false;
    size_t n = 2;
    while (ident_char(peek(l, n))) ++n;
    if (peek(l, n) == '\'') return false;
    while (n--) next(l);
    emit(l, TOK_LABEL);
    return true;
}

static bool suffix(const char *s, size_t len, const char *name) {
    return strlen(name) == len && !memcmp(s, name, len);
}

static void number(Lexer *l) {
    unsigned base = 10;
    if (peek(l, 0) == '0') {
        switch (peek(l, 1)) {
        case 'x': case 'X': base = 16; break;
        case 'o': case 'O': base = 8; break;
        case 'b': case 'B': base = 2; break;
        }
        if (base != 10) { next(l); next(l); }
    }
    uint64_t value = 0;
    bool digits = false, overflow = false, floating = false;
    while (peek(l, 0) == '_' || digit_value(peek(l, 0)) < base) {
        unsigned char c = next(l);
        if (c == '_') continue;
        digits = true;
        unsigned d = digit_value(c);
        if (value > (UINT64_MAX - d) / base) overflow = true;
        value = value * base + d;
    }
    if (!digits) error(l, "expected digits after integer base prefix");
    /* Don't swallow ranges, member access, or tuple indices. */
    bool index = l->out->count && l->out->items[l->out->count - 1].kind == TOK_DOT;
    if (!index && base == 10 && peek(l, 0) == '.' && peek(l, 1) != '.' && !ident_start(peek(l, 1))) {
        floating = true;
        next(l);
        while (digit(peek(l, 0)) || peek(l, 0) == '_') next(l);
    }
    if (base == 10 && (peek(l, 0) == 'e' || peek(l, 0) == 'E')) {
        floating = true;
        next(l);
        if (peek(l, 0) == '+' || peek(l, 0) == '-') next(l);
        bool exponent = false;
        while (digit(peek(l, 0)) || peek(l, 0) == '_') {
            if (digit(next(l))) exponent = true;
        }
        if (!exponent) error(l, "expected exponent digits");
    }
    size_t end = l->pos;
    while (ident_char(peek(l, 0))) next(l);
    bool is_f32_lit = false;
    if (l->pos != end) {
        const char *s = l->sf->data + end;
        size_t n = l->pos - end;
        if (base == 10 && (suffix(s, n, "f32") || suffix(s, n, "f64"))) {
            floating = true;
            is_f32_lit = suffix(s, n, "f32");
            l->tok.num_suffix = is_f32_lit ? "f32" : "f64";
        } else if (floating || (*s != 'i' && *s != 'u') ||
                 !(suffix(s+1,n-1,"8") || suffix(s+1,n-1,"16") || suffix(s+1,n-1,"32") ||
                   suffix(s+1,n-1,"64") || suffix(s+1,n-1,"128") || suffix(s+1,n-1,"size")))
            error(l, "invalid digit or numeric suffix");
        else l->tok.num_suffix = arena_strndup(l->arena, s, n);
    }
    if (floating) {
        StrBuf clean = {0};
        bool nonzero_sig = false;
        bool in_exp = false;
        for (size_t i = l->tok.span.start; i < end; ++i) {
            char ch = l->sf->data[i];
            if (ch == '_') continue;
            if (ch == 'e' || ch == 'E') in_exp = true;
            if (!in_exp && ch >= '1' && ch <= '9') nonzero_sig = true;
            sb_push_char(&clean, ch);
        }
        errno = 0;
        if (is_f32_lit) {
            float fv = strtof(clean.data, NULL);
            if (isinf(fv) || (errno == ERANGE && fv == 0.0f && nonzero_sig))
                error(l, "floating-point literal out of f32 range");
            l->tok.float_val = (double)fv;
        } else {
            double dv = strtod(clean.data, NULL);
            if (isinf(dv) || (errno == ERANGE && dv == 0.0 && nonzero_sig))
                error(l, "floating-point literal out of f64 range");
            l->tok.float_val = dv;
        }
        sb_free(&clean);
        emit(l, TOK_FLOAT_LIT);
    } else {
        if (overflow) error(l, "integer literal exceeds 64 bits");
        l->tok.int_val = (int64_t)value;
        emit(l, TOK_INT_LIT);
    }
}

static void utf8(StrBuf *sb, uint32_t cp) {
    if (cp <= 0x7f) { sb_push_char(sb, (char)cp); return; }
    if (cp <= 0x7ff) sb_push_char(sb, (char)(0xc0 | (cp >> 6)));
    else {
        if (cp <= 0xffff) sb_push_char(sb, (char)(0xe0 | (cp >> 12)));
        else {
            sb_push_char(sb, (char)(0xf0 | (cp >> 18)));
            sb_push_char(sb, (char)(0x80 | ((cp >> 12) & 63)));
        }
        sb_push_char(sb, (char)(0x80 | ((cp >> 6) & 63)));
    }
    sb_push_char(sb, (char)(0x80 | (cp & 63)));
}

static bool scalar(uint32_t cp) { return cp <= 0x10ffff && !(cp >= 0xd800 && cp <= 0xdfff); }

static uint32_t escape(Lexer *l) {
    unsigned char c = next(l);
    switch (c) {
    case '\\': case '\'': case '"': return c;
    case 'n': return '\n'; case 't': return '\t'; case 'r': return '\r';
    case '0': return 0; case 'b': return '\b'; case 'f': return '\f';
    case 'x': {
        unsigned a = digit_value(peek(l, 0)), b = digit_value(peek(l, 1));
        if (a >= 16 || b >= 16) { error(l, "expected two hexadecimal escape digits"); return 0; }
        next(l); next(l);
        return 16*a + b;
    }
    case 'u': {
        if (peek(l, 0) != '{') { error(l, "expected `{` in Unicode escape"); return 0; }
        next(l);
        uint32_t cp = 0;
        unsigned count = 0;
        while (peek(l, 0) == '_' || digit_value(peek(l, 0)) < 16) {
            unsigned char d = next(l);
            if (d == '_') continue;
            cp = cp * 16 + digit_value(d);
            ++count;
        }
        if (!count || count > 6 || !scalar(cp) || peek(l, 0) != '}') {
            error(l, "invalid Unicode escape"); return 0;
        }
        next(l);
        return cp;
    }
    default: error(l, "unknown escape sequence"); return c;
    }
}

static void quoted(Lexer *l) {
    unsigned char quote = next(l);
    bool byte = l->sf->data[l->tok.span.start] == 'b', c_string = l->sf->data[l->tok.span.start] == 'c';
    StrBuf value = {0};
    size_t count = 0;
    while (l->pos < l->sf->len && peek(l, 0) != quote) {
        if (quote == '\'' && peek(l, 0) == '\n') break;
        unsigned char c = next(l);
        uint32_t cp = c;
        if (c == '\\') {
            if (peek(l, 0) == '\n' || (peek(l, 0) == '\r' && peek(l, 1) == '\n')) {
                while (space(peek(l, 0))) next(l);
                continue;
            }
            cp = escape(l);
            if (byte && quote == '"') { sb_push_char(&value, (char)cp); if (cp > 255) error(l, "a byte string has ASCII characters and escapes up to \\xff"); ++count; continue; }
        } else if (c >= 128) {
            unsigned more = c < 0xc2 || c > 0xf4 ? 0 : c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
            cp = c & (0x7f >> (more + 1));
            unsigned j = 0;
            for (; j < more && (peek(l, 0) & 0xc0) == 0x80; ++j) cp = cp * 64 + (next(l) & 63);
            if (!more || j != more || !scalar(cp) || (more == 2 && cp < 0x800) || (more == 3 && cp < 0x10000)) {
                error(l, "invalid UTF-8 literal"); cp = 0xfffd;
            }
        }
        if (quote == '\'') l->tok.int_val = cp;
        else if (byte && cp > 127) error(l, "a byte string has ASCII characters and escapes up to \\xff");
        utf8(&value, cp);
        ++count;
    }
    if (peek(l, 0) != quote) error(l, quote == '\'' ? "unterminated character literal" : "unterminated string");
    else next(l);
    if (quote == '\'' && count != 1) error(l, "character literal must contain one character");
    l->tok.text = arena_strndup(l->arena, value.data, value.len);
    l->tok.len = value.len;
    sb_free(&value);
    if (byte && quote == '"') l->tok.num_suffix = "b";
    if (c_string) l->tok.num_suffix = "c";
    if (quote == '\'' && byte) {
        if (l->tok.int_val > (l->sf->data[l->tok.span.start + 2] == '\\' ? 255 : 127)) error(l, "a byte literal has one ASCII character, or an escape up to \\xff");
        l->tok.num_suffix = "u8";
        emit(l, TOK_INT_LIT);
        return;
    }
    emit(l, quote == '\'' ? TOK_CHAR_LIT : TOK_STR_LIT);
}

/* Whether the end that a raw string was meant to have still comes: another `"#`, and no raw string that it could be of. Without one, as in
 * `f(r#"a"# 1)`, something else is wrong there. */
static bool reads_on(const Lexer *l, size_t marks) {
    const char *at = l->sf->data + l->pos, *end = l->sf->data + l->sf->len;
    if (end - at > 4096) end = at + 4096;
    for (; at < end; ++at) {
        if (*at != '"') continue;
        if (at[-1] == '#' && at - 1 > l->sf->data + l->pos) { const char *r = at - 1; while (*r == '#') --r; if (*r == 'r') return false; }
        size_t n = 0;
        while (n < marks && at + 1 + n < end && at[1 + n] == '#') ++n;
        if (n == marks) return true;
    }
    return false;
}
static bool raw_string(Lexer *l, size_t lead) {  /* `r".."`, or with lead 1 `br".."` */
    size_t marks = 0;
    while (peek(l, lead + 1 + marks) == '#') ++marks;
    if (peek(l, lead + 1 + marks) != '"') return false;
    for (size_t i = 0; i < lead + marks + 2; ++i) next(l);
    size_t start = l->pos;
    while (l->pos < l->sf->len) {
        if (next(l) != '"') continue;
        size_t n = 0;
        while (n < marks && peek(l, n) == '#') ++n;
        if (n != marks) continue;
        l->tok.len = l->pos - 1 - start;
        l->tok.text = arena_strndup(l->arena, l->sf->data + start, l->tok.len);
        while (n--) next(l);
        if (lead) {
            for (size_t i = 0; i < l->tok.len; ++i) if ((unsigned char)l->tok.text[i] > 127) { error(l, "a byte string has ASCII characters only"); break; }
            l->tok.num_suffix = "b";
        }
        l->tok.raw = !marks || !reads_on(l, marks) ? 0 : marks > 255 ? 255 : (uint8_t)marks;
        if (l->tok.raw && !l->raw_marks) {
            size_t at = 0;
            while (peek(l, at) == ' ' || peek(l, at) == '\t') ++at;
            unsigned char nx = peek(l, at);
            if (ident_char(nx) || nx == '"' || nx == '\'' || nx == '\\' || nx == '#' || nx == '$' || nx == '@' || nx == '`' || nx == '~') { l->raw_line = l->line; l->raw_marks = l->tok.raw; }
        }
        emit(l, TOK_STR_LIT);
        return true;
    }
    error(l, "unterminated raw string");
    return true;
}

static void block_comment(Lexer *l) {
    size_t depth = 1;
    next(l); next(l);
    while (depth && l->pos < l->sf->len) {
        unsigned char c = next(l);
        if (c == '/' && peek(l, 0) == '*') { next(l); ++depth; }
        else if (c == '*' && peek(l, 0) == '/') { next(l); --depth; }
    }
    if (depth) error(l, "unterminated block comment");
}

static void punctuation(Lexer *l) {
    size_t best = 0;
    TokenKind kind = TOK_EOF;
    for (int k = TOK_LPAREN; k <= TOK_SHREQ; ++k) {
        if (*names[k] != peek(l, 0)) continue;
        size_t len = strlen(names[k]);
        if (len > best && len <= l->sf->len - l->pos && !memcmp(names[k], l->sf->data + l->pos, len)) {
            kind = (TokenKind)k;
            best = len;
        }
    }
    if (!best) {
        const char *note = NULL;
        if (next(l) == '\\') {  /* `\x27`, `\"`, `\!`: what a shell would have made something else of */
            unsigned char c = peek(l, 0);
            bool quote = c == 'x' && peek(l, 1) == '2' && (peek(l, 2) == '7' || peek(l, 2) == '2');
            if (quote) { next(l); next(l); next(l); }
            else if (c && strchr("'\"`!$", c)) next(l);
            else c = 0;
            if (c) note = "This is an escape for a shell, and here it is outside of any text. Give the program on stdin, where nothing needs one: `clack -e - <<'CL'`, the program, and a line with `CL`.";
        }
        error_note(l, "unexpected character", note);
        return;
    }
    while (best--) next(l);
    emit(l, kind);
}

static void lex_all(Lexer *l);
/* A part of a file, after what is in `out`: slice.c knows where each item begins. */
bool clack_lex_part(Arena *arena, const SourceFile *sf, bool rust, size_t from, size_t to, uint32_t line, uint32_t col, TokenList *out, DiagList *diags) {
    SourceFile part = *sf; part.len = to; int errors = diags->error_count;
    Lexer l = {.arena = arena, .sf = &part, .out = out, .diags = diags, .rust = rust || sf->is_rust_dialect, .line = line, .col = col, .pos = from};
    lex_all(&l); --out->count;  /* without the end of the file */
    return errors == diags->error_count;
}
bool clack_lex(Arena *arena, const SourceFile *sf, bool rust_dialect, TokenList *out, DiagList *diags) {
    *out = (TokenList){0};
    int errors = diags->error_count;
    Lexer lexer = {.arena=arena, .sf=sf, .out=out, .diags=diags,
                   .rust=rust_dialect || sf->is_rust_dialect, .line=1, .col=1};
    Lexer *l = &lexer;
    const char *ext = sf->path ? strrchr(sf->path, '.') : NULL;
    if (ext && !strcmp(ext, ".rs")) l->rust = true;
    if (sf->len >= UINT32_MAX) {
        diag_add(diags, DIAG_ERROR, "CL1001", (Span){sf->id,0,0,1,1}, "source exceeds 32-bit span limit", NULL);
        return false;
    }
    if (sf->len >= 3 && !memcmp(sf->data, "\xef\xbb\xbf", 3)) l->pos = 3;
    check_disallowed_unicode(sf, l->pos, diags);
    /* Only treat line-1 `#!` as a script shebang when NOT followed by `[` (`#![attr]`). */
    if (l->pos + 1 < sf->len && sf->data[l->pos] == '#' && sf->data[l->pos + 1] == '!' &&
        (l->pos + 2 >= sf->len || sf->data[l->pos + 2] != '[')) {
        while (l->pos < sf->len && peek(l, 0) != '\n') next(l);
    }
    lex_all(l);
    return errors == diags->error_count;
}
static void lex_all(Lexer *l) {
    const SourceFile *sf = l->sf;
    for (;;) {
        while (space(peek(l, 0))) next(l);
        l->tok = (Token){.span = {sf->id, (uint32_t)l->pos, 0, l->line, l->col}};
        if (l->pos == sf->len) {
            /* TokenList has no module metadata; carry the dialect on EOF. */
            l->tok.int_val = l->rust;
            emit(l, TOK_EOF);
            break;
        }
        unsigned char c = peek(l, 0);
        if (c == '/' && peek(l, 1) == '/') {
            while (l->pos < sf->len && peek(l, 0) != '\n') next(l);
        } else if (c == '/' && peek(l, 1) == '*') block_comment(l);
        else if (c == '\'' && label(l)) continue;
        else if (c == 'r' && raw_string(l, 0)) continue;
        else if (c == 'b' && peek(l, 1) == 'r' && raw_string(l, 1)) continue;
        else if (c == 'r' && peek(l, 1) == '#' && ident_start(peek(l, 2))) {  /* `r#type` is the name `type` */
            next(l); next(l);
            while (ident_char(peek(l, 0))) next(l);
            l->tok.len = l->pos - l->tok.span.start - 2;
            l->tok.text = l->sf->data + l->tok.span.start + 2;
            emit(l, TOK_IDENT);
        }
        else if ((c == 'b' && (peek(l, 1) == '\'' || peek(l, 1) == '"')) || (c == 'c' && peek(l, 1) == '"')) { next(l); quoted(l); }  /* b'a' is the number of that letter */
        else if (c == '"' || c == '\'') quoted(l);
        else if (digit(c)) number(l);
        else if (ident_start(c)) identifier(l);
        else punctuation(l);
    }
}

/* `include!("file")`: the path is from the folder of the file that says it. A file that is not there is told of where the macro is read,
 * which `#[cfg]` may leave out. */
static bool include_files(Arena *arena, SourceSet *ss, int in, bool rust, const TokenList *from, int depth, TokenList *all, DiagList *diags) {
    for (int i = 0; depth < 16 && i + 3 < from->count; ++i) {
        const Token *t = &from->items[i];
        if (t->kind != TOK_IDENT || t->len != 7 || memcmp(t->text, "include", 7) || t[1].kind != TOK_BANG || t[3].kind != TOK_STR_LIT || t[2].kind == TOK_IDENT) continue;
        char dir[4096], path[4096], *name = arena_strndup(arena, t[3].text, t[3].len);
        clack_dirname(ss->files[in].path, dir, sizeof(dir));
        clack_path_join_buf(dir, name, path, sizeof(path));
        int id = -1;
        for (int k = 0; k < ss->count && id < 0; ++k) if (!strcmp(ss->files[k].path, path)) id = k;
        if (id < 0 && !ss->files[in].in_memory) id = sourceset_load(ss, path);
        if (id < 0) continue;
        if (id == in || ss->files[id].included) id = sourceset_again(ss, id);
        ss->files[id].included = true; ss->files[id].within.file_id = in; ss->files[id].within.start = t->span.start;
        Included *file = arena_alloc(arena, sizeof(*file));
        *file = (Included){.site = t->span, .file_id = id, .next = all->included};
        SourceFile text = ss->files[id];
        bool read = clack_lex(arena, &text, rust || text.is_rust_dialect, &file->tokens, diags);
        all->included = file;
        if (!read || !include_files(arena, ss, id, rust, &file->tokens, depth + 1, all, diags)) return false;
    }
    return true;
}
bool clack_lex_file(Arena *arena, SourceSet *ss, int file_id, bool rust_dialect, TokenList *out, DiagList *diags) {
    if (clack_slice == SLICE_PART && clack_slice_lex(arena, ss, file_id, rust_dialect, out, diags)) return true;
    SourceFile text = ss->files[file_id];
    if (!clack_lex(arena, &text, rust_dialect, out, diags) || !include_files(arena, ss, file_id, rust_dialect, out, 0, out, diags)) return false;
    clack_slice_file(ss, file_id, out);
    return true;
}
