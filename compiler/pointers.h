/* What a raw pointer that C gave points to. Part of generic.c.
 *
 * `*p`, `*p = x`, `(*p).field`, `(*p).field.as_ptr()` and `CStr::from_ptr(p)`: the types say how wide a value is and where a field is, as
 * the C compiler lays them out, and the value is copied out of there or into it. No reference into such a place is given out. The address
 * goes through a C function of the library, so all of it needs `unsafe`. */
static T *points(T *t) { t = resolve(t); return t && t->kind == TY_NAMED && t->raw ? resolve(t->points) : NULL; }
static T *raw_to(G *g, T *what) { T *t = named(g, "usize", 0, NULL, NULL); t->raw = true; t->points = what; return t; }
/* The size and the alignment of a value in C; false where it has no such form. */
static bool laid_out(G *g, T *t, int64_t *size, int64_t *align, const char *field, int64_t *at) {
    static const struct { const char *n; int size; } known[] = {{"i8",1},{"u8",1},{"bool",1},{"i16",2},{"u16",2},{"i32",4},{"u32",4},{"f32",4},{"char",4},{"i64",8},{"u64",8},{"isize",8},{"usize",8},{"f64",8}};
    t = resolve(t); if (!t) return false;
    if (t->kind == TY_ARRAY) { int64_t n = t->arg_count ? atoll(resolve(t->args[0])->name ? resolve(t->args[0])->name : "0") : t->array_len; if (!laid_out(g, element(t), size, align, NULL, NULL)) return false; *size *= n; return true; }
    if (t->kind != TY_NAMED) return false;
    for (size_t i = 0; i < sizeof(known) / sizeof(*known); ++i) if (eq(t->name, known[i].n)) { *size = *align = known[i].size; return true; }
    Item *it = type_item(g, t); if (!it || it->kind != ITEM_STRUCT || !it->field_count || in_library(g, it)) return false;
    Sub *s = type_sub(g, it, t); int64_t end = 0, most = 1;
    for (int i = 0; i < it->field_count; ++i) {
        int64_t one, by; if (!laid_out(g, inst(g, it->fields[i].type, s), &one, &by, NULL, NULL)) return false;
        end = (end + by - 1) / by * by; if (by > most) most = by;
        if (field && eq(it->fields[i].name, field)) *at = end;
        end += one;
    }
    *size = (end + most - 1) / most * most; *align = most; return true;
}
static bool has_array(G *g, T *t) {
    t = resolve(t); if (t && t->kind == TY_ARRAY) return true;
    Item *it = type_item(g, t); if (!it || it->kind != ITEM_STRUCT) return false;
    Sub *s = type_sub(g, it, t); for (int i = 0; i < it->field_count; ++i) if (has_array(g, inst(g, it->fields[i].type, s))) return true;
    return false;
}
/* The address that `*p` or `(*p).field` is at, and the type of what is there; NULL for any other expression. */
static Expr *place_in_c(G *g, Expr *e, T **what) {
    if (e->kind == EXPR_UNARY && e->op == TOK_STAR) {
        T *to = points(infer(g, operand(e), NULL)); if (!to || is_open(to)) return NULL;
        Expr *f = name_expr(g, "clack_std_ptr_at", e->span); f->names_item = true;
        Expr *at = call_expr(g, f, operand(e), e->span); at->known = named(g, "usize", 0, NULL, NULL); f->known = open(g, NULL); *what = to; return at;
    }
    if (e->kind != EXPR_FIELD) return NULL;
    Expr *of = callee(e) ? callee(e) : e->lhs; T *in; if (!of || (of->kind != EXPR_UNARY && of->kind != EXPR_FIELD)) return NULL;
    Expr *base = place_in_c(g, of, &in); int64_t size, align, at = -1; if (!base) return NULL;
    T *t = field_of(g, in, name_of(e)); if (!t) { error(g, e->span, "CL3007", fmt(g, "`%s` has no field `%s`", shown(g, in), name_of(e)), NULL); t = open(g, NULL); at = 0; }
    else if (!laid_out(g, in, &size, &align, name_of(e), &at)) { error(g, e->span, "CL3003", fmt(g, "`%s` has a field that has no form in C, so its fields cannot be read through a raw pointer", shown(g, in)), NULL); at = 0; }
    *what = t; if (!at) return base;
    Expr *by = node(g, EXPR_INT, e->span), *sum = node(g, EXPR_BINARY, e->span); by->int_val = at; by->num_suffix = "usize"; by->known = base->known;
    sum->op = TOK_PLUS; sum->lhs = base; sum->rhs = by; sum->known = base->known; return sum;
}
static bool copied_from_c(G *g, T *t, Span at) {
    int64_t size, align;
    if (laid_out(g, t, &size, &align, NULL, NULL) && !has_array(g, t)) return true;
    error(g, at, "CL3003", fmt(g, "`%s` cannot be copied through a raw pointer", shown(g, t)), has_array(g, t) ? "Take the address of an array with `.as_ptr()`, and a struct with one field by field: `(*p).field`." : "Numbers, `bool`, raw pointers and structs of them can.");
    return false;
}
static Expr *in_library_call(G *g, const char *n, T *of, Expr *arg, Span at) { Expr *f = name_expr(g, n, at); f->names_item = true; ADD(f->targs, f->targ_count, of); return call_expr(g, f, arg, at); }
/* The type of e where it has to do with such a place, and what it becomes. */
static T *through_pointer(G *g, Expr *e, T *want) {
    T *t; Expr *at; struct Site *s = e->site; Span span = e->span;
    if (e->kind == EXPR_METHOD_CALL && !e->arg_count && (eq(name_of(e), "as_ptr") || eq(name_of(e), "as_mut_ptr"))) {
        Expr *of = callee(e); if (of && of->kind == EXPR_FIELD && (at = place_in_c(g, of, &t))) {
            if (resolve(t)->kind != TY_ARRAY) { error(g, span, "CL3003", "only an array has `as_ptr()` here", NULL); return raw_to(g, t); }
            *e = *at; e->site = s; e->span = span; return e->known = raw_to(g, element(resolve(t)));
        }
        T *on = of ? plain(infer(g, of, NULL)) : NULL;
        if (is(on, "MaybeUninit__std") && on->arg_count) {  /* C is handed the value that it holds */
            Expr *in = node(g, EXPR_FIELD, of->span); in->lhs = of; in->method_name = in->str_val = "v__"; in->known = on->args[0];
            if (e->callee == of || !e->callee) e->callee = in;
            if (e->lhs == of) e->lhs = in;
            return raw_to(g, on->args[0]);
        }
        return NULL;
    }
    if (e->kind == EXPR_ASSIGN) {
        if (!e->lhs || !(at = place_in_c(g, e->lhs, &t))) return NULL;
        Expr *x = e->rhs; if (!copied_from_c(g, t, span)) { infer(g, x, t); return unit(g); }
        Expr *block = NULL;
        if (e->op != TOK_EQ) {  /* `*p += x`: p is worked out once */
            const char *n = fmt(g, "at%d__", ++g->serial); Stmt *one = let_stmt(g, n, false, at); block = node(g, EXPR_BLOCK, span); ADD(block->stmts, block->stmt_count, one);
            static const TokenKind ops[][2] = {{TOK_PLUSEQ,TOK_PLUS},{TOK_MINUSEQ,TOK_MINUS},{TOK_STAREQ,TOK_STAR},{TOK_SLASHEQ,TOK_SLASH},{TOK_PERCENTEQ,TOK_PERCENT},{TOK_AMPEQ,TOK_AMP},{TOK_PIPEEQ,TOK_PIPE},{TOK_CARETEQ,TOK_CARET},{TOK_SHLEQ,TOK_SHL},{TOK_SHREQ,TOK_SHR}};
            Expr *b = node(g, EXPR_BINARY, span); for (int i = 0; i < 10; ++i) if (e->op == ops[i][0]) b->op = ops[i][1];
            b->lhs = in_library_call(g, "ptr__load__", t, name_expr(g, n, span), span); b->rhs = x; x = b; at = name_expr(g, n, span);
        }
        Expr *put = in_library_call(g, "ptr__store__", t, at, span); ADD(put->args, put->arg_count, x);
        if (block) { block->tail_expr = put; put = block; }
        *e = *put; e->site = s; return infer_any(g, e, NULL);
    }
    if (!(at = place_in_c(g, e, &t))) return NULL;
    if (!copied_from_c(g, t, span)) return t;
    *e = *in_library_call(g, "ptr__load__", t, at, span); e->site = s; return infer_any(g, e, want);
}
/* `CStr::from_ptr(p)` and `ptr::copy_nonoverlapping(a, b, n)` are C functions of the library. */
static bool of_pointers(G *g, Expr *e) {
    Expr *f = callee(e); if (!f || f->kind != EXPR_PATH || f->path_len < 2 || f->names_item) return false;
    const char *n = f->path_segs[f->path_len - 1], *on = f->path_segs[f->path_len - 2]; Span at = e->span;
    static const struct { const char *trait, *type; } more[] = {{"CommandExt__std",NULL},{"OsStrExt__std","OsStr"},{"OsStringExt__std","OsStr"},{"MetadataExt__std",NULL},{"PermissionsExt__std","Permissions"},{"FileTypeExt__std",NULL},{"OpenOptionsExt__std",NULL},{"DirBuilderExt__std",NULL},{"FileExt__std",NULL},{"ExitStatusExt__std","ExitStatus"}};
    const char *of = NULL, *by = f->on_type && f->on_type->of_trait && f->on_type->of_trait->name ? f->on_type->of_trait->name : on; bool adds = false; for (size_t i = 0; i < sizeof(more) / sizeof(*more); ++i) if (eq(by, more[i].trait)) { adds = true; of = more[i].type; }
    if (adds && by != on) f->on_type = NULL;  /* `<OsStr as OsStrExt>::from_bytes(b)` */
    if (adds && !strncmp(n, "from_", 5)) { if (of) f->path_segs[f->path_len - 2] = (char *)fmt(g, "%s__std", of); return false; }  /* `PermissionsExt::from_mode(0o600)` */
    if (adds && e->arg_count) {  /* `CommandExt::pre_exec(&mut command, f)` */
        struct Site *s = e->site; Expr *m = method_expr(g, e->args[0], n, e->arg_count > 1 ? e->args[1] : NULL, at); if (m->callee->kind == EXPR_UNARY && m->callee->op == TOK_AMP) m->callee = operand(m->callee);
        *e = *m; e->site = s; return true;
    }
    if (eq(n, "from_ptr") && eq(on, "CString__std") && e->arg_count == 1) {
        Expr *read = name_expr(g, "clack_std_ptr_text", at), *make = name_expr(g, "std__c", at); read->names_item = make->names_item = true;
        struct Site *s = e->site; *e = *call_expr(g, make, call_expr(g, read, e->args[0], at), at); e->site = s; return true;
    }
    if (eq(on, "ptr") && (eq(n, "copy_nonoverlapping") || eq(n, "copy")) && e->arg_count == 3) {
        for (int i = 0; i < 2; ++i) { Expr *a = e->args[i]; while (a && a->kind == EXPR_METHOD_CALL && (eq(name_of(a), "cast") || eq(name_of(a), "as_ptr") || eq(name_of(a), "as_mut_ptr"))) a = callee(a);
            T *t = a ? plain(infer(g, a, NULL)) : NULL, *el = element(t) ? plain(element(t)) : points(t);
            if (el && !is(el, "u8") && !is(el, "i8")) { error(g, at, "CL3003", "only bytes are copied between raw pointers here", NULL); break; } }
        *f = *name_expr(g, "clack_std_ptr_copy", f->span); f->names_item = true;
    }
    return false;
}
