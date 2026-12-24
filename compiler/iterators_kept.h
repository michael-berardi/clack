/* Iterators that are kept: in a field, in a tuple, or behind a `&mut`. A list that is gone through where it stands is written out as a loop by
 * closures.c; what is handed to others in the middle of it is one of the iterators of the library, and std's names for them mean those. */
static const struct { const char *in, *name; int args; const char *is, *of; } kept_names[] = {
    {"str", "Chars", 0, "Chars__", NULL}, {"str", "Bytes", 0, "Taken__", "u8"}, {"str", "CharIndices", 0, "Taken__", "(usize,char)"},
    {"str", "Lines", 0, "Taken__", "&str"}, {"str", "SplitWhitespace", 0, "Taken__", "&str"}, {"str", "SplitAsciiWhitespace", 0, "Taken__", "&str"},
    {"str", "Split", 1, "Taken__", "&str"}, {"str", "SplitN", 1, "Taken__", "&str"}, {"str", "RSplit", 1, "Taken__", "&str"},
    {"slice", "Iter", 1, "Lent__", NULL}, {"slice", "IterMut", 1, "LentMut__", NULL}, {"vec", "IntoIter", 1, "Taken__", NULL}, {"vec", "Drain", 1, "Taken__", NULL},
    {"iter", "Peekable", 1, "Peekable", NULL}, {"iter", "Enumerate", 1, "Enumerate", NULL}, {"iter", "Rev", 1, "Rev", NULL}, {"iter", "Skip", 1, "Skip", NULL}, {"iter", "Take", 1, "Take", NULL},
    {"iter", "StepBy", 1, "StepBy", NULL}, {"iter", "Copied", 1, "Copied", NULL}, {"iter", "Cloned", 1, "Copied", NULL}, {"iter", "Chain", 2, "Chain", NULL}, {"iter", "Zip", 2, "Zip", NULL}};
enum { KEPT_NAMES = sizeof(kept_names) / sizeof(*kept_names) };
/* Whether `n` is a word of this `use` line: `std::str::{Chars, Lines}`. */
static bool has_word(const char *path, const char *n) {
    size_t len = strlen(n);
    for (const char *at = path; (at = strstr(at, n)); at += len) if ((at == path || !(isalnum((unsigned char)at[-1]) || at[-1] == '_')) && !(isalnum((unsigned char)at[len]) || at[len] == '_')) return true;
    return false;
}
static int kept_name(G *g, const T *t) {
    if (t->kind != TY_NAMED || !t->name) return -1;
    const char *n = t->name; bool whole = !strncmp(n, "std::", 5) || !strncmp(n, "core::", 6); if (whole) n = strstr(n, "::") + 2;
    const char *cut = strstr(n, "::"), *own = cut ? cut + 2 : n;
    for (int i = 0; i < KEPT_NAMES; ++i) {
        if (!eq(own, kept_names[i].name) || t->arg_count != kept_names[i].args) continue;
        size_t len = strlen(kept_names[i].in); if (cut && ((size_t)(cut - n) != len || strncmp(n, kept_names[i].in, len))) continue;
        if (whole) return i;
        bool ours = false; for (int k = 0; !cut && k < g->p->struct_count; ++k) ours |= eq(g->p->all_structs[k]->name, own) && !in_library(g, g->p->all_structs[k]);
        for (int k = 0; !ours && k < g->p->use_count; ++k) { const Item *u = g->p->all_uses[k]; if (u->use_path && (!strncmp(u->use_path, "std::", 5) || !strncmp(u->use_path, "core::", 6)) && has_word(u->use_path, kept_names[i].in) && (cut || has_word(u->use_path, own))) return i; }
    }
    return -1;
}
/* What an iterator of the library gives; NULL when that depends on a type parameter. */
static T *kept_item(G *g, T *t) {
    if (t->kind == TY_NAMED && t->name && eq(t->name, "Chars__")) return named(g, "char", 0, NULL, NULL);
    if (t->kind != TY_NAMED || !t->name || !t->arg_count) return NULL;
    if (eq(t->name, "Taken__")) return t->args[0];
    if (eq(t->name, "Lent__") || eq(t->name, "LentMut__")) return ref(g, t->args[0], eq(t->name, "LentMut__"));
    static const char *const same[] = {"Peekable", "Rev", "Skip", "Take", "StepBy", "Chain"}; T *a = kept_item(g, t->args[0]), *b;
    if (!a) return NULL;
    for (size_t i = 0; i < sizeof(same) / sizeof(*same); ++i) if (eq(t->name, same[i])) return a;
    if (eq(t->name, "Copied")) return a->kind == TY_REF ? a->inner : NULL;
    if (eq(t->name, "Enumerate")) return pair(g, named(g, "usize", 0, NULL, NULL), a);
    return eq(t->name, "Zip") && (b = kept_item(g, t->args[1])) ? pair(g, a, b) : NULL;
}
/* The library's type for one of std's. `kept`: it is in a field or behind a `&mut`; elsewhere what `iter()` and `into_iter()` give is the list. */
static void kept_type(G *g, T *t, bool kept) {
    if (!t) return;
    int i = kept_name(g, t); bool adapter = i >= 0 && eq(kept_names[i].in, "iter");
    if (i >= 0 && !adapter && !kept && !eq(kept_names[i].in, "str")) return;
    for (int k = 0; k < t->arg_count; ++k) kept_type(g, t->args[k], kept || adapter);
    if (t->inner) kept_type(g, t->inner, kept || (t->kind == TY_REF && t->is_mut));
    if (i < 0) return;
    t->name = (char *)kept_names[i].is;
    const char *of = kept_names[i].of;
    if (of) { T *item = *of == '&' ? ref(g, named(g, "str", 0, NULL, NULL), false) : *of == '(' ? pair(g, named(g, "usize", 0, NULL, NULL), named(g, "char", 0, NULL, NULL)) : named(g, of, 0, NULL, NULL); t->args = NULL; t->arg_count = 0; ADD(t->args, t->arg_count, item); }
    if (eq(t->name, "Peekable")) { T *item = kept_item(g, t->args[0]); if (item) { ADD(t->args, t->arg_count, item); return; } item = type(g, TY_ASSOC, NULL, t->args[0]); item->name = "Item"; item->of_trait = named(g, "Iterator", 0, NULL, NULL); item->span = t->span; ADD(t->args, t->arg_count, item); }
}
static void kept_params(G *g, Item *f) {  /* `mut it: slice::Iter<T>`: it is gone on with */
    for (int k = 0; f->kind == ITEM_FN && k < f->param_count; ++k) if (f->params[k].is_mut && !f->params[k].is_self) kept_type(g, f->params[k].type, true);
}
static void kept_types(G *g) {
    SemaProgram *p = g->p;
    for (int i = 0; i < p->struct_count; ++i) if (!in_library(g, p->all_structs[i])) for (int k = 0; k < p->all_structs[i]->field_count; ++k) kept_type(g, p->all_structs[i]->fields[k].type, true);
    for (int i = 0; i < p->enum_count; ++i) if (!in_library(g, p->all_enums[i])) for (int k = 0; k < p->all_enums[i]->variant_count; ++k) {
        EnumVariant *v = &p->all_enums[i]->variants[k];
        for (int j = 0; j < v->tuple_count; ++j) kept_type(g, v->tuple_types[j], true);
        for (int j = 0; j < v->struct_field_count; ++j) kept_type(g, v->struct_fields[j].type, true);
    }
    for (int i = 0; i < p->fn_count; ++i) if (!in_library(g, p->all_fns[i])) kept_params(g, p->all_fns[i]);
    for (int i = 0; i < p->impl_count; ++i) if (!in_library(g, p->all_impls[i])) for (int k = 0; k < p->all_impls[i]->method_count; ++k) kept_params(g, p->all_impls[i]->methods[k]);
    for (int i = 0; i < p->module_count; ++i) if (g->library_file < 0 || p->modules[i]->file_id != g->library_file) for (int k = 0; k < p->modules[i]->type_count; ++k) kept_type(g, p->modules[i]->types[k], false);
}
static bool kept_iterator(G *g, T *t) {
    t = resolve(t); if (!t || t->kind != TY_NAMED || !t->name || !type_item(g, t) || !in_library(g, type_item(g, t))) return false;
    for (int i = 0; i < KEPT_NAMES; ++i) if (eq(t->name, kept_names[i].is)) return true;
    return false;
}
/* `text.chars().peekable()`, or a list that has a name: gone through with `next` from where its steps start. */
static void by_steps(G *g, Expr *e) {
    Expr *from = e; while (goes_through(from) && !eq(name_of(from), "iter") && !eq(name_of(from), "iter_mut") && !eq(name_of(from), "into_iter")) from = callee(from);
    for (Expr *step = e; step != from; step = callee(step)) if (step->known) return;
    if (!from || (from == e && e->known)) return;
    T *t = infer(g, from, NULL), *on = from->kind == EXPR_METHOD_CALL && eq(name_of(from), "chars") && !from->arg_count ? resolve(callee(from)->known) : NULL;
    if (on && text(plain(on)) && element(plain(t))) {
        Expr *of = callee(from), *lent = on->kind == TY_REF ? of : unary(g, TOK_AMP, false, of); struct Site *s = from->site; *from = *call_expr(g, name_expr(g, "chars__", from->span), lent, from->span); from->site = s; infer(g, from, NULL);
    } else if (element(plain(t)) || is(plain(t), "Range")) one_by_one(g, from, t);
    if (from == e) e->known = NULL;
}
/* One that is made right here and goes into a tuple, an option or a list with others. `[1, 2].map(f)` is an array, and no iterator. */
static void part_by_steps(G *g, Expr *e) {
    if (!e || e->known || e->kind != EXPR_METHOD_CALL || !g->fn || in_library(g, g->fn)) return;
    Expr *from = e; while (goes_through(from) && !eq(name_of(from), "iter") && !eq(name_of(from), "iter_mut") && !eq(name_of(from), "into_iter")) from = callee(from);
    if (!from || from->kind != EXPR_METHOD_CALL || !callee(from) || names_thread_local(g, callee(from))) return;
    if (!goes_through(from)) infer(g, callee(from), NULL);  /* which tells whether it is a text that is cut */
    if (walks(g, from)) by_steps(g, e);
}
/* Whether the iterator with this name is lent on, `f(&mut it)`, or goes into a value with others. */
static bool lent_on(Expr *e, const char *n) {
    if (!e) return false;
    if (e->kind == EXPR_UNARY && e->op == TOK_AMP && e->is_mut_ref && operand(e)->kind == EXPR_IDENT && eq(name_of(operand(e)), n)) return true;
    bool call_ = e->kind == EXPR_METHOD_CALL;
    Expr *parts[] = {e->lhs, e->rhs, e->callee, e->cond, e->for_iter, e->tail_expr, e->then_branch, e->else_branch};
    for (int i = 0; i < 8; ++i) {
        bool seen = !parts[i]; for (int k = 0; k < i; ++k) seen |= parts[k] == parts[i];
        if (!seen && (call_ || parts[i] == e->for_iter) && parts[i]->kind == EXPR_UNARY && operand(parts[i])->kind == EXPR_IDENT) continue;  /* `for x in &mut it`, `(&mut it).take(2)` */
        if (!seen && lent_on(parts[i], n)) return true;
    }
    for (int i = 0; i < e->arg_count; ++i) if ((e->kind == EXPR_TUPLE && e->args[i]->kind == EXPR_IDENT && eq(name_of(e->args[i]), n)) || lent_on(e->args[i], n)) return true;
    for (int i = 0; i < e->field_count; ++i) if (lent_on(e->fields[i].value, n)) return true;
    for (int i = 0; i < e->stmt_count; ++i) if (lent_on(e->stmts[i]->let_init, n) || lent_on(e->stmts[i]->expr, n)) return true;
    for (int i = 0; i < e->arm_count; ++i) if (lent_on(e->arms[i].guard, n) || lent_on(e->arms[i].body, n)) return true;
    return false;
}
static void let_by_steps(G *g, Expr *in, int at) {
    Stmt *s = in->stmts[at]; Expr *e = s->let_init; if (!e || e->known || e->kind != EXPR_METHOD_CALL || !s->let_pat || s->let_pat->kind != PAT_IDENT || !g->fn || in_library(g, g->fn)) return;
    bool on = lent_on(in->tail_expr, s->let_pat->name); for (int i = at + 1; !on && i < in->stmt_count; ++i) on = lent_on(in->stmts[i]->let_init, s->let_pat->name) || lent_on(in->stmts[i]->expr, s->let_pat->name);
    if (!on) return;
    part_by_steps(g, e);
}
