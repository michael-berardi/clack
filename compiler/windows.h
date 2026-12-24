/* A part of a list that is changed where it is, as `&mut v[a..b]`, `v.chunks_mut(n)` and `v.split_at_mut(n)` give it. Part of parser.c.
 *
 * `let w = &mut v[a..b];` is `let all = &mut v; let mut cut = &all[a..b]; let w = &mut cut;`, where the last is marked `in_place`: what it
 * refers to is the part itself, a `&mut [T]`. The borrow checker sees that `cut` refers into v and that `w` does not outlive `cut`. */
static Expr *part_of_it(Parser *p, Expr *left, Expr *range);
static Expr *whole_number(Parser *p, int n, Span at) { Expr *e = node(p, EXPR_INT, at); e->int_val = n; return e; }
static Expr *of_two(Parser *p, TokenKind op, Expr *a, Expr *b, Span at) { Expr *e = node(p, EXPR_BINARY, at); e->op = op; e->lhs = a; e->rhs = b; return e; }
static Expr *lent_as(Parser *p, Expr *of, bool mut, Span at) { Expr *e = node(p, EXPR_UNARY, at); e->op = TOK_AMP; e->is_mut_ref = mut; e->rhs = of; return e; }
static Expr *length_of(Parser *p, char *n, Span at) { Expr *e = node(p, EXPR_METHOD_CALL, at); e->callee = named(p, n, at); e->method_name = e->str_val = "len"; return e; }
static void set_down(Parser *p, Expr *b, char *n, bool mut, Expr *init, Span at) { APPEND(p, b->stmts, b->stmt_count, let(p, plain_pattern(p, n, mut, at), init, at)); }
/* `&all[from..to]` gets a name in b, and what is given back is that part, to be changed. */
static Expr *window(Parser *p, Expr *b, char *all, Expr *from, Expr *to, Span at) {
    Expr *range = node(p, EXPR_RANGE, at); range->op = TOK_DOTDOT; range->lhs = from; range->rhs = to;
    char *cut = temporary(p, "cut");
    set_down(p, b, cut, true, lent_as(p, part_of_it(p, named(p, all, at), range), false, at), at);
    Expr *w = lent_as(p, named(p, cut, at), true, at); w->in_place = true; return w;
}
static Expr *receiver_of(Expr *e) { return e->callee ? e->callee : e->lhs; }
static bool to_a_part(const Expr *e) { return e && e->kind == EXPR_UNARY && e->op == TOK_AMP && e->is_mut_ref && e->of_range && e->rhs && e->rhs->of_range; }
/* `&mut x[a..b]` as a window; what it needs goes into b. */
static void open_window(Parser *p, Expr *b, Expr *e) {
    Expr *part = e->rhs; Span at = e->span; char *all = temporary(p, "all"); bool each = e->str_val != NULL;
    set_down(p, b, all, false, lent_as(p, receiver_of(part), true, at), at);
    Expr *w = window(p, b, all, part->args[0], part->arg_count > 1 ? part->args[1] : NULL, at);
    if (each) { e->kind = EXPR_METHOD_CALL; e->callee = w; e->method_name = "iter_mut"; e->rhs = NULL; e->op = 0; e->is_mut_ref = false; } else *e = *w;
    e->of_range = false;  /* no longer one of p->parts that nobody took */
}
/* The parts that a chain of methods starts from: `v[1..].iter_mut().zip(..)`. */
static bool open_windows(Parser *p, Expr *b, Expr *e) {
    bool any = false;
    for (; e; e = e->kind == EXPR_METHOD_CALL && !e->of_range ? receiver_of(e) : NULL) {
        if (to_a_part(e)) { open_window(p, b, e); return true; }
        if (e->kind == EXPR_METHOD_CALL && !strcmp(e->method_name, "zip") && e->arg_count == 1) any |= open_windows(p, b, e->args[0]);
    }
    return any;
}
typedef struct { Expr *call; Pattern *pat; } Chunks;
static bool in_pieces(const Expr *e) { return e && e->kind == EXPR_METHOD_CALL && e->arg_count == 1 && (!strcmp(e->method_name, "chunks_mut") || !strcmp(e->method_name, "chunks_exact_mut") || !strcmp(e->method_name, "rchunks_mut")); }
static Chunks chunks_in(Expr *e, Pattern *pat) {
    static const char *const same[] = {"skip", "take", "rev", "step_by", "into_iter", NULL};
    if (!e || e->kind != EXPR_METHOD_CALL || e->of_range) return (Chunks){0};
    if (in_pieces(e)) return (Chunks){e, pat};
    bool zip = !strcmp(e->method_name, "zip") && e->arg_count == 1, count = !strcmp(e->method_name, "enumerate");
    for (int i = 0; same[i]; ++i) if (!strcmp(e->method_name, same[i])) return chunks_in(receiver_of(e), pat);
    if ((!zip && !count) || pat->kind != PAT_TUPLE || pat->sub_count != 2) return (Chunks){0};
    Chunks c = chunks_in(receiver_of(e), pat->subpats[count]);
    return c.call || !zip ? c : chunks_in(e->args[0], pat->subpats[1]);
}
/* `for c in v.chunks_mut(n) { .. }` is `for i in 0..count { let mut cut = &all[i * n..i * n + n]; let c = &mut cut; .. }`, also behind `enumerate()`
 * and in a `zip`. NULL when the loop goes through nothing of the kind. */
static Expr *loop_in_windows(Parser *p, Expr *e, Pattern *apart) {
    Span at = e->span; Expr *b = node(p, EXPR_BLOCK, at), *body = node(p, EXPR_BLOCK, at); bool any = !(e->for_iter->kind == EXPR_UNARY) && open_windows(p, b, e->for_iter);
    Pattern *pat = apart ? apart : plain_pattern(p, e->for_var, false, at);
    for (Chunks c; (c = chunks_in(e->for_iter, pat)).call; any = true) {
        Expr *on = receiver_of(c.call); bool exact = !strcmp(c.call->method_name, "chunks_exact_mut"), back = *c.call->method_name == 'r';
        char *all = temporary(p, "all"), *size = temporary(p, "size"), *count = temporary(p, "count"), *i = temporary(p, "at"), *to = temporary(p, "to");
        if (on->of_range) { Expr *part = lent_as(p, on, true, at); part->of_range = true; open_window(p, b, part); set_down(p, b, all, false, part, at); }
        else set_down(p, b, all, false, lent_as(p, on, true, at), at);
        set_down(p, b, size, false, c.call->args[0], at);
        Expr *left = length_of(p, all, at); if (!exact) left = of_two(p, TOK_PLUS, left, of_two(p, TOK_MINUS, named(p, size, at), whole_number(p, 1, at), at), at);
        set_down(p, b, count, false, of_two(p, TOK_SLASH, left, named(p, size, at), at), at);
        Expr *from = of_two(p, TOK_STAR, named(p, i, at), named(p, size, at), at), *end = of_two(p, TOK_PLUS, of_two(p, TOK_STAR, named(p, i, at), named(p, size, at), at), named(p, size, at), at);
        set_down(p, body, to, !exact, end, at);
        if (!exact) {
            Expr *over = node(p, EXPR_IF, at), *then = node(p, EXPR_BLOCK, at), *put = of_two(p, TOK_EQ, named(p, to, at), length_of(p, all, at), at); put->kind = EXPR_ASSIGN;
            Stmt *s = NEW(p, Stmt), *t = NEW(p, Stmt); *s = (Stmt){.kind = STMT_EXPR, .span = at, .expr = put, .has_semi = true}; *t = (Stmt){.kind = STMT_EXPR, .span = at, .expr = over, .has_semi = true};
            over->cond = of_two(p, TOK_GT, named(p, to, at), length_of(p, all, at), at); APPEND(p, then->stmts, then->stmt_count, s); over->then_branch = then;
            APPEND(p, body->stmts, body->stmt_count, t);
        }
        if (back) {  /* the same, counted from the end */
            char *first = temporary(p, "from"); set_down(p, body, first, false, of_two(p, TOK_MINUS, length_of(p, all, at), named(p, to, at), at), at);
            end = of_two(p, TOK_MINUS, length_of(p, all, at), from, at); from = named(p, first, at);
        } else end = named(p, to, at);
        Pattern *was = NEW(p, Pattern); *was = *c.pat; Expr *w = window(p, body, all, from, end, at);
        APPEND(p, body->stmts, body->stmt_count, let(p, was, w, at));
        *c.pat = *plain_pattern(p, i, false, at);
        Expr *range = node(p, EXPR_RANGE, at); range->op = TOK_DOTDOT; range->lhs = whole_number(p, 0, at); range->rhs = named(p, count, at); *c.call = *range;
    }
    if (!any) return NULL;
    if (body->stmt_count) { body->tail_expr = e->then_branch; e->then_branch = finish(p, body); }
    if (pat->kind == PAT_IDENT) { e->for_var = pat->name; apart = NULL; }
    b->tail_expr = apart ? loop_apart(p, e, apart) : e;
    return finish(p, b);
}
/* `v.chunks_mut(n).for_each(|c| ..);` is a loop. */
static bool leaves_closure(const Expr *e) {
    if (!e || e->kind == EXPR_CLOSURE) return false;
    if (e->kind == EXPR_RETURN || e->kind == EXPR_TRY) return true;
    const Expr *in[] = {e->lhs, e->rhs, e->callee, e->cond, e->then_branch, e->else_branch, e->for_iter, e->tail_expr};
    for (size_t i = 0; i < sizeof(in) / sizeof(*in); ++i) if (leaves_closure(in[i])) return true;
    for (int i = 0; i < e->arg_count; ++i) if (leaves_closure(e->args[i])) return true;
    for (int i = 0; i < e->arm_count; ++i) if (leaves_closure(e->arms[i].body) || leaves_closure(e->arms[i].guard)) return true;
    for (int i = 0; i < e->stmt_count; ++i) if (e->stmts[i] && (leaves_closure(e->stmts[i]->let_init) || leaves_closure(e->stmts[i]->expr))) return true;
    return false;
}
static Expr *each_as_loop(Parser *p, Expr *e) {
    if (!e || e->kind != EXPR_METHOD_CALL || strcmp(e->method_name, "for_each") || e->arg_count != 1 || e->args[0]->kind != EXPR_CLOSURE || e->args[0]->closure_param_count != 1) return NULL;
    Expr *f = e->args[0]; Pattern *pat = f->closure_params[0].pat;
    if (!pat || f->closure_params[0].type || !chunks_in(receiver_of(e), pat).call || leaves_closure(f->rhs)) return NULL;
    Expr *loop = node(p, EXPR_FOR, e->span), *body = node(p, EXPR_BLOCK, f->rhs->span);
    Stmt *s = NEW(p, Stmt); *s = (Stmt){.kind = STMT_EXPR, .span = f->rhs->span, .expr = f->rhs, .has_semi = true};
    APPEND(p, body->stmts, body->stmt_count, s); loop->for_iter = receiver_of(e); loop->then_branch = body;
    if (pat->kind == PAT_IDENT) loop->for_var = pat->name;
    return loop_in_windows(p, loop, pat->kind == PAT_IDENT ? NULL : pat);
}
/* What a statement starts from is opened just before it. */
static Expr *in_windows(Parser *p, Expr *b, Expr *e) {
    Expr *loop = each_as_loop(p, e); if (loop) return loop;
    if (e && (e->kind == EXPR_METHOD_CALL || to_a_part(e))) open_windows(p, b, e);
    return e;
}
/* `let (a, b) = v.split_at_mut(n);` */
static void split_in_place(Parser *p, Expr *b, Stmt *s) {
    Expr *e = s->let_init; Span at = s->span;
    if (!e || e->kind != EXPR_METHOD_CALL || strcmp(e->method_name, "split_at_mut") || e->arg_count != 1 || s->let_type || s->let_pat->kind != PAT_TUPLE || s->let_pat->sub_count != 2) return;
    Expr *on = receiver_of(e); char *all = temporary(p, "all"), *mid = temporary(p, "at");
    if (on->of_range) { Expr *part = lent_as(p, on, true, at); part->of_range = true; open_window(p, b, part); set_down(p, b, all, false, part, at); }
    else set_down(p, b, all, false, lent_as(p, on, true, at), at);
    set_down(p, b, mid, false, e->args[0], at);
    Expr *two = node(p, EXPR_TUPLE, at), *first = window(p, b, all, whole_number(p, 0, at), named(p, mid, at), at), *second = window(p, b, all, named(p, mid, at), NULL, at);
    APPEND(p, two->args, two->arg_count, first); APPEND(p, two->args, two->arg_count, second); s->let_init = two;
}
