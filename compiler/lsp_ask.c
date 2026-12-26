/* The answers of the language server. Each is made from the trees, from what a name means (lsp_names.c) and from what the last check said. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#include "lsp.h"
#include <ctype.h>

typedef struct Ask { Arena *a; StrBuf *b; const Js *params; Project *p; LspFile *f; uint32_t at; Names s; int *code; const char **why; } Ask;
static const char *txt(const Node *n) { return n->file->text; }
static size_t nlen(const Node *n) { return n->name_end - n->name; }
static bool named_as(const Node *n, const char *s, size_t len) { return nlen(n) == len && !memcmp(txt(n) + n->name, s, len); }
static bool word_char(char c) { return isalnum((unsigned char)c) || c == '_' || (unsigned char)c >= 128; }
static bool is_item(const Node *n) { return n->kind >= N_FN && n->kind <= N_MACRO; }
static char *say(Ask *q, const char *fmt, const char *x, const char *y) { StrBuf b = {0}; sb_printf(&b, fmt, x, y); char *r = arena_strndup(q->a, b.data ? b.data : "", b.len); sb_free(&b); return r; }
static bool refuse(Ask *q, int code, const char *why) { *q->code = code; *q->why = why; return false; }
static bool nothing_there(Ask *q) { sb_push_str(q->b, "null"); return true; }
static Names *fresh(Ask *q) { q->s.deep = q->s.steps = 0; return &q->s; }
static bool at_place(Ask *q) { q->at = offset_at(q->f, js_int(q->params, "position.line", 0), js_int(q->params, "position.character", 0)); return true; }
static bool owns(const Ask *q, const Node *n) { (void)q; return n && !n->file->library && !n->file->bundled; }

/* ---- a declaration as text ---- */
static uint32_t past_attributes(const Node *n, uint32_t to) {
    Toks t = {0}; lsp_scan(txt(n), n->start, to, false, &t); int i = 0; uint32_t at = n->start;
    while (i + 1 < t.n && t.v[i].kind == TOK_HASH && t.v[i + 1].kind == TOK_LBRACKET) { int deep = 0; for (++i; i < t.n; ++i) { TokenKind k = t.v[i].kind; if (k == TOK_LBRACKET) ++deep; else if (k == TOK_RBRACKET && !--deep) break; } ++i; }
    if (i < t.n) at = t.v[i].start;
    free(t.v); return at;
}
static void squeezed(StrBuf *b, const char *s, size_t n) {  /* one line, without what is between comments' signs */
    size_t was = b->len; bool gap = false;
    for (size_t i = 0; i < n; ++i) {
        if (s[i] == '/' && i + 1 < n && s[i + 1] == '/') { while (i < n && s[i] != '\n') ++i; gap = true; continue; }
        if (isspace((unsigned char)s[i])) { gap = true; continue; }
        if (gap && b->len > was) sb_push_char(b, ' ');
        gap = false; sb_push_char(b, s[i]);
    }
}
/* The name that a program uses for an item of the library that is kept under a longer one: `fs__write` is `write`. */
static const char *own_name(const Node *n, size_t *len) {
    const char *s = txt(n) + n->name; *len = nlen(n);
    if (!n->file->library) return s;
    if (*len > 5 && !memcmp(s + *len - 5, "__std", 5)) { *len -= 5; return s; }
    for (size_t i = 1; i + 2 < *len; ++i) if (s[i] == '_' && s[i + 1] == '_') { *len -= i + 2; return s + i + 2; }
    return s;
}
static uint32_t head_end(const Node *n) {  /* where the promises or the body begin */
    uint32_t end = n->end;
    if (n->kind == N_FN) { for (const Node *k = n->first; k; k = k->next) if ((k->kind == N_CLAUSE && k->start > n->name) || k == n->body) { end = k->start; break; } }
    else if (n->kind == N_TRAIT || n->kind == N_IMPL || n->kind == N_MOD) { const char *s = memchr(txt(n) + n->start, '{', n->end - n->start); if (s) end = (uint32_t)(s - txt(n)); }
    while (end > n->start && (isspace((unsigned char)txt(n)[end - 1]) || txt(n)[end - 1] == ';')) --end;
    return end;
}
static void put_head(StrBuf *b, const Node *n) {
    uint32_t end = head_end(n), from = past_attributes(n, end); size_t len; const char *s = txt(n), *name = own_name(n, &len);
    if (n->file->library && n->kind == N_STRUCT) { const char *in = memchr(s + from, n->star ? '(' : '{', end - from); if (in) end = (uint32_t)(in - s); while (end > from && s[end - 1] == ' ') --end; }
    if ((n->kind == N_STRUCT || n->kind == N_ENUM) && end - from < 1500) { sb_push_len(b, s + from, end - from); return; }
    if (n->kind == N_CONST || n->kind == N_STATIC) if (end - from > 300) end = from + 300;
    if (n->name >= from && n->name_end <= end && nlen(n)) { squeezed(b, s + from, n->name - from); if (n->name > from && isspace((unsigned char)s[n->name - 1])) sb_push_char(b, ' '); sb_push_len(b, name, len); if (n->name_end < end) { if (isspace((unsigned char)s[n->name_end])) sb_push_char(b, ' '); squeezed(b, s + n->name_end, end - n->name_end); } }
    else squeezed(b, s + from, end - from);
}
static void mod_path(StrBuf *b, const Mod *m) { if (!m) return; if (m->up) { mod_path(b, m->up); sb_push_str(b, "::"); sb_push_str(b, m->name); } else sb_push_str(b, m->package ? m->name : "crate"); }
typedef struct PathOf { const Node *def; const char *path; } PathOf;
static void path_is(void *at, const char *path, Node *def) { PathOf *p = at; if (p->def == def && !p->path) p->path = path; }
static void owner_line(Ask *q, StrBuf *b, Node *n) {  /* what it stands in */
    Node *up = n->up;
    if (up && (up->kind == N_IMPL || up->kind == N_TRAIT || up->kind == N_ENUM || up->kind == N_STRUCT)) { if (up->kind == N_IMPL) put_head(b, up); else { sb_push_str(b, up->kind == N_TRAIT ? "trait " : up->kind == N_ENUM ? "enum " : "struct "); size_t len; const char *s = own_name(up, &len); sb_push_len(b, s, len); } return; }
    if (n->file->library) { PathOf p = {n, NULL}; names_library(path_is, &p); if (p.path) { const char *cut = strrchr(p.path, ':'); if (cut && cut > p.path) sb_push_len(b, p.path, (size_t)(cut - 1 - p.path)); } return; }
    Mod *m = world_mod_of(&q->p->w, n); if (m) mod_path(b, m);
}
static void code_block(StrBuf *m, const StrBuf *code) { sb_push_str(m, "```clack\n"); if (code->len) sb_push_len(m, code->data, code->len); sb_push_str(m, "\n```\n"); }

/* ---- what is proved ---- */
static int worse(const char *s) { return !strcmp(s, "proved") ? 0 : !strcmp(s, "checked at run time") ? 1 : 2; }
static const char *const verdict[] = {"proved", "checked at run time", "not proved; checked at run time"};
/* Of all that has to hold from `from` to `to`: the worst that was said, or -1. */
static int worst_of(const LspFile *f, uint32_t from, uint32_t to, const char *kind, const char **reason) {
    int w = -1;
    for (int i = 0; i < f->proof_count; ++i) { const Proof *p = &f->proofs[i]; if (p->start < from || p->end > to || strcmp(p->kind, kind)) continue; int x = worse(p->status); if (x > w) { w = x; if (reason) *reason = p->reason; } }
    return w;
}
static void put_clause(StrBuf *b, const Node *c) {
    StrBuf t = {0}; const Node *in = c->body; const char *s = txt(c);
    sb_push_len(&t, s + c->name, c->name_end - c->name); sb_push_char(&t, ' ');
    uint32_t from = in ? in->start : c->name_end, to = in ? in->end : c->end;
    if (from < to && s[from] == '{') { ++from; if (to > from && s[to - 1] == '}') --to; }
    squeezed(&t, s + from, to - from); sb_push_len(b, t.data, t.len); sb_free(&t);
}
static void put_proofs(Ask *q, StrBuf *m, Node *fn) {
    bool sure = q->p->known && q->p->ok; int seen = 0, count[3] = {0};
    for (Node *k = fn->first; k; k = k->next) {
        if (k->kind != N_CLAUSE) continue;
        if (!seen++) sb_push_str(m, "\n");
        sb_push_str(m, "- `"); put_clause(m, k); sb_push_str(m, "`: ");
        bool before = node_is(txt(k), k, "requires");
        if (before) { sb_push_str(m, "each call has to keep it\n"); continue; }
        if (!owns(q, fn)) { sb_push_str(m, "promised\n"); continue; }
        if (!q->p->known) { sb_push_str(m, "not known yet: the check still runs\n"); continue; }
        if (!q->p->ok) { sb_push_str(m, "not known: the program has errors\n"); continue; }
        const char *why = ""; int w = worst_of(fn->file, k->start, k->end, "ensures", &why);
        if (w < 0) sb_push_str(m, "not proved: nothing uses this function\n"); else { sb_printf(m, "%s", verdict[w]); if (w && *why) sb_printf(m, " (%s)", why); sb_push_char(m, '\n'); }
    }
    if (!sure || !owns(q, fn) || !fn->body) return;
    for (int i = 0; i < fn->file->proof_count; ++i) { const Proof *p = &fn->file->proofs[i]; if (p->start >= fn->body->start && p->end <= fn->body->end) ++count[worse(p->status)]; }
    if (count[0] + count[1] + count[2]) { sb_printf(m, "\nIn its body: %d proved, %d checked at run time", count[0], count[1]); if (count[2]) sb_printf(m, ", %d not proved", count[2]); sb_push_str(m, "\n"); }
}
/* What has to hold right at this expression. */
static bool put_place_proofs(Ask *q, StrBuf *m, const Node *n) {
    if (!q->p->known || !q->p->ok) return false;
    bool any = false;
    for (int i = 0; i < n->file->proof_count; ++i) {
        const Proof *p = &n->file->proofs[i]; if (p->start != n->start || p->end != n->end) continue;
        bool twice = false; for (int k = 0; k < i && !twice; ++k) { const Proof *o = &n->file->proofs[k]; twice = o->start == p->start && o->end == p->end && !strcmp(o->kind, p->kind); }
        if (twice) continue;
        const char *why = ""; int w = worst_of(n->file, p->start, p->end, p->kind, &why);
        sb_printf(m, "\n- %s: %s", p->kind, verdict[w < 0 ? 2 : w]); if (*why) sb_printf(m, " (%s)", why); any = true;
    }
    if (any) sb_push_char(m, '\n');
    return any;
}

/* ---- hover ---- */
static const char *about_type(const char *s) {
    static const char *const all[][2] = {{"i8", "A whole number from -128 to 127."}, {"i16", "A whole number of 16 bits, with a sign."}, {"i32", "A whole number of 32 bits, with a sign."}, {"i64", "A whole number of 64 bits, with a sign."}, {"i128", "A whole number of 128 bits, with a sign."}, {"isize", "A whole number with a sign, as wide as an address."},
        {"u8", "A whole number from 0 to 255: a byte."}, {"u16", "A whole number of 16 bits, never below 0."}, {"u32", "A whole number of 32 bits, never below 0."}, {"u64", "A whole number of 64 bits, never below 0."}, {"u128", "A whole number of 128 bits, never below 0."}, {"usize", "A whole number never below 0, as wide as an address: a length or an index."},
        {"f32", "A decimal number of 32 bits."}, {"f64", "A decimal number of 64 bits."}, {"bool", "`true` or `false`."}, {"char", "A character: a Unicode scalar value."}, {"str", "A text that is lent."}, {"result", "What the function gives back."}, {"macro", "A macro of the language."}, {NULL, NULL}};
    for (int i = 0; all[i][0]; ++i) if (!strcmp(all[i][0], s)) return all[i][1];
    return NULL;
}
static void put_def(Ask *q, StrBuf *m, Node *d) {
    StrBuf code = {0}, owner = {0};
    if (d->kind == N_PARAM && !d->self && d->on && d->on->kind == N_NAME) d = d->on;
    if (d->kind == N_NAME || d->kind == N_PARAM || d->kind == N_GENERIC) {
        Node *in = d->up; bool let = d->kind == N_NAME; while (in && in->kind >= N_NAME && in->kind <= N_PLIT) in = in->up;
        if (d->kind == N_GENERIC) { squeezed(&code, txt(d) + d->start, d->end - d->start); sb_push_str(&owner, "a type parameter"); if (d->type) { owner.len = 0; sb_push_str(&owner, "a constant parameter"); } }
        else {
            if (let && in && (in->kind == N_LET || in->kind == N_FOR || in->kind == N_ARM)) sb_push_str(&code, "let ");
            if (d->is_mut && let) sb_push_str(&code, "mut ");
            sb_push_len(&code, txt(d) + d->name, nlen(d));
            const char *said = let && !d->file->library ? names_said(d->file, d->start, d->end) : NULL;
            if (said) sb_printf(&code, ": %s", names_plain(q->a, said)); else { Type *t = names_type_of_def(fresh(q), d); if (t) { sb_push_str(&code, ": "); names_show(&code, t); } }
        }
        if (owner.len) sb_printf(m, "%s\n", owner.data);
        code_block(m, &code); sb_free(&code); sb_free(&owner); return;
    }
    if (d->kind == N_FIELD || d->kind == N_VARIANT) { owner_line(q, &owner, d->up->kind == N_VARIANT ? d->up : d); squeezed(&code, txt(d) + past_attributes(d, d->end), d->end - past_attributes(d, d->end)); }
    else { owner_line(q, &owner, d); put_head(&code, d); if (d->kind == N_FN) for (Node *k = d->first; k; k = k->next) if (k->kind == N_CLAUSE) { sb_push_str(&code, "\n    "); put_clause(&code, k); } }
    if (owner.len) sb_printf(m, "`%s`\n\n", owner.data);
    code_block(m, &code); sb_free(&code); sb_free(&owner);
    if (d->kind == N_FN) put_proofs(q, m, d);
    size_t was = m->len; sb_push_str(m, "\n"); if (d->doc_end > d->doc && !(d->file->library && d->kind == N_STRUCT && memcmp(txt(d) + d->doc, "///", 3))) library_doc(d, m);  /* there, `//` is about how it is made */
    if (m->len == was + 1) m->len = was;
}
static bool hover(Ask *q) {
    Node *where = NULL; uint32_t from = 0, to = 0; StrBuf m = {0}; Meaning at = names_at(fresh(q), q->f, q->at, &where, &from, &to);
    if (at.def) {
        put_def(q, &m, at.def);
        Node *call = where; if (call && call->kind == N_SEG) call = call->up; if (call && call->kind == N_PATH && call->up && call->up->kind == N_CALL && call->up->on == call) call = call->up;
        if (call && (call->kind == N_CALL || call->kind == N_METHOD)) { size_t was = m.len; sb_push_str(&m, "\nOf this call:\n"); size_t head = m.len; put_place_proofs(q, &m, call); if (m.len == head) m.len = was; }
    } else if (at.mod) { sb_push_str(&m, "```clack\nmod "); mod_path(&m, at.mod); sb_push_str(&m, "\n```\n"); }
    else if (where && where->kind == N_CLAUSE) {
        Node *fn = node_fn(where); const char *why = ""; bool post = node_is(txt(where), where, "ensures"); sb_push_str(&m, "```clack\n"); put_clause(&m, where); sb_push_str(&m, "\n```\n");
        if (!fn || !post) sb_push_str(&m, node_is(txt(where), where, "requires") ? "Each call has to keep it." : "It holds before and after every round of the loop.");
        else if (!q->p->known || !q->p->ok) sb_push_str(&m, q->p->known ? "Not known: the program has errors." : "Not known yet: the check still runs.");
        else { int w = worst_of(where->file, where->start, where->end, "ensures", &why); if (w < 0) sb_push_str(&m, "Not proved: nothing uses this function."); else { sb_printf(&m, "%s", verdict[w]); if (*why) sb_printf(&m, ": %s", why); } }
    } else if (at.builtin && strcmp(at.builtin, "word") && strcmp(at.builtin, "part")) {
        const char *about = about_type(at.builtin); sb_push_str(&m, "```clack\n");
        if (!strncmp(at.builtin, "std", 3)) { const char *own = arena_strndup(q->a, q->f->text + from, to - from); sb_printf(&m, "mod %s", own); } else if (!strcmp(at.builtin, "macro")) sb_printf(&m, "%s!", arena_strndup(q->a, q->f->text + from, to - from)); else sb_push_str(&m, at.builtin);
        sb_push_str(&m, "\n```\n"); if (about) sb_push_str(&m, about);
    }
    if (!m.len) {  /* no name: the expression, and what has to hold for it */
        Node *n = lsp_at(q->f, q->at);
        while (n && n->kind < N_LIT && n->kind != N_PATH) n = n->up;
        for (; n && (n->kind == N_PATH || n->kind == N_LIT || n->kind == N_PAREN || n->kind == N_BINARY || n->kind == N_UNARY || n->kind == N_INDEX || n->kind == N_CALL || n->kind == N_METHOD || n->kind == N_GET || n->kind == N_CAST || n->kind == N_TRY || n->kind == N_ASSIGN || n->kind == N_RANGE || n->kind == N_LIST || n->kind == N_TUPLELIT); n = n->up) {
            StrBuf p = {0}; bool any = put_place_proofs(q, &p, n); const char *t = names_said(q->f, n->start, n->end);
            if (t || any) { if (t) { StrBuf c = {0}; sb_push_str(&c, names_plain(q->a, t)); code_block(&m, &c); sb_free(&c); } if (any) sb_push_len(&m, p.data, p.len); from = n->start; to = n->end; sb_free(&p); break; }
            sb_free(&p);
        }
    }
    if (!m.len) return nothing_there(q);
    sb_push_str(q->b, "{\"contents\":{\"kind\":\"markdown\",\"value\":"); js_put(q->b, m.data, m.len); sb_push_str(q->b, "},\"range\":"); put_range(q->b, q->f, from, to); sb_push_char(q->b, '}');
    sb_free(&m); return true;
}

/* ---- where things are ---- */
static Node *member_of(Node *in, const Node *like) { for (Node *k = in ? in->first : NULL; k; k = k->next) if (k->kind == like->kind && named_as(k, txt(like) + like->name, nlen(like))) return k; return NULL; }
static Node *trait_of(Ask *q, Node *im) { if (!im || im->kind != N_IMPL || !im->on || im->on->kind != N_PATH) return NULL; Meaning m = names_of(fresh(q), im->on, -1); return m.def && m.def->kind == N_TRAIT ? m.def : NULL; }
/* One declaration for all that have to have the same name: a method of an impl is the one of the trait. */
static Node *root_of(Ask *q, Node *d) {
    if (!d) return NULL;
    if (d->kind == N_PARAM && !d->self && d->on && d->on->kind == N_NAME) return d->on;
    if ((d->kind == N_FN || d->kind == N_CONST || d->kind == N_ALIAS) && d->up && d->up->kind == N_IMPL && d->up->on) { Node *t = member_of(trait_of(q, d->up), d); if (t) return t; }
    return d;
}
static void put_mod_location(StrBuf *b, const Mod *m) {
    if (m->node && m->node->kind == N_MOD) { put_location(b, m->node); return; }
    sb_push_str(b, "{\"uri\":"); put_uri(b, file_place(m->file)); sb_push_str(b, ",\"range\":"); put_range(b, m->file, 0, 0); sb_push_char(b, '}');
}
static bool definition(Ask *q, bool declared) {
    Node *where; uint32_t from, to; Meaning m = names_at(fresh(q), q->f, q->at, &where, &from, &to);
    if (m.mod && m.mod->file) { put_mod_location(q->b, m.mod); return true; }
    if (declared) m.def = root_of(q, m.def);
    if (!m.def || (m.def->kind == N_PARAM && m.def->self && m.def == where)) return nothing_there(q);
    put_location(q->b, m.def); return true;
}
static Node *def_of_type(Type *t) {
    for (int i = 0; t && i < 12; ++i) {
        if (t->kind == TK_REF || t->kind == TK_LIST) { t = t->ret; continue; }
        if (t->def && t->def->file->library && t->count == 1 && t->args[0] && (t->args[0]->def || t->args[0]->kind == TK_REF || t->args[0]->count)) { Node *in = def_of_type(t->args[0]); if (in && !in->file->library) return in; }
        return t->def;
    }
    return NULL;
}
static Type *type_at(Ask *q, uint32_t at) {
    Node *where = NULL; uint32_t from, to; Meaning m = names_at(fresh(q), q->f, at, &where, &from, &to); if (!where) return NULL;
    Node *n = where; if (n->kind == N_SEG) n = n->up;
    if (m.def && (m.def->kind == N_STRUCT || m.def->kind == N_ENUM || m.def->kind == N_VARIANT || m.def->kind == N_ALIAS)) return names_type_of_def(fresh(q), m.def);
    if (n->kind == N_PATH || n->kind == N_GET || n->kind == N_METHOD) { Type *t = names_type(fresh(q), n->up && n->up->kind == N_CALL && n->up->on == n ? n->up : n); if (t && t->kind != TK_FN) return t; }
    Type *t = m.def ? names_type_of_def(fresh(q), m.def) : NULL; return t && t->kind == TK_FN ? t->ret : t;
}
static bool type_definition(Ask *q) { Node *d = def_of_type(type_at(q, q->at)); if (!d) return nothing_there(q); put_location(q->b, d); return true; }
typedef void (*EachNode)(void *at, Node *n);
static void every_impl(LspFile *f, Node *in, EachNode each, void *at) {
    if (in->unread) lsp_read_body(f, in);
    for (Node *k = in->first; k; k = k->next) { if (k->kind == N_IMPL) each(at, k); if (k->kind == N_MOD || k->kind == N_FN || k->kind == N_BLOCK || k->kind == N_IMPL) every_impl(f, k, each, at); }
}
typedef struct Impls { Ask *q; Node *of, *member; int n; } Impls;
static void put_impl(void *at, Node *im) {
    Impls *x = at; Node *d = x->of; bool fits_;
    if (d->kind == N_TRAIT) fits_ = trait_of(x->q, im) == d;
    else { Meaning m = im->type && im->type->kind == N_PATH ? names_of(fresh(x->q), im->type, -1) : (Meaning){0}; fits_ = m.def == d; }
    if (!fits_) return;
    Node *show = x->member ? member_of(im, x->member) : im->type; if (!show) return;
    if (x->n++) sb_push_char(x->q->b, ',');
    put_location(x->q->b, show);
}
static bool implementation(Ask *q) {
    Node *where; uint32_t from, to; Meaning m = names_at(fresh(q), q->f, q->at, &where, &from, &to); Node *d = root_of(q, m.def); Impls x = {q, d, NULL, 0};
    if (!d) return nothing_there(q);
    if (d->kind == N_FN || d->kind == N_CONST || d->kind == N_ALIAS) { if (!d->up || d->up->kind != N_TRAIT) { put_location(q->b, d); return true; } x.member = d; x.of = d->up; }
    else if (d->kind == N_NAME || d->kind == N_FIELD || d->kind == N_PARAM) { x.of = def_of_type(names_type_of_def(fresh(q), d)); if (!x.of) return nothing_there(q); }
    sb_push_char(q->b, '[');
    for (int i = 0; i < q->p->w.file_count; ++i) every_impl(q->p->w.files[i], q->p->w.files[i]->root, put_impl, &x);
    if (x.member && x.member->body) { if (x.n) sb_push_char(q->b, ','); put_location(q->b, x.member); }
    sb_push_char(q->b, ']'); return true;
}

/* ---- every place of a name ---- */
typedef struct Ref { LspFile *f; uint32_t from, to; Node *where; bool decl, short_; } Ref;   /* `short_`: `x` in `Point { x }`, a field and a variable in one */
typedef struct Refs { Ref *v; int n, cap; LspFile *doubt; uint32_t doubt_at; const char *doubt_why; } Refs;
static void add_ref(Refs *r, Ref x) {
    if (r->n && r->v[r->n - 1].f == x.f && r->v[r->n - 1].from == x.from) return;
    if (r->n == r->cap) { r->cap = r->cap ? 2 * r->cap : 32; r->v = realloc(r->v, sizeof(Ref) * (size_t)r->cap); if (!r->v) abort(); }
    r->v[r->n++] = x;
}
static Node *short_field(Ask *q, Node *where) {  /* of the `x` in `Point { x }`: the field */
    Node *n = where; if (n->kind == N_SEG && n->up && n->up->star) n = n->up;
    if (n->kind == N_PATH && n->up && n->up->kind == N_INIT && n->up->star) return names_init_field(fresh(q), n->up);
    return n->kind == N_NAME && n->star && n->up && n->up->kind == N_PFIELD ? names_init_field(fresh(q), n->up) : NULL;
}
static bool inside(const Node *n, NodeKind k) { for (; n; n = n->up) if (n->kind == k) return true; return false; }
typedef struct Target { Node *def; Mod *mod; const char *name; size_t len; Node *in; } Target;   /* `in`: the only part of the program that can have it */
static void ref_at(Ask *q, const Target *t, LspFile *f, uint32_t at, bool text, Refs *out) {
    Node *where = NULL; uint32_t from = 0, to = 0; Meaning m = names_at(fresh(q), f, at, &where, &from, &to);
    if (!where || from != at) { if (!text && !out->doubt && inside(lsp_at(f, at), N_MACRO)) { out->doubt = f; out->doubt_at = at; out->doubt_why = "a macro has this name in it"; } return; }
    if (text && !(where->kind == N_SEG && where->up && where->up->op == TOK_STR_LIT)) return;
    Node *field = t->def && t->def->kind == N_FIELD ? short_field(q, where) : NULL;
    if (field == t->def && field) { add_ref(out, (Ref){f, from, to, where, false, true}); return; }
    if (t->mod ? m.mod == t->mod : root_of(q, m.def) == t->def && m.def) { Node *d = m.def; bool local = t->def && t->def->kind == N_NAME; add_ref(out, (Ref){f, from, to, where, d && d->file == f && d->name == from, local && short_field(q, where) != NULL}); }
    else if (m.unsure && !text && !out->doubt) { out->doubt = f; out->doubt_at = at; out->doubt_why = m.why; }
}
static void refs_in(Ask *q, const Target *t, LspFile *f, Refs *out) {
    const char *s = f->text, *end = s + f->len; if (t->in) { end = s + t->in->end; s += t->in->start; }
    bool any = false; for (const char *c = s; !any && c && (c = memchr(c, *t->name, (size_t)(end - c))); ++c) any = (size_t)(end - c) >= t->len && !memcmp(c, t->name, t->len);
    if (!any) return;
    Toks toks = {0}; lsp_scan(f->text, (uint32_t)(s - f->text), (uint32_t)(end - f->text), false, &toks);
    for (int i = 0; i < toks.n; ++i) {
        Tok k = toks.v[i];
        if ((k.kind == TOK_IDENT || k.kind == TOK_SELF_LOWER || k.kind == TOK_INT_LIT) && k.end - k.start == t->len && !memcmp(f->text + k.start, t->name, t->len)) ref_at(q, t, f, k.start, false, out);
        if (k.kind != TOK_STR_LIT || k.end - k.start < t->len + 2) continue;
        for (uint32_t c = k.start + 1; c + t->len < k.end; ++c) if (f->text[c] == *t->name && !memcmp(f->text + c, t->name, t->len) && !word_char(f->text[c - 1]) && !word_char(f->text[c + t->len])) ref_at(q, t, f, c, true, out);
    }
    free(toks.v);
}
static bool target_at(Ask *q, Target *t, Node **where, uint32_t *from, uint32_t *to) {
    Meaning m = names_at(fresh(q), q->f, q->at, where, from, to); *t = (Target){0};
    if (m.mod) { t->mod = m.mod; t->name = m.mod->name; t->len = strlen(m.mod->name); return m.mod->up || m.mod->package; }
    Node *d = root_of(q, m.def); if (!d || nlen(d) == 0) return false;
    t->def = d; t->name = txt(d) + d->name; t->len = nlen(d);
    if (d->kind == N_NAME || d->kind == N_PARAM) { Node *in = node_fn(d); t->in = in ? in : NULL; } else if (d->kind == N_GENERIC) t->in = d->up;
    return true;
}
static void all_refs(Ask *q, const Target *t, Refs *out) {
    if (t->in) { refs_in(q, t, t->in->file, out); return; }
    for (int i = 0; i < q->p->w.file_count; ++i) if (!q->p->w.files[i]->bundled) refs_in(q, t, q->p->w.files[i], out);
}
static bool references(Ask *q) {
    Target t; Node *where; uint32_t from, to; bool decl = js_yes(q->params, "context.includeDeclaration"); int n = 0;
    if (!target_at(q, &t, &where, &from, &to)) return nothing_there(q);
    Refs r = {0}; all_refs(q, &t, &r); sb_push_char(q->b, '[');
    for (int i = 0; i < r.n; ++i) { if (r.v[i].decl && !decl) continue; if (n++) sb_push_char(q->b, ','); sb_push_str(q->b, "{\"uri\":"); put_uri(q->b, r.v[i].f->path); sb_push_str(q->b, ",\"range\":"); put_range(q->b, r.v[i].f, r.v[i].from, r.v[i].to); sb_push_char(q->b, '}'); }
    sb_push_char(q->b, ']'); free(r.v); return true;
}
static bool written(const Ref *r) {
    if (r->decl) return true;
    Node *n = r->where; if (n->kind == N_SEG) n = n->up;
    return n->up && ((n->up->kind == N_ASSIGN && n->up->on == n) || (n->up->kind == N_UNARY && n->up->op == TOK_AMP && n->up->is_mut));
}
static bool highlight(Ask *q) {
    Target t; Node *where; uint32_t from, to; if (!target_at(q, &t, &where, &from, &to)) return nothing_there(q);
    Refs r = {0}; if (!t.in || t.in->file == q->f) refs_in(q, &t, q->f, &r); sb_push_char(q->b, '[');
    for (int i = 0; i < r.n; ++i) { if (i) sb_push_char(q->b, ','); sb_push_str(q->b, "{\"range\":"); put_range(q->b, q->f, r.v[i].from, r.v[i].to); sb_printf(q->b, ",\"kind\":%d}", written(&r.v[i]) ? 3 : 2); }
    sb_push_char(q->b, ']'); free(r.v); return true;
}

/* ---- rename ---- */
static const char *where_text(Ask *q, LspFile *f, uint32_t at) {
    StrBuf p = {0}; put_position(&p, f, at); int line = atoi(p.data + 8) + 1; sb_free(&p); const char *name = strrchr(f->path, '/'); StrBuf b = {0}; sb_printf(&b, "%s:%d", name ? name + 1 : f->path, line);
    char *r = arena_strndup(q->a, b.data, b.len); sb_free(&b); return r;
}
/* False with the reason if this has no name that can be changed here. */
static bool can_rename(Ask *q, Target *t, Node **where, uint32_t *from, uint32_t *to) {
    if (!target_at(q, t, where, from, to)) return refuse(q, -32803, "there is no name here that could be changed");
    if (t->mod) return refuse(q, -32803, t->mod->package ? "a package has the name that clack.toml gives it" : "a module has the name of its file: rename the file and its `mod`");
    if (t->def->file->library || t->def->file->bundled) return refuse(q, -32803, say(q, "`%s` belongs to the library%s", arena_strndup(q->a, t->name, t->len), t->def->file->bundled ? " or a package" : ""));
    if (t->def->kind == N_PARAM && t->def->self) return refuse(q, -32803, "`self` is a word of the language");
    if (t->def->kind == N_FN && t->def->up && t->def->up->kind == N_FILE && t->len == 4 && !memcmp(t->name, "main", 4)) return refuse(q, -32803, "the program begins at `main`");
    if (t->def->kind == N_FN && t->def->up && t->def->up->kind == N_EXTERN) return refuse(q, -32803, "this is the name of a C function");
    if ((t->def->kind == N_FN || t->def->kind == N_CONST || t->def->kind == N_ALIAS) && t->def->up && t->def->up->kind == N_IMPL && t->def->up->on) {
        Meaning m = t->def->up->on->kind == N_PATH ? names_of(fresh(q), t->def->up->on, -1) : (Meaning){0};
        if (!m.def || m.def->file->library) return refuse(q, -32803, "the trait gives it this name, and the trait is not of this program");
    }
    if (*to - *from != t->len || memcmp(q->f->text + *from, t->name, t->len)) return refuse(q, -32803, "it has another name here: change that where `as` or `use` gives it");
    if (t->def->kind == N_FIELD && t->def->star) return refuse(q, -32803, "this field has a number, no name");
    return true;
}
static bool prepare_rename(Ask *q) {
    Target t; Node *where; uint32_t from = 0, to = 0; if (!can_rename(q, &t, &where, &from, &to)) return false;
    sb_push_str(q->b, "{\"range\":"); put_range(q->b, q->f, from, to); sb_push_str(q->b, ",\"placeholder\":"); js_put(q->b, t.name, t.len); sb_push_char(q->b, '}'); return true;
}
static bool good_name(const char *s) {
    static const char *const kept[] = {"async", "await", "move", "dyn", "crate", "super", "macro_rules", "union", "try", "yield", "_", NULL}; size_t n = strlen(s);
    if (!n || n > 200) return false;
    Toks t = {0}; lsp_scan(s, 0, (uint32_t)n, true, &t); bool ok = t.n == 1 && t.v[0].kind == TOK_IDENT && t.v[0].end == n && !t.v[0].start; free(t.v);
    for (int i = 0; kept[i]; ++i) if (!strcmp(kept[i], s)) ok = false;
    return ok;
}
typedef struct Fight { Ask *q; const char *name; size_t len; Node *of; const Node *hit; } Fight;
static void fights(void *at, Node *im) {  /* an impl of the same type or trait that has the new name */
    Fight *x = at; Node *t = im->type && im->type->kind == N_PATH ? names_of(fresh(x->q), im->type, -1).def : NULL;
    if (t != x->of && trait_of(x->q, im) != x->of) return;
    for (Node *k = im->first; k; k = k->next) if ((k->kind == N_FN || k->kind == N_CONST) && named_as(k, x->name, x->len)) x->hit = k;
}
static const Node *taken(Ask *q, const Target *t, const Refs *r, const char *name) {  /* a declaration that the new name would clash with */
    size_t len = strlen(name); Node *d = t->def, *up = d->up;
    if (d->kind == N_FIELD || d->kind == N_VARIANT) { for (Node *k = up->first; k; k = k->next) if (k->kind == d->kind && named_as(k, name, len)) return k; if (d->kind == N_FIELD) return NULL; }
    if (up && (up->kind == N_IMPL || up->kind == N_TRAIT)) {
        for (Node *k = up->first; k; k = k->next) if (named_as(k, name, len) && is_item(k)) return k;
        Fight x = {q, name, len, up->kind == N_TRAIT ? up : up->type && up->type->kind == N_PATH ? names_of(fresh(q), up->type, -1).def : NULL, NULL};
        if (x.of) for (int i = 0; i < q->p->w.file_count; ++i) every_impl(q->p->w.files[i], q->p->w.files[i]->root, fights, &x);
        return x.hit;
    }
    if (d->kind == N_NAME || d->kind == N_PARAM || d->kind == N_GENERIC) {  /* nothing in the function may have the name already, seen or not */
        Node *in = t->in; if (!in) return NULL;
        Toks k = {0}; const Node *hit = NULL; lsp_scan(txt(in), in->start, in->end, false, &k);
        for (int i = 0; i < k.n && !hit; ++i) {
            if (k.v[i].kind != TOK_IDENT || k.v[i].end - k.v[i].start != len || memcmp(txt(in) + k.v[i].start, name, len)) continue;
            Node *where = NULL; uint32_t a, b; Meaning m = names_at(fresh(q), in->file, k.v[i].start, &where, &a, &b);
            if (!where || where->kind == N_GET || where->kind == N_METHOD || ((where->kind == N_INIT || where->kind == N_PFIELD) && !where->star)) continue;
            if (where->kind == N_SEG && where->up && where->up->first != where) continue;
            hit = m.def ? m.def : where;
        }
        free(k.v); return hit;
    }
    for (int i = 0; i < r->n; ++i) {  /* an item: nowhere may the new name mean something else */
        Node *n = r->v[i].where; if (n->kind == N_SEG) { if (n->up->first != n && !inside(n, N_USE)) continue; n = n->up; }
        for (int type = 0; type < 2; ++type) { if ((d->kind == N_FN || d->kind == N_CONST || d->kind == N_STATIC) == type) continue; Meaning m = names_lookup(fresh(q), n, name, len, type); if (m.def && m.def != d) return m.def; if (m.mod || (m.builtin && strncmp(m.builtin, "std", 3))) return d; }
    }
    return NULL;
}
static StrBuf *tried;
static void after(void *at, const ClackSeen *s) { (void)at; put_num(tried, s->ok); const Diag *d = NULL; for (int i = 0; i < s->diags->count && !d; ++i) if (s->diags->items[i].level == DIAG_ERROR) d = &s->diags->items[i]; put_text(tried, d ? d->message : ""); put_text(tried, d && d->note ? d->note : ""); }
static void new_text(StrBuf *b, const Target *t, const Ref *r, const char *name) {
    if (r->short_ && t->def->kind == N_FIELD) { sb_push_str(b, name); sb_push_str(b, ": "); sb_push_len(b, t->name, t->len); }
    else if (r->short_) { sb_push_len(b, t->name, t->len); sb_push_str(b, ": "); sb_push_str(b, name); }
    else sb_push_str(b, name);
}
typedef struct Try { Ask *q; const Target *t; const Refs *r; const char *name; } Try;
static void try_names(void *at, StrBuf *out) {  /* in a child: the program as it would be */
    Try *x = at; tried = out;
    for (int i = 0; i < x->r->n; ) {
        LspFile *f = x->r->v[i].f; StrBuf b = {0}; uint32_t done = 0;
        for (; i < x->r->n && x->r->v[i].f == f; ++i) { const Ref *r = &x->r->v[i]; sb_push_len(&b, f->text + done, r->from - done); new_text(&b, x->t, r, x->name); done = r->to; }
        sb_push_len(&b, f->text + done, f->len - done); f->text = b.data; f->len = (uint32_t)b.len; f->open = true;
    }
    BuildRequest r = {.input_path = x->q->p->w.root ? x->q->p->w.root : x->q->p->w.entry, .check_only = true, .offline = true, .locked = true, .seen = after}; clack_cmd_check(&r);
}
static bool rename_it(Ask *q) {
    Target t; Node *where; uint32_t from = 0, to = 0; const char *name = js_text(q->params, "newName");
    if (!can_rename(q, &t, &where, &from, &to)) return false;
    if (!name || !good_name(name)) return refuse(q, -32602, say(q, "`%s` is no name that a program can use%s", name ? name : "", ""));
    if (strlen(name) == t.len && !memcmp(name, t.name, t.len)) { sb_push_str(q->b, "{\"changes\":{}}"); return true; }
    Refs r = {0}; all_refs(q, &t, &r);
    if (r.doubt) { const char *w = where_text(q, r.doubt, r.doubt_at); free(r.v); return refuse(q, -32803, say(q, "it cannot be told whether this name is meant at %s: %s", w, r.doubt_why)); }
    const Node *hit = taken(q, &t, &r, name);
    if (hit) { const char *w = hit->file->library ? "the library" : where_text(q, hit->file, hit->name); free(r.v); return refuse(q, -32803, say(q, "`%s` is taken: it would clash with the one at %s", name, w)); }
    if (q->p->known && q->p->ok) {  /* the last word has the compiler */
        Try x = {q, &t, &r, name}; StrBuf out = {0}; int64_t ms = q->p->last_ms * 4 + 3000; if (ms > 20000) ms = 20000;
        if (look_aside(try_names, &x, (int)ms, &out)) { Reader b = {out.data, out.data + out.len, false}; bool ok = get_num(&b) != 0; const char *m = get_text(&b), *note = get_text(&b); if (!b.bad && !ok) { const char *why = say(q, "with this name the program has an error: %s %s", m, note); sb_free(&out); free(r.v); return refuse(q, -32803, why); } }
        else lsp_note(2, "clack: the program with the new name was not checked: that took too long");
        sb_free(&out);
    }
    sb_push_str(q->b, "{\"changes\":{");
    for (int i = 0; i < r.n; ) {
        LspFile *f = r.v[i].f; if (i) sb_push_char(q->b, ','); put_uri(q->b, f->path); sb_push_str(q->b, ":["); int first = i;
        for (; i < r.n && r.v[i].f == f; ++i) { StrBuf s = {0}; new_text(&s, &t, &r.v[i], name); if (i > first) sb_push_char(q->b, ','); sb_push_str(q->b, "{\"range\":"); put_range(q->b, f, r.v[i].from, r.v[i].to); sb_push_str(q->b, ",\"newText\":"); js_put(q->b, s.data, s.len); sb_push_char(q->b, '}'); sb_free(&s); }
        sb_push_char(q->b, ']');
    }
    sb_push_str(q->b, "}}"); free(r.v); return true;
}

/* ---- completion ---- */
typedef struct Offer { const char *name; size_t len; Node *def; Mod *mod; int far, kind; const char *detail, *insert, *import; } Offer;
typedef struct Items { Ask *q; Offer *v; int n, cap; int *at; uint32_t mask; bool types, values, no_library_inside; } Items;
static uint32_t hashed(const char *s, size_t n) { uint32_t h = 2166136261u; while (n--) h = (h ^ (unsigned char)*s++) * 16777619u; return h ^ h >> 15; }
static Offer *add_item(Items *l, const char *name, size_t len, Node *def, Mod *mod, int far) {
    if (!len) return NULL;
    if ((uint32_t)l->n * 2 >= l->mask) {
        uint32_t room = l->mask ? (l->mask + 1) * 2 : 256; free(l->at); l->at = malloc(sizeof(int) * room); if (!l->at) abort();
        l->mask = room - 1; for (uint32_t i = 0; i < room; ++i) l->at[i] = -1;
        for (int i = 0; i < l->n; ++i) { uint32_t h = hashed(l->v[i].name, l->v[i].len) & l->mask; while (l->at[h] >= 0) h = (h + 1) & l->mask; l->at[h] = i; }
    }
    uint32_t h = hashed(name, len) & l->mask;
    for (; l->at[h] >= 0; h = (h + 1) & l->mask) if (l->v[l->at[h]].len == len && !memcmp(l->v[l->at[h]].name, name, len)) return NULL;  /* the nearest one came first */
    if (l->n == l->cap) { l->cap = l->cap ? 2 * l->cap : 128; l->v = realloc(l->v, sizeof(Offer) * (size_t)l->cap); if (!l->v) abort(); }
    l->at[h] = l->n; l->v[l->n] = (Offer){name, len, def, mod, far, 0, NULL, NULL, NULL}; return &l->v[l->n++];
}
static int kind_of(const Node *d, const Mod *m) {
    if (m) return 9;
    if (!d) return 6;
    switch (d->kind) {
    case N_FN: return d->up && (d->up->kind == N_IMPL || d->up->kind == N_TRAIT) ? 2 : 3;
    case N_STRUCT: return 22; case N_ENUM: return 13; case N_TRAIT: return 8; case N_ALIAS: return 7; case N_VARIANT: return 20; case N_FIELD: return 5; case N_CONST: case N_STATIC: return 21; case N_GENERIC: return 25; case N_MACRO: return 3; default: return 6;
    }
}
static void each_name(void *at, const char *name, size_t len, Node *def, Mod *mod, const Type *self, int far) {
    Items *l = at; (void)self;
    if (def && def->file->library && len > 2) { if (!memcmp(name + len - 2, "__", 2)) return; if (def->kind != N_FN || !def->up || def->up->kind == N_FILE) name = own_name(def, &len); else for (size_t i = 0; i + 1 < len; ++i) if (name[i] == '_' && name[i + 1] == '_') return; }
    if (l->types && def && (def->kind == N_FN || def->kind == N_CONST || def->kind == N_STATIC || def->kind == N_NAME || def->kind == N_PARAM || def->kind == N_VARIANT)) return;
    add_item(l, name, len, def, mod, far);
}
typedef struct Far { Items *l; const char *prefix; size_t len; } Far;
static bool begins(const char *name, size_t len, const char *prefix, size_t n) { if (len < n) return false; for (size_t i = 0; i < n; ++i) if (tolower((unsigned char)name[i]) != tolower((unsigned char)prefix[i])) return false; return true; }
static void each_library(void *at, const char *path, Node *def) {
    Far *f = at; const char *cut = strrchr(path, ':'); if (!cut) return;
    size_t len = strlen(cut + 1); if (def->kind == N_FN || !begins(cut + 1, len, f->prefix, f->len)) return;
    Offer *i = add_item(f->l, cut + 1, len, def, NULL, 8); if (i) i->import = path;
}
static void each_far(Items *l, Mod *m, Mod *from, int deep) {  /* items of other modules */
    if (deep > 40) return;
    if (m != from && m->node) for (Node *k = m->node->first; k; k = k->next) if (is_item(k) && k->kind != N_IMPL && k->kind != N_USE && k->kind != N_MOD && k->kind != N_EXTERN && nlen(k) && !(k->kind == N_FN && nlen(k) == 4 && !memcmp(txt(k) + k->name, "main", 4))) {
        if (l->types && (k->kind == N_FN || k->kind == N_CONST || k->kind == N_STATIC)) continue;
        Offer *i = add_item(l, txt(k) + k->name, nlen(k), k, NULL, 7); if (!i) continue;
        StrBuf b = {0}; mod_path(&b, m); sb_push_str(&b, "::"); sb_push_len(&b, i->name, i->len); i->import = arena_strndup(l->q->a, b.data, b.len); sb_free(&b);
    }
    for (Mod *k = m->first; k; k = k->next) each_far(l, k, from, deep + 1);
}
static uint32_t use_place(LspFile *f, bool *first) {  /* the line for another `use` */
    uint32_t at = 0; *first = true;
    for (Node *n = f->root->first; n; n = n->next) if (n->kind == N_USE) { at = n->end; *first = false; }
    if (!*first) { while (at < f->len && f->text[at] != '\n') ++at; return at < f->len ? at + 1 : at; }
    Toks t = {0}; lsp_scan(f->text, 0, f->len, true, &t); int i = 0;  /* behind what the file says about itself */
    while (i < t.n && ((int)t.v[i].kind == TOK_INNER_DOC || (t.v[i].kind == TOK_HASH && i + 1 < t.n && t.v[i + 1].kind == TOK_BANG))) { if (t.v[i].kind == TOK_HASH) { int deep = 0; for (i += 2; i < t.n; ++i) { if (t.v[i].kind == TOK_LBRACKET) ++deep; else if (t.v[i].kind == TOK_RBRACKET && !--deep) break; } } at = i < t.n ? t.v[i].end : f->len; ++i; }
    free(t.v); if (at) { while (at < f->len && f->text[at] != '\n') ++at; if (at < f->len) ++at; }
    return at;
}
static void put_import(StrBuf *b, LspFile *f, const char *path) {
    bool first; uint32_t at = use_place(f, &first); StrBuf t = {0}; if (at && f->text[at - 1] != '\n') sb_push_char(&t, '\n');
    sb_printf(&t, "use %s;\n", path); if (first && at < f->len && f->text[at] != '\n') sb_push_char(&t, '\n');
    sb_push_str(b, "{\"range\":"); put_range(b, f, at, at); sb_push_str(b, ",\"newText\":"); js_put(b, t.data, t.len); sb_push_char(b, '}'); sb_free(&t);
}
/* True where an item of another module goes without a `use`: its name is the only one of the program. */
static bool goes_alone(Ask *q, LspFile *f, const Offer *i) {
    if (!i->def || i->def->file->library || i->def->file->bundled) return false;
    Meaning m = names_lookup(fresh(q), f->root, i->name, i->len, i->def->kind != N_FN && i->def->kind != N_CONST && i->def->kind != N_STATIC); return m.def == i->def;
}
static const char *const words_of[] = {"let", "let mut", "fn", "pub", "struct", "enum", "impl", "trait", "type", "const", "static", "mod", "use", "if", "else", "match", "for", "while", "loop", "return", "break", "continue", "true", "false", "unsafe", "async", "move", "self", "Self", "requires", "ensures", "invariant", NULL};
static const char *const macros_of[] = {"println", "print", "eprintln", "eprint", "format", "vec", "assert", "assert_eq", "assert_ne", "panic", "todo", "unreachable", "matches", "write", "writeln", NULL};
static const char *const preludes[] = {"String", "Vec", "Option", "Result", "Map", "Json", "Box", "Range", "Clone", "Copy", "Default", "Drop", "PartialEq", "Eq", "PartialOrd", "Ord", "Iterator", "IntoIterator", "From", "Into", "TryFrom", "TryInto", "AsRef", "Send", "Sync", "Debug", "Display", "FromStr", "Ordering", "HashMap", "ToString", "Some", "None", "Ok", "Err", NULL};
static const char *const plains[] = {"i64", "i32", "i16", "i8", "i128", "isize", "u64", "u32", "u16", "u8", "u128", "usize", "f64", "f32", "bool", "char", "str", NULL};
static void put_item(Ask *q, const Offer *i, uint32_t from, uint32_t to, bool call, StrBuf *b) {
    int kind = i->kind ? i->kind : kind_of(i->def, i->mod); StrBuf d = {0};
    sb_push_str(b, "{\"label\":"); js_put(b, i->name, i->len); sb_printf(b, ",\"kind\":%d,\"sortText\":\"%02d\"", kind, i->far > 99 ? 99 : i->far); b->len -= 1;
    for (size_t k = 0; k < i->len && k < 60; ++k) if (word_char(i->name[k]) || i->name[k] == ' ') { if ((unsigned char)i->name[k] < 128) sb_push_char(b, i->name[k]); }
    sb_push_char(b, '"');
    if (i->detail) sb_push_str(&d, i->detail);
    else if (i->def && (i->def->kind == N_NAME || i->def->kind == N_PARAM)) { const char *t = i->def->kind == N_NAME ? names_said(i->def->file, i->def->start, i->def->end) : NULL; if (t) sb_push_str(&d, names_plain(q->a, t)); else { Type *x = names_type_of_def(fresh(q), i->def); if (x) names_show(&d, x); } }
    else if (i->def && i->def->kind == N_FIELD) { if (i->def->type) squeezed(&d, txt(i->def) + i->def->type->start, i->def->type->end - i->def->type->start); }
    else if (i->def && i->def->kind == N_VARIANT) squeezed(&d, txt(i->def) + i->def->start, i->def->end - i->def->start);
    else if (i->def && (i->def->kind == N_FN || i->def->kind == N_CONST || i->def->kind == N_STATIC || i->def->kind == N_ALIAS)) put_head(&d, i->def);
    if (d.len > 160) { d.len = 157; while (d.len && ((unsigned char)d.data[d.len] & 0xc0) == 0x80) --d.len; sb_push_str(&d, "..."); }
    if (d.len) { sb_push_str(b, ",\"detail\":"); js_put(b, d.data, d.len); }
    sb_free(&d); StrBuf t = {0}; bool snippet = false;
    if (i->insert) sb_push_str(&t, i->insert);
    else {
        sb_push_len(&t, i->name, i->len); bool fn = i->def && i->def->kind == N_FN, macro = i->def && i->def->kind == N_MACRO; if (macro) sb_push_char(&t, '!');
        if ((fn || macro || (i->def && i->def->kind == N_VARIANT && i->def->star)) && call && lsp.snippets) { bool any = !fn; for (Node *k = i->def->first; fn && k; k = k->next) any |= k->kind == N_PARAM && !(k->self && i->def->up); if (any) { sb_push_str(&t, "($0)"); snippet = true; } else sb_push_str(&t, "()"); }
    }
    sb_push_str(b, ",\"textEdit\":{\"range\":"); put_range(b, q->f, from, to); sb_push_str(b, ",\"newText\":"); js_put(b, t.data, t.len); sb_push_char(b, '}'); sb_free(&t);
    if (snippet) sb_push_str(b, ",\"insertTextFormat\":2");
    if (i->import && !goes_alone(q, q->f, i)) { sb_push_str(b, ",\"labelDetails\":{\"description\":"); js_str(b, i->import); sb_push_str(b, "},\"additionalTextEdits\":["); put_import(b, q->f, i->import); sb_push_char(b, ']'); }
    if (i->def && i->def->doc_end > i->def->doc) { sb_push_str(b, ",\"data\":{\"path\":"); js_str(b, i->def->file->path); sb_printf(b, ",\"at\":%u}", i->def->name); }
    sb_push_char(b, '}');
}
/* In a `use`, what stands before the name at `from`: `a::b` in `use a::{x, b::{y, |`. NULL if this is no `use`. */
static Node *use_prefix(Ask *q, uint32_t from, int *count) {
    Node *u = NULL; for (Node *n = q->f->root; n; ) { Node *in = NULL; for (Node *k = n->first; k; k = k->next) if (k->start < from && (k->kind == N_USE || k->kind == N_MOD || k->kind == N_FN || k->kind == N_BLOCK)) in = k; if (n->unread) lsp_read_body(q->f, n); if (!in || in->kind == N_USE) { u = in; break; } if (from > in->end) break; n = in; }
    if (!u) return NULL;
    Toks t = {0}; lsp_scan(q->f->text, u->start, from, false, &t); Tok segs[64]; int n = 0, base[32], deep = 0, i = 0; base[0] = 0;
    while (i < t.n && t.v[i].kind != TOK_USE) ++i;
    bool in = i < t.n;
    for (++i; i < t.n && in; ++i) {
        TokenKind k = t.v[i].kind;
        if (k == TOK_SEMI) in = false; else if (k == TOK_LBRACE) { if (deep < 31) base[++deep] = n; } else if (k == TOK_RBRACE) { if (deep) n = base[deep--]; } else if (k == TOK_COMMA) n = base[deep]; else if (k != TOK_COLONCOLON && n < 64) segs[n++] = t.v[i];
    }
    free(t.v); if (!in) return NULL;
    Node *p = arena_alloc(q->a, sizeof(*p)); *p = (Node){.kind = N_PATH, .start = u->start, .end = from, .up = u, .file = q->f}; *count = n;
    for (int k = 0; k < n; ++k) { Node *g = arena_alloc(q->a, sizeof(*g)); *g = (Node){.kind = N_SEG, .start = segs[k].start, .end = segs[k].end, .name = segs[k].start, .name_end = segs[k].end, .up = p, .file = q->f}; if (p->last) p->last->next = g; else p->first = g; p->last = g; }
    return p;
}
/* All names that fit at a place; the same are asked for the nearest one to a wrong name. */
static void gather(Ask *q, Items *l, uint32_t from, uint32_t at, bool *members) {
    LspFile *f = q->f; const char *s = f->text; uint32_t b = from; *members = false; l->q = q;
    while (b && isspace((unsigned char)s[b - 1])) --b;
    bool dot = b && s[b - 1] == '.' && !(b > 1 && s[b - 2] == '.'), colons = b > 1 && s[b - 1] == ':' && s[b - 2] == ':';
    Node *n = lsp_at(f, from); int segs = 0; Node *use = dot ? NULL : use_prefix(q, from, &segs);
    if (use && segs) { names_under(fresh(q), use, segs, each_name, l); *members = true; return; }
    if (dot) {
        while (n && !((n->kind == N_GET || n->kind == N_METHOD) && n->on && n->on->end <= b)) n = n->up;
        *members = true; if (!n) return;
        Type *t = names_type(fresh(q), n->on); if (t) names_members(fresh(q), t, false, each_name, l);
        Offer *w = add_item(l, "await", 5, NULL, NULL, 9); if (w) w->kind = 14;
        return;
    }
    if (colons) {
        Node *p = n; while (p && p->kind != N_PATH) p = p->up;
        if (!p) { for (Node *u = n; u && !p; u = u->up) if (u->kind == N_USE && u->on) p = u->on; }
        if (!p) return;
        int count = 0; for (Node *g = p->first; g; g = g->next) if (nlen(g) && g->name_end < b) ++count;
        l->types = false; names_under(fresh(q), p, count, each_name, l); return;
    }
    Node *in = n; if (in && in->kind == N_SEG && in->up) in = in->up; if (in && in->kind == N_PATH && in->star && in->up) in = in->up; if (in && in->kind == N_NAME && in->star && in->up) in = in->up;
    if (in && (in->kind == N_INIT || in->kind == N_PFIELD) && in->name <= at && at <= in->name_end) in = in->up;
    if (in && (in->kind == N_STRUCTLIT || in->kind == N_PSTRUCT) && in->on && from > in->on->end) {
        Meaning m = names_of(fresh(q), in->on, -1); Node *d = m.def; if (d && d->kind == N_ALIAS) d = def_of_type(names_type_of_def(fresh(q), d));
        if (d && (d->kind == N_STRUCT || d->kind == N_VARIANT)) {
            for (Node *k = d->first; k; k = k->next) {
                if (k->kind != N_FIELD || k->star || !nlen(k)) continue;
                bool there = false; for (Node *g = in->first; g; g = g->next) there |= (g->kind == N_INIT || g->kind == N_PFIELD) && g->name != from && named_as(g, txt(k) + k->name, nlen(k));
                if (!there) add_item(l, txt(k) + k->name, nlen(k), k, NULL, 0);
            }
            *members = true; return;
        }
    }
    Node *p = n; while (p && p->kind != N_PATH && p->kind != N_HOLE && !(p->kind >= N_LIT)) p = p->up;
    l->types = p && ((p->kind == N_PATH && names_wants_type(p)) || p->kind == N_HOLE);
    names_in_scope(fresh(q), n, from, each_name, l);
}
static bool in_string_or_comment(LspFile *f, uint32_t at, bool *text) {
    Node *n = lsp_at(f, at); while (n->up && n->kind != N_BLOCK && !is_item(n)) n = n->up;  /* only this item is scanned */
    uint32_t from = n->start; if (from > at) from = 0;
    if (n->kind == N_FILE) { from = 0; for (Node *k = n->first; k && k->end < at; k = k->next) from = k->end; }
    Toks t = {0}; bool hit = false; *text = false; lsp_scan(f->text, from, f->len < at + 4096 ? f->len : at + 4096, true, &t);
    for (int i = 0; i < t.n && t.v[i].start < at; ++i) {
        int k = (int)t.v[i].kind; bool line = k >= TOK_COMMENT && f->text[t.v[i].start + 1] == '/';
        if (k >= TOK_COMMENT && (at < t.v[i].end || (line && at == t.v[i].end))) hit = true;
        if ((k == TOK_STR_LIT || k == TOK_CHAR_LIT) && at < t.v[i].end) hit = *text = true;
    }
    free(t.v); return hit;
}
static bool completion(Ask *q) {
    const char *s = q->f->text; uint32_t from = q->at, to = q->at; bool text = false, members;
    while (from && word_char(s[from - 1])) --from;
    while (to < q->f->len && word_char(s[to])) ++to;
    if (from < q->f->len && isdigit((unsigned char)s[from]) && from < q->at) return nothing_there(q);
    if (in_string_or_comment(q->f, q->at, &text)) {
        if (!text || !from || s[from - 1] != '{') return nothing_there(q);
        Items l = {0}; l.q = q; names_in_scope(fresh(q), lsp_at(q->f, from), from, each_name, &l); int n = 0; sb_push_str(q->b, "{\"isIncomplete\":false,\"items\":[");
        for (int i = 0; i < l.n; ++i) if (l.v[i].def && (l.v[i].def->kind == N_NAME || l.v[i].def->kind == N_PARAM)) { if (n++) sb_push_char(q->b, ','); put_item(q, &l.v[i], from, to, false, q->b); }
        sb_push_str(q->b, "]}"); free(l.v); free(l.at); return true;
    }
    uint32_t b = from; while (b && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
    uint32_t w = b; while (w && word_char(s[w - 1])) --w;
    size_t wl = b - w; if (b < from && ((wl == 2 && !memcmp(s + w, "fn", 2)) || (wl == 6 && !memcmp(s + w, "struct", 6)) || (wl == 4 && !memcmp(s + w, "enum", 4)) || (wl == 5 && !memcmp(s + w, "trait", 5)) || (wl == 3 && !memcmp(s + w, "mod", 3)))) return nothing_there(q);  /* a new name */
    Items l = {0}; gather(q, &l, from, q->at, &members); bool rest = false; size_t plen = q->at - from; b = from; while (b && isspace((unsigned char)s[b - 1])) --b;
    bool path = b > 1 && s[b - 1] == ':' && s[b - 2] == ':';
    if (!members && !path) {
        int segs; bool use = use_prefix(q, from, &segs) != NULL;
        if (use) { Offer *i = add_item(&l, "std", 3, NULL, NULL, 1); if (i) i->kind = 9; i = add_item(&l, "crate", 5, NULL, NULL, 1); if (i) i->kind = 9; }
        for (int i = 0; preludes[i] && !use; ++i) { Meaning m = names_lookup(fresh(q), q->f->root, preludes[i], strlen(preludes[i]), l.types || i < 31); if (m.def && m.def->file->library) add_item(&l, preludes[i], strlen(preludes[i]), m.def, NULL, 5); }
        for (int i = 0; plains[i] && !use; ++i) { Offer *x = add_item(&l, plains[i], strlen(plains[i]), NULL, NULL, l.types ? 3 : 9); if (x) { x->kind = 14; x->detail = about_type(plains[i]); } }
        if (!l.types && !use) {
            for (int i = 0; words_of[i]; ++i) { Offer *x = add_item(&l, words_of[i], strlen(words_of[i]), NULL, NULL, 6); if (x) { x->kind = 14; x->insert = words_of[i]; } }
            for (int i = 0; macros_of[i]; ++i) { StrBuf t = {0}; sb_printf(&t, "%s!", macros_of[i]); char *name = arena_strndup(q->a, t.data, t.len); Offer *x = add_item(&l, name, t.len, NULL, NULL, 6); if (x) { x->kind = 3; x->insert = name; x->detail = "macro"; } sb_free(&t); }
        }
        if (!use) {
            Mod *from_ = world_mod_of(&q->p->w, q->f->root); if (q->p->w.mods) each_far(&l, q->p->w.mods, from_, 0);
            Far far = {&l, s + from, plen}; if (plen >= 2) names_library(each_library, &far); else rest = true;
        }
    }
    /* Only what begins with a letter that is typed, if there are many: the editor sorts the rest out by itself. */
    int n = 0; bool cut = l.n > 400 && plen; bool call = !(to < q->f->len && (s[to] == '(' || s[to] == '!')) && !(wl == 3 && !memcmp(s + w, "use", 3)); int segs = 0; if (call && use_prefix(q, from, &segs)) call = false;
    StrBuf all = {0};
    for (int i = 0; i < l.n && n < 1500; ++i) { if (cut && !memchr("_", *l.v[i].name, 1) && tolower((unsigned char)*l.v[i].name) != tolower((unsigned char)s[from])) { rest = true; continue; } if (n++) sb_push_char(&all, ','); put_item(q, &l.v[i], from, to, call, &all); }
    sb_printf(q->b, "{\"isIncomplete\":%s,\"items\":[", rest ? "true" : "false"); if (all.len) sb_push_len(q->b, all.data, all.len); sb_push_str(q->b, "]}"); sb_free(&all); free(l.v); free(l.at); return true;
}
static bool resolve_item(Ask *q) {
    const char *path = js_text(q->params, "data.path"); int64_t at = js_int(q->params, "data.at", -1); LspFile *f = !path ? NULL : !strcmp(path, library_files()->path) ? library_files() : file_named(path); StrBuf d = {0};
    if (f && f->root && !f->dirty && at >= 0 && at < f->len) { Node *n = lsp_at(f, (uint32_t)at); while (n && n->doc == n->doc_end) n = n->up; if (n) library_doc(n, &d); }
    sb_push_char(q->b, '{'); int n = 0;
    for (const Js *k = q->params ? q->params->first : NULL; k; k = k->next) { if (n++) sb_push_char(q->b, ','); js_str(q->b, k->key); sb_push_char(q->b, ':'); js_write(q->b, k); }
    if (d.len) { if (n) sb_push_char(q->b, ','); sb_push_str(q->b, "\"documentation\":{\"kind\":\"markdown\",\"value\":"); js_put(q->b, d.data, d.len); sb_push_char(q->b, '}'); }
    sb_push_char(q->b, '}'); sb_free(&d); return true;
}
static void put_param(StrBuf *label, StrBuf *params, int *count, const char *s, size_t len) {
    StrBuf x = {0}; squeezed(&x, s, len); if ((*count)++) { sb_push_str(label, ", "); sb_push_char(params, ','); }
    sb_push_len(label, x.data ? x.data : "", x.len); sb_push_str(params, "{\"label\":"); js_put(params, x.data ? x.data : "", x.len); sb_push_char(params, '}'); sb_free(&x);
}
static bool signature(Ask *q) {
    uint32_t back = q->at, open = 0; int active = 0; while (back && isspace((unsigned char)q->f->text[back - 1])) --back;  /* the call ends there if its `)` is still to come */
    Node *n = lsp_at(q->f, back);
    for (; n; n = n->up) {
        if (n->kind != N_CALL && n->kind != N_METHOD) { if (is_item(n)) return nothing_there(q); continue; }
        open = n->kind == N_CALL ? n->on->end : n->name_end; while (open < n->end && q->f->text[open] != '(') ++open;
        if (open >= n->end || q->at <= open) continue;
        int deep = 0; active = 0; Toks t = {0}; lsp_scan(q->f->text, open + 1, q->at, false, &t);
        for (int i = 0; i < t.n && deep >= 0; ++i) { TokenKind k = t.v[i].kind; if (k == TOK_LPAREN || k == TOK_LBRACKET || k == TOK_LBRACE) ++deep; else if (k == TOK_RPAREN || k == TOK_RBRACKET || k == TOK_RBRACE) --deep; else if (k == TOK_COMMA && !deep) ++active; else if (k == TOK_SEMI && !deep) deep = -1; }
        free(t.v); if (deep >= 0) break;
    }
    if (!n) return nothing_there(q);
    Type *self = NULL; Node *d = names_signature(fresh(q), n, &self);
    StrBuf label = {0}, params = {0}, doc = {0}; int count = 0;
    if (d && (d->kind == N_FN || d->kind == N_VARIANT || d->kind == N_STRUCT)) {
        size_t len; const char *name = own_name(d, &len); if (d->kind == N_FN) sb_push_str(&label, "fn "); sb_push_len(&label, name, len); sb_push_char(&label, '(');
        for (Node *k = d->first; k; k = k->next) { if ((k->kind != N_PARAM || (k->self && n->kind == N_METHOD)) && k->kind != N_FIELD) continue; put_param(&label, &params, &count, txt(k) + k->start, k->end - k->start); }
        sb_push_char(&label, ')'); if (d->kind == N_FN && d->type) { sb_push_str(&label, " -> "); squeezed(&label, txt(d) + d->type->start, d->type->end - d->type->start); }
        for (Node *k = d->first; k; k = k->next) if (k->kind == N_CLAUSE && d->kind == N_FN) { sb_push_str(&doc, "`"); put_clause(&doc, k); sb_push_str(&doc, "`\n\n"); }
        if (d->doc_end > d->doc) library_doc(d, &doc);
    } else {  /* a value that can be called */
        Type *f = n->kind == N_CALL ? d ? names_type_of_def(fresh(q), d) : names_type(fresh(q), n->on) : NULL; while (f && f->kind == TK_REF) f = f->ret;
        if (!f || f->kind != TK_FN) { sb_free(&label); return nothing_there(q); }
        sb_push_str(&label, "fn("); for (int i = 0; i < f->count; ++i) { StrBuf x = {0}; names_show(&x, f->args[i]); put_param(&label, &params, &count, x.data, x.len); sb_free(&x); }
        sb_push_char(&label, ')'); if (f->ret) { sb_push_str(&label, " -> "); names_show(&label, f->ret); }
    }
    sb_push_str(q->b, "{\"signatures\":[{\"label\":"); js_put(q->b, label.data, label.len); sb_push_str(q->b, ",\"parameters\":["); if (params.len) sb_push_len(q->b, params.data, params.len); sb_push_char(q->b, ']');
    if (doc.len) { sb_push_str(q->b, ",\"documentation\":{\"kind\":\"markdown\",\"value\":"); js_put(q->b, doc.data, doc.len); sb_push_char(q->b, '}'); }
    sb_printf(q->b, "}],\"activeSignature\":0,\"activeParameter\":%d}", active); sb_free(&label); sb_free(&params); sb_free(&doc); return true;
}

/* ---- symbols ---- */
static int symbol_kind(const Node *n) {
    switch (n->kind) {
    case N_FN: return n->up && (n->up->kind == N_IMPL || n->up->kind == N_TRAIT) ? 6 : 12;
    case N_STRUCT: return 23; case N_ENUM: return 10; case N_TRAIT: return 11; case N_IMPL: return 19; case N_CONST: case N_STATIC: return 14; case N_ALIAS: return 26; case N_MOD: return 2; case N_MACRO: return 12; case N_VARIANT: return 22; case N_FIELD: return 8; default: return 0;
    }
}
static void symbols_of(Ask *q, Node *in, bool tree, const char *owner, int *n) {
    for (Node *k = in->first; k; k = k->next) {
        if (k->kind == N_EXTERN) { symbols_of(q, k, tree, owner, n); continue; }
        int kind = symbol_kind(k); if (!kind || (k->kind == N_FIELD && k->star) || (!nlen(k) && k->kind != N_IMPL)) continue;
        StrBuf name = {0}; if (k->kind == N_IMPL) { uint32_t end = head_end(k), from = past_attributes(k, end); squeezed(&name, txt(k) + from, end - from); if (!name.len) sb_push_str(&name, "impl"); } else sb_push_len(&name, txt(k) + k->name, nlen(k));
        if ((*n)++) sb_push_char(q->b, ',');
        sb_push_str(q->b, "{\"name\":"); js_put(q->b, name.data, name.len); sb_printf(q->b, ",\"kind\":%d", kind);
        uint32_t from = nlen(k) ? k->name : k->type ? k->type->start : k->start, to = nlen(k) ? k->name_end : k->type ? k->type->end : k->start; if (from < k->start || to > k->end) from = to = k->start;
        if (tree) {
            if (k->kind == N_FN && k->type) { StrBuf d = {0}; sb_push_str(&d, "-> "); squeezed(&d, txt(k) + k->type->start, k->type->end - k->type->start); sb_push_str(q->b, ",\"detail\":"); js_put(q->b, d.data, d.len); sb_free(&d); }
            else if (k->kind == N_FIELD && k->type) { StrBuf d = {0}; squeezed(&d, txt(k) + k->type->start, k->type->end - k->type->start); sb_push_str(q->b, ",\"detail\":"); js_put(q->b, d.data ? d.data : "", d.len); sb_free(&d); }
            sb_push_str(q->b, ",\"range\":"); put_range(q->b, k->file, k->start, k->end); sb_push_str(q->b, ",\"selectionRange\":"); put_range(q->b, k->file, from, to); int inner = 0;
            if (k->kind != N_FN && k->kind != N_CONST && k->kind != N_STATIC && k->kind != N_FIELD) { sb_push_str(q->b, ",\"children\":["); symbols_of(q, k, tree, NULL, &inner); sb_push_char(q->b, ']'); }
            sb_push_char(q->b, '}');
        } else {
            sb_push_str(q->b, ",\"location\":{\"uri\":"); put_uri(q->b, k->file->path); sb_push_str(q->b, ",\"range\":"); put_range(q->b, k->file, k->start, k->end); sb_push_char(q->b, '}'); if (owner) { sb_push_str(q->b, ",\"containerName\":"); js_str(q->b, owner); } sb_push_char(q->b, '}');
            if (k->kind != N_FN && k->kind != N_CONST && k->kind != N_STATIC && k->kind != N_FIELD) symbols_of(q, k, tree, arena_strndup(q->a, name.data, name.len), n);
        }
        sb_free(&name);
    }
}
static bool document_symbols(Ask *q) { int n = 0; sb_push_char(q->b, '['); symbols_of(q, q->f->root, lsp.tree_symbols, NULL, &n); sb_push_char(q->b, ']'); return true; }
typedef struct Found { Node *n; int score; } Found;
static int fits_query(const char *s, size_t len, const char *want) {  /* the letters in their order; less is better, -1: no */
    int score = 0; size_t at = 0, first = 0; bool same = true;
    for (const char *w = want; *w; ++w) { if (*w == ' ') continue; size_t was = at; while (at < len && tolower((unsigned char)s[at]) != tolower((unsigned char)*w)) ++at; if (at == len) return -1; if (w == want) first = at; else score += (int)(at - was) * 2; same &= s[at] == *w; ++at; }
    return score * 4 + (int)first * 2 + (int)(len - at > 40 ? 40 : len - at) + !same;
}
static int by_score(const void *x, const void *y) { const Found *a = x, *b = y; if (a->score != b->score) return a->score - b->score; int c = strcmp(a->n->file->path, b->n->file->path); return c ? c : a->n->start < b->n->start ? -1 : a->n->start > b->n->start; }
static void find_symbols(Node *in, const char *want, Found **v, int *n, int *cap) {
    for (Node *k = in->first; k; k = k->next) {
        int kind = symbol_kind(k); if (!kind && k->kind != N_EXTERN) continue;
        if (nlen(k) && kind != 8) { int s = fits_query(txt(k) + k->name, nlen(k), want); if (s >= 0) { if (*n == *cap) { *cap = *cap ? 2 * *cap : 256; *v = realloc(*v, sizeof(Found) * (size_t)*cap); if (!*v) abort(); } (*v)[(*n)++] = (Found){k, s}; } }
        if (k->kind == N_MOD || k->kind == N_IMPL || k->kind == N_TRAIT || k->kind == N_ENUM || k->kind == N_EXTERN) find_symbols(k, want, v, n, cap);
    }
}
static bool workspace_symbols(Ask *q) {
    const char *want = js_text(q->params, "query"); Found *v = NULL; int n = 0, cap = 0; if (!want) want = "";
    for (Project *p = lsp.projects; p; p = p->next) for (int i = 0; i < p->w.file_count; ++i) {
        LspFile *f = p->w.files[i]; bool before = false; if (f->bundled || !f->root || f->dirty) continue;
        for (Project *o = lsp.projects; o != p; o = o->next) before |= in_project(o, f);
        if (!before) find_symbols(f->root, want, &v, &n, &cap);
    }
    if (n) qsort(v, (size_t)n, sizeof(Found), by_score);
    sb_push_char(q->b, '['); StrBuf o = {0}; const Node *owner = NULL;  /* the name of what the one before is in, which often is the same */
    for (int i = 0; i < n && i < 256; ++i) {
        Node *k = v[i].n; if (i) sb_push_char(q->b, ','); sb_push_str(q->b, "{\"name\":"); js_put(q->b, txt(k) + k->name, nlen(k)); sb_printf(q->b, ",\"kind\":%d,\"location\":", symbol_kind(k)); put_location(q->b, k);
        Node *up = k->up; if (up == owner) {} else if (owner = up, o.len = 0, up && up->kind == N_IMPL && up->type) squeezed(&o, txt(up) + up->type->start, up->type->end - up->type->start); else if (up && nlen(up)) sb_push_len(&o, txt(up) + up->name, nlen(up)); else for (Project *p = lsp.projects; p && !o.len; p = p->next) if (in_project(p, k->file)) { Mod *m = world_mod_of(&p->w, k); if (m) mod_path(&o, m); }
        if (o.len) { sb_push_str(q->b, ",\"containerName\":"); js_put(q->b, o.data, o.len); } sb_push_char(q->b, '}');
    }
    sb_push_char(q->b, ']'); free(v); sb_free(&o); return true;
}

/* ---- colors ---- */
static const char *const color_names[] = {"namespace", "type", "struct", "enum", "interface", "typeParameter", "parameter", "variable", "property", "enumMember", "function", "method", "macro", "keyword", "comment", "string", "number", "operator", "decorator", "label", NULL};
enum { C_SPACE, C_TYPE, C_STRUCT, C_ENUM, C_TRAIT, C_TPARAM, C_PARAM, C_VAR, C_FIELD, C_CASE, C_FN, C_METHOD, C_MACRO, C_WORD, C_COMMENT, C_STRING, C_NUMBER, C_SIGN, C_DECO, C_LABEL };
static const char *const color_marks[] = {"declaration", "readonly", "static", "defaultLibrary", "mutable", "documentation", "async", NULL};
enum { M_DECL = 1, M_CONST = 2, M_STATIC = 4, M_LIB = 8, M_MUT = 16, M_DOC = 32, M_ASYNC = 64 };
typedef struct Color { uint32_t from, to; int kind, marks; } Color;
typedef struct Kept { const char *name; size_t len; bool type; int kind, marks; } Kept;
typedef struct Colors { Ask *q; Color *v; int n, cap; uint32_t from, to; Kept *kept; } Colors;
enum { KEPT = 4096 };
static void color(Colors *c, uint32_t from, uint32_t to, int kind, int marks) {
    if (kind < 0 || from >= to) return;
    if (c->n == c->cap) { c->cap = c->cap ? 2 * c->cap : 1024; c->v = realloc(c->v, sizeof(Color) * (size_t)c->cap); if (!c->v) abort(); }
    c->v[c->n++] = (Color){from, to, kind, marks};
}
static int color_of(const Meaning *m, int *marks) {
    if (m->mod) return C_SPACE;
    const Node *d = m->def; if (!d) return !m->builtin ? -1 : !strncmp(m->builtin, "std", 3) ? C_SPACE : !strcmp(m->builtin, "macro") ? C_MACRO : !strcmp(m->builtin, "result") ? C_VAR : !strcmp(m->builtin, "word") || !strcmp(m->builtin, "part") ? -1 : (*marks |= M_LIB, C_TYPE);
    if (d->file->library) *marks |= M_LIB;
    switch (d->kind) {
    case N_FN: if (d->is_async) *marks |= M_ASYNC; return d->up && (d->up->kind == N_IMPL || d->up->kind == N_TRAIT) ? C_METHOD : C_FN;
    case N_STRUCT: return C_STRUCT; case N_ENUM: return C_ENUM; case N_TRAIT: return C_TRAIT; case N_ALIAS: return C_TYPE; case N_GENERIC: return d->type ? C_VAR : C_TPARAM; case N_VARIANT: return C_CASE; case N_FIELD: return C_FIELD; case N_MACRO: return C_MACRO; case N_MOD: return C_SPACE;
    case N_CONST: *marks |= M_CONST; return C_VAR; case N_STATIC: *marks |= M_STATIC; return C_VAR;
    case N_PARAM: return C_PARAM;
    case N_NAME: { if (d->is_mut) *marks |= M_MUT; const Node *u = d->up; while (u && u->kind >= N_NAME && u->kind <= N_PLIT) u = u->up; return u && u->kind == N_PARAM ? C_PARAM : C_VAR; }
    default: return -1;
    }
}
static void color_path(Colors *c, Node *p) {
    int i = 0; bool one = p->first == p->last;
    for (Node *g = p->first; g; g = g->next) {
        if (!nlen(g)) continue;
        int marks = 0, kind; const char *s = txt(g) + g->name; size_t len = nlen(g);
        if ((len == 4 && (!memcmp(s, "self", 4) || !memcmp(s, "Self", 4))) || (len == 5 && (!memcmp(s, "super", 5) || !memcmp(s, "crate", 5)))) { ++i; color(c, g->name, g->name_end, C_WORD, 0); continue; }
        /* An item means the same everywhere in a file; only a name of a function has to be looked for each time. */
        bool type = !one || names_wants_type(p); Kept *k = one && p->up && p->up->kind != N_INVOKE ? &c->kept[(hashed(s, len) + type) % KEPT] : NULL;
        Meaning m = {0};
        if (k && k->name && k->len == len && !memcmp(k->name, s, len) && k->type == type) { kind = k->kind; marks = k->marks; }
        else {
            m = names_of(fresh(c->q), p, i); kind = color_of(&m, &marks);
            const Node *d = m.def; bool whole = d && is_item(d) && d->up && d->up->kind == N_FILE; if (k && whole && len > 1 && !node_fn(g)) *k = (Kept){s, len, type, kind, marks};
        }
        color(c, g->name, g->name_end, kind, marks); ++i;
    }
}
static void color_tree(Colors *c, Node *n) {
    if (n->end < c->from || n->start > c->to) return;
    if (n->unread) lsp_read_body(n->file, n);
    int marks = M_DECL;
    switch (n->kind) {
    case N_PATH: color_path(c, n); break;
    case N_METHOD: color(c, n->name, n->name_end, C_METHOD, 0); break;
    case N_GET: if (nlen(n) && !isdigit((unsigned char)txt(n)[n->name])) color(c, n->name, n->name_end, C_FIELD, 0); break;
    case N_INIT: case N_PFIELD: if (!n->star) color(c, n->name, n->name_end, C_FIELD, 0); break;
    case N_NAME: { Node *where; uint32_t a, b; Meaning m = {0}; const char *s = txt(n) + n->name; if (*s >= 'A' && *s <= 'Z') m = names_at(fresh(c->q), n->file, n->name, &where, &a, &b); else m.def = n; if (m.def != n) marks = 0; int k = color_of(&m, &marks); color(c, n->name, n->name_end, k, marks); break; }
    case N_CLAUSE: case N_AWAIT: color(c, n->name, n->name_end, C_WORD, 0); break;
    case N_BIND: color(c, n->name, n->name_end, C_TYPE, 0); break;
    case N_USE: if (n->by_ref && n->on && nlen(n)) { Meaning m = names_of(fresh(c->q), n->on, -1); color(c, n->name, n->name_end, color_of(&m, &marks), marks); } break;
    case N_PARAM: if (n->self) color(c, n->name, n->name_end, C_WORD, 0); break;
    case N_FN: case N_STRUCT: case N_ENUM: case N_TRAIT: case N_CONST: case N_STATIC: case N_ALIAS: case N_MOD: case N_MACRO: case N_VARIANT: case N_FIELD: case N_GENERIC: if (nlen(n)) { Meaning m = {.def = n}; int k = color_of(&m, &marks); color(c, n->name, n->name_end, k, marks); } break;
    default: break;
    }
    for (Node *k = n->first; k; k = k->next) color_tree(c, k);
}
static int by_from(const void *x, const void *y) { const Color *a = x, *b = y; return a->from != b->from ? (a->from < b->from ? -1 : 1) : a->to < b->to ? 1 : a->to > b->to ? -1 : 0; }
typedef struct Pen { StrBuf *b; LspFile *f; int line; uint32_t at, line_from; int n; int last_line; uint32_t last_char; } Pen;
static uint32_t units(const char *s, uint32_t from, uint32_t to) { if (lsp.utf8) return to - from; uint32_t n = 0; for (uint32_t i = from; i < to; ++i) { unsigned char c = (unsigned char)s[i]; if ((c & 0xc0) != 0x80) n += c >= 0xf0 ? 2 : 1; } return n; }
static void draw(Pen *p, uint32_t from, uint32_t to, int kind, int marks) {  /* a piece for each line */
    const char *s = p->f->text;
    while (from < to) {
        while (p->line + 1 < p->f->line_count && p->f->lines[p->line + 1] <= from) ++p->line;
        uint32_t end = p->line + 1 < p->f->line_count && p->f->lines[p->line + 1] < to ? p->f->lines[p->line + 1] : to, stop = end;
        while (stop > from && (s[stop - 1] == '\n' || s[stop - 1] == '\r')) --stop;
        if (stop > from) {
            uint32_t c = units(s, p->f->lines[p->line], from), len = units(s, from, stop);
            sb_printf(p->b, "%s%d,%u,%u,%d,%d", p->n++ ? "," : "", p->line - p->last_line, p->line == p->last_line ? c - p->last_char : c, len, kind, marks); p->last_line = p->line; p->last_char = c;
        }
        from = end;
    }
}
static bool colors(Ask *q) {
    Colors c = {.q = q, .from = 0, .to = q->f->len}; const Js *range = js_get(q->params, "range"); LspFile *f = q->f;
    if (range) { c.from = offset_at(f, js_int(range, "start.line", 0), js_int(range, "start.character", 0)); c.to = offset_at(f, js_int(range, "end.line", 0), js_int(range, "end.character", 0)); }
    c.kept = calloc(KEPT, sizeof(Kept)); if (!c.kept) abort();
    color_tree(&c, f->root); if (c.n) qsort(c.v, (size_t)c.n, sizeof(Color), by_from);
    Toks t = {0}; lsp_scan(f->text, 0, f->len, true, &t); int k = 0; bool attribute = false; int deep = 0; offset_at(f, 0, 0);
    sb_push_str(q->b, "{\"data\":["); Pen pen = {.b = q->b, .f = f};
    static const char *const more[] = {"requires", "ensures", "invariant", "async", "await", "move", "dyn", "union", "macro_rules", "ghost", NULL};
    for (int i = 0; i < t.n; ++i) {
        Tok x = t.v[i]; int kind = -1, marks = 0; const char *s = f->text + x.start; size_t len = x.end - x.start;
        if (x.kind == TOK_HASH && i + 1 < t.n && (t.v[i + 1].kind == TOK_LBRACKET || t.v[i + 1].kind == TOK_BANG)) { attribute = true; deep = 0; }
        if (attribute) { if (x.kind == TOK_LBRACKET) ++deep; if (x.kind == TOK_RBRACKET && !--deep) attribute = false; }
        while (k < c.n && c.v[k].to <= x.start) ++k;
        bool said = k < c.n && c.v[k].from == x.start && c.v[k].to == x.end;
        if (x.end <= c.from || x.start >= c.to) continue;
        if ((int)x.kind >= TOK_COMMENT) { kind = C_COMMENT; marks = (int)x.kind > TOK_COMMENT ? M_DOC : 0; }
        else if (said) { kind = c.v[k].kind; marks = c.v[k].marks; }
        else if (x.kind == TOK_STR_LIT) {  /* a text with variables in it */
            uint32_t at = x.start; int m = k; for (; m < c.n && c.v[m].from < x.end; ++m) if (c.v[m].from >= at) { draw(&pen, at, c.v[m].from, C_STRING, 0); draw(&pen, c.v[m].from, c.v[m].to, c.v[m].kind, c.v[m].marks); at = c.v[m].to; }
            draw(&pen, at, x.end, C_STRING, 0); continue;
        }
        else if (x.kind == TOK_CHAR_LIT) kind = C_STRING; else if (x.kind == TOK_INT_LIT || x.kind == TOK_FLOAT_LIT) kind = C_NUMBER; else if (x.kind == TOK_LABEL) kind = C_LABEL;
        else if (x.kind == TOK_IDENT) { if (attribute && deep == 1 && i && t.v[i - 1].kind == TOK_LBRACKET) kind = C_DECO; else for (int w = 0; more[w]; ++w) if (strlen(more[w]) == len && !memcmp(more[w], s, len)) kind = C_WORD; }
        else if (isalpha((unsigned char)*s)) kind = C_WORD;
        else if (len && !strchr("(){}[],;:.#$@", *s)) kind = C_SIGN;
        if (kind >= 0) draw(&pen, x.start, x.end, kind, marks);
    }
    sb_push_str(q->b, "]}"); free(t.v); free(c.v); free(c.kept); return true;
}

/* ---- hints ---- */
static void hints_in(Ask *q, Node *n, uint32_t from, uint32_t to, int *count) {
    if (n->end < from || n->start > to) return;
    if (n->unread) lsp_read_body(n->file, n);
    if (n->kind == N_NAME && nlen(n) && txt(n)[n->name] != '_') {
        Node *in = n; while (in->up && in->kind >= N_NAME && in->kind <= N_PLIT) in = in->up;
        bool wanted = (in->kind == N_LET && !in->type && !(in->on == n && in->value && in->value->kind == N_STRUCTLIT)) || (in->kind == N_PARAM && !in->type && in->up && in->up->kind == N_CLOSURE) || in->kind == N_FOR;
        const char *t = wanted ? names_said(n->file, n->start, n->end) : NULL;
        if (t && strcmp(t, "()")) {
            char *show = names_plain(q->a, t); StrBuf l = {0}; sb_push_str(&l, ": "); sb_push_str(&l, show); bool cut = l.len > 48; if (cut) { l.len = 45; while (((unsigned char)l.data[l.len] & 0xc0) == 0x80) --l.len; sb_push_str(&l, "..."); }
            if ((*count)++) sb_push_char(q->b, ',');
            sb_push_str(q->b, "{\"position\":"); put_position(q->b, n->file, n->name_end); sb_push_str(q->b, ",\"label\":"); js_put(q->b, l.data, l.len); sb_push_str(q->b, ",\"kind\":1");
            if (cut) { sb_push_str(q->b, ",\"tooltip\":"); js_str(q->b, show); }
            if (in->kind == N_LET && in->on == n && !strstr(show, "impl ") && !strchr(show, '_')) { sb_push_str(q->b, ",\"textEdits\":[{\"range\":"); put_range(q->b, n->file, n->name_end, n->name_end); sb_push_str(q->b, ",\"newText\":"); StrBuf e = {0}; sb_printf(&e, ": %s", show); js_put(q->b, e.data, e.len); sb_free(&e); sb_push_str(q->b, "}]"); }
            sb_push_char(q->b, '}'); sb_free(&l);
        }
    }
    for (Node *k = n->first; k; k = k->next) hints_in(q, k, from, to, count);
}
static bool hints(Ask *q) {
    uint32_t from = offset_at(q->f, js_int(q->params, "range.start.line", 0), js_int(q->params, "range.start.character", 0)), to = offset_at(q->f, js_int(q->params, "range.end.line", INT32_MAX), js_int(q->params, "range.end.character", 0)); int n = 0;
    sb_push_char(q->b, '['); hints_in(q, q->f->root, from, to, &n); sb_push_char(q->b, ']'); return true;
}

/* ---- format, fold, select ---- */
static void format_work(void *at, StrBuf *out) { LspFile *f = at; StrBuf b = {0}; if (!clack_format_text(f->path, f->text, f->len, &b)) _Exit(1); sb_push_len(out, b.data ? b.data : "", b.len); }
static bool formatting(Ask *q) {
    LspFile *f = q->f; StrBuf b = {0}; if (!look_aside(format_work, f, 3000, &b)) { sb_free(&b); lsp_note(2, "clack: not formatted: the text cannot be read as a program yet"); return nothing_there(q); }
    uint32_t a = 0, x = f->len, y = (uint32_t)b.len; 
    while (a < x && a < y && f->text[a] == b.data[a]) ++a;
    while (a && f->text[a - 1] != '\n') --a;  /* whole lines */
    while (x > a && y > a && f->text[x - 1] == b.data[y - 1]) { --x; --y; }
    while (x < f->len && x && y && f->text[x - 1] != '\n') { ++x; ++y; }
    sb_push_char(q->b, '['); if (a < x || a < y) { sb_push_str(q->b, "{\"range\":"); put_range(q->b, f, a, x); sb_push_str(q->b, ",\"newText\":"); js_put(q->b, b.data + a, y - a); sb_push_char(q->b, '}'); }
    sb_push_char(q->b, ']'); sb_free(&b); return true;
}
static int line_of(LspFile *f, uint32_t at) { int lo = 0, hi = f->line_count; while (hi - lo > 1) { int m = (lo + hi) / 2; if (f->lines[m] <= at) lo = m; else hi = m; } return lo; }
static void fold(StrBuf *b, int *n, int from, int to, const char *kind) { sb_printf(b, "%s{\"startLine\":%d,\"endLine\":%d", (*n)++ ? "," : "", from, to); if (*kind) sb_printf(b, ",\"kind\":\"%s\"", kind); sb_push_char(b, '}'); }
static bool folding(Ask *q) {
    LspFile *f = q->f; Toks t = {0}; lsp_scan(f->text, 0, f->len, true, &t); offset_at(f, 0, 0); int n = 0, deep = 0, most = 64, taken_line = -1, line = 0; int *open = malloc(sizeof(int) * (size_t)most); if (!open) abort();
    sb_push_char(q->b, '[');
    for (int i = 0; i < t.n; ++i) {
        TokenKind k = t.v[i].kind; while (line + 1 < f->line_count && f->lines[line + 1] <= t.v[i].start) ++line;
        if ((int)k >= TOK_COMMENT) {
            int last = line_of(f, t.v[i].end), j = i;
            if (f->text[t.v[i].start + 1] == '/') while (j + 1 < t.n && (int)t.v[j + 1].kind >= TOK_COMMENT && f->text[t.v[j + 1].start + 1] == '/' && line_of(f, t.v[j + 1].start) == last + 1) { ++j; ++last; }
            if (last > line) fold(q->b, &n, line, last, "comment");
            i = j; continue;
        }
        if (k == TOK_LBRACE || k == TOK_LPAREN || k == TOK_LBRACKET) { if (deep == most) { most *= 2; open = realloc(open, sizeof(int) * (size_t)most); if (!open) abort(); } open[deep++] = i; continue; }
        if (k == TOK_RBRACE || k == TOK_RPAREN || k == TOK_RBRACKET) {
            TokenKind want = k == TOK_RBRACE ? TOK_LBRACE : k == TOK_RPAREN ? TOK_LPAREN : TOK_LBRACKET; int at = deep - 1; while (at >= 0 && t.v[open[at]].kind != want) --at;
            if (at < 0) continue;
            deep = at; int from = line_of(f, t.v[open[at]].start); if (line - 1 > from && from != taken_line) { fold(q->b, &n, from, line - 1, ""); taken_line = from; }
        }
    }
    for (Node *k = f->root->first; k; ) { if (k->kind != N_USE) { k = k->next; continue; } Node *last = k; while (last->next && last->next->kind == N_USE && line_of(f, last->next->start) <= line_of(f, last->end) + 1) last = last->next; int a = line_of(f, k->start), b = line_of(f, last->end ? last->end - 1 : 0); if (b > a) fold(q->b, &n, a, b, "imports"); k = last->next; }
    sb_push_char(q->b, ']'); free(t.v); free(open); return true;
}
static bool selection(Ask *q) {
    const Js *all = js_get(q->params, "positions"); int n = 0; sb_push_char(q->b, '[');
    for (const Js *p = all ? all->first : NULL; p; p = p->next) {
        uint32_t at = offset_at(q->f, js_int(p, "line", 0), js_int(p, "character", 0)); if (n++) sb_push_char(q->b, ',');
        uint32_t a = at, b = at; int deep = 0; while (a && word_char(q->f->text[a - 1])) --a; while (b < q->f->len && word_char(q->f->text[b])) ++b;
        sb_push_str(q->b, "{\"range\":"); put_range(q->b, q->f, a, b);
        for (Node *k = lsp_at(q->f, at); k; k = k->up) { if (k->start > a || k->end < b || (k->start == a && k->end == b)) continue; a = k->start; b = k->end; sb_push_str(q->b, ",\"parent\":{\"range\":"); put_range(q->b, q->f, a, b); ++deep; }
        while (deep-- >= 0) sb_push_char(q->b, '}');
    }
    sb_push_char(q->b, ']'); return true;
}

/* ---- actions ---- */
typedef struct Actions { Ask *q; int n; const Js *asked; const Said *d; } Actions;
static void put_action(Actions *x, const char *title, LspFile *f, uint32_t from, uint32_t to, const char *text, size_t len, bool best, const char *import) {
    StrBuf *b = x->q->b; if (x->n++) sb_push_char(b, ',');
    sb_push_str(b, "{\"title\":"); js_str(b, title); sb_push_str(b, ",\"kind\":\"quickfix\"");
    if (best) sb_push_str(b, ",\"isPreferred\":true");
    int n = 0; if (x->d) for (const Js *d = x->asked ? x->asked->first : NULL; d; d = d->next) { const char *m = js_text(d, "message"); if (m && !strncmp(m, x->d->message, strlen(x->d->message)) && offset_at(x->q->f, js_int(d, "range.start.line", 0), js_int(d, "range.start.character", 0)) == x->d->start) { sb_push_str(b, n++ ? "," : ",\"diagnostics\":["); js_write(b, d); } }
    if (n) sb_push_char(b, ']');
    sb_push_str(b, ",\"edit\":{\"changes\":{"); put_uri(b, f->path); sb_push_str(b, ":[");
    if (import) put_import(b, f, import); else { sb_push_str(b, "{\"range\":"); put_range(b, f, from, to); sb_push_str(b, ",\"newText\":"); js_put(b, text, len); sb_push_char(b, '}'); }
    sb_push_str(b, "]}}}");
}
static int distance(const char *a, size_t n, const char *b, size_t m) {  /* letters that are wrong, missing, too many or swapped */
    if (n > 60 || m > 60) return 99;
    int d[62][62];
    for (size_t i = 0; i <= n; ++i) d[i][0] = (int)i;
    for (size_t j = 0; j <= m; ++j) d[0][j] = (int)j;
    for (size_t i = 1; i <= n; ++i) for (size_t j = 1; j <= m; ++j) {
        int same = tolower((unsigned char)a[i - 1]) != tolower((unsigned char)b[j - 1]), v = d[i - 1][j - 1] + same; if (d[i - 1][j] + 1 < v) v = d[i - 1][j] + 1; if (d[i][j - 1] + 1 < v) v = d[i][j - 1] + 1;
        if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] && d[i - 2][j - 2] + 1 < v) v = d[i - 2][j - 2] + 1;
        d[i][j] = v;
    }
    return d[n][m];
}
/* The wrong name that a diagnostic is about: the note has it, or the message in its last quotes. */
static bool wrong_name(Ask *q, const Said *d, uint32_t *from, uint32_t *to) {
    const char *s = d->note; size_t n = strlen(s); bool plain = n > 0; for (size_t i = 0; i < n; ++i) plain &= word_char(s[i]);
    if (!plain) { const char *e = strrchr(d->message, '`'), *b = e; while (b > d->message && b[-1] != '`') --b; if (!e || b == d->message) return false; s = b; n = (size_t)(e - b); }
    const char *cut = s; for (const char *c = s; c < s + n; ++c) if (*c == ':') cut = c + 1;
    n -= (size_t)(cut - s); s = cut; Toks t = {0}; bool hit = false; lsp_scan(q->f->text, d->start, d->end, false, &t);
    for (int i = 0; i < t.n; ++i) if (t.v[i].kind == TOK_IDENT && t.v[i].end - t.v[i].start == n && !memcmp(q->f->text + t.v[i].start, s, n)) { *from = t.v[i].start; *to = t.v[i].end; hit = true; if (!(i && t.v[i - 1].kind == TOK_DOT)) break; }
    free(t.v); return hit && n;
}
typedef struct Wanted { const char *name; size_t len; Actions *x; const char *found[4]; int n; Mod *own; } Wanted;
static void import_of(void *at, const char *path, Node *def) { Wanted *w = at; const char *cut = strrchr(path, ':'); (void)def; if (!cut || strlen(cut + 1) != w->len || memcmp(cut + 1, w->name, w->len) || w->n == 4) return; w->found[w->n++] = path; }
static void nearest(Actions *x, uint32_t from, uint32_t to) {
    Ask *q = x->q; const char *s = q->f->text + from; size_t len = to - from; Items l = {0}; bool members; gather(q, &l, from, to, &members);
    uint32_t b = from; while (b && isspace((unsigned char)q->f->text[b - 1])) --b;
    bool under_ = b > 1 && q->f->text[b - 1] == ':' && q->f->text[b - 2] == ':', call = q->f->text[to] == '('; const char *hint = strstr(x->d->note, "Did you mean `");
    if (!members && !under_) {
        Wanted w = {s, len, x, {0}, 0, NULL}; names_library(import_of, &w);
        for (int i = 0; i < w.n; ++i) if (strchr(w.found[i], ':')) { char *t = say(q, "Add `use %s;`%s", w.found[i], ""); put_action(x, t, q->f, 0, 0, NULL, 0, w.n == 1, w.found[i]); }
        Items far = {0}; far.q = q; if (q->p->w.mods) each_far(&far, q->p->w.mods, world_mod_of(&q->p->w, q->f->root), 0);
        for (int i = 0; i < far.n; ++i) if (far.v[i].len == len && !memcmp(far.v[i].name, s, len) && far.v[i].import) put_action(x, say(q, "Add `use %s;`%s", far.v[i].import, ""), q->f, 0, 0, NULL, 0, true, far.v[i].import);
        free(far.v); free(far.at);
        if (q->p->w.mods) each_far(&l, q->p->w.mods, world_mod_of(&q->p->w, q->f->root), 0);
        for (int i = 0; preludes[i] && !(l.types && i > 30); ++i) add_item(&l, preludes[i], strlen(preludes[i]), NULL, NULL, 5);
        for (int i = 0; plains[i] && l.types; ++i) add_item(&l, plains[i], strlen(plains[i]), NULL, NULL, 3);
    }
    int most = (int)(len + 1) / 3; if (most < 1) most = 1; if (most > 4) most = 4;
    const char *told = NULL; size_t told_len = 0; if (hint) { told = hint + 14; told_len = strcspn(told, "`"); char *n = arena_strndup(q->a, told, told_len); put_action(x, say(q, "Change to `%s`%s", n, ""), q->f, from, to, n, told_len, true, NULL); }
    const Offer *near[3]; int far_[3], count = 0;
    for (int i = 0; i < l.n; ++i) {
        const Offer *it = &l.v[i]; const Node *d = it->def; if (it->kind == 14 || (it->len == len && !memcmp(it->name, s, len)) || (told && told_len == it->len && !memcmp(told, it->name, told_len))) continue;
        if (!l.types && !members && d && (d->kind == N_STRUCT ? !d->star && q->f->text[to] != '{' && q->f->text[to] != ':' && q->f->text[to + (to < q->f->len)] != '{' : d->kind == N_TRAIT || d->kind == N_FIELD)) continue;
        if (call && d && (d->kind == N_CONST || d->kind == N_ENUM)) continue;
        int k = distance(s, len, it->name, it->len) * 16 + (it->far > 15 ? 15 : it->far), at = count; if (k / 16 > most) continue;
        while (at && far_[at - 1] > k) --at;
        if (at == 3) continue;
        for (int m = count < 3 ? count : 2; m > at; --m) { near[m] = near[m - 1]; far_[m] = far_[m - 1]; }
        near[at] = it; far_[at] = k; if (count < 3) ++count;
    }
    for (int i = 0; i < count; ++i) { char *n = arena_strndup(q->a, near[i]->name, near[i]->len); bool sure = !i && !hint && far_[0] / 16 * 2 <= (int)len && (count < 2 || far_[1] > far_[0]); put_action(x, say(q, "Change to `%s`%s", n, ""), q->f, from, to, n, near[i]->len, sure, NULL); }
    free(l.v); free(l.at);
}
static const char *indent_at(Ask *q, uint32_t at) { const char *s = q->f->text; uint32_t b = at, e; while (b && s[b - 1] != '\n') --b; e = b; while (s[e] == ' ' || s[e] == '\t') ++e; return arena_strndup(q->a, s + b, e - b); }
static Node *node_from(LspFile *f, uint32_t from, uint32_t to, NodeKind k) { for (Node *n = lsp_at(f, from); n; n = n->up) if (n->kind == k && n->start == from && n->end <= to + 1) return n; for (Node *n = lsp_at(f, from); n; n = n->up) if (n->kind == k) return n; return NULL; }
/* Whether a pattern takes all there is, whatever is in it. */
static bool takes_all(Ask *q, Node *p) {
    if (!p) return true;
    switch (p->kind) {
    case N_NAME: if (p->on) return takes_all(q, p->on); return !(txt(p)[p->name] >= 'A' && txt(p)[p->name] <= 'Z');
    case N_PLIT: { const char *s = txt(p) + p->start; return p->end - p->start == 1 && *s == '_' ? true : p->op == TOK_DOTDOT && !p->first; }
    case N_PREF: return takes_all(q, p->on);
    case N_PTUPLE: for (Node *k = p->first; k; k = k->next) if (!takes_all(q, k)) return false; return true;
    case N_PCALL: case N_PSTRUCT: { Meaning m = names_of(fresh(q), p->on, -1); if (!m.def || m.def->kind != N_STRUCT) return false; for (Node *k = p->first; k; k = k->next) if (k != p->on && !takes_all(q, k->kind == N_PFIELD ? k->on : k)) return false; return true; }
    default: return false;
    }
}
static void covered(Ask *q, Node *p, Node *en, bool *done, bool *all, bool *yes, bool *no) {
    if (!p) return;
    if (p->kind == N_POR) { for (Node *k = p->first; k; k = k->next) covered(q, k, en, done, all, yes, no); return; }
    if (p->kind == N_PREF) { covered(q, p->on, en, done, all, yes, no); return; }
    if (takes_all(q, p)) { *all = true; return; }
    if (p->kind == N_PLIT) { if (p->op == TOK_TRUE) *yes = true; if (p->op == TOK_FALSE) *no = true; return; }
    Node *v = NULL; if (p->kind == N_NAME) { Node *w; uint32_t a, b; v = names_at(fresh(q), p->file, p->name, &w, &a, &b).def; } else if (p->kind == N_PCALL || p->kind == N_PSTRUCT) v = names_of(fresh(q), p->on, -1).def;
    if (!v || v->kind != N_VARIANT || v->up != en) return;
    for (Node *k = p->first; k; k = k->next) if (k != p->on && !takes_all(q, k->kind == N_PFIELD ? k->on : k)) return;
    int i = 0; for (Node *k = en->first; k; k = k->next) if (k->kind == N_VARIANT) { if (k == v && i < 1024) done[i] = true; ++i; }
}
static void missing_arms(Actions *x) {
    Ask *q = x->q; Node *m = node_from(q->f, x->d->start, x->d->end, N_MATCH); if (!m || q->f->text[m->end - 1] != '}') return;
    Type *t = names_type(fresh(q), m->on); while (t && t->kind == TK_REF) t = t->ret;
    Node *en = t && t->def && t->def->kind == N_ENUM ? t->def : NULL; bool *done = arena_alloc(q->a, 1025), all = false, yes = false, no = false; Node *last = NULL;
    if (!en) for (Node *a = m->first; a && !en; a = a->next) if (a->kind == N_ARM && a->on && (a->on->kind == N_PCALL || a->on->kind == N_PSTRUCT)) { Node *v = names_of(fresh(q), a->on->on, -1).def; if (v && v->kind == N_VARIANT) en = v->up; }
    for (Node *a = m->first; a; a = a->next) if (a->kind == N_ARM) { last = a; if (!a->value) covered(q, a->on, en, done, &all, &yes, &no); }
    StrBuf arms = {0}; const char *in = indent_at(q, m->start); int i = 0, count = 0;
    if (en) {
        size_t len = nlen(en); const char *name = txt(en) + en->name; bool bare = en->file->library; StrBuf pre = {0};
        if (!bare) { Meaning k = names_lookup(fresh(q), m, name, len, true); if (k.def != en) { Mod *mod = world_mod_of(&q->p->w, en); if (mod) { mod_path(&pre, mod); sb_push_str(&pre, "::"); } } sb_push_len(&pre, name, len); sb_push_str(&pre, "::"); }
        for (Node *v = en->first; v; v = v->next) {
            if (v->kind != N_VARIANT) continue;
            if (i++ < 1024 && done[i - 1]) continue;
            sb_printf(&arms, "%s    ", in); if (pre.len) sb_push_len(&arms, pre.data, pre.len); sb_push_len(&arms, txt(v) + v->name, nlen(v));
            if (v->star) { int k = 0; sb_push_char(&arms, '('); for (Node *f = v->first; f; f = f->next) if (f->kind == N_FIELD) sb_push_str(&arms, k++ ? ", _" : "_"); sb_push_char(&arms, ')'); } else if (v->inner_star) sb_push_str(&arms, " { .. }");
            sb_push_str(&arms, " => todo!(),\n"); ++count;
        }
        sb_free(&pre);
    } else if (t && t->name && !strcmp(t->name, "bool")) { if (!yes) { sb_printf(&arms, "%s    true => todo!(),\n", in); ++count; } if (!no) { sb_printf(&arms, "%s    false => todo!(),\n", in); ++count; } }
    if (!count) { sb_printf(&arms, "%s    _ => todo!(),\n", in); ++count; }
    uint32_t at = last ? last->end : m->end - 1; bool comma = false; if (!last) { while (at > m->start && isspace((unsigned char)q->f->text[at - 1])) --at; } else { uint32_t k = at; while (isspace((unsigned char)q->f->text[k])) ++k; if (q->f->text[k] == ',') at = k + 1; else comma = q->f->text[at - 1] != '}'; }
    StrBuf text = {0}; if (comma) sb_push_char(&text, ','); sb_push_char(&text, '\n'); sb_push_len(&text, arms.data, arms.len - 1);
    uint32_t end = at; while (end < m->end - 1 && isspace((unsigned char)q->f->text[end])) ++end;  /* the `}` goes on a line of its own */
    if (end == m->end - 1) { sb_push_char(&text, '\n'); sb_push_str(&text, in); } else end = at;
    put_action(x, count == 1 ? "Add the missing match arm" : "Add the missing match arms", q->f, at, end, text.data, text.len, true, NULL); sb_free(&text); sb_free(&arms);
}
static void missing_fields(Actions *x) {
    Ask *q = x->q; Node *s = node_from(q->f, x->d->start, x->d->end, N_STRUCTLIT); if (!s || q->f->text[s->end - 1] != '}') return;
    Node *d = names_of(fresh(q), s->on, -1).def; if (d && d->kind == N_ALIAS) d = def_of_type(names_type_of_def(fresh(q), d)); if (!d) return;
    StrBuf b = {0}; Node *last = NULL; int count = 0; for (Node *k = s->first; k; k = k->next) if (k->kind == N_INIT) last = k;
    for (Node *f = d->first; f; f = f->next) { if (f->kind != N_FIELD || f->star || !nlen(f)) continue; bool there = false; for (Node *k = s->first; k; k = k->next) there |= k->kind == N_INIT && named_as(k, txt(f) + f->name, nlen(f)); if (there) continue; if (count++ || last) sb_push_str(&b, ", "); sb_push_len(&b, txt(f) + f->name, nlen(f)); sb_push_str(&b, ": todo!()"); }
    if (!count) return;
    uint32_t at = last ? last->end : s->end - 1; if (!last) { while (q->f->text[at - 1] == ' ') --at; StrBuf w = {0}; sb_push_char(&w, ' '); sb_push_len(&w, b.data, b.len); sb_push_char(&w, ' '); sb_free(&b); b = w; put_action(x, "Add the missing fields", q->f, at, s->end - 1, b.data, b.len, true, NULL); }
    else put_action(x, count == 1 ? "Add the missing field" : "Add the missing fields", q->f, at, at, b.data, b.len, true, NULL);
    sb_free(&b);
}
static void missing_methods(Actions *x) {
    Ask *q = x->q; Node *im = node_from(q->f, x->d->start, x->d->end, N_IMPL), *t = im ? trait_of(q, im) : NULL; if (!t || q->f->text[im->end - 1] != '}') return;
    StrBuf b = {0}; const char *in = indent_at(q, im->start); int count = 0;
    for (Node *k = t->first; k; k = k->next) { if (k->kind != N_FN || k->body || member_of(im, k)) continue; sb_printf(&b, "%s    ", in); put_head(&b, k); sb_printf(&b, " {\n%s        todo!()\n%s    }\n", in, in); ++count; }
    if (!count) return;
    uint32_t at = im->end - 1; while (at > im->start && isspace((unsigned char)q->f->text[at - 1])) --at; StrBuf w = {0}; sb_push_char(&w, '\n'); sb_push_len(&w, b.data, b.len); sb_push_str(&w, in);
    put_action(x, count == 1 ? "Add the missing method" : "Add the missing methods", q->f, at, im->end - 1, w.data, w.len, true, NULL); sb_free(&b); sb_free(&w);
}
static void make_mutable(Actions *x) {
    Ask *q = x->q; Node *n = lsp_at(q->f, x->d->start); while (n && n->up && n->up->start == n->start && n->up->end <= x->d->end) n = n->up;
    while (n) { if (n->kind == N_ASSIGN || n->kind == N_GET || n->kind == N_INDEX || n->kind == N_METHOD || n->kind == N_PAREN || n->kind == N_UNARY) n = n->on; else break; }
    if (!n || n->kind != N_PATH || n->first != n->last) return;
    Node *d = names_of(fresh(q), n, -1).def; if (d && d->kind == N_PARAM && d->on) d = d->on;
    if (!d || d->kind != N_NAME || d->is_mut || d->file != q->f) return;
    put_action(x, say(q, "Make `%s` mutable%s", arena_strndup(q->a, txt(d) + d->name, nlen(d)), ""), d->file, d->name, d->name, "mut ", 4, true, NULL);
}
static bool actions(Ask *q) {
    LspFile *f = q->f; Actions x = {q, 0, js_get(q->params, "context.diagnostics"), NULL}; const Js *only = js_get(q->params, "context.only"); bool wanted = !only || only->kind != JS_ARRAY || !only->first;
    for (const Js *k = only ? only->first : NULL; k; k = k->next) wanted |= k->kind == JS_STRING && (!strcmp(k->text, "quickfix") || !*k->text);
    uint32_t from = offset_at(f, js_int(q->params, "range.start.line", 0), js_int(q->params, "range.start.character", 0)), to = offset_at(f, js_int(q->params, "range.end.line", 0), js_int(q->params, "range.end.character", 0));
    sb_push_char(q->b, '[');
    for (Project *p = lsp.projects; p && wanted; p = p->next) for (int i = 0; i < p->said_count && x.n < 40; ++i) {
        const Said *d = &p->said[i]; uint32_t a, b; if (p != q->p || strcmp(d->path, f->path) || d->start > to || d->end < from || d->end > f->len) continue;
        x.d = d;
        if (d->fix_path && !strcmp(d->fix_path, f->path) && d->fix_end <= f->len && d->fix_start <= d->fix_end) put_action(&x, *d->fix_message ? d->fix_message : "Apply the fix that the compiler names", f, d->fix_start, d->fix_end, d->fix_text, strlen(d->fix_text), d->fix_applies, NULL);
        if (!strcmp(d->code, "CL3004")) missing_arms(&x);
        else if (!strcmp(d->message, "missing field")) missing_fields(&x);
        else if (strstr(d->message, "of the trait") && strstr(d->message, "is missing")) missing_methods(&x);
        else if (!strcmp(d->code, "CL3008")) make_mutable(&x);
        else if ((!strcmp(d->code, "CL3003") || !strcmp(d->code, "CL3005") || !strcmp(d->code, "CL3007") || !strcmp(d->code, "CL3009")) && wrong_name(q, d, &a, &b)) nearest(&x, a, b);
    }
    sb_push_char(q->b, ']'); return true;
}

/* ---- which answer ---- */
void lsp_abilities(StrBuf *b) {
    sb_push_str(b, "\"textDocumentSync\":{\"openClose\":true,\"change\":2,\"save\":{\"includeText\":false}},\"hoverProvider\":true,\"definitionProvider\":true,\"declarationProvider\":true,\"typeDefinitionProvider\":true,\"implementationProvider\":true,\"referencesProvider\":true,\"documentHighlightProvider\":true,"
        "\"renameProvider\":{\"prepareProvider\":true},\"completionProvider\":{\"triggerCharacters\":[\".\",\":\",\"{\"],\"resolveProvider\":true},\"signatureHelpProvider\":{\"triggerCharacters\":[\"(\",\",\"]},\"documentSymbolProvider\":true,\"workspaceSymbolProvider\":true,"
        "\"inlayHintProvider\":true,\"documentFormattingProvider\":true,\"foldingRangeProvider\":true,\"selectionRangeProvider\":true,\"codeActionProvider\":{\"codeActionKinds\":[\"quickfix\"]},\"workspace\":{\"workspaceFolders\":{\"supported\":true,\"changeNotifications\":true}},\"semanticTokensProvider\":{\"legend\":{\"tokenTypes\":[");
    for (int i = 0; color_names[i]; ++i) sb_printf(b, "%s\"%s\"", i ? "," : "", color_names[i]);
    sb_push_str(b, "],\"tokenModifiers\":["); for (int i = 0; color_marks[i]; ++i) sb_printf(b, "%s\"%s\"", i ? "," : "", color_marks[i]);
    sb_push_str(b, "]},\"full\":true,\"range\":true}");
}
static bool define(Ask *q) { return definition(q, false); }
static bool declare(Ask *q) { return definition(q, true); }
bool lsp_ask(const char *method, const Js *params, Arena *a, StrBuf *out, int *code, const char **why) {
    static const struct { const char *name; bool (*f)(Ask *); int needs; } all[] = {  /* 0: nothing, 1: a document, 2: and a place in it */
        {"textDocument/hover", hover, 2}, {"textDocument/definition", define, 2}, {"textDocument/declaration", declare, 2}, {"textDocument/typeDefinition", type_definition, 2}, {"textDocument/implementation", implementation, 2},
        {"textDocument/references", references, 2}, {"textDocument/documentHighlight", highlight, 2}, {"textDocument/prepareRename", prepare_rename, 2}, {"textDocument/rename", rename_it, 2},
        {"textDocument/completion", completion, 2}, {"completionItem/resolve", resolve_item, 0}, {"textDocument/signatureHelp", signature, 2}, {"textDocument/documentSymbol", document_symbols, 1}, {"workspace/symbol", workspace_symbols, 0},
        {"textDocument/semanticTokens/full", colors, 1}, {"textDocument/semanticTokens/range", colors, 1}, {"textDocument/inlayHint", hints, 1}, {"textDocument/formatting", formatting, 1}, {"textDocument/foldingRange", folding, 1},
        {"textDocument/selectionRange", selection, 1}, {"textDocument/codeAction", actions, 1}};
    for (size_t i = 0; i < sizeof(all) / sizeof(*all); ++i) {
        if (strcmp(all[i].name, method)) continue;
        Ask q = {.a = a, .b = out, .params = params, .code = code, .why = why}; q.s.a = a;
        if (all[i].needs) { q.f = lsp_document(params); if (!q.f) { *code = -32602; *why = "there is no such document"; return false; } q.p = project_of(q.f); q.s.w = &q.p->w; if (!q.f->root) return nothing_there(&q); }
        else for (Project *p = lsp.projects; p; p = p->next) if (p->w.stale) world_refresh(p);
        if (all[i].needs == 2) at_place(&q);
        names_keep(true); bool ok = all[i].f(&q); names_keep(false); return ok;
    }
    *why = NULL; return false;
}
#endif
