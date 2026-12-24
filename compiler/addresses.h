/* `let p = v.as_mut_ptr(); let r = unsafe { f(p, n) };`. Part of sema.c.
 *
 * The address of a value lives only in the argument of a C function: there the borrow checker sees what is lent, and for how long. So a
 * name for an address is written out where it is handed on, which has to come next: only `let`s that do nothing may stand between them.
 * Every other use of such a name stays an error, as nothing would say how long the address is good. */
static bool all_quiet(Expr *const *e,int n);
/* Whether e changes nothing and calls nothing of the program, so that it does not matter where it stands. */
static bool quiet(const Expr *e) {
    static const char *const reads[]={"as_ptr","as_mut_ptr","cast","cast_mut","cast_const","is_empty","len",NULL};
    if (!e) return true;
    switch (e->kind) {
    case EXPR_INT: case EXPR_BOOL: case EXPR_CHAR: case EXPR_STR: case EXPR_FLOAT: case EXPR_IDENT: case EXPR_PATH: return true;
    case EXPR_FIELD: case EXPR_CAST: case EXPR_BINARY: return quiet(e->callee) && quiet(e->lhs) && quiet(e->rhs);
    case EXPR_UNARY: return e->op!=TOK_STAR && quiet(e->lhs) && quiet(e->rhs);
    case EXPR_IF: return e->else_branch && quiet(e->cond) && quiet(e->then_branch) && quiet(e->else_branch);
    case EXPR_UNSAFE: return quiet(e->rhs);
    case EXPR_BLOCK: return !e->stmt_count && !e->async_block && e->tail_expr && quiet(e->tail_expr);
    case EXPR_METHOD_CALL: for (int i=0;reads[i];i++) if (eq(e->method_name,reads[i])) return !e->arg_count && quiet(e->callee) && quiet(e->lhs);
        return false;
    case EXPR_CALL: { const char *n=last(ename(e->callee?e->callee:e->lhs)); return !e->arg_count && (eq(n,"null") || eq(n,"null_mut")); }
    default: return false;
    }
}
static bool all_quiet(Expr *const *e,int n) { for (int i=0;i<n;i++) if (!quiet(e[i])) return false; return true; }
/* Whether e, or one of its ways, is the address of a value. */
static bool an_address(const Expr *e) {
    if (!e) return false;
    if (e->kind==EXPR_IF) return an_address(e->then_branch) || an_address(e->else_branch);
    if (e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) return an_address(e->kind==EXPR_BLOCK?e->tail_expr:e->rhs);
    const Expr *of=e->callee?e->callee:e->lhs?e->lhs:e->rhs;
    if (e->kind==EXPR_CAST) return e->cast_type && e->cast_type->raw && of && ((of->kind==EXPR_UNARY && of->op==TOK_AMP) || an_address(of));
    if (e->kind!=EXPR_METHOD_CALL || e->arg_count) return false;
    return eq(e->method_name,"as_ptr") || eq(e->method_name,"as_mut_ptr") || (!strncmp(e->method_name,"cast",4) && an_address(of));
}
/* How often `n` stands in e; a text with `{n}` in it counts, too. */
static int times_named(const Expr *e,const char *n) {
    if (!e) return 0;
    int all=(e->kind==EXPR_IDENT && e->path_len<2 && eq(ename((Expr *)e),n)) || (e->kind==EXPR_STR && e->str_val && strstr(e->str_val,n));
    const Expr *parts[]={e->lhs,e->rhs,e->callee,e->tail_expr,e->cond,e->then_branch,e->else_branch,e->for_iter};
    for (int i=0;i<8;i++) { bool seen=false; for (int k=0;k<i;k++) seen|=parts[k]==parts[i]; if (!seen) all+=times_named(parts[i],n); }
    for (int i=0;i<e->arg_count;i++) all+=times_named(e->args[i],n);
    for (int i=0;i<e->field_count;i++) all+=times_named(e->fields[i].value,n);
    for (int i=0;i<e->stmt_count;i++) if (e->stmts[i]) all+=times_named(e->stmts[i]->let_init,n)+times_named(e->stmts[i]->expr,n);
    for (int i=0;i<e->arm_count;i++) all+=times_named(e->arms[i].guard,n)+times_named(e->arms[i].body,n);
    return all;
}
/* The call that a statement begins with: nothing of the statement is done before it. */
static Expr *first_call(Expr *e) {
    while (e && (e->kind==EXPR_CAST || e->kind==EXPR_UNSAFE || (e->kind==EXPR_BLOCK && !e->stmt_count && !e->async_block))) e=e->kind==EXPR_CAST?operand(e):e->kind==EXPR_UNSAFE?e->rhs:e->tail_expr;
    return e && e->kind==EXPR_CALL?e:NULL;
}
static Expr **handed_name(Expr **arg,const char *n) {
    while (*arg && ((*arg)->kind==EXPR_CAST || ((*arg)->kind==EXPR_METHOD_CALL && !(*arg)->arg_count && !strncmp((*arg)->method_name,"cast",4)))) arg=(*arg)->callee?&(*arg)->callee:(*arg)->lhs?&(*arg)->lhs:&(*arg)->rhs;
    return *arg && (*arg)->kind==EXPR_IDENT && (*arg)->path_len<2 && eq(ename(*arg),n)?arg:NULL;
}
static Expr *another(Sema *s,const Expr *e) {
    if (!e) return NULL;
    Expr *r=arena_alloc(s->a,sizeof(*r)); *r=*e;
    r->callee=another(s,e->callee); r->lhs=e->lhs==e->callee?r->callee:another(s,e->lhs); r->rhs=another(s,e->rhs); r->cond=another(s,e->cond);
    r->then_branch=e->then_branch==e->rhs?r->rhs:another(s,e->then_branch); r->else_branch=another(s,e->else_branch); r->tail_expr=another(s,e->tail_expr); return r;
}
/* Writes the address that the `let` at `i` names out where it is handed to a function; false where that is not all that is done with it. */
static bool address_handed(Sema *s,Expr *block,int i) {
    Stmt *st=block->stmts[i]; if (!st->let_pat || st->let_pat->kind!=PAT_IDENT || st->let_mut || !an_address(st->let_init) || !quiet(st->let_init)) return false;
    const char *n=st->let_pat->name; Expr *call=NULL; int at=i+1,uses=0,put=0;
    for (;at<=block->stmt_count && !call;at++) {
        Stmt *next=at<block->stmt_count?block->stmts[at]:NULL; if (at<block->stmt_count && !next) continue;
        Expr *e=next?next->let_init?next->let_init:next->expr:block->tail_expr;
        if ((call=first_call(e)) && call->arg_count) break;
        call=NULL; const char *name=next && next->kind==STMT_LET && next->let_pat && next->let_pat->kind==PAT_IDENT?next->let_pat->name:NULL;
        if (!name || !e || !quiet(e) || eq(name,n) || times_named(st->let_init,name) || times_named(e,n)) return false;
    }
    if (!call || !all_quiet(call->args,call->arg_count)) return false;
    for (int k=i+1;k<block->stmt_count;k++) if (block->stmts[k]) uses+=times_named(block->stmts[k]->let_init,n)+times_named(block->stmts[k]->expr,n);
    uses+=times_named(block->tail_expr,n);
    for (int k=0;k<call->arg_count;k++) put+=handed_name(&call->args[k],n)!=NULL;
    if (!put || put!=uses) return false;
    for (int k=0;k<call->arg_count;k++) { Expr **to=handed_name(&call->args[k],n); if (to) *to=another(s,st->let_init); }
    Stmt **left=arena_alloc(s->a,sizeof(*left)*(size_t)block->stmt_count);  /* others may have this list, too */
    memcpy(left,block->stmts,sizeof(*left)*(size_t)i); memcpy(left+i,block->stmts+i+1,sizeof(*left)*(size_t)(block->stmt_count-i-1));
    block->stmts=left; block->stmt_count--; return true;
}
