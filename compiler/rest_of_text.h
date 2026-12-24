/* `let mut c = s.chars();` with `c.as_str()` further on: what is left is a part of s in Rust, and lasts as long as s does. Part of generic.c.
 *
 * The characters are kept as a list, which says nothing of where they came from. So the text gets a name of its own beside the list, and
 * `c.as_str()` is the end of that text which is as long as what is left in the list. What is taken from the back is cut off that text. */
enum { REST_LOOK = 1, REST_BACK = 2, REST_NO = 4 };
typedef struct Rest { const char *n, *of; bool change; Span at; } Rest;
static bool rest_binds(const Pattern *p, const char *n) {
    if (!p) return false;
    if (p->name && (p->kind == PAT_IDENT || p->kind == PAT_AT) && eq(p->name, n)) return true;
    for (int i = 0; i < p->sub_count; ++i) if (rest_binds(p->subpats[i], n)) return true;
    return false;
}
static bool rest_is(Expr *e, const char *n) { return e && e->kind == EXPR_IDENT && e->path_len < 2 && eq(name_of(e), n); }
static bool of_chars(Expr *e) { return e && e->kind == EXPR_METHOD_CALL && eq(name_of(e), "chars") && !e->arg_count && callee(e); }
static Expr *rest_bytes(G *g, const Rest *r, const char *ch, Span at) { return method_expr(g, name_expr(g, ch, at), "len_utf8", NULL, at); }
static Expr *rest_less(G *g, const Rest *r, Expr *by, Span at) {
    Expr *e = node(g, EXPR_BINARY, at); e->op = TOK_MINUS; e->lhs = method_expr(g, name_expr(g, r->of, at), "len", NULL, at); e->rhs = by; return e;
}
static Expr *rest_cut(G *g, const Rest *r, Expr *from, Expr *to, Span at) {
    Expr *cut = method_expr(g, name_expr(g, r->of, at), "slice", from, at); ADD(cut->args, cut->arg_count, to); cut->of_range = true;
    return unary(g, TOK_AMP, false, cut);
}
/* The text that `x.chars()` goes through, as a reference. */
static Expr *rest_text(G *g, Expr *x) {
    T *t = resolve(infer(g, x, NULL)); if (!text(plain(t))) return NULL;
    if (x->kind == EXPR_METHOD_CALL && x->of_range) return unary(g, TOK_AMP, false, x);
    if (t->kind == TY_REF) return x;
    return x->kind == EXPR_IDENT || x->kind == EXPR_FIELD || x->kind == EXPR_INDEX || x->kind == EXPR_PATH || (x->kind == EXPR_UNARY && x->op == TOK_STAR) ? method_expr(g, x, "as_str", NULL, x->span) : NULL;
}
static int rest_in(G *g, Expr *e, const Rest *r);
static int rest_stmts(G *g, Expr *e, int from, const Rest *r) {
    int u = 0;
    for (int i = from; i < e->stmt_count; ++i) {
        Stmt *s = e->stmts[i]; Expr *init = s->let_init; u |= rest_in(g, init, r) | rest_in(g, s->expr, r);
        if (!r->change && init && init->kind == EXPR_METHOD_CALL && eq(name_of(init), "clone") && rest_is(callee(init), r->n) && s->let_pat && s->let_pat->kind == PAT_IDENT && s->let_pat->name) {  /* and the rest of its copy */
            Rest copy = *r; copy.n = s->let_pat->name; u |= rest_stmts(g, e, i + 1, &copy) & REST_LOOK;
        }
        if (rest_binds(s->let_pat, r->n)) return u;
    }
    return u | rest_in(g, e->tail_expr, r);
}
/* What is done with the list of that name in e; with `change`, that is written so that the text goes along. */
static int rest_in(G *g, Expr *e, const Rest *r) {
    static const char *const back[] = {"nth_back", "rfind", "rposition", "rfold", "try_rfold", "rev", NULL};
    if (!e) return 0;
    int u = 0; Span at = e->span;
    if (e->kind == EXPR_ASSIGN && rest_is(e->lhs, r->n)) {
        if (e->op != TOK_EQ || !of_chars(e->rhs)) return REST_NO;
        u = rest_in(g, callee(e->rhs), r); if (!r->change) return u;
        Expr *text = method_expr(g, callee(e->rhs), "as_str", NULL, at), *set = node(g, EXPR_ASSIGN, at), *was = moved(g, e);
        set->op = TOK_EQ; set->lhs = name_expr(g, r->of, at); set->rhs = text; was->rhs = method_expr(g, name_expr(g, r->of, at), "chars", NULL, at);
        Stmt *one = NEW(Stmt), *two = NEW(Stmt); one->kind = two->kind = STMT_EXPR; one->span = two->span = at; one->has_semi = two->has_semi = true; one->expr = set; two->expr = was;
        e->kind = EXPR_BLOCK; e->span = at; ADD(e->stmts, e->stmt_count, one); ADD(e->stmts, e->stmt_count, two); return u;
    }
    if (e->kind == EXPR_METHOD_CALL && rest_is(callee(e), r->n)) {
        const char *n = name_of(e); for (int i = 0; back[i]; ++i) if (eq(n, back[i])) return REST_NO;
        if (eq(n, "as_str") && !e->arg_count) {
            if (!r->change) return REST_LOOK;
            Expr *each = node(g, EXPR_CLOSURE, at); Param p = {0}; p.name = "k__"; p.span = at; p.pat = NEW(Pattern); p.pat->kind = PAT_IDENT; p.pat->name = "k__"; p.pat->span = at;
            each->closure_params = arena_alloc(g->a, sizeof(Param)); each->closure_params[0] = p; each->closure_param_count = 1; each->rhs = rest_bytes(g, r, "k__", at);
            Expr *sum = method_expr(g, method_expr(g, method_expr(g, callee(e), "iter", NULL, at), "map", each, at), "sum", NULL, at);
            T *size = simple(g, "usize"); ADD(sum->targs, sum->targ_count, size);
            *e = *rest_cut(g, r, rest_less(g, r, sum, at), method_expr(g, name_expr(g, r->of, at), "len", NULL, at), at); return REST_LOOK;
        }
        if (eq(n, "next_back") && !e->arg_count) {
            if (!r->change) return REST_BACK;
            Expr *was = moved(g, e), *some = node(g, EXPR_BLOCK, at), *set = node(g, EXPR_ASSIGN, at), *zero = node(g, EXPR_INT, at); zero->num_suffix = "usize";
            set->op = TOK_EQ; set->lhs = name_expr(g, r->of, at); set->rhs = rest_cut(g, r, zero, rest_less(g, r, rest_bytes(g, r, "k__", at), at), at);
            Stmt *s = NEW(Stmt); s->kind = STMT_EXPR; s->span = at; s->has_semi = true; s->expr = set; ADD(some->stmts, some->stmt_count, s);
            some->tail_expr = call_expr(g, name_expr(g, "Some", at), name_expr(g, "k__", at), at);
            MatchArm got = {.pat = variant_pattern(g, "Some", "k__", at), .body = some, .span = at}, none = {.pat = variant_pattern(g, "None", NULL, at), .body = name_expr(g, "None", at), .span = at};
            e->kind = EXPR_MATCH; e->span = at; e->cond = was; ADD(e->arms, e->arm_count, got); ADD(e->arms, e->arm_count, none); return REST_BACK;
        }
        if (eq(n, "by_ref")) return 0;
    }
    if (e->kind == EXPR_METHOD_CALL && callee(e) && callee(e)->kind == EXPR_METHOD_CALL && eq(name_of(callee(e)), "by_ref") && rest_is(callee(callee(e)), r->n)) for (int i = 0; back[i]; ++i) if (eq(name_of(e), back[i])) return REST_NO;
    if (e->kind == EXPR_CLOSURE) for (int i = 0; i < e->closure_param_count; ++i) if (eq(e->closure_params[i].name, r->n) || rest_binds(e->closure_params[i].pat, r->n)) return 0;
    if (e->kind == EXPR_BLOCK) return rest_stmts(g, e, 0, r);
    bool own = e->kind == EXPR_FOR && eq(e->for_var, r->n);
    Expr *parts[] = {e->lhs, e->rhs, e->callee, e->cond, e->for_iter, own ? NULL : e->then_branch, e->else_branch, e->tail_expr};
    for (int i = 0; i < 8; ++i) { bool seen = false; for (int k = 0; k < i; ++k) seen |= parts[k] == parts[i]; if (!seen) u |= rest_in(g, parts[i], r); }
    for (int i = 0; i < e->arg_count; ++i) u |= rest_in(g, e->args[i], r);
    for (int i = 0; i < e->field_count; ++i) u |= rest_in(g, e->fields[i].value, r);
    for (int i = 0; i < e->arm_count; ++i) if (!rest_binds(e->arms[i].pat, r->n)) u |= rest_in(g, e->arms[i].guard, r) | rest_in(g, e->arms[i].body, r);
    return e->stmt_count ? u | rest_stmts(g, e, 0, r) : u;
}
static const char *rest_name(G *g, const char *n) { return fmt(g, "%s'text", n); }
/* The statement at `i` of the block gets one before it, where it is such a `let`. */
static bool keeps_text(G *g, Expr *e, int i) {
    Stmt *s = e->stmts[i]; Expr *init = s->let_init, *from = NULL; const Pattern *p = s->let_pat;
    if (!init || s->let_type || !p || p->kind != PAT_IDENT || p->by_ref || !p->name || init->kind != EXPR_METHOD_CALL || init->arg_count) return false;
    Rest r = {p->name, rest_name(g, p->name), false, s->span};
    if (!of_chars(init) && !(eq(name_of(init), "clone") && callee(init) && callee(init)->kind == EXPR_IDENT)) return false;
    if (of_chars(init) && rest_is(callee(init), r.of)) return false;  /* it has one already */
    int u = rest_stmts(g, e, i + 1, &r); if (!(u & REST_LOOK) || (u & REST_NO)) return false;
    if (of_chars(init)) { if (!(from = rest_text(g, callee(init)))) return false; }
    else {
        const char *other = rest_name(g, name_of(callee(init))); bool known = false; for (Env *v = g->env; v && !known; v = v->up) known = eq(v->name, other);
        if (!known) return false;
        from = name_expr(g, other, s->span);
    }
    r.change = true; rest_stmts(g, e, i + 1, &r);
    if (of_chars(init)) { Expr *c = method_expr(g, name_expr(g, r.of, init->span), "chars", NULL, init->span); s->let_init = c; }
    ADD(e->stmts, e->stmt_count, s); memmove(e->stmts + i + 1, e->stmts + i, (size_t)(e->stmt_count - 1 - i) * sizeof(*e->stmts));
    e->stmts[i] = let_stmt(g, r.of, true, from); e->stmts[i]->span = s->span; return true;
}
