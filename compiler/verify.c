/* Abstract interpreter for typed Clack MIR.  Assertions are queries, not
 * assumptions.  Only preconditions and actual control-flow edges refine state.
 * An instruction is safe iff it was proved on EVERY path reaching it. */
#include "clack.h"
#include "wasm.h"
#include <limits.h>
#include <inttypes.h>
#ifndef _WIN32
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>
#endif

static bool eq(const char *a,const char *b) { return a && b && !strcmp(a,b); }
static char *name(Expr *e) {
    if (!e) return NULL;
    return e->method_name?e->method_name:e->path_len?e->path_segs[e->path_len-1]:e->str_val;
}
static Expr *operand(Expr *e) { return e->rhs?e->rhs:e->lhs; }
/* The end of an interval is a mathematical integer, so that a u64 above INT64_MAX is never mistaken for one below zero. A compiler
 * without 128-bit integers knows nothing of the values of u64 and usize (see `domain`): what it says is less, and as true. */
#ifdef __SIZEOF_INT128__
__extension__ typedef __int128 Num;
#define NUM_MAX ((Num)(((__extension__ (unsigned __int128)1)<<127)-1))
#define NUM_MIN (-NUM_MAX-1)
#define U64_KNOWN true
#else
typedef int64_t Num;
#define NUM_MAX INT64_MAX
#define NUM_MIN INT64_MIN
#define U64_KNOWN false
#endif
#if defined(__GNUC__) || defined(__clang__)
#define APART __attribute__((noinline))  /* called from many places: one copy of it is enough */
#define SELDOM __attribute__((cold,noinline))
#else
#define APART
#define SELDOM
#endif
static Num least(Num a,Num b) { return a<b?a:b; }
static Num most(Num a,Num b) { return a>b?a:b; }
static bool add(Num x,Num y,Num *z) {
    if ((y>0 && x>NUM_MAX-y)||(y<0 && x<NUM_MIN-y)) return false;
    *z=x+y; return true;
}
static bool sub(Num x,Num y,Num *z) {
    if ((y<0 && x>NUM_MAX+y)||(y>0 && x<NUM_MIN+y)) return false;
    *z=x-y; return true;
}
APART static bool mul(Num x,Num y,Num *z) {
    if (x>0 && (y>NUM_MAX/x || y<NUM_MIN/x)) return false;
    if (x<0 && ((y>0 && x<NUM_MIN/y)||(y<0 && x<NUM_MAX/y))) return false;
    *z=x*y; return true;
}
static bool in_form(Num n) { return n>=INT64_MIN && n<=INT64_MAX; }
/* Affine terms are immutable symbols, not mutable local numbers. Non-affine
 * values still carry intervals. Zero symbol denotes an absent term. */
typedef struct { int x,y; int64_t c; bool valid; } Form;
/* Of a list or a text (see `sized`) this is the length, and only what asks for the length may look at it. */
typedef struct { Num lo,hi; Form form; bool known,nz,dropped; } Value;
typedef struct { Form a,b; TokenKind op; } Fact;
#define MAX_FACTS 64
/* One block of memory: the values, and then the facts, of which only those that are there are copied. */
typedef struct { int count; Fact *facts; Value v[]; } Env;
typedef struct {
    int first,count,queries;
    bool visited,safe,u32_div;
} Check;
typedef struct {
    Arena *arena;
    const SemaProgram *s;
    MirFunc *f;
    VerifyReport *report;
    DiagList *d;
    Check **checks;
    Env **headers;
    Env **joined;
    int *visits;
    int *lent, lent_count;  /* the places that a `&mut` is made of, and the `&mut` to lists that are handed on */
    bool *sized;            /* of each place: whether it is a list or a text, or refers to one */
    int next_symbol,steps;
    int *name_at,*name_next;
    unsigned name_mask;
    size_t bytes;
    const Expr **late;      /* the places `v[i]` that are written to after something that may change v, in the order of their addresses */
    int late_count,late_cap;
    bool incomplete;
} Context;
typedef struct {
    Context *c;
    Env *env;
    int result;
    Item *callee;
    MirInst *args;
    bool pre,post;
    bool done;  /* it was worked out already, and did not panic */
} Eval;
static Value literal(Num n) { bool fine=in_form(n); return (Value){.lo=n,.hi=n,.known=true,.nz=n!=0,.form={0,0,fine?(int64_t)n:0,fine}}; }
static Value range(Num lo,Num hi) { return (Value){.lo=lo,.hi=hi,.known=true,.nz=lo>0||hi<0}; }
static int size_bits=64;  /* of usize and isize, for the target; set before any function is looked at */
static int bits(const char *t) {
    if (!t || (*t!='i' && *t!='u')) return 0;
    if (eq(t+1,"8")) return 8;
    if (eq(t+1,"16")) return 16;
    if (eq(t+1,"32")) return 32;
    if (eq(t+1,"64")) return 64;
    if (eq(t+1,"size")) return size_bits;
    return 0;
}
APART static Value domain(const char *t) {
    if (eq(t,"bool")) return range(0,1);
    int w=bits(t);
    if (!w || (w==64 && *t=='u' && !U64_KNOWN)) return (Value){0};
    if (w==64 && *t=='u') return range(0,(Num)UINT64_MAX);
    if (w==64) return range(INT64_MIN,INT64_MAX);
    if (*t=='u') return range(0,(INT64_C(1)<<w)-1);
    int64_t h=INT64_C(1)<<(w-1); return range(-h,h-1);
}
/* `Vec`, `String`, `str`, `[T]` and references to them, but not `[T;4]`. */
APART static bool list_type(const char *t) {
    while (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1;
    if (!t) return false;
    if (eq(t,"Vec") || !strncmp(t,"Vec<",4) || eq(t,"String") || eq(t,"str")) return true;
    if (*t!='[') return false;
    int deep=0;
    for (;*t;t++) {
        if (*t=='[') deep++; else if (*t==']' && !--deep) return !t[1];
        if (*t==';' && deep==1) return false;
    }
    return false;
}
static bool place_sized(const MirLocal *v) {
    if (v->own_list || v->once || v->gate) return false;
    if (!eq(v->type_name,"_")) return list_type(v->type_name);
    const TypeExpr *t=v->full;
    while (t && t->kind==TY_REF) t=t->inner;
    return t && (t->kind==TY_SLICE || (t->kind==TY_NAMED && (eq(t->name,"Vec") || eq(t->name,"String") || eq(t->name,"str"))));
}
static Value place_domain(Context *c,int id) {
    if (c->sized[id]) return range(0,size_bits==64?INT64_MAX:(INT64_C(1)<<size_bits)-1);
    return domain(c->f->locals[id].type_name);
}
/* Never carry a wide affine identity through an implicit narrowing. */
APART static bool fits(Value v,const char *t) {
    int w=bits(t);
    if (!v.known || !w) return true;
    Value d=domain(t);
    if (!d.known) return v.lo>=0;  /* u64 without Num of 128 bits: no end is above INT64_MAX there */
    return v.lo>=d.lo && v.hi<=d.hi;
}
static bool narrows(Value v,const char *t) { return !fits(v,t) && bits(t)!=64 && !eq(t,"usize") && !eq(t,"isize"); }
static bool single(Value a) { return a.known && a.lo==a.hi; }
static bool nonzero(Value a) { return a.known && (a.nz || a.lo>0 || a.hi<0); }
static Form form(Value a) { return a.form.valid?a.form:single(a)?literal(a.lo).form:(Form){0}; }
static bool same(Form a,Form b) {
    return a.valid && b.valid && a.x==b.x && a.y==b.y && a.c==b.c;
}
APART static Form combine(Form a,Form b,bool minus) {
    if (!a.valid || !b.valid) return (Form){0};
    int ids[]={a.x,a.y,minus?-b.x:b.x,minus?-b.y:b.y};
    for (int i=0;i<4;i++) for (int j=i+1;j<4;j++) if (ids[i]==-ids[j]) ids[i]=ids[j]=0;
    Form r={.valid=true};
    for (int i=0;i<4;i++) if (ids[i]) {
        if (!r.x) r.x=ids[i]; else if (!r.y) r.y=ids[i]; else return (Form){0};
    }
    if (r.y && r.y<r.x) { int t=r.x;r.x=r.y;r.y=t; }
    Num n; r.valid=(minus?sub(a.c,b.c,&n):add(a.c,b.c,&n)) && in_form(n);
    if (r.valid) r.c=(int64_t)n;
    return r;
}
static TokenKind negate(TokenKind op) {
    switch (op) {
    case TOK_EQEQ:return TOK_NEQ; case TOK_NEQ:return TOK_EQEQ;
    case TOK_LT:return TOK_GE; case TOK_LE:return TOK_GT;
    case TOK_GT:return TOK_LE; case TOK_GE:return TOK_LT;
    default:return TOK_EOF;
    }
}
static TokenKind swap(TokenKind op) {
    switch (op) {
    case TOK_LT:return TOK_GT; case TOK_LE:return TOK_GE;
    case TOK_GT:return TOK_LT; case TOK_GE:return TOK_LE;
    default:return op;
    }
}
APART static bool implies(Form a,Form b,TokenKind want,Fact fact) {
    Form q=combine(a,b,true), f=combine(fact.a,fact.b,true);
    if (!q.valid || !f.valid || q.x!=f.x || q.y!=f.y) return false;
    Num delta;
    if (!sub(q.c,f.c,&delta)) return false;
    switch (fact.op) {
    case TOK_EQEQ: return (want==TOK_EQEQ && delta==0) || (want==TOK_NEQ && delta!=0) ||
                           (want==TOK_LT && delta<0) || (want==TOK_LE && delta<=0);
    case TOK_NEQ: return want==TOK_NEQ && delta==0;
    case TOK_LT: return ((want==TOK_LT || want==TOK_NEQ) && delta<=0) || (want==TOK_LE && delta<=1);
    case TOK_LE: return ((want==TOK_LT || want==TOK_NEQ) && delta<0) || (want==TOK_LE && delta<=0);
    default: return false;
    }
}
APART static bool proves(Env *env,Value a,TokenKind op,Value b) {
    if (!a.known || !b.known) return false;
    if (op==TOK_GT || op==TOK_GE) return proves(env,b,swap(op),a);
    if (op==TOK_LT && a.hi<b.lo) return true;
    if (op==TOK_LE && a.hi<=b.lo) return true;
    if (op==TOK_EQEQ && single(a) && single(b) && a.lo==b.lo) return true;
    if (op==TOK_NEQ && (a.lo>b.hi || b.lo>a.hi || (single(b)&&!b.lo&&nonzero(a)) || (single(a)&&!a.lo&&nonzero(b)))) return true;
    Form x=form(a),y=form(b);
    if (implies(x,y,op,(Fact){literal(0).form,literal(0).form,TOK_EQEQ})) return true;
    for (int i=0;i<env->count;i++) {
        Fact f=env->facts[i];
        if (implies(x,y,op,f)) return true;
        if (op==TOK_NEQ || op==TOK_EQEQ || f.op==TOK_EQEQ)
            if (implies(y,x,swap(op),f)) return true;
    }
    return false;
}
APART static void tighten(Env *env,int n,Value a,TokenKind op,Value b) {
    if (!a.form.valid) return;
    for (int i=0;i<n;i++) {
        Value *v=&env->v[i];
        if (!same(v->form,a.form)) continue;
        if (op==TOK_NEQ && single(b) && !b.lo) v->nz=true;
        if (op==TOK_EQEQ || op==TOK_LE || op==TOK_LT) v->hi=least(v->hi,b.hi-(op==TOK_LT && b.hi>NUM_MIN));
        if (op==TOK_EQEQ || op==TOK_GE || op==TOK_GT) v->lo=most(v->lo,b.lo+(op==TOK_GT && b.lo<NUM_MAX));
    }
}
APART static void note(Env *env,Value a,TokenKind op,Value b) {
    if (form(a).valid && form(b).valid && env->count<MAX_FACTS)
        env->facts[env->count++]=(Fact){form(a),form(b),op};
}
APART static bool assume(Context *c,Env *env,Value a,TokenKind op,Value b) {
    if (!a.known || !b.known) return true;
    if (proves(env,a,negate(op),b)) return false;
    tighten(env,c->f->local_count,a,op,b); tighten(env,c->f->local_count,b,swap(op),a);
    if (op==TOK_GT || op==TOK_GE) { Value t=a;a=b;b=t; op=swap(op); }
    note(env,a,op,b);
    return true;
}
/* `done`: this is after the operation, whose check would have ended the program if the result did not fit. */
APART static Value arithmetic(TokenKind op,Value a,Value b,const char *t,bool done) {
    if (size_bits==32 && (eq(t,"usize") || eq(t,"isize"))) done=false;  /* the check is one of 64 bits there */
    Value limit=domain(t), r={.known=true};
    if (!a.known || !b.known || !limit.known) return (Value){0};
    Num vals[4];
    switch (op) {
    case TOK_PLUS: case TOK_MINUS:
        r.form=combine(form(a),form(b),op==TOK_MINUS);
        if (r.form.valid && !r.form.x && !r.form.y) r.lo=r.hi=r.form.c;
        else if (op==TOK_PLUS) {
            if (!add(a.lo,b.lo,&r.lo) || !add(a.hi,b.hi,&r.hi)) return (Value){0};
        } else if (!sub(a.lo,b.hi,&r.lo) || !sub(a.hi,b.lo,&r.hi)) return (Value){0};
        if (done) { r.lo=most(r.lo,limit.lo); r.hi=least(r.hi,limit.hi); if (r.lo>r.hi) return (Value){0}; }
        break;
    case TOK_STAR:
        if (!mul(a.lo,b.lo,&vals[0]) || !mul(a.lo,b.hi,&vals[1]) ||
            !mul(a.hi,b.lo,&vals[2]) || !mul(a.hi,b.hi,&vals[3])) return (Value){0};
        r.lo=r.hi=vals[0];
        for (int i=1;i<4;i++) { r.lo=least(r.lo,vals[i]); r.hi=most(r.hi,vals[i]); }
        break;
    case TOK_SLASH: case TOK_PERCENT:
        if (!nonzero(b) || (a.lo<=limit.lo && limit.lo<0 && b.lo<=-1 && b.hi>=-1)) return (Value){0};
        if (single(a) && single(b)) {
            if (a.lo==INT64_MIN && b.lo==-1) return (Value){0};
            r.lo=r.hi=op==TOK_SLASH?a.lo/b.lo:a.lo%b.lo; break;
        }
        if (op==TOK_SLASH && b.lo>0) {
            Num q1=a.lo/b.lo, q2=a.lo/b.hi, q3=a.hi/b.lo, q4=a.hi/b.hi;
            r.lo=least(least(q1,q2),least(q3,q4));
            r.hi=most(most(q1,q2),most(q3,q4));
            break;
        }
        if (op==TOK_PERCENT && b.lo>0 && a.lo>=0) {
            r.lo=0; r.hi=least(a.hi, b.hi-1); break;
        }
        return limit;
    default:return (Value){0};
    }
    if (r.lo<limit.lo || r.hi>limit.hi) return (Value){0};
    return r;
}
/* `x & K` has no bit that K does not have, and a number that is not below zero only gets smaller when it is shifted down. `done`: the
 * check of the count is behind us, as in `arithmetic`. */
APART static Value bitwise(TokenKind op,Value a,Value b,const char *t,bool done) {
    int w=bits(t);
    if (!w || !a.known || !b.known) return (Value){0};
    Value r={0};
    if (op==TOK_AMP) {
        if (a.lo<0 && b.lo<0) return r;
        r=range(0,a.lo<0?b.hi:b.lo<0?a.hi:least(a.hi,b.hi));
    } else if (op==TOK_SHR && a.lo>=0 && b.lo>=0 && b.hi<w) {
        if (b.lo<=b.hi) r=range(a.lo>>(int)b.hi,a.hi>>(int)b.lo);
    } else if (op==TOK_SHR && a.lo>=0 && done) r=range(0,a.hi);
    return fits(r,t)?r:(Value){0};
}
/* The value of `a as T`, where T can say it: then it stays what it is. */
APART static Value cast(Value a,const char *from,const char *to) {
    return a.known && bits(from) && bits(to) && fits(a,from) && fits(a,to)?a:(Value){0};
}
static Value get(Env *env,int id) { return id<0?(Value){0}:env->v[id]; }
APART static Value number(Context *c,Env *env,int id) { return id<0 || c->sized[id]?(Value){0}:env->v[id]; }
static Value length(Context *c,Env *env,int id) { return id<0 || !c->sized[id]?(Value){0}:env->v[id]; }
static unsigned verify_name_hash(const char *s) { unsigned h=2166136261u; while (*s) h=(h^(unsigned char)*s++)*16777619u; return h^(h>>15); }
/* Methods of a list or a text that leave its length alone: they take `&self`, or change nothing but the elements. */
static bool looks_only(const char *n) {
    static const char *const those[]={"len","is_empty","get","first","last","iter","contains","clone","to_vec","as_slice","as_str","as_bytes","starts_with",
        "ends_with","chars","bytes","join","to_string","to_owned","binary_search","swap","reverse","sort","sort_unstable","fill",NULL};
    for (int i=0;n && those[i];i++) if (eq(n,those[i])) return true;
    return false;
}
/* Whether a method of this name may be the program's own, on a list: then nothing is known of what it does. */
APART static bool own_method(Context *c,const char *n) {
    for (int i=clack_named(&c->s->methods,n);i>=0;i=c->s->methods.next[i]) {
        const char *of=c->s->method[i].impl?c->s->method[i].impl->target_type:NULL;
        size_t len=of?strcspn(of,"<"):0; char base[256];
        if (!len || len>=sizeof(base)) return true;
        memcpy(base,of,len); base[len]=0;
        if (eq(base,"Vec") || eq(base,"String") || eq(base,"str") || clack_named(&c->s->types,base)<0) return true;
    }
    return false;
}
static bool asks_length(Context *c,Expr *e) {
    return e && e->kind==EXPR_METHOD_CALL && !e->arg_count && (eq(name(e),"len") || eq(name(e),"is_empty")) && !own_method(c,name(e));
}
/* The one place with this name, or -1: never guess across shadowing. */
static int named(Eval *ev,const char *n) {
    Context *c=ev->c; int found=-1;
    for (int i=c->name_at[verify_name_hash(n)&c->name_mask]-1;i>=0;i=c->name_next[i]-1) if (eq(n,c->f->locals[i].name) && !ev->env->v[i].dropped) {
        if (found>=0) return -2;
        found=i;
    }
    return found;
}
static Value length_of(Eval *ev,Expr *e) {
    Context *c=ev->c;
    while (e && e->kind==EXPR_BLOCK && !e->stmt_count) e=e->tail_expr;
    if (!e || e->kind!=EXPR_IDENT || e->path_len>=2 || e->names_item || !name(e) || ev->post) return (Value){0};
    if (!ev->pre && !ev->callee) return length(c,ev->env,named(ev,name(e)));
    Item *fn=ev->callee?ev->callee:c->f->ast_item;
    for (int i=0;i<fn->param_count;i++) if (eq(fn->params[i].name,name(e))) return length(c,ev->env,ev->callee?ev->args[i].src1:i);
    return (Value){0};
}
static Value resolve(Eval *ev,char *n) {
    if (!n) return (Value){0};
    MirFunc *f=ev->c->f;
    if (ev->pre || ev->post || ev->callee) {
        /* Contracts are declared outside the body. MIR parameter places are
         * allocated in signature order, before any body-local bindings. */
        Item *fn=ev->callee?ev->callee:f->ast_item;
        bool result=ev->post && eq(n,"result");
        for (int i=0;i<fn->param_count;i++) if (eq(fn->params[i].name,n)) {
            if (result) return (Value){0}; /* ambiguous */
            Value v=number(ev->c,ev->env,ev->callee?ev->args[i].src1:i);
            TypeExpr *t=fn->params[i].type;
            return fits(v,t?t->name:NULL)?v:(Value){0};
        }
        if (result) {
            Value v=number(ev->c,ev->env,ev->result);
            return fits(v,fn->ret_type?fn->ret_type->name:NULL)?v:(Value){0};
        }
    } else {
        int found=named(ev,n);
        if (found!=-1) return number(ev->c,ev->env,found);
    }
    if (ev->c->s->module_count==1) for (int i=0;i<ev->c->s->const_count;i++) {
        Item *c=ev->c->s->all_consts[i];
        if (c->kind==ITEM_CONST && eq(c->name,n) && c->init_expr && c->init_expr->kind==EXPR_INT && c->init_expr->int_val>=0) {  /* below zero it is 2^63 or more */
            Value v=literal(c->init_expr->int_val);
            return fits(v,c->value_type?c->value_type->name:NULL)?v:(Value){0};
        }
    }
    return (Value){0};
}
static Value resolve_const(Eval *ev,const char *n) {
    if (!n || ev->c->s->module_count!=1) return (Value){0};
    for (int i=0;i<ev->c->s->const_count;i++) {
        Item *c=ev->c->s->all_consts[i];
        if (c->kind==ITEM_CONST && eq(c->name,n) && c->init_expr && c->init_expr->kind==EXPR_INT && c->init_expr->int_val>=0) {  /* below zero it is 2^63 or more */
            Value v=literal(c->init_expr->int_val);
            return fits(v,c->value_type?c->value_type->name:NULL)?v:(Value){0};
        }
    }
    return (Value){0};
}
static bool pure_cond(Expr *e) {
    if (!e) return true;
    switch (e->kind) {
    case EXPR_INT: case EXPR_BOOL: case EXPR_FLOAT: case EXPR_STR: case EXPR_CHAR:
    case EXPR_IDENT: case EXPR_PATH: return true;
    case EXPR_BLOCK: return e->stmt_count==0 && pure_cond(e->tail_expr);
    case EXPR_UNARY: return !e->is_mut_ref && pure_cond(operand(e));
    case EXPR_BINARY: return pure_cond(e->lhs) && pure_cond(e->rhs);
    case EXPR_FIELD: case EXPR_CAST: return pure_cond(e->lhs?e->lhs:e->callee);
    case EXPR_METHOD_CALL: return (eq(name(e),"len") || eq(name(e),"is_empty")) && e->arg_count==0 && pure_cond(e->callee?e->callee:e->lhs);
    default: return false;
    }
}
static int64_t array_size(const char *t) {
    if (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1;
    if (t && *t=='[' && strchr(t+1,'[')) return -1;
    const char *p=t && *t=='['?strrchr(t,';'):NULL;
    if (!p) return -1;
    char *end=NULL; int64_t n=strtoll(p+1,&end,10);
    return end && eq(end,"]")?n:-1;
}
static Value eval(Eval *ev,Expr *e) {
    if (!e) return (Value){0};
    switch (e->kind) {
    case EXPR_INT:
        if (e->resolved_type && *e->resolved_type=='u' && e->int_val<0) break;
        return fits(literal(e->int_val),e->resolved_type)?literal(e->int_val):(Value){0};
    case EXPR_BOOL:return literal(e->bool_val);
    case EXPR_IDENT:return e->path_len<2 && !e->names_item?resolve(ev,name(e)):resolve_const(ev,name(e));
    case EXPR_BLOCK: if (!e->stmt_count) return eval(ev,e->tail_expr); break;
    case EXPR_METHOD_CALL: if (eq(name(e),"len") && !e->arg_count) {
        Expr *r=e->callee?e->callee:e->lhs;
        int64_t n=array_size(r?r->resolved_type:NULL);
        if (n>=0) return literal(n);
        if (asks_length(ev->c,e)) return length_of(ev,r);
    } break;
    case EXPR_CAST: {
        Expr *of=e->callee?e->callee:operand(e);
        return of && e->resolved_type?cast(eval(ev,of),of->resolved_type,e->resolved_type):(Value){0};
    }
    case EXPR_UNARY: {
        Value a=eval(ev,operand(e));
        if (e->op==TOK_MINUS) return arithmetic(TOK_MINUS,literal(0),a,e->resolved_type,false);
        if (e->op==TOK_BANG && single(a) && eq(e->resolved_type,"bool")) return literal(!a.lo);
        break;
    }
    case EXPR_BINARY: {
        Value a=eval(ev,e->lhs), b=eval(ev,e->rhs);
        if (e->op==TOK_ANDAND || e->op==TOK_OROR) {
            if (single(a) && (a.lo!=0)==(e->op==TOK_OROR)) return a;
            if (single(a) && single(b)) return b;
        } else if (negate(e->op)!=TOK_EOF) {
            if (proves(ev->env,a,e->op,b)) return literal(1);
            if (proves(ev->env,a,negate(e->op),b)) return literal(0);
        } else if (e->op==TOK_AMP || e->op==TOK_SHR) return bitwise(e->op,a,b,e->resolved_type,ev->done);
        else return arithmetic(e->op,a,b,e->resolved_type,ev->done);
        break;
    }
    default: break;
    }
    return (Value){0};
}
static bool refine(Eval *ev,Expr *e,bool truth) {
    if (!e) return true;
    if (e->kind==EXPR_BLOCK && !e->stmt_count) return refine(ev,e->tail_expr,truth);
    if (e->kind==EXPR_UNARY && e->op==TOK_BANG) return refine(ev,operand(e),!truth);
    if (e->kind==EXPR_BINARY) {
        if ((truth && e->op==TOK_ANDAND) || (!truth && e->op==TOK_OROR))
            return refine(ev,e->lhs,truth) && refine(ev,e->rhs,truth);
        if (negate(e->op)!=TOK_EOF)
            return assume(ev->c,ev->env,eval(ev,e->lhs),truth?e->op:negate(e->op),eval(ev,e->rhs));
    }
    if (e->kind==EXPR_METHOD_CALL && eq(name(e),"is_empty") && asks_length(ev->c,e))
        return assume(ev->c,ev->env,length_of(ev,e->callee?e->callee:e->lhs),truth?TOK_EQEQ:TOK_GT,literal(0));
    if (e->kind==EXPR_IDENT && eq(e->resolved_type,"bool"))
        return assume(ev->c,ev->env,resolve(ev,name(e)),TOK_EQEQ,literal(truth));
    return true;
}
static const char *operator_name(TokenKind op) {
    switch (op) {
    case TOK_PLUSEQ:return "+="; case TOK_MINUSEQ:return "-="; case TOK_STAREQ:return "*=";
    case TOK_SLASHEQ:return "/="; case TOK_PERCENTEQ:return "%=";
    case TOK_AMPEQ:return "&="; case TOK_PIPEEQ:return "|="; case TOK_CARETEQ:return "^="; case TOK_SHLEQ:return "<<="; case TOK_SHREQ:return ">>=";
    case TOK_PLUS:return "+"; case TOK_MINUS:return "-"; case TOK_STAR:return "*";
    case TOK_SLASH:return "/"; case TOK_PERCENT:return "%"; case TOK_BANG:return "!";
    case TOK_EQEQ:return "=="; case TOK_NEQ:return "!="; case TOK_LT:return "<";
    case TOK_LE:return "<="; case TOK_GE:return ">="; case TOK_GT:return ">";
    case TOK_ANDAND:return "&&"; case TOK_OROR:return "||";
    case TOK_SHL:return "<<"; case TOK_SHR:return ">>";
    default:return "?";
    }
}
SELDOM static void describe(StrBuf *s,Expr *e) {
    if (!e) { sb_push_str(s,"<MIR>"); return; }
    switch (e->kind) {
    case EXPR_INT: sb_printf(s,"%" PRId64,e->int_val); break;
    case EXPR_BOOL: sb_push_str(s,e->bool_val?"true":"false"); break;
    case EXPR_BLOCK: describe(s,e->tail_expr); break;
    case EXPR_BINARY: case EXPR_ASSIGN:
        sb_push_char(s,'('); describe(s,e->lhs); sb_printf(s," %s ",operator_name(e->op)); describe(s,e->rhs); sb_push_char(s,')'); break;
    case EXPR_INDEX: describe(s,e->lhs); sb_push_char(s,'['); describe(s,e->rhs); sb_push_char(s,']'); break;
    case EXPR_UNARY: sb_push_str(s,operator_name(e->op)); describe(s,operand(e)); break;
    case EXPR_FIELD: describe(s,e->lhs); sb_push_char(s,'.'); sb_push_str(s,name(e)?name(e):"?"); break;
    default: sb_push_str(s,name(e)?name(e):"<expression>"); break;
    }
}
APART static void query(Context *c,Check *test,MirInst *in,char *kind,Expr *expr,bool ok,bool runtime) {
    VerifyReport *r=c->report;
    ObligStatus status=ok?OBLIG_PROVED:runtime?OBLIG_RUNTIME_CHECKED:OBLIG_UNPROVED;
    int offset=test->queries++;
    if (offset>=test->count) {
        if (!offset) test->first=r->count;
        test->count++;
        if (r->cap==r->count) {
            r->cap=r->cap?2*r->cap:32;
            ProofObligation *lst=arena_alloc(c->arena,sizeof(*lst)*r->cap);
            if (r->count) memcpy(lst,r->obligations,sizeof(*lst)*r->count);
            r->obligations=lst;
        }
        StrBuf s; sb_init(&s); describe(&s,expr);
        r->obligations[r->count++]=(ProofObligation){.func_name=c->f->name,.kind=kind,.span=in->span,
            .expr_text=arena_strdup(c->arena,s.data?s.data:"?"),.status=status};
        sb_free(&s);
    } else {
        ProofObligation *o=&r->obligations[test->first+offset];
        if (status>o->status) o->status=status;
    }
    test->safe &= ok;
}
APART static Value fresh(Context *c,int id) {
    Value v=place_domain(c,id);
    if (v.known) v.form=(Form){.valid=true,.x=++c->next_symbol};
    return v;
}
static bool valid_result(Value v) { return single(v) && v.lo==1; }
static void calls(Context *c,Env *env,Check *test,MirInst *in,int position) {
    Expr *site=in->expr_ref,*target=site?site->callee?site->callee:site->lhs:NULL;
    if (site && site->kind==EXPR_CALL && target && target->path_len>1 && eq(target->path_segs[0],"std")) return; /* never a user function */
    bool ambiguous=false,asks=false;
    Item *callee=NULL;
    for (int i=clack_named(&c->s->fns,in->str_val);i>=0;i=c->s->fns.next[i]) { ambiguous|=callee!=NULL; callee=c->s->all_fns[i]; }
    for (int i=clack_named(&c->s->externs,in->str_val);i>=0;i=c->s->externs.next[i]) { ambiguous|=callee!=NULL; callee=c->s->all_extern_fns[i]; }
    if (ambiguous) {  /* several have this name: nothing to prove if none asks for anything, else the one of the receiver's type */
        for (int i=clack_named(&c->s->fns,in->str_val);i>=0;i=c->s->fns.next[i]) asks|=c->s->all_fns[i]->requires_count>0;
        for (int i=clack_named(&c->s->externs,in->str_val);i>=0;i=c->s->externs.next[i]) asks|=c->s->all_extern_fns[i]->requires_count>0;
        if (!asks) { callee=NULL; ambiguous=false; }
        int on=site && site->kind==EXPR_METHOD_CALL && in->int_val>0 && in->int_val<=position?in[-in->int_val].src1:-1;
        const char *type=asks && on>=0?c->f->locals[on].type_name:NULL;
        while (type && *type=='&') type+=!strncmp(type,"&mut ",5)?5:1;
        size_t len=type?strcspn(type,"<"):0;
        for (int i=len?clack_named(&c->s->methods,in->str_val):-1;i>=0;i=c->s->methods.next[i]) {
            const char *of=c->s->method[i].impl->target_type;
            if (of && strcspn(of,"<")==len && !strncmp(of,type,len)) { callee=c->s->method[i].fn; ambiguous=false; }
        }
    }
    if (ambiguous) query(c,test,in,"requires",in->expr_ref,false,false);
    else if (callee) {
        bool mapped=in->int_val==callee->param_count && in->int_val<=position && in->int_val>=0;
        Eval ev={.c=c,.env=env,.callee=callee,.args=mapped?in-in->int_val:NULL,.result=-1};
        for (int i=0;i<callee->requires_count;i++) {
            Expr *e=callee->requires_clauses[i];
            query(c,test,in,"requires",e,mapped && valid_result(eval(&ev,e)),false);
        }
    }
    /* The abstract domain has no heap or alias model. A potentially mutating
     * call must not preserve numeric facts about address-taken variables. */
    for (int i=0;i<c->lent_count;i++) env->v[c->lent[i]]=fresh(c,c->lent[i]);
}
/* ---- the length of a list ----
 * It is a symbol of its own until something may change it, and then another one: what was known of the old one stays true, and says nothing
 * of the new one. Every instruction that names a list does so, but for the few listed here that are known not to. */
APART static void forget(Context *c,Env *env,int id) { if (id>=0 && c->sized[id]) env->v[id]=fresh(c,id); }
APART static void forget_lent(Context *c,Env *env,int but) {
    for (int i=0;i<c->lent_count;i++) if (c->lent[i]!=but) env->v[c->lent[i]]=fresh(c,c->lent[i]);
}
/* The call whose argument the instruction at `pos` is. */
APART static MirInst *call_of(const MirBlock *b,int pos) {
    for (int i=pos+1;i<b->inst_count;i++) {
        MirInst *in=&b->insts[i];
        if (in->op==MIR_CALL || in->op==MIR_FFI_CALL) return in->int_val>0 && i-in->int_val<=pos?in:NULL;
        if (!eq(in->str_val,"arg")) return NULL;
    }
    return NULL;
}
/* A method of the library on a list, which is its first argument, that leaves the length alone. */
static bool keeps_length(Context *c,const MirInst *call) {
    Expr *e=call?call->expr_ref:NULL;
    return call && call->op==MIR_CALL && e && e->kind==EXPR_METHOD_CALL && eq(call->str_val,name(e)) && looks_only(call->str_val) && !own_method(c,call->str_val);
}
/* `v[i] = x` and `v[i][j] = x`, and the variable they start from: an element gets another value, and nothing else does. */
APART static Expr *element_store(Expr *e) {
    Expr *to=e && e->kind==EXPR_ASSIGN?e->lhs:NULL;
    if (!to || to->kind!=EXPR_INDEX) return NULL;
    while (to && to->kind==EXPR_INDEX) { if (!to->rhs || to->rhs->kind==EXPR_RANGE) return NULL; to=to->lhs; }
    return to && to->kind==EXPR_IDENT && to->path_len<2 && !to->names_item?to:NULL;
}
static void touch(Context *c,Env *env,const MirBlock *b,int pos) {
    const MirInst *in=&b->insts[pos];
    int x=in->src1,y=in->src2;
    if (in->bin_op==TOK_MUT && !(in->op==MIR_NOP && eq(in->str_val,"store"))) forget(c,env,x);
    switch (in->op) {
    case MIR_CONST_INT: case MIR_CONST_FLOAT: case MIR_CONST_BOOL: case MIR_CONST_STR: case MIR_ASSIGN:
    case MIR_BINOP: case MIR_UNOP: case MIR_INDEX: case MIR_BORROW_SHARED:
    case MIR_REQUIRE: case MIR_ENSURE: case MIR_PROVE: case MIR_INVARIANT: return;
    case MIR_MOVE: if (eq(in->str_val,"arg") && call_of(b,pos)) return; break;  /* the call says what becomes of it */
    case MIR_CALL: case MIR_FFI_CALL:
        for (int i=pos-1;i>=0 && i>=pos-in->int_val;i--) if (i>pos-in->int_val || !keeps_length(c,in)) forget(c,env,b->insts[i].src1);
        return;  /* what is lent is forgotten where the call itself is looked at */
    case MIR_NOP:
        if (eq(in->str_val,"has_next") && y>=0) return;  /* of a range: two numbers */
        if (!in->str_val || eq(in->str_val,"range_elem") || eq(in->str_val,"loop_head") || eq(in->str_val,"ended") || eq(in->str_val,"past")) break;
        if (eq(in->str_val,"arg")) { if (call_of(b,pos)) return; break; }
        if (eq(in->str_val,"store")) { bool element=element_store(in->expr_ref)!=NULL; forget_lent(c,env,element?x:-1); if (element) return; break; }
        forget_lent(c,env,-1); break;
    default: break;
    }
    forget(c,env,x); forget(c,env,y);
}
/* ---- `v[i] = x` ----
 * The index is looked at before x is worked out, and compared with the length that v has after that. Where x may change a list, what is known
 * of the length before says nothing: `v[2] = { v.clear(); 7 }`. So only what surely changes none keeps the proof. */
/* A number, a text, or a list of those: to copy, compare or drop one runs nothing of the program's own. */
static bool plain_type(const char *t) {
    while (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1;
    while (t && !strncmp(t,"Vec<",4)) t+=4;
    if (!t) return false;
    static const char *const those[]={"i8","i16","i32","i64","i128","isize","u8","u16","u32","u64","u128","usize","f32","f64","bool","char","String","str","()",NULL};
    size_t n=strcspn(t,">");
    for (int i=0;those[i];i++) if (strlen(those[i])==n && !strncmp(t,those[i],n)) return true;
    return false;
}
static bool plain(const Expr *e) {
    if (!e) return false;
    if (e->kind==EXPR_INT || e->kind==EXPR_FLOAT || plain_type(e->resolved_type)) return true;
    const TypeExpr *t=eq(e->resolved_type,"_")?e->full?e->full:e->known:NULL;  /* `let x = v[i];`: found out after the type checker */
    while (t && t->kind==TY_REF) t=t->inner;
    return t && t->kind==TY_NAMED && !t->arg_count && plain_type(t->name);
}
static bool changes_no_list(Context *c,Expr *e);
/* A place that is read where it is: nothing is moved out of a temporary value, which would be dropped. */
static bool reads_place(Context *c,Expr *e) {
    if (!e || e->awaited || e->stop_scope) return false;
    if (e->kind==EXPR_IDENT) return true;
    if (e->kind==EXPR_FIELD) return reads_place(c,e->lhs?e->lhs:e->callee);
    if (e->kind==EXPR_UNARY && e->op==TOK_STAR) return operand(e) && operand(e)->resolved_type && *operand(e)->resolved_type=='&' && reads_place(c,operand(e));
    if (e->kind!=EXPR_INDEX || !e->lhs) return false;
    const char *t=e->lhs->resolved_type;
    while (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1;
    return t && (*t=='[' || list_type(t)) && reads_place(c,e->lhs) && changes_no_list(c,e->rhs);
}
static bool changes_no_list(Context *c,Expr *e) {
    if (!e) return true;
    if (e->awaited || e->stop_scope) return false;
    const char *t=e->resolved_type;
    switch (e->kind) {
    case EXPR_INT: case EXPR_FLOAT: case EXPR_BOOL: case EXPR_CHAR: case EXPR_STR: case EXPR_PATH: return true;
    case EXPR_IDENT: return t && strncmp(t,"&mut ",5);  /* one that is handed on may be written through */
    case EXPR_FIELD: case EXPR_INDEX: return t && strncmp(t,"&mut ",5) && reads_place(c,e);
    case EXPR_CAST: return changes_no_list(c,e->callee?e->callee:operand(e));
    case EXPR_UNARY:
        if (e->op==TOK_STAR) return reads_place(c,e);
        if (e->op==TOK_AMP) return !e->is_mut_ref && changes_no_list(c,operand(e));
        return plain(operand(e)) && changes_no_list(c,operand(e));
    case EXPR_BINARY: return plain(e->lhs) && plain(e->rhs) && changes_no_list(c,e->lhs) && changes_no_list(c,e->rhs);
    case EXPR_RANGE: return changes_no_list(c,e->lhs) && changes_no_list(c,e->rhs);
    case EXPR_IF: return changes_no_list(c,e->cond) && changes_no_list(c,e->then_branch) && changes_no_list(c,e->else_branch);
    case EXPR_BLOCK:
        for (int i=0;i<e->stmt_count;i++) {
            Stmt *s=e->stmts[i]; Expr *x=s->kind==STMT_LET?s->let_init:s->kind==STMT_EXPR?s->expr:NULL;
            if (!plain(x) || !changes_no_list(c,x)) return false;
        }
        return changes_no_list(c,e->tail_expr);
    case EXPR_MATCH: {
        Expr *on=e->cond?e->cond:e->lhs;
        if (!plain(on) || !changes_no_list(c,e->cond) || !changes_no_list(c,e->lhs) || e->rhs) return false;
        for (int i=0;i<e->arm_count;i++) if (!changes_no_list(c,e->arms[i].guard) || !changes_no_list(c,e->arms[i].body)) return false;
        return true;
    }
    case EXPR_TUPLE: case EXPR_ARRAY_LIT: case EXPR_ARRAY_REPEAT: case EXPR_STRUCT_LIT:
        if (e->tail_expr || (e->kind==EXPR_STRUCT_LIT && (e->lhs || e->rhs))) return false;
        for (int i=0;i<e->arg_count;i++) if (!changes_no_list(c,e->args[i])) return false;
        for (int i=0;i<e->field_count;i++) if (!e->fields[i].value || !changes_no_list(c,e->fields[i].value)) return false;
        return changes_no_list(c,e->lhs) && changes_no_list(c,e->rhs);
    case EXPR_METHOD_CALL: {
        Expr *on=e->callee?e->callee:e->lhs; const char *n=name(e);
        if (!on || !n || own_method(c,n)) return false;
        if (asks_length(c,e) && list_type(on->resolved_type)) return reads_place(c,on);
        const char *of=on->resolved_type;
        while (of && *of=='&') of+=!strncmp(of,"&mut ",5)?5:1;
        bool list=list_type(of);
        static const char *const reads[]={"clone","contains","to_string","to_vec","to_owned","starts_with","ends_with",NULL};
        bool ok=!list; for (int i=0;reads[i];i++) ok|=eq(n,reads[i]);
        if (!ok || !plain_type(of) || !(list?reads_place(c,on):changes_no_list(c,on))) return false;
        if (clack_named(&c->s->methods,n)>=0 && !bits(of) && !eq(of,"f64") && !eq(of,"f32") && !list) return false;
        for (int i=0;i<e->arg_count;i++) if (!plain(e->args[i]) || !changes_no_list(c,e->args[i])) return false;
        return true;
    }
    case EXPR_MACRO_CALL:
        if (!eq(name(e),"vec") && !eq(name(e),"vec!")) return false;
        for (int i=0;i<e->arg_count;i++) if (!changes_no_list(c,e->args[i])) return false;
        return true;
    default: return false;  /* any other call, an assignment, a loop, a closure, `unsafe` */
    }
}
static int by_address(const void *a,const void *b) { uintptr_t x=(uintptr_t)*(const Expr *const *)a,y=(uintptr_t)*(const Expr *const *)b; return (x>y)-(x<y); }
static void find_late(Context *c) {
    const Expr *last=NULL;
    for (int i=0;i<c->f->block_count;i++) for (int j=0;j<c->f->blocks[i].inst_count;j++) {
        Expr *e=c->f->blocks[i].insts[j].expr_ref;
        if (!e || e==last || e->kind!=EXPR_ASSIGN) continue;
        last=e;
        Expr *to=e->lhs; while (to && to->kind!=EXPR_INDEX && to->kind!=EXPR_IDENT) to=to->callee?to->callee:operand(to);
        if (!to || to->kind!=EXPR_INDEX || changes_no_list(c,e->rhs)) continue;
        /* All that the place is a part of: `v[0].x[1]` needs v to have a first one, too. */
        for (to=e->lhs;to;to=to->kind==EXPR_INDEX?to->lhs:to->callee?to->callee:operand(to)) if (to->kind==EXPR_INDEX) {
            if (c->late_count==c->late_cap) {
                int cap=c->late_cap?2*c->late_cap:16;
                const Expr **more=arena_alloc(c->arena,sizeof(*more)*(size_t)cap);
                if (c->late_count) memcpy(more,c->late,sizeof(*more)*(size_t)c->late_count);
                c->late=more; c->late_cap=cap;
            }
            c->late[c->late_count++]=to;
        }
    }
    if (c->late_count>1) qsort(c->late,(size_t)c->late_count,sizeof(*c->late),by_address);
}
static bool is_late(const Context *c,const Expr *e) { return c->late_count && bsearch(&e,c->late,(size_t)c->late_count,sizeof(*c->late),by_address); }
static void execute(Context *c,Env *env,int b,int pos) {
    MirInst *in=&c->f->blocks[b].insts[pos];
    Check *test=&c->checks[b][pos];
    if (!test->visited) test->safe=test->u32_div=true;
    test->visited=true; test->queries=0;
    int x=in->src1,y=in->src2,z=in->dst;
    const char *t=z>=0?c->f->locals[z].type_name:NULL;
    Value a=number(c,env,x),v=number(c,env,y),len=length(c,env,x),r={0};
    bool below=false;  /* the result is less than the second operand */
    Eval ev={.c=c,.env=env,.result=x,.pre=in->op==MIR_REQUIRE,.post=in->op==MIR_ENSURE};
    Expr *expr=in->expr_ref;
    TokenKind op=in->bin_op;
    bool call=in->op==MIR_CALL || in->op==MIR_FFI_CALL;
    if (!call) touch(c,env,&c->f->blocks[b],pos);
    switch (in->op) {
    case MIR_CONST_BOOL: case MIR_CONST_INT:
        if (in->op==MIR_CONST_BOOL || (t && *t!='u') || in->int_val>=0 ||
            (bits(t)>0 && bits(t)<64)) r=literal(in->int_val);
        break;
    case MIR_ASSIGN: case MIR_MOVE: r=z>=0 && c->sized[z]?len:a; break;
    case MIR_BORROW_SHARED:  /* `&v`: v stays as it is for as long as that is used */
        if (z>=0 && c->sized[z] && expr && expr->kind==EXPR_UNARY && operand(expr) && operand(expr)->kind==EXPR_IDENT && !in->part) r=len;
        break;
    case MIR_REQUIRE:
        /* Function preconditions are premises, not successful proof queries.
         * Callers must establish them; an inconsistent premise gives no proof. */
        refine(&ev,expr,true); break;
    case MIR_ENSURE: case MIR_PROVE: case MIR_INVARIANT:
        query(c,test,in,in->op==MIR_ENSURE?"ensures":in->op==MIR_PROVE?"prove":"invariant",expr,
              valid_result(eval(&ev,expr)),false);
        break;
    case MIR_UNOP:
        if (op==TOK_MINUS && !eq(t,"f32") && !eq(t,"f64")) {
            r=arithmetic(TOK_MINUS,literal(0),a,t,false);
            query(c,test,in,"overflow",expr,r.known,true);
        } else if (op==TOK_BANG && eq(t,"bool") && single(a)) r=literal(!a.lo);
        else if (expr && expr->kind==EXPR_CAST && x>=0) r=cast(a,c->f->locals[x].type_name,t);
        break;
    case MIR_BINOP:
        test->u32_div &= (op==TOK_SLASH || op==TOK_PERCENT) && eq(t,"i64") &&
                         a.known && a.lo>=0 && a.hi<=UINT32_MAX &&
                         v.known && v.lo>0 && v.hi<=UINT32_MAX;
        if (negate(op)!=TOK_EOF) {
            if (proves(env,a,op,v)) r=literal(1);
            else if (proves(env,a,negate(op),v)) r=literal(0);
            break;
        }
        if (eq(t,"f32") || eq(t,"f64")) break;
        if (op==TOK_SHL || op==TOK_SHR) {
            query(c,test,in,"shift",expr,v.known && v.lo>=0 && v.hi<bits(t),true);
            if (op==TOK_SHR) r=bitwise(op,a,v,t,true);
        } else if (op==TOK_PLUS || op==TOK_MINUS || op==TOK_STAR || op==TOK_SLASH || op==TOK_PERCENT) {
            if (op==TOK_SLASH || op==TOK_PERCENT)
                query(c,test,in,"div_zero",expr,proves(env,v,TOK_NEQ,literal(0)),true);
            r=arithmetic(op,a,v,t,false);
            query(c,test,in,"overflow",expr,r.known,true);
            if (!r.known && (op==TOK_PLUS || op==TOK_MINUS)) r=arithmetic(op,a,v,t,true);
            below=op==TOK_PERCENT && a.known && a.lo>=0 && v.known && v.lo>=0 && !single(v);
        } else if (op==TOK_AMP) r=bitwise(op,a,v,t,true);
        break;
    case MIR_INDEX: {
        int64_t size=x>=0?array_size(c->f->locals[x].type_name):-1;
        bool ok=size>=0 && v.known && v.lo>=0 && v.hi<size;
        if (len.known && y>=0 && bits(c->f->locals[y].type_name) && expr && expr->kind==EXPR_INDEX && expr->rhs && expr->rhs->kind!=EXPR_RANGE)
            ok=proves(env,literal(0),TOK_LE,v) && proves(env,v,TOK_LT,len);
        query(c,test,in,"bounds",expr,ok && !is_late(c,expr),true);
        break;
    }
    case MIR_CALL: case MIR_FFI_CALL:
        if (in->op==MIR_CALL && in->int_val==1 && pos && asks_length(c,expr) && eq(in->str_val,name(expr)) && in[-1].src1>=0 && c->sized[in[-1].src1]) {
            if (eq(in->str_val,"len")) r=length(c,env,in[-1].src1);  /* it asks for nothing, and changes nothing */
        } else calls(c,env,test,in,pos);
        touch(c,env,&c->f->blocks[b],pos);
        break;
    case MIR_DROP:
        if (x>=0 && eq(in->str_val,"scope_end")) {
            env->v[x]=(Value){.dropped=true};
        }
        break;
    case MIR_NOP:
        /* MIR emits NOP+EXPR_IDENT with x<0 only when lexical lookup found no local (i.e. a const). */
        if (expr && expr->kind==EXPR_IDENT && z>=0 && x<0) r=resolve_const(&ev,name(expr));
        break;
    case MIR_UNSAFE_MARK:
        for (int i=0;i<c->f->local_count;i++) env->v[i]=fresh(c,i);
        break;
    default: break;
    }
    if (z>=0) {
        Expr *of=element_store(expr);
        if (of) { int but=named(&ev,name(of)); forget_lent(c,env,but); }
        else if (expr && expr->kind==EXPR_ASSIGN && expr->lhs && expr->lhs->kind!=EXPR_IDENT) {
            for (int i=0;i<c->f->local_count;i++) if (c->f->locals[i].name[0]!='%') env->v[i]=fresh(c,i);
        }
        if (!fits(r,t)) {
            if (narrows(r,t)) query(c,test,in,"narrowing",expr,false,false);
            r=(Value){0};
        }
        if (!r.known) r=fresh(c,z);
        else if (!r.form.valid && !single(r)) r.form=(Form){.valid=true,.x=++c->next_symbol};
        env->v[z]=r;
        if (below && r.known) note(env,r,TOK_LT,v);  /* what is divided by is not 0 any more: that was checked */
        if (in->op==MIR_ASSIGN && c->sized[z] && x>=0 && c->sized[x] && !strncmp(c->f->locals[x].type_name,"&mut ",5)) forget(c,env,x);
    }
}
/* At a loop backedge widen only the places written on a cycle. Invariant
 * intervals may be retained if they are closed under every backedge; all
 * other endpoints widen to the underlying machine bounds. */
APART static Env *copy_env(Context *c,Env *env) {
    Env *r=malloc(c->bytes);
    if (!r) { c->incomplete=true; return NULL; }
    size_t values=sizeof(Env)+sizeof(Value)*(size_t)c->f->local_count;
    if (env) memcpy(r,env,values); else memset(r,0,values);
    r->facts=(Fact *)((char *)r+values);
    if (r->count) memcpy(r->facts,env->facts,sizeof(Fact)*(size_t)r->count);
    return r;
}
static bool widen(Context *c,Env *entry,Env *in) {
    bool changed=false;
    for (int i=0;i<c->f->local_count;i++) {
        if (!memcmp(&entry->v[i],&in->v[i],sizeof(Value))) continue;
        Value old=entry->v[i],v=in->v[i];
        if (v.dropped && !old.dropped) { changed=true; entry->v[i].dropped=true; }
        if (!old.known && !v.known) continue;
        if (old.known && v.known && same(form(old),form(v)) && old.lo<=v.lo && old.hi>=v.hi && (!old.nz || nonzero(v))) continue;
        Value r=place_domain(c,i);
        if (old.known && v.known && r.known) {
            if (v.lo>=old.lo) r.lo=old.lo;
            if (v.hi<=old.hi) r.hi=old.hi;
        }
        if (!old.known || !v.known) r=(Value){0};
        if (old.known!=r.known || old.lo!=r.lo || old.hi!=r.hi || old.nz!=r.nz || old.form.valid) {
            changed=true; entry->v[i]=r;
        }
    }
    return changed;
}
/* Summarize a two-block counting loop without widening its reductions to
 * INT64_MAX. Accept only straight-line, side-effect-free 64-bit arithmetic and
 * exactly one self-add per modified place. A call, aliasing store, branch,
 * second write or unknown bound sends the whole loop to normal widening. */
static bool wide(const char *t) { return eq(t,"i64") || ((eq(t,"u64") || eq(t,"usize") || eq(t,"isize")) && bits(t)==64 && domain(t).known); }
static bool counted_loop(Context *c,int id,Env *entry) {
    MirFunc *f=c->f;
    MirBlock *head=&f->blocks[id];
    if (head->term!=TERM_BRANCH || head->inst_count!=4 || head->target_true<0) return false;
    MirInst *load=&head->insts[1], *bound=load+1, *cmp=load+2;
    int counter=load->src1;
    if (load->op!=MIR_ASSIGN || counter<0 || !f->locals[counter].is_mut ||
        !wide(f->locals[counter].type_name) || cmp->op!=MIR_BINOP || cmp->bin_op!=TOK_LT ||
        cmp->src1!=load->dst || cmp->src2!=bound->dst || cmp->dst!=head->cond_local ||
        (bound->op!=MIR_CONST_INT && !(bound->op==MIR_NOP && bound->src1<0)) ||
        !bound->expr_ref || (bound->expr_ref->kind!=EXPR_INT && bound->expr_ref->kind!=EXPR_IDENT)) return false;
    MirBlock *body=&f->blocks[head->target_true];
    if (body->term!=TERM_GOTO || body->target_true!=id) return false;
    Eval ev={.c=c,.env=entry};
    Value limit=eval(&ev,bound->expr_ref), start=get(entry,counter);
    if (!single(limit) || limit.lo<=0 || limit.lo>2000000000 ||
        !single(start) || start.lo<0 || start.lo>=limit.lo) return false;

    /* Compute deltas with all loop-carried values except i unknown. Thus
     * even acc = acc + acc cannot use the first iteration's value as a
     * bound. The simulated i advances at the actual position of its store. */
    Env *iter=copy_env(c,NULL), *summary=copy_env(c,NULL);
    bool ok=false;
    if (!iter || !summary) goto done;
    iter->v[counter]=range(start.lo,limit.lo-1);
    for (int j=0;j<body->inst_count;j++) {
        MirInst *in=&body->insts[j];
        int z=in->dst;
        const char *t=z<0?NULL:f->locals[z].type_name;
        if (!wide(t)) goto done;
        Value a=number(c,iter,in->src1), b=number(c,iter,in->src2), r;
        if (in->op==MIR_CONST_INT) { r=literal(in->int_val); if (!fits(r,t)) goto done; }
        else if (in->op==MIR_ASSIGN) r=fits(a,t)?a:(Value){0};
        else if (in->op==MIR_UNOP && in->bin_op==TOK_MINUS) r=arithmetic(TOK_MINUS,literal(0),a,t,false);
        else if (in->op==MIR_BINOP) r=arithmetic(in->bin_op,a,b,t,false);
        else goto done;
        if (f->locals[z].name[0]=='%') { iter->v[z]=r; continue; }
        Value init=get(entry,z);
        if (!f->locals[z].is_mut || summary->v[z].known || !single(init) ||
            !in->expr_ref || in->expr_ref->kind!=EXPR_ASSIGN ||
            !in->expr_ref->lhs || in->expr_ref->lhs->kind!=EXPR_IDENT) goto done;
        /* x += delta, or tmp = x + delta; x = tmp. The ordinary binary
         * form snapshots the lhs to a temporary before evaluating delta. */
        MirInst *sum=in;
        if (in->op==MIR_ASSIGN && j>0 && in[-1].dst==in->src1) sum=in-1;
        if (sum->op!=MIR_BINOP || sum->bin_op!=TOK_PLUS) goto done;
        if (sum->src1!=z) {
            MirInst *read=sum;
            while (read>body->insts && read[-1].dst!=sum->src1) --read;
            if (read==body->insts || read[-1].op!=MIR_ASSIGN || read[-1].src1!=z) goto done;
        }
        Value delta=get(iter,sum->src2);
        if (z==counter) {
            if (!single(delta) || delta.lo<1 || delta.lo>1024) goto done;
            summary->v[z]=range(start.lo,limit.lo-1+delta.lo);
            iter->v[z]=range(start.lo+delta.lo,limit.lo-1+delta.lo);
        } else {
            if (init.lo < -1000000000 || init.hi>1000000000 || !delta.known ||
                delta.lo < -1000000 || delta.hi>1000000) goto done;
            /* At most limit iterations. Both products are <= 2e15 in
             * magnitude, so computing the bounds cannot itself overflow. */
            summary->v[z]=range(init.lo+limit.lo*least(0,delta.lo),
                                init.hi+limit.lo*most(0,delta.hi));
        }
    }
    if (!summary->v[counter].known) goto done;
    for (int i=0;i<f->local_count;i++) if (summary->v[i].known) entry->v[i]=summary->v[i];
    ok=true;
done:
    free(iter); free(summary);
    return ok;
}
/* `own`: nobody else needs `input`, so it may be changed. */
static void walk(Context *c,int id,Env *input,int depth,bool own) {
    if (id<0 || c->incomplete) return;
    if (++c->steps>65536 || depth>512) { c->incomplete=true; return; }
    if (c->headers[id]) {
        if (widen(c,c->headers[id],input)) {
            Env *entry=c->headers[id]; c->headers[id]=NULL;
            walk(c,id,entry,depth+1,false);
            c->headers[id]=entry;
        }
        return;
    }
    /* Sound per-block join after 8 exact path visits prevents O(2^N) blowup on
     * functions with 14+ sequential branches while preserving exact path sensitivity
     * on normal contract proofs. */
    if (c->f->ast_item->ensures_count == 0 && c->f->ast_item->requires_count == 0 && ++c->visits[id] > 32) {
        if (!c->joined[id]) {
            c->joined[id] = copy_env(c, input);
            if (!c->joined[id]) return;
            c->joined[id]->count = 0;
        } else {
            bool ch = widen(c, c->joined[id], input);
            if (c->joined[id]->count) { c->joined[id]->count = 0; ch = true; }
            if (!ch) return;
            input = c->joined[id]; own = false;
        }
    }
    MirBlock *b=&c->f->blocks[id];
    /* Re-entering the loop body while propagating a wider head state is
     * not a backedge. Only the explicit header may be a widening point. */
    bool header=b->inst_count && b->insts[0].op==MIR_NOP && eq(b->insts[0].str_val,"loop_head");
    Env *env=own && !header?input:copy_env(c,input); if (!env) return;
    bool counted=header && counted_loop(c,id,env);
    if (header && !counted) c->headers[id]=input;
    /* Fresh names for widened intervals make local edge refinements possible. */
    for (int i=0;i<c->f->local_count;i++) if (env->v[i].known && !env->v[i].form.valid && !single(env->v[i]))
        env->v[i].form=(Form){.valid=true,.x=++c->next_symbol};
    for (int i=0;i<b->inst_count;i++) execute(c,env,id,i);
    TypeExpr *ret=c->f->ast_item->ret_type;
    if (b->term==TERM_RETURN && ret && narrows(number(c,env,b->ret_local),ret->name)) {
        Check *check=&c->checks[id][b->inst_count];
        check->queries=0;
        MirInst in={.span=c->f->ast_item->span};
        query(c,check,&in,"narrowing",c->f->ast_item->body,false,false);
    }
    if (b->term==TERM_GOTO) walk(c,b->target_true,env,depth+1,true);
    if (b->term==TERM_BRANCH) {
        Value cond=get(env,b->cond_local);
        for (int i=0;i<2;i++) {
            bool truth=i==0;
            if (single(cond) && (cond.lo!=0)!=truth) continue;
            Env *child=i?env:copy_env(c,env); if (!child) break;  /* the second way needs no copy */
            Eval ev={.c=c,.env=child,.result=-1,.done=true};
            if (!pure_cond(b->cond_expr) || refine(&ev,b->cond_expr,truth)) {
                if (counted && truth) {
                    /* One abstract iteration covers every visit. Discharge
                     * obligations through the usual all-path query machinery. */
                    MirBlock *body=&c->f->blocks[b->target_true];
                    for (int j=0;j<body->inst_count;j++) execute(c,child,b->target_true,j);
                } else walk(c,truth?b->target_true:b->target_false,child,depth+1,true);
            }
            if (child!=env) free(child);
        }
    }
    c->headers[id]=NULL; if (env!=input) free(env);
}
static void verify_function(Context *c) {
    MirFunc *f=c->f;
    c->bytes=sizeof(Env)+sizeof(Value)*(size_t)f->local_count+sizeof(Fact)*MAX_FACTS;
    c->checks=arena_alloc(c->arena,sizeof(Check*)*(1+f->block_count));
    c->headers=arena_alloc(c->arena,sizeof(Env*)*(1+f->block_count));
    c->joined=arena_alloc(c->arena,sizeof(Env*)*(1+f->block_count));
    c->visits=arena_alloc(c->arena,sizeof(int)*(1+f->block_count));
    unsigned ncap=16; while (ncap<2u*(unsigned)f->local_count) ncap*=2;
    c->name_mask=ncap-1;
    c->name_at=arena_alloc(c->arena,sizeof(int)*ncap); memset(c->name_at,0,sizeof(int)*ncap);
    c->name_next=arena_alloc(c->arena,sizeof(int)*(size_t)(f->local_count+1));
    int start=c->report->count;
    c->lent=arena_alloc(c->arena,sizeof(int)*(size_t)(f->local_count+1));
    bool *lent=arena_alloc(c->arena,(size_t)f->local_count+1); memset(lent,0,(size_t)f->local_count+1);
    bool *used=arena_alloc(c->arena,(size_t)f->local_count+1); memset(used,0,(size_t)f->local_count+1);
    c->sized=arena_alloc(c->arena,(size_t)f->local_count+1); memset(c->sized,0,(size_t)f->local_count+1);
    bool raw=f->unsafe_count>0;
    for (int i=0;i<f->block_count;i++) for (int j=0;j<f->blocks[i].inst_count;j++) raw|=f->blocks[i].insts[j].op==MIR_UNSAFE_MARK;
    for (int i=0;i<f->local_count;i++) { used[i]=f->locals[i].is_param; c->sized[i]=!raw && place_sized(&f->locals[i]); }
    for (int i=0;i<f->block_count;i++) for (int j=0;j<f->blocks[i].inst_count;j++) {
        const MirInst *in=&f->blocks[i].insts[j];
        int x=in->src1;
        if (x>=0) used[x]=true;
        if (in->src2>=0) used[in->src2]=true;
        if (in->dst>=0) used[in->dst]=true;
        bool on=x>=0 && c->sized[x] && !strncmp(f->locals[x].type_name,"&mut ",5) && (in->op==MIR_ASSIGN || in->op==MIR_MOVE || in->op==MIR_UNOP);
        if ((in->op==MIR_BORROW_MUT || on) && x>=0 && !lent[x]) { lent[x]=true; c->lent[c->lent_count++]=x; }
    }
    /* The borrow checker makes places of its own for what an argument refers to, with the same name. No instruction names them, so no
     * name in the program means one. */
    for (int i=0;i<f->local_count;i++) if (f->locals[i].name && used[i]) {
        unsigned h=verify_name_hash(f->locals[i].name)&c->name_mask;
        c->name_next[i]=c->name_at[h]; c->name_at[h]=i+1;
    }
    for (int i=0;i<f->block_count;i++) {
        size_t size=sizeof(Check)*(1+f->blocks[i].inst_count);
        c->checks[i]=arena_alloc(c->arena,size); memset(c->checks[i],0,size);
        c->headers[i]=NULL;
        c->joined[i]=NULL;
        c->visits[i]=0;
    }
    find_late(c);
    Env *env=copy_env(c,NULL);
    if (env) {
        for (int i=0;i<f->local_count;i++) if (f->locals[i].is_param) env->v[i]=fresh(c,i);
        if (f->block_count) walk(c,0,env,0,true);
        free(env);
    }
    for (int i=0;i<f->block_count;i++) free(c->joined[i]);
    if (c->incomplete) {
        c->report->analysis_incomplete=true;
        for (int i=start;i<c->report->count;i++) c->report->obligations[i].status=OBLIG_UNPROVED;
        Check t={0}; MirInst in={.span=f->ast_item->span};
        query(c,&t,&in,"analysis_limit",NULL,false,false);
    }
    if (f->is_never_panics || f->is_total) {
        for (int i=start;i<c->report->count;i++) {
            ProofObligation *o=&c->report->obligations[i];
            if (o->status!=OBLIG_PROVED) {
                diag_add(c->d,DIAG_ERROR,"CL5011",o->span,
                         "unproved potentially-panicking operation in #[never_panics] or #[total] function",o->expr_text);
                break;
            }
        }
    }
    for (int i=0;i<f->block_count;i++) for (int j=0;j<f->blocks[i].inst_count;j++) {
        Check *q=&c->checks[i][j];
        MirInst *in=&f->blocks[i].insts[j];
        in->proved_safe=!c->incomplete && q->visited && q->count>0 && q->safe;
        in->proved_u32_div=in->proved_safe && in->op==MIR_BINOP && q->u32_div;
    }
}
#ifndef _WIN32
typedef struct { const SemaProgram *s; MirProgram *m; VerifyReport *reps; DiagList *ds; Arena *arenas; atomic_int next; } VerifyPool;
static void *verify_worker(void *arg) {
    VerifyPool *p=arg;
    for (;;) {
        int i=atomic_fetch_add_explicit(&p->next,1,memory_order_relaxed);
        if (i>=p->m->func_count) break;
        arena_init(&p->arenas[i]);
        p->reps[i]=(VerifyReport){.assurance_level="checked"};
        diag_init(&p->ds[i]);
        Context c={.arena=&p->arenas[i],.s=p->s,.f=&p->m->funcs[i],.report=&p->reps[i],.d=&p->ds[i]};
        verify_function(&c);
    }
    return NULL;
}
#endif
bool clack_verify_mir(Arena *arena,const SemaProgram *sema,MirProgram *mir,
                      bool strict_mode,VerifyReport *report,DiagList *diags) {
    *report=(VerifyReport){.assurance_level="checked"};
    size_bits=clack_cfg.target && clack_is_wasm(clack_cfg.target)?32:64;
#ifndef _WIN32
    long cpus=sysconf(_SC_NPROCESSORS_ONLN);
    int threads=(cpus>1 && mir->func_count>=16)?(int)(cpus>8?8:cpus):1;
    if (threads>mir->func_count/4) threads=mir->func_count/4;
    if (threads>=2) {
        VerifyReport *reps=calloc((size_t)mir->func_count,sizeof(*reps));
        DiagList *ds=calloc((size_t)mir->func_count,sizeof(*ds));
        Arena *arenas=calloc((size_t)mir->func_count,sizeof(*arenas));
        if (reps && ds && arenas) {
            VerifyPool pool={.s=sema,.m=mir,.reps=reps,.ds=ds,.arenas=arenas,.next=0};
            pthread_t th[8]; pthread_attr_t attr;
            pthread_attr_init(&attr); pthread_attr_setstacksize(&attr,(size_t)64*1024*1024);
            int started=0;
            for (int t=0;t<threads-1;t++) if (!pthread_create(&th[started],&attr,verify_worker,&pool)) started++;
            pthread_attr_destroy(&attr);
            verify_worker(&pool);
            for (int t=0;t<started;t++) pthread_join(th[t],NULL);
            int total=0;
            for (int i=0;i<mir->func_count;i++) total+=reps[i].count;
            if (total>0) {
                report->obligations=arena_alloc(arena,sizeof(ProofObligation)*(size_t)total);
                report->cap=total;
            }
            for (int i=0;i<mir->func_count;i++) {
                if (reps[i].analysis_incomplete) report->analysis_incomplete=true;
                for (int k=0;k<reps[i].count;k++) {
                    ProofObligation o=reps[i].obligations[k];
                    if (o.func_name) o.func_name=arena_strdup(arena,o.func_name);
                    if (o.kind) o.kind=arena_strdup(arena,o.kind);
                    if (o.expr_text) o.expr_text=arena_strdup(arena,o.expr_text);
                    if (o.reason) o.reason=arena_strdup(arena,o.reason);
                    report->obligations[report->count++]=o;
                }
                for (int k=0;k<ds[i].count;k++) {
                    Diag *src=&ds[i].items[k];
                    diag_add(diags,src->level,src->code,src->span,src->message,src->note);
                    if (src->fix.present && diags->count>0) {
                        Diag *dst=&diags->items[diags->count-1];
                        dst->fix.present=true; dst->fix.applies=src->fix.applies; dst->fix.span=src->fix.span;
                        if (src->fix.replacement) { size_t n=strlen(src->fix.replacement)+1; dst->fix.replacement=malloc(n); if (dst->fix.replacement) memcpy(dst->fix.replacement,src->fix.replacement,n); }
                        if (src->fix.message) { size_t n=strlen(src->fix.message)+1; dst->fix.message=malloc(n); if (dst->fix.message) memcpy(dst->fix.message,src->fix.message,n); }
                    }
                }
                diag_free(&ds[i]);
                arena_free(&arenas[i]);
            }
            free(reps); free(ds); free(arenas);
        } else {
            free(reps); free(ds); free(arenas);
            for (int i=0;i<mir->func_count;i++) { Context c={.arena=arena,.s=sema,.f=&mir->funcs[i],.report=report,.d=diags}; verify_function(&c); }
        }
    } else
#endif
    for (int i=0;i<mir->func_count;i++) {
        Context c={.arena=arena,.s=sema,.f=&mir->funcs[i],.report=report,.d=diags};
        verify_function(&c);
    }
    bool contract=false,ffi_ok=true;
    for (int i=0;i<sema->extern_fn_count;i++) ffi_ok &= sema->all_extern_fns[i]->is_axiom;
    for (int i=0;i<report->count;i++) {
        ProofObligation *o=&report->obligations[i];
        if (o->status==OBLIG_PROVED) {
            report->proved_count++;
            o->reason="established by interval or affine facts on all reaching paths";
            contract |= eq(o->kind,"ensures") || eq(o->kind,"prove") || eq(o->kind,"invariant") || eq(o->kind,"requires");
        } else if (o->status==OBLIG_RUNTIME_CHECKED) {
            report->runtime_checked_count++; o->reason="requires a runtime guard";
        } else {
            report->unproved_count++; o->reason="not established on every path";
            if (strict_mode) {
                char msg[128]; snprintf(msg,sizeof(msg),"unproved %s obligation in %s",o->kind,o->func_name);
                diag_add(diags,DIAG_ERROR,"CL5010",o->span,msg,o->expr_text);
            }
        }
    }
    if (contract && ffi_ok && !report->unproved_count && !report->runtime_checked_count &&
        !report->analysis_incomplete && !diags->error_count)
        report->assurance_level="contract-verified";
    return !diags->error_count;
}

/* Evidence ledger. All external strings (including compiler versions and
 * source paths) pass through the JSON encoder. No source is reopened here. */
static void json_string(StrBuf *s,const char *key,const char *v) {
    sb_printf(s,"\"%s\":",key); sb_push_json_str(s,v?v:"");
}
static const char *status_name(ObligStatus status) {
    return status==OBLIG_PROVED?"proved":status==OBLIG_RUNTIME_CHECKED?"runtime_checked":"unproved";
}
SELDOM bool clack_write_evidence_json(const char *path,const SourceSet *ss,
                               const SemaProgram *sema,const MirProgram *mir,
                               const VerifyReport *rep,const char *target,
                               const char *cc_version,const char *compiler_sha256,
                               const char *binary_sha256) {
    char mir_sha[65]; clack_mir_sha256(mir,mir_sha);
    StrBuf s; sb_init(&s); sb_push_str(&s,"{\n");
    json_string(&s,"schema_version",CLACK_SCHEMA_VERSION); sb_push_str(&s,",\n");
    json_string(&s,"assurance_level",rep->assurance_level); sb_push_str(&s,",\n");
    json_string(&s,"compiler_version",CLACK_VERSION); sb_push_str(&s,",\n");
    json_string(&s,"compiler_sha256",compiler_sha256); sb_push_str(&s,",\n");
    json_string(&s,"target",target); sb_push_str(&s,",\n");
    json_string(&s,"backend_cc",cc_version); sb_push_str(&s,",\n\"sources\":[");
    for (int i=0;i<ss->count;i++) {
        const SourceFile *sf=&ss->files[i];
        sb_push_str(&s,i?",\n{":"{"); json_string(&s,"path",sf->path); sb_push_char(&s,',');
        json_string(&s,"sha256",sf->sha256); sb_printf(&s,",\"bytes\":%zu}",sf->len);
    }
    sb_push_str(&s,"],\n"); json_string(&s,"mir_sha256",mir_sha); sb_push_str(&s,",\n");
    json_string(&s,"binary_sha256",binary_sha256);
    sb_printf(&s,",\n\"obligations_summary\":{\"total\":%d,\"proved\":%d,\"runtime_checked\":%d,\"unproved\":%d},\n",
              rep->count,rep->proved_count,rep->runtime_checked_count,rep->unproved_count);
    sb_push_str(&s,"\"obligations\":[");
    for (int i=0;i<rep->count;i++) {
        ProofObligation *o=&rep->obligations[i]; Span sp=o->span;
        sb_push_str(&s,i?",\n{":"{"); json_string(&s,"function",o->func_name); sb_push_char(&s,',');
        json_string(&s,"kind",o->kind); sb_push_char(&s,','); json_string(&s,"expression",o->expr_text); sb_push_char(&s,',');
        json_string(&s,"status",status_name(o->status)); sb_push_char(&s,','); json_string(&s,"reason",o->reason);
        sb_printf(&s,",\"span\":{\"file_id\":%d,\"start\":%u,\"end\":%u,\"line\":%u,\"col\":%u}}",sp.file_id,sp.start,sp.end,sp.line,sp.col);
    }
    sb_push_str(&s,"],\n\"axioms\":[");
    bool comma=false;
    for (int i=0;i<sema->fn_count+sema->extern_fn_count;i++) {
        Item *it=i<sema->fn_count?sema->all_fns[i]:sema->all_extern_fns[i-sema->fn_count];
        if (!it->is_axiom) continue;
        if (comma) sb_push_char(&s,',');
        sb_push_json_str(&s,it->name); comma=true;
    }
    sb_printf(&s,"],\n\"unsafe_block_count\":%d,\n",sema->unsafe_block_count);
    sb_push_str(&s,"\"trust_boundaries\":[\"Clack Stage-0 compiler and prover\",\"C11 backend and runtime checks\",\"host C compiler and linker\",\"target platform\"");
    if (sema->extern_fn_count) sb_push_str(&s,",\"extern C axioms\"");
    if (sema->unsafe_block_count) sb_push_str(&s,",\"unsafe blocks\"");
    sb_push_str(&s,"]\n}\n");
    bool ok=clack_write_file_atomic(path,s.data,s.len); sb_free(&s); return ok;
}

/* Deliberately leave proof holes in the exported scaffolding. An interval
 * verdict is not a proof term independently checked by the AnTT kernel. */
SELDOM bool clack_export_antt(const char *out_dir,const SemaProgram *sema,
                       const MirProgram *mir,const VerifyReport *rep) {
    char specs[4096],proofs[4096];
    clack_path_join_buf(out_dir,"specs",specs,sizeof(specs));
    clack_path_join_buf(out_dir,"proofs",proofs,sizeof(proofs));
    if (!clack_mkdir_p(specs) || !clack_mkdir_p(proofs)) return false;
    char mir_sha[65]; clack_mir_sha256(mir,mir_sha);
    for (int i=0;i<mir->func_count;i++) {
        MirFunc *f=&mir->funcs[i];
        char base[256],file[320],path[4096];
        size_t n=0;
        for (const char *p=f->name;*p && n+1<sizeof(base);p++)
            base[n++]=(*p>='a'&&*p<='z') || (*p>='A'&&*p<='Z') || (*p>='0'&&*p<='9')?*p:'_';
        base[n]=0;
        bool duplicate=false;
        for (int j=0;j<i;j++) duplicate |= eq(mir->funcs[j].name,f->name);
        if (duplicate) snprintf(file,sizeof(file),"%s_%d.antt",base,i);
        else snprintf(file,sizeof(file),"%s.antt",base);
        StrBuf spec,proof; sb_init(&spec); sb_init(&proof);
        sb_printf(&spec,"-- Clack specification: %s\n-- MIR SHA-256: %s\n",base,mir_sha);
        sb_printf(&proof,"-- Clack proof skeleton: %s\n-- MIR SHA-256: %s\n",base,mir_sha);
        for (int j=0;j<rep->count;j++) {
            ProofObligation *o=&rep->obligations[j]; if (!eq(o->func_name,f->name)) continue;
            sb_printf(&spec,"-- %s at %u:%u: ",o->kind,o->span.line,o->span.col);
            for (const char *p=o->expr_text;*p;p++) sb_push_char(&spec,*p=='\n'||*p=='\r'?' ':*p);
            sb_printf(&spec,"\n-- def %s_spec_%d : Prop := ?\n",base,j);
            sb_printf(&proof,"-- %s (%s)\n-- theorem %s_proof_%d : %s_spec_%d := ?\n",o->kind,status_name(o->status),base,j,base,j);
        }
        clack_path_join_buf(specs,file,path,sizeof(path));
        bool ok=clack_write_file_atomic(path,spec.data,spec.len);
        clack_path_join_buf(proofs,file,path,sizeof(path));
        ok=ok && clack_write_file_atomic(path,proof.data,proof.len);
        sb_free(&spec); sb_free(&proof);
        if (!ok) return false;
    }
    return true;
}
