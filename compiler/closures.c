/* Closures and iterator chains, written out as plain code. Runs while types are checked, one expression at a time, so that everything
 * after it sees only blocks, loops and matches: the borrow checker applies its rules to what a closure does with what is around it
 * without knowing closures, and code generation has nothing to call and nothing to allocate.
 *
 * Every name made here, and every name bound inside a closure, has a `'` and a number at its end. No program can write such a name, so
 * none can be mistaken for another; messages leave that part out (clack_plain_name). */
#include "clack.h"
#include "slice.h"

static bool eq(const char *a,const char *b) { return a && b && !strcmp(a,b); }
static bool one_of(const char *n,const char *const *list) { for (int i=0;n && list[i];i++) if (!strcmp(n,list[i])) return true; return false; }
static void *grow(Arena *a,void *old,int n,size_t size) {
    if (n && (n&(n-1))) return old;
    void *p=arena_alloc(a,size*(size_t)(n?2*n:1));
    if (n) memcpy(p,old,size*(size_t)n);
    return p;
}
#define ADD(a,v,n,x) do { (v)=grow((a),(v),(n),sizeof(*(v))); (v)[(n)++]=(x); } while (0)
size_t clack_plain_name(const char *n) { return n?strcspn(n,"'"):0; }

/* ---- which closures are written out ----
 * One rule. A closure that is only called is written out where it is used, and costs nothing. One that is kept is a value like any other,
 * and generic.c gives it a type: one in a struct, a list, a `Box` or a thread, one that is returned, one that a function gets that calls
 * itself, and one that goes to such a function or into another closure that is kept. This finds out which it is for every parameter. */
bool clack_callable(const TypeExpr *t) {
    const char *n=t && t->name?strrchr(t->name,':'):NULL; n=n?n+1:t?t->name:NULL;
    return (eq(n,"Fn") || eq(n,"FnMut") || eq(n,"FnOnce")) && t->arg_count && t->args[0]->kind==TY_TUPLE;
}
bool clack_to_call(const TypeExpr *t) { return t && (t->kind==TY_DYN || t->kind==TY_IMPL) && t->arg_count && clack_callable(t->args[0]); }
typedef struct Goes { int from,to; } Goes;
typedef struct Taker { Item *f; ModuleAst *in; int param; TypeExpr *at,*sig; bool stays,of_trait; } Taker;  /* one parameter that is a closure */
typedef struct { Arena *a; Taker *t; int n; Goes *flow,*calls; int flows,call_count; int first,last; } Ways;  /* first..last: those of the function at hand */
static TypeExpr *behind(TypeExpr *t) { while (t && t->kind==TY_REF) t=t->inner; return t; }
static TypeExpr *closure_sig(Item *f,TypeExpr *t) {
    t=behind(t);
    if (clack_to_call(t)) return t->args[0];
    for (int i=0;t && t->kind==TY_PARAM && i<f->bound_count;i++) if (clack_callable(f->bounds[i].trait) && f->bounds[i].of->kind==TY_PARAM && eq(f->bounds[i].of->name,t->name)) return f->bounds[i].trait;
    return NULL;
}
static int names_param(const TypeExpr *t,const char *n) {
    if (!t) return 0;
    int found=(t->kind==TY_PARAM && eq(t->name,n))+names_param(t->inner,n)+names_param(t->of_trait,n);
    for (int i=0;i<t->arg_count;i++) found+=names_param(t->args[i],n);
    return found;
}
static bool gives_unnamed(const TypeExpr *t) {
    if (!t) return false;
    if (t->kind==TY_IMPL || clack_to_call(t) || gives_unnamed(t->inner)) return true;
    for (int i=0;i<t->arg_count;i++) if (gives_unnamed(t->args[i])) return true;
    return false;
}
/* `p` or `&p` or `&mut *p` where p is one of the closures of the function at hand; -1 for anything else. */
static int taken(Ways *w,const Expr *e) {
    while (e && e->kind==EXPR_UNARY && (e->op==TOK_AMP || e->op==TOK_STAR)) e=e->rhs?e->rhs:e->lhs;
    if (e && e->kind==EXPR_IDENT && e->path_len<2) for (int i=w->first;i<w->last;i++) if (eq(w->t[i].f->params[w->t[i].param].name,e->path_len?e->path_segs[0]:e->str_val)) return i;
    return -1;
}
bool clack_keeps(const char *n) {
    static const char *const keeps[]={"push","push_back","push_front","insert","send","replace","store","set","or_insert","get_or_insert","spawn",NULL};
    return one_of(n,keeps);
}
/* Methods that the library has in Clack, whose closure is a value there: what such a closure uses is kept with it. */
static bool kept_there(const char *n) {
    static const char *const all[]={"retain","retain_mut","dedup_by","extract_if","pop_if","fill_with","resize_with","is_sorted_by","is_sorted_by_key","chunk_by","replacen","split","splitn","rsplit","rsplitn","split_inclusive",
        "split_by__","splitn_by__","rsplit_by__","rsplitn_by__","split_inclusive_by__",
        "fetch_update","update","get_or_init",NULL};
    return one_of(n,all);
}
/* `into`: the parameter that the closure literal around e goes to; -1 where there is none, -2 where that literal is kept. */
static void goes(Ways *w,const Expr *e,int into) {
    if (!e) return;
    int p=e->kind==EXPR_CLOSURE?-1:taken(w,e);
    if (p>=0) { w->t[p].stays=true; return; }
    const Expr *f=e->kind==EXPR_CALL?e->callee?e->callee:e->lhs:NULL; bool method=e->kind==EXPR_METHOD_CALL;
    if (f || method) {
        const char *n=method?e->method_name:f->path_len?f->path_segs[f->path_len-1]:f->kind==EXPR_IDENT?f->str_val:NULL;
        p=f?taken(w,f):-1;
        if (p>=0) { if (into==-2) w->t[p].stays=true; else if (into>=0) ADD(w->a,w->flow,w->flows,((Goes){p,into})); }
        else goes(w,f?f:e->callee?e->callee:e->lhs,into);
        for (int i=0;i<e->arg_count;i++) {
            const Expr *arg=e->args[i]; while (arg && arg->kind==EXPR_UNARY && arg->op==TOK_AMP) arg=arg->rhs?arg->rhs:arg->lhs;
            int q=taken(w,e->args[i]); bool literal=arg && arg->kind==EXPR_CLOSURE,known=false;
            if (q<0 && !literal) { goes(w,e->args[i],into); continue; }
            for (int k=0;k<w->n && p<0;k++) {
                Taker *t=&w->t[k]; int off=method && t->f->param_count && t->f->params[0].is_self;
                bool on=t->f->param_count && t->f->params[0].is_self; if (method?!on:on && f->path_len<2) continue;  /* a method and a function of one name */
                if (t->param!=i+off || t->f->param_count!=e->arg_count+off || !eq(t->f->name,n)) continue;
                known=true; ADD(w->a,w->calls,w->call_count,((Goes){w->first,k}));
                if (q>=0) ADD(w->a,w->flow,w->flows,((Goes){q,k})); else goes(w,arg->rhs,k);
                if (into==-2 && q>=0) w->t[q].stays=true;
            }
            if (known) continue;
            bool kept=!method || clack_keeps(n) || kept_there(n);
            if (q<0) goes(w,arg->rhs,kept || into==-2?-2:into); else if (kept || into==-2) w->t[q].stays=true;
        }
        return;
    }
    if (e->kind==EXPR_CLOSURE) { goes(w,e->rhs,-2); return; }
    const Expr *parts[]={e->lhs,e->rhs,e->callee,e->tail_expr,e->cond,e->then_branch,e->else_branch,e->for_iter};
    for (int i=0;i<8;i++) if (parts[i]) goes(w,parts[i],into);
    for (int i=0;i<e->arg_count;i++) goes(w,e->args[i],into);
    for (int i=0;i<e->field_count;i++) goes(w,e->fields[i].value,into);
    for (int i=0;i<e->stmt_count;i++) {
        const Expr *init=e->stmts[i]->let_init;
        goes(w,init && init->kind==EXPR_CLOSURE?init->rhs:init,into);  /* `let g = |x| p(x);` */
        goes(w,e->stmts[i]->expr,into);
    }
    for (int i=0;i<e->arm_count;i++) { goes(w,e->arms[i].guard,into); goes(w,e->arms[i].body,into); }
}
static void takers_of(Ways *w,ModuleAst *m,Item **items,int count,bool trait) {
    for (int i=0;i<count;i++) {
        Item *it=items[i];
        if (it->kind==ITEM_MOD) takers_of(w,m,it->mod_items,it->mod_item_count,false);
        if (it->kind==ITEM_IMPL || it->kind==ITEM_TRAIT) takers_of(w,m,it->methods,it->method_count,it->kind==ITEM_TRAIT || it->trait_ref);
        if (it->kind!=ITEM_FN) continue;
        for (int k=0;k<it->param_count;k++) {
            TypeExpr *t=behind(it->params[k].type),*sig=closure_sig(it,t); if (!sig) continue;
            Taker one={.f=it,.in=m,.param=k,.at=t,.sig=sig,.of_trait=trait,.stays=gives_unnamed(it->ret_type)};
            if (t->kind==TY_PARAM) {  /* a parameter that is part of another type, or of the impl */
                int also=names_param(it->ret_type,t->name)-1; bool own=false;
                for (int j=0;j<it->param_count;j++) also+=names_param(it->params[j].type,t->name);
                for (int j=0;j<it->bound_count;j++) also+=names_param(it->bounds[j].trait,t->name)+(it->bounds[j].of->kind!=TY_PARAM && names_param(it->bounds[j].of,t->name));
                for (int j=0;j<it->generic_count;j++) own|=eq(it->generics[j],t->name);
                one.stays|=also>0 || !own;
            }
            ADD(w->a,w->t,w->n,one);
        }
    }
}
/* `x: &impl Trait` is a type parameter without a name. */
static void unnamed_params(Arena *a,Item *it,TypeExpr *t) {
    if (!t) return;
    if (t->kind==TY_IMPL) {
        char *n=arena_alloc(a,24); int count=it->generic_count; TypeExpr **traits=t->args; int many=t->arg_count;
        snprintf(n,24,"impl%d",count+1); *t=(TypeExpr){.kind=TY_PARAM,.name=n,.span=t->span};
        ADD(a,it->generics,it->generic_count,n); ADD(a,it->generic_defaults,count,NULL);
        for (int i=0;i<many;i++) ADD(a,it->bounds,it->bound_count,((struct Bound){t,traits[i]}));
        for (int i=0;i<many;i++) if (!clack_callable(traits[i])) for (int k=0;k<traits[i]->arg_count;k++) unnamed_params(a,it,traits[i]->args[k]);  /* `impl Iterator<Item = impl Borrow<T>>` */
        return;
    }
    unnamed_params(a,it,t->inner);
    for (int i=0;i<t->arg_count;i++) unnamed_params(a,it,t->args[i]);
}
static void all_unnamed(Arena *a,ModuleAst *m,Item **items,int count) {
    for (int i=0;i<count;i++) {
        Item *it=items[i]; if (it->kind==ITEM_MOD) all_unnamed(a,m,it->mod_items,it->mod_item_count);
        if (it->kind==ITEM_IMPL || it->kind==ITEM_TRAIT) all_unnamed(a,m,it->methods,it->method_count);
        if (it->kind!=ITEM_FN) continue;
        for (int k=0;k<it->param_count;k++) unnamed_params(a,it,it->params[k].type);
        for (int k=0,all=it->bound_count;k<all;k++) if (!clack_callable(it->bounds[k].trait)) for (int j=0;j<it->bounds[k].trait->arg_count;j++) unnamed_params(a,it,it->bounds[k].trait->args[j]);
        m->abstract|=it->generic_count>0;
    }
}
bool clack_is_find(const Expr *e) {
    return e && e->kind==EXPR_METHOD_CALL && e->arg_count==1 && e->method_name && (!strcmp(e->method_name,"find") || !strcmp(e->method_name,"rfind")) && e->args[0]->kind!=EXPR_CLOSURE;
}
static bool named_so(const Expr *e,const char *n) {
    while (e && e->kind==EXPR_UNARY && (e->op==TOK_AMP || e->op==TOK_STAR)) e=e->rhs?e->rhs:e->lhs;
    return e && e->kind==EXPR_IDENT && e->str_val && !strcmp(e->str_val,n);
}
bool clack_some_or_none(const Expr *e) {
    if (e && e->kind==EXPR_CALL) e=e->callee?e->callee:e->lhs;
    return e && e->str_val && (e->kind==EXPR_IDENT || e->kind==EXPR_PATH) && (!strcmp(e->str_val,"None") || !strcmp(e->str_val,"Some"));
}
static bool option_pattern(const Pattern *p) {
    if (!p) return false;
    if ((p->variant && (!strcmp(p->variant,"Some") || !strcmp(p->variant,"None"))) || (p->name && (!strcmp(p->name,"None") || !strcmp(p->name,"Some")))) return true;
    for (int i=0;i<p->sub_count;i++) if (option_pattern(p->subpats[i])) return true;
    return false;
}
static bool as_option(const Expr *e,const char *n) {
    if (!e) return false;
    if (e->kind==EXPR_METHOD_CALL && named_so(e->callee?e->callee:e->lhs,n)) {
        static const char *const of[]={"is_some","is_none","unwrap","unwrap_or","unwrap_or_else","unwrap_or_default","expect","map","map_or","map_or_else","and_then","and","or","or_else","ok_or","ok_or_else","filter","is_some_and","is_none_or","iter","take","as_ref","xor","zip","copied","cloned",NULL};
        for (int i=0;of[i];i++) if (e->method_name && !strcmp(e->method_name,of[i])) return true;
    }
    if (e->kind==EXPR_TRY && (named_so(e->lhs,n) || named_so(e->rhs,n) || named_so(e->callee,n))) return true;
    if (e->kind==EXPR_BINARY && ((named_so(e->lhs,n) && clack_some_or_none(e->rhs)) || (named_so(e->rhs,n) && clack_some_or_none(e->lhs)))) return true;
    if (e->arm_count) {
        bool of=named_so(e->cond,n); for (int i=0;!of && e->cond && e->cond->kind==EXPR_TUPLE && i<e->cond->arg_count;i++) of=named_so(e->cond->args[i],n);
        for (int i=0;of && i<e->arm_count;i++) if (option_pattern(e->arms[i].pat)) return true;
        for (int i=0;i<e->arm_count;i++) if (as_option(e->arms[i].guard,n) || as_option(e->arms[i].body,n)) return true;
    }
    const Expr *in[]={e->lhs,e->rhs,e->callee,e->cond,e->then_branch,e->else_branch,e->for_iter,e->tail_expr};
    for (size_t i=0;i<sizeof(in)/sizeof(*in);i++) if (as_option(in[i],n)) return true;
    for (int i=0;i<e->arg_count;i++) if (as_option(e->args[i],n)) return true;
    for (int i=0;i<e->field_count;i++) if (as_option(e->fields[i].value,n)) return true;
    for (int i=0;i<e->stmt_count;i++) if (e->stmts[i] && (as_option(e->stmts[i]->let_init,n) || as_option(e->stmts[i]->expr,n))) return true;
    return false;
}
bool clack_used_as_option(const Expr *block,int at) {
    const Stmt *let=block->stmts[at]; const char *n=let->let_pat && let->let_pat->kind==PAT_IDENT?let->let_pat->name:NULL;
    if (!n) return false;
    for (int i=at+1;i<block->stmt_count;i++) if (block->stmts[i] && (as_option(block->stmts[i]->let_init,n) || as_option(block->stmts[i]->expr,n))) return true;
    return as_option(block->tail_expr,n);
}
/* The call of an `async fn` that is not awaited right there is a future, and what the function is given is kept in it. */
static void in_futures(Ways *w,const Expr *e) {
    if (!e) return;
    const Expr *f=e->kind==EXPR_CALL?e->callee?e->callee:e->lhs:NULL; bool method=e->kind==EXPR_METHOD_CALL;
    if ((f || method) && !e->awaited) {
        const char *n=method?e->method_name:f->path_len?f->path_segs[f->path_len-1]:f->kind==EXPR_IDENT?f->str_val:NULL;
        for (int k=0;n && k<w->n;k++) {
            Taker *t=&w->t[k]; int off=method && t->f->param_count && t->f->params[0].is_self;
            if (t->f->is_async && t->f->param_count==e->arg_count+off && eq(t->f->name,n)) t->stays=true;
        }
    }
    const Expr *parts[]={e->lhs,e->rhs,e->callee,e->tail_expr,e->cond,e->then_branch,e->else_branch,e->for_iter};
    for (int i=0;i<8;i++) { bool seen=false; for (int k=0;k<i;k++) seen|=parts[k]==parts[i]; if (!seen) in_futures(w,parts[i]); }
    for (int i=0;i<e->arg_count;i++) in_futures(w,e->args[i]);
    for (int i=0;i<e->field_count;i++) in_futures(w,e->fields[i].value);
    for (int i=0;i<e->stmt_count;i++) { in_futures(w,e->stmts[i]->let_init); in_futures(w,e->stmts[i]->expr); }
    for (int i=0;i<e->arm_count;i++) { in_futures(w,e->arms[i].guard); in_futures(w,e->arms[i].body); }
}
static void futures_in(Ways *w,Item **items,int count) {
    for (int i=0;i<count;i++) {
        Item *it=items[i];
        if (it->kind==ITEM_MOD) futures_in(w,it->mod_items,it->mod_item_count);
        if (it->kind==ITEM_IMPL || it->kind==ITEM_TRAIT) futures_in(w,it->methods,it->method_count);
        if (it->kind==ITEM_FN) in_futures(w,it->body);
    }
}
void clack_closure_params(Arena *a,ModuleAst **m,int count) {
    Ways w={.a=a};
    for (int i=0;i<count;i++) if (m[i]->callables) takers_of(&w,m[i],m[i]->items,m[i]->item_count,false);
    for (int i=0;i<w.n;i=w.last) {
        for (w.first=w.last=i;w.last<w.n && w.t[w.last].f==w.t[i].f;w.last++) {}
        Expr *b=w.t[i].f->body; if (!b) continue;
        goes(&w,b,-1);
    }
    bool async=false; for (int i=0;i<w.n;i++) async|=w.t[i].f->is_async;
    for (int i=0;async && i<count;i++) futures_in(&w,m[i]->items,m[i]->item_count);
    /* A function that comes back to itself with a closure cannot be written out in itself. */
    bool *seen=arena_alloc(a,(size_t)w.n+1); int *todo=arena_alloc(a,sizeof(int)*(size_t)(w.n+1));
    for (int i=0;i<w.n;i++) {
        int n=0; memset(seen,0,(size_t)w.n+1);
        for (int k=i;k>=0 && w.t[k].f==w.t[i].f;k--) if (!k || w.t[k-1].f!=w.t[i].f) { todo[n++]=k; break; }
        for (int from=n?todo[0]:-1;n && !w.t[i].stays;) {
            int at=todo[--n];
            for (int k=0;k<w.call_count;k++) if (w.calls[k].from==at) {
                int to=w.calls[k].to; if (w.t[to].f==w.t[i].f) { w.t[i].stays=true; break; }
                while (to && w.t[to-1].f==w.t[to].f) to--;
                if (!seen[to]) { seen[to]=true; todo[n++]=to; }
            }
            (void)from;
        }
    }
    for (int i=0;i<w.n;i++) clack_slice_stays(w.t[i].f,w.t[i].param,&w.t[i].stays,false);
    for (bool more=true;more;) {
        more=false;
        for (int i=0;i<w.flows;i++) if (w.t[w.flow[i].to].stays && !w.t[w.flow[i].from].stays) w.t[w.flow[i].from].stays=more=true;
        for (int i=0;i<w.n;i++) for (int k=0;w.t[i].of_trait && w.t[i].stays && k<w.n;k++)  /* an impl has it as the trait does */
            if (w.t[k].of_trait && !w.t[k].stays && w.t[k].param==w.t[i].param && eq(w.t[k].f->name,w.t[i].f->name)) w.t[k].stays=more=true;
    }
    for (int i=0;i<w.n;i++) clack_slice_stays(w.t[i].f,w.t[i].param,&w.t[i].stays,true);
    for (int i=0;i<w.n;i++) {
        TypeExpr *t=w.t[i].at,*sig=w.t[i].sig; Item *it=w.t[i].f; if (w.t[i].stays) continue;
        if (t->kind==TY_PARAM) {
            int left=0; for (int k=0;k<it->bound_count;k++) if (it->bounds[k].of->kind!=TY_PARAM || !eq(it->bounds[k].of->name,t->name)) it->bounds[left++]=it->bounds[k];
            it->bound_count=left; left=0;
            for (int k=0;k<it->generic_count;k++) if (!eq(it->generics[k],t->name)) { it->generics[left]=it->generics[k]; it->generic_defaults[left++]=it->generic_defaults[k]; }
            it->generic_count=left;
        }
        const char *n=strrchr(sig->name,':');
        *t=(TypeExpr){.kind=TY_FN,.name=(char *)(n?n+1:sig->name),.span=t->span,.args=sig->args[0]->args,.arg_count=sig->args[0]->arg_count,.inner=sig->inner};
        it->takes_closure=true; w.t[i].in->callables--;
    }
    for (int i=0;i<count;i++) { all_unnamed(a,m[i],m[i]->items,m[i]->item_count); m[i]->abstract|=m[i]->callables>0; m[i]->callables=0; }
}

/* What a name stands for: another expression, or itself where `to` is NULL. */
typedef struct Subst { const char *from; Expr *to; const struct Subst *next; bool lent; /* the name is a `&` to it in Rust */ } Subst;
typedef struct Item_ { Expr *e; struct Item_ *two; TypeExpr *as; /* its type, where that holds a `&` */ } Elem;  /* one value that goes through a chain; `two`: a pair that is not put together yet */
typedef struct Free { const char *name; struct Free *next; } Free;
/* A chain, or one inside it (`flat_map`): where what it needs is put, before its first loop, and how it is left. */
typedef struct Home {
    Expr *ahead;         /* the block its loops are in */
    int loops;           /* how many loops are around that */
    bool many;           /* it has more than one loop in a row */
    char *stop;          /* set when all its loops are to end, where a `break` is not enough */
    struct Home *up;
} Home;
typedef struct {
    const ClosureEnv *v; Arena *a; Span at;
    Expr *cur;           /* the block being written */
    Home *home,first;
    int loops; bool failed;
    Free *seen; bool watch;
    const char *self;    /* a body from another type is copied: what `Self` is there */
    char *label; bool body;  /* the label of the loop that is written out goes to the one its body has just been put into */
    bool ready;          /* it is one of the library's: what goes wrong in it is the call's */
    bool other;          /* it is from another function: a variable here is not what a name in it means */
    struct Part *parts;  /* what closures use of variables around them, where that is not all of one */
    Item *names_of;  /* the function whose names are in what is copied; NULL: the one at hand */
} X;
/* `v.a.b` of a variable `v` around a closure, which uses no more of it: that is what is lent to the closure or taken by it. */
typedef struct Part { const char *name,*of,*path; char *type; Expr *e; struct Part *next; } Part;

/* ---- making expressions ---- */
static Expr *mk(X *x,ExprKind k) { Expr *e=arena_alloc(x->a,sizeof(*e)); memset(e,0,sizeof(*e)); e->kind=k; e->span=x->at; return e; }
static char *fresh(X *x,const char *base) {
    size_t n=clack_plain_name(base); char *s=arena_alloc(x->a,n+16);
    snprintf(s,n+16,"%.*s'%d",(int)n,base,++*x->v->serial); return s;
}
static Expr *id(X *x,const char *n) { Expr *e=mk(x,EXPR_IDENT); e->str_val=(char *)n; return e; }
static Expr *num(X *x,int64_t n,const char *type) { Expr *e=mk(x,EXPR_INT); e->int_val=n; e->num_suffix=(char *)type; e->open=!type; return e; }
static Expr *truth(X *x,bool b) { Expr *e=mk(x,EXPR_BOOL); e->bool_val=b; return e; }
static Expr *two(X *x,ExprKind k,TokenKind op,Expr *l,Expr *r) { Expr *e=mk(x,k); e->op=op; e->lhs=l; e->rhs=r; return e; }
static Expr *un(X *x,TokenKind op,Expr *r,bool mut) { Expr *e=mk(x,EXPR_UNARY); e->op=op; e->rhs=r; e->is_mut_ref=mut; return e; }
static Expr *fn(X *x,const char *n,Expr *a) { Expr *e=mk(x,EXPR_CALL); e->callee=id(x,n); if (a) ADD(x->a,e->args,e->arg_count,a); return e; }
static Expr *path(X *x,const char *type,const char *n) {
    Expr *p=mk(x,EXPR_PATH); ADD(x->a,p->path_segs,p->path_len,(char *)type); ADD(x->a,p->path_segs,p->path_len,(char *)n);
    size_t k=strlen(type)+strlen(n)+3; p->str_val=arena_alloc(x->a,k); snprintf(p->str_val,k,"%s::%s",type,n); return p;
}
static Expr *path_fn(X *x,const char *type,const char *n,Expr *a) { Expr *e=mk(x,EXPR_CALL); e->callee=path(x,type,n); if (a) ADD(x->a,e->args,e->arg_count,a); return e; }
static Expr *method(X *x,Expr *on,const char *n,Expr *a,Expr *b) {
    Expr *e=mk(x,EXPR_METHOD_CALL); e->callee=on; e->method_name=e->str_val=(char *)n;
    if (a) ADD(x->a,e->args,e->arg_count,a);
    if (b) ADD(x->a,e->args,e->arg_count,b);
    return e;
}
static Pattern *pat(X *x,PatKind k,const char *n,bool mut) { Pattern *p=arena_alloc(x->a,sizeof(*p)); memset(p,0,sizeof(*p)); p->kind=k; p->name=(char *)n; p->is_mut=mut; p->span=x->at; return p; }
static Pattern *variant(X *x,const char *n,const char *binds) {
    Pattern *p=pat(x,PAT_ENUM,n,false); p->variant=(char *)n;
    if (binds) ADD(x->a,p->subpats,p->sub_count,eq(binds,"_")?pat(x,PAT_WILDCARD,"_",false):pat(x,PAT_IDENT,binds,false));
    return p;
}
static void put(X *x,StmtKind k,Pattern *p,TypeExpr *t,Expr *e) {
    Stmt *s=arena_alloc(x->a,sizeof(*s));
    *s=(Stmt){.kind=k,.span=e?e->span:x->at,.let_pat=p,.let_type=t,.let_mut=p && p->is_mut,.has_semi=true};
    if (k==STMT_LET) s->let_init=e; else s->expr=e;
    ADD(x->a,x->cur->stmts,x->cur->stmt_count,s);
}
static void let(X *x,const char *n,bool mut,TypeExpr *t,Expr *e) { put(x,STMT_LET,pat(x,PAT_IDENT,n,mut),t,e); }
static void run(X *x,Expr *e) { put(x,STMT_EXPR,NULL,NULL,e); }
static void set(X *x,const char *n,TokenKind op,Expr *e) { run(x,two(x,EXPR_ASSIGN,op,id(x,n),e)); }
/* Something for the block before the loops, whatever is being written now. */
static void before(X *x,const char *n,bool mut,TypeExpr *t,Expr *e) { Expr *cur=x->cur; x->cur=x->home->ahead; let(x,n,mut,t,e); x->cur=cur; }
static Expr *block(X *x) { return mk(x,EXPR_BLOCK); }
static Expr *when(X *x,Expr *c,Expr *yes,Expr *no) { Expr *e=mk(x,EXPR_IF); e->cond=c; e->then_branch=yes; e->else_branch=no; return e; }
static Expr *with_tail(X *x,Expr *tail) { Expr *b=block(x); b->tail_expr=tail; return b; }
static Expr *match2(X *x,Expr *of,Pattern *a,Expr *first,Pattern *b,Expr *second) {
    Expr *e=mk(x,EXPR_MATCH); e->cond=of;
    ADD(x->a,e->arms,e->arm_count,((MatchArm){.pat=a,.body=first,.span=x->at}));
    ADD(x->a,e->arms,e->arm_count,((MatchArm){.pat=b,.body=second,.span=x->at}));
    return e;
}
static void fail(X *x,Span at,const char *code,const char *msg,const char *note) { if (!x->failed) diag_add(x->v->d,DIAG_ERROR,code,at,msg,note); x->failed=true; }

/* ---- copies ---- */
static TypeExpr *copy_type(X *x,TypeExpr *t) {
    if (!t || !x->self) return t;
    TypeExpr *r=arena_alloc(x->a,sizeof(*r)); *r=*t; if (eq(t->name,"Self")) r->name=(char *)x->self;
    r->inner=copy_type(x,t->inner); if (t->arg_count) r->args=arena_alloc(x->a,sizeof(*r->args)*(size_t)t->arg_count);
    for (int i=0;i<t->arg_count;i++) r->args[i]=copy_type(x,t->args[i]);
    return r;
}
static Expr *copy(X *x,Expr *e,const Subst *s);
/* The names a side of `|` has got are those that the first side has for the same. */
static void same_names(X *x,Pattern *p,const Subst *own,const Subst *first,const Subst *end) {
    if ((p->kind==PAT_IDENT || p->kind==PAT_AT) && p->name) for (const Subst *k=own;k && k!=end;k=k->next) if (eq(k->to->str_val,p->name)) {
        for (const Subst *f=first;f && f!=end;f=f->next) if (eq(f->from,k->from)) { p->name=f->to->str_val; break; }
        break;
    }
    for (int i=0;i<p->sub_count;i++) same_names(x,p->subpats[i],own,first,end);
}
/* A copy of a pattern; each name it gives is a new one, and stands for that from here on. */
static Pattern *copy_pattern(X *x,Pattern *p,const Subst **s) {
    if (!p) return NULL;
    Pattern *r=arena_alloc(x->a,sizeof(*r)); *r=*p; if (x->ready) r->span=x->at;
    if (p->kind==PAT_OR) {  /* each side gives the same names */
        const Subst *first=*s; r->subpats=arena_alloc(x->a,sizeof(*r->subpats)*(size_t)p->sub_count);
        for (int i=0;i<p->sub_count;i++) { const Subst *in=*s; r->subpats[i]=copy_pattern(x,p->subpats[i],&in); if (i) same_names(x,r->subpats[i],in,first,*s); else first=in; }
        *s=first; return r;
    }
    if (x->self && p->kind==PAT_ENUM && eq(p->name,"Self")) r->name=(char *)x->self;
    if (x->self && p->kind==PAT_STRUCT && eq(p->name,"Self")) r->name=(char *)x->self;
    if (p->kind==PAT_IDENT && p->name && strcmp(p->name,"_") && !p->sub_count) { x->v->constant(x->v->sema,r,x->names_of); if (r->kind!=PAT_IDENT) return r; }  /* `matches!(id, PRIMARY)` gives nothing a name */
    if ((p->kind==PAT_IDENT || p->kind==PAT_AT) && p->name && strcmp(p->name,"_")) {
        r->name=fresh(x,p->name);
        Subst *n=arena_alloc(x->a,sizeof(*n)); *n=(Subst){p->name,id(x,r->name),*s,false}; *s=n;
    }
    if (p->sub_count) r->subpats=arena_alloc(x->a,sizeof(*r->subpats)*(size_t)p->sub_count);
    for (int i=0;i<p->sub_count;i++) r->subpats[i]=copy_pattern(x,p->subpats[i],s);
    return r;
}
static Expr **copies(X *x,Expr **v,int n,const Subst *s) {
    if (!n) return NULL;
    Expr **r=arena_alloc(x->a,sizeof(*r)*(size_t)n);
    for (int i=0;i<n;i++) r[i]=copy(x,v[i],s);
    return r;
}
static bool plain_ident(const Expr *e) { return e && e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item; }
static const char *name_of(const Expr *e) { return e->path_len?e->path_segs[0]:e->str_val; }
static void note_free(X *x,const char *n) {
    Free *f=x->seen; while (f && !eq(f->name,n)) f=f->next;
    if (x->watch && !f) { f=arena_alloc(x->a,sizeof(*f)); *f=(Free){n,x->seen}; x->seen=f; }
}
static bool in_name(char c) { return c=='_' || c=='\'' || (c>='0' && c<='9') || ((c|32)>='a' && (c|32)<='z') || (unsigned char)c>127; }
/* `{x}` and `{:w$}` name variables, too. What stands for more than a variable becomes one more argument. */
static void copy_names(X *x,Expr *r,const Subst *s) {
    int at=0; while (at<r->arg_count && at<3 && (!r->args[at] || r->args[at]->kind!=EXPR_STR)) at++;
    if (at==r->arg_count || at==3 || eq(r->method_name,"vec") || !r->args[at]->str_val || !r->args[at]->str_val) return;
    const char *t=r->args[at]->str_val,*over=t+(r->args[at]->str_len?r->args[at]->str_len:strlen(t)); StrBuf b={0}; bool changed=false;
    if (!memchr(t,'{',(size_t)(over-t))) return;
    while (t<over) {
        if (*t!='{') { sb_push_char(&b,*t++); continue; }
        if (t[1]=='{') { sb_push_str(&b,"{{"); t+=2; continue; }
        const char *end=memchr(t,'}',(size_t)(over-t)); if (!end) { sb_push_len(&b,t,(size_t)(over-t)); break; }
        for (sb_push_char(&b,*t++);t<end;) {
            size_t n=0; while (t+n<end && in_name(t[n])) n++;
            bool named=n && !(*t>='0' && *t<='9') && (t[-1]=='{' || t[n]=='$');
            if (!named) { sb_push_len(&b,t,n?n:1); t+=n?n:1; continue; }
            char *name=arena_strndup(x->a,t,n); const Subst *k=s; while (k && !eq(k->from,name)) k=k->next;
            t+=n;
            if (!k) { note_free(x,name); sb_push_str(&b,name); continue; }
            changed=true;
            if (plain_ident(k->to)) { sb_push_str(&b,name_of(k->to)); continue; }
            Expr **more=arena_alloc(x->a,sizeof(*more)*(size_t)(r->arg_count+1)); memcpy(more,r->args,sizeof(*more)*(size_t)r->arg_count); r->args=more;
            sb_printf(&b,"%d",r->arg_count-at-1); r->args[r->arg_count++]=copy(x,k->to,NULL);
        }
    }
    if (changed) { Expr *text=arena_alloc(x->a,sizeof(*text)); *text=*r->args[at]; text->str_val=arena_strndup(x->a,b.data,b.len); text->str_len=b.len; r->args[at]=text; }
    sb_free(&b);
}
/* `f(p)` of a `p` that is a `&` to what goes by lends that, and does not hand it over. */
static Expr *as_given(X *x,Expr *was,Expr *now,const Subst *s) {
    if (!plain_ident(was) || !plain_ident(now)) return now;
    for (const Subst *k=s;k;k=k->next) if (eq(k->from,name_of(was))) {
        if (!k->lent) return now;
        Expr *r=un(x,TOK_AMP,now,false); r->lent_here=true; r->known=was->known; return r;
    }
    return now;
}
/* The body of a task is a function; a copy of it is another one. */
static void copy_task(X *x,Expr *r,const Item *from) {
    Item *it=arena_alloc(x->a,sizeof(*it)); size_t n=strlen(from->name)+16; *it=*from;
    it->name=arena_alloc(x->a,n); snprintf(it->name,n,"%s_%d",from->name,++*x->v->serial); it->source_name=it->name;
    it->params=NULL; it->param_count=0; it->ret_type=copy_type(x,from->ret_type); it->body=r->rhs; r->task=it;
}
static Expr *copy(X *x,Expr *e,const Subst *s) {
    if (!e) return NULL;
    if (plain_ident(e)) {
        const char *n=name_of(e);
        for (const Subst *k=s;k;k=k->next) if (eq(k->from,n)) {
            const char *self=x->self; bool other=x->other,ready=x->ready; Item *of=x->names_of; x->self=NULL; x->names_of=NULL; x->other=x->ready=false;
            Expr *r=copy(x,k->to,NULL); x->self=self; x->names_of=of; x->other=other; x->ready=ready; if (r->kind!=EXPR_CLOSURE) r->span=e->span; r->for_var=e->for_var; if (!r->known) r->known=e->known; return r;
        }
        note_free(x,n);
    }
    if (e->kind==EXPR_UNARY && e->op==TOK_STAR && plain_ident(e->rhs?e->rhs:e->lhs)) {  /* `*p` of a `p` that is a `&` to what stands here for itself */
        Expr *p=e->rhs?e->rhs:e->lhs; const Subst *k=s; while (k && !eq(k->from,name_of(p))) k=k->next;
        if (k && k->lent) return copy(x,p,s);
    }
    Expr *r=arena_alloc(x->a,sizeof(*r)); *r=*e;
    if (x->ready) r->span=x->at;
    r->resolved_type=e->kind==EXPR_INT || e->kind==EXPR_FLOAT?e->resolved_type:NULL; r->full=NULL; r->checked=r->window=false; r->exits=NULL; r->exit_count=0; r->here_type=NULL;
    if (e->path_len) { r->path_segs=arena_alloc(x->a,sizeof(char *)*(size_t)e->path_len); memcpy(r->path_segs,e->path_segs,sizeof(char *)*(size_t)e->path_len); }
    if (x->other && plain_ident(e) && (x->v->local(x->v->sema,name_of(e),NULL) || x->v->held(x->v->sema,name_of(e)))) r->names_item=true;
    if (x->self) {
        if (e->path_len && eq(e->path_segs[0],"Self")) {
            r->path_segs[0]=(char *)x->self; size_t n=1; for (int i=0;i<e->path_len;i++) n+=strlen(r->path_segs[i])+2;
            r->str_val=arena_alloc(x->a,n); *r->str_val=0; for (int i=0;i<e->path_len;i++) { if (i) strcat(r->str_val,"::"); strcat(r->str_val,r->path_segs[i]); }
        } else if (eq(e->str_val,"Self") && e->kind!=EXPR_STR) r->str_val=(char *)x->self;
        r->cast_type=copy_type(x,e->cast_type); if (e->targ_count) { r->targs=arena_alloc(x->a,sizeof(*r->targs)*(size_t)e->targ_count); for (int i=0;i<e->targ_count;i++) r->targs[i]=copy_type(x,e->targs[i]); } r->closure_ret=copy_type(x,e->closure_ret);
    }
    r->args=copies(x,e->args,e->arg_count,s);
    if (e->kind==EXPR_CALL || e->kind==EXPR_METHOD_CALL) for (int i=0;i<e->arg_count;i++) r->args[i]=as_given(x,e->args[i],r->args[i],s);
    r->callee=copy(x,e->callee,s);
    if (e->kind==EXPR_MACRO_CALL) copy_names(x,r,s);
    if (e->field_count) {
        r->fields=arena_alloc(x->a,sizeof(*r->fields)*(size_t)e->field_count);
        for (int i=0;i<e->field_count;i++) { r->fields[i]=e->fields[i]; r->fields[i].value=copy(x,e->fields[i].value,s); }
    }
    r->cond=copy(x,e->cond,s); r->for_iter=copy(x,e->for_iter,s);
    if (e->kind==EXPR_CLOSURE) {
        const Subst *in=s; Item *of=x->names_of; if (e->home) x->names_of=e->home;
        if (e->closure_param_count) r->closure_params=arena_alloc(x->a,sizeof(Param)*(size_t)e->closure_param_count);
        for (int i=0;i<e->closure_param_count;i++) { r->closure_params[i]=e->closure_params[i]; r->closure_params[i].type=copy_type(x,e->closure_params[i].type); r->closure_params[i].pat=copy_pattern(x,e->closure_params[i].pat,&in); }
        r->rhs=r->then_branch=r->tail_expr=copy(x,e->rhs,in); r->lhs=NULL; x->names_of=of;
        if (e->task) copy_task(x,r,e->task);
        return r;
    }
    if (e->kind==EXPR_SORT) {
        const Subst *in=s; Pattern *a=copy_pattern(x,e->arms[0].pat,&in),*b=copy_pattern(x,e->arms[1].pat,&in);
        r->arms=arena_alloc(x->a,2*sizeof(*r->arms)); memset(r->arms,0,2*sizeof(*r->arms)); r->arms[0].pat=a; r->arms[1].pat=b;
        r->lhs=copy(x,e->lhs,s); r->rhs=copy(x,e->rhs,in); return r;
    }
    if (e->kind==EXPR_FOR && e->for_var) {
        Subst *n=arena_alloc(x->a,sizeof(*n)); r->for_var=fresh(x,e->for_var); *n=(Subst){e->for_var,id(x,r->for_var),s,false}; s=n;
    }
    for (int w=0;w<2;w++) {
        MatchArm *from=w?e->as_result:e->arms; int n=w?e->as_result?2:0:e->arm_count;
        if (!n) continue;
        MatchArm *to=arena_alloc(x->a,sizeof(*to)*(size_t)n);
        for (int i=0;i<n;i++) {
            const Subst *in=s; to[i]=from[i]; to[i].pat=copy_pattern(x,from[i].pat,&in);
            to[i].guard=copy(x,from[i].guard,in); to[i].body=copy(x,from[i].body,in);
        }
        if (w) r->as_result=to; else r->arms=to;
    }
    if (e->stmt_count) r->stmts=arena_alloc(x->a,sizeof(*r->stmts)*(size_t)e->stmt_count);
    for (int i=0;i<e->stmt_count;i++) {
        Stmt *st=arena_alloc(x->a,sizeof(*st)); *st=*e->stmts[i]; if (x->ready) st->span=x->at; st->let_type=copy_type(x,st->let_type);
        st->let_init=copy(x,st->let_init,s); st->expr=copy(x,st->expr,s); st->let_pat=copy_pattern(x,st->let_pat,&s);
        r->stmts[i]=st;
    }
    /* One part may be in two places, and is one in the copy as well. */
    r->lhs=!e->lhs?NULL:e->lhs==e->callee?r->callee:e->lhs==e->cond?r->cond:e->lhs==e->for_iter?r->for_iter:copy(x,e->lhs,s); r->invariant_expr=copy(x,e->invariant_expr,s);
    r->then_branch=copy(x,e->then_branch,s); r->rhs=!e->rhs?NULL:e->rhs==e->then_branch?r->then_branch:e->rhs==e->callee?r->callee:copy(x,e->rhs,s);
    r->else_branch=copy(x,e->else_branch,s); r->tail_expr=!e->tail_expr?NULL:e->tail_expr==e->then_branch?r->then_branch:e->tail_expr==e->rhs?r->rhs:copy(x,e->tail_expr,s);
    return r;
}

/* ---- looking at an expression ---- */
typedef bool (*Look)(X *,Expr *,void *);
/* Whether `f` says so of e or of something in it; a `f` that has seen to the parts itself returns through `over`. */
static bool within(X *x,Expr *e,Look f,void *with) {
    if (!e) return false;
    if (f(x,e,with)) return true;
    if (e->kind==EXPR_CLOSURE) return false;
    Expr *parts[]={e->lhs,e->rhs==e->then_branch?NULL:e->rhs,e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(*parts);i++) if (within(x,parts[i],f,with)) return true;
    for (int i=0;i<e->arg_count;i++) if (within(x,e->args[i],f,with)) return true;
    for (int i=0;i<e->field_count;i++) if (within(x,e->fields[i].value,f,with)) return true;
    for (int i=0;i<e->arm_count;i++) if (within(x,e->arms[i].guard,f,with) || within(x,e->arms[i].body,f,with)) return true;
    for (int i=0;i<e->stmt_count;i++) if (e->stmts[i]) if (within(x,e->stmts[i]->let_init,f,with) || within(x,e->stmts[i]->expr,f,with)) return true;
    return false;
}
static bool leaves(X *x,Expr *e,void *with) { (void)x; (void)with; return (e->kind==EXPR_RETURN || e->kind==EXPR_TRY) && !e->here; }
static bool has_leave(X *x,Expr *e) {
    if (!e || e->kind==EXPR_CLOSURE) return false;
    if (e->here) return false;  /* what leaves in there leaves only that */
    return within(x,e,leaves,NULL);
}
/* A `break` or `continue` of a loop around e; with `stop`, a `break` also sets that. A labelled block is a loop that only its label names. */
typedef struct Inside { const Expr *loop; const struct Inside *up; } Inside;
static bool stays(const Inside *in,const Expr *e) {
    for (;in;in=in->up) if (e->label?eq(in->loop->label,e->label):!in->loop->labelled_block) return true;
    return false;
}
static Expr *loose_in(X *x,Expr *e,const char *stop,const Inside *in);
static Expr *loose(X *x,Expr *e,const char *stop) { return loose_in(x,e,stop,NULL); }
static Expr *loose_in(X *x,Expr *e,const char *stop,const Inside *in) {
    if (!e || e->kind==EXPR_CLOSURE) return NULL;
    if ((e->kind==EXPR_BREAK || e->kind==EXPR_CONTINUE) && !stays(in,e)) {
        if (stop && e->kind==EXPR_BREAK) {
            Expr *b=block(x),*cur=x->cur,*out=mk(x,EXPR_BREAK); out->span=e->span; out->label=e->label; out->lhs=e->lhs; out->rhs=e->rhs; x->cur=b; set(x,stop,TOK_EQ,truth(x,true)); run(x,out); x->cur=cur; *e=*b;
        }
        return e;
    }
    bool loop=e->kind==EXPR_FOR || e->kind==EXPR_WHILE || e->kind==EXPR_LOOP; Expr *found=NULL,*one; Inside here={e,in};
    Expr *parts[]={e->lhs,e->rhs==e->then_branch?NULL:e->rhs,e->callee,e->cond,e->for_iter,NULL,e->else_branch,NULL};
    for (size_t i=0;i<sizeof(parts)/sizeof(*parts);i++) if ((one=loose_in(x,parts[i],stop,in)) && !(found && found->kind==EXPR_BREAK)) found=one;
    if ((one=loose_in(x,e->then_branch,stop,loop?&here:in)) && !(found && found->kind==EXPR_BREAK)) found=one;
    if (e->tail_expr!=e->then_branch && (one=loose_in(x,e->tail_expr,stop,loop?&here:in)) && !(found && found->kind==EXPR_BREAK)) found=one;
    for (int i=0;i<e->arg_count;i++) if ((one=loose_in(x,e->args[i],stop,in))) found=one;
    for (int i=0;i<e->field_count;i++) if ((one=loose_in(x,e->fields[i].value,stop,in))) found=one;
    for (int i=0;i<e->arm_count;i++) { if ((one=loose_in(x,e->arms[i].guard,stop,in))) found=one; if ((one=loose_in(x,e->arms[i].body,stop,in))) found=one; }
    for (int i=0;i<e->stmt_count;i++) if (e->stmts[i]) { if ((one=loose_in(x,e->stmts[i]->let_init,stop,in))) found=one; if ((one=loose_in(x,e->stmts[i]->expr,stop,in))) found=one; }
    return found;
}
/* What is done with the variable `n` in e. `value`: e itself goes to somebody. */
enum { READ=1, WRITTEN=2, GIVEN=4 };
/* What `it` holds of an iterator chain (Binding.chain), also where a held closure has it through a reference: `*it'3`, see clack_hold. */
static int chain_of(X *x,Expr *e) {
    if (e && e->kind==EXPR_UNARY && e->op==TOK_STAR) { e=e->rhs?e->rhs:e->lhs; if (!plain_ident(e) || !strchr(name_of(e),'\'')) return 0; }
    return plain_ident(e)?x->v->is_chain(x->v->sema,name_of(e)):0;
}
static bool turned_ident(X *x,Expr *e) { return chain_of(x,e)==2; }
static bool steps_name(const char *n);
static Expr *root_of(Expr *e) {
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || (e->kind==EXPR_UNARY && e->op==TOK_STAR))) e=e->kind==EXPR_UNARY?e->rhs?e->rhs:e->lhs:e->lhs?e->lhs:e->callee;
    return e;
}
static bool is_var(Expr *e,const char *n) { return plain_ident(e) && eq(name_of(e),n); }
/* Whether a pattern gives something the name n: from there on it is not the variable around the closure. */
static bool renames(const Pattern *p,const char *n) {
    if (!p) return false;
    if ((p->kind==PAT_IDENT || p->kind==PAT_AT) && eq(p->name,n)) return true;
    for (int i=0;i<p->sub_count;i++) if (renames(p->subpats[i],n)) return true;
    return false;
}
static int uses(X *x,Expr *e,const char *n,bool value) {
    static const char *const shows[]={"println","print","eprintln","eprint","format","panic","assert","assert_eq","assert_ne","debug_assert","unreachable","todo","unimplemented",NULL};
    static const char *const by_value[]={"into_iter","unwrap","expect","unwrap_or","unwrap_or_else","unwrap_or_default","ok","err","ok_or","ok_or_else","map","and_then","map_err","or_else",NULL};
    if (!e) return 0;
    if (plain_ident(e)) return eq(name_of(e),n)?READ|(value?GIVEN:0):0;
    int u=0;
    switch (e->kind) {
    case EXPR_FIELD:return uses(x,e->lhs?e->lhs:e->callee,n,false);
    case EXPR_INDEX:return uses(x,e->lhs,n,false)|uses(x,e->rhs,n,true);
    case EXPR_UNARY:
        if (e->op==TOK_AMP && e->is_mut_ref && is_var(root_of(e->rhs),n)) u|=WRITTEN;
        return u|uses(x,e->rhs?e->rhs:e->lhs,n,false);
    case EXPR_ASSIGN:
        if (is_var(root_of(e->lhs),n)) u|=WRITTEN;
        return u|uses(x,e->lhs,n,false)|uses(x,e->rhs,n,true);
    case EXPR_BINARY:return uses(x,e->lhs,n,e->op==TOK_PLUS)|uses(x,e->rhs,n,false);
    case EXPR_CAST:return uses(x,e->rhs?e->rhs:e->lhs,n,false);
    case EXPR_METHOD_CALL: {
        Expr *on=e->callee?e->callee:e->lhs; int how=0;
        Item *f=e->means && eq(e->means->name,e->method_name) && e->means->param_count && e->means->params[0].is_self?e->means:NULL;
        if (e->of_lists && !f) how=0;  /* of a text, a list or a map, whatever types of the program have a method of that name */
        else if (is_var(root_of(on),n)) how=f?!f->params[0].self_ref?1:f->params[0].self_mut?2:3:x->v->takes(x->v->sema,e->method_name,on==root_of(on)?x->v->local(x->v->sema,n,NULL):NULL);  /* the program's own method: 1 by value, 2 `&mut self`, 3 `&self` */
        if (is_var(root_of(on),n) && (how==2 || (!how && clack_mutates_receiver(e->method_name)) || (is_var(on,n) && turned_ident(x,on) && steps_name(e->method_name)))) u|=WRITTEN;
        u|=uses(x,on,n,how==1 || (!how && one_of(e->method_name,by_value)));
        for (int i=0;i<e->arg_count;i++) u|=uses(x,e->args[i],n,true);
        return u;
    }
    case EXPR_CALL: {
        const Expr *f=e->callee?e->callee:e->lhs; const char *made=f && f->path_len==2 && eq(f->path_segs[0],"serde_json")?f->path_segs[1]:NULL;
        if (!made || strlen(made)<3 || !eq(made+strlen(made)-2,"__")) break;
        for (int i=0;i<e->arg_count;i++) u|=uses(x,e->args[i],n,false);  /* what `json!` is made of takes references */
        return u;
    }
    case EXPR_MACRO_CALL: { bool look=one_of(e->method_name,shows); for (int i=0;i<e->arg_count;i++) u|=uses(x,e->args[i],n,!look); return u; }
    case EXPR_CLOSURE: {
        for (int i=0;i<e->closure_param_count;i++) if (renames(e->closure_params[i].pat,n)) return 0;
        int in=uses(x,e->rhs,n,true); return in && e->moves?in|GIVEN:in;
    }
    case EXPR_MATCH:u=uses(x,e->cond,n,false); break;
    case EXPR_FOR:if (e->for_var && eq(e->for_var,n)) return uses(x,e->for_iter,n,true); break;
    default:break;
    }
    for (int i=0;i<e->stmt_count;i++) if (renames(e->stmts[i]->let_pat,n)) {
        for (int k=0;k<=i;k++) u|=uses(x,e->stmts[k]->let_init,n,true)|uses(x,e->stmts[k]->expr,n,true);
        return u;
    }
    Expr *parts[]={e->lhs,e->rhs==e->then_branch?NULL:e->rhs,e->callee,e->kind==EXPR_MATCH?NULL:e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(*parts);i++) u|=uses(x,parts[i],n,true);
    for (int i=0;i<e->arg_count;i++) u|=uses(x,e->args[i],n,true);
    for (int i=0;i<e->field_count;i++) u|=uses(x,e->fields[i].value,n,true);
    for (int i=0;i<e->arm_count;i++) if (!renames(e->arms[i].pat,n)) u|=uses(x,e->arms[i].guard,n,false)|uses(x,e->arms[i].body,n,true);
    for (int i=0;i<e->stmt_count;i++) u|=uses(x,e->stmts[i]->let_init,n,true)|uses(x,e->stmts[i]->expr,n,true);
    return u;
}
static Part *part_of(X *x,const char *n) { Part *p=x->parts; while (p && !eq(p->name,n)) p=p->next; return p; }
static char *type_named(X *x,const char *n,bool *mut) { Part *p=part_of(x,n); if (p && mut) *mut=false; return p?p->type:x->v->local(x->v->sema,n,mut); }
static Expr *var(X *x,const char *n) { Part *p=part_of(x,n); return p?copy(x,p->e,NULL):id(x,n); }
/* The variables around a closure that it names. */
static Free *captured(X *x,Expr *f) {
    Free *was=x->seen,*all; int serial=*x->v->serial; bool watch=x->watch;
    x->seen=NULL; x->watch=true; copy(x,f,NULL); all=x->seen; x->seen=was; x->watch=watch; *x->v->serial=serial;
    Free *r=NULL;
    for (Free *k=all;k;k=k->next) if (type_named(x,k->name,NULL)) { Free *n=arena_alloc(x->a,sizeof(*n)); *n=(Free){k->name,r}; r=n; }
    return r;
}

/* ---- parts of variables ---- */
typedef struct Split { const char *of; bool moves,put; const Expr *skip; Part *found; } Split;
static const char *field_of(const Expr *e) { return e->kind==EXPR_FIELD?e->method_name?e->method_name:e->str_val:NULL; }
static const TypeExpr *known(const Expr *e) { const TypeExpr *t=e->known; while (t && t->kind==TY_INFER) t=t->inner; return t; }
static bool in_tuple(const Expr *e) { const TypeExpr *t=known(e); return t && t->kind==TY_TUPLE && t->arg_count; }
/* The longest part of the variable that can be lent or taken for itself: through structs and tuples that are in it, not through what it points to. */
static Expr *own_part(X *x,Expr *e,const Split *w,char **path,char **type) {
    if (is_var(e,w->of)) { *path=""; *type=x->v->local(x->v->sema,w->of,NULL); return e; }
    if (e->kind!=EXPR_FIELD || !field_of(e)) return NULL;
    Expr *in=e->lhs?e->lhs:e->callee; char *up,*t; Expr *p=in?own_part(x,in,w,&up,&t):NULL;
    if (!p || p!=in) { if (p) { *path=up; *type=t; } return p; }
    const char *s=t; if (!w->moves) { if (!strncmp(s,"&mut ",5)) s+=5; else if (*s=='&') s++; }
    *path=up; *type=t; if (e->in_pointer) return p;
    bool tuple=in_tuple(in); if (!tuple && (!x->v->own_type(x->v->sema,s) || x->v->takes(x->v->sema,"deref",s))) return p;
    char *of=tuple?NULL:x->v->type_of(x->v->sema,copy(x,e,NULL)); const TypeExpr *is=known(e);
    if (!of || *of=='_') of=is && is->kind==TY_NAMED && is->name && !is->arg_count?is->name:is && (tuple || is->kind==TY_TUPLE)?"_":NULL;
    if (!of || *of=='!') return p;
    if (w->moves && x->v->takes(x->v->sema,"drop",s) && x->v->copied(x->v->sema,of)!=1) return p;
    size_t n=strlen(up)+strlen(field_of(e))+2; *path=arena_alloc(x->a,n); snprintf(*path,n,"%s.%s",up,field_of(e)); *type=of; return e;
}
static bool goes_into(const char *path,const char *part) { size_t n=strlen(part); return !strncmp(path,part,n) && (!path[n] || path[n]=='.'); }
static bool split_at(X *x,Expr *e,void *with) {
    Split *w=with;
    if (e==w->skip) { w->skip=e->kind==EXPR_FIELD?e->lhs?e->lhs:e->callee:NULL; return false; }
    if (e->kind==EXPR_CLOSURE) return within(x,e->rhs,split_at,w);
    if (e->as_result) return true;
    if (e->kind==EXPR_CALL && e->callee && e->callee->kind==EXPR_FIELD && is_var(root_of(e->callee),w->of)) return true;
    if (e->kind!=EXPR_FIELD || !is_var(root_of(e),w->of)) return false;
    char *path,*type; Expr *p=own_part(x,e,w,&path,&type);
    if (!p) return false;  /* `v.a[i].b`: `v.a` comes later */
    if (p->kind!=EXPR_FIELD) return true;
    if (!w->put) {
        Part *one=arena_alloc(x->a,sizeof(*one)); *one=(Part){.name=fresh(x,w->of),.of=w->of,.path=path,.type=type,.e=copy(x,p,NULL),.next=w->found}; w->found=one;
        w->skip=e->lhs?e->lhs:e->callee; return false;
    }
    for (Expr *at=p;at->kind==EXPR_FIELD;at=at->lhs?at->lhs:at->callee) {  /* the shortest one of them is what the closure has */
        char *is,*t; if (own_part(x,at,w,&is,&t)!=at) break;
        for (Part *k=w->found;k;k=k->next) if (eq(k->path,is)) { Span span=at->span; *at=*id(x,k->name); at->span=span; w->skip=NULL; return false; }
    }
    return true;
}
/* The closure with a name of its own for each part it uses, where it uses no variable as a whole. */
static Expr *by_parts(X *x,Expr *f) {
    for (Free *k=captured(x,f);k;k=k->next) {
        const char *t=part_of(x,k->name)?NULL:x->v->local(x->v->sema,k->name,NULL); if (!t) continue;
        const char *s=t; if (!f->moves) { if (!strncmp(s,"&mut ",5)) s+=5; else if (*s=='&') s++; }
        if (*s!='_' && !eq(s,"tuple") && !x->v->own_type(x->v->sema,s)) continue;
        Split w={.of=k->name,.moves=f->moves}; Expr *g=copy(x,f,NULL);
        if (within(x,g->rhs,split_at,&w) || !w.found) continue;
        Part *left=NULL;
        for (Part *p=w.found,*next;p;p=next) {
            bool in=false; next=p->next;
            for (Part *o=left;o && !in;o=o->next) in=goes_into(p->path,o->path);
            for (Part *o=next;o && !in;o=o->next) in=goes_into(p->path,o->path);
            if (!in) { p->next=left; left=p; }
        }
        w.found=left; w.put=true; w.skip=NULL;
        if (within(x,g->rhs,split_at,&w)) continue;
        g->then_branch=g->tail_expr=g->rhs;
        Part *was=x->parts,*last=left; while (last->next) last=last->next;
        last->next=was; x->parts=left; bool whole=false;
        for (Free *o=captured(x,g);o;o=o->next) whole|=eq(o->name,k->name);
        if (whole) x->parts=was; else f=g;
    }
    return f;
}

static bool number(const char *n);
/* ---- using a closure ---- */
/* The closure that `{ let a = b.clone(); move |x| .. }` gives; NULL for any other. */
static Expr *in_block(Expr *f) {
    while (f && f->kind==EXPR_BLOCK && !f->async_block && !f->apart && !f->label) f=f->tail_expr;
    return f && f->kind==EXPR_CLOSURE && !f->task?f:NULL;
}
/* The closure an argument is, or that the variable it names holds; NULL for anything else. */
static Expr *closure_of(X *x,Expr *f) {
    while (f && f->kind==EXPR_UNARY && f->op==TOK_AMP) f=f->rhs?f->rhs:f->lhs;
    if (f && (f->kind==EXPR_CLOSURE || in_block(f))) return in_block(f)?in_block(f):f;
    return plain_ident(f)?x->v->held(x->v->sema,name_of(f)):NULL;
}
static bool callable(X *x,Expr *f) { return f && (closure_of(x,f) || f->kind==EXPR_PATH || f->kind==EXPR_IDENT); }
/* `move`: what it names is its own from where it is made. Each such name is a variable of its own, made before the rest. */
static Expr *own_captures(X *x,Expr *f) {
    if (f && f->kind==EXPR_BLOCK && in_block(f)) {  /* what is before the closure is done once, where it is made */
        const Subst *s=NULL; Expr *cur=x->cur; x->cur=x->home->ahead;
        for (;f->kind==EXPR_BLOCK;f=f->tail_expr) for (int i=0;i<f->stmt_count;i++) {
            Stmt *st=arena_alloc(x->a,sizeof(*st)); *st=*f->stmts[i];
            st->let_init=copy(x,st->let_init,s); st->expr=copy(x,st->expr,s); st->let_pat=copy_pattern(x,st->let_pat,&s); ADD(x->a,x->cur->stmts,x->cur->stmt_count,st);
        }
        f=copy(x,f,s); x->cur=cur;

    }
    if (!f || f->kind!=EXPR_CLOSURE || !f->moves) return f;
    const Subst *s=NULL; f=by_parts(x,f);
    for (Free *k=captured(x,f);k;k=k->next) {
        char *n=fresh(x,k->name); before(x,n,true,NULL,var(x,k->name));
        Subst *one=arena_alloc(x->a,sizeof(*one)); *one=(Subst){k->name,id(x,n),s,false}; s=one;
    }
    f=copy(x,f,s); f->moves=false; return f;
}
/* Two closures that are there at the same time: what one changes, the other cannot even look at. */
static void together(X *x,Expr *a,Expr *b) {
    a=closure_of(x,a); b=closure_of(x,b);
    if (!a || !b || a==b) return;
    for (Free *k=captured(x,a);k;k=k->next) {
        int one=uses(x,a->rhs,k->name,true),other=uses(x,b->rhs,k->name,true); bool named=false;
        for (Free *j=captured(x,b);j;j=j->next) named|=eq(j->name,k->name);
        if (!named || !((one|other)&WRITTEN)) continue;
        fail(x,b->span,"CL4004","conflicting access to borrowed value",k->name);
    }
}
static bool whole_type(const TypeExpr *t) {
    if (!t) return true;
    if (t->kind==TY_INFER || eq(t->name,"_") || !whole_type(t->inner)) return false;
    for (int i=0;i<t->arg_count;i++) if (!whole_type(t->args[i])) return false;
    return true;
}
/* What a chain finds, where generic.c knows it to be a text or a number: `None` alone does not say it. */
static TypeExpr *found_type(X *x,const Expr *e) {
    const TypeExpr *t=e->known; while (t && t->kind==TY_INFER) t=t->inner;
    if (!t || t->kind!=TY_NAMED || !eq(t->name,"Option") || t->arg_count!=1) return NULL;
    t=t->args[0]; while (t && t->kind==TY_INFER) t=t->inner;
    bool lent=t && t->kind==TY_REF && !t->is_mut; if (lent) for (t=t->inner;t && t->kind==TY_INFER;) t=t->inner;
    if (!t || t->kind!=TY_NAMED || t->arg_count || !(eq(t->name,"str") || eq(t->name,"String") || (!lent && (eq(t->name,"usize") || eq(t->name,"char") || eq(t->name,"bool"))))) return NULL;
    TypeExpr *all=arena_alloc(x->a,3*sizeof(*all)); memset(all,0,3*sizeof(*all));
    all[0]=(TypeExpr){.kind=TY_NAMED,.name="Option",.span=x->at,.arg_count=1,.args=arena_alloc(x->a,sizeof(*all->args))};
    all[2]=(TypeExpr){.kind=TY_NAMED,.name=lent?"str":t->name,.span=x->at}; all[1]=(TypeExpr){.kind=TY_REF,.span=x->at,.inner=&all[2]};
    all->args[0]=lent?&all[1]:&all[2]; return all;
}
static Expr *value_of(X *x,Elem v) {
    if (!v.two) return plain_ident(v.e)?copy(x,v.e,NULL):v.e;
    Expr *e=mk(x,EXPR_TUPLE); ADD(x->a,e->args,e->arg_count,value_of(x,v.two[0])); ADD(x->a,e->args,e->arg_count,value_of(x,v.two[1]));
    if (v.as) { char *n=fresh(x,"pair"); let(x,n,false,v.as,e); return id(x,n); }
    return e;
}
/* The same with a name for each part, so that it can be looked at more than once. */
static Elem kept(X *x,Elem v,const char *base) {
    if (v.two) { v.two[0]=kept(x,v.two[0],base); v.two[1]=kept(x,v.two[1],base); return v; }
    if (plain_ident(v.e)) return v;
    if (v.e->kind==EXPR_TUPLE && v.e->arg_count==2) {
        Elem *both=arena_alloc(x->a,2*sizeof(*both)); both[0]=kept(x,(Elem){v.e->args[0],NULL,NULL},base); both[1]=kept(x,(Elem){v.e->args[1],NULL,NULL},base);
        return (Elem){NULL,both,v.as};
    }
    char *n=fresh(x,base); let(x,n,false,v.e->kind==EXPR_TUPLE?v.as:NULL,v.e); return (Elem){id(x,n),NULL,NULL};  /* what is a `&` in a tuple stays one */
}
/* `lent`: the closure gets a `&` to the value, which stands here for itself. */
static void bind(X *x,const Param *p,Pattern *q,int refs,Elem v,bool lent,const Subst **s) {
    for (;q->kind==PAT_REF;q=q->subpats[0]) refs++;
    bool through=lent && !refs;  /* `|(a, _)|` of what is lent looks at the parts */
    if (lent && refs) refs--;
    if (q->kind==PAT_TUPLE && q->sub_count==2 && v.two) {
        for (int i=0;i<2;i++) bind(x,NULL,q->subpats[i],0,v.two[i],false,s);
        return;
    }
    TypeExpr *t=p?p->type:NULL;
    if (lent && t && !p->once) t=t->kind==TY_REF?t->inner:NULL;
    if (lent && q->kind==PAT_IDENT && !q->is_mut && plain_ident(v.e)) t=NULL;  /* `|t: &String|` only looks at it: a `let` of that type would take it */
    if (t && !whole_type(t)) t=NULL;
    if (q->kind==PAT_WILDCARD) { if (!v.two && !plain_ident(v.e)) run(x,v.e); return; }
    if (q->kind==PAT_IDENT && !q->is_mut && !t && !refs && !v.two) {
        if (!plain_ident(v.e)) v=kept(x,v,q->name);
        Subst *n=arena_alloc(x->a,sizeof(*n)); *n=(Subst){q->name,v.e,*s,lent}; *s=n; return;
    }
    Expr *e=value_of(x,v);
    while (refs-->0) e=un(x,TOK_STAR,e,false);
    if (through && !v.two && q->kind!=PAT_IDENT) e=un(x,TOK_AMP,e,false);
    q=copy_pattern(x,q,s);
    put(x,STMT_LET,q,t,e);
}
/* What `f(args)` gives. What it takes to get there goes into the block being written. */
static Expr *apply(X *x,Expr *f,Elem *args,int n,bool lent) {
    static const char *const kinds[]={"str","String","ToString","Clone","char","Vec","Option","Result","Map","AsRef","Into",NULL};
    static const char *const made[]={"new","from","with_capacity","from_utf8","from_str","from_u32","from_digit","default",NULL};
    Expr *c=closure_of(x,f);
    if (!c) {
        while (f->kind==EXPR_UNARY && f->op==TOK_AMP) f=f->rhs?f->rhs:f->lhs;
        const char *of=f->path_len>1?f->path_segs[f->path_len-2]:NULL,*name=f->path_len?f->path_segs[f->path_len-1]:f->str_val;
        int least,most;
        bool other=of && ((*of>='A' && *of<='Z') || number(of)) && !x->v->own_type(x->v->sema,of) && strncmp(name,"from",4) && strncmp(name,"with_",5) && strncmp(name,"parse",5) && *name>='a' && *name<='z';
        if (of && n && !one_of(name,made) && (one_of(of,kinds) || other || clack_library_args(of,name,&least,&most))) {
            Expr *e=method(x,value_of(x,args[0]),name,n>1?value_of(x,args[1]):NULL,NULL); e->span=f->span; return e;
        }
        Expr *e=mk(x,EXPR_CALL); e->span=f->span; e->callee=copy(x,f,NULL);
        for (int i=0;i<n;i++) { Expr *a=value_of(x,args[i]); if (lent) a=un(x,TOK_AMP,a,false); ADD(x->a,e->args,e->arg_count,a); }
        return e;
    }
    if (c->closure_param_count!=n) { fail(x,c->span,"CL3006",n==1?"this closure has to take one argument":n?"this closure has to take two arguments":"this closure has to take no argument",NULL); return mk(x,EXPR_TUPLE); }
    Expr *out=loose(x,c->rhs,NULL);
    if (out) { fail(x,out->span,"CL3013",out->kind==EXPR_BREAK?"`break` outside a loop":"`continue` outside a loop","It is in a closure, and cannot reach a loop around that."); return mk(x,EXPR_TUPLE); }
    const Subst *s=NULL;
    for (int i=0;i<n;i++) bind(x,&c->closure_params[i],c->closure_params[i].pat,0,args[i],lent,&s);
    Item *was=x->names_of; if (c->home) x->names_of=c->home;
    Expr *body=copy(x,c->rhs,s); x->names_of=was;
    if (c->home && c->home!=x->v->here(x->v->sema)) {  /* its names are those of where it was made */
        if (body->kind!=EXPR_BLOCK || body->home) body=with_tail(x,body);
        body->home=c->home;
        if (!has_leave(x,body) && !c->closure_ret) return body;
    }
    if (!has_leave(x,body)) {
        bool taken=false; for (int i=0;i<n;i++) taken|=c->closure_params[i].pat->kind!=PAT_IDENT;  /* `|(_, v)| v` */
        if (!c->closure_ret && c->gives_refs && ((taken && plain_ident(body)) || body->kind==EXPR_BLOCK || body->kind==EXPR_UNSAFE || body->kind==EXPR_IF || body->kind==EXPR_MATCH)) {  /* else what is a `&` in there would be taken for a value */
            char *r=fresh(x,"value"); let(x,r,false,c->gives_refs,body); return id(x,r);
        }
        if (!c->closure_ret || !whole_type(c->closure_ret) || (c->closure_ret->kind==TY_TUPLE && !c->closure_ret->arg_count)) return body;
        char *r=fresh(x,"value"); let(x,r,false,c->closure_ret,body); return id(x,r);
    }
    Expr *b=body->kind==EXPR_BLOCK?body:with_tail(x,body);
    b->here=true; b->closure_ret=c->closure_ret?c->closure_ret:c->result; return b;
}

/* `for x in o` of an Option or a Result: a loop over a list of one or none, which takes the place of `on` in e. */
void clack_over_option(Arena *a,Expr *e,Expr *on,bool ok,bool lend,bool mut,int serial) {
    Span at=e->span; char *n=arena_alloc(a,24); snprintf(n,24,"item'%d",serial);
#define NEW(v,k) Expr *v=arena_alloc(a,sizeof(*v)); memset(v,0,sizeof(*v)); v->kind=k; v->span=at; v->resolved_type="_"
    NEW(name,EXPR_IDENT); name->str_val=n; NEW(one,EXPR_MACRO_CALL); one->method_name=one->str_val="vec"; one->args=arena_alloc(a,sizeof(Expr *)); one->args[0]=name; one->arg_count=1;
    NEW(path,EXPR_PATH); path->path_len=2; path->path_segs=arena_alloc(a,2*sizeof(char *)); path->path_segs[0]="Vec"; path->path_segs[1]="new"; path->str_val="Vec::new";
    NEW(none,EXPR_CALL); none->callee=path;
    if (on==e) { on=arena_alloc(a,sizeof(*on)); *on=*e; }
    if (lend) { NEW(ref,EXPR_UNARY); ref->op=TOK_AMP; ref->is_mut_ref=mut; ref->rhs=on; on=ref; }
    Pattern *p=arena_alloc(a,3*sizeof(*p)); memset(p,0,3*sizeof(*p));
    p[0]=(Pattern){.kind=PAT_ENUM,.span=at,.name=ok?"Ok":"Some",.variant=ok?"Ok":"Some"}; p[0].subpats=arena_alloc(a,sizeof(Pattern *)); p[0].subpats[0]=&p[1]; p[0].sub_count=1; p[1]=(Pattern){.kind=PAT_IDENT,.name=n,.span=at}; p[2]=(Pattern){.kind=PAT_WILDCARD,.span=at};
    NEW(m,EXPR_MATCH); m->cond=on; m->arms=arena_alloc(a,2*sizeof(MatchArm)); memset(m->arms,0,2*sizeof(MatchArm)); m->arm_count=2;
    m->arms[0]=(MatchArm){.pat=&p[0],.body=one,.span=at}; m->arms[1]=(MatchArm){.pat=&p[2],.body=none,.span=at};
#undef NEW
    *e=*m;
}
/* ---- chains ---- */
typedef enum { MAP, FILTER, FILTER_MAP, FLAT_MAP, FLATTEN, ENUMERATE, REV, TAKE, SKIP, TAKE_WHILE, SKIP_WHILE, MAP_WHILE, ZIP, CHAIN, CLONED, COPIED, STEP_BY, INSPECT, SCAN, PEEKABLE, FUSE, BY_REF, NO_STAGE } Kind;
static const struct { const char *name; int args; } adapters[]={{"map",1},{"filter",1},{"filter_map",1},{"flat_map",1},{"flatten",0},{"enumerate",0},{"rev",0},{"take",1},{"skip",1},
    {"take_while",1},{"skip_while",1},{"map_while",1},{"zip",1},{"chain",1},{"cloned",0},{"copied",0},{"step_by",1},{"inspect",1},{"scan",2},{"peekable",0},{"fuse",0},{"by_ref",0}};
typedef struct Chain Chain;
typedef struct Stage { Kind kind; Expr *f; Chain *other; char *state,*list,*end,*flag; bool changes; Home *home; struct Stage *next; } Stage;  /* `state`: the variable it keeps between two values */
struct Chain { Expr *from; bool reversed,popped;  /* it stays, and gives up one after another */
    Stage *first,*last; Span at; };
typedef enum { COLLECT, SUM, PRODUCT, COUNT, FOLD, RFOLD, FOR_EACH, ANY, ALL, FIND, FIND_MAP, POSITION, MIN, MAX, MIN_BY, MAX_BY, MIN_BY_KEY, MAX_BY_KEY, LAST, NEXT, NTH, PARTITION, UNZIP, RPOSITION, TRY_FOLD, TRY_FOR_EACH, REDUCE, BODY, NO_END } EndKind;
static const struct { const char *name; int args; } ends[]={{"collect",0},{"sum",0},{"product",0},{"count",0},{"fold",2},{"rfold",2},{"for_each",1},{"any",1},{"all",1},{"find",1},{"find_map",1},
    {"position",1},{"min",0},{"max",0},{"min_by",1},{"max_by",1},{"min_by_key",1},{"max_by_key",1},{"last",0},{"next",0},{"nth",1},{"partition",1},{"unzip",0},{"rposition",1},{"try_fold",2},{"try_for_each",1},{"reduce",1}};
typedef enum { TO_VEC, TO_STRING, TO_MAP, TO_SET, TO_DEQUE, TO_NOTHING } Into;
typedef struct { EndKind kind; Home *home; Expr *f; char *a,*b; Into into; int wrapped; /* 1: Result, 2: Option */ Expr *body; char *var; Stage *rest; } End;

static Expr *receiver(Expr *e) { return e->callee?e->callee:e->lhs; }
static Kind adapter(Expr *e) {
    if (e && e->kind==EXPR_METHOD_CALL) for (int i=0;i<NO_STAGE;i++) if (eq(e->method_name,adapters[i].name) && e->arg_count==adapters[i].args) return (Kind)i;
    return NO_STAGE;
}
static EndKind end_of(Expr *e) {
    if (e && e->kind==EXPR_METHOD_CALL) for (int i=0;i<BODY;i++) if (eq(e->method_name,ends[i].name) && e->arg_count==ends[i].args) return (EndKind)i;
    return NO_END;
}
static bool iterates(X *x,Expr *e);
/* `std::iter::once(x)` and the like: which of them. */
static const char *maker(Expr *e) {
    static const char *const names[]={"once","empty","repeat","repeat_n","repeat_with","from_fn",NULL};
    Expr *f=e->kind==EXPR_CALL?receiver(e):NULL; if (!f || f->path_len<2 || !eq(f->path_segs[f->path_len-2],"iter")) return NULL;
    const char *n=f->path_segs[f->path_len-1]; return one_of(n,names) && e->arg_count==(eq(n,"empty")?0:eq(n,"repeat_n")?2:1)?n:NULL;
}
/* A chain has no methods of the program, and must not be looked at for its type: that would write it out as a list. */
static bool from_library(X *x,Expr *e) { return !e->of_type && !(e->means && eq(e->means->name,e->method_name)) && (e->of_lists || !x->v->any_own(x->v->sema,e->method_name) || iterates(x,receiver(e)) || !x->v->own(x->v->sema,e->method_name,receiver(e))); }
/* Whether e gives one value after another. A list with a name is not one in Rust either, unless a chain was put into it. */
static bool iterates(X *x,Expr *e) {
    static const char *const sources[]={"iter","iter_mut","into_iter","chars","bytes","lines","split","keys","values","into_values","into_keys","char_indices","values_mut","split_whitespace",
        "split_ascii_whitespace","splitn","rsplitn","rsplit","split_inclusive","split_terminator","matches","match_indices","windows","chunks","chunks_exact","chunks_mut","chunks_exact_mut","rchunks_mut","split_mut","from_end__","rchunks","chunk_by","drain","drain__","splice__","extract_if__","split_by__","splitn_by__","rsplitn_by__","rsplit_by__","split_inclusive_by__",
        "rsplit_terminator","rmatches","rmatch_indices","encode_utf16",NULL};
    if (!e) return false;
    if (e->each) return true;
    if (e->kind==EXPR_CALL) { Expr *f=receiver(e); return maker(e)!=NULL || (f && !e->arg_count && f->path_len>1 && eq(f->path_segs[f->path_len-1],"args") && eq(f->path_segs[f->path_len-2],"env")); }
    if (e->kind==EXPR_RANGE) return e->lhs!=NULL;
    if (e->kind==EXPR_IDENT || e->kind==EXPR_UNARY) return chain_of(x,e)!=0;
    if (e->kind!=EXPR_METHOD_CALL) return false;
    if (one_of(e->method_name,sources)) return from_library(x,e);
    if (eq(e->method_name,"clone") && !e->arg_count && receiver(e) && (plain_ident(receiver(e)) || receiver(e)->kind==EXPR_UNARY)) return iterates(x,receiver(e));  /* another one from there on */
    return adapter(e)!=NO_STAGE && iterates(x,receiver(e));
}
static Stage *stage(X *x,Kind k,Expr *f) { Stage *s=arena_alloc(x->a,sizeof(*s)); *s=(Stage){.kind=k,.f=f,.home=x->home}; return s; }
/* What `x.iter()` and `&x` go through without taking it; NULL for anything else. */
static Expr *lent_list(X *x,Expr *e) {
    if (e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref) return e->rhs?e->rhs:e->lhs;
    return e->kind==EXPR_METHOD_CALL && eq(e->method_name,"iter") && !e->arg_count && from_library(x,e)?receiver(e):NULL;
}
/* `cell.borrow().iter()`: the list stays where it is, and is seen through what `borrow()` gave. */
static Expr *seen_there(X *x,Expr *of) {
    if (of->kind==EXPR_METHOD_CALL && !of->arg_count && eq(of->method_name,"deref")) of=un(x,TOK_STAR,of,false);
    const Expr *in=of; while (in && in->kind==EXPR_FIELD) in=in->lhs?in->lhs:in->callee;  /* `m[&k].list.iter()`: a part of what is there. Of a value made here the part is taken */
    bool part=of->kind==EXPR_METHOD_CALL && of->of_range && eq(of->method_name,"slice");  /* `v[1..].iter()`: a part of v, no copy of it */
    const TypeExpr *gives=in && in!=of && (in->kind==EXPR_CALL || in->kind==EXPR_METHOD_CALL)?known(in):NULL; part|=gives && gives->kind==TY_REF;  /* `c.deref().list.iter()`: of what a reference leads to */
    return part || (in && (in->kind==EXPR_INDEX || (in->kind==EXPR_UNARY && in->op==TOK_STAR)))?un(x,TOK_AMP,of,false):of;
}
static bool is_place(Expr *e) {
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || (e->kind==EXPR_UNARY && e->op==TOK_STAR))) e=e->kind==EXPR_UNARY?e->rhs?e->rhs:e->lhs:e->lhs?e->lhs:e->callee;
    return e && (e->kind==EXPR_IDENT || e->kind==EXPR_PATH);
}
static void append(Chain *c,Stage *s) { if (c->last) c->last->next=s; else c->first=s; c->last=s; }
static Expr *collected(X *x,Chain *c);
static bool simple(Expr *e) {
    if (!e) return true;
    if (e->kind==EXPR_INT || e->kind==EXPR_FLOAT || e->kind==EXPR_BOOL || e->kind==EXPR_CHAR || e->kind==EXPR_STR || e->kind==EXPR_IDENT || e->kind==EXPR_PATH) return true;
    if (e->kind==EXPR_FIELD) return simple(e->lhs?e->lhs:e->callee);
    if (e->kind==EXPR_BINARY) return simple(e->lhs) && simple(e->rhs);
    if (e->kind==EXPR_CAST || e->kind==EXPR_UNARY) return simple(e->rhs?e->rhs:e->lhs);
    return e->kind==EXPR_METHOD_CALL && eq(e->method_name,"len") && !e->arg_count && simple(receiver(e));
}
static Expr *lambda(X *x,const char *n,Expr *gives) {
    Expr *c=mk(x,EXPR_CLOSURE); ADD(x->a,c->closure_params,c->closure_param_count,((Param){.name=(char *)n,.pat=pat(x,strcmp(n,"_")?PAT_IDENT:PAT_WILDCARD,n,false),.span=x->at}));
    c->rhs=c->then_branch=c->tail_expr=gives; return c;
}
static Expr *without_argument(X *x,Expr *f) {  /* `|| x` where something is given all the same */
    Expr *c=arena_alloc(x->a,sizeof(*c)); *c=*f; c->closure_params=NULL; c->closure_param_count=0;
    ADD(x->a,c->closure_params,c->closure_param_count,((Param){.name="_",.pat=pat(x,PAT_WILDCARD,"_",false),.span=x->at})); return c;
}
static bool is_map(X *x,Expr *e) {
    const TypeExpr *of=known(e); while (of && of->kind==TY_REF) { of=of->inner; while (of && of->kind==TY_INFER) of=of->inner; }
    if (of && of->kind==TY_NAMED && of->name && eq(of->name,"Map")) return true;
    char *t=x->v->type_of(x->v->sema,e); while (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1; size_t n=t?strcspn(t,"<"):0;
    return n>=3 && !strncmp(t+n-3,"Map",3);
}
/* Whether it goes on for ever, so that it cannot be put into a list. */
static bool endless(Chain *c) {
    if (c->from->kind!=EXPR_RANGE || c->from->rhs) return false;
    for (Stage *s=c->first;s;s=s->next) if (s->kind==TAKE || s->kind==TAKE_WHILE || s->kind==MAP_WHILE || s->kind==SCAN || (s->kind==ZIP && !(s->other ? endless(s->other) : (s->f->kind==EXPR_RANGE && !s->f->rhs)))) return false;
    return true;
}
static bool turned_ident(X *x,Expr *e);
static Chain *chain(X *x,Expr *e) {
    static const char *const values[]={"values","into_values",NULL};
    Kind k=adapter(e);
    if (k==NO_STAGE || !iterates(x,receiver(e))) {
        Chain *c=arena_alloc(x->a,sizeof(*c)); *c=(Chain){.from=e,.at=e->span};
        if (e->kind==EXPR_RANGE && e->reversed) c->reversed=true;
        if (e->kind==EXPR_METHOD_CALL && !e->arg_count && !e->each && from_library(x,e)) {
            if (one_of(e->method_name,values)) { c->from=method(x,receiver(e),"iter",NULL,NULL); append(c,stage(x,NO_STAGE,NULL)); }
            if (eq(e->method_name,"into_keys")) e->method_name=e->str_val="keys";
            bool every=eq(e->method_name,"iter_mut") && !x->loops && is_map(x,receiver(e));
            if (every || eq(e->method_name,"values_mut")) {  /* one key after another, and what is there */
                char *k=fresh(x,"key"); Expr *on=receiver(e);
                if (!is_place(on)) {  /* `v.as_object_mut().unwrap().iter_mut()`: asked for once */
                    char *n=fresh(x,"map"); before(x,n,true,NULL,on); x->home->ahead->stmts[x->home->ahead->stmt_count-1]->whole=true; Expr *name=id(x,n); name->known=on->known; on=name;
                }
                Expr *it=un(x,TOK_AMP,two(x,EXPR_INDEX,TOK_EOF,copy(x,on,NULL),un(x,TOK_AMP,id(x,k),false)),true);
                if (every) { Expr *both=mk(x,EXPR_TUPLE); ADD(x->a,both->args,both->arg_count,un(x,TOK_AMP,id(x,k),false)); ADD(x->a,both->args,both->arg_count,it); it=both; }
                c->from=method(x,on,"keys",NULL,NULL); append(c,stage(x,MAP,lambda(x,k,it)));
            }
        }
        const char *made=maker(e);
        if (made) {
            Expr *a=e->arg_count?e->args[0]:NULL;
            if (eq(made,"empty")) c->from=path_fn(x,"Vec","new",NULL);
            else if (eq(made,"once")) { c->from=mk(x,EXPR_MACRO_CALL); c->from->method_name=c->from->str_val="vec"; ADD(x->a,c->from->args,c->from->arg_count,a); }
            else {
                c->from=two(x,EXPR_RANGE,TOK_DOTDOT,num(x,0,"usize"),eq(made,"repeat_n")?e->args[1]:NULL);
                if (eq(made,"from_fn") || eq(made,"repeat_with")) {
                    if (!callable(x,a)) { fail(x,a->span,"CL3003","a closure or the name of a function belongs here",made); return c; }
                    char *f=NULL; Expr *held=closure_of(x,a); if (held && !plain_ident(a)) { a=own_captures(x,a); held=a; }
                    if (held && held->closure_param_count) { fail(x,a->span,"CL3006","this closure has to take no argument",made); return c; }
                    Expr *call=held?NULL:mk(x,EXPR_CALL); if (call) call->callee=a;
                    (void)f; append(c,stage(x,eq(made,"from_fn")?MAP_WHILE:MAP,held?without_argument(x,held):lambda(x,"_",call)));
                } else { char *n=fresh(x,"value"); before(x,n,false,NULL,a); append(c,stage(x,MAP,lambda(x,"_",method(x,id(x,n),"clone",NULL,NULL)))); }
            }
        }
        if (turned_ident(x,e->kind==EXPR_METHOD_CALL && eq(e->method_name,"clone") && !e->arg_count?receiver(e):e)) c->reversed=true;  /* its next one is its last */
        return c;
    }
    Chain *c=chain(x,receiver(e)); Expr *f=e->arg_count?e->args[e->arg_count-1]:NULL;
    if (k==PEEKABLE || k==FUSE) return c;
    if (k==BY_REF) { if (!c->first && plain_ident(c->from) && c->reversed) c->popped=true; else fail(x,e->span,"CL3003","by_ref() is for an iterator that has a name: `let mut it = ..`",NULL); return c; }
    bool closed=k!=TAKE && k!=SKIP && k!=STEP_BY && k!=ZIP && k!=CHAIN;
    if (f && closed) {
        if (!callable(x,f)) { fail(x,f->span,"CL3003","a closure or the name of a function belongs here",e->method_name); return c; }
        f=own_captures(x,f);
    }
    if (k==REV) {
        bool turns=true;
        for (Stage *s=c->first;s;s=s->next) turns&=s->kind==MAP || s->kind==FILTER || s->kind==FILTER_MAP || s->kind==INSPECT || s->kind==CLONED || s->kind==COPIED || s->kind==NO_STAGE;
        if (turns && !(c->from->kind==EXPR_RANGE && !c->from->rhs)) {
            Expr *named=c->from->kind==EXPR_METHOD_CALL && eq(c->from->method_name,"into_iter") && !c->from->arg_count?receiver(c->from):c->from;
            if (chain_of(x,named)==3) c->from=method(x,named,"iter",NULL,NULL);  /* that list stays as it is */
            c->reversed=!c->reversed; return c;
        }
        Chain *all=arena_alloc(x->a,sizeof(*all)); *all=(Chain){.from=collected(x,c),.reversed=true,.at=e->span};
        return all;
    }
    if (k==SCAN && e->args[0]->kind==EXPR_INT && !e->args[0]->num_suffix) e->args[0]->open=true;
    Stage *s=stage(x,k,f); append(c,s);
    if (k==SCAN) { s->state=fresh(x,"state"); before(x,s->state,true,NULL,e->args[0]); }
    if (k==CHAIN) s->other=iterates(x,f)?chain(x,f):NULL;
    if (k==CHAIN && !s->other) { s->other=arena_alloc(x->a,sizeof(Chain)); *s->other=(Chain){.from=f,.at=f->span}; }
    if (k==TAKE || k==SKIP || k==STEP_BY) {
        TypeExpr *t=arena_alloc(x->a,sizeof(*t)); *t=(TypeExpr){.kind=TY_NAMED,.name="usize",.span=f->span};
        if (!simple(f) && !plain_ident(c->from) && c->from->kind!=EXPR_RANGE) {  /* what is gone through is worked out first */
            Expr *of=lent_list(x,c->from); char *n=of && is_place(of)?NULL:fresh(x,"list");
            if (of && n) { before(x,n,false,NULL,seen_there(x,of)); x->home->ahead->stmts[x->home->ahead->stmt_count-1]->whole=true; c->from=method(x,id(x,n),"iter",NULL,NULL); }  /* only lent: it stays where it is */
            else if (n) { before(x,n,true,NULL,c->from); c->from=id(x,n); }
        }
        s->state=fresh(x,"left"); before(x,s->state,true,t,k==STEP_BY?num(x,0,"usize"):f);
        if (k==STEP_BY) { s->f=id(x,fresh(x,"step")); before(x,s->f->str_val,false,t,f); }
    }
    if (k==ENUMERATE) { s->state=fresh(x,"at"); before(x,s->state,true,NULL,num(x,0,"usize")); }
    if (k==ZIP) {
        s->state=fresh(x,"at");
        if (f->kind==EXPR_RANGE && !f->reversed) { before(x,s->state,true,NULL,f->lhs); if (f->rhs) { s->end=fresh(x,"end"); before(x,s->end,false,NULL,f->rhs); } }
        else {
            s->list=fresh(x,"list"); Expr *of=lent_list(x,f);
            if (!of && f->kind==EXPR_UNARY && f->op==TOK_AMP) of=f,s->changes=true;  /* `&mut v` and `v.iter_mut()`: each is changed where it is */
            if (!of && f->kind==EXPR_METHOD_CALL && eq(f->method_name,"iter_mut") && !f->arg_count && from_library(x,f) && !is_map(x,receiver(f))) { of=receiver(f); s->changes=true; if (of->kind!=EXPR_UNARY || of->op!=TOK_AMP) of=un(x,TOK_AMP,of,true); }
            if (of) { before(x,s->list,false,NULL,s->changes?of:un(x,TOK_AMP,of,false)); before(x,s->state,true,NULL,num(x,0,"usize")); }
            else if (iterates(x,f)) {
                Chain *oc=chain(x,f); bool nested=false;
                for (Stage *t=oc->first;t;t=t->next) nested|=t->kind==FLAT_MAP || t->kind==FLATTEN || t->kind==CHAIN;
                if (nested) {
                    f=collected(x,oc);
                    before(x,s->list,true,NULL,f); s->state=NULL; Expr *cur=x->cur; x->cur=x->home->ahead; run(x,method(x,id(x,s->list),"reverse",NULL,NULL)); x->cur=cur;
                } else {
                    s->other=oc;
                    if (oc->popped) { s->list=NULL; s->state=NULL; }
                    else if (oc->from->kind==EXPR_RANGE) {
                        s->list=NULL;
                        if (oc->reversed) {
                            before(x,s->state,true,NULL,oc->from->rhs);
                            s->end=fresh(x,"start"); before(x,s->end,false,NULL,oc->from->lhs);
                            if (oc->from->range_inclusive) { s->flag=fresh(x,"has"); before(x,s->flag,true,NULL,two(x,EXPR_BINARY,TOK_GE,id(x,s->state),id(x,s->end))); }
                        } else {
                            before(x,s->state,true,NULL,oc->from->lhs);
                            if (oc->from->rhs) { s->end=fresh(x,"end"); before(x,s->end,false,NULL,oc->from->rhs); }
                        }
                    } else {
                        Expr *lof=lent_list(x,oc->from);
                        if (!lof && oc->from->kind==EXPR_UNARY && oc->from->op==TOK_AMP) lof=oc->from,s->changes=true;
                        if (!lof && oc->from->kind==EXPR_METHOD_CALL && eq(oc->from->method_name,"iter_mut") && !oc->from->arg_count && from_library(x,oc->from) && !is_map(x,receiver(oc->from))) {
                            lof=receiver(oc->from); s->changes=true; if (lof->kind!=EXPR_UNARY || lof->op!=TOK_AMP) lof=un(x,TOK_AMP,lof,true);
                        }
                        if (lof) {
                            if (!s->changes && !is_place(lof)) { char *ln=fresh(x,"list"); before(x,ln,false,NULL,seen_there(x,lof)); x->home->ahead->stmts[x->home->ahead->stmt_count-1]->whole=true; lof=id(x,ln); }
                            before(x,s->list,false,NULL,s->changes?lof:un(x,TOK_AMP,lof,false));
                            before(x,s->state,true,NULL,oc->reversed?method(x,id(x,s->list),"len",NULL,NULL):num(x,0,"usize"));
                        } else {
                            Expr *src=oc->from;
                            char *t=x->v->type_of(x->v->sema,src);
                            if (t && (*t=='[' || *t=='&')) { Chain *each=arena_alloc(x->a,sizeof(*each)); *each=(Chain){.from=src,.at=src->span}; src=collected(x,each); }
                            before(x,s->list,true,NULL,src); s->state=NULL;
                            if (!oc->reversed) { Expr *cur=x->cur; x->cur=x->home->ahead; run(x,method(x,id(x,s->list),"reverse",NULL,NULL)); x->cur=cur; }
                        }
                    }
                }
            } else {  /* taken from the end, so it is turned round first */
                char *t=x->v->type_of(x->v->sema,f); if (t && (*t=='[' || *t=='&')) { Chain *each=arena_alloc(x->a,sizeof(*each)); *each=(Chain){.from=f,.at=f->span}; f=collected(x,each); }  /* an array cannot get shorter */
                before(x,s->list,true,NULL,f); s->state=NULL; Expr *cur=x->cur; x->cur=x->home->ahead; run(x,method(x,id(x,s->list),"reverse",NULL,NULL)); x->cur=cur;
            }
        }
    }
    if (k==SKIP_WHILE) { s->state=fresh(x,"skips"); before(x,s->state,true,NULL,truth(x,true)); }
    return c;
}
static bool changes_items(X *x,const Chain *c);
static TypeExpr *some_to_change(X *x);
static void step(X *x,Stage *s,Elem v,End *end);
static void leave_all(X *x,Home *h) {
    if (x->loops>h->loops+1 || h->many) {
        if (!h->stop) { Home *was=x->home; h->stop=fresh(x,"stop"); x->home=h; before(x,h->stop,true,NULL,truth(x,false)); x->home=was; }
        set(x,h->stop,TOK_EQ,truth(x,true));
    }
    run(x,mk(x,EXPR_BREAK));
}
static Expr *leaving(X *x,Home *h) { Expr *b=block(x),*cur=x->cur; x->cur=b; leave_all(x,h); x->cur=cur; return b; }
/* The body of a loop: from the value `v` on. */
static Expr *body(X *x,Stage *s,Elem v,End *end,Expr *into) {
    Expr *cur=x->cur; x->cur=into; x->loops++;
    for (Stage *t=s;t;t=t->next) if (t->kind==TAKE)
        run(x,when(x,two(x,EXPR_BINARY,TOK_EQEQ,id(x,t->state),num(x,0,"usize")),leaving(x,t->home),NULL));
    step(x,s,v,end);
    x->loops--; x->cur=cur; return into;
}
static void put_loop(X *x,Expr *loop) {
    if (x->body) { loop->label=x->label; x->body=false; }
    run(x,loop);
    for (Home *h=x->home;h;h=h->up) if (h->stop && x->loops>h->loops) {
        Expr *b=block(x),*cur=x->cur; x->cur=b; run(x,mk(x,EXPR_BREAK)); x->cur=cur; run(x,when(x,id(x,h->stop),b,NULL));
    }
}
static Expr *for_over(X *x,const char *var,Expr *over) { Expr *f=mk(x,EXPR_FOR); f->for_var=(char *)var; f->for_iter=over; f->span=over->span; f->by_ref=true; return f; }
/* All loops of a chain that starts with `from` and goes through the stages `s`. */
/* `f().trim().split(' ')`: the parts lie in the text that f gave, which stays until the whole expression is done, as in Rust. */
static void keep_text(X *x,Expr *from) {
    static const char *const cuts[]={"split","rsplit","splitn","rsplitn","split_terminator","split_inclusive","split_whitespace","split_ascii_whitespace","lines","matches","match_indices","windows","chunks","chunks_exact","rchunks","chunk_by","split_by","splitn_by","rsplit_by","rsplitn_by","split_inclusive_by",NULL},
        *const parts[]={"trim","trim_start","trim_end","trim_matches","trim_start_matches","trim_end_matches","as_str",NULL};
    if (!from || (from->kind!=EXPR_METHOD_CALL && from->kind!=EXPR_CALL) || !receiver(from)) return;
    bool call=from->kind==EXPR_CALL; const char *does=call?receiver(from)->str_val:from->method_name; if (!does || (call && !from->arg_count)) return;
    bool cut=!call && one_of(does,cuts) && from_library(x,from);
    for (int i=0;cuts[i] && !cut && from->each;i++) { size_t k=strlen(cuts[i]); cut=!strncmp(does,cuts[i],k) && !strncmp(does+k,"__",2); }  /* the one that generic.c made of it */
    if (!cut) return;
    Expr *at=call?from->args[0]:receiver(from);
    for (;;) {
        if (at->kind==EXPR_METHOD_CALL && receiver(at) && (one_of(at->method_name,parts) || (at->of_range && eq(at->method_name,"slice")))) at=receiver(at);
        else if (at->kind==EXPR_UNARY && at->op==TOK_AMP && !at->is_mut_ref) at=at->rhs?at->rhs:at->lhs;
        else break;
    }
    if ((at->kind!=EXPR_CALL && at->kind!=EXPR_METHOD_CALL && at->kind!=EXPR_MACRO_CALL && at->kind!=EXPR_BINARY && at->kind!=EXPR_ARRAY_LIT)) return;
    char *n=fresh(x,"text"); Expr *was=arena_alloc(x->a,sizeof(*was)); *was=*at;
    let(x,n,false,NULL,was); x->cur->stmts[x->cur->stmt_count-1]->whole=true;
    Expr *name=id(x,n); name->known=was->known; *at=*name;
}
static void loops(X *x,Chain *c,Stage *s,End *end) {
    Stage *cut=NULL;
    for (Stage *t=s;t;t=t->next) if (t->kind==CHAIN) cut=t;
    if (cut) {  /* first the one, then the other; what ends one of them, as `take` does, does not end the other */
        Expr *cur=x->cur; Home *was=x->home;
        for (int i=0;i<2;i++) {
            Stage *part=NULL,**at=&part,*from=i?cut->other->first:s; Home *h=arena_alloc(x->a,sizeof(*h));
            Expr *b=NULL;
            for (Home *up=was;i && up;up=up->up) if (up->stop) {
                b=block(x); run(x,when(x,un(x,TOK_BANG,id(x,up->stop),false),b,NULL)); x->cur=b;
            }
            *h=(Home){.ahead=x->cur,.loops=x->loops,.up=was};
            for (Stage *t=from;t && t!=cut;t=t->next) { *at=arena_alloc(x->a,sizeof(Stage)); **at=*t; (*at)->home=h; h->many|=t->kind==CHAIN; at=&(*at)->next; }
            *at=cut->next; x->home=h; loops(x,i?cut->other:c,part,end); x->home=was;
        }
        x->cur=cur; return;
    }
    Expr *from=c->from,*of=lent_list(x,from); Span was=x->at; x->at=c->at;
    if (of && !is_place(of)) {  /* `f().iter()`: what f gave stays until the whole expression is done */
        char *n=fresh(x,"list"); let(x,n,false,NULL,seen_there(x,of)); x->cur->stmts[x->cur->stmt_count-1]->whole=true; from=method(x,id(x,n),"iter",NULL,NULL);
    } else if (from->kind==EXPR_METHOD_CALL && eq(from->method_name,"iter_mut") && !from->arg_count && from_library(x,from) && receiver(from) && !is_place(receiver(from))) {  /* `f().iter_mut()`: the same */
        Expr *on=receiver(from); char *n=fresh(x,"list");
        if (on->kind==EXPR_METHOD_CALL && !on->arg_count && eq(on->method_name,"deref_mut")) on=un(x,TOK_STAR,on,false);
        if (on->kind==EXPR_INDEX || on->kind==EXPR_FIELD || (on->kind==EXPR_UNARY && on->op==TOK_STAR)) on=un(x,TOK_AMP,on,true);  /* the list behind a guard, not a copy of it */
        let(x,n,true,NULL,on); x->cur->stmts[x->cur->stmt_count-1]->whole=true; Expr *name=id(x,n); name->known=on->known; from=method(x,name,"iter_mut",NULL,NULL);
    }
    keep_text(x,from);
    char *v=fresh(x,"item"); Expr *b=block(x);
    if (c->popped) {
        Expr *l=mk(x,EXPR_LOOP),*in=block(x),*out=block(x),*cur=x->cur; x->cur=out; run(x,mk(x,EXPR_BREAK)); x->cur=b; x->loops++;
        for (Stage *t=s;t;t=t->next) if (t->kind==TAKE) run(x,when(x,two(x,EXPR_BINARY,TOK_EQEQ,id(x,t->state),num(x,0,"usize")),leaving(x,t->home),NULL));
        x->cur=in; step(x,s,(Elem){id(x,v),NULL,NULL},end); x->cur=b;
        run(x,match2(x,method(x,from,"pop",NULL,NULL),variant(x,"Some",v),in,variant(x,"None",NULL),out)); x->loops--; x->cur=cur;
        l->then_branch=b; put_loop(x,l); x->at=was; return;
    }
    if (from->kind==EXPR_RANGE) {
        if (!from->rhs) {  /* `0..` */
            char *n=fresh(x,"next"); Expr *l=mk(x,EXPR_LOOP),*cur=x->cur; before(x,n,true,NULL,from->lhs);
            x->cur=b; let(x,v,false,NULL,id(x,n)); set(x,n,TOK_PLUSEQ,num(x,1,NULL)); x->cur=cur;
            l->then_branch=body(x,s,(Elem){id(x,v),NULL,NULL},end,b); put_loop(x,l);
        } else {
            Expr *f=for_over(x,v,from); f->by_ref=false; from->reversed=c->reversed;
            f->then_branch=body(x,s,(Elem){id(x,v),NULL,NULL},end,b); put_loop(x,f);
        }
        x->at=was; return;
    }
    if (c->reversed && lent_list(x,from)) {
        char *list=fresh(x,"list"),*i=fresh(x,"at"); Expr *cur=x->cur;
        let(x,list,false,NULL,un(x,TOK_AMP,lent_list(x,from),false)); x->cur->stmts[x->cur->stmt_count-1]->whole=true;
        Expr *r=two(x,EXPR_RANGE,TOK_DOTDOT,num(x,0,"usize"),method(x,id(x,list),"len",NULL,NULL)); r->reversed=true;
        x->cur=b; let(x,v,false,NULL,un(x,TOK_AMP,two(x,EXPR_INDEX,TOK_EOF,id(x,list),id(x,i)),false)); x->cur=cur;
        Expr *f=for_over(x,i,r); f->by_ref=false; f->then_branch=body(x,s,(Elem){id(x,v),NULL,NULL},end,b); put_loop(x,f);
        x->at=was; return;
    }
    if (from->kind==EXPR_METHOD_CALL && eq(from->method_name,"into_iter") && !from->arg_count && from_library(x,from)) {  /* it is taken, not lent */
        Expr *of=receiver(from);
        if ((of->kind==EXPR_METHOD_CALL || of->kind==EXPR_CALL) && !is_place(of)) {  /* one or none, and what it refers to may only live as long as this expression: `f().a.first().into_iter()` */
            char *n=fresh(x,"list"); let(x,n,false,NULL,of); x->cur->stmts[x->cur->stmt_count-1]->whole=true; of=id(x,n);
        }
        from=with_tail(x,of);
    }
    if (plain_ident(from)) from=with_tail(x,from);
    if (from->kind==EXPR_METHOD_CALL && eq(from->method_name,"char_indices") && !from->arg_count && from_library(x,from) && !c->reversed) {
        char *at=fresh(x,"offset"),*i=fresh(x,"at"); let(x,at,true,NULL,num(x,0,"usize")); from->method_name=from->str_val="chars";
        Expr *cur=x->cur; x->cur=b; let(x,i,false,NULL,id(x,at));
        Expr *w=num(x,4,"usize"); static const int64_t limit[]={65536,2048,128};
        for (int k=0;k<3;k++) {
            TypeExpr *t=arena_alloc(x->a,sizeof(*t)); *t=(TypeExpr){.kind=TY_NAMED,.name="u32",.span=x->at};
            Expr *as=mk(x,EXPR_CAST); as->lhs=id(x,v); as->cast_type=t;
            w=when(x,two(x,EXPR_BINARY,TOK_LT,as,num(x,limit[k],"u32")),with_tail(x,num(x,3-k,"usize")),k?w:with_tail(x,w));
        }
        set(x,at,TOK_PLUSEQ,w); x->cur=cur;
        Elem *both=arena_alloc(x->a,2*sizeof(*both)); both[0]=(Elem){id(x,i),NULL,NULL}; both[1]=(Elem){id(x,v),NULL,NULL};
        Expr *f=for_over(x,v,from); f->then_branch=body(x,s,(Elem){NULL,both,NULL},end,b); put_loop(x,f); x->at=was; return;
    }
    if (c->reversed) {
        char *list=fresh(x,"list"); let(x,list,true,NULL,from); x->cur->stmts[x->cur->stmt_count-1]->whole=true;
        run(x,method(x,id(x,list),"reverse",NULL,NULL)); from=with_tail(x,id(x,list));
    }
    Expr *f=for_over(x,v,from); f->then_branch=body(x,s,(Elem){id(x,v),NULL,NULL},end,b); put_loop(x,f); x->at=was;
}
/* The rest of the chain goes into a block of its own. */
static Expr *inner(X *x,Stage *s,Elem v,End *end) { Expr *b=block(x),*cur=x->cur; x->cur=b; step(x,s,v,end); x->cur=cur; return b; }
static void finish(X *x,Elem v,End *end);
static void step(X *x,Stage *s,Elem v,End *end) {
    if (!s) { finish(x,v,end); return; }
    switch (s->kind) {
    case NO_STAGE: {  /* the value of a key */
        Expr *f=mk(x,EXPR_FIELD); f->lhs=value_of(x,v); f->method_name=f->str_val="1"; step(x,s->next,kept(x,(Elem){f,NULL,NULL},"value"),end); return;
    }
    case MAP: {
        Elem one={apply(x,s->f,&v,1,false),NULL,NULL}; Expr *c=closure_of(x,s->f);
        if (c && !c->closure_ret && one.e->kind==EXPR_TUPLE) one.as=c->gives_refs;
        step(x,s->next,kept(x,one,"item"),end); return;
    }
    case INSPECT: v=kept(x,v,"item"); run(x,apply(x,s->f,&v,1,true)); step(x,s->next,v,end); return;
    case FILTER: v=kept(x,v,"item"); { Expr *c=apply(x,s->f,&v,1,true); run(x,when(x,c,inner(x,s->next,v,end),NULL)); } return;
    case TAKE_WHILE: v=kept(x,v,"item"); { Expr *c=apply(x,s->f,&v,1,true),*in=inner(x,s->next,v,end); run(x,when(x,c,in,leaving(x,s->home))); } return;
    case SKIP_WHILE: {
        v=kept(x,v,"item"); Expr *b=block(x),*cur=x->cur; x->cur=b;
        Expr *c=apply(x,s->f,&v,1,true),*done=block(x); x->cur=done; set(x,s->state,TOK_EQ,truth(x,false)); x->cur=b; run(x,when(x,un(x,TOK_BANG,c,false),done,NULL)); x->cur=cur;
        run(x,when(x,id(x,s->state),b,NULL)); run(x,when(x,un(x,TOK_BANG,id(x,s->state),false),inner(x,s->next,v,end),NULL)); return;
    }
    case FILTER_MAP: case MAP_WHILE: case SCAN: {
        Elem both[2]={{NULL,NULL,NULL},v}; if (s->kind==SCAN) both[0].e=un(x,TOK_AMP,id(x,s->state),true);
        Expr *o=s->kind==SCAN?apply(x,s->f,both,2,false):apply(x,s->f,&v,1,false); char *n=fresh(x,"item"); Expr *in=inner(x,s->next,(Elem){id(x,n),NULL,NULL},end);
        run(x,match2(x,o,variant(x,"Some",n),in,variant(x,"None",NULL),s->kind!=FILTER_MAP?leaving(x,s->home):block(x))); return;
    }
    case FLAT_MAP: case FLATTEN: {
        Expr *o=s->kind==FLATTEN?value_of(x,v):apply(x,s->f,&v,1,false);
        while (o->kind==EXPR_BLOCK && !o->here && o->tail_expr) { for (int i=0;i<o->stmt_count;i++) ADD(x->a,x->cur->stmts,x->cur->stmt_count,o->stmts[i]); o=o->tail_expr; }
        Home here={.ahead=x->cur,.loops=x->loops,.up=x->home},*h=arena_alloc(x->a,sizeof(*h)); *h=here; x->home=h;
        Chain *c=iterates(x,o)?chain(x,o):NULL;
        if (!c) { c=arena_alloc(x->a,sizeof(*c)); *c=(Chain){.from=o,.at=o->span}; }
        for (Stage *t=c->first;t;t=t->next) h->many|=t->kind==CHAIN;
        if (c->last) c->last->next=s->next; else c->first=s->next;
        loops(x,c,c->first,end); x->home=h->up; return;
    }
    case ENUMERATE: {
        v=kept(x,v,"item"); char *i=fresh(x,"at"); let(x,i,false,NULL,id(x,s->state)); set(x,s->state,TOK_PLUSEQ,num(x,1,"usize"));
        Elem *both=arena_alloc(x->a,2*sizeof(*both)); both[0]=(Elem){id(x,i),NULL,NULL}; both[1]=v; step(x,s->next,(Elem){NULL,both,NULL},end); return;
    }
    case TAKE: set(x,s->state,TOK_MINUSEQ,num(x,1,"usize")); step(x,s->next,v,end); return;
    case SKIP: case STEP_BY: {
        v=kept(x,v,"item"); Expr *less=block(x),*rest=block(x),*cur=x->cur; x->cur=less; set(x,s->state,TOK_MINUSEQ,num(x,1,"usize"));
        x->cur=rest; if (s->kind==STEP_BY) set(x,s->state,TOK_EQ,two(x,EXPR_BINARY,TOK_MINUS,id(x,s->f->str_val),num(x,1,"usize")));
        step(x,s->next,v,end); x->cur=cur;
        run(x,when(x,two(x,EXPR_BINARY,TOK_GT,id(x,s->state),num(x,0,"usize")),less,rest)); return;
    }
    case CLONED: v=kept(x,v,"item"); step(x,s->next,kept(x,(Elem){method(x,value_of(x,v),"clone",NULL,NULL),NULL,NULL},"item"),end); return;
    case COPIED: v=kept(x,v,"item"); step(x,s->next,kept(x,(Elem){un(x,TOK_STAR,value_of(x,v),false),NULL,NULL},"item"),end); return;
    case ZIP: {
        v=kept(x,v,"item"); char *w=fresh(x,"item"); Elem *both=arena_alloc(x->a,2*sizeof(*both)); both[0]=v; both[1]=(Elem){id(x,w),NULL,NULL};
        if (s->other) {
            Chain *oc=s->other; char *got=fresh(x,"got");
            let(x,got,true,changes_items(x,oc)?some_to_change(x):NULL,id(x,"None"));
            Expr *pl=mk(x,EXPR_LOOP),*pb=block(x),*cur=x->cur;
            Home *ph=arena_alloc(x->a,sizeof(*ph)); *ph=(Home){.ahead=x->cur,.loops=x->loops+1,.up=x->home};
            for (Stage *t=oc->first;t;t=t->next) t->home=ph;
            End pe={.kind=NEXT,.a=got,.home=ph};
            x->cur=pb; x->loops++;
            for (Stage *t=oc->first;t;t=t->next) if (t->kind==TAKE)
                run(x,when(x,two(x,EXPR_BINARY,TOK_EQEQ,id(x,t->state),num(x,0,"usize")),leaving(x,ph),NULL));
            char *raw=fresh(x,"raw");
            if (oc->popped || (!s->state && s->list)) {
                Expr *src=oc->popped?copy(x,oc->from,NULL):id(x,s->list);
                Expr *in=block(x); x->cur=in; step(x,oc->first,(Elem){id(x,raw),NULL,NULL},&pe); x->cur=pb;
                run(x,match2(x,method(x,src,"pop",NULL,NULL),variant(x,"Some",raw),in,variant(x,"None",NULL),leaving(x,ph)));
            } else if (s->list) {
                if (oc->reversed) {
                    run(x,when(x,two(x,EXPR_BINARY,TOK_EQEQ,id(x,s->state),num(x,0,"usize")),leaving(x,ph),NULL));
                    set(x,s->state,TOK_MINUSEQ,num(x,1,"usize"));
                    let(x,raw,false,NULL,un(x,TOK_AMP,two(x,EXPR_INDEX,TOK_EOF,id(x,s->list),id(x,s->state)),s->changes));
                } else {
                    run(x,when(x,two(x,EXPR_BINARY,TOK_GE,id(x,s->state),method(x,id(x,s->list),"len",NULL,NULL)),leaving(x,ph),NULL));
                    let(x,raw,false,NULL,un(x,TOK_AMP,two(x,EXPR_INDEX,TOK_EOF,id(x,s->list),id(x,s->state)),s->changes));
                    set(x,s->state,TOK_PLUSEQ,num(x,1,"usize"));
                }
                step(x,oc->first,(Elem){id(x,raw),NULL,NULL},&pe);
            } else {
                if (oc->reversed) {
                    if (s->flag) {
                        run(x,when(x,un(x,TOK_BANG,id(x,s->flag),false),leaving(x,ph),NULL));
                        let(x,raw,false,NULL,id(x,s->state));
                        Expr *done=block(x),*dec=block(x); x->cur=done; set(x,s->flag,TOK_EQ,truth(x,false)); x->cur=dec; set(x,s->state,TOK_MINUSEQ,num(x,1,NULL)); x->cur=pb;
                        run(x,when(x,two(x,EXPR_BINARY,TOK_EQEQ,id(x,s->state),id(x,s->end)),done,dec));
                    } else {
                        run(x,when(x,two(x,EXPR_BINARY,TOK_LE,id(x,s->state),id(x,s->end)),leaving(x,ph),NULL));
                        set(x,s->state,TOK_MINUSEQ,num(x,1,NULL));
                        let(x,raw,false,NULL,id(x,s->state));
                    }
                } else {
                    if (s->end) run(x,when(x,two(x,EXPR_BINARY,oc->from->range_inclusive?TOK_GT:TOK_GE,id(x,s->state),id(x,s->end)),leaving(x,ph),NULL));
                    let(x,raw,false,NULL,id(x,s->state));
                    set(x,s->state,TOK_PLUSEQ,num(x,1,NULL));
                }
                step(x,oc->first,(Elem){id(x,raw),NULL,NULL},&pe);
            }
            x->loops--; x->cur=cur; pl->then_branch=pb; run(x,pl);
            run(x,match2(x,id(x,got),variant(x,"Some",w),inner(x,s->next,(Elem){NULL,both,NULL},end),variant(x,"None",NULL),leaving(x,s->home)));
            return;
        }
        if (!s->state) {
            run(x,match2(x,method(x,id(x,s->list),"pop",NULL,NULL),variant(x,"Some",w),inner(x,s->next,(Elem){NULL,both,NULL},end),variant(x,"None",NULL),leaving(x,s->home))); return;
        }
        Expr *in=block(x),*cur=x->cur,*at=id(x,s->state); x->cur=in;
        let(x,w,false,NULL,s->list?un(x,TOK_AMP,two(x,EXPR_INDEX,TOK_EOF,id(x,s->list),at),s->changes):at);
        set(x,s->state,TOK_PLUSEQ,num(x,1,s->list?"usize":NULL)); step(x,s->next,(Elem){NULL,both,NULL},end); x->cur=cur;
        if (s->list) run(x,when(x,two(x,EXPR_BINARY,TOK_LT,id(x,s->state),method(x,id(x,s->list),"len",NULL,NULL)),in,leaving(x,s->home)));
        else if (s->end) run(x,when(x,two(x,EXPR_BINARY,s->f->range_inclusive?TOK_LE:TOK_LT,id(x,s->state),id(x,s->end)),in,leaving(x,s->home)));
        else for (int k=0;k<in->stmt_count;k++) ADD(x->a,x->cur->stmts,x->cur->stmt_count,in->stmts[k]);
        return;
    }
    default: fail(x,x->at,"CL3003","this cannot stand here in a chain",adapters[s->kind].name); return;
    }
}
static Expr *some(X *x,Expr *e) { return fn(x,"Some",e); }
static void into(X *x,End *end,Elem v) {
    if (end->into==TO_VEC) { run(x,method(x,id(x,end->a),"push",value_of(x,v),NULL)); return; }
    if (end->into==TO_NOTHING) { run(x,value_of(x,v)); return; }
    if (end->into==TO_DEQUE) { run(x,method(x,id(x,end->a),"push_back",value_of(x,v),NULL)); return; }
    if (end->into==TO_STRING) { run(x,method(x,id(x,end->a),"push_str",value_of(x,v),NULL)); return; }
    if (end->into==TO_SET) { run(x,method(x,id(x,end->a),"insert",value_of(x,v),NULL)); return; }
    if (!v.two) {
        Pattern *p=pat(x,PAT_TUPLE,NULL,false); Elem *both=arena_alloc(x->a,2*sizeof(*both));
        for (int i=0;i<2;i++) { char *n=fresh(x,i?"value":"key"); ADD(x->a,p->subpats,p->sub_count,pat(x,PAT_IDENT,n,false)); both[i]=(Elem){id(x,n),NULL,NULL}; }
        put(x,STMT_LET,p,NULL,v.e); v=(Elem){NULL,both,NULL};
    }
    run(x,method(x,id(x,end->a),"insert",value_of(x,v.two[0]),value_of(x,v.two[1])));
}
static Expr *then_set(X *x,const char *n,Expr *e,Home *leave) { Expr *b=block(x),*cur=x->cur; x->cur=b; set(x,n,TOK_EQ,e); if (leave) leave_all(x,leave); x->cur=cur; return b; }
/* `is_greater(one,other)`, where that is what a closure or `cmp` says. */
static Expr *greater(X *x,Expr *order) { return fn(x,"%is_gt",order); }
static void finish(X *x,Elem v,End *end) {
    switch (end->kind) {
    case COLLECT:
        if (!end->wrapped) { into(x,end,v); return; }
        {
            char *n=fresh(x,"item"),*why=fresh(x,"why"); Expr *in=block(x),*cur=x->cur; x->cur=in; into(x,end,(Elem){id(x,n),NULL,NULL}); x->cur=cur;
            bool r=end->wrapped==1;
            run(x,match2(x,value_of(x,v),variant(x,r?"Ok":"Some",n),in,variant(x,r?"Err":"None",r?why:NULL),then_set(x,end->b,r?some(x,id(x,why)):truth(x,true),end->home)));
        }
        return;
    case SUM: case PRODUCT: set(x,end->a,end->kind==SUM?TOK_PLUSEQ:TOK_STAREQ,value_of(x,v)); return;
    case COUNT: if (!v.two && !plain_ident(v.e)) run(x,v.e); set(x,end->a,TOK_PLUSEQ,num(x,1,"usize")); return;
    case FOLD: case RFOLD: { Elem both[2]={{id(x,end->a),NULL,NULL},v}; Expr *r=apply(x,end->f,both,2,false); set(x,end->a,TOK_EQ,r); return; }
    case TRY_FOLD: case TRY_FOR_EACH: {
        bool fold=end->kind==TRY_FOLD,r=end->wrapped==1; Elem both[2]={{fold?id(x,end->a):NULL,NULL,NULL},v}; char *n=fresh(x,"value"),*why=fresh(x,"why");
        Expr *o=apply(x,end->f,fold?both:&v,fold?2:1,false);
        run(x,match2(x,o,variant(x,r?"Ok":"Some",fold?n:"_"),fold?then_set(x,end->a,id(x,n),NULL):block(x),variant(x,r?"Err":"None",r?why:NULL),then_set(x,end->b,r?some(x,id(x,why)):truth(x,true),end->home))); return;
    }
    case REDUCE: {
        v=kept(x,v,"item"); char *was=fresh(x,"value"); Elem both[2]={{id(x,was),NULL,NULL},v}; Expr *in=block(x),*cur=x->cur; x->cur=in; in->tail_expr=some(x,apply(x,end->f,both,2,false)); x->cur=cur;
        set(x,end->a,TOK_EQ,match2(x,id(x,end->a),variant(x,"Some",was),in,variant(x,"None",NULL),some(x,value_of(x,v)))); return;
    }
    case RPOSITION: {
        set(x,end->b,TOK_MINUSEQ,num(x,1,"usize")); Expr *c=apply(x,end->f,&v,1,false); run(x,when(x,c,then_set(x,end->a,some(x,id(x,end->b)),end->home),NULL)); return;
    }
    case FOR_EACH: run(x,apply(x,end->f,&v,1,false)); return;
    case ANY: { Expr *c=apply(x,end->f,&v,1,false); run(x,when(x,c,then_set(x,end->a,truth(x,true),end->home),NULL)); return; }
    case ALL: { Expr *c=apply(x,end->f,&v,1,false); run(x,when(x,un(x,TOK_BANG,c,false),then_set(x,end->a,truth(x,false),end->home),NULL)); return; }
    case FIND: { v=kept(x,v,"item"); Expr *c=apply(x,end->f,&v,1,true); run(x,when(x,c,then_set(x,end->a,some(x,value_of(x,v)),end->home),NULL)); return; }
    case FIND_MAP: {
        char *n=fresh(x,"item"); Expr *o=apply(x,end->f,&v,1,false);
        run(x,match2(x,o,variant(x,"Some",n),then_set(x,end->a,some(x,id(x,n)),end->home),variant(x,"None",NULL),block(x))); return;
    }
    case POSITION: {
        Expr *c=apply(x,end->f,&v,1,false); run(x,when(x,c,then_set(x,end->a,some(x,id(x,end->b)),end->home),NULL)); set(x,end->b,TOK_PLUSEQ,num(x,1,"usize")); return;
    }
    case LAST: set(x,end->a,TOK_EQ,some(x,value_of(x,v))); return;
    case NEXT: set(x,end->a,TOK_EQ,some(x,value_of(x,v))); leave_all(x,end->home); return;
    case NTH: {
        v=kept(x,v,"item"); Expr *b=then_set(x,end->a,some(x,value_of(x,v)),end->home);
        run(x,when(x,two(x,EXPR_BINARY,TOK_EQEQ,id(x,end->b),num(x,0,"usize")),b,NULL)); set(x,end->b,TOK_MINUSEQ,num(x,1,"usize")); return;
    }
    case MIN: case MAX: case MIN_BY: case MAX_BY: case MIN_BY_KEY: case MAX_BY_KEY: {
        /* The first of equal ones is the least, the last of them is the greatest. */
        bool most=end->kind==MAX || end->kind==MAX_BY || end->kind==MAX_BY_KEY,keyed=end->kind==MIN_BY_KEY || end->kind==MAX_BY_KEY;
        v=kept(x,v,"item"); if (v.two) { char *n=fresh(x,"item"); let(x,n,false,NULL,value_of(x,v)); v=(Elem){id(x,n),NULL,NULL}; }
        char *o=fresh(x,"best"),*k=keyed?fresh(x,"key"):NULL,*better=fresh(x,"better");
        if (keyed) let(x,k,false,NULL,apply(x,end->f,&v,1,true));
        Expr *test,*in=block(x),*cur=x->cur; x->cur=in;
        if (end->kind==MIN_BY || end->kind==MAX_BY) { Elem both[2]={{id(x,o),NULL,NULL},v}; test=greater(x,apply(x,end->f,both,2,true)); if (most) test=un(x,TOK_BANG,test,false); }
        else test=two(x,EXPR_BINARY,most?TOK_GE:TOK_LT,keyed?id(x,k):value_of(x,v),un(x,TOK_STAR,id(x,o),false));
        test->any_order=true; in->tail_expr=test; x->cur=cur;
        let(x,better,false,NULL,match2(x,un(x,TOK_AMP,id(x,keyed?end->b:end->a),false),variant(x,"Some",o),in,variant(x,"None",NULL),truth(x,true)));
        Expr *b=block(x); x->cur=b; if (keyed) set(x,end->b,TOK_EQ,some(x,id(x,k))); set(x,end->a,TOK_EQ,some(x,value_of(x,v))); x->cur=cur;
        run(x,when(x,id(x,better),b,NULL)); return;
    }
    case PARTITION: {
        v=kept(x,v,"item"); Expr *c=apply(x,end->f,&v,1,true),*yes=block(x),*no=block(x),*cur=x->cur;
        x->cur=yes; run(x,method(x,id(x,end->a),"push",value_of(x,v),NULL)); x->cur=no; run(x,method(x,id(x,end->b),"push",value_of(x,v),NULL)); x->cur=cur;
        run(x,when(x,c,yes,no)); return;
    }
    case UNZIP: {
        if (!v.two) {
            Pattern *p=pat(x,PAT_TUPLE,NULL,false); Elem *both=arena_alloc(x->a,2*sizeof(*both));
            for (int i=0;i<2;i++) { char *n=fresh(x,"part"); ADD(x->a,p->subpats,p->sub_count,pat(x,PAT_IDENT,n,false)); both[i]=(Elem){id(x,n),NULL,NULL}; }
            put(x,STMT_LET,p,NULL,v.e); v=(Elem){NULL,both,NULL};
        }
        run(x,method(x,id(x,end->a),"push",value_of(x,v.two[0]),NULL)); run(x,method(x,id(x,end->b),"push",value_of(x,v.two[1]),NULL)); return;
    }
    case BODY: {
        Expr *b=end->body; int from=0;
        Stmt *first=b->stmt_count?b->stmts[0]:NULL;
        if (v.two && first && first->kind==STMT_LET && first->let_pat && first->let_pat->kind==PAT_TUPLE && first->let_pat->sub_count==2 && plain_ident(first->let_init) && eq(name_of(first->let_init),end->var)) {
            for (int i=0;i<2;i++) put(x,STMT_LET,first->let_pat->subpats[i],NULL,value_of(x,v.two[i]));
            from=1;
        } else if (end->var && strcmp(end->var,"_")) let(x,end->var,false,NULL,value_of(x,v));
        else run(x,value_of(x,v));
        Home *h=end->home;
        if ((x->loops>h->loops+1 || h->many) && loose(x,b,NULL)) {
            if (!h->stop) { Home *was=x->home; h->stop=fresh(x,"stop"); x->home=h; before(x,h->stop,true,NULL,truth(x,false)); x->home=was; }
            loose(x,b,h->stop);
        }
        for (int i=from;i<b->stmt_count;i++) ADD(x->a,x->cur->stmts,x->cur->stmt_count,b->stmts[i]);
        if (b->tail_expr) run(x,b->tail_expr);
        x->body=true; return;
    }
    default: return;
    }
}
static const char *type_name(TypeExpr *t) { const char *n=t && t->kind==TY_NAMED?t->name:NULL,*c=n?strrchr(n,':'):NULL; return c?c+1:n; }
static bool number(const char *n) {
    static const char *const all[]={"i8","i16","i32","i64","i128","isize","u8","u16","u32","u64","u128","usize","f32","f64",NULL}; return one_of(n,all);
}
static bool collects(X *x,End *end,TypeExpr *t,Expr *e) {
    const char *n=type_name(t);
    if (n && !end->wrapped && (eq(n,"Result") || eq(n,"Option")) && t->arg_count) { end->wrapped=eq(n,"Result")?1:2; return collects(x,end,t->args[0],e); }
    size_t len=n?strlen(n):0; Expr *made;
    if (end->wrapped && t && t->kind==TY_TUPLE && !t->arg_count) {  /* `Result<(), E>` */
        end->into=TO_NOTHING;
        end->b=fresh(x,"why"); before(x,end->b,true,NULL,end->wrapped==1?id(x,"None"):truth(x,false)); return true;
    }
    if (t && (t->kind==TY_SLICE || eq(n,"Vec"))) { end->into=TO_VEC; made=path_fn(x,"Vec","new",NULL); }
    else if (eq(n,"String")) { end->into=TO_STRING; made=path_fn(x,"String","new",NULL); }
    else if (len>=3 && !strcmp(n+len-3,"Map")) { end->into=TO_MAP; made=path_fn(x,n,"new",NULL); }
    else if (len>=3 && !strcmp(n+len-3,"Set")) { end->into=TO_SET; made=path_fn(x,n,"new",NULL); }
    else if (len>=5 && !strcmp(n+len-5,"Deque")) { end->into=TO_DEQUE; made=path_fn(x,n,"new",NULL); }
    else { fail(x,e->span,"CL3003",t?"collect() makes a Vec, a String, a map, or a Result or Option of one":"say what to collect into: `let x: Vec<_> = ..` or `collect::<Vec<_>>()`",n); return false; }
    end->a=fresh(x,"out"); before(x,end->a,true,whole_type(t)?t:NULL,made);
    if (end->wrapped) { end->b=fresh(x,"why"); before(x,end->b,true,NULL,end->wrapped==1?id(x,"None"):truth(x,false)); }
    return true;
}
/* A name for what the chain gives so far, in a list. */
static Expr *collected(X *x,Chain *c) {
    if (endless(c)) fail(x,c->at,"CL3003","this goes on for ever, so it cannot be kept; use it where it is made, or end it with `take`",NULL);
    Expr *cur=x->cur; int depth=x->loops; Home *was=x->home,*h=arena_alloc(x->a,sizeof(*h)); *h=(Home){.ahead=was->ahead,.loops=was->loops,.up=was};
    End end={.kind=COLLECT,.a=fresh(x,"list"),.home=h};
    for (Stage *s=c->first;s;s=s->next) { h->many|=s->kind==CHAIN; s->home=h; }
    x->home=h; x->cur=h->ahead; x->loops=h->loops; before(x,end.a,true,NULL,path_fn(x,"Vec","new",NULL));
    loops(x,c,c->first,&end);
    x->cur=cur; x->loops=depth; x->home=was; return id(x,end.a);
}
static void become(Expr *e,Expr *b) {
    Span at=e->span; b->loose=b->kind==EXPR_BLOCK && !b->here; TypeExpr *want=e->want,*result=e->result; bool awaited=e->awaited,scope=e->stop_scope;
    *e=*b; e->span=at; if (!e->want) e->want=want; if (!e->result) e->result=result;
    e->awaited|=awaited; e->stop_scope|=scope;  /* what was written after the call, or around it, stays */
}
static X *start(const ClosureEnv *v,Expr *e) {
    X *x=arena_alloc(v->a,sizeof(*x)); *x=(X){.v=v,.a=v->a,.at=e->span};
    x->cur=block(x); x->first.ahead=x->cur; x->home=&x->first; return x;
}
/* These look at an iterator that has a name and leave the rest in it. */
static bool keeps(EndKind k) { return k==ANY || k==ALL || k==FIND || k==FIND_MAP || k==POSITION || k==NTH || k==TRY_FOLD || k==TRY_FOR_EACH; }
/* What a closure visibly gives: 1 a Result, 2 an Option, 0 something else or not said. */
static int gives(Expr *e) {
    static const char *const results[]={"ok_or","ok_or_else","map_err",NULL},*const options[]={"checked_add","checked_sub","checked_mul","checked_div","ok",NULL}; int k=0;
    if (!e) return 0;
    if (e->kind==EXPR_BLOCK) return gives(e->tail_expr);
    if (e->kind==EXPR_IF) return (k=gives(e->then_branch))?k:gives(e->else_branch);
    if (e->kind==EXPR_MATCH) { for (int i=0;i<e->arm_count && !k;i++) k=gives(e->arms[i].body); return k; }
    if (e->kind==EXPR_IDENT) return eq(name_of(e),"None")?2:0;
    if (e->kind==EXPR_METHOD_CALL) return one_of(e->method_name,results)?1:one_of(e->method_name,options)?2:eq(e->method_name,"map") || eq(e->method_name,"and_then") || eq(e->method_name,"or_else")?gives(receiver(e)):0;
    if (e->kind==EXPR_CALL && plain_ident(receiver(e))) { const char *n=name_of(receiver(e)); return eq(n,"Ok") || eq(n,"Err")?1:eq(n,"Some")?2:0; }
    return 0;
}
/* `let mut it = v.iter();` that `next()` and the like are called on later: a list of what is still to come, the next one last. */
static const char *const steps[]={"next","nth","peek","next_if","next_if_eq","next_back","by_ref","as_str",NULL};
static bool steps_name(const char *n) { return one_of(n,steps) && !eq(n,"peek") && !eq(n,"as_str"); }
static bool steps_on(X *x,Expr *e,void *name) {
    if (e->kind==EXPR_CLOSURE) return within(x,e->rhs,steps_on,name);
    return e->kind==EXPR_METHOD_CALL && one_of(e->method_name,steps) && is_var(receiver(e),name);
}
/* 2: a copy of a list that is turned round, as clack_hold_chain makes one. */
int clack_iterates(const ClosureEnv *v,Expr *e) {
    X *x=start(v,e); return !iterates(x,e)?0:e->kind==EXPR_METHOD_CALL && eq(e->method_name,"clone") && turned_ident(x,receiver(e))?2:1;
}
bool clack_hold_chain(const ClosureEnv *v,Expr *e,const char *name,Expr *in,int from) {
    X *x=start(v,e); bool any=false;
    Expr rest={.kind=EXPR_BLOCK,.stmts=in->stmts+from,.stmt_count=in->stmt_count-from,.tail_expr=in->tail_expr};
    any=within(x,&rest,steps_on,(void *)name);
    if (!any) return false;
    bool same=e->kind==EXPR_METHOD_CALL && eq(e->method_name,"clone") && !e->arg_count && turned_ident(x,receiver(e));
    if (same || turned_ident(x,e)) return true;
    if (!iterates(x,e)) return false;
    Expr *was=arena_alloc(x->a,sizeof(*was)); *was=*e; Chain *c=chain(x,was); Expr *list=collected(x,c),*cur=x->cur; x->cur=x->first.ahead; run(x,method(x,list,"reverse",NULL,NULL)); x->cur=cur;
    x->first.ahead->tail_expr=id(x,name_of(list)); become(e,x->first.ahead); return true;
}
static bool expand_chain(const ClosureEnv *v,Expr *e);
static bool expand_step(const ClosureEnv *v,Expr *e) {
    if (e->kind!=EXPR_METHOD_CALL || !one_of(e->method_name,steps)) return false;
    X *x=start(v,e); Expr *on=receiver(e); const char *n=e->method_name;
    if (!turned_ident(x,on)) return false;
    if (eq(n,"peek") && !e->arg_count) { become(e,method(x,un(x,TOK_AMP,on,false),"last",NULL,NULL)); return true; }
    if (eq(n,"as_str") && !e->arg_count) {  /* what is left of `s.chars()` */
        TypeExpr *text=arena_alloc(x->a,sizeof(*text)); *text=(TypeExpr){.kind=TY_NAMED,.name="String",.span=e->span};
        Expr *all=method(x,method(x,method(x,on,"iter",NULL,NULL),"rev",NULL,NULL),"collect",NULL,NULL); ADD(x->a,all->targs,all->targ_count,text);
        become(e,all); return expand_chain(v,e);
    }
    if (eq(n,"next_back") && !e->arg_count) {
        become(e,when(x,method(x,on,"is_empty",NULL,NULL),with_tail(x,id(x,"None")),with_tail(x,fn(x,"Some",method(x,copy(x,on,NULL),"remove",num(x,0,"usize"),NULL))))); return true;
    }
    if (eq(n,"nth") && e->arg_count==1) {  /* what comes before it is gone, too */
        char *skip=fresh(x,"skip"); let(x,skip,false,NULL,e->args[0]); Expr *f=for_over(x,fresh(x,"at"),two(x,EXPR_RANGE,TOK_DOTDOT,num(x,0,"usize"),id(x,skip))),*in=block(x),*cur=x->cur; f->by_ref=false; f->then_branch=in; x->cur=in; run(x,method(x,copy(x,on,NULL),"pop",NULL,NULL)); x->cur=cur; run(x,f);
        x->first.ahead->tail_expr=method(x,copy(x,on,NULL),"pop",NULL,NULL); become(e,x->first.ahead); return true;
    }
    if (eq(n,"next_if") && e->arg_count==1 && callable(x,e->args[0])) {
        char *w=fresh(x,"item"),*yes=fresh(x,"yes"); Elem one={id(x,w),NULL,NULL}; Expr *in=block(x),*cur=x->cur; x->cur=in; in->tail_expr=apply(x,own_captures(x,e->args[0]),&one,1,false); x->cur=cur;
        let(x,yes,false,NULL,match2(x,method(x,un(x,TOK_AMP,on,false),"last",NULL,NULL),variant(x,"Some",w),in,variant(x,"None",NULL),truth(x,false)));
        x->first.ahead->tail_expr=when(x,id(x,yes),with_tail(x,method(x,copy(x,on,NULL),"pop",NULL,NULL)),with_tail(x,id(x,"None")));
        if (!x->failed) become(e,x->first.ahead);
        return true;
    }
    if (eq(n,"next_if_eq") && e->arg_count==1) {
        char *w=fresh(x,"item"),*yes=fresh(x,"yes"),*want=fresh(x,"want");
        let(x,want,false,NULL,e->args[0]);
        Expr *in=block(x),*cur=x->cur; x->cur=in;
        in->tail_expr=two(x,EXPR_BINARY,TOK_EQEQ,un(x,TOK_STAR,id(x,w),false),un(x,TOK_STAR,id(x,want),false));
        x->cur=cur;
        let(x,yes,false,NULL,match2(x,method(x,un(x,TOK_AMP,on,false),"last",NULL,NULL),variant(x,"Some",w),in,variant(x,"None",NULL),truth(x,false)));
        x->first.ahead->tail_expr=when(x,id(x,yes),with_tail(x,method(x,copy(x,on,NULL),"pop",NULL,NULL)),with_tail(x,id(x,"None")));
        if (!x->failed) become(e,x->first.ahead);
        return true;
    }
    return false;
}
/* `it.into_iter()` of an iterator with a name is that iterator: generic.c writes one where it is asked for the rest. */
static void itself(X *x,Expr *e) {
    for (Expr *in=e;in && (in->kind==EXPR_METHOD_CALL || in->kind==EXPR_FOR);) {
        Expr *on=in->kind==EXPR_FOR?in->for_iter:receiver(in);
        if (on && on->kind==EXPR_METHOD_CALL && eq(on->method_name,"into_iter") && !on->arg_count && turned_ident(x,receiver(on))) {
            on=receiver(on); if (in->kind==EXPR_FOR) in->for_iter=on; else { if (in->lhs) in->lhs=on; in->callee=on; }
        }
        in=on;
    }
}
/* Whether what comes out of a chain are the elements themselves, to be changed where they are: `v.iter_mut().filter(..)`. */
static bool changes_items(X *x,const Chain *c) {
    Expr *f=c->from; bool all=f->kind==EXPR_UNARY && f->op==TOK_AMP && f->is_mut_ref;
    if (!all && !(f->kind==EXPR_METHOD_CALL && eq(f->method_name,"iter_mut") && !f->arg_count && from_library(x,f) && receiver(f) && !is_map(x,receiver(f)))) return false;
    for (const Stage *s=c->first;s;s=s->next) if (s->kind!=FILTER && s->kind!=TAKE && s->kind!=SKIP && s->kind!=TAKE_WHILE && s->kind!=SKIP_WHILE && s->kind!=INSPECT) return false;
    return true;
}
/* `Option<&mut _>`: without it the first comparison would say what is found is a copy. */
static TypeExpr *some_to_change(X *x) {
    TypeExpr *t=arena_alloc(x->a,3*sizeof(*t)); memset(t,0,3*sizeof(*t));
    t[2]=(TypeExpr){.kind=TY_NAMED,.name="_",.span=x->at}; t[1]=(TypeExpr){.kind=TY_REF,.is_mut=true,.span=x->at,.inner=&t[2]};
    t[0]=(TypeExpr){.kind=TY_NAMED,.name="Option",.span=x->at,.arg_count=1,.args=arena_alloc(x->a,sizeof(*t->args))}; t[0].args[0]=&t[1]; return t;
}
static bool expand_chain(const ClosureEnv *v,Expr *e) {
    X *x=start(v,e); itself(x,e); bool loop=e->kind==EXPR_FOR,stored=false; EndKind k=NO_END; Expr *on; bool popped=false;
    if (loop) { if (adapter(e->for_iter)==NO_STAGE && !(e->for_iter->kind==EXPR_METHOD_CALL && !e->for_iter->each && (eq(e->for_iter->method_name,"values") || eq(e->for_iter->method_name,"char_indices") || eq(e->for_iter->method_name,"values_mut") || eq(e->for_iter->method_name,"iter_mut"))) &&
        !maker(e->for_iter) && !turned_ident(x,e->for_iter)) return false;
        on=e->for_iter; k=BODY; if (on->kind==EXPR_METHOD_CALL && eq(on->method_name,"iter_mut") && !(from_library(x,on) && is_map(x,receiver(on)))) return false; }
    else if ((k=end_of(e))!=NO_END) { on=receiver(e); if (k==LAST && on->kind==EXPR_IDENT && !turned_ident(x,on)) return false; if (turned_ident(x,on)) { if (k==NEXT) { become(e,method(x,on,"pop",NULL,NULL)); return true; } popped=keeps(k); } }
    else if (adapter(e)!=NO_STAGE) { on=e; k=COLLECT; stored=true; }
    else return false;
    if (!iterates(x,on) || (!loop && !from_library(x,e))) return false;
    if (loop) x->label=e->label;
    if (loop && e->invariant_expr) { fail(x,e->span,"CL3003","a loop over a chain has no invariant",NULL); return true; }
    End end={.kind=k,.body=loop?e->then_branch:NULL,.var=e->for_var,.f=!loop && !stored && e->arg_count?e->args[e->arg_count-1]:NULL};
    Expr *fs[32]; int n=0;
    for (Expr *c=on;c && c->kind==EXPR_METHOD_CALL;c=receiver(c)) if (c->arg_count && n<31) fs[n++]=c->args[c->arg_count-1];
    if (end.f) fs[n++]=end.f;
    for (int i=0;i<n;i++) for (int j=0;j<i;j++) together(x,fs[i],fs[j]);
    if (end.f && k!=NTH) {
        if (!callable(x,end.f)) { fail(x,end.f->span,"CL3003","a closure or the name of a function belongs here",e->method_name); return true; }
    }
    Chain *c=chain(x,on); c->popped|=popped;
    if (end.f && k!=NTH) end.f=own_captures(x,end.f);
    for (Stage *s=c->first;s;s=s->next) x->first.many|=s->kind==CHAIN;
    Expr *tail=NULL; TypeExpr *want=e->targ_count?e->targs[0]:e->want;
    if (x->failed) return true;
    if (stored && endless(c)) { fail(x,e->span,"CL3003","this goes on for ever, so it cannot be kept; use it where it is made, or end it with `take`",NULL); return true; }
    if (k==RPOSITION) {
        Expr *of=c->first || c->reversed || c->popped?NULL:lent_list(x,c->from); char *n=NULL;
        if (of && is_place(of)) of=copy(x,of,NULL);
        else { of=collected(x,c); n=name_of(of)?(char *)name_of(of):NULL; c=arena_alloc(x->a,sizeof(*c)); *c=(Chain){.from=id(x,n),.at=e->span}; }
        c->reversed=true; end.a=fresh(x,"found"); end.b=fresh(x,"at"); before(x,end.b,true,NULL,method(x,of,"len",NULL,NULL)); before(x,end.a,true,NULL,id(x,"None")); tail=id(x,end.a);
    } else if (k==TRY_FOLD || k==TRY_FOR_EACH) {
        const char *n=type_name(want); int kind=eq(n,"Result")?1:eq(n,"Option")?2:0; Expr *f=closure_of(x,end.f); Item *here=x->v->here(x->v->sema);
        if (!kind && f) { n=type_name(f->closure_ret); kind=eq(n,"Result")?1:eq(n,"Option")?2:gives(f->rhs); }
        if (!kind && here) { n=type_name(here->ret_type); kind=eq(n,"Result")?1:eq(n,"Option")?2:0; }
        if (!kind) { fail(x,e->span,"CL3003","it is not known here whether this gives a Result or an Option; say so: `let x: Result<_, _> = ..`",e->method_name); return true; }
        end.wrapped=kind; Expr *whole;
        if (k==TRY_FOLD) {
            Expr *init=e->args[0]; if (init->kind==EXPR_INT && !init->num_suffix) init->open=true;
            TypeExpr *t=want && want->arg_count && whole_type(want->args[0])?want->args[0]:NULL; end.a=fresh(x,"sum"); before(x,end.a,true,t,init); whole=id(x,end.a);
        } else whole=mk(x,EXPR_TUPLE);
        end.b=fresh(x,"why"); before(x,end.b,true,NULL,kind==1?id(x,"None"):truth(x,false));
        char *why=fresh(x,"why");
        tail=kind==1?match2(x,id(x,end.b),variant(x,"Some",why),fn(x,"Err",id(x,why)),variant(x,"None",NULL),fn(x,"Ok",whole)):when(x,id(x,end.b),with_tail(x,id(x,"None")),with_tail(x,some(x,whole)));
    } else if (stored) { end.a=fresh(x,"out"); before(x,end.a,true,e->result && eq(type_name(e->result),"Vec")?e->result:NULL,path_fn(x,"Vec","new",NULL)); tail=id(x,end.a); }
    else if (k==COLLECT) {
        if (!collects(x,&end,want,e)) return true;
        tail=end.into==TO_NOTHING?mk(x,EXPR_TUPLE):id(x,end.a);
        if (end.wrapped==1) { char *why=fresh(x,"why"); tail=match2(x,id(x,end.b),variant(x,"Some",why),fn(x,"Err",id(x,why)),variant(x,"None",NULL),fn(x,"Ok",tail)); }
        if (end.wrapped==2) tail=when(x,id(x,end.b),with_tail(x,id(x,"None")),with_tail(x,some(x,tail)));
    } else if (k==SUM || k==PRODUCT || k==FOLD || k==RFOLD) {
        if (k==RFOLD) {
            bool turns=true;
            for (Stage *s=c->first;s;s=s->next) turns&=s->kind==MAP || s->kind==FILTER || s->kind==FILTER_MAP || s->kind==INSPECT || s->kind==CLONED || s->kind==COPIED || s->kind==NO_STAGE;
            if (turns && !(c->from->kind==EXPR_RANGE && !c->from->rhs)) {
                Expr *named=c->from->kind==EXPR_METHOD_CALL && eq(c->from->method_name,"into_iter") && !c->from->arg_count?receiver(c->from):c->from;
                if (chain_of(x,named)==3) c->from=method(x,named,"iter",NULL,NULL);
                c->reversed=!c->reversed;
            } else {
                Chain *all=arena_alloc(x->a,sizeof(*all)); *all=(Chain){.from=collected(x,c),.reversed=true,.at=e->span}; c=all;
            }
        }
        bool folding=k==FOLD || k==RFOLD;
        Expr *init=folding?e->args[0]:num(x,k==PRODUCT,NULL); const char *n=type_name(want);
        if (folding && init->kind==EXPR_INT && !init->num_suffix) init->open=true;
        if (!folding && (eq(n,"f64") || eq(n,"f32"))) { init=mk(x,EXPR_FLOAT); init->float_val=k==PRODUCT; init->num_suffix=(char *)n; }
        end.a=fresh(x,"sum"); before(x,end.a,true,want && whole_type(want) && (folding || number(n))?want:NULL,init); tail=id(x,end.a);
    } else if (k==COUNT) { end.a=fresh(x,"count"); before(x,end.a,true,NULL,num(x,0,"usize")); tail=id(x,end.a); }
    else if (k==ANY || k==ALL) { end.a=fresh(x,"found"); before(x,end.a,true,NULL,truth(x,k==ALL)); tail=id(x,end.a); }
    else if (k==PARTITION || k==UNZIP) {
        tail=mk(x,EXPR_TUPLE);
        for (int i=0;i<2;i++) {
            char *n=fresh(x,"out"); TypeExpr *t=want && want->kind==TY_TUPLE && want->arg_count==2 && whole_type(want->args[i])?want->args[i]:NULL;
            before(x,n,true,t,path_fn(x,"Vec","new",NULL)); ADD(x->a,tail->args,tail->arg_count,id(x,n)); if (i) end.b=n; else end.a=n;
        }
    } else if (k!=FOR_EACH && k!=BODY) {
        TypeExpr *finds=!stored && want && eq(type_name(want),"Option") && whole_type(want)?want:k==POSITION?NULL:e->result && eq(type_name(e->result),"Option")?e->result:found_type(x,e);
        if (!finds && (k==MIN || k==MAX || k==MIN_BY || k==MAX_BY || k==REDUCE) && changes_items(x,c)) finds=some_to_change(x);
        end.a=fresh(x,"found"); before(x,end.a,true,finds,id(x,"None")); tail=id(x,end.a);
        if (k==POSITION) { end.b=fresh(x,"at"); before(x,end.b,true,NULL,num(x,0,"usize")); }
        if (k==NTH) { end.b=fresh(x,"left"); before(x,end.b,true,NULL,e->args[0]); }
        if (k==MIN_BY_KEY || k==MAX_BY_KEY) { end.b=fresh(x,"key"); before(x,end.b,true,NULL,id(x,"None")); }
    }
    end.home=&x->first; loops(x,c,c->first,&end);
    x->first.ahead->tail_expr=tail; become(e,x->first.ahead); return true;
}

/* ---- what an Option or a Result does with a closure ---- */
static Expr *lent(X *x,Expr *on) {
    if (on && on->lends_place) on=on->lends_place;  /* an `as_ref()` that has become a `match` */
    while (on && on->kind==EXPR_METHOD_CALL && !on->arg_count && (eq(on->method_name,"as_ref") || eq(on->method_name,"as_mut") || eq(on->method_name,"as_deref") || eq(on->method_name,"as_deref_mut")) && from_library(x,on))
        on=un(x,TOK_AMP,receiver(on),strstr(on->method_name,"mut")!=NULL);
    return on;
}
static bool expand_option(const ClosureEnv *v,Expr *e) {
    static const char *const names[]={"map","and_then","map_err","unwrap_or_else","ok_or_else","or_else","filter","is_some_and","is_ok_and","is_err_and","is_none_or","map_or","map_or_else",
        "ok_or","ok","err","cloned","copied","flatten","unwrap_or_default","inspect","as_ref","as_mut","as_deref","as_deref_mut",NULL};
    bool as=!strncmp(e->method_name?e->method_name:"","as_",3);
    static const char *const only_option[]={"ok_or_else","ok_or","filter","is_some_and","is_none_or","cloned","copied","flatten",NULL},*const only_result[]={"map_err","is_ok_and","is_err_and","ok","err",NULL};
    const char *n=e->method_name;
    if (e->kind!=EXPR_METHOD_CALL || !one_of(n,names)) return false;
    X *x=start(v,e); Expr *f=e->arg_count?e->args[e->arg_count-1]:NULL,*g=e->arg_count>1?e->args[0]:NULL;
    int takes=eq(n,"map_or") || eq(n,"map_or_else")?2:eq(n,"ok") || eq(n,"err") || eq(n,"cloned") || eq(n,"copied") || eq(n,"flatten") || eq(n,"unwrap_or_default") || as?0:1;
    if (e->arg_count!=takes || iterates(x,receiver(e)) || !from_library(x,e)) return false;
    if (takes && !eq(n,"ok_or") && !callable(x,f)) return false;
    if (eq(n,"map_or_else") && !callable(x,g)) return false;
    if (eq(n,"unwrap_or_default") && receiver(e)->kind==EXPR_METHOD_CALL && eq(receiver(e)->method_name,"as_str") && !receiver(e)->arg_count) {  /* what is in a Json */
        Expr *none=mk(x,EXPR_STR); none->str_val=""; e->args=arena_alloc(x->a,sizeof *e->args); e->args[0]=none; e->arg_count=1; e->method_name="unwrap_or"; return true;
    }
    Expr *on=lent(x,as?e:receiver(e)); const char *t=v->type_of(v->sema,on);
    while (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1;
    int kind=eq(t,"Option")?1:eq(t,"Result")?2:0;
    if (!kind && t && strcmp(t,"_") && strcmp(t,"!")) return false;
    Expr *c=takes && !eq(n,"ok_or")?closure_of(x,eq(n,"map_or_else")?g:f):NULL;
    if (!kind) kind=one_of(n,only_option)?1:one_of(n,only_result)?2:0;
    if (!kind && (eq(n,"unwrap_or_else") || eq(n,"or_else") || eq(n,"map_or_else"))) kind=c?c->closure_param_count?2:1:0;
    if (eq(n,"map_or_else")) together(x,f,g);
    bool eager=eq(n,"ok_or") || eq(n,"map_or"); Expr *given=eq(n,"ok_or")?f:eager?g:NULL;
    bool moves=(takes && f->kind==EXPR_CLOSURE && f->moves) || (g && g->kind==EXPR_CLOSURE && g->moves) || (takes && f->kind==EXPR_BLOCK && in_block(f)) || (g && g->kind==EXPR_BLOCK && in_block(g));
    if (moves || (eager && !simple(given))) {  /* the value first, then what else there is */
        char *was=fresh(x,"value"); let(x,was,false,NULL,on); x->cur->stmts[x->cur->stmt_count-1]->whole=true; on=id(x,was);  /* what is made on the way to it stays until the statement is done: a guard */
        if (eager && !simple(given)) { char *k=fresh(x,"other"); let(x,k,false,NULL,given); given=id(x,k); }
        if (!eq(n,"ok_or") && f) f=own_captures(x,f);
        if (g && !eager) g=own_captures(x,g);
    }
    MatchArm arms[2][2]; memset(arms,0,sizeof(arms));
    char *val=fresh(x,"value"),*why=fresh(x,"why"); Elem got={id(x,val),NULL,NULL};
    Expr *good=NULL,*cur=x->cur,*b=block(x); x->cur=b;  /* what is done with the value: the same for both kinds */
    bool same=false;
    if (eq(n,"map") || eq(n,"and_then") || eq(n,"is_some_and") || eq(n,"is_ok_and") || eq(n,"is_none_or") || eq(n,"map_or") || eq(n,"map_or_else")) good=apply(x,f,&got,1,false);
    else if (eq(n,"filter")) { Expr *c1=apply(x,f,&got,1,true); good=when(x,c1,with_tail(x,some(x,id(x,val))),with_tail(x,id(x,"None"))); }
    else if (eq(n,"inspect")) { run(x,apply(x,f,&got,1,true)); good=id(x,val); }
    else if (eq(n,"cloned")) good=method(x,id(x,val),"clone",NULL,NULL);
    else if (eq(n,"copied")) good=un(x,TOK_STAR,id(x,val),false);
    else { good=id(x,val); same=true; }
    b->tail_expr=good; good=b->stmt_count?b:good; x->cur=cur; (void)same;
    bool rewrap=eq(n,"map") || eq(n,"map_err") || eq(n,"or_else") || eq(n,"cloned") || eq(n,"copied") || eq(n,"inspect") || as;
    for (int r=0;r<2;r++) {
        if (kind && kind!=r+1) continue;
        Expr *yes=eq(n,"ok_or") || eq(n,"ok_or_else")?fn(x,"Ok",good):eq(n,"ok")?some(x,good):rewrap?fn(x,r?"Ok":"Some",good):good,*no;
        Expr *err=fn(x,"Err",id(x,why)),*none=id(x,"None"),*inside=block(x); Elem w={id(x,why),NULL,NULL}; bool named=r!=0;
        x->cur=inside;
        if (eq(n,"map_err")) no=fn(x,"Err",apply(x,f,&w,1,false));
        else if (eq(n,"unwrap_or_else") || eq(n,"or_else")) no=apply(x,f,&w,r,false);
        else if (eq(n,"map_or_else")) no=apply(x,g,&w,r,false);
        else if (eq(n,"ok_or_else")) no=fn(x,"Err",apply(x,f,NULL,0,false));
        else if (eq(n,"ok_or")) no=fn(x,"Err",given);
        else if (eq(n,"map_or")) { no=given; named=false; }
        else if (eq(n,"unwrap_or_default")) {
            const TypeExpr *t=e->known; while (t && t->kind==TY_INFER) t=t->inner;
            const TypeExpr *in=t && t->kind==TY_REF && !t->is_mut?t->inner:NULL; while (in && in->kind==TY_INFER) in=in->inner;
            no=in && (in->kind==TY_SLICE || (in->kind==TY_NAMED && eq(in->name,"Vec")))?un(x,TOK_AMP,mk(x,EXPR_ARRAY_LIT),false):fn(x,"%default",NULL); named=false;
        }
        else if (eq(n,"is_some_and") || eq(n,"is_ok_and")) { no=truth(x,false); named=false; }
        else if (eq(n,"is_err_and")) { yes=truth(x,false); no=apply(x,f,&w,1,false); }
        else if (eq(n,"is_none_or")) no=truth(x,true);
        else if (eq(n,"ok")) { no=none; named=false; }
        else if (eq(n,"err")) { yes=none; no=some(x,id(x,why)); }
        else no=r?err:none;
        if (inside->stmt_count) { inside->tail_expr=no; no=inside; }
        x->cur=cur;
        bool used=!eq(n,"is_err_and") && !eq(n,"err");
        if (as && !r && !strstr(n,"deref")) yes->lends_place=on;  /* it holds a `&`, however the name in it is seen */
        arms[r][0]=(MatchArm){.pat=variant(x,r?"Ok":"Some",used?val:"_"),.body=yes,.span=x->at};
        arms[r][1]=(MatchArm){.pat=variant(x,r?"Err":"None",r?named?why:"_":NULL),.body=no,.span=x->at};
    }
    if (x->failed) return true;
    Expr *m=mk(x,EXPR_MATCH); m->cond=on; m->arms=arena_alloc(x->a,sizeof(arms[0])); m->arm_count=2; memcpy(m->arms,arms[kind==2],sizeof(arms[0]));
    m->flattens=eq(n,"flatten");
    if (!kind) { m->as_result=arena_alloc(x->a,sizeof(arms[1])); memcpy(m->as_result,arms[1],sizeof(arms[1])); }
    bool plain_as=as && !strstr(n,"deref") && !x->first.ahead->stmt_count;
    if (x->first.ahead->stmt_count) { x->first.ahead->tail_expr=m; m=x->first.ahead; }
    if (!m->known) m->known=e->known;  /* that it is a `&`, too: what is written here does not say so */
    become(e,m); if (plain_as) e->lends_place=on; return true;
}

/* ---- lists, maps and the rest ---- */
static Expr *ordering(X *x,Expr *on,Expr *arg,const char *how) { Expr *e=fn(x,how,un(x,TOK_AMP,on,false)); ADD(x->a,e->args,e->arg_count,un(x,TOK_AMP,arg,false)); return e; }
/* `Reverse(x)`, a key that goes the other way round; NULL for anything else. */
static Expr *turned(Expr *e) {
    Expr *f=e->kind==EXPR_CALL && e->arg_count==1?receiver(e):NULL; const char *n=!f?NULL:f->path_len?f->path_segs[f->path_len-1]:f->str_val;
    return eq(n,"Reverse")?e->args[0]:NULL;
}
static bool turns(Expr *e) { bool any=turned(e)!=NULL; if (e->kind==EXPR_TUPLE) for (int i=0;i<e->arg_count;i++) any|=turns(e->args[i]); return any; }
static Expr *key_order(X *x,Expr *a,Expr *b) {
    if (turned(a) && turned(b)) return fn(x,"%reverse",key_order(x,turned(a),turned(b)));
    if (!turns(a) || a->kind!=EXPR_TUPLE || b->kind!=EXPR_TUPLE || a->arg_count!=b->arg_count) return ordering(x,a,b,"%cmp");
    Expr *all=NULL;
    for (int i=0;i<a->arg_count;i++) { Expr *one=key_order(x,a->args[i],b->args[i]); if (all) { all=fn(x,"%then",all); ADD(x->a,all->args,all->arg_count,one); } else all=one; }
    return all;
}
static bool expand_list(const ClosureEnv *v,Expr *e) {
    static const char *const sorts[]={"sort_by","sort_unstable_by","sort_by_key","sort_unstable_by_key","sort_by_cached_key",NULL};
    const char *n=e->method_name; bool sort=one_of(n,sorts),dedup=eq(n,"dedup_by_key") || eq(n,"dedup"),retain=eq(n,"retain");
    if (e->kind!=EXPR_METHOD_CALL || (!sort && !dedup && !retain)) return false;
    X *x=start(v,e); Expr *f=e->arg_count?e->args[0]:NULL,*on=receiver(e);
    if (!from_library(x,e) || e->arg_count!=(eq(n,"dedup")?0:1)) return false;
    if (retain) { const char *t=v->type_of(v->sema,on); while (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1; if (t && (eq(t,"String") || eq(t,"str"))) return false; }  /* of a text: clack_methods.cl has it */
    if (f && !callable(x,f)) { fail(x,f->span,"CL3003","a closure or the name of a function belongs here",n); return true; }
    char *list=fresh(x,"list"); Expr *lent_it=un(x,TOK_AMP,on,true); lent_it->span=on->span;
    if (f) f=own_captures(x,f);
    if (eq(n,"sort_by_cached_key")) {
        char *keys=fresh(x,"keys"),*i=fresh(x,"i"),*w=fresh(x,"item"),*dst=fresh(x,"dst"),*src=fresh(x,"src");
        let(x,list,false,NULL,lent_it);
        let(x,keys,true,NULL,path_fn(x,"Vec","new",NULL));
        Expr *fill=for_over(x,i,two(x,EXPR_RANGE,TOK_DOTDOT,num(x,0,"usize"),method(x,id(x,list),"len",NULL,NULL))),*fb=block(x),*cur=x->cur;
        fill->by_ref=false; x->cur=fb;
        let(x,w,false,NULL,un(x,TOK_AMP,two(x,EXPR_INDEX,TOK_EOF,id(x,list),id(x,i)),false));
        Elem one={id(x,w),NULL,NULL};
        Expr *pair=mk(x,EXPR_TUPLE); ADD(x->a,pair->args,pair->arg_count,apply(x,f,&one,1,false)); ADD(x->a,pair->args,pair->arg_count,id(x,i));
        run(x,method(x,id(x,keys),"push",pair,NULL));
        x->cur=cur; fill->then_branch=fb; run(x,fill);
        char *a=fresh(x,"a"),*b=fresh(x,"b"); Expr *s=mk(x,EXPR_SORT),*in=block(x);
        x->cur=in;
        Expr *fa=mk(x,EXPR_FIELD),*fb0=mk(x,EXPR_FIELD);
        fa->lhs=id(x,a); fa->method_name=fa->str_val="0";
        fb0->lhs=id(x,b); fb0->method_name=fb0->str_val="0";
        in->tail_expr=two(x,EXPR_BINARY,TOK_GT,fa,fb0); in->tail_expr->any_order=true;
        x->cur=cur; s->lhs=un(x,TOK_AMP,id(x,keys),true); s->rhs=in;
        ADD(x->a,s->arms,s->arm_count,((MatchArm){.pat=pat(x,PAT_IDENT,a,false)})); ADD(x->a,s->arms,s->arm_count,((MatchArm){.pat=pat(x,PAT_IDENT,b,false)})); s->arm_count=0;
        run(x,s);
        char *j=fresh(x,"i");
        Expr *perm=for_over(x,j,two(x,EXPR_RANGE,TOK_DOTDOT,num(x,0,"usize"),method(x,id(x,keys),"len",NULL,NULL))),*pb=block(x);
        perm->by_ref=false; x->cur=pb;
        let(x,dst,true,NULL,id(x,j));
        Expr *wh=mk(x,EXPR_WHILE),*wb=block(x);
        Expr *kdst1=mk(x,EXPR_FIELD); kdst1->lhs=two(x,EXPR_INDEX,TOK_EOF,id(x,keys),id(x,dst)); kdst1->method_name=kdst1->str_val="1";
        wh->cond=two(x,EXPR_BINARY,TOK_NEQ,kdst1,id(x,dst));
        x->cur=wb;
        Expr *kdst2=mk(x,EXPR_FIELD); kdst2->lhs=two(x,EXPR_INDEX,TOK_EOF,id(x,keys),id(x,dst)); kdst2->method_name=kdst2->str_val="1";
        let(x,src,false,NULL,kdst2);
        Expr *kdst3=mk(x,EXPR_FIELD); kdst3->lhs=two(x,EXPR_INDEX,TOK_EOF,id(x,keys),id(x,dst)); kdst3->method_name=kdst3->str_val="1";
        run(x,two(x,EXPR_ASSIGN,TOK_EQ,kdst3,id(x,dst)));
        Expr *swb=block(x); x->cur=swb;
        run(x,method(x,id(x,list),"swap",id(x,dst),id(x,src)));
        set(x,dst,TOK_EQ,id(x,src));
        x->cur=wb;
        run(x,when(x,two(x,EXPR_BINARY,TOK_NEQ,id(x,src),id(x,j)),swb,NULL));
        wh->then_branch=wb; x->cur=pb; run(x,wh);
        x->cur=cur; perm->then_branch=pb; run(x,perm);
        if (!x->failed) become(e,x->first.ahead);
        return true;
    }
    if (sort) {
        char *a=fresh(x,"a"),*b=fresh(x,"b"); Expr *s=mk(x,EXPR_SORT),*in=block(x),*cur=x->cur; Elem both[2]={{id(x,a),NULL,NULL},{id(x,b),NULL,NULL}};
        x->cur=in;
        if (strstr(n,"key")) {
            Expr *one=apply(x,f,&both[0],1,false),*other=apply(x,f,&both[1],1,false);
            if (turns(one) && turns(other)) in->tail_expr=greater(x,key_order(x,one,other));
            else {
                char *ka=fresh(x,"key"),*kb=fresh(x,"key"); let(x,ka,false,NULL,one); let(x,kb,false,NULL,other);
                in->tail_expr=two(x,EXPR_BINARY,TOK_GT,id(x,ka),id(x,kb)); in->tail_expr->any_order=true;
            }
        } else in->tail_expr=greater(x,apply(x,f,both,2,false));
        x->cur=cur; s->lhs=lent_it; s->rhs=in;
        ADD(x->a,s->arms,s->arm_count,((MatchArm){.pat=pat(x,PAT_IDENT,a,false)})); ADD(x->a,s->arms,s->arm_count,((MatchArm){.pat=pat(x,PAT_IDENT,b,false)})); s->arm_count=0;
        run(x,s); if (!x->failed) become(e,x->first.ahead);
        return true;
    }
    /* What stays moves to the front, in its order, and the rest is cut off. */
    char *to=fresh(x,"to"),*at=fresh(x,"at"),*w=fresh(x,"item"),*stays=fresh(x,"stays"); int first=retain?0:1;
    let(x,list,false,NULL,lent_it); let(x,to,true,NULL,num(x,first,"usize")); let(x,at,true,NULL,num(x,first,"usize"));
    Expr *loop=mk(x,EXPR_WHILE),*b=block(x),*cur=x->cur; loop->cond=two(x,EXPR_BINARY,TOK_LT,id(x,at),method(x,id(x,list),"len",NULL,NULL)); x->cur=b;
    let(x,w,false,NULL,un(x,TOK_AMP,two(x,EXPR_INDEX,TOK_EOF,id(x,list),id(x,at)),false)); Elem one={id(x,w),NULL,NULL};
    if (retain) let(x,stays,false,NULL,apply(x,f,&one,1,false));
    else {
        char *p=fresh(x,"item"); Elem other={id(x,p),NULL,NULL};
        let(x,p,false,NULL,un(x,TOK_AMP,two(x,EXPR_INDEX,TOK_EOF,id(x,list),two(x,EXPR_BINARY,TOK_MINUS,id(x,to),num(x,1,"usize"))),false));
        if (f) {
            char *ka=fresh(x,"key"),*kb=fresh(x,"key"); let(x,ka,false,NULL,apply(x,f,&one,1,false)); let(x,kb,false,NULL,apply(x,f,&other,1,false));
            let(x,stays,false,NULL,two(x,EXPR_BINARY,TOK_NEQ,id(x,ka),id(x,kb)));
        } else let(x,stays,false,NULL,two(x,EXPR_BINARY,TOK_NEQ,un(x,TOK_STAR,id(x,w),false),un(x,TOK_STAR,id(x,p),false)));
    }
    Expr *keep=block(x),*move=block(x); x->cur=move; run(x,method(x,id(x,list),"swap",id(x,to),id(x,at)));
    x->cur=keep; run(x,when(x,two(x,EXPR_BINARY,TOK_NEQ,id(x,to),id(x,at)),move,NULL)); set(x,to,TOK_PLUSEQ,num(x,1,"usize"));
    x->cur=b; run(x,when(x,id(x,stays),keep,NULL)); set(x,at,TOK_PLUSEQ,num(x,1,"usize")); x->cur=cur; loop->then_branch=b; run(x,loop);
    run(x,method(x,id(x,list),"truncate",id(x,to),NULL));
    if (!x->failed) become(e,x->first.ahead);
    return true;
}
static Expr *slot_of(X *x,const char *map,const char *key) { return un(x,TOK_AMP,two(x,EXPR_INDEX,TOK_EOF,un(x,TOK_STAR,id(x,map),false),un(x,TOK_AMP,id(x,key),false)),true); }
static bool expand_entry(const ClosureEnv *v,Expr *e) {
    static const char *const names[]={"or_insert","or_insert_with","or_insert_with_key","or_default",NULL};
    if (e->kind!=EXPR_METHOD_CALL || !one_of(e->method_name,names)) return false;
    X *x=start(v,e); Expr *on=receiver(e),*change=NULL;
    if (on && on->kind==EXPR_METHOD_CALL && eq(on->method_name,"and_modify") && on->arg_count==1) { change=on->args[0]; on=receiver(on); }
    if (!on || on->kind!=EXPR_METHOD_CALL || !eq(on->method_name,"entry") || on->arg_count!=1 || !from_library(x,on) || e->arg_count!=!eq(e->method_name,"or_default")) return false;
    char *map=fresh(x,"map"),*key=fresh(x,"key"),*slot=fresh(x,"value");
    Expr *lent_it=un(x,TOK_AMP,receiver(on),true); lent_it->span=on->span;
    let(x,map,false,NULL,lent_it); x->cur->stmts[x->cur->stmt_count-1]->whole=true;  /* a guard it goes through is there until all of this is done */
    let(x,key,false,NULL,on->args[0]); x->cur->stmts[x->cur->stmt_count-1]->whole=true;
    Expr *value=NULL,*none=block(x),*cur=x->cur;
    if (eq(e->method_name,"or_insert") && !simple(e->args[0])) { char *k=fresh(x,"value"); let(x,k,false,NULL,e->args[0]); value=id(x,k); }
    x->cur=none;
    Elem looked={un(x,TOK_AMP,id(x,key),false),NULL,NULL};
    if (!value) value=!e->arg_count?fn(x,"%default",NULL):eq(e->method_name,"or_insert")?e->args[0]:apply(x,own_captures(x,e->args[0]),&looked,eq(e->method_name,"or_insert_with_key"),false);
    Expr *put=method(x,id(x,map),"insert",un(x,TOK_AMP,id(x,key),false),value); run(x,put); x->cur=cur;
    Expr *some_there=NULL;
    if (change) {
        some_there=block(x); x->cur=some_there; let(x,slot,false,NULL,slot_of(x,map,key));
        Elem one={id(x,slot),NULL,NULL}; run(x,apply(x,change,&one,1,false)); x->cur=cur;
    }
    Expr *look=method(x,id(x,map),"contains_key",un(x,TOK_AMP,id(x,key),false),NULL),*place=slot_of(x,map,key);
    if (!change) look->slot=put->slot=place->rhs->slot=slot;
    run(x,when(x,un(x,TOK_BANG,look,false),none,some_there));
    x->first.ahead->tail_expr=place;
    if (!x->failed) become(e,x->first.ahead);
    return true;
}
static bool expand_other(const ClosureEnv *v,Expr *e) {
    if (e->kind!=EXPR_METHOD_CALL) return false;
    X *x=start(v,e); const char *n=e->method_name;
    if ((eq(n,"cmp") || eq(n,"partial_cmp") || eq(n,"total_cmp")) && e->arg_count==1 && from_library(x,e)) { become(e,ordering(x,receiver(e),e->args[0],eq(n,"cmp")?"%cmp":eq(n,"total_cmp")?"%total_cmp":"%partial_cmp")); return true; }
    static const char *const of_order[]={"is_lt","is_le","is_gt","is_ge","is_eq","is_ne","reverse","then",NULL};
    if (one_of(n,of_order) && e->arg_count==eq(n,"then") && from_library(x,e)) {
        const char *t=v->type_of(v->sema,receiver(e));
        if (eq(t,"Ordering")) {
            char *own=arena_alloc(x->a,strlen(n)+2); own[0]='%'; strcpy(own+1,n);
            Expr *r=fn(x,own,receiver(e)); if (e->arg_count) ADD(x->a,r->args,r->arg_count,e->args[0]);
            become(e,r); return true;
        }
    }
    if (eq(n,"then_with") && e->arg_count==1 && callable(x,e->args[0]) && !v->any_own(v->sema,"then_with")) {
        char *a=fresh(x,"order"); let(x,a,false,NULL,receiver(e)); Expr *b=block(x),*cur=x->cur; x->cur=b; b->tail_expr=apply(x,own_captures(x,e->args[0]),NULL,0,false); x->cur=cur;
        x->first.ahead->tail_expr=when(x,fn(x,"%is_eq",id(x,a)),b,with_tail(x,id(x,a))); if (!x->failed) become(e,x->first.ahead); return true;
    }
    if ((eq(n,"then") || eq(n,"then_some")) && e->arg_count==1 && (eq(n,"then_some") || callable(x,e->args[0])) && from_library(x,e)) {
        const char *t=v->type_of(v->sema,receiver(e)); if (!eq(t,"bool") && !(eq(t,"_") && (eq(n,"then_some") || closure_of(x,e->args[0])))) return false;
        char *c=fresh(x,"given"); let(x,c,false,NULL,receiver(e)); Expr *b=block(x),*cur=x->cur,*r;
        if (eq(n,"then_some")) { char *k=fresh(x,"value"); let(x,k,false,NULL,e->args[0]); r=id(x,k); }
        else { Expr *f=own_captures(x,e->args[0]); x->cur=b; r=apply(x,f,NULL,0,false); }
        b->tail_expr=some(x,r); x->cur=cur; x->first.ahead->tail_expr=when(x,id(x,c),b,with_tail(x,id(x,"None"))); if (!x->failed) become(e,x->first.ahead); return true;
    }
    return false;
}
/* ---- the library's own functions that take a closure ---- */
/* In Clack itself, and written out where they are called like those of a program. `_` is any type. */
#define WIDE "(if (c as u32) < 128u32 { 1usize } else if (c as u32) < 2048u32 { 2usize } else if (c as u32) < 65536u32 { 3usize } else { 4usize })"  /* the bytes of c */
static const char ready_text[]=
    "impl String {\n"
    " fn split(&self, f: impl FnMut(char) -> bool) -> Vec<&str> { let mut out = Vec::new(); let mut from = 0usize; for (at, c) in self.char_indices() { if f(c) { out.push(&self[from..at]); from = at + " WIDE "; } } out.push(&self[from..]); out }\n"
    " fn split_terminator(&self, f: impl FnMut(char) -> bool) -> Vec<&str> { let mut out = Vec::new(); let mut from = 0usize; for (at, c) in self.char_indices() { if f(c) { out.push(&self[from..at]); from = at + " WIDE "; } } if from < self.len() { out.push(&self[from..]); } out }\n"
    " fn split_inclusive(&self, f: impl FnMut(char) -> bool) -> Vec<&str> { let mut out = Vec::new(); let mut from = 0usize; for (at, c) in self.char_indices() { if f(c) { let to = at + " WIDE "; out.push(&self[from..to]); from = to; } } if from < self.len() { out.push(&self[from..]); } out }\n"
    " fn rsplit(&self, f: impl FnMut(char) -> bool) -> Vec<&str> { let mut out = Vec::new(); let mut from = 0usize; for (at, c) in self.char_indices() { if f(c) { out.push(&self[from..at]); from = at + " WIDE "; } } out.push(&self[from..]); out.reverse(); out }\n"
    " fn splitn(&self, n: usize, f: impl FnMut(char) -> bool) -> Vec<&str> { let mut out = Vec::new(); let mut from = 0usize; if n == 0 { return out; } for (at, c) in self.char_indices() { if out.len() + 1 >= n { break; } if f(c) { out.push(&self[from..at]); from = at + " WIDE "; } } out.push(&self[from..]); out }\n"
    " fn rsplitn(&self, n: usize, f: impl FnMut(char) -> bool) -> Vec<&str> { let mut out = Vec::new(); if n == 0 { return out; } let mut cuts: Vec<(usize, usize)> = Vec::new(); for (at, c) in self.char_indices() { if f(c) { cuts.push((at, at + " WIDE ")); } } let mut to = self.len(); let mut i = cuts.len(); while i > 0 && out.len() + 1 < n { i -= 1; out.push(&self[cuts[i].1..to]); to = cuts[i].0; } out.push(&self[..to]); out }\n"
    " fn rsplit_once(&self, f: impl FnMut(char) -> bool) -> Option<(&str, &str)> { let mut from = 0usize; let mut to = 0usize; for (at, c) in self.char_indices() { if f(c) { from = at; to = at + " WIDE "; } } if to == 0 { return None; } Some((&self[..from], &self[to..])) }\n"
    " fn match_indices(&self, f: impl FnMut(char) -> bool) -> Vec<(usize, &str)> { let mut out = Vec::new(); for (at, c) in self.char_indices() { if f(c) { out.push((at, &self[at..at + " WIDE "])); } } out }\n"
    " fn split_once(&self, f: impl FnMut(char) -> bool) -> Option<(&str, &str)> { for (at, c) in self.char_indices() { if f(c) { return Some((&self[..at], &self[at + " WIDE "..])); } } None }\n"
    " fn matches(&self, f: impl FnMut(char) -> bool) -> Vec<&str> { let mut out = Vec::new(); for (at, c) in self.char_indices() { if f(c) { out.push(&self[at..at + " WIDE "]); } } out }\n"
    " fn find(&self, f: impl FnMut(char) -> bool) -> Option<usize> { for (at, c) in self.char_indices() { if f(c) { return Some(at); } } None }\n"
    " fn rfind(&self, f: impl FnMut(char) -> bool) -> Option<usize> { let mut found: Option<usize> = None; for (at, c) in self.char_indices() { if f(c) { found = Some(at); } } found }\n"
    " fn contains(&self, f: impl FnMut(char) -> bool) -> bool { for c in self.chars() { if f(c) { return true; } } false }\n"
    " fn starts_with(&self, f: impl FnMut(char) -> bool) -> bool { for c in self.chars() { return f(c); } false }\n"
    " fn ends_with(&self, f: impl FnMut(char) -> bool) -> bool { let mut last = false; for c in self.chars() { last = f(c); } last }\n"
    " fn strip_prefix(&self, f: impl FnMut(char) -> bool) -> Option<&str> { for c in self.chars() { if f(c) { return Some(&self[" WIDE "..]); } break; } None }\n"
    " fn strip_suffix(&self, f: impl FnMut(char) -> bool) -> Option<&str> { let mut to = 0usize; let mut last = false; for (at, c) in self.char_indices() { to = at; last = f(c); } if last { Some(&self[..to]) } else { None } }\n"
    " fn trim_start_matches(&self, f: impl FnMut(char) -> bool) -> &str { let mut from = 0usize; for c in self.chars() { if !f(c) { break; } from += " WIDE "; } &self[from..] }\n"
    " fn trim_end_matches(&self, f: impl FnMut(char) -> bool) -> &str { let mut to = 0usize; for (at, c) in self.char_indices() { if !f(c) { to = at + " WIDE "; } } &self[..to] }\n"
    " fn trim_matches(&self, f: impl FnMut(char) -> bool) -> &str { let mut from = self.len(); let mut to = 0usize; for (at, c) in self.char_indices() { if !f(c) { if from > at { from = at; } to = at + " WIDE "; } } if from > to { return &self[..0]; } &self[from..to] }\n"
    "}\n"
    "impl Vec {\n"
    " fn binary_search_by(&self, f: impl FnMut(_) -> Ordering) -> Result<usize, usize> { let mut size = self.len(); if size == 0 { return Err(0); } let mut base = 0usize; while size > 1 { let half = size / 2; let mid = base + half; if !f(&self[mid]).is_gt() { base = mid; } size -= half; } let last: Ordering = f(&self[base]); if last.is_eq() { Ok(base) } else if last.is_lt() { Err(base + 1) } else { Err(base) } }\n"
    " fn binary_search_by_key(&self, key: _, f: impl FnMut(_) -> _) -> Result<usize, usize> { let mut size = self.len(); if size == 0 { return Err(0); } let mut base = 0usize; while size > 1 { let half = size / 2; let mid = base + half; if !f(&self[mid]).cmp(&*key).is_gt() { base = mid; } size -= half; } let last: Ordering = f(&self[base]).cmp(&*key); if last.is_eq() { Ok(base) } else if last.is_lt() { Err(base + 1) } else { Err(base) } }\n"
    " fn partition_point(&self, f: impl FnMut(_) -> bool) -> usize { let mut size = self.len(); if size == 0 { return 0; } let mut base = 0usize; while size > 1 { let half = size / 2; let mid = base + half; if f(&self[mid]) { base = mid; } size -= half; } if f(&self[base]) { base + 1 } else { base } }\n"
    "}\n"
    "impl Option {\n"
    " fn get_or_insert_with(&mut self, f: impl FnOnce() -> _) -> _ { if self.is_none() { *self = Some(f()); } self.as_mut().unwrap() }\n"
    "}\n"
    "impl Map {\n"
    " fn retain(&mut self, f: impl FnMut(_, _) -> bool) { let keys = self.keys(); for k in keys { let stays = f(&k, &mut self[&k]); if !stays { self.remove(&k); } } }\n"
    "}\n";
static ModuleAst *ready_functions(X *x) {
    if (*x->v->ready) return *x->v->ready;
    SourceFile *text=arena_alloc(x->a,sizeof(*text)); *text=(SourceFile){.path="closures",.data=(char *)ready_text,.len=sizeof(ready_text)-1,.in_memory=true};
    TokenList t={0}; ModuleAst *m=clack_lex(x->a,text,false,&t,x->v->d)?clack_parse(x->a,&t,0,"closures",x->v->d):NULL; clack_token_list_free(&t);
    if (m) clack_closure_params(x->a,&m,1);
    return *x->v->ready=m;
}
/* `[',', ';']` where a text is taken apart: any of these. */
static Expr *any_of(X *x,Expr *f) {
    while (f && f->kind==EXPR_UNARY && f->op==TOK_AMP) f=f->rhs?f->rhs:f->lhs;
    if (f && f->kind==EXPR_METHOD_CALL && f->of_range && f->arg_count==1 && f->args[0]->kind==EXPR_INT && !f->args[0]->int_val) f=receiver(f);  /* `[..][..]` */
    if (!f || f->kind!=EXPR_ARRAY_LIT || !f->arg_count) return NULL;
    Expr *c=mk(x,EXPR_CLOSURE),*all=NULL; char *n=fresh(x,"c"); c->span=f->span;
    for (int i=0;i<f->arg_count;i++) { Expr *one=two(x,EXPR_BINARY,TOK_EQEQ,id(x,n),f->args[i]); all=all?two(x,EXPR_BINARY,TOK_OROR,all,one):one; }
    ADD(x->a,c->closure_params,c->closure_param_count,((Param){.name=n,.pat=pat(x,PAT_IDENT,n,false),.span=f->span})); c->rhs=c->then_branch=c->tail_expr=all; return c;
}
static bool put_in(const ClosureEnv *v,X *x,Expr *e,Item *f,char *self,bool refers,const char *library);
/* These text methods take a character predicate as their last argument. */
bool clack_char_predicate(const char *method,int args) {
    static const char *const names[]={"split","split_terminator","split_inclusive","rsplit","split_once","rsplit_once","matches","match_indices","find","rfind","contains","starts_with","ends_with","strip_prefix","strip_suffix",
        "trim_start_matches","trim_end_matches","trim_matches",NULL};
    return args==1 ? one_of(method,names) : args==2 && (eq(method,"splitn") || eq(method,"rsplitn"));
}
static bool expand_ready(const ClosureEnv *v,Expr *e) {
    static const char *const names[]={"binary_search_by","binary_search_by_key","partition_point","get_or_insert_with","retain",NULL};
    const char *n=e->method_name; Expr *f=e->arg_count?e->args[e->arg_count-1]:NULL,*g;
    if (e->kind!=EXPR_METHOD_CALL || !f || (!clack_char_predicate(n,e->arg_count) && !one_of(n,names))) return false;
    X *x=start(v,e); g=any_of(x,f);
    Expr *c=closure_of(x,f); bool of_char=f->path_len>1 && eq(f->path_segs[f->path_len-2],"char"),is_fn=(f->kind==EXPR_IDENT || f->kind==EXPR_PATH) && v->is_fn(v->sema,f);
    if ((!g && !c && !of_char && !is_fn) || iterates(x,receiver(e)) || !from_library(x,e)) return false;
    if (eq(n,"retain") && c && c->closure_param_count!=2) return false;
    ModuleAst *m=ready_functions(x); if (!m) return false;
    char *t=v->type_of(v->sema,receiver(e)); bool refers=t && *t=='&';
    const char *of=t; while (of && *of=='&') of+=!strncmp(of,"&mut ",5)?5:1;
    bool known=of && strcmp(of,"_");
    for (int i=0;i<m->item_count;i++) {
        const char *want=m->items[i]->target_type; size_t len=strlen(want);
        if (known && strncmp(of,want,len) && !(eq(want,"String") && !strncmp(of,"str",3)) && !(eq(want,"Vec") && *of=='[')) continue;
        for (int j=0;j<m->items[i]->method_count;j++) {
            Item *it=m->items[i]->methods[j]; if (!eq(it->name,n) || it->param_count!=e->arg_count+1) continue;
            if (g) { if (!eq(want,"String")) return false; e->args[e->arg_count-1]=g; }
            return put_in(v,x,e,it,NULL,refers,want);
        }
    }
    return false;
}
/* `f(a, b)` of a variable that holds a closure: its body, with what it was made with. */
static bool expand_call(const ClosureEnv *v,Expr *e) {
    Expr *f=e->kind==EXPR_CALL?e->callee?e->callee:e->lhs:NULL;
    if (plain_ident(f) && !v->held(v->sema,name_of(f)) && v->local(v->sema,name_of(f),NULL) && v->own(v->sema,"call__",f)) {  /* a closure that is a value, given to a function that is written out here */
        Expr *now=method(start(v,e),f,"call__",NULL,NULL); now->args=e->args; now->arg_count=e->arg_count; become(e,now); return false;
    }
    if (!f || !(f->kind==EXPR_CLOSURE || (plain_ident(f) && v->held(v->sema,name_of(f))))) return false;
    X *x=start(v,e); Elem args[16]; if (e->arg_count>16) { fail(x,e->span,"CL3006","wrong number of arguments",NULL); return true; }
    for (int i=0;i<e->arg_count;i++) args[i]=kept(x,(Elem){e->args[i],NULL,NULL},"value");
    Expr *c=closure_of(x,f);
    if (c->changes && plain_ident(f) && !f->passed_on) { fail(x,e->span,"CL3008","this closure changes what it names, so it needs `let mut`",c->changes); return true; }
    if (c->closure_param_count!=e->arg_count) { fail(x,e->span,"CL3006",clack_arity_message(x->a,plain_ident(f)?name_of(f):NULL,c->closure_param_count,c->closure_param_count,e->arg_count),NULL); return true; }
    bool ends=c->takes_own;  /* what it was given ends with it: an `Rc` is counted, a guard lets go */
    if (c->gives_alone) for (int i=0;i<e->arg_count;i++) { TypeExpr *t=c->closure_params[i].type; ends|=t && t->kind==TY_NAMED && !eq(t->name,"String") && v->copied(v->sema,t->name)==0; }
    x->first.ahead->tail_expr=apply(x,f->kind==EXPR_CLOSURE?own_captures(x,f):f,args,e->arg_count,false);
    if (!x->failed) { become(e,x->first.ahead); if (ends) e->loose=false; }
    return true;
}
static bool fn_type(TypeExpr *t) { while (t && t->kind==TY_REF) t=t->inner; return t && t->kind==TY_FN && t->name; }
/* A call of a function of the program that takes a closure: its body, with the closure in the place of the parameter. */
static bool expand_taker(const ClosureEnv *v,Expr *e) {
    char *self=NULL; bool refers=false;
    if (e->kind==EXPR_METHOD_CALL && iterates(start(v,e),receiver(e))) return false;
    Item *f=v->taker(v->sema,e,&self,&refers);
    if (!f) return false;
    return put_in(v,start(v,e),e,f,self,refers,NULL);
}
static TypeExpr *text_lent(X *x) {
    TypeExpr *t=arena_alloc(x->a,sizeof(*t)),*r=arena_alloc(x->a,sizeof(*r)); *t=(TypeExpr){.kind=TY_NAMED,.name="str"}; *r=(TypeExpr){.kind=TY_REF,.inner=t}; return r;
}
static bool is_open_text(X *x,Expr *of) { const char *t=x->v->type_of(x->v->sema,of); return !t || eq(t,"_") || eq(t,"&_"); }
static bool put_in(const ClosureEnv *v,X *x,Expr *e,Item *f,char *self,bool refers,const char *library) {
    bool on_text=library && eq(library,"String");  /* `library`: the type a function of the library is one of, or NULL */
    int off=e->kind==EXPR_METHOD_CALL && f->param_count && f->params[0].is_self; const Subst *s=NULL;
    if (f->requires_count || f->ensures_count) { fail(x,f->span,"CL3003","a function that takes a closure has no contract",f->source_name); return true; }
    if (f->param_count!=e->arg_count+off) {
        int params=f->param_count-off;
        fail(x,e->span,"CL3006",clack_arity_message(x->a,clack_call_name(v->sema,f,f->name),params,params,e->arg_count),NULL);
        return true;
    }
    if (e->kind==EXPR_METHOD_CALL && !off) { fail(x,e->span,"CL3006","this function does not take a receiver",f->source_name); return true; }
    if (!f->body) { fail(x,e->span,"CL3003","only a function with a body can take a closure",f->source_name); return true; }
    for (int i=0;i<e->arg_count;i++) for (int j=0;j<i;j++) if (fn_type(f->params[i+off].type) && fn_type(f->params[j+off].type)) together(x,e->args[j],e->args[i]);
    for (int i=0;i<f->param_count;i++) {
        Param *p=&f->params[i]; Expr *a=i<off?receiver(e):e->args[i-off]; Subst *one=arena_alloc(x->a,sizeof(*one)); Expr *to;
        if (fn_type(p->type)) {
            TypeExpr *t=p->type; while (t->kind==TY_REF) t=t->inner;
            bool changed=false;
            while (a->kind==EXPR_UNARY && a->op==TOK_AMP) { changed|=a->is_mut_ref; a=a->rhs?a->rhs:a->lhs; }
            if (changed && plain_ident(a) && !a->passed_on && v->held(v->sema,name_of(a)) && v->held(v->sema,name_of(a))->changes) { fail(x,a->span,"CL3008","this closure changes what it names, so it needs `let mut`",v->held(v->sema,name_of(a))->changes); return true; }
            if (a->kind==EXPR_PATH && a->path_len>1 && t->arg_count<3) {  /* `char::is_numeric` is a method */
                Expr *f=mk(x,EXPR_CLOSURE); Elem given[2]; f->span=a->span;
                for (int k=0;k<t->arg_count;k++) { char *n=fresh(x,"value"); given[k]=(Elem){id(x,n),NULL,NULL}; ADD(x->a,f->closure_params,f->closure_param_count,((Param){.name=n,.pat=pat(x,PAT_IDENT,n,false),.span=a->span})); }
                v->named(v->sema,a); f->rhs=f->then_branch=f->tail_expr=apply(x,a,given,t->arg_count,false); a=f;
            }
            if (a->kind==EXPR_BLOCK && in_block(a)) a=own_captures(x,a);
            Expr *c=closure_of(x,a);
            if (!c && a->kind!=EXPR_IDENT && a->kind!=EXPR_PATH) { fail(x,a->span,"CL3003","a closure or the name of a function belongs here",p->name); return true; }
            if (c && c->closure_param_count!=t->arg_count) { char *m=arena_alloc(x->a,64); snprintf(m,64,"this closure has to take %d argument%s",t->arg_count,t->arg_count==1?"":"s"); fail(x,c->span,"CL3006",m,p->name); return true; }
            if (!c) v->named(v->sema,a);
            if (a->kind==EXPR_CLOSURE) {
                a=own_captures(x,a); if (!a->home) a->home=v->here(v->sema);
                if (!a->closure_ret && t->inner && whole_type(t->inner) && !(t->inner->kind==TY_REF)) a->closure_ret=t->inner;  /* what it gives is said by the function */
                for (int k=0;k<t->arg_count;k++) if (!a->closure_params[k].type && whole_type(t->args[k]) && t->args[k]->kind!=TY_REF && a->closure_params[k].pat->kind==PAT_IDENT) a->closure_params[k].type=t->args[k];
            }
            else if (c && !c->closure_ret && !c->result && !c->gives_refs && t->inner && whole_type(t->inner) && t->inner->kind!=TY_REF) c->closure_ret=t->inner;  /* the same where it has a name: `let no = |_| Err(..);` says only half of it */
            if (plain_ident(a) && !a->passed_on) { Expr *it=arena_alloc(x->a,sizeof(*it)); *it=*a; it->passed_on=true; a=it; }
            to=a;
        } else {
            char *n=fresh(x,p->name); TypeExpr *t=p->type; x->self=self; t=copy_type(x,t); x->self=NULL;
            if (i<off && p->self_ref) a=un(x,TOK_AMP,refers || (on_text && is_open_text(x,a) && is_place(a))?un(x,TOK_STAR,a,false):a,p->self_mut);
            if (library && i<off) t=on_text && is_open_text(x,receiver(e))?text_lent(x):NULL;  /* a text is known as one, also where its type is not found out yet */
            let(x,n,p->is_mut && !p->self_ref,t && t->kind!=TY_INFER?t:NULL,a); x->cur->stmts[x->cur->stmt_count-1]->whole=true; to=id(x,n);  /* what is made for an argument lasts as long as the statement with the call, as in Rust */
        }
        *one=(Subst){p->name,to,s,false}; s=one;
    }
    x->self=self; x->other=true; x->ready=library!=NULL; x->names_of=f; Expr *body=copy(x,f->body,s); x->names_of=NULL; x->ready=false; TypeExpr *ret=copy_type(x,f->ret_type); x->self=NULL; x->other=false;
    if (body->kind!=EXPR_BLOCK) body=with_tail(x,body);
    body->here=true; body->home=library?NULL:f; body->closure_ret=ret && whole_type(ret)?ret:NULL;
    if (!body->known) body->known=e->known;  /* the type of the call is that of what stands for it */
    if (!x->first.ahead->known) x->first.ahead->known=e->known;
    x->first.ahead->tail_expr=body; if (!x->failed) become(e,x->first.ahead);
    return true;
}
/* `f(std::iter::once(x))`: where nothing goes through it here, it is the list of what it gives. */
static bool expand_maker(const ClosureEnv *v,Expr *e) {
    const char *n=maker(e); Expr *f=receiver(e);
    if (!n || !(eq(n,"once") || eq(n,"empty") || eq(n,"repeat_n")) || (f->path_len<3 && v->is_fn(v->sema,f))) return false;
    Expr *list=mk(start(v,e),EXPR_MACRO_CALL); list->method_name=list->str_val="vec"; list->args=e->args; list->arg_count=e->arg_count; list->known=e->known; list->full=e->full;
    if (eq(n,"repeat_n")) list->op=TOK_SEMI;
    *e=*list; return true;
}
bool clack_expand(const ClosureEnv *v,Expr *e) {
    int before=v->d->error_count;
    bool done=e->kind==EXPR_FOR?e->for_iter && expand_chain(v,e):e->kind==EXPR_CALL?expand_maker(v,e) || expand_call(v,e) || expand_taker(v,e):e->kind==EXPR_METHOD_CALL && e->method_name && receiver(e) &&
        (expand_taker(v,e) || expand_step(v,e) || expand_chain(v,e) || expand_ready(v,e) || expand_option(v,e) || expand_list(v,e) || expand_entry(v,e) || expand_other(v,e));
    if (done && v->d->error_count>before) { Span at=e->span; memset(e,0,sizeof(*e)); e->kind=EXPR_TUPLE; e->span=at; }
    return done;
}
/* Whether a value of a type that generic.c found is a copy where it is used: 1, 0, or -1 where that cannot be told. */
static int found_copied(X *x,const TypeExpr *t) {
    while (t && t->kind==TY_INFER) t=t->inner;
    if (!t) return -1;
    if (t->kind==TY_REF) return !t->is_mut;
    bool both=t->kind==TY_TUPLE || (t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result")));
    static const char *const owners[]={"Vec","String","Map","Box","Rc","Arc",NULL};  /* whatever is in them */
    if (t->kind==TY_NAMED && one_of(t->name,owners)) return 0;
    if (!both) return t->kind==TY_NAMED && t->name?x->v->copied(x->v->sema,t->name):-1;
    int all=t->arg_count?1:-1; for (int i=0;i<t->arg_count && all;i++) { int one=found_copied(x,t->args[i]); if (one<=0) all=one; }
    for (int i=0;i<t->arg_count && all;i++) if (!found_copied(x,t->args[i])) all=0;
    return all;
}
typedef struct Used { const char *name; const TypeExpr *of; } Used;
static bool used_as(X *x,Expr *e,void *at) { Used *u=at; (void)x; if (is_var(e,u->name) && known(e)) u->of=known(e); return u->of!=NULL; }
/* `let f = |x| ..;`: from here on `f` is known as the closure returned. What it names of the variables around it is lent to it or taken by it
 * right here, by a `let` of its own for each, and stays so until its last call, as in Rust. */
Expr *clack_hold(const ClosureEnv *v,Expr *f,bool mut,Stmt ***lets,int *count) {
    X *x=start(v,f); const Subst *s=NULL; bool once=false; f=by_parts(x,f); Expr *plain=f;
    for (Free *k=captured(x,f);k;k=k->next) {
        bool can=false; const char *t=type_named(x,k->name,&can); int u=uses(x,f->rhs,k->name,true),copy_it=v->copied(v->sema,t);
        if (copy_it<0 && *t!='&') { Used at={k->name,NULL}; within(x,f->rhs,used_as,&at); copy_it=found_copied(x,at.of?at.of:v->found(v->sema,k->name)); }
        Part *part=part_of(x,k->name); const char *of=part?v->local(v->sema,part->of,NULL):NULL; bool lent=of && *of=='&';  /* a part of what is lent to the function */
        bool reads=*t=='&' && strncmp(t,"&mut ",5),writes=!strncmp(t,"&mut ",5); char *n=fresh(x,k->name); Expr *to=id(x,n),*from=var(x,k->name); from->span=f->span;
        if ((u&WRITTEN) && !mut && !(f->moves && copy_it<0) && !f->changes) f->changes=k->name;
        once|=(u&GIVEN) && !copy_it && !reads && !writes && !lent;  /* it hands this on, so it is called once, and nothing of it is left that would have to be `mut` */
        if (f->moves || reads) let(x,n,true,NULL,from);
        else if (writes) { Expr *r=un(x,TOK_AMP,un(x,TOK_STAR,from,false),(u&WRITTEN)!=0 || (u&GIVEN)!=0); let(x,n,false,NULL,r); }
        else if (u&WRITTEN) { let(x,n,false,NULL,un(x,TOK_AMP,from,true)); to=un(x,TOK_STAR,to,false); }
        else if ((u&GIVEN) && !copy_it && !lent) let(x,n,true,NULL,from);
        else if ((u&GIVEN) && copy_it<0 && !lent) {
            if (can) { fail(x,f->span,"CL3003","it is not known here whether this closure takes the variable or only looks at it; write its type where it is made",k->name); break; }
            let(x,n,true,NULL,from);
        } else { let(x,n,false,NULL,un(x,TOK_AMP,from,false)); to=un(x,TOK_STAR,to,false); }
        Subst *one=arena_alloc(x->a,sizeof(*one)); *one=(Subst){k->name,to,s,false}; s=one;
    }
    const char *changes=once?NULL:f->changes; f=copy(x,plain,s); f->changes=changes; f->moves=false; if (!f->home) f->home=v->here(v->sema);
    *lets=x->first.ahead->stmts; *count=x->first.ahead->stmt_count; return f;
}
