/* Typed CFG construction. Locals are stable places (including temporaries);
 * -1 means no place. Argument markers immediately precede their call. */
#include "clack.h"
#include "slice.h"
#include <ctype.h>

static bool eq(const char *a,const char *b) { return a && b && !strcmp(a,b); }
static char *name(Expr *e) {
    if (!e) return NULL;
    return e->method_name ? e->method_name : e->path_len ? e->path_segs[e->path_len-1] : e->str_val;
}
static Expr *operand(const Expr *e) { return e->rhs?e->rhs:e->lhs; }
static char *ty(Expr *e) { return e && e->resolved_type?e->resolved_type:"_"; }
static void *expand(Arena *a,void *old,int n,int *cap,size_t size) {
    if (n<*cap) return old;
    *cap=n?2*n:size<64?8:2;  /* most blocks have few instructions */
    void *p=arena_alloc(a,size*(size_t)*cap);
    if (n) memcpy(p,old,n*size);
    return p;
}
#define NAMED(i,x,n) for (int i=clack_named(&(x),n);i>=0;i=(x).next[i])
static Item *type_at(const SemaProgram *s,int i) { return i<s->struct_count?s->all_structs[i]:s->all_enums[i-s->struct_count]; }
static Item *struct_at(const SemaProgram *s,int i) { return i<s->struct_count?s->all_structs[i]:NULL; }
static Item *enum_at(const SemaProgram *s,int i) { return i<s->struct_count?NULL:s->all_enums[i-s->struct_count]; }
typedef struct Scope { int id; struct Scope *prev; } Scope;
typedef struct Loop { int head,exit; Scope *scope; struct Loop *outer; Expr *of; int dst; TypeExpr *want; bool owes; /* it hands out linear values: it cannot be left early */ } Loop;
/* The body of a closure that is written out where it is used, or an `async` block: `return` and `?` in it go to its end, with its value. */
typedef struct Here { int dst,end; Scope *scope; TypeExpr *ret; int first; } Here;  /* first: the places from there on were made in it */
typedef struct {
    Arena *a;
    const SemaProgram *s;
    MirFunc *f;
    Scope *scope;
    Loop *loop;
    Here *here;
    int b;
    DiagList *d;
    TypeExpr *want;  /* the declared type of the place the next expression goes to; NULL where nothing is declared */
    struct Late *late;
    Expr *arm[32]; int arm_count,arms;  /* of the join! or select! that is made */
    int *arm_holds,held_count,held_cap;  /* what its arms have through references */
    struct Stop *stop; bool stoppable;  /* the operation of task::timeout around this; the whole function may be stopped at an `.await` */
    Expr *done; int done_x;  /* an expression that has been lowered already, and where its value is */
} Lower;
/* The first value that cannot leave the place it is in. Said last: where the same value also conflicts with another use, that is the better answer. */
typedef struct Late { Expr *at; bool known,clone,linear; struct Task *tasks,**last; int task_count; bool *stops,aborts; } Late;
static char *typename_of(Lower *l,TypeExpr *t) {
    if (!t) return "()";
    if (t->kind==TY_NAMED) return t->name?t->name:"_";
    if (t->kind==TY_REF || t->kind==TY_ARRAY || t->kind==TY_SLICE) {
        char *inner=typename_of(l,t->inner);
        size_t n=strlen(inner)+48;
        char *r=arena_alloc(l->a,n);
        if (t->kind==TY_REF) snprintf(r,n,"&%s%s",t->is_mut?"mut ":"",inner);
        else if (t->kind==TY_ARRAY) snprintf(r,n,"[%s;%lld]",inner,(long long)t->array_len);
        else snprintf(r,n,"[%s]",inner);
        return r;
    }
    return t->kind==TY_TUPLE && !t->arg_count?"()":"_";
}
typedef struct { const char *names[512]; int n; bool mut; /* only a `&mut` counts */ bool own; /* and none behind a `&` */ bool sure; /* what is not known does not */ } Seen;
static inline void seen_init(Seen *s,bool mut,bool own,bool sure) { s->n=0; s->mut=mut; s->own=own; s->sure=sure; }
static inline void seen_copy(Seen *dst,const Seen *src) { dst->n=src->n; dst->mut=src->mut; dst->own=src->own; dst->sure=src->sure; if (src->n>0) memcpy(dst->names,src->names,sizeof(const char *)*(size_t)src->n); }
static bool named_refs(const SemaProgram *,const char *,Seen *);
/* ---- what has to be used exactly once: a `#[linear]` struct, and whatever has one in it, however its type came to be known ---- */
static bool holds_linear(const SemaProgram *,const TypeExpr *,Seen *);
static bool named_linear(const SemaProgram *s,const char *n,Seen *seen) {
    if (!n) return false;
    for (int i=0;i<seen->n;i++) if (eq(seen->names[i],n)) return false;
    if (seen->n<64) seen->names[seen->n++]=n; else return false;
    NAMED(i,s->types,n) {
        Item *it=type_at(s,i);
        if (it->is_linear) return true;
        for (int j=0;j<it->field_count;j++) if (holds_linear(s,it->fields[j].type,seen)) return true;
        for (int j=0;j<it->variant_count;j++) {
            EnumVariant *v=&it->variants[j];
            for (int k=0;k<v->tuple_count;k++) if (holds_linear(s,v->tuple_types[k],seen)) return true;
            for (int k=0;k<v->struct_field_count;k++) if (holds_linear(s,v->struct_fields[k].type,seen)) return true;
        }
    }
    return false;
}
static bool holds_linear(const SemaProgram *s,const TypeExpr *t,Seen *seen) {
    if (!t) return false;
    if (t->kind==TY_ARRAY || t->kind==TY_SLICE) return holds_linear(s,t->inner,seen);
    if (t->kind==TY_TUPLE || (t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result") || eq(t->name,"Vec") || eq(t->name,"Map") || eq(t->name,"JoinHandle")))) {
        for (int i=0;i<t->arg_count;i++) { Seen branch; seen_copy(&branch,seen); if (holds_linear(s,t->args[i],&branch)) return true; }
        return false;
    }
    return t->kind==TY_NAMED && named_linear(s,t->name,seen);
}
static bool linear(const SemaProgram *s,const TypeExpr *t) { Seen seen; seen_init(&seen,false,false,false); return holds_linear(s,t,&seen); }
static int local(Lower *l,char *n,char *t,Span sp,bool mut,bool param) {
    MirFunc *f=l->f;
    f->locals=expand(l->a,f->locals,f->local_count,&f->local_cap,sizeof(MirLocal));
    int id=f->local_count++;
    MirLocal *v=&f->locals[id];
    if (!t) t="_";
    *v=(MirLocal){.id=id,.type_name=t,.name=n,.span=sp,.is_mut=mut,.is_param=param};
    if (!n) {
        v->name=arena_alloc(l->a,24); snprintf(v->name,24,"%%%d",id);
    } else {
        Scope *sc=arena_alloc(l->a,sizeof(Scope)); *sc=(Scope){id,l->scope}; l->scope=sc;
    }
    static const char *copy[]={"i8","i16","i32","i64","i128","isize","u8","u16","u32","u64","u128","usize","bool","f32","f64","char","()","!","fn","_",NULL};
    v->is_copy=*t=='&' && strncmp(t,"&mut ",5);
    for (int i=0;copy[i];i++) if (eq(t,copy[i])) v->is_copy=true;
    NAMED(i,l->s->types,t) {
        Item *it=type_at(l->s,i);
        Seen seen; seen_init(&seen,true,true,true);
        { Seen used; seen_init(&used,false,false,false); v->is_linear=named_linear(l->s,it->name,&used); v->is_copy=it->is_copy && !v->is_linear && !named_refs(l->s,it->name,&seen); }
    }
    return id;
}
static int temp(Lower *l,Expr *e) { return local(l,NULL,ty(e),e->span,false,false); }
static int lookup(Lower *l,char *n) {
    for (Scope *sc=l->scope;sc;sc=sc->prev) if (eq(l->f->locals[sc->id].name,n)) return sc->id;
    return -1;
}
/* The local an expression names; -1 when it names an item, whatever locals there are. */
static int local_named(Lower *l,Expr *e) {
    return e && (e->kind==EXPR_IDENT || e->kind==EXPR_PATH) && e->path_len<2 && !e->names_item?lookup(l,name(e)):-1;
}
static int block(Lower *l) {
    MirFunc *f=l->f;
    f->blocks=expand(l->a,f->blocks,f->block_count,&f->block_cap,sizeof(MirBlock));
    int b=f->block_count++;
    f->blocks[b]=(MirBlock){.id=b,.cond_local=-1,.target_true=-1,.target_false=-1,.ret_local=-1};
    return b;
}
static MirInst *emit(Lower *l,MirOp op,int dst,int x,int y,Expr *e) {
    MirBlock *b=&l->f->blocks[l->b];
    b->insts=expand(l->a,b->insts,b->inst_count,&b->inst_cap,sizeof(MirInst));
    MirInst *in=&b->insts[b->inst_count++];
    *in=(MirInst){.op=op,.dst=dst,.src1=x,.src2=y,.expr_ref=e,.span=e?e->span:l->f->ast_item->span};
    return in;
}
static bool open_block(Lower *l) { return l->f->blocks[l->b].term==TERM_NONE; }
static void jump(Lower *l,int target) {
    if (!open_block(l)) return;
    MirBlock *b=&l->f->blocks[l->b]; b->term=TERM_GOTO; b->target_true=target;
}
static void branch(Lower *l,int cond,Expr *e,int yes,int no) {
    if (!open_block(l)) return;
    MirBlock *b=&l->f->blocks[l->b]; b->term=TERM_BRANCH; b->cond_local=cond;
    b->cond_expr=e; b->target_true=yes; b->target_false=no;
}
/* ---- can a value of this type hold a reference? ---- */
static bool type_refs(const SemaProgram *s,const TypeExpr *t,Seen *seen);
static const char LIBRARY[]="of the library";  /* see `hole` */
/* What was found for the types of this program, by name: a checker asks the same question for every loan of every place. */
typedef struct { const char *name; signed char refs,levels,cells; } Known;
static struct { const SemaProgram *of; Known *all; int n,cap; } known_types;
static Known *known_type(const SemaProgram *s,const char *name) {
    if (known_types.of!=s) { known_types.of=s; free(known_types.all); known_types.all=NULL; known_types.n=known_types.cap=0; }
    if (known_types.n*2>=known_types.cap) {
        int cap=known_types.cap?known_types.cap*2:256; Known *all=calloc((size_t)cap,sizeof *all);
        for (int i=0;i<known_types.cap;i++) if (known_types.all[i].name) {
            unsigned h=5381; for (const char *c=known_types.all[i].name;*c;c++) h=h*33+(unsigned char)*c;
            while (all[h&(unsigned)(cap-1)].name) h++;
            all[h&(unsigned)(cap-1)]=known_types.all[i];
        }
        free(known_types.all); known_types.all=all; known_types.cap=cap;
    }
    unsigned h=5381; for (const char *c=name;*c;c++) h=h*33+(unsigned char)*c;
    for (;;h++) {
        Known *k=&known_types.all[h&(unsigned)(known_types.cap-1)];
        if (!k->name) { size_t n=strlen(name)+1; char *own=malloc(n); memcpy(own,name,n); *k=(Known){own,-1,-1,-1}; known_types.n++; return k; }
        if (eq(k->name,name)) return k;
    }
}
static bool named_refs_of(const SemaProgram *s,const char *name,Seen *seen);
static bool named_refs(const SemaProgram *s,const char *name,Seen *seen) {
    if (seen->n || seen->mut || seen->own || seen->sure) return named_refs_of(s,name,seen);
    if (known_type(s,name)->refs<0) { bool refs=named_refs_of(s,name,seen); known_type(s,name)->refs=refs; }
    return known_type(s,name)->refs;
}
/* What a cell or a lock gives while it is lent, `RefMut` or `MutexGuard`: a reference into it, though no field says so. */
static bool is_guard(const Item *it) { for (int i=0;it && i<it->attr_count;i++) if (eq(it->attrs[i].name,"lent")) return true; return false; }
static bool guard_in(const SemaProgram *s,const TypeExpr *t) {
    if (!t || t->kind==TY_REF || t->kind==TY_FN) return false;
    for (int i=0;i<t->arg_count;i++) if (guard_in(s,t->args[i])) return true;
    if (t->kind==TY_INFER) return guard_in(s,t->inner);
    if (t->kind==TY_NAMED && t->name) NAMED(i,s->types,t->name) if (is_guard(struct_at(s,i)?s->all_structs[i]:NULL)) return true;
    return false;
}
static bool named_refs_of(const SemaProgram *s,const char *name,Seen *seen) {
    for (int i=0;i<seen->n;i++) if (eq(seen->names[i],name)) return false;
    if (!seen->mut && !seen->own) NAMED(i,s->types,name) if (struct_at(s,i) && is_guard(s->all_structs[i])) return true;
    if (seen->n==(int)(sizeof(seen->names)/sizeof(seen->names[0]))) return !seen->sure; /* too deep to tell */
    seen->names[seen->n++]=name;
    NAMED(i,s->types,name) if (struct_at(s,i))
        for (int j=0;j<s->all_structs[i]->field_count;j++) if (type_refs(s,s->all_structs[i]->fields[j].type,seen)) return true;
    NAMED(i,s->types,name) if (enum_at(s,i))
        for (int j=0;j<enum_at(s,i)->variant_count;j++) {
            EnumVariant *v=&enum_at(s,i)->variants[j];
            for (int k=0;k<v->tuple_count;k++) if (type_refs(s,v->tuple_types[k],seen)) return true;
            for (int k=0;k<v->struct_field_count;k++) if (type_refs(s,v->struct_fields[k].type,seen)) return true;
        }
    return false;
}
static bool type_refs(const SemaProgram *s,const TypeExpr *t,Seen *seen) {
    static const char *const container[]={"Vec","Map","Option","Result",NULL};
    if (!t || (seen->mut && t->kind==TY_INFER && t->name==LIBRARY)) return false;
    if (t->kind==TY_REF && seen->own) return t->is_mut;
    if (t->kind==TY_INFER || eq(t->name,"_")) return !seen->sure;
    if ((t->kind==TY_REF && (!seen->mut || t->is_mut)) || type_refs(s,t->inner,seen)) return true;
    for (int i=0;i<t->arg_count;i++) if (type_refs(s,t->args[i],seen)) return true;
    for (int i=0;t->kind==TY_NAMED && !t->arg_count && container[i];i++) if (eq(t->name,container[i])) return !seen->sure;
    return t->kind==TY_NAMED && t->name && named_refs(s,t->name,seen);
}
/* Whether a reference can get into a value of this type through a `&`: it is or has a cell or a lock with room for one, wherever that is. */
static bool celled(const SemaProgram *s,const TypeExpr *t,int steps);
static bool named_celled(const SemaProgram *s,const char *name,int steps) {
    static const char *const cells[]={"Cell__std","RefCell__std","OnceCell__std","Mutex__std","RwLock__std","OnceLock__std","Scope__std",NULL};
    if (known_type(s,name)->cells>=0) return known_type(s,name)->cells;
    known_type(s,name)->cells=0;  /* also while it is being looked at: a type inside of itself */
    bool any=false;
    NAMED(i,s->types,name) {
        Item *it=type_at(s,i); if (!it) continue;
        const char *of=it->target_ref && it->target_ref->name?it->target_ref->name:it->name; Seen seen; seen_init(&seen,false,false,false);
        for (int k=0;cells[k] && !any;k++) any=eq(of,cells[k]) && named_refs(s,name,&seen);
        for (int j=0;j<it->field_count && !any;j++) any=celled(s,it->fields[j].type,steps+1);
        for (int j=0;j<it->variant_count && !any;j++) {
            EnumVariant *v=&it->variants[j];
            for (int k=0;k<v->tuple_count && !any;k++) any=celled(s,v->tuple_types[k],steps+1);
            for (int k=0;k<v->struct_field_count && !any;k++) any=celled(s,v->struct_fields[k].type,steps+1);
        }
    }
    known_type(s,name)->cells=any; return any;
}
static bool celled(const SemaProgram *s,const TypeExpr *t,int steps) {
    if (!t || steps>40 || t->kind==TY_FN) return false;
    if (t->inner && celled(s,t->inner,steps+1)) return true;
    for (int i=0;i<t->arg_count;i++) if (celled(s,t->args[i],steps+1)) return true;
    return t->kind==TY_NAMED && t->name && named_celled(s,t->name,steps);
}
/* Whether a value of this type is or holds a `&mut`, so that there may be only one of it: 1 yes, 0 no, -1 not known. A `&` can be
 * copied whatever it refers to. */
static int only_one(const SemaProgram *s,const TypeExpr *t) {
    Seen sure,may; seen_init(&sure,true,true,true); seen_init(&may,true,true,false);
    return t && type_refs(s,t,&sure)?1:t && !type_refs(s,t,&may)?0:-1;
}
/* Whether somebody notices when a value of this type ends: it has a `drop`, or it is an end of a channel, or holds one of these. */
static bool end_noticed(const SemaProgram *s,TypeExpr *t,Seen *seen) {
    if (!t || t->kind==TY_REF || t->kind==TY_INFER) return false;
    if (t->inner && end_noticed(s,t->inner,seen)) return true;
    for (int i=0;i<t->arg_count;i++) if (end_noticed(s,t->args[i],seen)) return true;
    if (t->kind!=TY_NAMED || !t->name) return false;
    if (clack_is_sync_type(t->name)) return true;
    for (int i=0;i<seen->n;i++) if (eq(seen->names[i],t->name)) return false;
    if (seen->n==(int)(sizeof(seen->names)/sizeof(seen->names[0]))) return false;
    seen->names[seen->n++]=t->name;
    NAMED(i,s->types,t->name) {
        Item *it=struct_at(s,i)?s->all_structs[i]:enum_at(s,i); if (!it) continue;
        if (it->on_drop) return true;
        for (int j=0;j<it->field_count;j++) if (end_noticed(s,it->fields[j].type,seen)) return true;
        for (int j=0;j<it->variant_count;j++) {
            EnumVariant *v=&it->variants[j];
            for (int k=0;k<v->tuple_count;k++) if (end_noticed(s,v->tuple_types[k],seen)) return true;
            for (int k=0;k<v->struct_field_count;k++) if (end_noticed(s,v->struct_fields[k].type,seen)) return true;
        }
    }
    return false;
}
/* Whether a value of this type has a `drop`, its own or that of something in it: code generation moves it out of a field, and never copies it. */
static bool has_drop(const SemaProgram *s,TypeExpr *t,Seen *seen) {
    if (!t || t->kind==TY_REF || t->kind==TY_INFER || t->kind==TY_FN) return false;
    if (t->inner && has_drop(s,t->inner,seen)) return true;
    for (int i=0;i<t->arg_count;i++) if (has_drop(s,t->args[i],seen)) return true;
    if (t->kind!=TY_NAMED || !t->name) return false;
    for (int i=0;i<seen->n;i++) if (eq(seen->names[i],t->name)) return false;
    if (seen->n==(int)(sizeof(seen->names)/sizeof(seen->names[0]))) return false;
    seen->names[seen->n++]=t->name;
    NAMED(i,s->types,t->name) {
        Item *it=struct_at(s,i)?s->all_structs[i]:enum_at(s,i); if (!it) continue;
        if (it->on_drop) return true;
        for (int j=0;j<it->field_count;j++) if (has_drop(s,it->fields[j].type,seen)) return true;
        for (int j=0;j<it->variant_count;j++) {
            EnumVariant *v=&it->variants[j];
            for (int k=0;k<v->tuple_count;k++) if (has_drop(s,v->tuple_types[k],seen)) return true;
            for (int k=0;k<v->struct_field_count;k++) if (has_drop(s,v->struct_fields[k].type,seen)) return true;
        }
    }
    return false;
}
/* Whether the end of a value of this type may look at what its references refer to: a `drop` of the program does, and so does that of a
 * guard. One of the library otherwise only ends what is in it. */
static bool end_looks(const SemaProgram *s,TypeExpr *t,Seen *seen) {
    if (!t || t->kind==TY_REF || t->kind==TY_FN) return false;
    if (t->inner && end_looks(s,t->inner,seen)) return true;
    for (int i=0;i<t->arg_count;i++) if (end_looks(s,t->args[i],seen)) return true;
    if (t->kind!=TY_NAMED || !t->name) return false;
    for (int i=0;i<seen->n;i++) if (eq(seen->names[i],t->name)) return false;
    if (seen->n==(int)(sizeof(seen->names)/sizeof(seen->names[0]))) return false;
    seen->names[seen->n++]=t->name;
    NAMED(i,s->types,t->name) {
        Item *it=struct_at(s,i)?s->all_structs[i]:enum_at(s,i); if (!it) continue;
        Seen refs; seen_init(&refs,false,false,false);
        if (is_guard(it) || (it->on_drop && it->on_drop->span.file_id!=s->library_file && it->on_drop->span.file_id!=s->traits_file && named_refs(s,t->name,&refs))) return true;
        for (int j=0;j<it->field_count;j++) if (end_looks(s,it->fields[j].type,seen)) return true;
        for (int j=0;j<it->variant_count;j++) {
            EnumVariant *v=&it->variants[j];
            for (int k=0;k<v->tuple_count;k++) if (end_looks(s,v->tuple_types[k],seen)) return true;
            for (int k=0;k<v->struct_field_count;k++) if (end_looks(s,v->struct_fields[k].type,seen)) return true;
        }
    }
    return false;
}
/* Whether there is only one of it: what is or holds a `&mut`, and what is linear. */
static int sole(const SemaProgram *s,TypeExpr *t) { return linear(s,t)?1:only_one(s,t); }
/* The same for a type spelled as text. The spelling may leave out what a container holds; `unsaid` answers for those. */
static bool text_refs(const SemaProgram *s,const char *t,bool unsaid) {
    static const char *const open[]={"_","Vec","Map","Option","Result",NULL};
    if (!t) return unsaid;
    if (strchr(t,'&') || eq(t,"tuple")) return true;
    for (int i=0;open[i];i++) if (eq(t,open[i])) return unsaid;
    while (*t) {
        size_t n=0; while (isalnum((unsigned char)t[n]) || t[n]=='_') n++;
        if (!n) { t++; continue; }
        char word[128]; Seen seen; seen_init(&seen,false,false,false);
        if (n>=sizeof(word)) return true;
        memcpy(word,t,n); word[n]=0; t+=n;
        if (named_refs(s,word,&seen)) return true;
    }
    return false;
}
static void set_refs(Lower *l,int id,TypeExpr *t) {
    if (id<0 || !t || t->kind==TY_INFER || l->f->ast_item->generic_count) return;
    Seen seen; seen_init(&seen,false,false,false);
    l->f->locals[id].refs=type_refs(l->s,t->kind==TY_REF?t->inner:t,&seen)?1:-1;
}
/* ---- whole types: the type checker keeps only the name of a container, not what it holds ---- */
static TypeExpr *new_type(Lower *l,TypeKind kind,const char *name,TypeExpr *inner) {
    TypeExpr *t=arena_alloc(l->a,sizeof(*t)); memset(t,0,sizeof(*t));
    t->kind=kind; t->name=(char *)name; t->inner=inner; return t;
}
static TypeExpr *or_unsaid(Lower *l,TypeExpr *t) { return t?t:new_type(l,TY_INFER,NULL,NULL); }
/* A library function that gives a `String`, or an `Option` or `Result` of one: a hole of the library as before, with that `String` in its
 * args. It is carried only as far as the value itself goes; a part of it, or a `&` to it, is a plain hole again. */
static bool own_text(const TypeExpr *t) { return t && t->kind==TY_INFER && t->name==LIBRARY && t->arg_count; }
static TypeExpr *plain_hole(Lower *l,TypeExpr *t) { return own_text(t) || (t && (t->handed_out || t->library_owner))?new_type(l,TY_INFER,LIBRARY,NULL):t; }
/* The `String` itself, once it is out of what the function gave: parts are cut from it as from any other. */
static TypeExpr *text_out(Lower *l) { TypeExpr *t=new_type(l,TY_NAMED,"String",NULL); t->handed_out=true; return t; }
/* Whether such a `String` is in a value of this type, as in the `Vec<String>` that `args()` gives. */
static bool carries(const TypeExpr *t) {
    if (!t || t->handed_out) return t!=NULL;
    if (t->kind==TY_REF) return t->inner && t->inner->arg_count && carries(t->inner);
    for (int i=0;i<t->arg_count;i++) if (t->kind==TY_NAMED && carries(t->args[i])) return true;
    return false;
}
/* The type that the table of the library gives, where nothing but whole texts is in it; NULL for any other. */
static TypeExpr *texts_out(Lower *l,TypeExpr *t) {
    if (!t || t->kind!=TY_NAMED) return NULL;
    if (eq(t->name,"String")) return text_out(l);
    if (!t->arg_count || !(eq(t->name,"Vec") || eq(t->name,"Option") || eq(t->name,"Result"))) return NULL;
    for (int i=0;i<t->arg_count;i++) { TypeExpr *in=texts_out(l,t->args[i]); if (!in) return NULL; t->args[i]=in; }
    return t;
}
static TypeExpr *container_of(Lower *l,const char *name,TypeExpr *a,TypeExpr *b) {
    TypeExpr *t=new_type(l,TY_NAMED,name,NULL); if (own_text(a)) a=plain_hole(l,a); if (own_text(b)) b=plain_hole(l,b);
    t->args=arena_alloc(l->a,2*sizeof(*t->args)); t->args[t->arg_count++]=or_unsaid(l,a); if (b) t->args[t->arg_count++]=b;
    return t;
}
/* From the text of a type, where that says everything. */
static TypeExpr *spelled(Lower *l,const char *t) {
    static const char *const plain[]={"i8","i16","i32","i64","i128","isize","u8","u16","u32","u64","u128","usize","bool","f32","f64","char","()","str","String","Json","Range",NULL};
    if (!t) return NULL;
    if (*t=='&') {
        bool mut=!strncmp(t,"&mut ",5);
        TypeExpr *r=new_type(l,TY_REF,NULL,or_unsaid(l,spelled(l,t+(mut?5:1)))); r->is_mut=mut; return r;
    }
    if (*t=='[') {
        size_t n=0; int depth=0;
        for (const char *c=t+1;c[n] && (depth || (c[n]!=';' && c[n]!=']'));n++) depth+=c[n]=='['?1:c[n]==']'?-1:0;
        return new_type(l,TY_ARRAY,NULL,or_unsaid(l,spelled(l,arena_strndup(l->a,t+1,n))));
    }
    for (int i=0;plain[i];i++) if (eq(t,plain[i])) return new_type(l,TY_NAMED,plain[i],NULL);
    NAMED(i,l->s->types,t) {
        Item *it=type_at(l->s,i);
        return it->generic_count?NULL:new_type(l,TY_NAMED,it->name,NULL);
    }
    static const char *const container[]={"Vec","Map","Option","Result",NULL};
    size_t n=strcspn(t,"<"),end=strlen(t);
    for (int i=0;t[n] && container[i];i++) if (strlen(container[i])==n && !strncmp(t,container[i],n)) {
        TypeExpr *r=new_type(l,TY_NAMED,container[i],NULL); r->args=arena_alloc(l->a,4*sizeof(*r->args));
        int depth=0; size_t from=n+1;
        for (size_t k=from;k<end && r->arg_count<4;k++) {
            if ((t[k]==',' || k+1==end) && !depth) { r->args[r->arg_count++]=or_unsaid(l,spelled(l,arena_strndup(l->a,t+from,k-from))); from=k+1; }
            else depth+=t[k]=='<'?1:t[k]=='>'?-1:0;
        }
        return r;
    }
    return NULL;
}
static TypeExpr *full_type(Lower *l,int id) {
    if (id<0) return NULL;
    MirLocal *v=&l->f->locals[id];
    if (v->full || l->f->ast_item->generic_count) return v->full;
    if (v->spelled!=v->type_name) { v->spelled=v->type_name; v->says=spelled(l,v->type_name); }  /* asked again and again */
    return v->says;
}
static bool complete(TypeExpr *t) {
    if (!t) return true;
    if (t->kind==TY_INFER || eq(t->name,"_") || eq(t->name,"Self") || !complete(t->inner)) return false;
    for (int i=0;i<t->arg_count;i++) if (!complete(t->args[i])) return false;
    return true;
}
/* Whether a value of this type is copied, not moved: 1 or 0, and -1 where that is not known. */
static int number_width(const char *t);
static int copied(Lower *l,const TypeExpr *t) {
    if (!t || t->kind==TY_INFER || eq(t->name,"_")) return -1;
    if (t->kind==TY_REF) return !t->is_mut;
    if (t->kind==TY_ARRAY) return copied(l,t->inner);
    if (t->kind==TY_TUPLE || eq(t->name,"Option") || eq(t->name,"Result")) {
        int all=t->kind==TY_TUPLE || t->arg_count?1:-1;
        for (int i=0;i<t->arg_count;i++) { int c=copied(l,t->args[i]); if (!c) return 0; if (c<0) all=-1; }
        return all;
    }
    if (t->kind!=TY_NAMED) return -1;
    if (number_width(t->name) || eq(t->name,"bool") || eq(t->name,"char") || eq(t->name,"()")) return 1;
    if (eq(t->name,"String") || eq(t->name,"Vec") || eq(t->name,"Map") || clack_is_sync_type(t->name)) return 0;
    NAMED(i,l->s->types,t->name) {
        Item *it=type_at(l->s,i);
        return it->is_copy && !linear(l->s,t) && only_one(l->s,t)!=1;
    }
    return -1;
}
static bool untold(const char *t) {
    while (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1;
    return !t || eq(t,"_") || eq(t,"!") || (*t>='A' && *t<='Z' && !t[1]);
}
/* The value of what never ends, as `panic!(..)`. Where paths meet the type checker may say so of all of them. */
static bool never(Lower *l,int id) { return eq(l->f->locals[id].type_name,"!") && !l->f->locals[id].full; }
/* What is not known of a type. A hole of nothing, as in `None` or `vec![]`, is filled by the first thing that goes there (fits). What a
 * library function returns has no reference in it. Every other hole is simply not known. */
static const char NOTHING[]="nothing yet";
static bool hole(const TypeExpr *t,const char *which) { return t && t->kind==TY_INFER && t->name==which; }
/* A value of this type is owed exactly one use, unless it is only looked at where it is. */
static void owes(Lower *l,int id) {
    if (id<0 || l->f->ast_item->generic_count) return;
    MirLocal *v=&l->f->locals[id];
    if (!v->peek && !v->view && linear(l->s,full_type(l,id))) { v->is_linear=true; v->is_copy=false; }
}
/* A copy read out of a place: nothing is owed for it until it is taken from there (take). */
static void peeked(Lower *l,int id) { l->f->locals[id].peek=true; l->f->locals[id].is_linear=false; }
static void typed(Lower *l,int id,TypeExpr *t) {
    if (id<0 || !t || l->f->ast_item->generic_count || l->f->locals[id].full) return;
    MirLocal *v=&l->f->locals[id];
    if ((hole(t,LIBRARY) || t->handed_out) && !untold(v->type_name)) return;  /* its name says more */
    v->full=t;
    Seen seen; seen_init(&seen,true,false,false);  /* one `&mut` is not handed out twice, whatever it is seen through */
    if (v->is_copy && untold(v->type_name) && !carries(t) && !copied(l,t) && !(v->view && !type_refs(l->s,t,&seen))) v->is_copy=false;
    owes(l,id);
}
static TypeExpr *or_nothing(Lower *l,TypeExpr *t) { return t?t:new_type(l,TY_INFER,NOTHING,NULL); }
Reach clack_reach_type(const TypeExpr *t) {
    bool mut=false;
    for (;t && t->kind==TY_REF;t=t->inner) { if (!t->is_mut) return REACH_SHARED; mut=true; }
    if (!t || (t->kind==TY_INFER && !hole(t,LIBRARY)) || eq(t->name,"_")) return REACH_UNKNOWN;
    return mut?REACH_MUT:REACH_OWNED;
}
Reach clack_reach(const Expr *e) {
    const char *t=e?e->resolved_type:NULL; bool mut=false;
    for (;t && *t=='&';t+=5) { if (strncmp(t,"&mut ",5)) return REACH_SHARED; mut=true; }
    Reach whole=clack_reach_type(e?e->full:NULL);
    if (whole!=REACH_UNKNOWN) return whole;
    return !t || eq(t,"_") || eq(t,"!")?REACH_UNKNOWN:mut?REACH_MUT:REACH_OWNED;
}
static TypeExpr *behind_refs(TypeExpr *t) { while (t && t->kind==TY_REF) t=t->inner; return t; }
/* The same for the outermost reference only: what a place holds, whatever that refers to. */
static Reach outermost(const TypeExpr *t,const char *said) {
    if (t && t->kind==TY_REF) return t->is_mut?REACH_MUT:REACH_SHARED;
    if (said && *said=='&') return strncmp(said,"&mut ",5)?REACH_SHARED:REACH_MUT;
    return (t && t->kind!=TY_INFER) || hole(t,LIBRARY) || (said && !untold(said))?REACH_OWNED:REACH_UNKNOWN;
}
static bool is_ref(Lower *l,int id) {
    Reach on=outermost(full_type(l,id),l->f->locals[id].type_name);
    return on==REACH_MUT || on==REACH_SHARED;
}
static bool maybe_ref(Lower *l,int id) {
    Reach on=clack_reach_type(full_type(l,id));
    return on==REACH_UNKNOWN?strchr("&_",*l->f->locals[id].type_name)!=NULL:on!=REACH_OWNED;
}
/* What this place holds cannot have a reference in it. False also when that is not known. */
static bool plain_value(Lower *l,int id) {
    if (l->f->locals[id].parts) return false;
    TypeExpr *t=full_type(l,id); Seen seen; seen_init(&seen,false,false,false);
    return t && !carries(t) && !type_refs(l->s,t,&seen);
}
/* A text that a pattern found behind a `&`: a reference to it in Rust, and what `as_str()` gives of it lasts as long as that. */
static bool text_seen(Lower *l,int id) { TypeExpr *t=l->f->locals[id].seen?full_type(l,id):NULL; return t && t->kind==TY_NAMED && eq(t->name,"String"); }
/* `&String`: nobody can take the text out of there, so what `*k` gives is still that reference. Of a `&&str` it is the `&str`, which may last longer. */
static bool text_behind(const TypeExpr *t) { return t && t->kind==TY_REF && !t->is_mut && t->inner && t->inner->kind==TY_NAMED && eq(t->inner->name,"String"); }
static bool text_taken(const Expr *star,const TypeExpr *of) {
    const Expr *on=star->rhs?star->rhs:star->lhs; const TypeExpr *said=on?on->known:NULL; bool twice=false;  /* a `&&str` goes by the name `&String` here and there */
    while (said && said->kind==TY_INFER && said->inner) said=said->inner;
    if (said && said->kind==TY_REF) { said=said->inner; while (said && said->kind==TY_INFER && said->inner) said=said->inner; twice=said && said->kind==TY_REF; }
    return text_behind(of) && !twice;
}
/* A part of a value seen through a reference is a reference to that part. */
static TypeExpr *part_of(Lower *l,TypeExpr *whole,TypeExpr *part) {
    if (!part || whole->kind!=TY_REF) return part;
    TypeExpr *r=new_type(l,TY_REF,NULL,part); r->is_mut=whole->is_mut; return r;
}
/* Whether the outermost reference is a `&`, so that nobody expects what is bound through it to be changed. */
static bool shared_first(Expr *over) { return outermost(over->full,ty(over))!=REACH_MUT; }
/* Whether a match or a loop over this binds copies: so it is, as code generation does it (lent_mut), when the type checker saw
 * a shared reference on the way. A reference into such a binding ends with the binding. */
static bool frozen_root(Lower *,Expr *);
static int local_named(Lower *,Expr *);
static bool binds_copies(Lower *l,Expr *over) {
    int id=over && over->kind==EXPR_IDENT?local_named(l,over):-1;
    return clack_reach(over)==REACH_SHARED || frozen_root(l,over) || (id>=0 && l->f->locals[id].claims);
}
/* serde_json::Value, which is indexed */
static bool json_type(Lower *l,TypeExpr *t) {
    if (!t || t->kind!=TY_NAMED || !t->name || strncmp(t->name,"Value",5)) return false;
    for (int i=0;i<l->s->enum_count;i++) { const Item *it=l->s->all_enums[i]; if (eq(it->name,t->name)) return eq(it->module,"serde_json") && eq(it->source_name,"Value"); }
    return false;
}
static TypeExpr *serde_named(Lower *l,const char *name) {
    for (int i=0;i<l->s->enum_count;i++) { Item *it=l->s->all_enums[i]; if (eq(it->module,"serde_json") && eq(it->source_name,name)) return new_type(l,TY_NAMED,it->name,NULL); }
    for (int i=0;i<l->s->struct_count;i++) { Item *it=l->s->all_structs[i]; if (eq(it->module,"serde_json") && eq(it->source_name,name)) return new_type(l,TY_NAMED,it->name,NULL); }
    return NULL;
}
/* What a function of serde_json gives. NULL where it is not known what it has to make. */
static TypeExpr *serde_result(Lower *l,Expr *e,const char *n) {
    size_t len=strlen(n); TypeExpr *made=NULL;
    if (eq(n,"put__") || eq(n,"part__") || eq(n,"begin__") || eq(n,"end__")) return container_of(l,"Result",new_type(l,TY_TUPLE,NULL,NULL),serde_named(l,"Error"));
    if (eq(n,"read__")) return e->made?container_of(l,"Result",e->made,serde_named(l,"Error")):NULL;
    if (len>2 && eq(n+len-2,"__")) return serde_named(l,"Value");
    if (!strncmp(n,"pointer",7)) {
        TypeExpr *to=new_type(l,TY_REF,NULL,serde_named(l,"Value")); to->is_mut=eq(n,"pointer_mut");
        return container_of(l,"Option",to,NULL);
    }
    if (!strncmp(n,"from_",5)) made=e->made;
    else if (eq(n,"to_value")) made=serde_named(l,"Value");
    else if (!strncmp(n,"to_string",9)) made=new_type(l,TY_NAMED,"String",NULL);
    else if (!strncmp(n,"to_vec",6)) made=container_of(l,"Vec",new_type(l,TY_NAMED,"u8",NULL),NULL);
    return made?container_of(l,"Result",made,serde_named(l,"Error")):NULL;
}
static TypeExpr *element_type(Lower *l,TypeExpr *t) {
    t=behind_refs(t);
    if (!t || hole(t,LIBRARY)) return plain_hole(l,t);
    if (t->kind==TY_ARRAY || t->kind==TY_SLICE) return t->inner;
    if (json_type(l,t)) return t;  /* `value["key"]` is one, too */
    if (t->kind==TY_NAMED && (eq(t->name,"String") || eq(t->name,"str") || eq(t->name,"Json"))) return new_type(l,TY_INFER,LIBRARY,NULL);
    if (t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result")) && t->arg_count) return element_type(l,t->args[0]);  /* unwrapped on the way */
    if (t->kind==TY_NAMED && eq(t->name,"Map") && t->arg_count==2) return t->args[1];
    return t->kind==TY_NAMED && eq(t->name,"Vec") && t->arg_count==1?t->args[0]:NULL;
}
static TypeExpr *field_type(Lower *l,TypeExpr *t,const char *field) {
    t=behind_refs(t);
    if (hole(t,LIBRARY)) return plain_hole(l,t);
    if (t && t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result"))) return t->arg_count?field_type(l,t->args[0],field):NULL;
    if (t && t->kind==TY_TUPLE && field && isdigit((unsigned char)*field)) { int i=atoi(field); return i<t->arg_count?t->args[i]:NULL; }
    if (t && t->kind==TY_NAMED) NAMED(i,l->s->types,t->name) {
        Item *it=struct_at(l->s,i);
        if (!it || it->generic_count) continue;
        for (int j=0;j<it->field_count;j++) if (eq(it->fields[j].name,field)) return it->fields[j].type;
        return NULL;
    }
    if (t && t->kind==TY_NAMED) {
        if (clack_named(&l->s->types,t->name)>=0) return NULL;
        if (clack_library_text_field(t,field)) return text_out(l);
        return new_type(l,TY_INFER,LIBRARY,NULL);
    }
    return NULL;
}
/* What the i-th part of a pattern matches in a value of this type. */
static TypeExpr *matched_type(Lower *l,TypeExpr *whole,Pattern *p,int i) {
    TypeExpr *t=behind_refs(whole);
    const char *n=p->variant?p->variant:p->name;
    for (const char *c=n;c && *c;c++) if (*c==':') n=c+1;
    if (p->kind==PAT_SLICE) {
        Pattern *part=p->subpats[i];
        bool rest=part->kind==PAT_REST || (part->kind==PAT_AT && part->subpats[0]->kind==PAT_REST);
        TypeExpr *each=element_type(l,whole);
        if (rest) return t && t->kind!=TY_INFER && each?part_of(l,whole,t->kind==TY_NAMED?t:new_type(l,TY_SLICE,NULL,each)):NULL;
        return each?part_of(l,whole,each):NULL;
    }
    if (p->kind==PAT_STRUCT) {
        TypeExpr *part=p->field_names?field_type(l,t,p->field_names[i]):NULL;
        return part?part_of(l,whole,part):NULL;
    }
    if (!t || hole(t,LIBRARY)) return own_text(t) && whole==t && (eq(n,"Some") || eq(n,"Ok"))?text_out(l):plain_hole(l,t);
    if (eq(t->name,"Json")) return t;
    if (t->kind==TY_TUPLE) return i<t->arg_count?part_of(l,whole,t->args[i]):NULL;
    if (t->kind!=TY_NAMED) return NULL;
    if ((eq(t->name,"Option") && eq(n,"Some")) || (eq(t->name,"Result") && eq(n,"Ok"))) return t->arg_count?part_of(l,whole,t->args[0]):NULL;
    if (eq(t->name,"Result") && eq(n,"Err")) return t->arg_count>1?part_of(l,whole,t->args[1]):NULL;
    for (int j=0;j<l->s->enum_count;j++) {
        Item *en=l->s->all_enums[j];
        if (!eq(en->name,t->name) || en->generic_count) continue;
        for (int k=0;k<en->variant_count;k++) {
            EnumVariant *v=&en->variants[k];
            if (!eq(v->name,n)) continue;
            if (i<v->tuple_count) return part_of(l,whole,v->tuple_types[i]);
            const char *f=p->field_names?p->field_names[i]:NULL;
            for (int m=0;f && m<v->struct_field_count;m++) if (eq(v->struct_fields[m].name,f)) return part_of(l,whole,v->struct_fields[m].type);
        }
    }
    return NULL;
}
/* Methods that give what an element holds and leave it where it is. There is only one of what holds a `&mut`, so of that they give a `&`. */
static bool lends_element(const char *n) { return eq(n,"get") || eq(n,"first") || eq(n,"last"); }
static TypeExpr *lent_element(Lower *l,TypeExpr *held) {
    if (sole(l->s,held)!=1) return held;
    return new_type(l,TY_REF,NULL,held->kind==TY_REF?held->inner:held);  /* the `&mut` itself only reads now */
}
/* Methods that take their receiver by value and give what it held. */
static bool consumes(const char *n) { return n && (!strncmp(n,"unwrap",6) || eq(n,"expect") || eq(n,"ok") || eq(n,"err") || eq(n,"into_iter")); }
bool clack_consumes(const char *n) { return consumes(n); }
/* What a method of the library's own types returns; NULL for those not listed. */
static TypeExpr *library_result(Lower *l,TypeExpr *on,const char *n) {
    static const char *const own[]={"len","is_empty","keys","remove","contains","contains_key","has","join","is_some","is_none","is_ok","is_err",NULL};
    TypeExpr *of=behind_refs(on);
    if (!of) return NULL;
    static const char *const texts[]={"trim","trim_start","trim_end","slice","as_str",NULL};
    if (of->text || (of->kind==TY_NAMED && (eq(of->name,"String") || eq(of->name,"str")))) {  /* a text of its own, and copied like the `&str` it is in Rust */
        for (int i=0;texts[i];i++) if (eq(n,texts[i])) { TypeExpr *t=new_type(l,TY_INFER,LIBRARY,NULL); t->text=true; return t; }
        if (of->text) return new_type(l,TY_INFER,LIBRARY,NULL);
    }
    static const char *const made[]={"replace","replacen","replace_once","to_uppercase","to_lowercase","to_ascii_uppercase","to_ascii_lowercase",NULL};
    if (of->kind==TY_NAMED && eq(of->name,"String")) for (int i=0;made[i];i++) if (eq(n,made[i])) return text_out(l);
    if (of->handed_out && on==of && ((!strncmp(n,"unwrap",6) && !eq(n,"unwrap_err")) || eq(n,"expect"))) return text_out(l);  /* `current_dir()` is the text already */
    if (own_text(of)) return on==of && ((!strncmp(n,"unwrap",6) && !eq(n,"unwrap_err")) || eq(n,"expect"))?text_out(l):plain_hole(l,of);
    if (of->library_owner && !eq(n,"clone") && !consumes(n)) return plain_hole(l,of);
    if (hole(of,LIBRARY) || (eq(of->name,"Json") && (eq(n,"get") || eq(n,"at") || !strncmp(n,"unwrap",6) || eq(n,"expect")))) return of;
    if (eq(of->name,"Vec") && (eq(n,"remove") || eq(n,"swap_remove"))) return element_type(l,of);
    if (eq(of->name,"Vec") && (eq(n,"join") || eq(n,"concat"))) { TypeExpr *one=behind_refs(element_type(l,of)); if (one && one->kind==TY_NAMED && (eq(one->name,"String") || eq(one->name,"str"))) return new_type(l,TY_NAMED,"String",NULL); }
    for (int i=0;own[i];i++) if (eq(n,own[i])) return new_type(l,TY_INFER,LIBRARY,NULL);
    if (eq(n,"clone") && of->in_list) return text_out(l);
    if (eq(n,"clone") || (eq(of->name,"Vec") && (eq(n,"slice") || eq(n,"alias__")))) return on->kind==TY_REF?on->inner:on;
    if (eq(n,"into_iter")) return on;
    if (eq(n,"iter") || eq(n,"iter_mut")) {  /* it refers to what it goes over, and `iter` only to read it */
        bool mut=eq(n,"iter_mut");
        if (on->kind==TY_REF && on->is_mut==mut) return on;
        TypeExpr *r=new_type(l,TY_REF,NULL,on->kind==TY_REF?on->inner:on); r->is_mut=mut; return r;
    }
    TypeExpr *t=behind_refs(on),*held=element_type(l,t);
    bool lent=lends_element(n);
    if (held && lent) { held=lent_element(l,held); if (held->handed_out) { held=text_out(l); held->in_list=true; } }
    if (eq(n,"pop") || lent) return held?container_of(l,"Option",held,NULL):NULL;
    Seen seen; seen_init(&seen,false,false,false);
    bool wrapped=t->kind==TY_NAMED && t->arg_count && (eq(t->name,"Option") || eq(t->name,"Result"));
    if (wrapped && eq(n,"unwrap_err")) return t->arg_count>1?t->args[1]:NULL;
    if (wrapped && (!strncmp(n,"unwrap",6) || eq(n,"expect"))) return t->args[0];
    return type_refs(l->s,t,&seen)?NULL:new_type(l,TY_INFER,LIBRARY,NULL);  /* made from what has no reference in it */
}
static bool dereference(const Expr *);
static int local_named(Lower *,Expr *);
/* ---- may a value of one type go where another is declared, as far as references go? ---- */
static bool holds(TypeExpr *t,const TypeExpr *part) {
    if (!t || t==part) return t!=NULL;
    for (int i=0;i<t->arg_count;i++) if (holds(t->args[i],part)) return true;
    return holds(t->inner,part);
}
static void fill(TypeExpr *nothing,TypeExpr *with) {
    bool plain=own_text(with);
    if (with && !holds(with,nothing)) *nothing=*with; else nothing->name=NULL;
    if (plain) { nothing->args=NULL; nothing->arg_count=0; }
}
/* Whether a type written like this says `&mut`; any `&`, where it must be the same exactly. */
static bool lends(TypeExpr *t,bool exact) {
    if (!t) return false;
    if ((t->kind==TY_REF && (exact || t->is_mut)) || lends(t->inner,exact)) return true;
    for (int i=0;i<t->arg_count;i++) if (lends(t->args[i],exact)) return true;
    return false;
}
/* 1 yes; 0 no, a `&` would become a `&mut` (or, where the place can be written through, the other way); -1 not known. */
static int fits(TypeExpr *want,TypeExpr *got,bool exact) {
    if (!want || want==got) return 1;
    if (hole(want,NOTHING)) { fill(want,got && got->kind==TY_INFER && !hole(got,LIBRARY)?NULL:got); return 1; }
    if (want->kind==TY_INFER || hole(got,LIBRARY)) return 1;
    if (hole(got,NOTHING)) { fill(got,want); return 1; }
    if (!got || got->kind==TY_INFER) return lends(want,exact)?-1:1;
    int need=0,have=0;
    for (TypeExpr *t=want;t && t->kind==TY_REF;t=t->inner) need++;
    for (TypeExpr *t=got;t && t->kind==TY_REF;t=t->inner) have++;
    if (!need && have) return clack_reach_type(got)==REACH_SHARED && lends(want,false)?0:fits(want,behind_refs(got),exact);  /* read, so copied */
    for (;have>need;have--,got=got->inner) if (want->is_mut && !got->is_mut) return 0;
    for (;need>have;need--) want=want->inner;  /* its address is taken (as_wanted) */
    if (need) {
        if (want->is_mut?!got->is_mut:exact && got->is_mut) return 0;
        return fits(want->inner,got->inner,exact || want->is_mut);
    }
    int all=1;
    bool lists=(want->kind==TY_ARRAY || want->kind==TY_SLICE) && (got->kind==TY_ARRAY || got->kind==TY_SLICE);
    if (lists) return fits(want->inner,got->inner,exact);
    if (want->kind!=got->kind || (want->kind==TY_NAMED && !eq(want->name,got->name))) return 1;  /* another error, reported elsewhere */
    for (int i=0;i<want->arg_count;i++) {
        int one=fits(want->args[i],i<got->arg_count?got->args[i]:NULL,exact);
        if (!one) return 0;
        if (one<0) all=-1;
    }
    return all;
}
static void refuse(Lower *l,Expr *e,bool known) {
    if (l->d->error_count) return;
    if (known) diag_add(l->d,DIAG_ERROR,"CL3008",e->span,"cannot be changed through a shared reference","This is reached through a `&`. A `&mut` needs a mutable reference all the way.");
    else diag_add(l->d,DIAG_ERROR,"CL3003",e->span,"it is not known here whether this is a `&` or a `&mut`","Give the value it comes from a name and a type: `let x: T = ..`.");
}
static void must_fit(Lower *l,TypeExpr *want,TypeExpr *got,Expr *e) {
    if (l->f->ast_item->generic_count || !e) return;
    int answer=fits(want,got,false);
    if (answer<=0) refuse(l,e,!answer);
}
/* The type of all elements of a list: with a `&` and a `&mut` in it, it is one of `&`. */
static TypeExpr *common_type(Lower *l,int *of,int count,Expr *e) {
    TypeExpr *all=full_type(l,of[0]);
    for (int i=1;i<count;i++) {
        TypeExpr *t=full_type(l,of[i]);
        if (all && t && all->kind==TY_REF && all->is_mut && t->kind==TY_REF && !t->is_mut && fits(t,all,false)==1) all=t;
        must_fit(l,all,t,e);
    }
    return all;
}
/* How a place is reached; `followed`: what it refers to is. */
static Reach on_the_way(Lower *l,Expr *place,bool followed) {
    Reach on=followed?clack_reach(place):REACH_OWNED;
    bool open=on==REACH_UNKNOWN;
    Expr *e=place;
    while (on!=REACH_SHARED && e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || dereference(e))) {
        bool star=dereference(e);
        e=star?operand(e):e->lhs?e->lhs:e->callee;
        on=clack_reach(e);
        if (star && (on==REACH_SHARED || on==REACH_UNKNOWN) && outermost(e->full,e->resolved_type)==REACH_MUT) on=REACH_MUT;  /* `*r` goes through one only: `*r = &x` of a `&mut &T` or `&mut _` changes the target */
        open|=on==REACH_UNKNOWN;
    }
    int root=local_named(l,e);
    return on==REACH_SHARED || (root>=0 && l->f->locals[root].frozen)?REACH_SHARED:open?REACH_UNKNOWN:REACH_MUT;
}
/* `place` is changed, or lent with `&mut`; `followed`: it is a method's receiver, so what it refers to is. No `&` may be on the way. */
static void changes(Lower *l,Expr *place,bool followed) {
    if (!place || l->f->ast_item->generic_count) return;
    Reach on=on_the_way(l,place,followed);
    if (on==REACH_SHARED) refuse(l,place,true);
    else if (on==REACH_UNKNOWN) refuse(l,place,false);
}
static int place_root(Lower *,Expr *,bool *);
static int behind_field(Lower *,Expr *);
/* `&mut v` of a variable, or a part of one, that was not made with `mut`. What the compiler writes itself has names of its own. */
static void never_mut(Lower *l,Expr *written,Expr *place) {
    bool through; int root=place_root(l,place,&through); if (root<0 || through || l->f->ast_item->generic_count || l->d->error_count) return;
    MirLocal *v=&l->f->locals[root]; TypeExpr *t=full_type(l,root);
    if (written->span.start==place->span.start && !written->in_place) return;  /* `v.iter_mut()` and the like: nobody wrote a `&mut` */
    if (v->is_mut || v->window || v->view || v->lent || v->pointer || v->keeps || is_ref(l,root) || !t || t->kind==TY_REF || t->kind==TY_INFER || (t->name && !strncmp(t->name,"refmut_",7)) || strpbrk(v->name,"'%") || strstr(v->name,"__") || behind_field(l,place)>0) return;
    if (!v->is_param && clack_not_mut(l->d,l->s->ss,l->a,place->span,"`&mut` of what is not `mut`",v->name,v->span)) return;
    diag_add(l->d,DIAG_ERROR,"CL3008",place->span,"`&mut` of what is not `mut`","Use let mut or a mutable reference.");
}
/* An option, a result or a tuple of what is copied is copied itself. */
static bool is_copied(Lower *l,int id) {
    MirLocal *v=&l->f->locals[id];
    if (v->is_copy || v->is_linear || l->f->ast_item->generic_count) return v->is_copy;
    TypeExpr *t=v->full;
    if (t && (t->kind==TY_TUPLE || t->kind==TY_ARRAY || eq(t->name,"Option") || eq(t->name,"Result")) && copied(l,t)==1) v->is_copy=true;
    return v->is_copy;
}
/* Whether a value of this type is copied in Rust, and is so because of a `&` in it. */
static bool copies_a_ref(Lower *l,const TypeExpr *t,bool *ref) {
    while (t && t->kind==TY_INFER && t->inner) t=t->inner;
    if (!t) return false;
    if (t->kind==TY_REF) { *ref=true; return !t->is_mut; }
    if (t->kind==TY_ARRAY) return copies_a_ref(l,t->inner,ref);
    if (t->kind!=TY_TUPLE && !((eq(t->name,"Option") || eq(t->name,"Result")) && t->arg_count)) return copied(l,t)==1;
    for (int i=0;i<t->arg_count;i++) if (!copies_a_ref(l,t->args[i],ref)) return false;
    return true;
}
/* A name that is a `&` in Rust, or an option or a tuple of some, whatever stands for it here: `let t = s.trim_matches(..)` has a text of its
 * own, and `t` can still be used as often as one likes. */
static bool names_shared(Lower *l,int src,const Expr *e) {
    if (!e || (e->kind!=EXPR_IDENT && e->kind!=EXPR_PATH) || !e->known || local_named(l,(Expr *)e)!=src) return false;
    bool ref=false; return copies_a_ref(l,e->known,&ref) && ref;
}
static void transfer(Lower *l,int dst,int src,Expr *e) {
    if (!open_block(l) || src<0) return;
    is_copied(l,src);
    MirLocal *v=&l->f->locals[src];
    if (!v->is_copy && !v->is_linear && names_shared(l,src,e)) v->is_copy=true;
    if (v->only_looked && !v->is_copy && !l->d->error_count) diag_add(l->d,DIAG_ERROR,"CL4003",e?e->span:v->span,"the condition of an arm cannot take what its pattern names","Another arm may still need it. Give it a reference or a clone.");
    if (dst>=0 && !l->f->locals[dst].refs) l->f->locals[dst].refs=v->refs;
    if (dst>=0 && v->view && v->is_copy) l->f->locals[dst].view=true;
    if (dst>=0 && v->frozen) l->f->locals[dst].frozen=true;
    if (dst>=0 && v->lent && v->view) l->f->locals[dst].lent=true;
    if (dst>=0 && (v->window || v->keeps) && !v->taken_out && *l->f->locals[dst].name=='%') l->f->locals[dst].keeps=true;
    if (dst>=0 && !never(l,src) && !l->f->ast_item->generic_count) {
        TypeExpr *from=full_type(l,src); bool open=untold(l->f->locals[dst].type_name);
        if (l->f->locals[dst].full) must_fit(l,l->f->locals[dst].full,from,e);
        typed(l,dst,v->full?v->full:open?or_unsaid(l,from):NULL);  /* where several paths meet, what one leaves open stays open */
    }
    if (dst>=0 && v->is_linear) {
        l->f->locals[dst].is_linear=true;
        l->f->locals[dst].is_copy=false;
    }
    if (v->in_place && !v->is_copy) {  /* the variable of who waits for this arm, which has not given it away */
        TypeExpr *is=v->full; bool counted=is && is->kind==TY_NAMED && is->name && (eq(is->name,"JoinHandle") || clack_is_sync_type(is->name));  /* what `.await` is written after */
        if (!counted && !l->d->error_count) diag_add(l->d,DIAG_ERROR,"CL4004",e?e->span:v->span,"an arm of join! or select! cannot take this out of the function around it","Write `async move { .. }`, or give it a clone.");
        emit(l,MIR_ASSIGN,dst,src,-1,e); return;
    }
    emit(l,v->is_copy?MIR_ASSIGN:MIR_MOVE,dst,src,-1,e);
}
static void cleanup(Lower *l,Scope *until,int keep,Expr *e) {
    if (!open_block(l)) return;
    for (Scope *sc=l->scope;sc && sc!=until;sc=sc->prev)
        if (sc->id!=keep) emit(l,MIR_DROP,-1,sc->id,-1,e)->str_val="scope_end";
}
static void left_early(Lower *l,Expr *e) {
    if (!l->d->error_count) diag_add(l->d,DIAG_ERROR,"CL4001",e?e->span:l->f->ast_item->span,"a loop over linear values cannot be left early","The values that are left would never be used.");
}
static void finish(Lower *l,int value,Expr *e) {
    if (!open_block(l)) return;
    Item *f=l->f->ast_item;
    for (Loop *in=l->loop;in;in=in->outer) if (in->owes) left_early(l,e);
    for (int i=0;i<f->ensures_count;i++) emit(l,MIR_ENSURE,-1,value,-1,f->ensures_clauses[i]);
    cleanup(l,NULL,value,e);
    MirBlock *b=&l->f->blocks[l->b]; b->term=TERM_RETURN; b->ret_local=value;
}
typedef struct { Span at[16]; int n; } Lasting;
static bool unnamed_between(Lower *,int,int,int,const Lasting *,Expr *);
/* The value of a closure's body, given early. */
static void finish_here(Lower *l,int value,Expr *e,bool early) {
    if (!open_block(l)) return;
    for (Loop *in=l->loop;in;in=in->outer) if (in->owes) left_early(l,e);
    Here *h=l->here;
    if (value>=0) transfer(l,h->dst,value,e); else emit(l,MIR_NOP,h->dst,-1,-1,e);
    int end=l->f->local_count;  /* what has a name and what has none, the newest first */
    for (Scope *sc=l->scope;sc && sc!=h->scope;sc=sc->prev) {
        if (early && sc->id<end && sc->id>=h->first) { unnamed_between(l,sc->id+1,end,h->dst,NULL,e); end=sc->id; }
        emit(l,MIR_DROP,-1,sc->id,-1,e)->str_val="scope_end";
    }
    if (early) unnamed_between(l,h->first,end,h->dst,NULL,e);
    jump(l,h->end);
}
static const TypeExpr *found_out(const TypeExpr *t);
static int refs_deep(const TypeExpr *t) { int n=0; for (;t;t=t->inner) if (t->kind==TY_REF) n++; else if (t->kind!=TY_INFER) return n; return -1; }
/* The name of a loop or a pattern that stands for the place behind a `&`: a `&` to that place is the name itself in Rust. Where one more is
 * asked for, `&n` refers to the name, which is gone sooner than the place. */
static bool of_the_name(Lower *l,int id,const TypeExpr *want) { int is=refs_deep(full_type(l,id)); return is>=0 && refs_deep(want)>is+1; }
static int lower(Lower *,Expr *);
static int lower_task(Lower *,Expr *);
static void task_type(Lower *,Expr *,int);
static int lower_value(Lower *,Expr *,TypeExpr *);
static Expr *lend(Lower *,Expr *);
static Expr *reborrow(Lower *,Expr *,bool);
static Expr *as_wanted(Lower *,Expr *,TypeExpr *);
static char *place_said(Lower *,Expr *);
static int lower_any(Lower *,Expr *);
static char *numbered(Lower *,int);
static bool library_method(Lower *,Expr *,const char *);
static char *first_field(Expr *);
static char *field_path(Lower *,Expr *);
static TypeExpr *place_type(Lower *,Expr *);
/* A name for a part of what a `&` refers to. A `&mut` in there only reads now, and nothing with one inside can be changed or given away. */
static void seen_through(Lower *l,int id,TypeExpr *part,Expr *over) {
    MirLocal *v=&l->f->locals[id]; Seen seen; seen_init(&seen,true,false,false);
    v->view=true; v->frozen=!shared_first(over);
    if (part && part->kind==TY_REF && part->is_mut) { TypeExpr *r=new_type(l,TY_REF,NULL,part->inner); part=r; v->lent=true; }
    else if (part && part->kind!=TY_INFER && type_refs(l->s,part,&seen)) v->frozen=v->lent=true;
    if (part && part->kind!=TY_REF && linear(l->s,part)) v->frozen=true;
    typed(l,id,part);
}
/* ---- the rule for what holds a `&mut` ----
 * There is one of it. Reading it out of a place takes it from there, whatever is around the place: a variable is empty afterwards, and so is
 * a field of a variable. Nothing is taken out of what is behind a reference, or out of an element: that is refused. Every expression whose
 * value goes somewhere is lowered by `lower_value`, and `take` is the only place where a value leaves another. */
typedef enum { WHOLE, PART_OF, HELD_FAST } Way;
/* How the value of a place can leave it, and the variable that place is in (-1 for one without a name, which nobody can read again). */
static Way way_out(Lower *l,Expr *e,int *root) {
    Way way=WHOLE;
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || dereference(e))) {
        Expr *of=dereference(e)?operand(e):e->lhs?e->lhs:e->callee;
        TypeExpr *t=of && of->full?of->full:place_type(l,of);
        if (e->kind==EXPR_INDEX || (t?t->kind==TY_REF:*ty(of)=='&')) way=HELD_FAST;
        else if (way==WHOLE && e->kind==EXPR_FIELD) way=PART_OF;
        e=of;
    }
    *root=local_named(l,e);
    return *root>=0 && l->f->locals[*root].frozen?HELD_FAST:way;
}
static bool frozen_root(Lower *l,Expr *e) {
    int root; way_out(l,e,&root);
    return root>=0 && l->f->locals[root].frozen && clack_reach(e)!=REACH_MUT;
}
static void too_late(DiagList *d,Late *late) {
    if (!late->at || d->error_count) return;
    if (!late->known) diag_add(d,DIAG_ERROR,"CL3003",late->at->span,"it is not known here whether this holds a `&mut`, so it cannot be taken out","Give the value it comes from a name and a type: `let x: T = ..`.");
    else if (late->linear) diag_add(d,DIAG_ERROR,"CL3008",late->at->span,"a linear value cannot be taken out of here","It is behind a reference or in an element, and it is used exactly once. Lend it (`&x`), or take the whole it is in.");
    else if (late->clone) diag_add(d,DIAG_ERROR,"CL3008",late->at->span,"what holds a `&mut` cannot be cloned","There may be only one `&mut` to a thing. Lend the value (`&x` or `&mut x`) or give it away.");
    else diag_add(d,DIAG_ERROR,"CL3008",late->at->span,"what is or holds a `&mut` cannot be taken out of here","It is behind a reference or in an element, and there may be only one of it. Match on it (`match &mut x { .. }`), lend it (`&mut *x`), or take the whole it is in.");
}
static void held_fast(Late *late,Expr *e,bool known) { if (!late->at) late->at=e,late->known=known,late->clone=late->linear=false; }  /* the rest of it, the tasks, stays */
static void kept_linear(Late *late,Expr *e) { if (!late->at) late->at=e,late->known=late->linear=true,late->clone=false; }
/* x is the value of e and goes somewhere: to a name or the like, to the names in a pattern, or to a loop that hands out its elements.
 * What is returned is that value on its own. */
typedef enum { TO_A_NAME, TO_A_PATTERN, TO_A_LOOP } Taker;
/* A part of a variable that goes for good when it is taken, as there is something with a `drop` in it. */
static bool drops_out(Lower *l,Expr *e,TypeExpr *t) {
    int root=-1; Seen seen; seen_init(&seen,false,false,false);
    return e->kind==EXPR_FIELD && way_out(l,e,&root)==PART_OF && root>=0 && !is_ref(l,root) && has_drop(l->s,t,&seen);
}
static int take(Lower *l,int x,Expr *e,Taker to) {
    if (x<0 || !e || !open_block(l) || l->f->ast_item->generic_count) return x;
    if (!(local_named(l,e)>=0 || e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || dereference(e))) return x;
    TypeExpr *t=full_type(l,x);
    int one=sole(l->s,t),root,value=x,seen=dereference(e)?local_named(l,operand(e)):-1;
    bool once=linear(l->s,t);
    /* A name for a `&mut T` seen through a `&` is a `&T` here, and `*` of it is still that `&mut`. */
    if (seen>=0 && l->f->locals[seen].lent && is_ref(l,seen) && !l->f->locals[x].is_copy) held_fast(l->late,e,true);
    bool drops=false;
    if (one<=0 && to==TO_A_NAME && drops_out(l,e,t)) { way_out(l,e,&root); one=drops=true; }
    if (!one || never(l,x)) return x;
    Way way=way_out(l,e,&root);
    if (way==WHOLE && root>=0) {
        value=local(l,NULL,"_",e->span,false,false);
        if (one>0 && (to!=TO_A_LOOP || once)) { transfer(l,value,x,e); return value; }
        l->f->locals[value].refs=l->f->locals[x].refs; l->f->locals[value].view=l->f->locals[x].view; l->f->locals[value].is_linear=l->f->locals[x].is_linear;
        typed(l,value,t);
        emit(l,MIR_ASSIGN,value,x,-1,e);
    }
    if (one>0 && way==HELD_FAST) {
        bool through,shared=on_the_way(l,e,false)==REACH_SHARED; root=place_root(l,e,&through);
        if (once) kept_linear(l->late,e);
        else if (to!=TO_A_PATTERN || shared || root<0) held_fast(l->late,e,true);  /* a pattern only borrows: `match h.o` is `match &mut h.o` here */
        if (shared) too_late(l->d,l->late);
        if (root<0) return x;
        Expr *ref=arena_alloc(l->a,sizeof(*ref)); memset(ref,0,sizeof(*ref));
        ref->kind=EXPR_UNARY; ref->op=TOK_AMP; ref->is_mut_ref=true; ref->span=e->span; ref->rhs=e; ref->resolved_type="&mut _";
        int lent=local(l,NULL,"&mut _",e->span,false,false); value=local(l,NULL,"_",e->span,false,false);
        MirInst *b=emit(l,MIR_BORROW_MUT,lent,root,-1,ref);
        b->bin_op=through || is_ref(l,root) || behind_field(l,e)>0?TOK_STAR:TOK_AMP; b->part=first_field(e);
        emit(l,MIR_NOP,value,lent,-1,e)->str_val="project";
        typed(l,value,t);
        return value;
    }
    if (root>=0 || way==HELD_FAST) {
        MirInst *out=emit(l,MIR_NOP,-1,root,value,e);
        out->str_val="take"; out->int_val=way; out->part=way!=PART_OF?NULL:drops?field_path(l,e):first_field(e);
    }
    if (once && way!=WHOLE) { l->f->locals[value].peek=false; owes(l,value); }  /* it is on its own now */
    if (once && way==HELD_FAST) kept_linear(l->late,e);
    return value;
}
/* The receiver of a method that takes it by value. What it refers to cannot leave through the reference. */
static int take_receiver(Lower *l,int x,Expr *e) {
    TypeExpr *t=full_type(l,x);
    if (x>=0 && t && t->kind==TY_REF) {
        int one=sole(l->s,behind_refs(t));
        if (one>0 && !l->f->ast_item->generic_count) { if (linear(l->s,behind_refs(t))) kept_linear(l->late,e); else held_fast(l->late,e,true); }
        return x;
    }
    return take(l,x,e,TO_A_NAME);
}
/* Where a reference is wanted, naming a `&mut T` lends it (`&mut *x` or `&*x`), as in Rust. */
static Expr *lent_as(Lower *l,Expr *e,TypeExpr *want) {
    bool through;
    if (!e || !want || want->kind!=TY_REF || place_root(l,e,&through)<0 || strncmp(place_said(l,e),"&mut ",5)) return e;
    return reborrow(l,e,want->is_mut);
}
/* What a loop over `&list` or a match on `&x` gives a name to is a `&` in Rust, and a view here. Where such a name with a `&mut` in it goes
 * somewhere of no declared type, that is `&name`, for code generation too. */
static void view_lent(Lower *l,Expr *e,TypeExpr *want) {
    int id=e && e->kind==EXPR_IDENT && !want?local_named(l,e):-1;
    if (id<0 || !l->f->locals[id].frozen || is_ref(l,id) || only_one(l->s,full_type(l,id))!=1) return;
    Expr *of=arena_alloc(l->a,sizeof(*of)); *of=*e;
    char *said=typename_of(l,full_type(l,id)); size_t n=strlen(said)+2;
    memset(e,0,sizeof(*e)); e->kind=EXPR_UNARY; e->op=TOK_AMP; e->rhs=of; e->span=of->span;
    e->resolved_type=arena_alloc(l->a,n); snprintf(e->resolved_type,n,"&%s",said);
}
/* Whether `x[a..b]` is a part of a text, and not of a list. */
static bool of_text(Expr *part,const char *type) {
    Expr *of=part->callee; TypeExpr *t=of?behind_refs(of->full):NULL;
    const char *said=of && !t?ty(of):NULL;
    while (said && *said=='&') said+=!strncmp(said,"&mut ",5)?5:1;
    return eq(type,"String") || (t && t->text) || (t?t->kind==TY_NAMED && (eq(t->name,"String") || eq(t->name,"str")):eq(said,"String") || eq(said,"str"));
}
static bool names_local(void *at,const Expr *e) { return local_named(at,(Expr *)e)>=0; }
/* `&mut X` of a constant, or `&X` of one that can be changed behind a `&`, is to a new value each time. */
static bool changed_constant(Lower *l,Expr *e,bool mut) {
    for (int i=0;i<l->s->const_count;i++) { Item *c=l->s->all_consts[i]; if (c->kind==ITEM_CONST && c->value_type && eq(c->name,name(e))) return mut || !clack_type_lasts(l->s,c->value_type); }
    return false;
}
/* Whether a loop over this goes through data of the program itself: a constant that is a `&[T]`, or a `&` to a constant or a `static`. */
static bool program_data(Lower *l,const Expr *e) {
    bool lent=false;
    for (;e;e=e->lhs?e->lhs:e->rhs?e->rhs:e->callee) {
        if (e->kind==EXPR_METHOD_CALL && !e->arg_count && (eq(e->method_name,"iter") || eq(e->method_name,"as_slice"))) { lent=true; continue; }
        if (e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref) { lent=true; continue; }
        if (e->kind!=EXPR_FIELD) break;
    }
    if (!e || (e->kind!=EXPR_IDENT && e->kind!=EXPR_PATH) || (e->path_len<2 && !e->names_item && names_local(l,e))) return false;
    const char *n=name((Expr *)e),*at=n?strrchr(n,':'):NULL; if (at) n=at+1;
    for (int i=0;n && i<l->s->const_count;i++) {
        Item *c=l->s->all_consts[i]; if (!c->value_type || !eq(c->name,n)) continue;
        if (c->is_mut_static || c->per_thread) return false;
        return (lent || c->value_type->kind==TY_REF) && (c->kind==ITEM_STATIC || clack_type_lasts(l->s,c->value_type));
    }
    return false;
}
/* `&f()`: a value without a name lasts as long as the block it is made in, and no reference to it any longer. */
static int kept_here(Lower *l,int x,Expr *e) {
    if (x<0 || !open_block(l) || l->f->ast_item->generic_count) return x;
    int kept=local(l,"%kept",l->f->locals[x].type_name,e->span,true,false);
    transfer(l,kept,x,e);
    return kept;
}
/* The room a number type has, 0 for any other type. */
static int number_width(const char *t) {
    if (!t || !*t || !strchr("iuf",*t) || !strchr("s1368",t[1])) return 0;
    if (!strcmp(t+1,"size")) return *t=='f'?0:64;
    static const char *const widths[]={"8","16","32","64","128",NULL};
    for (int i=*t=='f'?2:0;widths[i];i++) if (!strcmp(t+1,widths[i])) return atoi(t+1);
    return 0;
}
/* The value of a sum of literals, as far as it is one and stays within 64 bits. */
static bool literal_value(Expr *e,int64_t *n) {
    int64_t a,b;
    if (!e) return false;
    if (e->kind==EXPR_INT) { *n=e->int_val; return *n>=0; }
    if (e->kind==EXPR_UNARY && e->op==TOK_MINUS) {
        if (operand(e) && operand(e)->kind==EXPR_INT && operand(e)->int_val==INT64_MIN) { *n=INT64_MIN; return true; }  /* `-9223372036854775808` */
        return literal_value(operand(e),&a) && !__builtin_sub_overflow((int64_t)0,a,n);
    }
    if (e->kind!=EXPR_BINARY || !literal_value(e->lhs,&a) || !literal_value(e->rhs,&b)) return false;
    return e->op==TOK_PLUS?!__builtin_add_overflow(a,b,n):e->op==TOK_MINUS?!__builtin_sub_overflow(a,b,n):e->op==TOK_STAR && !__builtin_mul_overflow(a,b,n);
}
/* Whether a literal past the middle of u64 is in this sum. It is held as a negative number, and too large for any type but u64. */
static bool past_middle(Expr *e) {
    if (!e) return false;
    if (e->kind==EXPR_INT) return e->int_val<0;
    if (e->kind==EXPR_UNARY && e->op==TOK_MINUS) return past_middle(operand(e)) && !(operand(e)->kind==EXPR_INT && operand(e)->int_val==INT64_MIN);
    return e->kind==EXPR_BINARY && (past_middle(e->lhs) || (e->op!=TOK_SHL && e->op!=TOK_SHR && past_middle(e->rhs)));
}
/* A whole number that a float of this width holds exactly. */
static bool held_exactly(int64_t n,int room) {
    if (n>INT64_MAX/2 || n<INT64_MIN/2) return false;
    return room==32?(int64_t)(float)n==n:(int64_t)(double)n==n;
}
/* A number that goes into a list, a map, an option or a variant keeps its value. The type checker does not know what these hold; code
 * generation would cut off what does not fit, without a word. Types of one width are left as they are. */
static void keeps_value(Lower *l,TypeExpr *want,Expr *e) {
    if (e && want && want->kind==TY_REF && !want->is_mut && want->inner && want->inner->kind==TY_NAMED && number_width(want->inner->name)) {  /* `&300` */
        if ((e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) && e->tail_expr) keeps_value(l,want,e->tail_expr);
        else if (e->kind==EXPR_IF && e->else_branch) { keeps_value(l,want,e->then_branch); keeps_value(l,want,e->else_branch); }
        else if (e->kind==EXPR_MATCH) for (int i=0;i<e->arm_count;i++) keeps_value(l,want,e->arms[i].body);
        else if (e->kind==EXPR_UNARY && e->op==TOK_AMP && literal_value(operand(e),&(int64_t){0})) keeps_value(l,want->inner,operand(e));
        return;
    }
    int room=want && want->kind==TY_NAMED?number_width(want->name):0; int64_t n;
    if (!room || !e || l->d->error_count) return;
    bool block=(e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) && e->tail_expr;
    if (block || e->kind==EXPR_MATCH || (e->kind==EXPR_IF && e->then_branch && e->else_branch)) {  /* every way through it gives a value */
        if (block) keeps_value(l,want,e->tail_expr);
        else if (e->kind==EXPR_IF) { keeps_value(l,want,e->then_branch); keeps_value(l,want,e->else_branch); }
        else for (int i=0;i<e->arm_count;i++) keeps_value(l,want,e->arms[i].body);
        if (number_width(ty(e))) e->resolved_type=want->name;
        return;
    }
    char *got=ty(e);
    if (untold(got) && e->full && e->full->kind==TY_NAMED && e->full->name) got=e->full->name;
    int have=number_width(got); bool whole=*want->name!='f',real=*got=='f';
    if (!have) return;
    if (e->kind==EXPR_INT && e->num_suffix && number_width(e->num_suffix) && !eq(e->num_suffix,want->name)) {  /* `300u8` is wrong by itself */
        TypeExpr own=*want; own.name=arena_strndup(l->a,e->num_suffix,strlen(e->num_suffix)); Expr plain=*e; plain.num_suffix=NULL; keeps_value(l,&own,&plain);
        if (l->d->error_count) return;
    }
    if (!real && past_middle(e)) {
        if (*want->name!='u' || room<64) diag_add(l->d,DIAG_ERROR,"CL3003",e->span,"integer literal outside target type range",want->name);
        return;
    }
    if (whole && literal_value(e,&n)) {
        Expr plain=*e; plain.kind=EXPR_INT; plain.num_suffix=NULL; plain.int_val=n;
        Expr at=plain;
        if (n<0 && e->kind!=EXPR_INT) { if (n!=INT64_MIN) plain.int_val=-n; at.kind=EXPR_UNARY; at.op=TOK_MINUS; at.lhs=NULL; at.rhs=&plain; }
        if (n!=INT64_MIN) clack_check_type(l->a,l->d,&at,want->name,got);
        else if (*want->name=='u' || room<64) diag_add(l->d,DIAG_ERROR,"CL3003",e->span,"integer literal outside target type range",want->name);
        return;
    }
    if (e->kind==EXPR_BINARY && have>room && !real && whole) { keeps_value(l,want,e->lhs); if (e->op!=TOK_SHL && e->op!=TOK_SHR) keeps_value(l,want,e->rhs); return; }
    /* A negative number has no place in an unsigned type, and the upper half of an unsigned one none in a signed type as wide. */
    bool sign=whole && !real && *want->name!=*got && (have==room?room!=64:have<room && *want->name=='u');
    bool rounded=!whole && !real && have>(room==32?16:32) && !(literal_value(e,&n) && held_exactly(n,room));  /* f32 holds whole numbers up to 2^24, f64 up to 2^53 */
    if (whole?real || have>room || sign:real?have>room:rounded) clack_check_type(l->a,l->d,e,want->name,got);
}
/* `let s: &T = v.get(i).unwrap()`: a reference to the element itself, and not to a copy that ends with its block. */
static void place_asked(Expr *e,TypeExpr *want) {
    if (!want || want->kind!=TY_REF || want->is_mut || !want->inner || eq(want->inner->name,"str") || want->inner->kind==TY_REF || want->inner->kind==TY_DYN || want->inner->kind==TY_SLICE) return;
    while (e && (e->kind==EXPR_TRY || (e->kind==EXPR_METHOD_CALL && (eq(name(e),"unwrap") || eq(name(e),"expect") || eq(name(e),"unwrap_or"))))) e=e->callee?e->callee:e->lhs;
    if (e && e->kind==EXPR_METHOD_CALL && lends_element(name(e))) e->wants_place=true;
}
/* The value of an expression that goes somewhere: to a name, an argument, a receiver taken by value, a result, a part of something. */
static const TypeExpr *is_type(const TypeExpr *t) { while (t && t->kind==TY_INFER && t->inner) t=t->inner; return t; }
static bool refers(const TypeExpr *t) { t=is_type(t); return t && t->kind==TY_REF; }
static bool twice_ref(const TypeExpr *t) { return refers(t) && refers(is_type(t)->inner); }
static int lower_value(Lower *l,Expr *e,TypeExpr *want) {
    if (want && twice_ref(want) && e && e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref && operand(e) && operand(e)->kind==EXPR_IDENT && operand(e)->path_len<2 && refers(operand(e)->known)) e->lends_name=true;
    view_lent(l,e,want); place_asked(e,want);
    e=lent_as(l,as_wanted(l,e,want),want);
    l->want=want; int x=lower(l,e); l->want=NULL;
    if (x<0 || !open_block(l)) return x;
    TypeExpr *t=full_type(l,x);
    bool through;
    if (want && want->kind==TY_REF && !(want->inner && eq(want->inner->name,"str")) && !never(l,x) && !l->f->ast_item->generic_count && !is_ref(l,x) &&
        e->kind!=EXPR_IDENT && e->kind!=EXPR_PATH && place_root(l,e,&through)<0) {  /* code generation takes the address of the value */
        Expr *ref=arena_alloc(l->a,sizeof(*ref)); memset(ref,0,sizeof(*ref));
        ref->kind=EXPR_UNARY; ref->op=TOK_AMP; ref->is_mut_ref=want->is_mut; ref->rhs=e; ref->span=e->span; ref->resolved_type=want->is_mut?"&mut _":"&_";
        l->done=e; l->done_x=x; x=lower(l,ref);
        if (x<0 || !open_block(l)) return x;
        t=full_type(l,x);
    }
    if (want && t && want->kind!=TY_REF && t->kind==TY_REF && sole(l->s,want)==1) held_fast(l->late,e,true);  /* `h: H = r` would copy `*r` */
    else if (want && !never(l,x)) { must_fit(l,want,t,e); keeps_value(l,want,e); }
    return take(l,x,e,TO_A_NAME);
}
/* Whether a pattern gives a name to something there is only one of, and so takes the value apart. */
static bool names_variant(Lower *l,const char *type,const char *n) {
    if (eq(n,"None")) return true;
    if (!type) return clack_named(&l->s->variants,n)>=0;
    NAMED(j,l->s->types,type) for (int k=0;enum_at(l->s,j) && k<enum_at(l->s,j)->variant_count;k++) if (eq(enum_at(l->s,j)->variants[k].name,n)) return true;
    return false;
}
static bool binds_out(Lower *l,Pattern *p,TypeExpr *whole) {
    if (!p || p->kind==PAT_OR || p->kind==PAT_SLICE) return false;
    if (p->kind==PAT_REF) return binds_out(l,p->subpats[0],behind_refs(whole));
    if (p->kind==PAT_AT && sole(l->s,whole)) return true;
    if (p->kind==PAT_IDENT && !p->sub_count) return !names_variant(l,whole && whole->kind==TY_NAMED?whole->name:NULL,p->name) && sole(l->s,whole);
    for (int i=0;i<p->sub_count;i++) if (binds_out(l,p->subpats[i],whole?matched_type(l,whole,p,i):NULL)) return true;
    return false;
}
/* Whether the case `n` of this type has something linear in it. Also true where `n` is no case of it. */
static bool case_owes(Lower *l,TypeExpr *t,const char *n) {
    t=behind_refs(t);
    if (!t || !n || t->kind!=TY_NAMED) return true;
    for (const char *c=n;*c;c++) if (*c==':') n=c+1;
    if (eq(t->name,"Option")) return eq(n,"None")?false:!eq(n,"Some") || (t->arg_count && linear(l->s,t->args[0]));
    if (eq(t->name,"Result")) return eq(n,"Ok")?t->arg_count && linear(l->s,t->args[0]):!eq(n,"Err") || (t->arg_count>1 && linear(l->s,t->args[1]));
    NAMED(i,l->s->types,t->name) for (int k=0;enum_at(l->s,i) && k<enum_at(l->s,i)->variant_count;k++) {
        EnumVariant *v=&enum_at(l->s,i)->variants[k];
        if (!eq(v->name,n)) continue;
        for (int j=0;j<v->tuple_count;j++) if (linear(l->s,v->tuple_types[j])) return true;
        for (int j=0;j<v->struct_field_count;j++) if (linear(l->s,v->struct_fields[j].type)) return true;
        return false;
    }
    return true;
}
static bool whole_pattern(const Pattern *p) {
    if (!p || (p->kind!=PAT_WILDCARD && p->kind!=PAT_IDENT && p->kind!=PAT_TUPLE && p->kind!=PAT_STRUCT && p->kind!=PAT_AT)) return false;
    if (p->kind==PAT_IDENT && p->name && *p->name>='A' && *p->name<='Z') return false;  /* `Some(None)` */
    for (int i=0;i<p->sub_count;i++) if (!whole_pattern(p->subpats[i])) return false;
    return true;
}
/* Whether an arm before this one already took every case that has something linear in it. */
static bool owing_taken(Lower *l,TypeExpr *t,Expr *m,int arm) {
    t=behind_refs(t);
    if (!t || t->kind!=TY_NAMED) return false;
    const char *two[2]={eq(t->name,"Option")?"Some":"Ok",eq(t->name,"Option")?"None":"Err"};
    Item *en=NULL;
    if (!eq(t->name,"Option") && !eq(t->name,"Result")) {
        NAMED(i,l->s->types,t->name) en=enum_at(l->s,i);
        if (!en || en->is_linear) return false;
    }
    for (int k=0;k<(en?en->variant_count:2);k++) {
        const char *n=en?en->variants[k].name:two[k];
        if (!case_owes(l,t,n)) continue;
        bool taken=false;
        for (int i=0;i<arm && !taken;i++) {
            Pattern *p=m->arms[i].pat;
            const char *is=p?(p->variant?p->variant:p->name):NULL;
            for (const char *c=is;c && *c;c++) if (*c==':') is=c+1;
            if (m->arms[i].guard || !eq(is,n)) continue;
            taken=true;
            for (int j=0;j<p->sub_count;j++) taken&=whole_pattern(p->subpats[j]);
        }
        if (!taken) return false;
    }
    return true;
}
/* Whether a pattern gives a name to something linear: then what it matches is taken apart. */
static bool names_linear(Lower *l,Pattern *p,TypeExpr *t) {
    if (!p || !linear(l->s,t) || p->kind==PAT_WILDCARD || p->kind==PAT_REST || p->kind==PAT_OR) return false;
    if (p->kind==PAT_AT) return true;
    if (p->kind==PAT_IDENT && !p->sub_count) return !names_variant(l,t->kind==TY_NAMED?t->name:NULL,p->name);
    for (int i=0;i<p->sub_count;i++) if (names_linear(l,p->subpats[i],matched_type(l,t,p,i))) return true;
    return false;
}
/* Whether something linear in a value of this type would be lost if this pattern took the value apart: a `_`, a `..`, a list. */
static bool loses(Lower *l,Pattern *p,TypeExpr *t) {
    if (!p) return true;
    if (!linear(l->s,t)) return false;
    if (p->kind==PAT_WILDCARD || p->kind==PAT_REST) return true;
    if (p->kind==PAT_AT) return false;
    if (p->kind==PAT_SLICE) return p->sub_count>0;
    if (p->kind==PAT_OR) { for (int i=0;i<p->sub_count;i++) if (loses(l,p->subpats[i],t)) return true; return false; }
    const char *n=p->variant?p->variant:p->name;
    for (const char *c=n;c && *c;c++) if (*c==':') n=c+1;
    if (!p->sub_count && p->kind!=PAT_STRUCT && p->kind!=PAT_TUPLE) return names_variant(l,t->kind==TY_NAMED?t->name:NULL,n)?case_owes(l,t,n):p->kind!=PAT_IDENT;
    if (t->kind==TY_NAMED) NAMED(i,l->s->types,t->name) {
        Item *st=struct_at(l->s,i),*en=enum_at(l->s,i); StructField *fields=st?st->fields:NULL; int count=st?st->field_count:0;
        for (int k=0;en && k<en->variant_count;k++) if (eq(en->variants[k].name,n)) { fields=en->variants[k].struct_fields; count=en->variants[k].struct_field_count; }
        for (int k=0;k<count;k++) {  /* a linear struct is taken apart by naming all of it */
            int at=0; while (at<p->sub_count && !(p->field_names && eq(p->field_names[at],fields[k].name))) at++;
            if (at==p->sub_count?(st && st->is_linear) || linear(l->s,fields[k].type):st && st->is_linear && p->subpats[at]->kind==PAT_WILDCARD) return true;
        }
    }
    for (int i=0;i<p->sub_count;i++) {
        TypeExpr *part=matched_type(l,t,p,i);
        if (part?loses(l,p->subpats[i],part):p->subpats[i]->kind==PAT_WILDCARD || p->subpats[i]->kind==PAT_REST) return true;
    }
    return false;
}
/* The value is used up: there is nothing left in it that is owed a use. */
static void used_up(Lower *l,int value,Expr *e) {
    if (value>=0 && open_block(l) && l->f->locals[value].is_linear) emit(l,MIR_MOVE,-1,value,-1,e);
}
/* Whether a pattern gives a name to what is not a `Copy` value in Rust, or may not be one: only then is what is matched used up.
 * `match o { Some(n) => .. }` of an `Option<i64>` leaves `o` as it is. */
static bool plain_copy(Lower *l,TypeExpr *t) {
    static const char *const plain[]={"i8","i16","i32","i64","i128","isize","u8","u16","u32","u64","u128","usize","bool","f32","f64","char","()",NULL};
    if (!t) return false;
    if (t->kind==TY_NAMED) for (int i=0;plain[i];i++) if (eq(t->name,plain[i])) return true;
    if (t->kind==TY_TUPLE || (t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result")))) {
        for (int i=0;i<t->arg_count;i++) if (!plain_copy(l,t->args[i])) return false;
        return t->kind==TY_TUPLE || t->arg_count;
    }
    return copied(l,t)==1;
}
static bool takes(Lower *l,Pattern *p,TypeExpr *whole) {
    if (!p || p->kind==PAT_WILDCARD || p->kind==PAT_REST) return false;
    if (p->kind==PAT_REF) return false;  /* `&p` only matches what can be copied out of a reference */
    if (p->kind==PAT_AT || (p->kind==PAT_IDENT && !names_variant(l,whole && whole->kind==TY_NAMED?whole->name:NULL,p->name))) if (!plain_copy(l,whole)) return true;
    for (int i=0;i<p->sub_count;i++) if (takes(l,p->subpats[i],p->kind==PAT_AT || p->kind==PAT_OR?whole:whole?matched_type(l,whole,p,i):NULL)) return true;
    return false;
}
/* A `Json` can be changed through a `&`, unlike everything else. A name for part of one, or of what holds one, stays a copy. */
typedef struct Within { const char *name; struct Within *next; } Within;  /* the types that have been looked into */
static bool json_in(Lower *l,TypeExpr *t,Within **in) {
    if (!t) return true;
    if (t->kind==TY_NAMED && eq(t->name,"Json")) return true;
    if (t->kind==TY_INFER) return true;
    for (int i=0;i<t->arg_count;i++) if (json_in(l,t->args[i],in)) return true;
    if (t->inner && json_in(l,t->inner,in)) return true;
    if (t->kind!=TY_NAMED || t->arg_count) return false;
    for (const Within *w=*in;w;w=w->next) if (eq(w->name,t->name)) return false;  /* a type that has itself in it: the rest of it answers */
    Within *now=arena_alloc(l->a,sizeof(*now)); *now=(Within){t->name,*in}; *in=now;
    NAMED(i,l->s->types,t->name) {
        Item *s=struct_at(l->s,i),*en=enum_at(l->s,i);
        for (int j=0;s && j<s->field_count;j++) if (json_in(l,s->fields[j].type,in)) return true;
        for (int j=0;en && j<en->variant_count;j++) {
            for (int k=0;k<en->variants[j].tuple_count;k++) if (json_in(l,en->variants[j].tuple_types[k],in)) return true;
            for (int k=0;k<en->variants[j].struct_field_count;k++) if (json_in(l,en->variants[j].struct_fields[k].type,in)) return true;
        }
    }
    return false;
}
static bool holds_json(Lower *l,TypeExpr *t) { Within *seen=NULL; return json_in(l,t,&seen); }
/* Whether what is matched is a place behind a `&` that a variable leads to: the names are references into it, as in Rust. */
static bool window_on(Lower *l,Expr *of,int value);
static const TypeExpr *is_type(const TypeExpr *t);
static Expr *listed(Expr *e) {
    while (e->kind==EXPR_METHOD_CALL && !e->arg_count && (eq(name(e),"iter") || eq(name(e),"into_iter")) && !e->of_type && !e->each && (e->callee || e->lhs)) e=e->callee?e->callee:e->lhs;
    return e;
}
/* `let it = v.iter();` or `= self.rows.iter()`: code generation makes `it` a pointer to that list. */
bool clack_names_list(const Stmt *st) {
    if (st->kind!=STMT_LET || !st->let_init || st->let_mut || st->let_type || !st->let_pat || st->let_pat->kind!=PAT_IDENT || st->let_pat->is_mut) return false;
    Expr *of=listed(st->let_init); if (of==st->let_init || !eq(name(st->let_init),"iter")) return false;
    while (of && of->kind==EXPR_FIELD) of=of->lhs?of->lhs:of->callee;
    return of && of->kind==EXPR_IDENT;
}
/* Whether the name has a list of its own: that of an `if`, or one that goes on by `next`, is made. */
static bool lists_itself(const Stmt *st) {
    Expr *init=st->let_init; if (!init) return false;
    if (init->kind==EXPR_IF || init->kind==EXPR_MATCH || init->kind==EXPR_BLOCK || init->kind==EXPR_UNSAFE) return !clack_gives_ref(init);
    return listed(init)!=init && !clack_names_list(st);
}
/* A list that a call gives a `&` to, or a name for that: its elements are where the `&` leads. Code generation sees whether it is a pointer. */
static bool list_lent(Lower *l,Expr *of,int value) {
    if (!of || value<0 || l->f->ast_item->generic_count) return false;
    TypeExpr *t=full_type(l,value); bool through;
    if (!t || t->kind!=TY_REF || t->is_mut || (t->inner && t->inner->kind==TY_REF) || holds_json(l,t)) return false;
    Expr *from=listed(of); int root=from->kind==EXPR_IDENT?place_root(l,from,&through):-1;
    if (from->kind!=EXPR_CALL && from->kind!=EXPR_METHOD_CALL && from->kind!=EXPR_TRY && (root<0 || l->f->locals[root].own_list || !is_ref(l,root))) return false;
    const TypeExpr *is=from!=of && root<0?is_type(from->full?from->full:from->known):NULL; if (is && is->kind!=TY_REF && is->kind!=TY_INFER) return false;  /* `rows()?.iter()`: a list of its own */
    return of->claimed=true;
}
static bool window_on(Lower *l,Expr *of,int value) {
    if (!of || value<0 || l->f->ast_item->generic_count) return false;
    if (l->f->locals[value].window) return true;
    TypeExpr *t=full_type(l,value);
    if (!t || t->kind!=TY_REF || t->is_mut || holds_json(l,t)) return false;
    bool through;
    if (of->kind==EXPR_UNARY && of->op==TOK_AMP) {
        Expr *in=operand(of); bool made=in && (in->kind==EXPR_CALL || in->kind==EXPR_METHOD_CALL || in->kind==EXPR_STRUCT_LIT || in->kind==EXPR_TUPLE);
        return (made && t->inner && t->inner->kind!=TY_REF) || place_root(l,in,&through)>=0;  /* a temporary is there until the statement ends */
    }
    if (of->kind==EXPR_INDEX && of->rhs && of->rhs->kind!=EXPR_RANGE && t->inner && t->inner->kind==TY_NAMED && !(eq(t->inner->name,"str") || eq(t->inner->name,"String"))) return of->claimed=true;  /* `todos[0]` of a `Vec<&T>`: a list of pointers */
    /* A parameter that is a `&` is a pointer. What a variable holds may be a copy that only reads like one. */
    int id=local_named(l,of);
    if (id<0) return false;
    if (l->f->locals[id].is_param || l->f->locals[id].pointer) return true;
    if (l->f->locals[id].claims) of->claimed=true;
    return l->f->locals[id].claims;
}
/* The same for a `&` that a call gives, or a name for one, to what has a `drop`: `let (_, file) = open.last().unwrap()`. There is one of
 * that, so the names are places in it and no copies. */
static bool lent_by_call(Lower *l,Expr *of,int value,bool any) {
    if (!of || value<0 || l->f->ast_item->generic_count) return false;
    TypeExpr *t=full_type(l,value); Seen seen; seen_init(&seen,false,false,false);
    if (!t || t->kind!=TY_REF || t->is_mut || !t->inner || t->inner->kind==TY_REF || t->inner->kind==TY_INFER || !(any || has_drop(l->s,t->inner,&seen))) return false;
    if (any && (holds_json(l,t) || (t->inner->kind==TY_NAMED && (eq(t->inner->name,"str") || eq(t->inner->name,"String"))))) return false;
    if (of->kind!=EXPR_CALL && of->kind!=EXPR_METHOD_CALL && of->kind!=EXPR_TRY && of->kind!=EXPR_IDENT) return false;
    return of->claimed=true;
}
static bool one_lent(Lower *l,Expr *of,int value) { return lent_by_call(l,of,value,false); }
/* Whether binding this pattern hands the value itself on to a name. */
static bool names_whole(Lower *l,Pattern *p,int value) {
    TypeExpr *t=full_type(l,value);
    return p && (p->kind==PAT_AT || (p->kind==PAT_IDENT && !p->sub_count && !names_variant(l,t && t->kind==TY_NAMED?t->name:NULL,p->name)));
}
/* `keep`: what is matched stays where it is, as while a guard looks at the names, or in `matches!`. */
static void bind_pattern(Lower *l,Pattern *p,char *t,int value,Expr *e,bool mut,bool keep) {
    if (!p || !open_block(l)) return;
    TypeExpr *all=value>=0 && !l->f->ast_item->generic_count?full_type(l,value):NULL;
    bool owed=value>=0 && l->f->locals[value].is_linear;
    if (all && (p->kind==PAT_REF || (p->kind==PAT_SLICE && owed)) && names_linear(l,p->kind==PAT_REF?p->subpats[0]:p,behind_refs(all))) kept_linear(l->late,e);  /* it stays where it is */
    if (owed && !keep && all && p->kind!=PAT_SLICE) {
        if (loses(l,p,all)) { emit(l,MIR_DROP,-1,value,-1,e); return; }
        if (p->kind==PAT_OR || (!p->sub_count && !names_linear(l,p,all))) { used_up(l,value,e); return; }  /* a case with nothing linear in it */
    }
    if (p->kind==PAT_OR || p->kind==PAT_REST) return;
    if (p->kind==PAT_REF) {
        bind_pattern(l,p->subpats[0],t,value,e,mut,keep);
        int to=p->subpats[0]->kind==PAT_IDENT?lookup(l,p->subpats[0]->name):-1; if (to>=0) { l->f->locals[to].taken_out=true; l->f->locals[to].claims=l->f->locals[to].window=l->f->locals[to].behind_claim=false; TypeExpr *is=full_type(l,to); if (is && is->kind==TY_REF && is->inner && !eq(is->inner->name,"str") && !p->subpats[0]->by_ref && all && all->kind==TY_REF && (all->inner && all->inner->kind==TY_REF)==(is->inner->kind==TY_REF)) l->f->locals[to].full=is->inner; }  /* a copy of what was there */
        if (to>=0 && all && all->kind==TY_REF && !l->f->ast_item->generic_count) { TypeExpr *own=full_type(l,to); if (own && linear(l->s,own)) { if (!l->d->error_count) diag_add(l->d,DIAG_ERROR,"CL3008",p->span,"a linear value cannot be taken out of here","It is behind a reference, and it is used exactly once. Take the whole it is in."); } }
    }
    else if (p->kind==PAT_AT) {
        for (int i=0;owed && all && i<p->subpats[0]->sub_count;i++) if (names_linear(l,p->subpats[0],all) && p->subpats[0]->kind!=PAT_REST) {
            if (!l->d->error_count) diag_add(l->d,DIAG_ERROR,"CL4002",p->span,"`@` would name a linear value twice",p->name);
            break;
        }
        bind_pattern(l,p->subpats[0],"_",value,e,mut,true);
        if (!open_block(l)) return;
        int dst=local(l,p->name,t,p->span,mut||p->is_mut,false);
        transfer(l,dst,value,e);
    } else if (p->kind==PAT_IDENT) {
        int dst=local(l,p->name,t,p->span,mut||p->is_mut,false);
        if (value>=0 && l->f->locals[value].window && !mut && !p->is_mut) {  /* a `&` in Rust: using it does not use it up */
            l->f->locals[dst].window=true; l->f->locals[dst].behind_claim=l->f->locals[value].behind_claim;
            transfer(l,dst,value,e);
            if (dst>=0 && sole(l->s,full_type(l,dst))!=1) l->f->locals[dst].is_copy=true;
        } else transfer(l,dst,value,e);
        if (value>=0 && l->f->locals[value].seen) l->f->locals[dst].seen=true;
        TypeExpr *full=dst>=0 && !mut && !p->is_mut && !p->by_ref && !l->f->ast_item->generic_count && !l->f->locals[dst].window && !l->f->locals[dst].seen && !binds_copies(l,e)?full_type(l,dst):NULL;
        bool text=full && full->inner && full->inner->kind==TY_NAMED && eq(full->inner->name,"str");  /* a copy of a &str points to the same text */
        if (full && full->kind==TY_REF && !full->is_mut && full->inner && full->inner->kind!=TY_REF && !text) l->f->locals[dst].claims=true;
    } else {
        for (int i=0;i<p->sub_count;i++) {
            int field=local(l,NULL,"_",p->subpats[i]->span,false,false);
            MirInst *project=emit(l,MIR_NOP,field,value,-1,e);
            project->str_val="project"; project->int_val=i; project->within=true;
            if (p->kind==PAT_ENUM && p->sub_count==1 && !p->field_names) {
                const char *v=p->variant?p->variant:p->name,*n=v; for (const char *c=v;c && *c;c++) if (*c==':') n=c+1;
                TypeExpr *of=behind_refs(full_type(l,value)); if (of && of->kind==TY_NAMED && eq(of->name,"Result") && (eq(n,"Ok") || eq(n,"Err"))) project->variant=n;
            }
            project->part=p->kind==PAT_TUPLE?numbered(l,i):p->field_names?p->field_names[i]:NULL;
            if (p->kind==PAT_SLICE) project->part=NULL;
            TypeExpr *whole=full_type(l,value);
            if (value>=0 && e->window && !(p->kind==PAT_SLICE && (p->subpats[i]->kind==PAT_REST || (p->subpats[i]->kind==PAT_AT && p->subpats[i]->subpats[0]->kind==PAT_REST)))) l->f->locals[field].window=true;
            if (p->kind==PAT_SLICE && p->subpats[i]->kind==PAT_AT && p->subpats[i]->has_rest && !(whole && whole->kind==TY_REF && whole->is_mut)) {  /* it refers to the list, as `&v[1..]` does */
                TypeExpr *each=element_type(l,whole),*rest=each?new_type(l,TY_REF,NULL,new_type(l,TY_SLICE,NULL,each)):NULL; project->bin_op=TOK_DOTDOT;
                l->f->locals[field].type_name="&Vec"; l->f->locals[field].is_copy=true; typed(l,field,rest);
                int named=local(l,p->subpats[i]->name,"&Vec",p->subpats[i]->span,false,false); l->f->locals[named].is_copy=true; transfer(l,named,field,e); continue;
            }
            if (l->f->locals[field].window) { int of=e->kind==EXPR_IDENT?local_named(l,e):-1; l->f->locals[field].behind_claim=(of>=0 && l->f->locals[of].claims) || l->f->locals[value].behind_claim; }
            if (binds_copies(l,e)) { project->bin_op=TOK_AMP; whole=behind_refs(whole); seen_through(l,field,whole?matched_type(l,whole,p,i):NULL,e); l->f->locals[field].seen=true; }
            else if (whole) typed(l,field,matched_type(l,whole,p,i));
            if (value>=0 && l->f->locals[value].is_linear && p->sub_count==1 && !binds_copies(l,e) && !(whole && matched_type(l,whole,p,i))) {
                l->f->locals[field].is_linear=true;
                l->f->locals[field].is_copy=false;
            }
            TypeExpr *part=binds_copies(l,e)?NULL:full_type(l,field);
            if (part && part->kind==TY_NAMED) NAMED(k,l->s->types,part->name) if (type_at(l->s,k)->is_linear) { l->f->locals[field].is_linear=true; l->f->locals[field].is_copy=false; }
            if (!keep && p->subpats[i]->kind==PAT_WILDCARD && l->f->locals[field].is_linear && !binds_copies(l,e)) emit(l,MIR_DROP,-1,field,-1,e)->str_val="scope_end";  /* `_` leaves it unused */
            bind_pattern(l,p->subpats[i],"_",field,e,mut,keep);
            if (keep && !names_whole(l,p->subpats[i],field)) used_up(l,field,e);  /* only looked at: it is still in what is matched */
        }
        if (!keep && p->kind!=PAT_SLICE && value>=0 && !is_copied(l,value) && !frozen_root(l,e) && (l->f->locals[value].is_linear || takes(l,p,full_type(l,value)))) {
            if (p->sub_count) emit(l,MIR_MOVE,-1,value,-1,e);
            else emit(l,MIR_DROP,-1,value,-1,e);
        }
    }
}
static void discard(Lower *l,int v,Expr *e) {
    if (v>=0 && open_block(l)) emit(l,is_copied(l,v)?MIR_NOP:MIR_DROP,-1,v,-1,e);
}
/* Where something without a name comes from that lasts as long as the name of its `let`: `&f()`, also of a part of it, and in a tuple,
 * a struct or a list as it is written, `S { x: &f() }`. */
static void lasting(Expr *e,Lasting *all) {
    if (!e) return;
    if (e->kind==EXPR_CALL && e->unwritten && e->arg_count) { lasting(e->args[0],all); return; }  /* `&m.lock().unwrap()` where what is in the lock is wanted */
    if (e->kind==EXPR_METHOD_CALL && e->unwritten) { lasting(e->callee?e->callee:e->lhs,all); return; }
    if (e->kind==EXPR_UNARY && e->op==TOK_AMP) {
        Expr *of=operand(e); Expr *next;
        for (;of;of=next) {
            if (of->kind==EXPR_FIELD || of->kind==EXPR_INDEX) next=of->lhs?of->lhs:of->callee;
            else if (dereference(of)) next=operand(of);
            else if (of->kind==EXPR_CALL && of->unwritten && of->arg_count) next=of->args[0];
            else if (of->kind==EXPR_METHOD_CALL && of->unwritten) next=of->callee?of->callee:of->lhs;
            else if (of->kind==EXPR_UNARY && of->op==TOK_AMP) next=operand(of);
            else break;
        }
        if (of && of->kind!=EXPR_IDENT && all->n<(int)(sizeof(all->at)/sizeof(all->at[0]))) all->at[all->n++]=of->span;
        lasting(of,all); return;
    }
    Expr *f=e->kind==EXPR_CALL && !e->was_method?e->callee?e->callee:e->lhs:NULL; const char *made=f && (f->kind==EXPR_IDENT || f->kind==EXPR_PATH)?f->path_len?f->path_segs[f->path_len-1]:name(f):NULL;
    if (e->kind==EXPR_TUPLE || e->kind==EXPR_ARRAY_LIT || (made && isupper((unsigned char)*made))) for (int i=0;i<e->arg_count;i++) lasting(e->args[i],all);
    if (e->kind==EXPR_STRUCT_LIT) for (int i=0;i<e->field_count;i++) lasting(e->fields[i].value,all);
    if (e->kind==EXPR_CAST) lasting(operand(e),all);
    if (e->kind==EXPR_BLOCK) lasting(e->tail_expr,all);
}
/* What has no name and was made since `first` ends here, but for `keep` and what lasts; whether there was a guard or the like among it. */
static bool unnamed_between(Lower *l,int first,int end,int keep,const Lasting *stay,Expr *at) {
    bool any=false,stays=false;
    if (l->f->ast_item->generic_count || !open_block(l)) return false;
    for (int i=end-1;at && i>=first;i--) if (i!=keep && l->f->locals[i].past) emit(l,MIR_NOP,-1,i,-1,at)->str_val="past";
    else if (i!=keep && *l->f->locals[i].name=='%') {  /* the newest first */
        Seen seen; seen_init(&seen,false,false,false); if (!end_looks(l->s,full_type(l,i),&seen)) continue;
        bool lasts=false; Span is=l->f->locals[i].span;
        for (int k=0;stay && k<stay->n;k++) lasts|=stay->at[k].start==is.start && stay->at[k].end==is.end && stay->at[k].file_id==is.file_id;
        if (lasts) stays=true; else { emit(l,MIR_NOP,-1,i,-1,at)->str_val="ended"; any=true; }
    }
    return any && !stays;
}
static bool unnamed_end(Lower *l,int first,int keep,const Lasting *stay,Expr *at) { return unnamed_between(l,first,l->f->local_count,keep,stay,at); }
/* What has no name ends with its statement, a guard of `cell.borrow().len()`; in `let x = &cell.borrow()` it stays as long as x may. */
static void temps_end(Lower *l,Stmt *st,int first) {
    if (l->f->ast_item->generic_count || !open_block(l) || (st->kind==STMT_LET && st->whole)) return;
    Lasting stay={.n=0}; if (st->kind==STMT_LET) lasting(st->let_init,&stay);
    if (unnamed_end(l,first,-1,&stay,st->kind==STMT_LET?st->let_init:st->expr)) st->guards_end=true;
}
static int lower_block(Lower *l,Expr *e,TypeExpr *want) {
    if (e->here) {
        Here *up=l->here; Loop *loop=l->loop; if (e->closure_ret) want=e->closure_ret;
        int dst=temp(l,e); Here h={dst,block(l),l->scope,want,l->f->local_count}; l->here=&h; l->loop=NULL;
        if (e->closure_ret && complete(e->closure_ret)) typed(l,dst,e->closure_ret);  /* the first `return` in there may be a `?`, which says only half of it */
        e->here=false; int r=lower_block(l,e,want); e->here=true;
        finish_here(l,r,e,false); l->here=up; l->loop=loop; l->b=h.end; return dst;
    }
    Scope *outer=l->scope; int begin=l->f->local_count;
    for (int i=0;i<e->stmt_count && open_block(l);i++) {
        Stmt *st=e->stmts[i]; if (!st) continue;
        int first=l->f->local_count;
        if (st->kind==STMT_LET) {
            int v=lower_value(l,st->let_init,st->let_type);
            if (v<0 && st->let_init && open_block(l)) { v=temp(l,st->let_init); emit(l,MIR_NOP,v,-1,-1,st->let_init); }  /* what gives nothing gives `()` */
            char *t=st->let_type && st->let_type->kind!=TY_INFER ? typename_of(l,st->let_type) : ty(st->let_init);
            if (st->let_init && st->let_pat && st->let_pat->kind!=PAT_IDENT && st->let_pat->kind!=PAT_WILDCARD && v>=0 && (l->f->locals[v].window || (binds_copies(l,st->let_init) && window_on(l,st->let_init,v)) || one_lent(l,st->let_init,v))) st->let_init->window=true;
            if (st->let_init) st->let_init->copies=binds_copies(l,st->let_init);
            bind_pattern(l,st->let_pat,t,v,st->let_init,st->let_mut,false);
            if (!st->let_init && st->let_pat && st->let_pat->kind==PAT_IDENT) {  /* nothing is in it yet */
                int to=lookup(l,st->let_pat->name); Expr *at=arena_alloc(l->a,sizeof(*at)); *at=(Expr){.kind=EXPR_IDENT,.span=st->span,.str_val=st->let_pat->name};
                emit(l,MIR_NOP,-1,to,-1,at)->str_val="declared";
                if (!st->let_mut && !st->let_pat->is_mut) {
                    int gate=local(l,NULL,"bool",st->span,false,false); l->f->locals[gate].gate=true; l->f->locals[gate].is_copy=false;
                    emit(l,MIR_CONST_BOOL,gate,-1,-1,at); l->f->locals[to].once=gate+1;
                }
            }
            if (st->let_pat && st->let_pat->kind==PAT_IDENT && !st->let_mut && !st->let_pat->is_mut && (!st->let_type || (st->let_type->kind==TY_REF && !st->let_type->is_mut)) && st->let_init &&
                (clack_gives_ref(st->let_init) || ((st->let_init->kind==EXPR_IDENT || (st->let_init->kind==EXPR_UNARY && st->let_init->op==TOK_AMP && !st->let_init->is_mut_ref)) && window_on(l,st->let_init,v)))) {
                int to=lookup(l,st->let_pat->name); if (to>=0) l->f->locals[to].pointer=true;
            }
            if (st->let_pat && st->let_pat->kind==PAT_IDENT && lists_itself(st)) { int to=lookup(l,st->let_pat->name); if (to>=0) l->f->locals[to].own_list=true; }
            if (st->let_pat && st->let_pat->kind==PAT_IDENT && !st->let_type && clack_gives_ref(st->let_init) && !l->f->ast_item->generic_count) {
                /* A pointer, however the names in its arms are seen: what it is borrowed from stays lent. */
                int to=lookup(l,st->let_pat->name); TypeExpr *full=to>=0?full_type(l,to):NULL;
                if (to>=0) l->f->locals[to].keeps=true;
                if (full && full->kind!=TY_REF && full->kind!=TY_INFER) l->f->locals[to].full=new_type(l,TY_REF,NULL,full);
            }
            if (st->let_pat && st->let_pat->kind==PAT_IDENT && !st->let_type && st->let_init && !l->f->ast_item->generic_count) {
                /* `let mut rest = line;`: that is a `&str` where only the inference knows it. What is assigned later goes in as it does where the type is written. */
                int to=lookup(l,st->let_pat->name); const TypeExpr *is=is_type(st->let_init->known);
                if (to>=0 && refers(is) && !is->is_mut && is->inner && is->inner->kind==TY_NAMED && eq(is->inner->name,"str") && !complete(full_type(l,to))) l->f->locals[to].full=(TypeExpr *)is;
            }
            if (st->let_pat && st->let_pat->kind==PAT_IDENT && st->let_type) {
                int to=lookup(l,st->let_pat->name);
                set_refs(l,to,st->let_type);
                if (to>=0 && st->let_type->kind==TY_REF && !st->let_type->is_mut) l->f->locals[to].is_copy=true;  /* also of a `&mut` */
                if (to>=0 && complete(st->let_type) && !l->f->ast_item->generic_count) { l->f->locals[to].full=st->let_type; owes(l,to); }
            }
        } else if (st->kind==STMT_PROVE) emit(l,MIR_PROVE,-1,-1,-1,st->expr);
        else if (st->expr) discard(l,lower_value(l,st->expr,NULL),st->expr);
        temps_end(l,st,first);
    }
    int first=l->f->local_count,r=lower_value(l,e->tail_expr,want);
    if (r>=0 && open_block(l)) {
        int dst=temp(l,e); transfer(l,dst,r,e->tail_expr); r=dst;
    }
    if (e->loose) for (int i=begin;i<l->f->local_count;i++) if (*l->f->locals[i].name!='%' && i!=r) l->f->locals[i].past=true;
    if (!e->loose) { unnamed_end(l,first,r,NULL,e->tail_expr); cleanup(l,outer,-1,e); l->scope=outer; }
    return r;
}
static int lower_if(Lower *l,Expr *e,bool logical,TypeExpr *want) {
    Expr *test=logical?e->lhs:e->cond;
    int c=lower(l,test);
    if (!open_block(l)) return -1;
    int dst=temp(l,e), yes=block(l), no=block(l), end=block(l);
    if (!logical && want && want->kind==TY_REF && complete(want)) typed(l,dst,want);
    branch(l,c,test,yes,no);
    for (int k=0;k<2;k++) {
        l->b=k?no:yes;
        Expr *arm=k?e->else_branch:e->then_branch;
        if (logical && (e->op==TOK_ANDAND)==(k!=0)) emit(l,MIR_CONST_BOOL,dst,-1,-1,e)->int_val=k==0;
        else {
            if (logical) arm=e->rhs;
            Scope *outer=l->scope; int v=lower_value(l,arm,logical?NULL:want);
            if (logical) { cleanup(l,outer,v,arm); l->scope=outer; }
            if (v<0 && open_block(l)) emit(l,MIR_NOP,dst,-1,-1,e);
            else transfer(l,dst,v,arm);
        }
        jump(l,end);
    }
    l->b=end; return dst;
}
/* An arm of a match on a value that is owed a use. A guard, `matches!` and a pattern that leaves something linear unnamed only look at
 * it; every other pattern takes it, once the guard has said yes, and its names owe what was in it. */
static void linear_arm(Lower *l,Expr *e,int i,int v,Expr *scrut,TypeExpr *want,int dst,int no,int end,Scope *outer) {
    MatchArm *arm=&e->arms[i]; Pattern *p=arm->pat; TypeExpr *of=full_type(l,v); int root;
    bool names=names_linear(l,p,of),held=way_out(l,scrut,&root)==HELD_FAST;
    bool lost=p->kind==PAT_WILDCARD?!owing_taken(l,of,e,i):loses(l,p,of);
    bool leaves=e->peeks || p->kind==PAT_SLICE || (!names && (held || (lost && !takes(l,p,of))));
    if (p->kind==PAT_SLICE && names) { kept_linear(l->late,scrut); too_late(l->d,l->late); }
    if (!arm->guard && !leaves) {
        int value=take(l,v,scrut,TO_A_PATTERN);
        if (p->kind==PAT_WILDCARD) used_up(l,value,scrut); else bind_pattern(l,p,"_",value,scrut,false,false);
    } else if (p->kind!=PAT_WILDCARD) {
        int look=local(l,NULL,"_",p->span,false,false); emit(l,MIR_NOP,look,v,-1,scrut)->str_val="project";
        typed(l,look,of); bind_pattern(l,p,"_",look,scrut,false,true);
        if (!names_whole(l,p,look)) used_up(l,look,scrut);
    }
    Scope *bound=l->scope;
    if (arm->guard) {
        int guard=lower(l,arm->guard),body=block(l),not=block(l);
        branch(l,guard,arm->guard,body,not); l->b=not;
        for (Scope *sc=bound;sc && sc!=outer;sc=sc->prev) used_up(l,sc->id,arm->guard);  /* they were only looked at */
        jump(l,no); l->b=body;
    }
    if (leaves) { for (Scope *sc=bound;sc && sc!=outer;sc=sc->prev) used_up(l,sc->id,scrut); }
    else if (arm->guard && open_block(l)) {
        int value=take(l,v,scrut,TO_A_PATTERN);
        if (lost) emit(l,MIR_DROP,-1,value,-1,scrut); else used_up(l,value,scrut);
    }
    int result=lower_value(l,arm->body,want);
    if (result<0 && open_block(l)) emit(l,MIR_NOP,dst,-1,-1,e); else transfer(l,dst,result,arm->body);
    cleanup(l,outer,-1,arm->body); l->scope=outer; jump(l,end);
}
/* Whether a pattern gives a name to anything: where none does, nothing is lent out of what is matched. */
static bool gives_name(const Pattern *p) {
    if (!p) return false;
    if (p->kind==PAT_IDENT || p->kind==PAT_AT || p->has_rest) return true;
    for (int i=0;i<p->sub_count;i++) if (gives_name(p->subpats[i])) return true;
    return false;
}
static bool arms_bind(const Expr *e) { for (int i=0;i<e->arm_count;i++) if (gives_name(e->arms[i].pat)) return true; return false; }
static int lower_match(Lower *l,Expr *e,TypeExpr *want) {
    Expr *scrut=e->cond?e->cond:e->lhs;
    scrut=lend(l,scrut);
    int v=lower(l,scrut);
    if (e->as_result && v>=0) { TypeExpr *t=behind_refs(full_type(l,v)); if (t && eq(t->name,"Result")) e->arms=e->as_result; }
    if (!open_block(l) && !l->f->ast_item->generic_count) {  /* what is matched is never there, as with `|_| panic!()` written out here */
        int none=temp(l,e); if (!l->f->locals[none].full && untold(l->f->locals[none].type_name)) l->f->locals[none].type_name="!";
        return none;
    }
    int dst=temp(l,e), end=block(l);
    if (want && want->kind==TY_REF && complete(want)) typed(l,dst,want);
    bool names=false;
    for (int i=0;i<e->arm_count;i++) names|=e->arms[i].pat && e->arms[i].pat->kind!=PAT_OR && (e->arms[i].pat->sub_count || e->arms[i].pat->kind==PAT_IDENT);
    if (names && v>=0 && open_block(l) && !l->f->ast_item->generic_count && !never(l,v) && clack_reach(scrut)==REACH_UNKNOWN) refuse(l,scrut,false);
    for (int i=0;i<e->arm_count && open_block(l);i++) {
        MatchArm *arm=&e->arms[i]; Pattern *p=arm->pat;
        int yes=block(l), no=block(l);
        int c=local(l,NULL,"bool",arm->span,false,false);
        if (p && (p->kind==PAT_BOOL || p->kind==PAT_INT)) {
            int lit=local(l,NULL,ty(scrut),p->span,false,false);
            emit(l,p->kind==PAT_BOOL?MIR_CONST_BOOL:MIR_CONST_INT,lit,-1,-1,NULL)->int_val=p->kind==PAT_BOOL?p->bool_val:p->int_val;
            emit(l,MIR_BINOP,c,v,lit,NULL)->bin_op=TOK_EQEQ;
        } else {
            MirInst *pat=emit(l,MIR_NOP,c,v,-1,e);
            pat->str_val=p?(p->variant?p->variant:p->name):NULL; pat->int_val=i;
        }
        bool binding=p && p->kind==PAT_IDENT && !names_variant(l,ty(scrut),p->name),whole_later=false;
        if ((p && p->kind==PAT_WILDCARD) || binding || (!arm->guard && i+1==e->arm_count)) jump(l,yes);
        else branch(l,c,NULL,yes,no);
        l->b=yes; Scope *outer=l->scope;
        if (!i) e->window=arms_bind(e) && open_block(l) && v>=0 && (l->f->locals[v].window || (binds_copies(l,scrut) && window_on(l,scrut,v)) || (e->let_else && window_on(l,scrut,v)) || lent_by_call(l,scrut,v,e->let_else));  /* the names of a `let .. else` go on, and may not be copies that end with the match */
        scrut->window=e->window; scrut->copies=binds_copies(l,scrut);
        if (p && binding && p->kind==PAT_IDENT && binds_copies(l,scrut) && open_block(l)) {  /* a name for all of it is one for a copy, too */
            int whole=local(l,NULL,"_",p->span,false,false);
            MirInst *project=emit(l,MIR_NOP,whole,v,-1,scrut); project->str_val="project"; project->bin_op=TOK_AMP;
            if (e->window) l->f->locals[whole].window=true;
            seen_through(l,whole,behind_refs(full_type(l,v)),scrut);
            bind_pattern(l,p,"_",whole,scrut,false,false);
        } else if (p && open_block(l) && v>=0 && !binds_copies(l,scrut) && !l->f->ast_item->generic_count && linear(l->s,full_type(l,v))) {
            linear_arm(l,e,i,v,scrut,want,dst,no,end,outer);
            l->b=no; continue;
        } else if (p && binding && arm->guard && v>=0 && open_block(l) && !e->peeks && !is_copied(l,v) && !l->f->locals[v].is_linear && !l->f->ast_item->generic_count && only_one(l->s,full_type(l,v))==0) {
            l->f->locals[v].is_copy=true; bind_pattern(l,p,ty(scrut),v,scrut,false,true); l->f->locals[v].is_copy=false; whole_later=true;  /* the same for a name for all of it */
        } else if (p && p->kind!=PAT_OR && (binding || p->sub_count)) {
            /* A guard only looks: what the pattern takes is taken once it has said yes. */
            if (v>=0 && !l->f->locals[v].is_linear && names_shared(l,v,scrut)) l->f->locals[v].is_copy=true;
            bind_pattern(l,p,ty(scrut),!e->peeks && !binds_copies(l,scrut) && binds_out(l,p,full_type(l,v))?take(l,v,scrut,TO_A_PATTERN):v,scrut,false,arm->guard || e->peeks);
        }
        if (arm->guard) {
            for (Scope *sc=l->scope;sc && sc!=outer;sc=sc->prev) if (!e->peeks) l->f->locals[sc->id].only_looked=true;
            Scope *named=l->scope; int guard=lower(l,arm->guard), body=block(l);
            for (Scope *sc=named;sc && sc!=outer;sc=sc->prev) l->f->locals[sc->id].only_looked=false;
            branch(l,guard,arm->guard,body,no); l->b=body;
            if (whole_later && open_block(l)) emit(l,MIR_MOVE,-1,v,-1,scrut);
            if (!e->peeks && p && p->kind!=PAT_SLICE && p->kind!=PAT_OR && p->sub_count && v>=0 && open_block(l) && !l->f->locals[v].is_copy && !frozen_root(l,scrut) &&
                (l->f->locals[v].is_linear || takes(l,p,full_type(l,v))))
                emit(l,MIR_MOVE,-1,v,-1,scrut);
        }
        int first=l->f->local_count,result=lower_value(l,arm->body,want);
        if (result<0 && open_block(l)) emit(l,MIR_NOP,dst,-1,-1,e);
        else transfer(l,dst,result,arm->body);
        unnamed_end(l,first,-1,NULL,arm->body); cleanup(l,outer,-1,arm->body); l->scope=outer; jump(l,end); l->b=no;
    }
    if (open_block(l)) l->f->blocks[l->b].term=TERM_PANIC;
    l->b=end; return dst;
}
static int lower_loop(Lower *l,Expr *e,TypeExpr *want) {
    Scope *save=l->scope;
    int spent=-1;
    bool range_for = e->kind==EXPR_FOR && e->for_iter && e->for_iter->kind==EXPR_RANGE &&
                     e->for_iter->lhs && e->for_iter->rhs && e->for_var;
    int it=-1, var=-1, hi=-1, held=-1;
    int lo = -1;
    bool owed=false;
    if (range_for) {
        char *rt = ty(e->for_iter->lhs);
        if (!rt || eq(rt,"_")) rt = "i64";
        int raw_lo = lower(l, e->for_iter->lhs);
        lo = local(l, NULL, rt, e->for_iter->lhs->span, false, false);
        transfer(l, lo, raw_lo, e->for_iter->lhs);
        int raw_hi = lower(l, e->for_iter->rhs);
        hi = local(l, NULL, rt, e->for_iter->rhs->span, false, false);
        transfer(l, hi, raw_hi, e->for_iter->rhs);
        var = local(l, e->for_var, rt, e->span, false, false);
        /* Initialize var as an abstract iteration value (fresh, not singleton lo) so the
         * loop converges in a single pass with zero path-explosion, then refine lo <= var < hi. */
        emit(l, MIR_NOP, var, lo, hi, e)->str_val = "range_elem";
    } else {
        if (e->kind==EXPR_FOR) {  /* an Option in a variable whose type is known only by now. What `read_dir(..)` gives is the list already */
            Expr *on=e->for_iter; bool lent=false,mut=false;
            if (on->kind==EXPR_METHOD_CALL && !on->arg_count && (eq(name(on),"iter") || eq(name(on),"iter_mut") || eq(name(on),"into_iter"))) { lent=!eq(name(on),"into_iter"); mut=eq(name(on),"iter_mut"); on=on->callee?on->callee:on->lhs; }
            else while (on->kind==EXPR_BLOCK && !on->stmt_count && on->tail_expr) on=on->tail_expr;
            TypeExpr *t=place_type(l,on),*of=behind_refs(t);
            if (of && of->kind==TY_NAMED && (eq(of->name,"Option") || eq(of->name,"Result")) && !(untold(ty(on)) && carries(of))) clack_over_option(l->a,e->for_iter,on,eq(of->name,"Result"),lent && t->kind!=TY_REF,mut,1000000+l->f->local_count);
        }
        Expr *iter=lend(l,e->for_iter);
        it=lower(l,iter);
        if (e->kind==EXPR_FOR && it>=0 && open_block(l) && !l->f->ast_item->generic_count) {
            Reach on=clack_reach(e->for_iter);
            if (on==REACH_UNKNOWN && !e->by_ref) refuse(l,e->for_iter,false);
            else if (on==REACH_SHARED && !shared_first(e->for_iter)) refuse(l,e->for_iter,true);  /* the elements would be lent with `&mut` */
        }
        /* With a `&mut` in each element the loop hands those out, so it takes the list. Any other list stays lent while the loop runs
         * over it: the body may read it, but not change or drop what is left of it. */
        TypeExpr *list=it>=0?full_type(l,it):NULL;
        int one=e->kind==EXPR_FOR && !(list && list->kind==TY_REF) && !binds_copies(l,e->for_iter)?sole(l->s,list):0;
        if (one) it=take(l,it,iter,TO_A_LOOP);
        if (one>0 && it>=0 && linear(l->s,list)) { peeked(l,it); owed=true; }  /* each element is owed by the loop's variable */
        Expr *over=e->for_iter;
        while (over && over->kind==EXPR_METHOD_CALL && !over->arg_count && (eq(name(over),"iter") || eq(name(over),"iter_mut") || (eq(name(over),"into_iter") && !over->of_type && !over->each)))  /* a type's own `into_iter` took it */
            over=over->callee?over->callee:over->lhs;
        bool through=false,projected=over && over->kind!=EXPR_IDENT && over->kind!=EXPR_PATH;
        int root=e->kind==EXPR_FOR?place_root(l,over,&through):-1;
        TypeExpr *kind=projected?place_type(l,over):NULL;
        bool refers=projected?(kind && kind->kind==TY_REF) || *ty(over)=='&':root>=0 && (is_ref(l,root) || (spelled(l,l->f->locals[root].type_name) && !lends(full_type(l,root),false)));
        if (root>=0 && open_block(l) && !refers && one<=0) {
            Expr *ref=arena_alloc(l->a,sizeof(*ref)); memset(ref,0,sizeof(*ref));
            ref->kind=EXPR_UNARY; ref->op=TOK_AMP; ref->span=e->for_iter->span; ref->rhs=over; ref->resolved_type="&_";
            held=local(l,NULL,"&_",e->for_iter->span,false,false);
            MirInst *b=emit(l,MIR_BORROW_SHARED,held,root,-1,ref);
            b->bin_op=through || (projected && is_ref(l,root))?TOK_STAR:TOK_AMP; b->part=field_path(l,over);
        }
    }
    if (e->kind==EXPR_FOR && e->for_iter && local_named(l,e->for_iter)>=0 && !l->f->ast_item->generic_count) {
        int from=local_named(l,e->for_iter); TypeExpr *t=full_type(l,from); Seen seen; seen_init(&seen,false,false,false);
        if (!is_ref(l,from) && t && t->kind==TY_NAMED && !l->f->locals[from].window && !l->f->locals[from].view && end_noticed(l->s,t,&seen)) spent=from;
    }
    int head=block(l),body=block(l),exit=block(l);
    int dst=e->exit_count?temp(l,e):-1;
    e->refs=false;
    for (int i=0;i<e->exit_count;i++) { const char *t=ty(e->exits[i]); e->refs|=*t=='&' && strncmp(t,"&mut ",5) && !eq(t,"&str"); }
    if (dst>=0 && want && want->kind==TY_REF && complete(want)) typed(l,dst,want);
    Loop loop={head,exit,l->scope,l->loop,e,dst,want,owed}; l->loop=&loop;  /* what was made for the list stays when a round ends early, and ends after the loop */
    jump(l,head); l->b=head;
    emit(l,MIR_NOP,-1,held,-1,e)->str_val="loop_head";
    if (e->invariant_expr) emit(l,MIR_INVARIANT,-1,-1,-1,e->invariant_expr);
    if (range_for) {
        int more=local(l,NULL,"bool",e->span,false,false);
        emit(l,MIR_NOP,more,var,hi,e->for_iter)->str_val="has_next";
        /* Refine (var >= lo_snap) && (var < hi_snap) on the body edge using immutable snapshots. */
        Expr *v_ref=arena_alloc(l->a,sizeof(*v_ref));
        *v_ref=(Expr){.kind=EXPR_IDENT,.span=e->span,.str_val=e->for_var,.resolved_type=l->f->locals[var].type_name};
        Expr *l_ref=arena_alloc(l->a,sizeof(*l_ref));
        *l_ref=(Expr){.kind=EXPR_IDENT,.span=e->for_iter->lhs->span,.str_val=l->f->locals[lo].name,.resolved_type=l->f->locals[lo].type_name};
        Expr *h_ref=arena_alloc(l->a,sizeof(*h_ref));
        *h_ref=(Expr){.kind=EXPR_IDENT,.span=e->for_iter->rhs->span,.str_val=l->f->locals[hi].name,.resolved_type=l->f->locals[hi].type_name};
        Expr *ge_expr=arena_alloc(l->a,sizeof(*ge_expr));
        *ge_expr=(Expr){.kind=EXPR_BINARY,.span=e->for_iter->span,.op=TOK_GE,.lhs=v_ref,.rhs=l_ref,.resolved_type="bool"};
        Expr *lt_expr=arena_alloc(l->a,sizeof(*lt_expr));
        *lt_expr=(Expr){.kind=EXPR_BINARY,.span=e->for_iter->span,.op=e->for_iter->range_inclusive?TOK_LE:TOK_LT,.lhs=v_ref,.rhs=h_ref,.resolved_type="bool"};
        Expr *c_expr=arena_alloc(l->a,sizeof(*c_expr));
        *c_expr=(Expr){.kind=EXPR_BINARY,.span=e->for_iter->span,.op=TOK_ANDAND,.lhs=ge_expr,.rhs=lt_expr,.resolved_type="bool"};
        branch(l,more,c_expr,body,exit);
    } else if (e->kind==EXPR_FOR) {
        int more=local(l,NULL,"bool",e->span,false,false);
        emit(l,MIR_NOP,more,it,-1,e)->str_val="has_next";
        branch(l,more,NULL,body,exit);
    } else if (e->cond) { Scope *outer=l->scope; int c=lower(l,e->cond); cleanup(l,outer,c,e->cond); l->scope=outer; branch(l,c,e->cond,body,exit); }
    else jump(l,body);
    l->b=body;
    if (!range_for && e->for_var) {
        int fv=local(l,e->for_var,"_",e->span,false,false);
        MirInst *next=emit(l,MIR_NOP,fv,it,-1,e); next->str_val="next";
        TypeExpr *all=full_type(l,it),*map=behind_refs(all);
        int from=local_named(l,e->for_iter); bool behind=(it>=0 && l->f->locals[it].window) || (from>=0 && l->f->locals[from].window);  /* `for x in &list { for y in x { .. } }` */
        if (map && map->kind==TY_NAMED && eq(map->name,"Map") && map->arg_count==2) {  /* copies of its keys and values */
            TypeExpr *both=new_type(l,TY_TUPLE,NULL,NULL);
            both->args=arena_alloc(l->a,2*sizeof(*both->args)); both->arg_count=2;
            both->args[0]=new_type(l,TY_NAMED,"String",NULL); both->args[1]=map->args[1];
            if (e->by_ref && all->kind==TY_REF) for (int i=0;i<2;i++) both->args[i]=new_type(l,TY_REF,NULL,both->args[i]);  /* references to them */
            typed(l,fv,both);
        }
        else if (e->by_ref && all && all->kind==TY_REF && !all->is_mut) {
            TypeExpr *list=behind_refs(all); typed(l,fv,new_type(l,TY_REF,NULL,or_unsaid(l,element_type(l,all))));
            if (fv>=0 && list && (list->kind==TY_ARRAY || list->kind==TY_SLICE || (list->kind==TY_NAMED && eq(list->name,"Vec")))) l->f->locals[fv].pointer=true;  /* where the element is */
        }
        else if (binds_copies(l,e->for_iter) || behind) {
            TypeExpr *list=behind_refs(all); bool refers=all && all->kind==TY_REF && !all->is_mut;
            bool lasts=program_data(l,e->for_iter);
            e->window=(behind || lasts || window_on(l,e->for_iter,it) || list_lent(l,e->for_iter,it)) && list && (list->kind==TY_ARRAY || list->kind==TY_SLICE || (list->kind==TY_NAMED && eq(list->name,"Vec"))) && !holds_json(l,list);
            next->bin_op=TOK_AMP; all=list;
            seen_through(l,fv,all?element_type(l,all):NULL,e->for_iter);
            if (e->window && fv>=0) { l->f->locals[fv].window=true; l->f->locals[fv].behind_claim=refers; l->f->locals[fv].for_good=lasts; if (sole(l->s,full_type(l,fv))!=1) l->f->locals[fv].is_copy=true; }
        }
        else if (all) typed(l,fv,part_of(l,all,element_type(l,all)));
    }
    Expr *b=e->then_branch?e->then_branch:e->tail_expr;
    discard(l,lower(l,b),b);
    jump(l,head);
    l->loop=loop.outer; l->b=exit;
    cleanup(l,save,-1,e);
    l->scope=save;
    if (spent>=0 && open_block(l)) { int value=local(l,NULL,"_",e->for_iter->span,false,false); typed(l,value,full_type(l,spent)); transfer(l,value,spent,e->for_iter); }  /* what it did not come to ended with it */
    return dst;
}
static int root_place(Lower *l,Expr *e) {
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX)) e=e->lhs?e->lhs:e->callee;
    return local_named(l,e);
}
static bool dereference(const Expr *e) { return e && e->kind==EXPR_UNARY && e->op==TOK_STAR; }
/* The variable a place starts from; `through` when the path passes an explicit `*` on the way. */
static int place_root(Lower *l,Expr *e,bool *through) {
    *through=false;
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || dereference(e))) {
        if (dereference(e)) { *through=true; e=operand(e); }
        else e=e->lhs?e->lhs:e->callee;
    }
    return local_named(l,e);
}
/* The first field on the way from that variable to the place, whatever `*` come before it; NULL when an index comes first. */
static char *first_field(Expr *e) {
    char *part=NULL;
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || dereference(e))) {
        if (dereference(e)) { e=operand(e); continue; }
        part=e->kind==EXPR_FIELD?name(e):NULL;
        e=e->lhs?e->lhs:e->callee;
    }
    return part;
}
/* The fields on the way from a variable to a place, `a.x` for `p.a.x`, as long as each step stays inside the same value: a
 * reference or an element on the way ends the path, and so does a type that is not known. Borrows of two paths are apart when
 * neither begins with the other. */
static char *field_path(Lower *l,Expr *e) {
    Expr *way[16]; int n=0;
    for (Expr *at=e;at && (at->kind==EXPR_FIELD || at->kind==EXPR_INDEX || dereference(at));at=dereference(at)?operand(at):at->lhs?at->lhs:at->callee) {
        if (n==16) return first_field(e);
        way[n++]=at;
    }
    char *path=first_field(e); int i=n;
    while (i-->0 && dereference(way[i])) {}
    if (!path || i<0 || way[i]->kind!=EXPR_FIELD) return path;
    for (;i>0 && way[i-1]->kind==EXPR_FIELD;i--) {
        TypeExpr *t=place_type(l,way[i]);
        bool whole=false;
        if (t && t->kind==TY_NAMED && !t->arg_count) NAMED(j,l->s->types,t->name) if (struct_at(l->s,j)) whole=true;
        if (!whole) break;
        size_t size=strlen(path)+strlen(name(way[i-1]))+2; char *longer=arena_alloc(l->a,size);
        snprintf(longer,size,"%s.%s",path,name(way[i-1])); path=longer;
    }
    return path;
}
static char *numbered(Lower *l,int i) { char *n=arena_alloc(l->a,12); snprintf(n,12,"%d",i); return n; }
/* What makes a list longer or shorter: a `Vec` has it, a part of one or an array does not. */
bool clack_only_vec(const char *n) {
    static const char *const those[]={"push","pop","pop_if","clear","reserve","reserve_exact","shrink_to","shrink_to_fit","capacity","truncate","append","insert","remove","swap_remove","extend","extend_from_slice","extend_from_within","extend_from_within__",
        "resize","resize_with","retain","retain_mut","dedup","dedup_by","dedup_by_key","drain","drain__","splice","splice__","extract_if","extract_if__","split_off","leak",NULL};
    for (int i=0;those[i];i++) if (eq(n,those[i])) return true;
    return false;
}
bool clack_mutates_receiver(const char *n) {
    static const char *const methods[]={"push","push_str","write_fmt","pop","insert","set","remove","clear","append",
        "extend","sort","sort_unstable","swap_remove","reverse","truncate","resize","reserve","swap","get_mut","iter_mut","as_mut_slice","forget__","get_or_insert_with","get_or_insert",NULL};
    for (int i=0;methods[i];i++) if (eq(n,methods[i])) return true;
    return false;
}
static Item *type_fn(Lower *l,Expr *target,const char *n,const char **type);
/* Whether this puts a value together: a variant, a struct, `Some`, `vec!`. A function of the program with such a name does not. */
static bool constructor(Lower *l,Expr *e,const char *n) {
    const char *of=NULL;
    if (e && e->kind==EXPR_CALL && (eq(n,"vec") || type_fn(l,e->callee?e->callee:e->lhs,n,&of))) {
        if (of) NAMED(i,l->s->types,of)
            for (int j=0;enum_at(l->s,i) && j<enum_at(l->s,i)->variant_count;j++) if (eq(enum_at(l->s,i)->variants[j].name,n)) return true;  /* the variant goes first */
        return false;
    }
    if (eq(n,"Some") || eq(n,"Ok") || eq(n,"Err") || eq(n,"vec")) return true;
    NAMED(i,l->s->types,n) if (struct_at(l->s,i)) return true;
    return clack_named(&l->s->variants,n)>=0;
}
/* A constructor transfers its payload's consumption obligation to the
 * aggregate; an ordinary call consumes its by-value arguments instead. */
static void wrap_linear(Lower *l,int dst,int *args,int count) {
    for (int i=0;i<count;i++) if (args[i]>=0 && l->f->locals[args[i]].is_linear) {
        l->f->locals[dst].is_linear=true;
        l->f->locals[dst].is_copy=false;
    }
}
/* The function that a call without a type before the name means. The type checker writes a path to one as its name alone, so what still has
 * `::` in it is a function of a type or of the library, whatever the program calls its own. */
static Item *user_fn(Lower *l,Expr *target,const char *n) {
    if (!n || !target || target->path_len>1 || (!target->names_item && lookup(l,(char *)n)>=0)) return NULL;
    NAMED(i,l->s->fns,n) if (!l->s->all_fns[i]->is_method) return l->s->all_fns[i];
    return NULL;
}
static Item *impl_of(Lower *l,Item *method) {
    if (method) NAMED(i,l->s->methods,method->name) if (l->s->method[i].fn==method) return l->s->method[i].impl;
    return NULL;
}
/* The methods by type and name, and the number of each function: thousands are named `clone` in a large program. */
typedef struct { const char *type,*name; size_t len; Item *fn; int number; } OwnMethod;
static struct { const SemaProgram *of; OwnMethod *all; size_t cap; } own_methods;
static size_t own_slot(const char *type,size_t len,const char *n) {
    uint64_t h=1469598103934665603u; for (size_t i=0;i<len;i++) h=(h^(unsigned char)type[i])*1099511628211u;
    h=(h^255)*1099511628211u; for (;*n;n++) h=(h^(unsigned char)*n)*1099511628211u;
    size_t at=(size_t)(h^h>>29)&(own_methods.cap-1);
    return at;
}
static OwnMethod *own_method_at(const char *type,size_t len,const char *n) {
    size_t at=own_slot(type,len,n);
    for (OwnMethod *m;(m=&own_methods.all[at])->name && !(m->len==len && !strncmp(m->type,type,len) && eq(m->name,n));) at=(at+1)&(own_methods.cap-1);
    return &own_methods.all[at];
}
static void index_methods(const SemaProgram *s) {
    size_t count=0; for (int i=0;i<s->impl_count;i++) count+=(size_t)s->all_impls[i]->method_count;
    free(own_methods.all); own_methods.of=s; own_methods.cap=64; while (own_methods.cap<2*count) own_methods.cap*=2;
    own_methods.all=calloc(own_methods.cap,sizeof *own_methods.all);
    for (size_t i=0;i<count;i++) {  /* the first of two goes, as in the lists */
        Item *f=s->method[i].fn; const char *t=s->method[i].impl->target_type; if (!t || !f->name || !strcspn(t,"<")) continue;
        OwnMethod *m=own_method_at(t,strcspn(t,"<"),f->name); if (!m->name) *m=(OwnMethod){t,f->name,strcspn(t,"<"),f,-1};
    }
    for (int i=0;i<s->fn_count;i++) s->all_fns[i]->number=i+1;
    for (size_t i=0;i<own_methods.cap;i++) { OwnMethod *m=&own_methods.all[i]; if (m->name && m->fn->number>0 && m->fn->number<=s->fn_count && s->all_fns[m->fn->number-1]==m->fn) m->number=m->fn->number-1; }
}
static const OwnMethod *known_method(Lower *l,const char *type,const char *n) {
    while (type && *type=='&') type+=!strncmp(type,"&mut ",5)?5:1;
    size_t len=type?strcspn(type,"<"):0;
    if (!len || !n) return NULL;
    if (own_methods.of!=l->s) index_methods(l->s);
    const OwnMethod *m=own_method_at(type,len,n); return m->name?m:NULL;
}
/* The method this type itself defines, or NULL when there is none or the type is not known. */
static Item *method_of(Lower *l,const char *type,const char *n) { const OwnMethod *m=known_method(l,type,n); return m?m->fn:NULL; }
static bool says_self(TypeExpr *t) {
    if (!t) return false;
    if (eq(t->name,"Self") || says_self(t->inner)) return true;
    for (int i=0;i<t->arg_count;i++) if (says_self(t->args[i])) return true;
    return false;
}
/* The function that `T::f` or `Self::f` names, of a type of the program. */
static Item *type_fn(Lower *l,Expr *target,const char *n,const char **type) {
    if (!target || target->path_len<2 || eq(target->path_segs[0],"std")) return NULL;
    *type=target->path_segs[target->path_len-2];
    if (eq(*type,"Self")) { Item *impl=impl_of(l,l->f->ast_item); *type=impl?impl->target_type:NULL; }
    return method_of(l,*type,n);
}
/* A type written in an `impl`, with the name of its type for `Self`. */
static TypeExpr *without_self(Lower *l,TypeExpr *t,const char *type) {
    if (!t || !says_self(t)) return t;
    TypeExpr *r=arena_alloc(l->a,sizeof(*r)); *r=*t;
    if (eq(t->name,"Self")) r->name=(char *)type;
    r->inner=without_self(l,t->inner,type);
    if (t->arg_count) r->args=arena_alloc(l->a,(size_t)t->arg_count*sizeof(*r->args));
    for (int i=0;i<t->arg_count;i++) r->args[i]=without_self(l,t->args[i],type);
    return r;
}
/* The functions that a method call on a value of this type may run, by number: one, or all of the name where the type is not known; -1 after the last. */
static int next_called(Lower *l,const char *type,const char *n,int at) {
    if (untold(type)) { at=at<0?clack_named(&l->s->fns,n):l->s->fns.next[at]; while (at>=0 && !l->s->all_fns[at]->is_method) at=l->s->fns.next[at]; return at; }
    const OwnMethod *m=at<0?known_method(l,type,n):NULL; return m && m->fn->is_method?m->number:-1;
}
/* The type an expression is known to have, by its name: as the type checker says, or else as found while lowering it. */
static char *said(Lower *l,Expr *e) {
    char *t=ty(e);
    if (!e || !untold(t) || !e->full) return t;
    return hole(behind_refs(e->full),LIBRARY)?"std":typename_of(l,e->full);
}
/* A method of the library's own types: no method of this program can be meant. Nobody writes a `clone` of a tuple or an array. */
static bool library_method(Lower *l,Expr *e,const char *n) {
    if (!e || e->kind!=EXPR_METHOD_CALL) return false;
    const Expr *on=e->callee?e->callee:e->lhs; const TypeExpr *t=on && eq(n,"clone")?on->full:NULL;
    while (t && t->inner && (t->kind==TY_REF || t->kind==TY_INFER)) t=t->inner;
    if (t && (t->kind==TY_TUPLE || t->kind==TY_ARRAY)) return true;
    return next_called(l,said(l,e->callee?e->callee:e->lhs),n,-1)<0;
}
/* Whether what a call returns can hold a reference: by the declared type where there is one. */
static bool result_refs(Lower *l,MirInst *call,const char *type) {
    Expr *e=call->expr_ref,*target=e?e->callee?e->callee:e->lhs:NULL;
    bool method=e && e->kind==EXPR_METHOD_CALL,declared=false;
    const char *on=method?said(l,target):NULL;
    if (e && (method || e->kind==EXPR_CALL)) for (int i=method?next_called(l,on,call->str_val,-1):clack_named(&l->s->fns,call->str_val);i>=0;i=method?next_called(l,on,call->str_val,i):l->s->fns.next[i]) {
        Item *f=l->s->all_fns[i]; Seen seen; seen_init(&seen,false,false,false);
        /* `Type::make(..)` names a function of a type, `make(..)` never does. */
        if (!method && f->is_method && (!target || target->path_len<2)) continue;
        if (type_refs(l->s,f->ret_type,&seen)) return true;
        if (says_self(f->ret_type)) { Item *impl=impl_of(l,f); seen.n=0; if (!impl || named_refs(l->s,impl->target_type,&seen)) return true; }
        declared=!f->generic_count;
    }
    if (method && (e->lends || eq(call->str_val,"iter") || eq(call->str_val,"iter_mut") || (eq(call->str_val,"as_str") && !(on && eq(on+strspn(on,"&"),"Json")))) && library_method(l,e,call->str_val)) return true;
    return !declared && text_refs(l->s,type,false);
}
/* The type of a place, also where the type checker left it open. */
static TypeExpr *place_type(Lower *l,Expr *e) {
    if (!e) return NULL;
    if (dereference(e)) { TypeExpr *t=place_type(l,operand(e)); return t && t->kind==TY_REF?t->inner:NULL; }
    Expr *base=e->lhs?e->lhs:e->callee;
    if (e->kind==EXPR_FIELD) return field_type(l,place_type(l,base),name(e));
    if (e->kind==EXPR_INDEX) return e->rhs && e->rhs->kind!=EXPR_RANGE?element_type(l,place_type(l,base)):NULL;
    return full_type(l,local_named(l,e));
}
static const char *call_name(Expr *e) { Expr *f=e->callee?e->callee:e->lhs; return f && f->str_val?f->str_val:""; }
/* The bytes of a text are the text itself: who has a part of them has borrowed that. */
static Expr *in_text(Expr *e) { return e && e->kind==EXPR_METHOD_CALL && eq(name(e),"as_bytes") && !e->arg_count && e->callee && e->callee->kind!=EXPR_STR?e->callee:e; }
/* `v[a..b]` of what is known to be a list. Code generation is told: only what is lent here is not copied there. */
static bool list_cut(Lower *l,Expr *e) {
    if (!e || e->kind!=EXPR_METHOD_CALL || !e->of_range || !eq(name(e),"slice")) return false;
    Expr *of=e->callee?e->callee:e->lhs; const char *said=ty(e);
    TypeExpr *t=behind_refs(of->full && complete(of->full)?of->full:of->known && complete(of->known)?of->known:place_type(l,of));
    if (t && t->kind!=TY_INFER) e->lent_cut=t->kind==TY_SLICE || t->kind==TY_ARRAY || (t->kind==TY_NAMED && eq(t->name,"Vec"));
    else { while (*said=='&') said++; e->lent_cut=eq(said,"Vec") || !strncmp(said,"Vec<",4) || *said=='['; }
    return e->lent_cut;
}
/* Whether a place lies behind a reference that is in a field or an element on the way, as `w.h.p` does where w.h is a `&mut`:
 * 1 yes, 0 no, -1 not known. */
static int behind_field(Lower *l,Expr *e) {
    int result=0;
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || dereference(e))) {
        e=dereference(e)?operand(e):e->lhs?e->lhs:e->callee;
        if (!e || (e->kind!=EXPR_FIELD && e->kind!=EXPR_INDEX)) continue;
        TypeExpr *t=place_type(l,e);
        if ((t && t->kind==TY_REF) || *ty(e)=='&') return 1;
        if (!t && eq(ty(e),"_")) result=-1;
    }
    return result;
}
static char *place_said(Lower *l,Expr *e) {
    TypeExpr *t=eq(ty(e),"_") || eq(ty(e),"&mut _")?place_type(l,e):NULL;
    return t && t->kind!=TY_INFER?typename_of(l,t):ty(e);
}
/* A reference to a reference, seen through to the last one, as an index and a call do it: `b[n..]` of a `&mut &[u8]` lends `**b`, not `*b`. */
static Expr *innermost(Lower *l,Expr *e) {
    for (TypeExpr *t=place_type(l,e);t && t->kind==TY_REF && t->inner && t->inner->kind==TY_REF;t=t->inner) {
        Expr *star=arena_alloc(l->a,sizeof(*star)); memset(star,0,sizeof(*star));
        star->kind=EXPR_UNARY; star->span=e->span; star->op=TOK_STAR; star->rhs=e; star->resolved_type=typename_of(l,t->inner); star->full=t->inner; e=star;
    }
    return e;
}
static Expr *reborrow(Lower *l,Expr *arg,bool mut) {
    char *said=place_said(l,arg);
    Expr *star=arena_alloc(l->a,sizeof(*star)),*ref=arena_alloc(l->a,sizeof(*ref));
    memset(star,0,sizeof(*star)); memset(ref,0,sizeof(*ref));
    star->kind=ref->kind=EXPR_UNARY; star->span=ref->span=arg->span;
    star->op=TOK_STAR; star->rhs=arg; star->resolved_type=said+5;
    ref->op=TOK_AMP; ref->is_mut_ref=mut; ref->rhs=star; ref->resolved_type=said;
    if (!mut) {
        size_t n=strlen(star->resolved_type)+2;
        ref->resolved_type=arena_alloc(l->a,n); snprintf(ref->resolved_type,n,"&%s",star->resolved_type);
    }
    return ref;
}
/* What a match, a loop or a method of the library goes through when it is a `&mut` with a name is lent (`&mut *x`), not given away. */
static Expr *lend(Lower *l,Expr *e) {
    bool through;
    return !e || strncmp(place_said(l,e),"&mut ",5) || place_root(l,e,&through)<0?e:reborrow(l,e,true);
}
/* Library methods whose result is a new value, with nothing of what the receiver holds in it. */
static bool makes_new(const char *n) {
    static const char *const fresh[]={"join","concat","to_string","position","find","rfind","count","sum","contains","contains_key","any","all",
        "starts_with","ends_with","len","keys","to_uppercase","to_lowercase","to_ascii_uppercase","to_ascii_lowercase","replace","replacen","chars","bytes","parse","is_empty",NULL};
    for (int i=0;fresh[i];i++) if (eq(n,fresh[i])) return true;
    return false;
}
/* A temporary that was read out of another place, step by step, leads back to the place it all came from. */
static int value_base(Lower *l,int x) {
    MirFunc *f=l->f; int from=-1;
    for (bool found=true;found && x>=0;) {
        found=false;
        for (int i=0;i<f->block_count && !found;i++) for (int j=0;j<f->blocks[i].inst_count;j++) {
            MirInst *in=&f->blocks[i].insts[j]; Expr *e=in->expr_ref;
            if (in->dst!=x || in->src1<0 || !e) continue;
            if (in->op==MIR_INDEX || (in->op==MIR_UNOP && (e->kind==EXPR_FIELD || dereference(e)))) { from=x=in->src1; found=true; }
            break;
        }
    }
    return from;
}
/* Where a `&T` is expected and a place that holds a T is named, code generation takes its address. So does this, and what comes of
 * it ends with the place. */
static Expr *as_wanted(Lower *l,Expr *e,TypeExpr *want) {
    bool through;
    if (!e || !want || want->kind!=TY_REF || (want->inner && eq(want->inner->name,"str")) || place_root(l,e,&through)<0) return e;
    TypeExpr *t=place_type(l,e); int need=0,have=0;
    if (!t) t=spelled(l,ty(e));
    if (!t || t->kind==TY_INFER) {  /* a library value: lent all the same, so it is borrowed */
        if (!e->looked_at) return e;
        t=NULL;
    }
    for (TypeExpr *r=want;r && r->kind==TY_REF;r=r->inner) need++;
    for (TypeExpr *r=t;r && r->kind==TY_REF;r=r->inner) have++;
    if (t && (have>=need || (!have && eq(t->name,"_")))) return e;
    const char *said=t?typename_of(l,t):"_"; size_t n=strlen(said)+8;
    Expr *ref=arena_alloc(l->a,sizeof(*ref)); memset(ref,0,sizeof(*ref));
    ref->kind=EXPR_UNARY; ref->op=TOK_AMP; ref->is_mut_ref=want->is_mut; ref->rhs=e; ref->span=e->span;
    ref->resolved_type=arena_alloc(l->a,n); snprintf(ref->resolved_type,n,"&%s%s",want->is_mut?"mut ":"",said);
    return ref;
}
/* The declared type of the i-th argument of something that keeps it: a variant, `Some`, `vec!`, `v.push(..)`. */
/* `Level::Some`: a case of an enum of the program, not the library's. */
static bool own_variant(Lower *l,Expr *target,const char *n) {
    if (!target || target->path_len<2) return false;
    NAMED(i,l->s->types,target->path_segs[target->path_len-2]) for (int j=0;enum_at(l->s,i) && j<enum_at(l->s,i)->variant_count;j++) if (eq(enum_at(l->s,i)->variants[j].name,n)) return true;
    return false;
}
static TypeExpr *kept_type(Lower *l,Expr *e,const char *n,Expr *target,int i,TypeExpr *want) {
    want=behind_refs(want);
    if (e->kind==EXPR_METHOD_CALL) {
        TypeExpr *on=place_type(l,target); on=behind_refs(on?on:target->full);
        if (!on || on->kind!=TY_NAMED || !library_method(l,e,n)) return NULL;
        if (eq(on->name,"Vec") && (eq(n,"push")?i==0:(eq(n,"insert") || eq(n,"set") || eq(n,"resize")) && i==1)) return element_type(l,on);
        if (eq(on->name,"Vec") && (eq(n,"extend") || (eq(n,"append") && !i))) return eq(n,"extend")?on:NULL;
        if (eq(on->name,"Map") && on->arg_count==2 && (eq(n,"insert") || eq(n,"set")) && i==1) return on->args[1];
        return (eq(on->name,"Option") || eq(on->name,"Result")) && on->arg_count && eq(n,"unwrap_or") && !i?on->args[0]:NULL;
    }
    bool named=want && want->kind==TY_NAMED,own=own_variant(l,target,n);
    if (e->kind==EXPR_MACRO_CALL) {
        TypeExpr *held=eq(n,"vec") && (i==0 || e->op!=TOK_SEMI) && named?element_type(l,want):NULL;
        if (!held && i && eq(n,"vec") && e->op!=TOK_SEMI) {  /* without a type written, the first element says it */
            TypeExpr *of=e->args[0]->full; if (!of || of->kind==TY_INFER) of=spelled(l,ty(e->args[0]));
            if (of && of->kind==TY_NAMED && number_width(of->name)) return of;
        }
        return held && !i && e->args[0]->kind==EXPR_ARRAY_REPEAT?new_type(l,TY_ARRAY,NULL,held):held;  /* `vec![x; n]` is made of an array */
    }
    if (named && !own && eq(want->name,"Option") && eq(n,"Some")) return want->arg_count?want->args[0]:NULL;
    if (named && !own && eq(want->name,"Result") && (eq(n,"Ok") || eq(n,"Err"))) return want->arg_count>(eq(n,"Err")?1:0)?want->args[eq(n,"Err")?1:0]:NULL;
    const char *owner=target && target->path_len>1?target->path_segs[target->path_len-2]:NULL;
    if (owner) NAMED(k,l->s->types,owner) if (enum_at(l->s,k) && !enum_at(l->s,k)->generic_count)
        for (int j=0;j<enum_at(l->s,k)->variant_count;j++) {
            EnumVariant *v=&enum_at(l->s,k)->variants[j];
            if (eq(v->name,n)) return i<v->tuple_count?v->tuple_types[i]:NULL;
        }
    return NULL;
}
/* The same for the i-th part of a struct, a tuple or an array being put together. */
static TypeExpr *part_type(Lower *l,Expr *e,int i,TypeExpr *want) {
    want=behind_refs(want);
    if (i<e->field_count) {
        const char *owner=e->path_len>1?e->path_segs[e->path_len-2]:NULL,*n=name(e);
        if (owner) NAMED(k,l->s->types,owner) if (enum_at(l->s,k) && !enum_at(l->s,k)->generic_count)
            for (int j=0;j<enum_at(l->s,k)->variant_count;j++) {
                EnumVariant *v=&enum_at(l->s,k)->variants[j];
                for (int m=0;eq(v->name,n) && m<v->struct_field_count;m++) if (eq(v->struct_fields[m].name,e->fields[i].name)) return v->struct_fields[m].type;
            }
        return field_type(l,spelled(l,ty(e)),e->fields[i].name);
    }
    if (e->kind==EXPR_TUPLE) return want && want->kind==TY_TUPLE && i-e->field_count<want->arg_count?want->args[i-e->field_count]:NULL;
    return element_type(l,want);
}
/* How many arguments a method of the library takes, where that is known. */
static bool method_args(TypeExpr *t,const char *said,const char *n,int *least,int *most) {
    t=behind_refs(t); while (*said=='&') said+=!strncmp(said,"&mut ",5)?5:1;
    const char *type=t && (t->kind==TY_ARRAY || t->kind==TY_SLICE)?"Vec":t && t->kind==TY_NAMED && t->name?t->name:said;
    if (clack_library_args(type,n,least,most)) return true;
    if (t && (eq(type,"Option") || eq(type,"Result")) && t->arg_count) return method_args(t->args[0],"_",n,least,most);  /* unwrapped on the way */
    return false;
}
/* Whether working this out may change something that has a name. */
static bool may_act(Expr *e) {
    if (!e) return false;
    if (e->kind==EXPR_CALL || e->kind==EXPR_METHOD_CALL || e->kind==EXPR_ASSIGN || e->kind==EXPR_CLOSURE || (e->kind==EXPR_UNARY && e->op==TOK_AMP && e->is_mut_ref)) return true;
    if (e->stmt_count || e->arm_count || e->kind==EXPR_FOR || e->kind==EXPR_WHILE || e->kind==EXPR_LOOP) return true;
    Expr *parts[]={e->lhs,e->rhs,e->callee,e->cond,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(*parts);i++) if (may_act(parts[i])) return true;
    for (int i=0;i<e->arg_count;i++) if (may_act(e->args[i])) return true;
    for (int i=0;i<e->field_count;i++) if (may_act(e->fields[i].value)) return true;
    return false;
}
/* `list[i].m(..)` is found before what stands in the parentheses is worked out, which must not change the list then. It is lent for that long. */
static void thrown_away(Lower *l,Expr *e) {
    if (!l->d->error_count) diag_add(l->d,DIAG_ERROR,"CL4001",e->span,"this would throw away linear values","Take them out one by one and use each.");
}
/* The library's methods that neither lose nor double what is linear in what they are called on. Any other is refused. */
static bool keeps_linear(const char *n,const TypeExpr *on) {
    static const char *const all[]={"len","is_empty","get","get_mut","first","last","iter","iter_mut","into_iter","as_slice","as_mut_slice","as_ref","as_mut",
        "push","pop","insert","remove","swap_remove","swap","reverse","append","extend","reserve","capacity","unwrap","expect","unwrap_err","ok","err",
        "is_some","is_none","is_ok","is_err","contains_key","keys","clone","slice",NULL};  /* the last two are answered elsewhere */
    if (on->kind==TY_NAMED && eq(on->name,"Map") && (eq(n,"insert") || eq(n,"remove"))) return false;  /* what was there before is lost */
    if (on->kind==TY_NAMED && eq(on->name,"Option") && eq(n,"insert")) return false;
    if (on->kind==TY_NAMED && eq(on->name,"JoinHandle")) return eq(n,"is_finished") || eq(n,"raw__");  /* `abort` would lose what it gives */
    for (int i=0;all[i];i++) if (eq(n,all[i])) return true;
    return false;
}
static int hold_list(Lower *l,Expr *e,Expr *target) {
    bool acts=false,through; for (int i=0;i<e->arg_count;i++) acts|=may_act(e->args[i]);
    if (!acts || l->f->ast_item->generic_count || place_root(l,target,&through)<0) return -1;
    Expr *list=NULL;
    for (Expr *at=target;at;at=at->kind==EXPR_UNARY?operand(at):at->lhs?at->lhs:at->callee) {
        if (at->kind==EXPR_INDEX) list=at->lhs;
        if (at->kind!=EXPR_INDEX && at->kind!=EXPR_FIELD && at->kind!=EXPR_UNARY) break;
    }
    if (!list) return -1;
    Expr *ref=arena_alloc(l->a,sizeof(*ref)); memset(ref,0,sizeof(*ref));
    ref->kind=EXPR_UNARY; ref->op=TOK_AMP; ref->rhs=list; ref->span=target->span; ref->resolved_type="&_";
    return lower(l,ref);
}
/* Whether this is surely a value that is copied: a number, a struct that is Copy, or an option of them. */
static bool number_like(Lower *l,TypeExpr *t) {
    if (!t || t->kind!=TY_NAMED) return false;
    if (number_width(t->name) || eq(t->name,"bool") || eq(t->name,"char")) return true;
    if ((eq(t->name,"Option") || eq(t->name,"Result")) && t->arg_count) { for (int i=0;i<t->arg_count;i++) if (!number_like(l,t->args[i])) return false; return true; }
    return copied(l,t)==1;
}
static bool is_handle(const TypeExpr *t) { while (t && t->kind==TY_REF) t=t->inner; return t && t->kind==TY_NAMED && eq(t->name,"JoinHandle"); }
/* `h.join()` of a task or a thread is `std::task::join(h)`. */
static bool joins(Lower *l,Expr *e,Expr *handle,TypeExpr *t) {
    static char *segs[]={"std","task","join"};
    if (!is_handle(t)) return false;
    Expr *f=arena_alloc(l->a,sizeof(*f)); memset(f,0,sizeof(*f));
    f->kind=EXPR_PATH; f->span=e->span; f->path_segs=segs; f->path_len=3; f->str_val="std::task::join"; f->resolved_type="fn";
    e->kind=EXPR_CALL; e->method_name=NULL; e->str_val=NULL; e->callee=f; e->lhs=e->rhs=NULL; e->resolved_type="_";
    e->args=arena_alloc(l->a,sizeof(*e->args)); e->args[0]=handle; e->arg_count=1;
    return true;
}
/* What waits for a task takes the handle, and gives all that the task gave. */
static bool takes_handle(Lower *l,Expr *f,int arg) {
    static const char *const all[]={"task::join","task::__await","task::__output","task::__part",NULL};
    const char *n=f && f->str_val && is_handle(full_type(l,arg))?clack_library_fn(f->str_val):NULL;
    for (int i=0;n && all[i];i++) if (eq(n,all[i])) return true;
    return false;
}
/* `f(&mut x, a)` that was `x.f(a)`: the place, which is only looked at until a is there. */
static Expr *lent_later(Lower *l,Expr *e) {
    Expr *first=e->was_method && e->arg_count>1?e->args[0]:NULL; bool through;
    if (!first || l->f->ast_item->generic_count) return NULL;
    bool made=first->kind==EXPR_UNARY && first->op==TOK_AMP && first->is_mut_ref; Expr *place=made?operand(first):first;
    if (place_root(l,place,&through)<0) return NULL;
    if (!made) {  /* a `&mut` with a name is lent on */
        TypeExpr *t=first->full?first->full:place_type(l,first); if (!t || t->kind!=TY_REF || !t->is_mut) return NULL;
        place=arena_alloc(l->a,sizeof(*place)); memset(place,0,sizeof(*place));
        place->kind=EXPR_UNARY; place->op=TOK_STAR; place->rhs=first; place->span=first->span; place->resolved_type="_";
    }
    for (Expr *at=place;at->kind==EXPR_FIELD || at->kind==EXPR_INDEX || dereference(at);at=dereference(at)?operand(at):at->lhs?at->lhs:at->callee)
        if (at->kind==EXPR_INDEX && at->rhs && at->rhs->kind!=EXPR_INT && at->rhs->kind!=EXPR_IDENT) return NULL;  /* it is worked out once */
    Expr *ref=arena_alloc(l->a,sizeof(*ref)); memset(ref,0,sizeof(*ref));
    ref->kind=EXPR_UNARY; ref->op=TOK_AMP; ref->rhs=place; ref->span=first->span; ref->resolved_type="&_";
    return ref;
}
/* `json.as_str().unwrap_or("")`: a part of what is there, which may be used twice, and not a text of its own. The type checker leaves the type
 * open, because older programs use `json.as_str()` as the text itself. */
static bool one_of_these(const char *n,const char *const *all);
static bool looked_at(const Expr *e) {
    static const char *const out[]={"unwrap","expect","unwrap_or",NULL};
    while (e && e->kind==EXPR_METHOD_CALL && one_of_these(e->method_name,out)) e=e->callee?e->callee:e->lhs;
    return e && e->kind==EXPR_METHOD_CALL && eq(e->method_name,"as_str") && !e->arg_count;
}
/* A library value may be copied between names but still owns storage that drop releases.
 * A view into a list, even inside an Option, does not own the underlying text. */
static bool drop_owner(const TypeExpr *t) {
    if (!t || t->kind==TY_REF || t->in_list) return false;
    if (t->library_owner || own_text(t) || t->handed_out || eq(t->name,"Json")) return true;
    if (t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result") || eq(t->name,"Vec")))
        for (int i=0;i<t->arg_count;i++) if (drop_owner(t->args[i])) return true;
    return false;
}
static int lower_call(Lower *l,Expr *e,TypeExpr *want) {
    bool method=e->kind==EXPR_METHOD_CALL;
    Expr *target=e->callee?e->callee:e->lhs;
    char *n=method?name(e):target?name(target):name(e);
    if (eq(n,"prove") && e->kind==EXPR_MACRO_CALL && e->arg_count==1) { emit(l,MIR_PROVE,-1,-1,-1,e->args[0]); return -1; }
    int count=e->arg_count+(int)method;
    int *args=arena_alloc(l->a,(count+1)*sizeof(int));
    bool json=!method && target && target->path_len==2 && eq(target->path_segs[0],"serde_json") && strlen(n)>2 && eq(n+strlen(n)-2,"__");  /* what `json!` is made of: it takes references */
    bool borrow=(e->kind==EXPR_MACRO_CALL && !eq(n,"vec")) || json;
    bool borrow_receiver=method,write_receiver=method && clack_mutates_receiver(n);
    int first=-1; bool lowered=false,through;
    if (method && target && untold(ty(target)) && !target->full) {  /* what it does depends on the type, which is found on the way */
        if (place_root(l,target,&through)>=0) target->full=place_type(l,target);
        else { first=lower(l,target); lowered=true; if (!open_block(l)) return -1; }
    }
    if (method && eq(n,"join") && !e->arg_count && joins(l,e,target,lowered?full_type(l,first):target->full?target->full:place_type(l,target))) {
        if (lowered) { l->done=target; l->done_x=first; }
        return lower_call(l,e,want);
    }
    Item *own=method?method_of(l,said(l,target),n):NULL;
    bool library=library_method(l,e,n);
    if (library && !e->arg_count && (eq(n,"iter_mut") || eq(n,"into_iter"))) {
        /* `x.iter_mut()` is `&mut x`, and `r.into_iter()` of a reference is `&*r` or `&mut *r`, as the type checker makes them where it knows
         * the type. The name of a view is a `&` in Rust; `*` of it, or a part of it, is not. */
        TypeExpr *on=lowered?full_type(l,first):target->full?target->full:place_type(l,target);
        bool again=eq(n,"into_iter"),refers=on && on->kind==TY_REF,view=!lowered && local_named(l,target)>=0 && frozen_root(l,target);
        if (!again || refers || view) {
            bool through; int root=lowered?-1:place_root(l,target,&through);
            if (!again && root>=0 && !through && l->f->locals[root].view && !is_ref(l,root)) refuse(l,target,true);  /* it would change a copy */
            Span at=e->span; Expr *of=target; memset(e,0,sizeof(*e));
            if (again && refers) {
                of=arena_alloc(l->a,sizeof(*of)); memset(of,0,sizeof(*of));
                of->kind=EXPR_UNARY; of->op=TOK_STAR; of->rhs=target; of->span=target->span; of->resolved_type="_";
            }
            e->kind=EXPR_UNARY; e->op=TOK_AMP; e->is_mut_ref=!again || (refers && on->is_mut && !view); e->rhs=of; e->span=at; e->resolved_type=e->is_mut_ref?"&mut _":"&_";
            if (lowered) { l->done=target; l->done_x=first; }
            return lower_any(l,e);
        }
    }
    if (method && eq(n,"set")) {  /* a Json is a handle: setting a key changes what it refers to, as with `&Json` */
        const char *on=said(l,target); while (*on=='&') on+=!strncmp(on,"&mut ",5)?5:1;
        if (eq(on,"Json")) write_receiver=false;
    }
    if (own) write_receiver=false;
    bool any_borrows=false;
    const char *on_type=method?said(l,target):NULL; bool one_only=false;
    for (int i=method && !own?next_called(l,on_type,n,-1):-1;own?!one_only:i>=0;i=own?-1:next_called(l,on_type,n,i)) {  /* where the type is not known, whatever any of them may do */
        Item *f=own?own:l->s->all_fns[i]; one_only=true;
        if (f->param_count && f->params[0].is_self) {
            borrow_receiver&=f->params[0].self_ref;
            any_borrows|=f->params[0].self_ref;
            write_receiver|=f->params[0].self_ref && f->params[0].self_mut;
        }
    }
    Item *known=method?own && own->param_count && own->params[0].is_self?own:NULL:user_fn(l,target,n),*foreign=NULL,*maybe=NULL;
    bool path=target && target->path_len>1;  /* never one of C */
    if (!known && !method && !path) NAMED(i,l->s->externs,n) foreign=l->s->all_extern_fns[i];
    if (method && !own && !library) { int i=next_called(l,said(l,target),n,-1); if (i>=0) maybe=l->s->all_fns[i]; }
    /* What the library does not keep it only looks at, so a `&mut` with a name is lent to it. */
    bool looks=method?library:e->kind==EXPR_CALL && !known && !foreign && !constructor(l,e,n);
    int held=-1;  /* the list the receiver is in, until the arguments are there */
    bool given_up=false,unsure=false;  /* the receiver, for good; whether that is behind a reference and perhaps holds a `&mut` */
    Expr *seen=method?NULL:lent_later(l,e); int looked=-1;
    if (seen) { looked=lower(l,seen); if (!open_block(l)) return -1; }
    int *order=NULL;
    if (foreign && !seen && !method) {  /* C is handed an address: that borrows nothing until the call, so `f(v.as_mut_ptr(), v.len())` is right */
        int put=0; order=arena_alloc(l->a,sizeof(*order)*(size_t)(count+1));
        for (int last=0;last<2;last++) for (int i=0;i<count;i++) if (e->args[i]->handed==last) order[put++]=i;
    }
    for (int k=0;k<count;k++) {
        int i=seen?(k+1)%count:order?order[k]:k;
        if (seen && !i && looked>=0) emit(l,MIR_NOP,-1,looked,-1,e)->str_val="held";
        Expr *arg=method && !i?target:e->args[i-(int)method];
        if (method && !i) {
            int x=lowered?first:lower(l,arg);
            if (!open_block(l)) return -1;
            if (x>=0 && (borrow_receiver || any_borrows) && (own || library || maybe) && !(library && consumes(n)) && !l->f->ast_item->generic_count && place_root(l,arg,&through)<0 && !is_ref(l,x) && *ty(arg)!='&') {
                /* `f().m()` is `(&f()).m()`: what `m` returns, or puts into another argument, may refer to it */
                Expr *ref=arena_alloc(l->a,sizeof(*ref)); memset(ref,0,sizeof(*ref));
                ref->kind=EXPR_UNARY; ref->op=TOK_AMP; ref->is_mut_ref=write_receiver; ref->rhs=arg; ref->span=arg->span; ref->resolved_type=write_receiver?"&mut _":"&_";
                l->done=arg; l->done_x=x; x=lower(l,ref);
                if (!open_block(l)) return -1;
            }
            if (!borrow_receiver || (library && consumes(n))) {
                TypeExpr *t=full_type(l,x);
                given_up=borrow_receiver && !(t && t->kind==TY_REF) && (sole(l->s,t) || (t && !l->f->ast_item->generic_count && drops_out(l,arg,t)));
                unsure=t && t->kind==TY_REF && sole(l->s,behind_refs(t))<0;
                x=take_receiver(l,x,arg);
                TypeExpr *on=full_type(l,x);
                if (library && consumes(n) && linear(l->s,on)) {
                    borrow_receiver=false;
                    if (on->kind==TY_NAMED && eq(on->name,"Result") && on->arg_count>1 && (eq(n,"ok") || eq(n,"err")) && linear(l->s,on->args[eq(n,"ok")])) thrown_away(l,e);
                }
            }
            args[0]=x;
            TypeExpr *whole=full_type(l,x);  /* what is a plain value is copied before the arguments are there */
            bool plain=whole && whole->kind!=TY_REF && number_like(l,whole) && (own?!own->params[0].self_ref:library || !maybe);
            if (!plain) held=hold_list(l,e,target);
            if (!open_block(l)) return -1;
        } else if (borrow) {
            /* Text only looks at what it shows: `&*r` of a `&mut` with a name, which may be there more than once. */
            TypeExpr *t=!l->f->ast_item->generic_count && place_root(l,arg,&through)>=0?arg->full?arg->full:place_type(l,arg):NULL;
            if (t && t->kind==TY_REF && t->is_mut) {
                Expr *of=arena_alloc(l->a,sizeof(*of)),*ref=arena_alloc(l->a,sizeof(*ref)); memset(of,0,sizeof(*of)); memset(ref,0,sizeof(*ref));
                of->kind=EXPR_UNARY; of->op=TOK_STAR; of->rhs=arg; of->span=arg->span; of->resolved_type="_";
                ref->kind=EXPR_UNARY; ref->op=TOK_AMP; ref->rhs=of; ref->span=arg->span; ref->resolved_type="&_";
                args[i]=lower(l,ref);
            } else args[i]=lower(l,arg);
        }
        else if (e->intrinsic_drop) args[i]=lower_value(l,arg,NULL);
        else {
            Item *f=known?known:foreign?foreign:maybe;
            TypeExpr *into=f && !f->generic_count && i<f->param_count?f->params[i].type:known?NULL:kept_type(l,e,n,target,i-(int)method,want);
            if (maybe && into && into->kind!=TY_REF) into=NULL;
            args[i]=lower_value(l,looks && !into?lend(l,arg):arg,into);
        }
        if (!open_block(l)) return -1;
        if (args[i]>=0 && !borrow && !(borrow_receiver && !i)) { int slot=temp(l,arg); transfer(l,slot,args[i],arg); args[i]=slot; }
    }
    if (held>=0) emit(l,MIR_NOP,-1,held,-1,e)->str_val="held";
    if (method && library && !l->f->ast_item->generic_count) {
        TypeExpr *on=full_type(l,args[0]),*held=element_type(l,on);
        if (eq(n,"clone") || eq(n,"slice") || eq(n,"alias__")) {
            int one=sole(l->s,behind_refs(on)); unsure=one<0;
            if (linear(l->s,behind_refs(on)) && !l->d->error_count) diag_add(l->d,DIAG_ERROR,"CL4002",e->span,"a linear value cannot be copied","It is used exactly once. Lend it (`&x`) instead.");
            if (one>0) { held_fast(l->late,e,true); l->late->clone|=l->late->at==e; }
        }
        e->lends=e->wants_place && held && held->kind!=TY_REF?LENDS_PLACE:lends_element(n) && held && sole(l->s,held)==1?held->kind==TY_REF?LENDS_READING:LENDS_PLACE:LENDS_NOTHING;
    }
    if ((borrow_receiver || write_receiver) && !given_up) {
        int root=place_root(l,target,&through);
        bool named=root>=0;
        if (!named) root=value_base(l,args[0]);
        if (root>=0 && root!=args[0]) { MirInst *owner=emit(l,MIR_NOP,-1,root,-1,e); owner->bin_op=write_receiver?TOK_MUT:TOK_AMP; owner->str_val="owner"; owner->part=named?field_path(l,target):NULL; owner->int_val=through || is_ref(l,root) || behind_field(l,target)>0; }
    }
    bool ffi=false;
    if (!method && !path && !known) ffi=clack_named(&l->s->externs,n)>=0;
    for (int i=0;i<count;i++) {
        MirInst *a=emit(l,borrow || (borrow_receiver && !i)?MIR_NOP:MIR_MOVE,-1,args[i],-1,e);
        a->str_val="arg"; a->int_val=i;
        if (!i && borrow_receiver) a->bin_op=write_receiver?TOK_MUT:TOK_AMP;
    }
    /* Where the type checker did not know the type of the receiver, nobody has counted the arguments yet. */
    if (method && !l->f->ast_item->generic_count && !l->d->error_count) {
        int least,most;
        if (own) least=most=own->param_count-(own->params && own->param_count && own->params[0].is_self);
        if ((own || (library && method_args(target->full,ty(target),n,&least,&most))) && (e->arg_count<least || e->arg_count>most))
            diag_add(l->d,DIAG_ERROR,"CL3006",e->span,clack_arity_message(l->a,n,least,most,e->arg_count),clack_arity_note(n,e->arg_count));
    }
    if (method && library && !l->f->ast_item->generic_count) {
        TypeExpr *on=behind_refs(full_type(l,args[0]));
        if (linear(l->s,on) && !keeps_linear(n,on)) thrown_away(l,e);
    }
    if (!l->f->ast_item->generic_count && !borrow && (method?library && !eq(n,"push") && !eq(n,"insert") && !eq(n,"append") && !eq(n,"extend"):e->kind==EXPR_CALL && path && !known && !constructor(l,e,n) && !type_fn(l,target,n,&(const char *){NULL})))
        for (int i=method;i<count;i++) if (args[i]>=0 && linear(l->s,full_type(l,args[i])) && !takes_handle(l,target,args[i])) thrown_away(l,e);  /* the library knows nothing of it */
    if (method && write_receiver) {
        TypeExpr *whole=behind_refs(target?target->full:NULL);
        if (!(library && ((whole && eq(whole->name,"Json")) || !strcmp(said(l,target)+strspn(said(l,target),"&"),"Json")))) changes(l,target,true);
    }
    /* Which function this is depends on a type nobody knows: one of them wants a `&mut`. */
    if (method && !own && !library && untold(said(l,target))) NAMED(i,l->s->fns,n) {
        Item *f=l->s->all_fns[i];
        for (int j=1;f->is_method && j<f->param_count && j<=e->arg_count;j++) must_fit(l,f->params[j].type,full_type(l,args[j]),e->args[j-1]);
    }
    /* The type checker took the only method of this name for this one; it is the library's. */
    bool other=method && library && untold(ty(target));
    if (other) { other=false; NAMED(i,l->s->fns,n) other|=l->s->all_fns[i]->is_method; }
    if (other) e->resolved_type="_";
    const char *of=NULL; Item *made_by=method || known || constructor(l,e,n)?NULL:type_fn(l,target,n,&of);
    int dst=temp(l,e);
    if (!method && constructor(l,e,n)) wrap_linear(l,dst,args,count);
    MirInst *call=emit(l,ffi?MIR_FFI_CALL:MIR_CALL,dst,-1,-1,e);
    call->int_val=count; call->str_val=n;
    if (e->intrinsic_drop && args[0]>=0) {  /* what the library gave goes by the name of a copy, and ends here all the same */
        int root=place_root(l,e->args[0],&through); const TypeExpr *t=full_type(l,args[0]);
        if (root>=0 && !through && l->f->locals[root].is_copy) {
            bool moves=e->args[0]->kind==EXPR_IDENT && !is_ref(l,root) && drop_owner(t);
            if (moves || hole(t,LIBRARY) || carries(t)) {
                MirInst *end=emit(l,MIR_NOP,-1,root,-1,e); end->str_val="dropped"; end->int_val=moves;
            }
        }
    }
    if (library && unsure && !l->f->ast_item->generic_count) {  /* seen by what the result holds */
        MirInst *out=emit(l,MIR_NOP,-1,-1,dst,e); out->str_val="take"; out->int_val=HELD_FAST;
    }
    if (known && !method && !known->generic_count) set_refs(l,dst,known->ret_type);
    if (known && !known->generic_count) { if (known->ret_type && complete(known->ret_type)) typed(l,dst,known->ret_type); }
    else if (method && library) {
        TypeExpr *r=library_result(l,full_type(l,args[0]),n);
        if ((own_text(full_type(l,args[0])) || (r && r->handed_out)) && !strncmp(n,"unwrap_or",9) && count>1) { const TypeExpr *t=full_type(l,args[1]); if (!own_text(t) && !(t && t->kind==TY_NAMED && eq(t->name,"String"))) r=new_type(l,TY_INFER,LIBRARY,NULL); }  /* what it gives instead may be a `&` */
        /* Specialization lowers `&String` to `&str`. A clone of the String owns its text, unlike a copy of a `&str`. */
        if (eq(n,"clone") && r && r->kind==TY_NAMED && eq(r->name,"str")) {
            const TypeExpr *own=found_out(e->known);
            if (own && own->kind==TY_NAMED && eq(own->name,"String")) r=text_out(l);
        }
        const TypeExpr *said=(!r || (hole(r,LIBRARY) && !r->text)) && !looked_at(e)?found_out(e->known):NULL;
        if (said && said->kind==TY_NAMED && eq(said->name,"String")) r=new_type(l,TY_NAMED,"String",NULL);  /* `s.to_uppercase()`: a text of its own, that parts are cut from */
        if (e->wants_place && e->lends==LENDS_PLACE && r && eq(r->name,"Option") && r->arg_count && r->args[0]->kind!=TY_REF) r=container_of(l,"Option",new_type(l,TY_REF,NULL,r->args[0]),NULL);
        typed(l,dst,r);
    }
    else if (made_by) {
        TypeExpr *r=without_self(l,made_by->ret_type,of);
        if (r && complete(r)) typed(l,dst,r);
    }
    else if (!method && !count && ((eq(n,"vec") && e->kind==EXPR_MACRO_CALL) || (eq(n,"new") && target && target->path_len>1 && (eq(ty(e),"Vec") || eq(ty(e),"Map"))))) {
        bool map=eq(ty(e),"Map");
        TypeExpr *t=container_of(l,map?"Map":"Vec",or_nothing(l,NULL),map?or_nothing(l,NULL):NULL);
        if (map) t->args[0]=new_type(l,TY_NAMED,"String",NULL);
        typed(l,dst,t);
    }
    else if (!method && !known && count==1 && eq(n,"from") && target && target->path_len==2 && eq(target->path_segs[0],"Vec") && element_type(l,full_type(l,args[0])))
        typed(l,dst,container_of(l,"Vec",element_type(l,full_type(l,args[0])),NULL));  /* `Vec::from([a, b])` */
    else if (!method && !known && !ffi && !constructor(l,e,n)) {
        const char *path=target?target->str_val:NULL;
        if (target && target->path_len>1) {
            size_t size=1; for (int i=0;i<target->path_len;i++) size+=strlen(target->path_segs[i])+2;
            char *all=arena_alloc(l->a,size); *all=0;
            for (int i=0;i<target->path_len;i++) { if (i) strcat(all,"::"); strcat(all,target->path_segs[i]); }
            path=all;
        }
        const char *t=path?clack_library_type(path):NULL;
        if (eq(n,"%partial_cmp")) typed(l,dst,container_of(l,"Option",new_type(l,TY_NAMED,"Ordering",NULL),NULL));
        TypeExpr *r=t?spelled(l,t):NULL,*other=new_type(l,TY_INFER,LIBRARY,NULL);
        /* Only a Json matters: it is changed through a `&` as well. Of the rest it is enough that there is no reference in it, and none
         * can be put into a `String`. */
        if (r && (((eq(r->name,"Option") || eq(r->name,"Result")) && r->arg_count && eq(r->args[0]->name,"String")))) { other->args=arena_alloc(l->a,sizeof(*other->args)); other->args[0]=new_type(l,TY_NAMED,"String",NULL); other->arg_count=1; }
        other->library_owner=r && copied(l,r)==0;
        TypeExpr *texts=r && r->arg_count && (eq(r->name,"Vec") || (r->args[0]->kind==TY_NAMED && eq(r->args[0]->name,"Vec")))?texts_out(l,r):NULL;  /* what is taken out of the list is a text like any other */
        /* Keep the runtime struct name even without generic inference: field_type needs it. */
        if (eq(t,"ClackHttpResponse") || eq(t,"ClackCmdOutput")) { r=new_type(l,TY_NAMED,t,NULL); r->library_owner=true; }
        else if (texts) r=texts;
        else if (r && r->arg_count && eq(r->args[0]->name,"Json")) r=container_of(l,r->name,r->args[0],r->arg_count>1?other:NULL);
        else if (!r || (!eq(r->name,"Json") && !eq(r->name,"String") && (!number_width(r->name) || *r->name=='f') && !eq(r->name,"bool"))) r=other;  /* a handle of a mutex is a number; a decimal one is as wide as is wanted */
        if (r && r!=other && !texts && eq(r->name,"String")) r=text_out(l);
        if (target && target->path_len==2 && eq(target->path_segs[0],"serde_json")) { TypeExpr *made=serde_result(l,e,n); if (made) r=made; }
        typed(l,dst,r);
    }
    else if (!method && count && !own_variant(l,target,n)) {
        TypeExpr *first=full_type(l,args[0]);
        if (eq(n,"Some")) {
            const Expr *lent=e->lends_place;  /* what `as_ref()` became: it holds a `&`, however the name in it is seen */
            if (first && lent && lent->kind==EXPR_UNARY && lent->op==TOK_AMP && !lent->is_mut_ref && first->kind!=TY_REF && first->kind!=TY_INFER && !(first->kind==TY_NAMED && (eq(first->name,"String") || eq(first->name,"str")))) first=new_type(l,TY_REF,NULL,first);
            typed(l,dst,container_of(l,"Option",first,NULL));
        }
        else if (eq(n,"Ok")) typed(l,dst,container_of(l,"Result",first,or_nothing(l,NULL)));
        else if (eq(n,"Err")) typed(l,dst,container_of(l,"Result",or_nothing(l,NULL),or_unsaid(l,first)));
        else if (eq(n,"vec") && e->kind==EXPR_MACRO_CALL) {
            if (e->op!=TOK_SEMI) first=common_type(l,args,count,e);
            if (e->args[0]->kind==EXPR_ARRAY_REPEAT) first=first && first->kind==TY_ARRAY?first->inner:NULL;  /* `vec![x; n]` is read as `vec![[x; n]]` */
            typed(l,dst,container_of(l,"Vec",first,NULL));
        }
    }
    const char *whole_name=!method && target?target->str_val:NULL;
    bool leaves=(known && known->ret_type && known->ret_type->kind==TY_NAMED && eq(known->ret_type->name,"!")) ||
        (!known && !made_by && !ffi && whole_name && (eq(whole_name,"process::exit") || eq(whole_name,"std::process::exit")));
    if (leaves || ((eq(n,"panic")||eq(n,"todo")||eq(n,"unimplemented")||eq(n,"unreachable")) && !method && !known && !made_by && !ffi)) {  /* not one of the program */
        cleanup(l,NULL,-1,e); l->f->blocks[l->b].term=TERM_PANIC;
    }
    return dst;
}
static TokenKind compound(TokenKind k) {
    switch (k) {
    case TOK_PLUSEQ:return TOK_PLUS; case TOK_MINUSEQ:return TOK_MINUS; case TOK_STAREQ:return TOK_STAR;
    case TOK_SLASHEQ:return TOK_SLASH; case TOK_PERCENTEQ:return TOK_PERCENT;
    case TOK_AMPEQ:return TOK_AMP; case TOK_PIPEEQ:return TOK_PIPE; case TOK_CARETEQ:return TOK_CARET;
    case TOK_SHLEQ:return TOK_SHL; case TOK_SHREQ:return TOK_SHR;
    default:return TOK_EQ;
    }
}
/* The type checker asks for a `mut` variable or a `&mut` on the way to what is assigned, and leaves it to this where it does not know a type.
 * True when it knew. */
static bool can_assign(Lower *l,Expr *place) {
    Expr *e=place; bool knew=true;
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || dereference(e))) {
        bool star=dereference(e);
        e=star?operand(e):e->lhs?e->lhs:e->callee;
        if (!e || *ty(e)=='&') return knew && !untold(ty(e));
        if (!eq(ty(e),"_")) { if (star) return knew; continue; }
        Reach on=outermost(e->full,"_");
        if (on!=REACH_OWNED) return false;  /* `changes` looks at what kind of reference it is */
        if (!star) { knew=false; continue; }
        if (!l->d->error_count) diag_add(l->d,DIAG_ERROR,"CL3008",place->span,"assignment to an immutable place","This is not a reference, so there is nothing `*` could change.");
        return false;
    }
    int root=local_named(l,e);
    if (knew || (root>=0 && l->f->locals[root].is_mut)) return true;
    if (root<0 && e && (e->kind==EXPR_IDENT || e->kind==EXPR_PATH)) return true;  /* a static */
    /* What a call gives is nobody else's: a MutexGuard, a RefMut; and so is what comes out of a `?` or a block. */
    if (e && (e->kind==EXPR_CALL || e->kind==EXPR_METHOD_CALL || e->kind==EXPR_TRY || e->kind==EXPR_BLOCK || e->kind==EXPR_MATCH || e->kind==EXPR_IF || e->kind==EXPR_UNSAFE)) return true;
    if (l->d->error_count) return false;
    if (root>=0 && !l->f->locals[root].is_param && clack_not_mut(l->d,l->s->ss,l->a,place->span,"assignment to an immutable place",l->f->locals[root].name,l->f->locals[root].span)) return false;
    diag_add(l->d,DIAG_ERROR,"CL3008",place->span,"assignment to an immutable place","Use let mut or a mutable reference.");
    return false;
}
/* Whether this is a struct of the program without such a field. */
static bool no_field(Lower *l,TypeExpr *t,const char *field) {
    if (!t || t->kind!=TY_NAMED || !field) return false;
    NAMED(i,l->s->types,t->name) {
        Item *it=struct_at(l->s,i);
        if (!it) continue;
        for (int j=0;j<it->field_count;j++) if (eq(it->fields[j].name,field)) return false;
        return true;
    }
    return false;
}
/* Whether this names a type of the program or of the library, not a parameter or something unknown. */
static bool names_type(Lower *l,TypeExpr *t) {
    static const char *const made[]={"i8","i16","i32","i64","i128","isize","u8","u16","u32","u64","u128","usize","f32","f64","bool","char","String","str","Vec","Map","Option","Result",NULL};
    if (!t || t->kind!=TY_NAMED || !t->name) return false;
    for (int i=0;made[i];i++) if (eq(t->name,made[i])) return true;
    return clack_named(&l->s->types,t->name)>=0;
}
/* Whether one type is surely not the other. Of two numbers only `numbers` says so: a literal is as wide as is wanted. */
static bool apart(Lower *l,TypeExpr *a,TypeExpr *b,bool numbers) {
    a=behind_refs(a); b=behind_refs(b);
    if (!a || !b || a->kind==TY_INFER || b->kind==TY_INFER) return false;
    bool named=a->kind==TY_NAMED,also=b->kind==TY_NAMED,list=a->kind==TY_ARRAY || a->kind==TY_SLICE,lists=b->kind==TY_ARRAY || b->kind==TY_SLICE;
    if ((named && !names_type(l,a)) || (also && !names_type(l,b))) return false;
    if (list && lists) return apart(l,a->inner,b->inner,numbers);
    if (named && also && (eq(a->name,"str") || eq(a->name,"String")) && (eq(b->name,"str") || eq(b->name,"String"))) return false;
    if (named && also && !eq(a->name,b->name)) return number_width(a->name) && number_width(b->name)?numbers:true;
    if (a->kind!=b->kind) return (named || also) && !(named?a:b)->arg_count?true:a->kind==TY_TUPLE || b->kind==TY_TUPLE;
    if (a->kind==TY_TUPLE && a->arg_count!=b->arg_count) return true;
    for (int i=0;i<a->arg_count && i<b->arg_count;i++) if (apart(l,a->args[i],b->args[i],numbers)) return true;
    return false;
}
/* A type as it is written, for a message. */
static char *written(Lower *l,TypeExpr *t) {
    if (!t || !t->arg_count) return typename_of(l,t);
    StrBuf b={0}; bool tuple=t->kind==TY_TUPLE;
    sb_push_str(&b,tuple?"(":t->name); if (!tuple) sb_push_char(&b,'<');
    for (int i=0;i<t->arg_count;i++) { if (i) sb_push_str(&b,", "); sb_push_str(&b,written(l,t->args[i])); }
    sb_push_char(&b,tuple?')':'>');
    char *r=arena_strndup(l->a,b.data,b.len); sb_free(&b); return r;
}
/* What is assigned through a reference whose type only became known here is of that type. */
static void assigned(Lower *l,TypeExpr *want,Expr *e) {
    TypeExpr *is=e?e->full:NULL;
    if (e && (!is || is->kind==TY_INFER)) is=spelled(l,ty(e));
    bool named=e && (e->kind==EXPR_IDENT || e->kind==EXPR_FIELD || e->kind==EXPR_PATH);
    if (!l->d->error_count && !(want && want->kind==TY_REF) && !(number_width(want?want->name:NULL) && number_width(is?is->name:NULL)) && apart(l,want,is,named)) {
        char *wanted=written(l,want),*found=written(l,is);
        size_t n=strlen(wanted)+strlen(found)+40; char *msg=arena_alloc(l->a,n);
        snprintf(msg,n,"type mismatch: expected %s, found %s",wanted,found);
        diag_add(l->d,DIAG_ERROR,"CL3003",e->span,msg,NULL);
        return;
    }
    static const char *const plain[]={"i8","i16","i32","i64","i128","isize","u8","u16","u32","u64","u128","usize","f32","f64","bool","char","String",NULL};
    bool one=false;
    for (int i=0;want && want->kind==TY_NAMED && plain[i];i++) one|=eq(want->name,plain[i]);
    if (!one || !e || l->d->error_count) return;
    bool sum=e->kind==EXPR_BINARY && (e->op==TOK_PLUS || e->op==TOK_MINUS || e->op==TOK_STAR || e->op==TOK_SLASH || e->op==TOK_PERCENT || e->op==TOK_AMP || e->op==TOK_PIPE || e->op==TOK_CARET);
    if (sum || (e->kind==EXPR_BINARY && (e->op==TOK_SHL || e->op==TOK_SHR))) {  /* as wide as what is in it, a literal as wide as needed */
        for (int i=0;i<1+sum;i++) { Expr *one_=i?e->rhs:e->lhs; if (*ty(one_)!='&' || !untold(ty(one_))) assigned(l,want,one_); }  /* `*o = b + 1.0` of a b that is lent: what it refers to counts */
        return;
    }
    if (e->kind==EXPR_UNARY && e->op==TOK_MINUS && operand(e) && operand(e)->kind!=EXPR_INT) { assigned(l,want,operand(e)); return; }
    char *got=ty(e);
    if (untold(got) && e->full && e->full->kind==TY_NAMED && e->full->name) got=e->full->name;
    clack_check_type(l->a,l->d,e,want->name,got);
}
/* ---- where a task can be stopped ----
 * An `.await` is left for good when the task is aborted or its time is up, and nothing after it runs. So nothing linear may be
 * held there: it would never be used. That is an edge from each such place to the end of the operation of task::timeout, or
 * out of the function. Only programs that have linear types need these edges. */
typedef struct Stop { int end,dst,from; Loop *loop; } Stop;
typedef struct { const SemaProgram *s; Late *late; bool more; } Stopping;
static void reaches(Stopping *r,Expr *e,bool inside) {
    if (!e) return;
    inside|=e->stop_scope;
    if (e->kind==EXPR_CLOSURE) { reaches(r,e->rhs,inside || (e->task && e->task_moves && r->late->aborts)); return; }
    bool names=e->kind==EXPR_IDENT || e->kind==EXPR_PATH || e->kind==EXPR_METHOD_CALL;
    if (names && eq(name(e),"abort") && !r->late->aborts && (e->kind==EXPR_METHOD_CALL || (e->path_len>1 && eq(e->path_segs[e->path_len-2],"task")))) r->late->aborts=r->more=true;
    if (inside && names && name(e)) NAMED(i,r->s->fns,name(e)) if (!r->late->stops[i]) r->late->stops[i]=r->more=true;
    Expr *parts[]={e->lhs,e->rhs==e->then_branch?NULL:e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr==e->then_branch || e->tail_expr==e->rhs?NULL:e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(*parts);i++) reaches(r,parts[i],inside);
    for (int i=0;i<e->arg_count;i++) reaches(r,e->args[i],inside);
    for (int i=0;i<e->field_count;i++) reaches(r,e->fields[i].value,inside);
    for (int i=0;i<e->arm_count;i++) { reaches(r,e->arms[i].guard,inside); reaches(r,e->arms[i].body,inside); }
    for (int i=0;i<e->stmt_count;i++) if (e->stmts[i]) { reaches(r,e->stmts[i]->let_init,inside); reaches(r,e->stmts[i]->expr,inside); }
}
static void find_stops(Arena *a,const SemaProgram *s,Late *late) {
    bool any=false;
    for (int i=0;i<s->struct_count;i++) any|=s->all_structs[i]->is_linear;
    for (int i=0;i<s->enum_count;i++) any|=s->all_enums[i]->is_linear;
    if (!any) return;
    late->stops=arena_alloc(a,sizeof(bool)*(size_t)(s->fn_count+1)); memset(late->stops,0,sizeof(bool)*(size_t)(s->fn_count+1));
    Stopping r={.s=s,.late=late};
    clack_slice_stops(s,late->stops,&late->aborts,false);
    bool *been=arena_alloc(a,sizeof(bool)*(size_t)(s->fn_count+1)),all=true; memset(been,0,sizeof(bool)*(size_t)(s->fn_count+1));
    do {  /* once more only where the first look did not know that it can be stopped */
        bool aborts=late->aborts; r.more=false;
        for (int i=0;i<s->fn_count;i++) if (all || (late->stops[i] && !been[i])) { been[i]=late->stops[i]; reaches(&r,s->all_fns[i]->body,late->stops[i]); }
        all=aborts!=late->aborts;
    } while (r.more);
}
static void may_stop(Lower *l,Expr *e) {
    if (!l->late || !l->late->stops || !open_block(l) || !(l->stop || l->stoppable)) return;
    Stop *s=l->stop; int on=block(l),out=block(l);
    for (Loop *in=l->loop;in && !(s && in==s->loop);in=in->outer) if (in->owes) left_early(l,e);
    branch(l,-1,NULL,on,out); l->b=out;
    MirInst *here=emit(l,MIR_NOP,-1,-1,-1,e); here->str_val="stopped"; here->int_val=s?s->from:0;
    if (s) { emit(l,MIR_NOP,s->dst,-1,-1,e); jump(l,s->end); }
    else l->f->blocks[l->b].term=TERM_PANIC;
    l->b=on;
}
/* The operation of task::timeout: where it is stopped, what comes after it goes on. */
static int lower_timed(Lower *l,Expr *e) {
    Stop *around=l->stop,here={.dst=temp(l,e),.end=block(l),.loop=l->loop};
    here.from=l->f->local_count; l->stop=&here; e->stop_scope=false;
    int x=lower(l,e);
    e->stop_scope=true; l->stop=around;
    if (open_block(l)) { if (x>=0) transfer(l,here.dst,x,e); else emit(l,MIR_NOP,here.dst,-1,-1,e); }
    jump(l,here.end); l->b=here.end;
    return here.dst;
}
static int lower(Lower *l,Expr *e) {
    if (e && e==l->done) { l->done=NULL; l->want=NULL; return l->done_x; }
    if (e && e->stop_scope && l->late && l->late->stops && open_block(l)) return lower_timed(l,e);
    int x=lower_any(l,e);
    if (e && e->awaited) may_stop(l,e);
    if (e && x>=0 && !l->f->ast_item->generic_count) e->full=full_type(l,x);
    return x;
}
static int lower_any(Lower *l,Expr *e) {
    TypeExpr *want=l->want; l->want=NULL;
    if (!e || !open_block(l)) return -1;
    int dst,x,y;
    switch (e->kind) {
    case EXPR_IDENT: case EXPR_PATH:
        x=local_named(l,e);
        if (x>=0) return x;
        dst=temp(l,e); emit(l,MIR_NOP,dst,-1,-1,e)->str_val=name(e);
        if (eq(name(e),"None") && eq(ty(e),"Option")) typed(l,dst,container_of(l,"Option",e->targ_count==1?e->targs[0]:or_nothing(l,NULL),NULL));
        else for (int i=0;i<l->s->const_count;i++) if (l->s->all_consts[i]->value_type && eq(l->s->all_consts[i]->name,name(e))) typed(l,dst,l->s->all_consts[i]->value_type);
        return dst;
    case EXPR_INT: case EXPR_CHAR: case EXPR_BOOL:
        dst=temp(l,e); emit(l,e->kind==EXPR_BOOL?MIR_CONST_BOOL:MIR_CONST_INT,dst,-1,-1,e)->int_val=e->kind==EXPR_BOOL?e->bool_val:e->int_val; return dst;
    case EXPR_FLOAT: dst=temp(l,e); emit(l,MIR_CONST_FLOAT,dst,-1,-1,e)->float_val=e->float_val; return dst;
    case EXPR_STR: dst=temp(l,e); emit(l,MIR_CONST_STR,dst,-1,-1,e)->str_val=e->str_val; return dst;
    case EXPR_BLOCK: return lower_block(l,e,want);
    case EXPR_IF: return lower_if(l,e,false,want);
    case EXPR_MATCH: return lower_match(l,e,want);
    case EXPR_WHILE: case EXPR_LOOP: case EXPR_FOR: return lower_loop(l,e,want);
    case EXPR_RETURN:
        if (l->here) { x=lower_value(l,operand(e),l->here->ret); finish_here(l,x,e,true); return -1; }
        x=lower_value(l,operand(e),l->f->ast_item->ret_type); finish(l,x,e); return -1;
    case EXPR_CONTINUE: case EXPR_BREAK:
        {
            Loop *to=l->loop;  /* the innermost that is no labelled block, or the one with this label */
            while (to && (e->label?!eq(to->of->label,e->label):to->of->labelled_block)) to=to->outer;
            if (!to) return -1;
            for (Loop *in=l->loop;in;in=in->outer) { if (in->owes && (in!=to || e->kind==EXPR_BREAK)) left_early(l,e); if (in==to) break; }
            if (e->kind==EXPR_BREAK && operand(e)) {
                x=lower_value(l,operand(e),to->want);
                if (!open_block(l)) return -1;
                TypeExpr *given=x>=0 && to->of->refs?full_type(l,x):NULL;
                if (given && given->kind!=TY_REF && given->kind!=TY_INFER) typed(l,to->dst,new_type(l,TY_REF,NULL,given));
                if (x<0) emit(l,MIR_NOP,to->dst,-1,-1,e); else transfer(l,to->dst,x,operand(e));
            } else if (e->kind==EXPR_BREAK && to->dst>=0) emit(l,MIR_NOP,to->dst,-1,-1,e);  /* `break 'a;` of a block without a value */
            cleanup(l,to->scope,-1,e);
            jump(l,e->kind==EXPR_BREAK?to->exit:to->head);
        }
        return -1;
    case EXPR_ASSIGN: {
        x=lower(l,e->lhs);
        if (compound(e->op)==TOK_EQ && open_block(l) && e->lhs && e->lhs->kind==EXPR_FIELD) {  /* named to be written: it may be empty */
            MirBlock *at=&l->f->blocks[l->b];
            int i=at->inst_count,in_=-1; bool parts=way_out(l,e->lhs,&in_)==PART_OF && in_>=0;
            for (Expr *of=e->lhs;i>0 && of && of->kind==EXPR_FIELD && at->insts[i-1].expr_ref==of;of=parts?of->lhs?of->lhs:of->callee:NULL) at->insts[--i].only_named=true;  /* and so are the parts it is in */
        }
        y=compound(e->op)==TOK_EQ?lower_value(l,e->rhs,place_type(l,e->lhs)):lower(l,e->rhs);
        if (!open_block(l)) return -1;
        bool through;
        int root=place_root(l,e->lhs,&through);
        char *part=root>=0?field_path(l,e->lhs):NULL;
        if (compound(e->op)!=TOK_EQ) emit(l,MIR_BINOP,x,x,y,e)->bin_op=compound(e->op);
        else {
            int late=local_named(l,e->lhs); late=late>=0?l->f->locals[late].once:0;
            if (late) emit(l,MIR_MOVE,-1,late-1,-1,e);
            if (x>=0 && x!=y && !l->f->locals[x].is_copy) emit(l,MIR_DROP,-1,x,-1,e);
            transfer(l,x,y,e);
        }
        bool open=!l->f->ast_item->generic_count && !can_assign(l,e->lhs);
        changes(l,e->lhs,false);
        if (open && eq(ty(e->lhs),"_")) assigned(l,place_type(l,e->lhs),e->rhs);
        if (root<0) root=value_base(l,x);  /* `f(h).p = ..` writes to what the call returned a reference to */
        if (root>=0 && root!=x) {
            /* A projected write also changes the owner. The field slot
             * holds the newly stored value, including any nested loans. */
            MirInst *store=emit(l,MIR_NOP,-1,root,x,e);
            int in_=-1; store->only_named=e->lhs->kind==EXPR_FIELD && way_out(l,e->lhs,&in_)==PART_OF && in_>=0;
            store->bin_op=TOK_MUT; store->str_val="store"; store->part=part; store->int_val=through || behind_field(l,e->lhs);
            if (x>=0 && l->f->locals[x].is_linear) {
                l->f->locals[root].is_linear=true;
                l->f->locals[root].is_copy=false;
            }
        }
        return -1;
    }
    case EXPR_BINARY: case EXPR_INDEX: case EXPR_RANGE:
        if (e->op==TOK_ANDAND || e->op==TOK_OROR) return lower_if(l,e,true,NULL);
        x=lower(l,e->lhs);
        /* The RHS may mutate a local used on the left. Snapshot Copy values
         * before evaluating that RHS, including ordinary call arguments. */
        if (x>=0 && open_block(l) && l->f->locals[x].is_copy && l->f->locals[x].name[0]!='%') {
            int left=temp(l,e->lhs); transfer(l,left,x,e->lhs); x=left;
        }
        y=lower(l,e->rhs);
        if (!open_block(l)) return -1;
        dst=temp(l,e);
        if (e->kind==EXPR_INDEX && e->rhs && e->rhs->kind!=EXPR_RANGE) peeked(l,dst);
        emit(l,e->kind==EXPR_INDEX?MIR_INDEX:e->kind==EXPR_RANGE?MIR_NOP:MIR_BINOP,dst,x,y,e)->bin_op=e->op;
        if (e->kind==EXPR_BINARY && e->op==TOK_PLUS && !l->f->ast_item->generic_count) { const TypeExpr *t=full_type(l,x); if (t && t->kind==TY_NAMED && eq(t->name,"String")) typed(l,dst,text_out(l)); }
        if (e->kind==EXPR_INDEX && e->rhs && e->rhs->kind!=EXPR_RANGE) typed(l,dst,element_type(l,full_type(l,x)));
        else if (e->kind==EXPR_INDEX) typed(l,dst,behind_refs(full_type(l,x)));
        return dst;
    case EXPR_UNARY: case EXPR_CAST: case EXPR_FIELD: case EXPR_TRY: {
        Expr *from=e->callee?e->callee:operand(e),*cut=NULL;
        if (e->kind==EXPR_UNARY && e->op==TOK_AMP && from && from->of_range && !list_cut(l,from)) {  /* what it is a part of, says what that gives */
            Expr *of=from->callee?from->callee:from->lhs;
            if (untold(ty(of)) && !(of->full && complete(of->full)) && !(of->known && complete(of->known)) && !place_type(l,of)) {
                int made=lower(l,of); if (!open_block(l)) return -1;
                if (made>=0) { l->done=of; l->done_x=made; if (complete(full_type(l,made))) of->full=full_type(l,made); }
            }
        }
        if (e->kind==EXPR_UNARY && e->op==TOK_AMP && (!e->is_mut_ref || e->in_place) && list_cut(l,from)) {  /* `&v[a..b]` lends v, as `&v[a]` does */
            cut=arena_alloc(l->a,sizeof(*cut)); *cut=(Expr){.kind=EXPR_INDEX,.span=from->span,.lhs=innermost(l,in_text(from->callee?from->callee:from->lhs)),.rhs=from->arg_count?from->args[0]:NULL,.resolved_type=from->resolved_type};
            x=lower(l,cut->lhs); for (int i=0;i<from->arg_count && open_block(l);i++) lower(l,from->args[i]);
        }
        else x=e->kind==EXPR_CAST?lower_value(l,from,e->cast_type && e->cast_type->kind==TY_REF?e->cast_type:NULL):lower(l,from);
        if (open_block(l) && e->kind==EXPR_TRY) x=take_receiver(l,x,from);
        if (!open_block(l)) return -1;
        /* `(*r).a` reads one field, not all of `*r`. */
        if (e->kind==EXPR_FIELD) {
            if (eq(ty(from),"_") && no_field(l,behind_refs(full_type(l,x)),name(e)) && !l->d->error_count) diag_add(l->d,DIAG_ERROR,"CL3007",e->span,"unknown field",name(e));
            MirBlock *at=&l->f->blocks[l->b]; Expr *of=e->callee?e->callee:operand(e);
            for (int i=at->inst_count-1;i>=0 && dereference(of) && at->insts[i].expr_ref==of;i--,of=operand(of)) at->insts[i].part=name(e);
        }
        dst=temp(l,e);
        if (e->kind==EXPR_FIELD || dereference(e)) peeked(l,dst);
        if (e->kind==EXPR_TRY) {
            int ok=block(l),err=block(l);
            branch(l,-1,NULL,ok,err); l->b=err;
            /* What leaves the function is `None` or the error, never what the good value would have referred to. */
            TypeExpr *all=behind_refs(full_type(l,x)),*back=l->here?l->here->ret:l->f->ast_item->ret_type; Seen seen,more; seen_init(&seen,false,false,false); seen_init(&more,false,false,false);
            bool spent=x>=0 && l->f->locals[x].is_linear && all && all->kind==TY_NAMED && (eq(all->name,"Option") || (eq(all->name,"Result") && all->arg_count>1 && !linear(l->s,all->args[1])));
            if (spent) used_up(l,x,e);  /* the linear part is in the good value, which is not there */
            bool bare=x>=0 && (spent || !l->f->locals[x].is_linear) && ((all && all->kind==TY_NAMED && (eq(all->name,"Option") ||
                (eq(all->name,"Result") && all->arg_count>1 && !type_refs(l->s,all->args[1],&seen)))) || (back && !type_refs(l->s,back,&more)));
            int out=x; seen.n=0;
            /* A `None`, or an error without a reference, has nothing of what the good value would have held. */
            if (x>=0 && all && all->kind==TY_NAMED && (eq(all->name,"Option") || (eq(all->name,"Result") && all->arg_count>1 && complete(all->args[1]) && !type_refs(l->s,all->args[1],&seen)))) emit(l,MIR_NOP,-1,x,-1,e)->str_val="failed";
            if (!bare && x>=0 && all && all->kind==TY_NAMED && eq(all->name,"Result")) { MirInst *failed=emit(l,MIR_NOP,-1,x,-1,e); failed->str_val="failed"; failed->variant="Err"; }
            if (bare) { out=local(l,NULL,"_",e->span,false,false); emit(l,MIR_NOP,out,-1,-1,e); }
            if (l->here) finish_here(l,out,e,true); else finish(l,out,e);
            l->b=ok;
        }
        if (e->kind==EXPR_UNARY && e->op==TOK_AMP && e->is_mut_ref) { Expr *of=cut?cut:operand(e); changes(l,of,false); never_mut(l,e,of); }
        MirOp op=e->op==TOK_AMP?(e->is_mut_ref?MIR_BORROW_MUT:MIR_BORROW_SHARED):MIR_UNOP;
        TypeExpr *of=full_type(l,x),*result=NULL;
        if (cut) of=behind_refs(of);
        if (e->in_place && cut && element_type(l,of)) of=new_type(l,TY_SLICE,NULL,element_type(l,of));  /* it cannot grow */
        if (op!=MIR_UNOP && !cut && x>=0 && l->f->locals[x].lent_text) result=of;
        else if (op!=MIR_UNOP) { result=new_type(l,TY_REF,NULL,or_unsaid(l,of)); result->is_mut=e->is_mut_ref; }
        else if (dereference(e)) { result=of && of->kind==TY_REF && !text_taken(e,of)?of->inner:of; if (result==of && of && of->raw && !l->d->error_count) clack_no_star(l->d,e); }
        else if (e->kind==EXPR_FIELD) {
            result=field_type(l,of,name(e));
            if (hole(result,LIBRARY) && !result->text && !result->library_owner) {
                const TypeExpr *said=found_out(e->known);
                if (said && said->kind==TY_NAMED && eq(said->name,"String")) result=text_out(l);
                else if (said && copied(l,said)==0) { result=new_type(l,TY_INFER,LIBRARY,NULL); result->library_owner=true; }
                else if (e->resolved_type && eq(e->resolved_type,"String")) result=text_out(l);
                else if (e->resolved_type && (!strncmp(e->resolved_type,"Vec<",4) || !strncmp(e->resolved_type,"HashMap<",8) || !strncmp(e->resolved_type,"BTreeMap<",9) || eq(e->resolved_type,"Json"))) { result=new_type(l,TY_INFER,LIBRARY,NULL); result->library_owner=true; }
            }
        }
        else if (e->kind==EXPR_TRY && (of=behind_refs(of)) && of->kind==TY_NAMED && of->arg_count && (eq(of->name,"Option") || eq(of->name,"Result"))) result=of->args[0];
        else if (e->kind==EXPR_CAST) result=e->cast_type && e->cast_type->kind==TY_REF && complete(e->cast_type)?e->cast_type:NULL;
        if (e->kind==EXPR_TRY && of && of->handed_out && of==full_type(l,x)) result=text_out(l);  /* `current_dir()?` */
        else if (e->kind==EXPR_TRY && hole(of,LIBRARY)) result=own_text(of) && of==full_type(l,x)?text_out(l):plain_hole(l,of);
        if (dst>=0 && dereference(e) && text_taken(e,of)) l->f->locals[dst].lent_text=true;
        if (dst>=0 && dereference(e) && text_taken(e,of) && l->f->locals[dst].type_name && *l->f->locals[dst].type_name!='&') l->f->locals[dst].type_name="&String";
        if (result && (result->kind!=TY_INFER || hole(result,LIBRARY) || hole(result,NOTHING))) typed(l,dst,result);
        TokenKind kind=e->op;
        char *part=e->kind==EXPR_FIELD?name(e):NULL;
        bool lent_dyn=e->lends_dyn;
        if (op==MIR_BORROW_MUT || op==MIR_BORROW_SHARED) {
            Expr *place=cut?cut:operand(e);
            bool through;
            int root=place_root(l,place,&through);
            if (place && place->kind==EXPR_CALL && eq(call_name(place),"raw_list__")) x=-1;  /* what a raw pointer points to is nobody's here */
            else if (cut && root<0 && (l->f->ast_item->for_static || clack_lasts(l->s,cut->lhs,names_local,l))) x=-1;  /* a part of a constant */
            else if (root>=0) {
                x=root; part=field_path(l,place);
                bool projected=place->kind!=EXPR_IDENT && place->kind!=EXPR_PATH;
                if (through || (projected && (is_ref(l,root) || behind_field(l,place)>0))) kind=TOK_STAR;
            }
            else if (place && (place->kind==EXPR_FIELD || place->kind==EXPR_INDEX || dereference(place))) {
                /* `&f()[0]` is a place inside what the call returned, not in a copy read out of it. */
                Expr *base=place;
                while (base && (base->kind==EXPR_FIELD || base->kind==EXPR_INDEX || dereference(base))) base=dereference(base)?operand(base):base->lhs?base->lhs:base->callee;
                int from=cut?x:value_base(l,x);
                bool named=(base->kind==EXPR_IDENT || base->kind==EXPR_PATH) && !names_local(l,base);
                if (op==MIR_BORROW_SHARED && ((named && !changed_constant(l,base,false)) || (cut && clack_lasts(l->s,cut->lhs,names_local,l)))) x=-1;  /* a part of a constant */
                else if (from>=0) {
                    x=from;
                    if (*ty(base)=='&' || is_ref(l,from)) kind=TOK_STAR;
                    else if (*l->f->locals[from].name=='%' && !l->f->ast_item->generic_count) { Scope *sc=arena_alloc(l->a,sizeof(*sc)); *sc=(Scope){from,l->scope}; l->scope=sc; }  /* as in kept_here */
                }
            }
            else if (place && (place->kind==EXPR_IDENT || place->kind==EXPR_PATH) && !changed_constant(l,place,op==MIR_BORROW_MUT)) x=-1;
            else if (place && place->of_range && x>=0 && of_text(place,l->f->locals[x].type_name)) {  /* `&s[a..b]` is a text of its own here, as `s.trim()` is */
                return x;
            }
            else if (clack_empty_list(place)) x=-1;  /* also a `&mut []`: there is nothing in it to change */
            else if (op==MIR_BORROW_SHARED && (l->f->ast_item->for_static || clack_constant(place) || clack_lasts(l->s,cut?cut->lhs:place,names_local,l))) x=-1;  /* `&0` is there as long as the program runs, as in Rust */
            else x=kept_here(l,x,place);
            if (lent_dyn) kind=TOK_STAR;  /* as `&mut *x` */
        }
        Expr *said_as=e; if (cut) { said_as=arena_alloc(l->a,sizeof(*e)); *said_as=*e; said_as->lhs=NULL; said_as->rhs=cut; }
        MirInst *un=emit(l,op,dst,x,-1,said_as); un->bin_op=kind; un->str_val=name(e); un->part=part;
        if (op==MIR_BORROW_SHARED && x>=0 && l->f->locals[x].window && operand(said_as)->kind==EXPR_IDENT) un->int_val=of_the_name(l,x,want);
        if (e->kind==EXPR_TRY && x>=0 && l->f->locals[x].is_linear) used_up(l,x,e);
        if (e->kind==EXPR_FIELD && open_block(l)) {  /* `p.a.x` is read through `p.a`: of `p` only `a.x` is used */
            char *path=field_path(l,e); Expr *first=e; int root; bool through;
            while (first->lhs && first->lhs->kind==EXPR_FIELD) first=first->lhs;
            if (first!=e && path && strchr(path,'.') && (root=place_root(l,first,&through))>=0) {
                MirBlock *at=&l->f->blocks[l->b];
                for (int i=at->inst_count-1;i>=0;i--) if (at->insts[i].expr_ref==first && at->insts[i].src1==root) { at->insts[i].part=path; break; }
            }
        }
        /* What a new reference to x refers to holds references if x does, and always when x is one. */
        if (dst>=0 && x>=0 && (op==MIR_BORROW_MUT || op==MIR_BORROW_SHARED) && operand(e) && (operand(e)->kind==EXPR_IDENT || operand(e)->kind==EXPR_PATH))
            l->f->locals[dst].refs=is_ref(l,x)?1:l->f->locals[x].refs;
        return dst;
    }
    case EXPR_CALL: case EXPR_METHOD_CALL: case EXPR_MACRO_CALL: x=lower_call(l,e,want); if (x>=0) task_type(l,e,x);
        if (x>=0 && e->kind==EXPR_CALL && e->known && (eq(call_name(e),"raw_list__") || eq(call_name(e),"raw_slice__") || eq(call_name(e),"one_slice__") || eq(call_name(e),"to_change__") || eq(call_name(e),"for_good__"))) typed(l,x,e->known);
        return x;
    case EXPR_UNSAFE: l->f->unsafe_count++; emit(l,MIR_UNSAFE_MARK,-1,-1,-1,e);
        if (e->stmt_count || e->tail_expr) return lower_block(l,e,want);
        return lower_value(l,e->then_branch?e->then_branch:operand(e),want);
    case EXPR_SORT: {  /* two elements at a time are looked at, as often as it takes, while the list is lent */
        x=lower(l,e->lhs); if (!open_block(l)) return -1;
        Scope *save=l->scope; int head=block(l),body=block(l),exit=block(l); Here *here=l->here;
        jump(l,head); l->b=head; emit(l,MIR_NOP,-1,x,-1,e)->str_val="loop_head";
        int more=local(l,NULL,"bool",e->span,false,false); emit(l,MIR_NOP,more,x,-1,e)->str_val="has_next";
        branch(l,more,NULL,body,exit); l->b=body;
        for (int i=0;i<2;i++) {
            int one=local(l,e->arms[i].pat->name,"_",e->span,false,false); emit(l,MIR_NOP,one,x,-1,e)->str_val="next";
            typed(l,one,new_type(l,TY_REF,NULL,or_unsaid(l,element_type(l,full_type(l,x)))));
        }
        lower(l,e->rhs); jump(l,head); l->here=here; l->b=exit; l->scope=save; return -1;
    }
    case EXPR_CLOSURE:
        if (e->task) return lower_task(l,e);
        dst=temp(l,e); emit(l,MIR_NOP,dst,-1,-1,e)->str_val="closure"; return dst;
    case EXPR_ARRAY_LIT: case EXPR_ARRAY_REPEAT: case EXPR_TUPLE: case EXPR_STRUCT_LIT: {
        /* Snapshot each field before evaluating subsequent fields. Keep the
         * slots live until construction, just like a call's argument slots. */
        int n=e->field_count+e->arg_count,count=0;
        int *slots=arena_alloc(l->a,(n+2)*sizeof(*slots));
        char **parts=arena_alloc(l->a,(size_t)(n+2)*sizeof(*parts));
        for (int i=0;i<n+2;i++) {
            Expr *v=i<e->field_count?e->fields[i].value:i<n?e->args[i-e->field_count]:i==n?e->lhs:e->rhs;
            if (!v) continue;
            int src=lower_value(l,v,i<n || (i==n && e->kind==EXPR_ARRAY_REPEAT)?part_type(l,e,i,want):NULL);
            if (!open_block(l)) return -1;
            if (src<0) continue;
            int slot=temp(l,v);
            transfer(l,slot,src,v);
            parts[count]=i<e->field_count?e->fields[i].name:e->kind==EXPR_TUPLE && i<n?numbered(l,i-e->field_count):NULL; slots[count++]=slot;
        }
        for (int i=0;i<count;i++) { MirInst *field=emit(l,MIR_MOVE,-1,slots[i],-1,e); field->str_val="field"; field->part=parts[i]; }
        dst=temp(l,e); wrap_linear(l,dst,slots,count);
        if (e->kind==EXPR_TUPLE && count==e->arg_count && count) {
            TypeExpr *t=new_type(l,TY_TUPLE,NULL,NULL);
            t->args=arena_alloc(l->a,(size_t)count*sizeof(*t->args)); t->arg_count=count;
            for (int i=0;i<count;i++) t->args[i]=or_unsaid(l,full_type(l,slots[i]));
            typed(l,dst,t);
        } else if (e->kind!=EXPR_TUPLE && e->kind!=EXPR_STRUCT_LIT && count) typed(l,dst,new_type(l,TY_ARRAY,NULL,or_unsaid(l,e->kind==EXPR_ARRAY_LIT?common_type(l,slots,count,e):full_type(l,slots[0]))));
        MirInst *init=emit(l,MIR_NOP,dst,-1,-1,e);
        init->str_val="aggregate"; init->int_val=count;
        return dst;
    }
    }
    return -1;
}
/* Loans follow copies of references, and expire at their last CFG use. Keep
 * distinct incoming states rather than merging loans from exclusive arms. */
typedef enum { UNINIT, INIT, MOVED, MIXED } Status;
typedef enum { FREE, BORROWED_SHARED, BORROWED_MUT } Loan;
/* A wrapper may hold loans of several different places. Intern immutable
 * lists so CFG state equality remains structural even on loop backedges. */
/* `through`: of what the origin refers to, not of the origin itself. `depth`: how many more references are between the
 * holder and this loan. `r=&v` holds v at 0 and what v's elements refer to at 1; reading an element out of `r` (always a
 * copy) leaves those, now at 0, and no longer v. `read_only`: the holder came by it through a shared reference, so while
 * the origin stays lent as it was, nothing is written through this holder. Too deep only keeps a loan longer; too shallow would lose one.
 *
 * Fields, by number (0: all of it, or not known which). `part`: the loan is of this field only; a field is the first one named on the
 * way from the origin, whatever references lie before it. For a place outside this function it is what that field refers to.
 * `at`: the holder is a struct or a tuple, or refers to one, and has the loan in this field. `exact`: the loan is of the origin
 * itself and not perhaps of something further inside, so that a field of the one is that field of the other. */
typedef struct { int origin,next; Loan kind; bool through,read_only,exact; int depth,part,at; } LoanNode;
typedef struct { Status status; int loans; uint64_t out; /* what was taken out of it: bit 0 all of it, bit n its n-th field */ } Place;
enum { DEEPEST=8 };
/* The ways a whole list changes. */
typedef enum { FOR_READING, BEHIND, READ_OUT, ANYWHERE, INEXACT, OF_ITEMS, ANY_DEPTH, SHARED_ONLY, CHANGES } Change;
/* The places of a state, some at a time. A block changes few of them: the rest is that of the state before it, and is kept once. */
enum { CHUNK=32 };
typedef struct Chunk { Place p[CHUNK]; bool shared; } Chunk;
typedef struct State {
    struct State *next,*queue;
    int block; bool waits;  /* it has not been looked at since it last changed */
    Chunk *parts[];
} State;
/* What is known of each function once it has been checked. `keeps[i*n+j]`: what argument i refers to may still hold, when the
 * function returns, a reference to what argument j refers to (ITSELF) or one that was found in there (INSIDE). */
enum { ITSELF=1, INSIDE=2, ITSELF_BEHIND=4, INSIDE_BEHIND=8 };
/* `gives[j]`: the same of what it returns. .._BEHIND: there is another reference before it, as in `fn f<'a, 'b>(m: &'a mut &'b T, x: &'b T) -> &'a mut &'b T`,
 * where what is read out of the result is x. */
typedef struct { Lower l; enum { UNCHECKED, CHECKING, CHECKED } state; unsigned char *keeps,*gives; bool asked; } Checked;
typedef struct { Checked *fns; int *of; int count,depth; bool again; DiagList *d; } Program;  /* `of`: by number in all_fns, plus one */
static void ownership(Program *all,Checked *fn);
/* The same table for a call of this function, or NULL when it may keep anything: one from C or a generic one. In a circle of
 * calls the table may still lack something. Then all functions are checked again with what is known by then, until no
 * table grows: a loan too few can only hide an error, never cause one. */
static const unsigned char *known_of(Program *all,const SemaProgram *s,Item *f,bool gives) {
    if (!f || !f->body || f->is_extern_c || f->generic_count) return NULL;
    NAMED(i,s->fns,f->name) if (s->all_fns[i]==f && all->of[i]) {
        Checked *fn=&all->fns[all->of[i]-1];
        if (fn->state==UNCHECKED && all->depth<100) ownership(all,fn);
        if (fn->state!=CHECKED) fn->asked=true;
        return gives?fn->gives:fn->keeps;
    }
    return NULL;
}
static const unsigned char *kept_by(Program *all,const SemaProgram *s,Item *f) { return known_of(all,s,f,false); }
typedef struct {
    Lower *l;
    DiagList *d;
    State **seen,**waiting;  /* by block: the states there have been, and those to look at */
    State *from; Chunk **now;  /* the state that is being looked at; enqueue: what of it is as it was */
    uint64_t *todo; int *order,*block_at;  /* the blocks with such, by their place in the order of the program: what comes first is looked at first */
    uint64_t **live,*held,*looks; int words;  /* `looks`: those whose end looks at what they refer to. The others: a bit per place. `held`: at least those that hold loans or had something taken out */
    uint64_t *ever; bool unsettled,settled;  /* the places that hold a loan at any time, and whether that has to be known; the second round, where it is */
    LoanNode *nodes;
    int node_count,node_cap;
    int *table,table_cap;  /* the nodes by hash: open addressing, 0 is free */
    int *done[CHANGES],done_cap,*stack,stack_cap;  /* results of `mapped` by list, plus one */
    const char **parts; int part_count,part_cap;  /* the names of fields, by number less one */
    int n,states;
    bool *itself; /* of those below: what it holds may refer to it, or to what the same parameter holds */
    int outside;  /* the first of the places that stand for what the caller holds */
    int inside;   /* the first of those that stand for whatever references in there refer to, at any depth */
    Checked *fn; const int *lent,*inner; int params;  /* the place for what each parameter refers to, and for what is in there */
    Program *all;
    unsigned char *given;  /* while `deposit` goes from place to place: how early each was reached, plus one */
} Borrow;
static void on(uint64_t *bits,int i) { bits[i>>6]|=UINT64_C(1)<<(i&63); }
static void off(uint64_t *bits,int i) { bits[i>>6]&=~(UINT64_C(1)<<(i&63)); }
static bool is_on(const uint64_t *bits,int i) { return bits[i>>6]>>(i&63)&1; }
static int lowest(uint64_t bits) {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_ctzll(bits);
#else
    int n=0; while (!(bits&1)) { bits>>=1; n++; } return n;
#endif
}
/* Every k that is on, from the lowest up; bits below the current one may change meanwhile. */
#define EACH(k,bits,words) for (int w_=0;w_<(words);w_++) for (uint64_t rest_=(bits)[w_];rest_;rest_&=rest_-1) for (int k=64*w_+lowest(rest_),one_=1;one_;one_=0)
static void live_before(Borrow *bc,MirInst *in,uint64_t *live) {
    if (in->dst>=0) off(live,in->dst);
    if (in->src1>=0 && ((in->op!=MIR_DROP && !(in->op==MIR_NOP && eq(in->str_val,"past"))) || is_on(bc->looks,in->src1))) on(live,in->src1);
    if (in->src2>=0) on(live,in->src2);
}
static void live_after(Borrow *bc,MirBlock *b,uint64_t *live) {
    memset(live,0,sizeof(*live)*(size_t)bc->words);
    for (int j=0;j<bc->words;j++) {
        if (b->target_true>=0) live[j]|=bc->live[b->target_true][j];
        if (b->target_false>=0) live[j]|=bc->live[b->target_false][j];
    }
    if (b->cond_local>=0) on(live,b->cond_local);
    if (b->ret_local>=0) on(live,b->ret_local);
    if (b->term==TERM_RETURN) for (int j=bc->outside;j<bc->n;j++) on(live,j);
}
static void liveness(Borrow *bc) {
    MirFunc *f=bc->l->f;
    size_t row=sizeof(uint64_t)*(size_t)bc->words;
    uint64_t *live=arena_alloc(bc->l->a,row);
    bc->looks=arena_alloc(bc->l->a,row); memset(bc->looks,0,row);
    for (int i=0;i<bc->outside && i<f->local_count;i++) { Seen seen; seen_init(&seen,false,false,false); if (end_looks(bc->l->s,full_type(bc->l,i),&seen)) on(bc->looks,i); }
    for (int i=0;i<f->block_count;i++) { bc->live[i]=arena_alloc(bc->l->a,row*(size_t)(f->blocks[i].inst_count+1)); memset(bc->live[i],0,row); }
    bool changed;
    do {  /* what is live where a block begins */
        changed=false;
        for (int i=f->block_count-1;i>=0;i--) {
            MirBlock *b=&f->blocks[i]; live_after(bc,b,live);
            for (int j=b->inst_count;j;j--) live_before(bc,&b->insts[j-1],live);
            if (memcmp(bc->live[i],live,row)) { memcpy(bc->live[i],live,row); changed=true; }
        }
    } while (changed);
    for (int i=0;i<f->block_count;i++) {  /* and before each instruction */
        MirBlock *b=&f->blocks[i]; live_after(bc,b,live);
        for (int j=b->inst_count;j;j--) { memcpy(bc->live[i]+(size_t)j*(size_t)bc->words,live,row); live_before(bc,&b->insts[j-1],live); }
    }
}
static int union_loans(Borrow *bc,int set,int other);
static void wait_for(Borrow *bc,State *s) {
    if (s->waits) return;
    if (++bc->states>65536) { diag_add(bc->d,DIAG_ERROR,"CL4005",bc->l->f->ast_item->span,"ownership analysis state limit exceeded",NULL); return; }
    s->waits=true; s->queue=NULL; on(bc->todo,bc->order[s->block]);
    State **at=&bc->waiting[s->block]; while (*at) at=&(*at)->queue;
    *at=s;
}
/* The next state to look at: of the first block that has one. */
static State *next_waiting(Borrow *bc) {
    int words=(bc->l->f->block_count+63)/64;
    for (int w=0;w<words;w++) if (bc->todo[w]) {
        int at=64*w+lowest(bc->todo[w]),b=bc->block_at[at]; State *s=bc->waiting[b];
        bc->waiting[b]=s->queue; s->waits=false; if (!bc->waiting[b]) off(bc->todo,at);
        return s;
    }
    return NULL;
}
/* Each block after all that lead to it, but for the ways back of loops; and what is in a loop before what comes after it, or each loop
 * would have all that follows looked at once more. */
static void in_order(Borrow *bc) {
    MirFunc *f=bc->l->f; int n=f->block_count,put=n,top=0; Arena *a=bc->l->a;
    int *stack=arena_alloc(a,sizeof(int)*(size_t)(n+1)); unsigned char *been=arena_alloc(a,(size_t)n+1); memset(been,0,(size_t)n+1);
    bc->order=arena_alloc(a,sizeof(int)*(size_t)n); bc->block_at=arena_alloc(a,sizeof(int)*(size_t)n);
    size_t bits=sizeof(uint64_t)*(size_t)((n+63)/64); bc->todo=arena_alloc(a,bits); memset(bc->todo,0,bits);
    bc->waiting=arena_alloc(a,sizeof(State *)*(size_t)n); memset(bc->waiting,0,sizeof(State *)*(size_t)n);
    stack[top++]=0; been[0]=1;
    while (top) {
        MirBlock *b=&f->blocks[stack[top-1]]; int to[2]={b->target_false,b->target_true},next=-1;
        while (been[b->id]<=2 && next<0) { int t=to[been[b->id]++-1]; if (t>=0 && !been[t]) next=t; }
        if (next>=0) { been[next]=1; stack[top++]=next; continue; }
        put--; bc->order[b->id]=put; bc->block_at[put]=b->id; top--;
    }
}
static int chunks(const Borrow *bc) { return (bc->n+CHUNK-1)/CHUNK; }
static bool same_places(const Chunk *a,const Place *p) { return !memcmp(a->p,p,sizeof(a->p)); }
static Chunk *chunk_of(Borrow *bc,const Place *p) { Chunk *c=arena_alloc(bc->l->a,sizeof(*c)); memcpy(c->p,p,sizeof(c->p)); return c; }
/* Conservative join: what `a` says is true of `q`, too, from here on. */
static bool join(Borrow *bc,int i,Place *a,const Place *q) {
    bool changed=false;
    if (a->status==q->status && a->out==q->out && a->loans==q->loans) return false;
    if (a->status!=q->status) {
        /* If either path moved/uninit, mark non-INIT for non-linear; for linear keep INIT if either path might still need consumption. */
        Status ns;
        if (bc->l->f->locals[i].is_linear)  /* never set, or moved away: nothing is owed either way */
            ns=a->status==INIT || q->status==INIT || a->status==MIXED || q->status==MIXED?MIXED:MOVED;
        else
            ns=(a->status==MOVED || q->status==MOVED)?MOVED:(a->status==UNINIT || q->status==UNINIT)?UNINIT:INIT;
        if (ns!=a->status) { a->status=ns; changed=true; }
    }
    /* A part taken on one path only is still owed on the other. */
    if (bc->l->f->locals[i].is_linear && a->out!=q->out && a->status==INIT) { a->status=MIXED; changed=true; }
    if (a->out!=(a->out|q->out)) { a->out|=q->out; changed=true; }
    int merged=union_loans(bc,a->loans,q->loans);
    if (merged!=a->loans) { a->loans=merged; changed=true; }
    return changed;
}
static void enqueue(Borrow *bc,int b,Place *p) {
    if (b<0) return;
    int n=chunks(bc),seen_count=0; Chunk **now=bc->now;
    for (int c=0;c<n;c++) now[c]=bc->from && same_places(bc->from->parts[c],p+c*CHUNK)?bc->from->parts[c]:NULL;
    for (State *s=bc->seen[b];s;s=s->next) {
        int c=0; while (c<n && (s->parts[c]==now[c] || same_places(s->parts[c],p+c*CHUNK))) c++;
        if (c==n) return;
        seen_count++;
    }
    /* Keep exact path-sensitivity for small branch counts, then soundly widen/join per block so large functions stay O(N). */
    if (seen_count>=4) {
        State *w=bc->seen[b];
        bool changed=false;
        for (int c=0;c<n;c++) {
            if (w->parts[c]==now[c]) continue;
            Place as[CHUNK]; bool other=false; memcpy(as,w->parts[c]->p,sizeof(as));
            for (int i=0;i<CHUNK && c*CHUNK+i<bc->n;i++) other|=join(bc,c*CHUNK+i,&as[i],&p[c*CHUNK+i]);
            if (!other) continue;
            if (w->parts[c]->shared) w->parts[c]=chunk_of(bc,as); else memcpy(w->parts[c]->p,as,sizeof(as));
            changed=true;
        }
        if (changed) wait_for(bc,w);
        return;
    }
    State *s=arena_alloc(bc->l->a,sizeof(*s)+sizeof(Chunk *)*(size_t)n),*other=bc->seen[b];
    *s=(State){.next=other,.block=b};
    for (int c=0;c<n;c++) {
        Chunk *had=now[c]?now[c]:other && same_places(other->parts[c],p+c*CHUNK)?other->parts[c]:NULL;
        if (had) had->shared=true; else had=chunk_of(bc,p+c*CHUNK);
        s->parts[c]=had;
    }
    bc->seen[b]=s; wait_for(bc,s);
}
static bool same_loan(LoanNode a,LoanNode b) {
    return a.origin==b.origin && a.next==b.next && a.kind==b.kind && a.through==b.through && a.read_only==b.read_only && a.depth==b.depth &&
        a.exact==b.exact && a.part==b.part && a.at==b.at;
}
static int slot_of(Borrow *bc,LoanNode n) {
    uint32_t h=(uint32_t)n.origin*2654435761u^(uint32_t)n.next*40503u^((uint32_t)n.kind<<4|(uint32_t)n.depth<<8|(uint32_t)n.through<<1|(uint32_t)n.read_only)*2246822519u^((uint32_t)n.part<<9^(uint32_t)n.at<<1^(uint32_t)n.exact)*3266489917u;
    int at=(int)((h^h>>15)&(uint32_t)(bc->table_cap-1));
    while (bc->table[at] && !same_loan(bc->nodes[bc->table[at]],n)) at=(at+1)&(bc->table_cap-1);
    return at;
}
static int include(Borrow *bc,int set,LoanNode n) {
    if (n.origin<0) return set;
    for (int i=set;i;i=bc->nodes[i].next) {
        LoanNode o=bc->nodes[i];
        if (o.origin==n.origin && o.kind>=n.kind && o.through<=n.through && o.read_only<=n.read_only && o.depth==n.depth &&
            (!o.part || o.part==n.part) && (!o.at || o.at==n.at) && o.exact<=n.exact) return set;
    }
    n.next=set;
    if (2*bc->node_count>=bc->table_cap) {
        bc->table_cap=bc->table_cap?2*bc->table_cap:64;
        bc->table=arena_alloc(bc->l->a,sizeof(int)*(size_t)bc->table_cap); memset(bc->table,0,sizeof(int)*(size_t)bc->table_cap);
        for (int i=1;i<bc->node_count;i++) bc->table[slot_of(bc,bc->nodes[i])]=i;
    }
    int at=slot_of(bc,n);
    if (bc->table[at]) return bc->table[at];
    bc->nodes=expand(bc->l->a,bc->nodes,bc->node_count,&bc->node_cap,sizeof(LoanNode));
    bc->nodes[bc->node_count]=n;
    return bc->table[at]=bc->node_count++;
}
static bool part_of_list(Borrow *bc,int list,int part) { while (list && list!=part) list=bc->nodes[list].next; return list==part; }
static int union_loans(Borrow *bc,int set,int other) {
    if (!set || part_of_list(bc,other,set)) return other;
    if (part_of_list(bc,set,other)) return set;
    for (int i=other;i;i=bc->nodes[i].next) set=include(bc,set,bc->nodes[i]);
    return set;
}
/* Lists share their ends, so each result is kept and only new nodes are looked at. */

static int mapped(Borrow *bc,int set,Change how) {
    if (bc->done_cap<bc->node_cap) {
        for (int k=0;k<CHANGES;k++) {
            int *more=arena_alloc(bc->l->a,sizeof(int)*(size_t)bc->node_cap); memset(more,0,sizeof(int)*(size_t)bc->node_cap);
            if (bc->done_cap) memcpy(more,bc->done[k],sizeof(int)*(size_t)bc->done_cap);
            bc->done[k]=more;
        }
        bc->done_cap=bc->node_cap;
    }
    int n=0,out=0,old_cap=bc->done_cap; int *done=bc->done[how];
    for (int i=set;i;i=bc->nodes[i].next) {
        if (done[i]) { out=done[i]-1; break; }
        bc->stack=expand(bc->l->a,bc->stack,n,&bc->stack_cap,sizeof(int)); bc->stack[n++]=i;
    }
    while (n--) {
        int i=bc->stack[n]; LoanNode v=bc->nodes[i]; bool kept=true;
        if (how==FOR_READING) v.read_only=true;
        else if (how==BEHIND) { if (v.depth<DEEPEST) v.depth++; }
        else if (how==ANY_DEPTH) v.depth=DEEPEST;
        else if (how==SHARED_ONLY) { v.kind=BORROWED_SHARED; v.read_only=true; }
        else if (how==ANYWHERE) v.at=0;
        else if (how==INEXACT) { v.at=0; v.exact=false; }
        else if (how==OF_ITEMS) v.exact=false;
        else if (!v.depth) kept=v.origin>=bc->inside;
        else if (v.depth<DEEPEST) v.depth--;
        if (kept) out=include(bc,out,v);
        if (i<old_cap) done[i]=out+1;
    }
    return out;
}
/* The loans of a shared reference to what these were borrowed for. */
static int for_reading(Borrow *bc,int set) { return mapped(bc,set,FOR_READING); }
/* The loans of a new reference to something that holds these. */
static int behind(Borrow *bc,int set) { return mapped(bc,set,BEHIND); }
/* The loans of a value read out through a reference that holds these. At DEEPEST the count stopped, so it stays there. */
static int read_out(Borrow *bc,int set) { return mapped(bc,set,READ_OUT); }
/* Whatever can write to all of a struct can also have moved what one field holds to another. */
static int anywhere(Borrow *bc,int set) { return mapped(bc,set,ANYWHERE); }
/* The loans of what comes from, or goes into, something of another shape. */
static int inexact(Borrow *bc,int set) { return mapped(bc,set,INEXACT); }
/* A list has no fields, so `at` is that of its items: what the field of one refers to, that field of some item does. It stays so
 * where an item is written into the list, `[(a, "x")]`, and where one comes out again. Whatever a call does with it is not known. */
static int of_items(Borrow *bc,int set) { return mapped(bc,set,OF_ITEMS); }
static bool is_items(const TypeExpr *t) { t=behind_refs((TypeExpr *)t); return t && (t->kind==TY_ARRAY || t->kind==TY_SLICE || eq(t->name,"Vec")); }
static bool items_written(const Expr *e) { return e && (((e->kind==EXPR_ARRAY_LIT || e->kind==EXPR_ARRAY_REPEAT) && is_items(e->full)) || ((e->kind==EXPR_CALL && eq(e->str_val,"vec")) || (e->kind==EXPR_MACRO_CALL && eq(e->method_name,"vec")))); }
static int part_number(Borrow *bc,const char *n) {
    if (!n) return 0;
    for (int i=0;i<bc->part_count;i++) if (eq(bc->parts[i],n)) return i+1;
    bc->parts=expand(bc->l->a,bc->parts,bc->part_count,&bc->part_cap,sizeof(*bc->parts));
    bc->parts[bc->part_count++]=n; return bc->part_count;
}
static bool overlap(Borrow *bc,int part,int other) {
    if (!part || !other || part==other) return true;
    const char *a=bc->parts[part-1],*b=bc->parts[other-1];
    if ((*a=='?')!=(*b=='?')) return true;  /* `?Ok` says which kind of result it is, and nothing of a field */
    while (*a && *a==*b) a++,b++;
    return (!*a && *b=='.') || (!*b && *a=='.');  /* one is a part of the other */
}
/* The field of the variable itself that a path starts with: what is taken out is noted for those. */
static int head(Borrow *bc,int part) {
    const char *dot=part?strchr(bc->parts[part-1],'.'):NULL;
    if (!dot) return part;
    size_t n=(size_t)(dot-bc->parts[part-1]); char *first=arena_alloc(bc->l->a,n+1); memcpy(first,bc->parts[part-1],n); first[n]=0;
    return part_number(bc,first);
}
/* The loans of one field of something that holds these, or of a reference to that field when `lent` and what holds them is one itself. */
static int in_field(Borrow *bc,int set,int part,bool lent) {
    if (!part) return inexact(bc,set);
    int kept=0;
    for (int j=set;j;j=bc->nodes[j].next) {
        LoanNode v=bc->nodes[j];
        if (!overlap(bc,v.at,part)) continue;
        if (v.exact && !v.part && (v.origin>=bc->outside || (lent && !v.depth))) v.part=part;
        v.at=0; v.exact=false; kept=include(bc,kept,v);
    }
    return kept;
}
static int placed(Borrow *bc,int set,int part) {
    set=inexact(bc,set);
    if (!part) return set;
    int kept=0;
    for (int j=set;j;j=bc->nodes[j].next) { LoanNode v=bc->nodes[j]; v.at=part; kept=include(bc,kept,v); }
    return kept;
}
/* The loans of a result that is an `Ok` here, or an `Err`: nothing of what the other one would have referred to. */
static int of_variant(Borrow *bc,int set,const char *variant) {
    if (!variant) return set;
    int part=part_number(bc,eq(variant,"Ok")?"?Ok":"?Err"),kept=0; bool all=true;
    for (int j=set;j;j=bc->nodes[j].next) all&=overlap(bc,bc->nodes[j].at,part);
    if (all) return set;
    for (int j=set;j;j=bc->nodes[j].next) if (overlap(bc,bc->nodes[j].at,part)) kept=include(bc,kept,bc->nodes[j]);
    return kept;
}
/* A loan of the place itself, as opposed to one of what it refers to. */
static bool lent_directly(Borrow *bc,Place *p,int id) {
    EACH(i,bc->held,bc->words) if (p[i].status==INIT)
        for (int j=p[i].loans;j;j=bc->nodes[j].next)
            if (bc->nodes[j].origin==id && !bc->nodes[j].through) return true;
    return false;
}
/* Assigning a reference ends the loans taken through its old value: they are of what it used to refer to. */
static int without_through(Borrow *bc,int set,int id) {
    bool found=false; int kept=0;
    for (int j=set;j;j=bc->nodes[j].next) if (bc->nodes[j].origin==id && bc->nodes[j].through) found=true;
    if (!found) return set;
    for (int j=set;j;j=bc->nodes[j].next)
        if (bc->nodes[j].origin!=id || !bc->nodes[j].through) kept=include(bc,kept,bc->nodes[j]);
    return kept;
}
static Loan loan(Borrow *bc,Place *p,int id,int part) {
    Loan result=FREE;
    EACH(i,bc->held,bc->words) if (p[i].status==INIT)
        for (int j=p[i].loans;j;j=bc->nodes[j].next) {
            LoanNode n=bc->nodes[j];
            if (n.origin==id && n.kind>result && overlap(bc,n.part,part)) result=n.kind;
        }
    return result;
}
static void borrow_error(Borrow *bc,int id,Span sp,int err) {
    if (bc->l->f->ast_item->is_cell) return;  /* it lends what codegen_c.c keeps for as long as the program runs */
    static const char *code[]={"CL4001","CL4002","CL4003","CL4004","CL4005","CL4001"};
    static const char *msg[]={"linear value not consumed on this path","linear value consumed twice","use of moved or uninitialized value","conflicting access to borrowed value","reference escapes its local storage","a linear value is held where this can be stopped"};
    const char *n=bc->l->f->locals[id].name;
    if (bc->l->f->locals[id].gate) { diag_add(bc->d,DIAG_ERROR,"CL3008",sp,"this may have a value already, and there is no `mut`","Write `let mut` to give it another one."); return; }
    diag_add(bc->d,DIAG_ERROR,code[err],sp,msg[err],n && (*n=='%' || !strncmp(n,"cl_",3))?NULL:n);  /* a value without a name */
}
static uint64_t out_bit(int part) { return part<64?(uint64_t)1<<part:1; }
/* Whether somebody still has a `&mut` that this place held, too. */
static bool still_held(Borrow *bc,Place *p,int id) {
    EACH(k,bc->held,bc->words) if (k!=id && p[k].status==INIT && !p[k].out)
        for (int i=p[k].loans;i;i=bc->nodes[i].next) for (int j=p[id].loans;j;j=bc->nodes[j].next)
            if (bc->nodes[i].kind==BORROWED_MUT && bc->nodes[j].kind==BORROWED_MUT && !bc->nodes[i].read_only && bc->nodes[i].origin==bc->nodes[j].origin) return true;
    return false;
}
/* Whether this part of what is in a place was taken out, or a part of the part. */
static bool part_gone(Borrow *bc,uint64_t out,int part) {
    if (!out) return false;
    if (!part || out&(1|out_bit(head(bc,part)))) return true;
    for (int i=1;i<=bc->part_count && i<64;i++) if (out&out_bit(i) && overlap(bc,i,part)) return true;
    return false;
}
/* What was taken out of this part, or was the part, is there again. */
static uint64_t part_back(Borrow *bc,uint64_t out,int part) {
    if (part>=64) return out;  /* they all share one bit, that of the whole */
    size_t n=strlen(bc->parts[part-1]);
    for (int i=1;i<=bc->part_count && i<64;i++) if (out&out_bit(i) && !strncmp(bc->parts[i-1],bc->parts[part-1],n) && (!bc->parts[i-1][n] || bc->parts[i-1][n]=='.')) out&=~out_bit(i);
    return out;
}
static void use(Borrow *bc,Place *p,int id,int part,bool consume,bool write,Span sp) {
    if (id<0) return;
    MirLocal *v=&bc->l->f->locals[id];
    bool moving=consume && !v->is_copy;
    if (p[id].status!=INIT) {
        borrow_error(bc,id,sp,v->is_linear && moving && (p[id].status==MOVED || p[id].status==MIXED)?1:2); return;
    }
    if (part_gone(bc,p[id].out,part)) { borrow_error(bc,id,sp,p[id].out&1 || still_held(bc,p,id)?3:2); return; }
    Loan active=loan(bc,p,id,part);
    if (active==BORROWED_MUT || (active && (moving || write))) borrow_error(bc,id,sp,3);
    if (moving) p[id]=(Place){.status=MOVED};
}
/* Whether the way to this place goes through a `&` that lies in what it starts from: `self.v[i]` where v is a `&Vec`. A reference to it
 * is good for as long as that `&` is, whatever becomes of `self`. `end`: also where the place itself is one, and is followed. */
static bool past_shared(Borrow *bc,Expr *e,bool end) {
    for (;e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || dereference(e));e=dereference(e)?operand(e):e->lhs?e->lhs:e->callee) {
        if (end && outermost(e->full,e->resolved_type)==REACH_SHARED) return true;
        end=true;
    }
    (void)bc; return false;
}
static bool through_guard(Borrow *bc,int x,const char *part);
/* The first field on the way from the value this place starts at. */
static const char *field_at_base(Expr *e) {
    const char *n=NULL; if (e && e->kind==EXPR_UNARY && e->op==TOK_AMP) e=operand(e);
    for (;e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || dereference(e));e=dereference(e)?operand(e):e->lhs?e->lhs:e->callee) if (e->kind==EXPR_FIELD) n=name(e);
    return n;
}
/* The loans of a new reference to this place, which starts from x: `&place`, or a method's receiver. `star`: x is a reference. */
static int borrowed(Borrow *bc,Place *p,int x,int part,Expr *place,bool star,bool mut,bool end) {
    LoanNode own={.origin=x,.kind=mut?BORROWED_MUT:BORROWED_SHARED,.part=part};
    if (x<0) return 0;
    if (!mut && !star && bc->l->f->locals[x].window && bc->l->f->locals[x].behind_claim) return p[x].loans;  /* also where nothing has got there yet: the rounds of a loop come later */
    if (!mut && !star && bc->l->f->locals[x].window && (p[x].loans || bc->l->f->locals[x].for_good)) return p[x].loans;  /* the name stands for a place behind a `&`: what is lent is that */
    if (!mut && p[x].loans && past_shared(bc,place,end)) return for_reading(bc,in_field(bc,is_ref(bc->l,x)?read_out(bc,p[x].loans):p[x].loans,part,false));
    if (mut && !part) p[x].loans=anywhere(bc,p[x].loans);
    int held=mut?p[x].loans:for_reading(bc,p[x].loans);  /* a `&mut` in there only reads through a `&` */
    if (!star) {
        own.exact=place && (place->kind==EXPR_IDENT || place->kind==EXPR_PATH);  /* `&x`, and no place inside it */
        TypeExpr *field=part && !is_ref(bc->l,x)?full_type(bc->l,x):NULL; Seen seen; seen_init(&seen,false,false,false);
        for (const char *at=part?bc->parts[part-1]:NULL;field && at;at=strchr(at,'.')?strchr(at,'.')+1:NULL) {
            size_t n=strcspn(at,"."); char *one=arena_alloc(bc->l->a,n+1); memcpy(one,at,n); one[n]=0;
            field=field_type(bc->l,field,one);
        }
        if (field && complete(field) && !type_refs(bc->l->s,field,&seen)) held=0;  /* no reference is in there */
        if (through_guard(bc,x,part?bc->parts[part-1]:field_at_base(place))) return include(bc,in_field(bc,held,part,false),own);
        return include(bc,behind(bc,own.exact?held:in_field(bc,held,part,false)),own);
    }
    /* Reborrow: a `&mut` stays lent while the new reference lives. `&*r` of a shared reference is a copy of it. */
    own.through=true;
    own.exact=dereference(place) && operand(place) && (operand(place)->kind==EXPR_IDENT || operand(place)->kind==EXPR_PATH);
    if (!mut && !own.exact) {  /* `&x.s` of a `&&P` goes through both: what it refers to is lent by the inner one, and not by the one that refers to that */
        int inner=0; const TypeExpr *t=found_out(full_type(bc->l,x)); Expr *at=place;
        while (at && !dereference(at) && at->kind!=EXPR_IDENT && at->kind!=EXPR_PATH && (at->kind==EXPR_FIELD || at->kind==EXPR_INDEX)) at=at->lhs?at->lhs:at->callee;
        while (at && dereference(at)) at=operand(at);
        if (at && place!=at && !dereference(place) && (at->kind==EXPR_IDENT || at->kind==EXPR_PATH)) for (;t && t->kind==TY_REF && !t->is_mut;t=found_out(t->inner)) inner++;
        if (t && t->kind!=TY_REF && t->kind!=TY_INFER && inner>1) { int of=held; while (--inner) of=read_out(bc,of); if (of) return in_field(bc,of,part,true); }
    }
    if (!own.exact) held=in_field(bc,held,part,is_ref(bc->l,x));
    return own.exact && outermost(full_type(bc->l,x),bc->l->f->locals[x].type_name)==REACH_SHARED?held:include(bc,held,own);
}
static const char *referent(const char *t) { return !t || *t!='&'?t:!strncmp(t,"&mut ",5)?t+5:t+1; }
#include "mir_room.h"
/* Whether there is room for a reference in what a place holds or, where that is a reference, in what it refers to. */
static bool has_room(Borrow *bc,int id) {
    MirLocal *v=&bc->l->f->locals[id];
    if (v->parts || v->refers) return true;
    TypeExpr *t=full_type(bc->l,id); Seen seen; seen_init(&seen,false,false,false);
    if (t && t->kind!=TY_INFER) return carries(t) || type_refs(bc->l->s,t->kind==TY_REF?t->inner:t,&seen);  /* `s = &x`: the loan goes where s goes */
    return v->refs?v->refs>0:text_refs(bc->l->s,referent(v->type_name),true);
}
/* Whether this is a `String` that a library function gave, or a `&mut` to one: what is put into it is copied. That says nothing of the
 * loans it has already, as after `s = &x`, so those still go where it goes. */
static bool only_copies(Borrow *bc,int id) {
    MirLocal *v=&bc->l->f->locals[id]; const TypeExpr *t=full_type(bc->l,id);
    if (v->parts || v->refers || v->window || v->view || v->seen || v->lent || v->keeps) return false;
    const TypeExpr *of=t && t->kind==TY_REF?t->inner:t;
    return of && (own_text(of) || of->handed_out) && (of!=t || !is_ref(bc->l,id));
}
/* The same for what a loan of a place gives access to: the place itself, which may be a reference, or what it refers to. A
 * place outside this function already is what the parameter refers to. */
static bool room_behind(Borrow *bc,LoanNode n) { return ((!n.through || n.origin>=bc->outside) && is_ref(bc->l,n.origin)) || (has_room(bc,n.origin) && !only_copies(bc,n.origin)); }
/* How many references deep a value of this type goes, up to DEEPEST: `Vec<&T>` 1, `&mut Vec<&T>` 2. */
static int levels_of(Lower *l,TypeExpr *t,int steps);
static int levels(Lower *l,TypeExpr *t,int steps) {
    if (!t || t->kind!=TY_NAMED || !t->name || t->arg_count || t->inner || eq(t->name,"_")) return levels_of(l,t,steps);
    if (known_type(l->s,t->name)->levels<0) {
        known_type(l->s,t->name)->levels=DEEPEST;  /* a type inside of itself goes on without end */
        int most=levels_of(l,t,0);
        known_type(l->s,t->name)->levels=(signed char)most;
    }
    return known_type(l->s,t->name)->levels;
}
static int levels_of(Lower *l,TypeExpr *t,int steps) {
    if (!t || t->kind==TY_INFER || eq(t->name,"_") || steps>12) return DEEPEST;
    int most=0,one=t->inner?levels(l,t->inner,steps+1):0;
    if (t->kind==TY_REF) return one<DEEPEST?one+1:DEEPEST;
    if (one>most) most=one;
    for (int i=0;i<t->arg_count && most<DEEPEST;i++) if ((one=levels(l,t->args[i],steps+1))>most) most=one;
    Seen seen; seen_init(&seen,false,false,false);
    if (t->kind!=TY_NAMED || t->arg_count || !type_refs(l->s,t,&seen)) return most;
    NAMED(i,l->s->types,t->name) if (struct_at(l->s,i))
        for (int j=0;j<l->s->all_structs[i]->field_count && most<DEEPEST;j++) if ((one=levels(l,l->s->all_structs[i]->fields[j].type,steps+1))>most) most=one;
    NAMED(i,l->s->types,t->name) if (enum_at(l->s,i)) for (int j=0;j<enum_at(l->s,i)->variant_count;j++) {
        EnumVariant *v=&enum_at(l->s,i)->variants[j];
        for (int k=0;k<v->tuple_count && most<DEEPEST;k++) if ((one=levels(l,v->tuple_types[k],steps+1))>most) most=one;
        for (int k=0;k<v->struct_field_count && most<DEEPEST;k++) if ((one=levels(l,v->struct_fields[k].type,steps+1))>most) most=one;
    }
    for (Copies c=copies_of(l->s,t);most && most<DEEPEST && c.at>=0;next_copy(l->s,t,&c)) if (is_guard(type_at(l->s,c.at))) { most++; break; }  /* it refers to what it guards, see through_guard */
    return most?most:DEEPEST;  /* a container without a word on what it holds */
}
/* `Option<&&T>` that goes where an `Option<&T>` is: the inner reference is read out of what the outer one refers to, and does not rest on it. */
static int levels_less(Borrow *bc,int from,int to) {
    const TypeExpr *a=found_out(full_type(bc->l,from)),*b=found_out(full_type(bc->l,to));
    while (a && b && a->kind==TY_NAMED && b->kind==TY_NAMED && eq(a->name,b->name) && a->arg_count==1 && b->arg_count==1) { a=found_out(a->args[0]); b=found_out(b->args[0]); }
    int n=0,m=0;
    for (;a && a->kind==TY_REF && !a->is_mut;a=found_out(a->inner)) n++;
    for (;b && b->kind==TY_REF && !b->is_mut;b=found_out(b->inner)) m++;
    if (!m || n<=m || !a || !b || a->kind!=TY_NAMED || b->kind!=TY_NAMED || !eq(a->name,b->name) || plain_kind(a)==2) return 0;  /* a text may be kept as the part of the list it is */
    return n-m;
}
/* Whether who has this loan can put something into its origin: it is a `&mut`, or there is a cell in there. */
static bool cell_at(Borrow *bc,int id) {
    TypeExpr *t=full_type(bc->l,id); const char *n=bc->l->f->locals[id].type_name;
    if (t && t->kind!=TY_INFER) return celled(bc->l->s,t,0);
    while (n && *n=='&') n+=!strncmp(n,"&mut ",5)?5:1;
    return n && !strpbrk(n,"<([_ ") && named_celled(bc->l->s,n,0);
}
static bool written_through(Borrow *bc,LoanNode n) { return (n.kind==BORROWED_MUT && !n.read_only) || cell_at(bc,n.origin); }
/* `g.v` of a guard is what is in the lock or the cell: the guard refers to that, as a `&` does. What is read out of it was not lent by the guard. */
static bool through_guard(Borrow *bc,int x,const char *part) {
    if (x<0 || !part || strncmp(part,"v",1) || (part[1] && part[1]!='.')) return false;
    const TypeExpr *t=found_out(behind_refs(full_type(bc->l,x)));
    if (t && t->kind==TY_NAMED && t->name) for (Copies c=copies_of(bc->l->s,t);c.at>=0;next_copy(bc->l->s,t,&c)) if (is_guard(type_at(bc->l->s,c.at))) return true;
    return false;
}
/* Whether this is the struct with what a closure took, or a reference to it. */
static bool of_a_closure(Borrow *bc,const TypeExpr *t) {
    t=found_out(t); while (t && t->kind==TY_REF) t=found_out(t->inner);
    if (t && t->kind==TY_NAMED && t->name) NAMED(i,bc->l->s->types,t->name) { const Item *it=struct_at(bc->l->s,i); if (it && it->captures) return true; }
    return false;
}
/* Without the loans of places that nothing in here can refer to, by its type. What such a place refers to is another matter, and stays. */
static int as_far_as_fits(Borrow *bc,int id,int loans) {
    TypeExpr *holder=NULL; int kept=0; bool less=false;
    for (int j=loans;j && !less;j=bc->nodes[j].next) less=!bc->nodes[j].through && bc->nodes[j].origin<bc->outside;
    if (!less || !(holder=full_type(bc->l,id))) return loans;
    for (int j=loans;j;j=bc->nodes[j].next) { LoanNode v=bc->nodes[j]; if (v.through || v.origin>=bc->outside || may_refer(bc->l->s,holder,full_type(bc->l,v.origin))) kept=include(bc,kept,v); }
    return kept;
}
/* `inner(&n)` of an n that is itself a `&P` and stands for the P here: a `&str` that comes back is no reference to n, only to what n refers to. */
static int not_the_name(Borrow *bc,const TypeExpr *holder,int loans) {
    int kept=0; bool less=false;
    for (int j=loans;j && !less;j=bc->nodes[j].next) less=bc->l->f->locals[bc->nodes[j].origin].window && !bc->nodes[j].through && !bc->nodes[j].depth;
    if (!less) return loans;
    for (int j=loans;j;j=bc->nodes[j].next) {
        LoanNode v=bc->nodes[j]; MirLocal *o=&bc->l->f->locals[v.origin];
        if (o->window && !v.through && !v.depth) {
            TypeExpr *is=full_type(bc->l,v.origin),name=is && is->kind==TY_REF?*is:(TypeExpr){.kind=TY_REF,.inner=is};
            if (is && !may_refer(bc->l->s,holder,&name)) continue;
        }
        kept=include(bc,kept,v);
    }
    return kept;
}
/* A place now holds references with these loans, and so does everything it was borrowed from mutably. */
static void deposit(Borrow *bc,Place *p,int id,int loans,int depth) {
    if (id<0 || p[id].status!=INIT || !loans) return;
    /* Many ways can lead to one place, and the number of ways grows with every step: once is enough, unless this way is shorter. */
    if (!depth) {
        unsigned char *outer=bc->given; bc->given=calloc((size_t)bc->words*64+1,1);
        deposit(bc,p,id,loans,1);
        free(bc->given); bc->given=outer; return;
    }
    if (bc->given[id] && bc->given[id]<=depth) return;
    bc->given[id]=(unsigned char)depth;
    int reach=p[id].loans,kept=reach;
    loans=inexact(bc,loans);
    /* They are in the place itself, or behind any of the references in it: at every depth its type has. */
    int here=as_far_as_fits(bc,id,loans),own=here,most=levels(bc->l,full_type(bc->l,id),0);
    for (int k=1,each=here;k<most && k<4;k++) own=union_loans(bc,own,each=behind(bc,each));
    if (most>4) own=union_loans(bc,own,mapped(bc,here,ANY_DEPTH));
    for (int j=own;j;j=bc->nodes[j].next) if (bc->nodes[j].origin!=id) kept=include(bc,kept,bc->nodes[j]); else if (id>=bc->outside) bc->itself[id]=true;
    p[id].loans=kept; on(bc->held,id);
    if (depth<9) for (int j=reach;j;j=bc->nodes[j].next)
        if (written_through(bc,bc->nodes[j]) && room_behind(bc,bc->nodes[j])) deposit(bc,p,bc->nodes[j].origin,loans,depth+1);
}
/* `&T` or `&mut T` where no reference is inside of T. */
static bool is_plain_ref(Lower *l,int id,TypeExpr *t) {
    if (!t) t=full_type(l,id);
    return t && t->kind==TY_REF && levels(l,t,0)==1;
}
typedef struct { int place,loans,held,index; bool receiver,written; int lends; } Given;  /* `held`: of the values inside it; `lends`: of what the result may be */
/* `first`, `last` and `get` of a list: what they give is lent by the list, also where code generation copies a text out of it. */
static bool gives_element(Borrow *bc,const Item *fn) {
    return fn && fn->span.file_id==bc->l->s->library_file && (!strncmp(fn->name,"first__",7) || !strncmp(fn->name,"last__",6) || !strncmp(fn->name,"get__",5));
}
/* The function of the program that this call is of. */
static Item *callee(Borrow *bc,MirInst *call) {
    Expr *e=call->expr_ref,*target=e?e->callee?e->callee:e->lhs:NULL;
    Item *f=!e?NULL:e->kind==EXPR_CALL?user_fn(bc->l,target,call->str_val):e->kind==EXPR_METHOD_CALL?method_of(bc->l,said(bc->l,target),call->str_val):NULL;
    if (!f && e && e->kind==EXPR_CALL && target && target->path_len>1) {  /* `H::sole(a)` */
        const char *type; Item *m=type_fn(bc->l,target,call->str_val,&type); if (m && m->body && m->param_count && !m->params[0].is_self) f=m;
    }
    return f;
}
static Item *called(Borrow *bc,MirInst *call) { Item *f=callee(bc,call); return f && f->generic_count?NULL:f; }
/* Whether each reference in a value of this type is said to be `&'static`. `said`: the type is written somewhere; what one was found to be
 * promises nothing, but the fields of a struct in there do. */
static bool all_static(const SemaProgram *s,const TypeExpr *t,Seen *seen,bool said) {
    if (!t || t->kind==TY_INFER || eq(t->name,"_") || guard_in(s,t)) return false;
    if (t->kind==TY_REF && !(said && t->lasts)) return false;
    if (t->inner && t->kind!=TY_FN && !all_static(s,t->inner,seen,said)) return false;
    for (int i=0;i<t->arg_count && t->kind!=TY_FN;i++) if (!all_static(s,t->args[i],seen,said)) return false;
    if (t->kind!=TY_NAMED || !t->name) return true;
    if (said && t->holds_lasting) return true;
    for (int i=0;i<seen->n;i++) if (eq(seen->names[i],t->name)) return true;
    if (seen->n==(int)(sizeof(seen->names)/sizeof(seen->names[0]))) return false;
    seen->names[seen->n++]=t->name;
    NAMED(i,s->types,t->name) {
        Item *it=struct_at(s,i)?s->all_structs[i]:enum_at(s,i); if (!it) continue;
        if (it->captures) it->trusted=true;
        for (int j=0;j<it->field_count;j++) if (!all_static(s,it->fields[j].type,seen,!it->found_out || (it->captures && !it->lends))) return false;
        for (int j=0;j<it->variant_count;j++) {
            EnumVariant *v=&it->variants[j];
            for (int k=0;k<v->tuple_count;k++) if (!all_static(s,v->tuple_types[k],seen,!it->found_out)) return false;
            for (int k=0;k<v->struct_field_count;k++) if (!all_static(s,v->struct_fields[k].type,seen,!it->found_out)) return false;
        }
    }
    return true;
}
static bool type_static(const SemaProgram *s,TypeExpr *t,bool said) { Seen a,b; seen_init(&a,false,false,false); seen_init(&b,false,false,false); return t && t->kind!=TY_INFER && type_refs(s,t,&a) && all_static(s,t,&b,said); }
/* A parameter that refers to nothing but what is there as long as the program runs: who calls has to give that. */
static bool param_static(const SemaProgram *s,const Item *fn,int i) { return i<fn->param_count && (fn->params[i].lasts || type_static(s,fn->params[i].type,fn->params[i].said)); }
/* Whether something with these loans may refer to what is gone before the program ends. */
static bool may_end(Borrow *bc,int loans) {
    for (;loans;loans=bc->nodes[loans].next) { LoanNode v=bc->nodes[loans]; if (!v.through || v.origin>=bc->outside) return true; }
    return false;
}
static const Expr *argument_of(const MirInst *call,int index) { const Expr *e=call->expr_ref; int i=index-(e && e->kind==EXPR_METHOD_CALL); return e && i>=0 && i<e->arg_count?e->args[i]:NULL; }
static const Expr *field_value(const Expr *e,const char *n) { for (int i=0;i<e->field_count;i++) if (eq(e->fields[i].name,n)) return e->fields[i].value; return NULL; }
/* A closure is made with this in it, which may be gone before the program ends. */
static void captured(Borrow *bc,const Expr *e,const char *part) {
    const char *n=e->str_val; if (!n) return;
    NAMED(i,bc->l->s->types,n) { Item *it=struct_at(bc->l->s,i); if (!it || !it->captures) continue;
        bool news=!it->lends; it->lends=true;
        for (int j=0;j<it->field_count;j++) if ((!part || eq(it->fields[j].name,part)) && !it->fields[j].may_end) news=it->fields[j].may_end=true;
        bc->all->again|=news && it->trusted; }
}
/* The loans of what gets there where `want` is asked for: a `&&T` that is given for a `&T` is read. */
static int as_asked(Borrow *bc,int place,int loans,const TypeExpr *want,const Expr *given) {
    const char *t=bc->l->f->locals[place].type_name; int have=bc->l->f->locals[place].window,asked=0;  /* a name for a place behind a `&` */
    for (;t && *t=='&';have++) t+=!strncmp(t,"&mut ",5)?5:1;
    if (!want || want->kind!=TY_REF) return loans;
    if (eq(t,"_") && given && given->full) { have=0; for (const TypeExpr *of=given->full;of && of->kind==TY_REF;of=of->inner) have++; }
    for (;want && want->kind==TY_REF;want=want->inner) asked++;
    for (;have>asked;have--) loans=read_out(bc,loans);
    return loans;
}
static void not_static(Borrow *bc,const MirInst *call,int index) {
    const Expr *a=argument_of(call,index);
    diag_add(bc->d,DIAG_ERROR,"CL4005",a?a->span:call->span,"this refers to something that may be gone while it is still used","It is asked for `'static`: what a thread uses, or a `&'static T`. Give it a value of its own: a clone, or an `Arc`, and write `move ||`.");
}
/* Whether this field is said to hold only references to what lasts: whoever reads it gets one, and whoever sets it has to give one. */
static TypeExpr *field_static(Borrow *bc,TypeExpr *of,const char *part) {
    if (!part) return NULL;
    for (const char *at=part;of && at;at=strchr(at,'.')?strchr(at,'.')+1:NULL) {
        size_t n=strcspn(at,"."); char *one=arena_alloc(bc->l->a,n+1); memcpy(one,at,n); one[n]=0;
        of=behind_refs(of); if (!of || of->kind!=TY_NAMED || eq(of->name,"Option") || eq(of->name,"Result")) return NULL;  /* a tuple says nothing: its type was found out */
        NAMED(i,bc->l->s->types,of->name) { Item *it=struct_at(bc->l->s,i); if (it && it->found_out) return NULL; }
        of=field_type(bc->l,of,one);
    }
    return of && type_static(bc->l->s,of,true)?of:NULL;
}
/* The same for what a closure took with it, as `r` in `move || f(r)`: as long as no such closure was given anything there that may end. */
static bool taken_static(Borrow *bc,int from,const char *part) {
    TypeExpr *of=behind_refs(full_type(bc->l,from)); if (!part || strchr(part,'.') || !of || of->kind!=TY_NAMED || !of->name) return false;
    NAMED(i,bc->l->s->types,of->name) { Item *it=struct_at(bc->l->s,i); if (!it || !it->captures) continue;
        for (int j=0;j<it->field_count;j++) if (eq(it->fields[j].name,part) && !it->fields[j].may_end && type_static(bc->l->s,it->fields[j].type,true)) { it->trusted=true; return true; } }
    return false;
}
static bool holds_refs(Borrow *bc,TypeExpr *t) { Seen seen; seen_init(&seen,false,false,false); t=behind_refs(t); return !t || !complete(t) || type_refs(bc->l->s,t,&seen); }
/* The entry of a map has the key, whose type is that of the keys in the map: `map.entry(k)` already lends the map what k refers to, as in Rust.
 * So what a method of the entry puts into the map from the entry itself is known there, and the `&mut` to the map is no part of it. */
static bool in_std(Borrow *bc,const Item *fn,const char *const *types) {
    const char *of=fn && fn->target_ref?fn->target_ref->name:NULL; if (!of) return false;
    NAMED(i,bc->l->s->types,of) { Item *it=type_at(bc->l->s,i); if (it && it->target_ref && it->target_ref->name) { of=it->target_ref->name; break; } }
    for (int k=0;types[k];k++) if (eq(of,types[k])) return true;
    return false;
}
static bool of_maps(Borrow *bc,const Item *fn,const char *n) {
    static const char *const maps[]={"HashMap__std","BTreeMap__std",NULL};
    return fn && eq(fn->source_name?fn->source_name:fn->name,n) && in_std(bc,fn,maps);
}
static bool of_entry(Borrow *bc,const Item *fn) {
    static const char *const entries[]={"Entry__std","TreeEntry__std",NULL};
    return in_std(bc,fn,entries);
}
/* `cell.set(x)`, `cell.replace(x)`, `once.set(x)`: what a cell takes, it has. */
static bool own_cell(Borrow *bc,const Item *fn) {
    static const char *const cells[]={"Cell__std","RefCell__std","OnceCell__std","OnceLock__std",NULL};
    const char *n=fn?fn->source_name?fn->source_name:fn->name:NULL,*of=fn && fn->target_ref?fn->target_ref->name:NULL;
    if (eq(n,"spawn") && eq(of,"Scope__std")) return true;  /* its threads go on */
    if (!n || !of || (!strstr(n,"set") && !strstr(n,"replace"))) return false;
    return in_std(bc,fn,cells);
}
/* `m.keys().copied().collect()`: what an iterator gave was read out of what it goes over, which is free again when the iterator is gone. */
/* `collect` and `collect__Vec_str`: a copy of it for some types. */
static bool copy_of(const char *n,const char *of) { size_t k=strlen(of); return n && !strncmp(n,of,k) && (!n[k] || (n[k]=='_' && n[k+1]=='_')); }
static bool items_copied(const Expr *e,const char *n) {
    static const char *const ends[]={"collect","next","next_back","last","nth","min","max","find",NULL},
        *const same[]={"filter","take","skip","rev","step_by","take_while","skip_while","fuse","inspect",NULL};
    bool is=false; if (!e || e->kind!=EXPR_METHOD_CALL || !n) return false;
    for (int i=0;ends[i] && !is;i++) is=copy_of(n,ends[i]);
    for (e=e->callee?e->callee:e->lhs;is && e && e->kind==EXPR_METHOD_CALL;e=e->callee?e->callee:e->lhs) {
        n=e->method_name; const Expr *f=e->arg_count==1?e->args[0]:NULL; bool on=false;
        if (!e->arg_count && (copy_of(n,"copied") || copy_of(n,"cloned"))) return true;
        if (copy_of(n,"map") && f && f->reads_out) return true;
        for (int i=0;same[i];i++) on|=copy_of(n,same[i]);
        if (!on) return false;
    }
    return false;
}
/* Whether what is written through something with these loans goes into a field that is said to hold only what lasts: `s.v.push(r)` of a
 * `v: Vec<&'static str>`. Who reads that field later relies on it. */
static TypeExpr *static_target(Borrow *bc,int through) {
    for (int j=through;j;j=bc->nodes[j].next) {
        LoanNode v=bc->nodes[j]; if (!written_through(bc,v)) continue;
        TypeExpr *t=full_type(bc->l,v.origin),*field=v.part?field_static(bc,t,bc->parts[v.part-1]):NULL;
        if (field) return field;
        if (type_static(bc->l->s,t=behind_refs(t),false)) return t;
    }
    return NULL;
}
/* Whether each `&` in this type is one to a text. */
static bool refers_to_str(const TypeExpr *t) {
    if (!t) return true;
    if (t->kind==TY_REF) return !t->is_mut && t->inner && (eq(t->inner->name,"str") || eq(t->inner->name,"String"));
    if (t->kind==TY_INFER || eq(t->name,"_") || !refers_to_str(t->inner)) return false;
    for (int i=0;i<t->arg_count;i++) if (!refers_to_str(t->args[i])) return false;
    return t->kind!=TY_NAMED || t->arg_count || !eq(t->name,"Vec");
}
/* Whether a value of this type has a text of its own in it, which a `&str` may refer to; what a `&` in there refers to is not in it. */
static bool owns_text(const SemaProgram *s,const TypeExpr *t,Seen *seen) {
    if (!t || t->kind==TY_REF) return false;
    if (t->kind==TY_INFER || eq(t->name,"_") || eq(t->name,"String") || eq(t->name,"Json") || owns_text(s,t->inner,seen)) return true;
    for (int i=0;i<t->arg_count;i++) if (owns_text(s,t->args[i],seen)) return true;
    if (t->kind!=TY_NAMED || !t->name) return false;
    for (int i=0;i<seen->n;i++) if (eq(seen->names[i],t->name)) return false;
    if (seen->n==(int)(sizeof(seen->names)/sizeof(seen->names[0]))) return true;
    seen->names[seen->n++]=t->name;
    NAMED(i,s->types,t->name) {
        Item *it=struct_at(s,i)?s->all_structs[i]:enum_at(s,i); if (!it) continue;
        for (int j=0;j<it->field_count;j++) if (owns_text(s,it->fields[j].type,seen)) return true;
        for (int j=0;j<it->variant_count;j++) {
            for (int k=0;k<it->variants[j].tuple_count;k++) if (owns_text(s,it->variants[j].tuple_types[k],seen)) return true;
            for (int k=0;k<it->variants[j].struct_field_count;k++) if (owns_text(s,it->variants[j].struct_fields[k].type,seen)) return true;
        }
    }
    return false;
}
/* Whether what this place gives there may end: `v.push(x)` of an `x: &&'static str` reads x, and what x is in may go. */
static bool ends_in_static(Borrow *bc,int place,int loans,TypeExpr *into,const Expr *given) {
    if (!may_end(bc,loans)) return false;
    TypeExpr *t=full_type(bc->l,place),*other[]={given?given->full:NULL,given?given->result:NULL};
    for (int i=0;i<2 && (!t || !complete(t) || (eq(t->name,"Vec") && !t->arg_count));i++) if (other[i]) t=other[i];
    if (type_static(bc->l->s,behind_refs(t),false)) return false;
    int want=levels(bc->l,into,0),have=t && complete(t)?levels(bc->l,t,0):0,named=bc->l->f->locals[place].window;
    for (const char *n=bc->l->f->locals[place].type_name;n && *n=='&';named++) n+=!strncmp(n,"&mut ",5)?5:1;
    if (named>have) have=named;
    for (;have>want;have--) loans=read_out(bc,loans);
    bool text_only=want==1 && have<=1 && refers_to_str(into);
    for (;loans;loans=bc->nodes[loans].next) {  /* what the caller has in a field that is said to last does */
        LoanNode v=bc->nodes[loans]; if (v.origin<bc->outside && v.through) continue;
        TypeExpr *of=full_type(bc->l,v.origin),*in=NULL; for (int i=0;i<bc->params;i++) if (bc->inner[i]==v.origin) of=full_type(bc->l,i);
        if (v.part) in=field_static(bc,of,bc->parts[v.part-1]);
        if (in && v.origin>=bc->inside) continue;  /* what the references in there refer to */
        if (!in && type_static(bc->l->s,behind_refs(of),false)) in=behind_refs(of);
        Seen seen; seen_init(&seen,false,false,false); if (!in || !text_only || owns_text(bc->l->s,in,&seen)) return true;  /* a `&str` from a list of `&'static str` is one of those, or was read out of there */
    }
    return false;
}
/* `v.push(r)` and `store(&mut holder,r)`: whatever can be written to and has room for a reference may now hold r. */
static void keep_given(Borrow *bc,Place *p,MirInst *call,Given *given,int count,int owner,int owner_loans) {
    static const char *const stores[]={"push","push_str","write_fmt","insert","set","append","extend","resize","replace","get_or_insert",NULL};
    Expr *e=call->expr_ref;
    bool library=library_method(bc->l,e,call->str_val);
    Item *known=called(bc,call);
    const unsigned char *keeps=kept_by(bc->all,bc->l->s,known);
    bool entry=of_maps(bc,known,"entry"),placed=of_maps(bc,known,"add_entered__"),entered=of_entry(bc,callee(bc,call));
    if (e && !known && (e->kind==EXPR_MACRO_CALL || (e->kind==EXPR_CALL && constructor(bc->l,e,call->str_val)))) return;  /* it is put together, and nothing in it changed */
    for (int i=0;i<count;i++) {
        const char *t=bc->l->f->locals[given[i].place].type_name;
        bool stored=given[i].written;
        if (stored && library) {
            stored=false;
            for (int k=0;stores[k];k++) if (eq(call->str_val,stores[k])) stored=true;
        }
        int to=given[i].index;
        TypeExpr *param=known && to<known->param_count && !known->params[to].is_self?known->params[to].type:NULL,*whole=full_type(bc->l,given[i].place);
        bool writable=(t && !strncmp(t,"&mut ",5)) || (param && param->kind==TY_REF && param->is_mut) || (whole && whole->kind==TY_REF && whole->is_mut);
        /* Also a `&mut` inside of it: `Option<&mut H>`, `(&mut H, i64)`, a struct with one. */
        Seen inner; seen_init(&inner,true,false,false); bool some=!whole || type_refs(bc->l->s,whole,&inner);
        for (int k=some?given[i].loans:0;k && !writable;k=bc->nodes[k].next) writable=bc->nodes[k].kind==BORROWED_MUT && !bc->nodes[k].read_only;
        bool cell=!stored && !writable && cell_at(bc,given[i].place);
        if (!stored && !writable && !cell) continue;
        Seen seen; seen_init(&seen,false,false,false);
        if (param?!type_refs(bc->l->s,param->kind==TY_REF?param->inner:param,&seen):!has_room(bc,given[i].place) || only_copies(bc,given[i].place)) continue;
        int others=0; TypeExpr *lasting=library || keeps?static_target(bc,given[i].loans):NULL;
        if (!lasting && (library || keeps) && given[i].receiver && owner>=0) lasting=static_target(bc,owner_loans);
        bool keyed=library && given[i].receiver && (eq(call->str_val,"insert") || eq(call->str_val,"set"));
        for (int j=0;j<count;j++) if (given[j].loans) {
            if (j==i && (library || is_plain_ref(bc->l,given[i].place,param))) continue;  /* one reference: there is no other part */
            if (j==i && (entry || entered || placed) && !given[i].index) continue;
            if (placed && given[j].index==1) continue;  /* the key of an entry */
            if (keyed && given[j].index==1) continue;  /* an index, or a key, of which a Map and a Json keep their own copy */
            if (cell && library && !known && !given[i].receiver) continue;  /* a method of the library only looks at its arguments */
            int kept=keeps && !(cell && own_cell(bc,known) && !known->params[given[j].index<known->param_count?given[j].index:0].is_self) && to<known->param_count && given[j].index<known->param_count?keeps[to*known->param_count+given[j].index]:ITSELF;
            if (entry) kept=ITSELF;
            if (!kept || (!is_ref(bc->l,given[j].place) && !has_room(bc,given[j].place) && !(bc->l->f->locals[given[j].place].keeps && holds_refs(bc,whole)))) continue;  /* `keeps`: a text that a pattern found behind a `&`, or a window */
            bool lent=given[j].receiver && !is_ref(bc->l,given[j].place);  /* the loans of such a one are of what is inside already */
            int these=(kept&ITSELF && !(library && eq(call->str_val,"append"))) || lent?given[j].loans:read_out(bc,given[j].loans);
            others=union_loans(bc,others,these);
            if (lasting && ends_in_static(bc,given[j].place,these,lasting,argument_of(call,given[j].index))) { not_static(bc,call,given[j].index); return; }
        }
        if (!others) continue;
        if (given[i].written || cell) { deposit(bc,p,given[i].place,others,0); deposit(bc,p,owner,others,0);
            if (given[i].receiver && owner>=0) for (int j=owner_loans;j;j=bc->nodes[j].next)
                if (written_through(bc,bc->nodes[j]) && bc->nodes[j].origin!=owner && room_behind(bc,bc->nodes[j])) deposit(bc,p,bc->nodes[j].origin,others,0); }
        for (int j=given[i].loans;j;j=bc->nodes[j].next)
            if (written_through(bc,bc->nodes[j]) && room_behind(bc,bc->nodes[j])) deposit(bc,p,bc->nodes[j].origin,others,0);
    }
}
/* Whether a value with these loans is or holds a `&mut`. */
static bool gives_away(Borrow *bc,int loans) {
    for (;loans;loans=bc->nodes[loans].next) { LoanNode v=bc->nodes[loans]; if (v.kind==BORROWED_MUT && !v.read_only && !v.depth) return true; }
    return false;
}
/* The method that this is an argument of. */
static const char *call_of(const MirInst *in) { return in->expr_ref?in->expr_ref->method_name:NULL; }
/* A struct or tuple that is not itself linear, and out of which every linear part has been moved, owes nothing. Only parts that
 * are leaves count: of one that holds linear parts of its own, only one may have been taken. */
static bool leaf(const SemaProgram *s,const TypeExpr *t) {
    if (t && t->kind==TY_NAMED) NAMED(i,s->types,t->name) {
        Item *it=type_at(s,i);
        for (int j=0;j<it->field_count;j++) if (linear(s,it->fields[j].type)) return false;
        return it->is_linear && !it->variant_count;
    }
    return true;
}
static bool emptied(Borrow *bc,Place *p,int id) {
    TypeExpr *t=full_type(bc->l,id);
    if (p[id].status!=INIT || !p[id].out || (p[id].out&1) || !t || (t->kind!=TY_NAMED && t->kind!=TY_TUPLE)) return false;
    if (t->kind==TY_TUPLE) {
        for (int i=0;i<t->arg_count;i++) if (linear(bc->l->s,t->args[i]) && (!leaf(bc->l->s,t->args[i]) || !(p[id].out&out_bit(part_number(bc,numbered(bc->l,i)))))) return false;
        return true;
    }
    NAMED(i,bc->l->s->types,t->name) {
        Item *it=struct_at(bc->l->s,i);
        if (!it || it->is_linear) return false;
        for (int j=0;j<it->field_count;j++) if (linear(bc->l->s,it->fields[j].type) && (!leaf(bc->l->s,it->fields[j].type) || !(p[id].out&out_bit(part_number(bc,it->fields[j].name))))) return false;
        return true;
    }
    return false;
}
#include "mir_show.h"
static bool lent_part(const TypeExpr *t);
static bool copied_text(const Expr *e);
static bool cut_of_new(Expr *e);
/* A list whose bytes are those of the text: the items of `s.bytes()` are numbers, those of `s.as_bytes()` a `&` into it, until somebody reads one with a `*`. */
enum { BYTE_VALUES=1, BYTE_PLACES=2, A_BYTE=3 };
static bool takes_bytes(const MirInst *in,int of);
static const TypeExpr *text_through(const TypeExpr *t);
static bool copies_ref(Lower *l,Expr *e);
static bool only_str(const TypeExpr *t);
static bool hands_on(Lower *l,const MirInst *in,int from);
static bool one_of_these(const char *n,const char *const *all);
static int lent_again(Borrow *bc,const Place *p,const Item *fn,int index,int set);
static Expr *given_expr(const MirInst *in);
static bool copied_out(Borrow *bc,const Expr *e,int id);
static int in_view(Borrow *bc,const Given *of);
static bool lent_text(const TypeExpr *t);
/* `*k` of a text: what the text refers to, where that is a `&str` in Rust that goes by the name of a text here, or else the text itself, which
 * nobody can take out of there. Which of them it is, is known once every way through the function was looked at: only a `&str` ever refers to something. */
static int text_itself(Borrow *bc,int set) {
    int out=read_out(bc,set);
    for (int k=set;k;k=bc->nodes[k].next) {
        int from=bc->nodes[k].origin; if (bc->nodes[k].depth || from>=bc->outside) continue;
        Seen seen; seen_init(&seen,false,false,false); TypeExpr *t=full_type(bc->l,from); if (bc->l->f->locals[from].parts || (t && t->kind!=TY_INFER && type_refs(bc->l->s,t,&seen))) continue;  /* `vec!["x"]` */
        if (!bc->settled) bc->unsettled=true; else if (!is_on(bc->ever,from)) out=include(bc,out,bc->nodes[k]);
    }
    return out;
}
static void check_block(Borrow *bc,MirBlock *b,Place *p) {
    MirFunc *f=bc->l->f;
    int payload=0,owner=-1,owner_loans=0,given_count=0,given_cap=0;
    memset(bc->held,0,sizeof(*bc->held)*(size_t)bc->words);
    for (int k=0;k<bc->n;k++) if (p[k].loans || p[k].out) on(bc->held,k);
    Given *given=NULL; bool shown=shows(bc);
    TypeExpr *back=f->ast_item->ret_type; Seen in_back; seen_init(&in_back,false,false,false);
    bool own_back=b->term==TERM_RETURN && b->ret_local>=0 && !f->ast_item->generic_count && (!back || (complete(back) && !type_refs(bc->l->s,back,&in_back)));  /* what is returned has no reference in it, whatever it was made of */
    for (int j=0;j<b->inst_count && !bc->d->error_count;j++) {
        MirInst *in=&b->insts[j]; int x=in->src1,y=in->src2,z=in->dst;
        const uint64_t *live=bc->live[b->id]+(size_t)j*(size_t)bc->words;
        if (!bc->settled) EACH(k,bc->held,bc->words) if (p[k].loans) on(bc->ever,k);
        EACH(k,bc->held,bc->words) if (!is_on(live,k)) { p[k].loans=0; if (in->src1!=k && !f->locals[k].is_linear) p[k].out=0;  /* what was taken out of a linear one is what it no longer owes */ if (!p[k].out) off(bc->held,k); }
        if (shown) show_step(bc,b,j,p);
        if (own_back && in->op==MIR_DROP && eq(in->str_val,"scope_end")) p[b->ret_local].loans=0;
        if (in->op==MIR_DROP && x>=0) {
            /* Also where paths were joined (enqueue) and only some of them set x: something still refers to it. */
            if (p[x].status!=INIT && eq(in->str_val,"scope_end") && lent_directly(bc,p,x)) { borrow_error(bc,x,in->span,4); continue; }
            /* Conditional drop: moved places have no initialized payload. */
            if (p[x].status==INIT || (p[x].status==MIXED && f->locals[x].is_linear)) {
                if (eq(in->str_val,"scope_end") && lent_directly(bc,p,x)) borrow_error(bc,x,in->span,4);
                else if (f->locals[x].is_linear && emptied(bc,p,x)) p[x]=(Place){.status=MOVED};
                else if (f->locals[x].is_linear) borrow_error(bc,x,in->span,0);
                else if (p[x].out || (loan(bc,p,x,0) && !lent_directly(bc,p,x))) p[x]=(Place){.status=MOVED};
                else use(bc,p,x,0,true,false,in->span);
            }
            continue;
        }
        Place value={.status=INIT};
        int part=part_number(bc,in->part);
        if (in->op==MIR_NOP && eq(in->str_val,"failed")) { p[x].loans=in->variant?of_variant(bc,p[x].loans,in->variant):0; continue; }
        if (in->op==MIR_NOP && eq(in->str_val,"past")) { if (x>=0 && !lent_directly(bc,p,x)) p[x].loans=0; continue; }
        if (in->op==MIR_NOP && eq(in->str_val,"ended")) { if (x>=0) { if (lent_directly(bc,p,x)) borrow_error(bc,x,in->span,4); p[x].loans=0; } continue; }
        if (in->op==MIR_NOP && eq(in->str_val,"dropped")) {
            if (lent_directly(bc,p,x)) borrow_error(bc,x,in->span,3);
            else if (in->int_val) p[x]=(Place){.status=MOVED};
            continue;
        }
        if (in->op==MIR_NOP && eq(in->str_val,"declared")) { if (x>=0) { p[x]=(Place){.status=UNINIT}; off(bc->held,x); } continue; }
        if (in->op==MIR_NOP && eq(in->str_val,"stopped")) {
            for (int i=(int)in->int_val;i<bc->n;i++) if ((p[i].status==INIT || p[i].status==MIXED) && f->locals[i].is_linear && !emptied(bc,p,i)) { borrow_error(bc,i,in->span,5); break; }
            if (b->term==TERM_PANIC) return;
            continue;
        }
        if (in->op==MIR_NOP && eq(in->str_val,"take")) {
            int one=y>=0?sole(bc->l->s,full_type(bc->l,y)):0;
            Seen seen; seen_init(&seen,false,false,false); if (one<=0 && y>=0 && in->int_val==PART_OF && has_drop(bc->l->s,full_type(bc->l,y),&seen)) one=1;
            if (one<0) one=gives_away(bc,p[y].loans)?-1:0;  /* the type is not known, but what it holds is */
            if (one && in->int_val==HELD_FAST) { if (y>=0 && linear(bc->l->s,full_type(bc->l,y))) kept_linear(bc->l->late,in->expr_ref); else held_fast(bc->l->late,in->expr_ref,one>0); }
            else if (one && x>=0) { p[x].out|=in->int_val==WHOLE?1:out_bit(part); on(bc->held,x); }
            continue;
        }
        if ((in->op==MIR_ASSIGN || in->op==MIR_MOVE) && x>=0) { value=p[x]; if (text_seen(bc->l,x) && (z<0 || !(f->locals[z].seen || f->locals[z].keeps))) value.loans=0; if ((f->locals[x].parts && copied_text(in->expr_ref)) || (z>=0 && *f->locals[z].name=='%' && copied_out(bc,in->expr_ref,x)) || (z>=0 && in->expr_ref && in->expr_ref->kind==EXPR_ASSIGN && copied_out(bc,in->expr_ref->rhs,x))) value.loans=0;
            else if (z>=0 && f->locals[x].window && !f->locals[z].window && lent_part(full_type(bc->l,x))) value.loans=read_out(bc,value.loans);
            if (z>=0 && value.loans) for (int k=levels_less(bc,x,z);k>0;k--) value.loans=read_out(bc,value.loans);
            if (z>=0 && f->locals[z].taken_out && f->locals[x].bytes==A_BYTE) value.loans=0; }  /* a text of its own is made of it */
        if (in->op==MIR_BORROW_MUT || in->op==MIR_BORROW_SHARED) {
            /* `&name` of a name that points into something borrows that, not the name */
            if (in->op==MIR_BORROW_SHARED && x>=0 && in->expr_ref && in->expr_ref->lends_name) value.loans=include(bc,behind(bc,p[x].loans),(LoanNode){.origin=x,.kind=BORROWED_SHARED});
            else if (in->op==MIR_BORROW_SHARED && x>=0 && in->int_val && f->locals[x].window) value.loans=include(bc,behind(bc,p[x].loans),(LoanNode){.origin=x,.kind=BORROWED_SHARED,.exact=true});
            else if (in->op==MIR_BORROW_SHARED && x>=0 && ((f->locals[x].window && (p[x].loans || f->locals[x].for_good || f->locals[x].behind_claim)) || (f->locals[x].parts && *f->locals[x].name=='%'))) {
                const TypeExpr *t=full_type(bc->l,z),*held=full_type(bc->l,x); Expr *of=in->expr_ref && in->expr_ref->kind==EXPR_UNARY?operand(in->expr_ref):NULL;
                bool taken=f->locals[x].window && held && held->kind==TY_REF && !held->is_mut && of && of->kind==EXPR_UNARY && of->op==TOK_STAR && operand(of) && operand(of)->kind==EXPR_IDENT;  /* `t = *x` of an x that names a `&P` in a list: that `&P`, and not the place where it is */
                value.loans=taken?read_out(bc,p[x].loans):p[x].loans;
                if (f->locals[x].parts && ((t && t->kind==TY_REF && t->inner && t->inner->kind==TY_REF) || !strncmp(f->locals[z].type_name,"&&",2))) value.loans=union_loans(bc,value.loans,behind(bc,p[x].loans));  /* `&o.get(0).unwrap()`: a `*` takes the text out of it again */
            }
            else value.loans=borrowed(bc,p,x,part,operand(in->expr_ref),in->bin_op==TOK_STAR,in->op==MIR_BORROW_MUT,false);
        }
        if (z<0 && x>=0 && eq(in->str_val,"owner")) {
            Expr *call=in->expr_ref;
            owner=x; owner_loans=borrowed(bc,p,x,part,call->callee?call->callee:call->lhs,in->int_val,in->bin_op==TOK_MUT,true);
        }
        /* Field and argument markers are contiguous before their consumer.
         * Capture the loans before moving each payload out of its slot. */
        if (z<0 && x>=0 && (eq(in->str_val,"field") || eq(in->str_val,"arg"))) {
            bool receiver=eq(in->str_val,"arg") && in->int_val==0 && (in->bin_op==TOK_AMP || in->bin_op==TOK_MUT);
            bool pointer=is_ref(bc->l,x);
            if (receiver && in->bin_op==TOK_MUT) {
                p[x].loans=anywhere(bc,p[x].loans);
            }
            const Expr *whole=eq(in->str_val,"arg")?given_expr(in):in->part && in->expr_ref->kind==EXPR_STRUCT_LIT?field_value(in->expr_ref,in->part):NULL;
            int held=text_seen(bc->l,x) || (f->locals[x].parts && copied_text(given_expr(in))) || copied_out(bc,whole,x)?0:items_written(in->expr_ref)?of_items(bc,p[x].loans):placed(bc,p[x].loans,eq(in->str_val,"field")?part:0);
            int lends=receiver && !pointer?behind(bc,held):held;
            if (eq(in->str_val,"arg")) {
                given=expand(bc->l->a,given,given_count,&given_cap,sizeof(*given));
                given[given_count++]=(Given){x,held,pointer?read_out(bc,held):held,(int)in->int_val,receiver,receiver && in->bin_op==TOK_MUT,0};
            }
            if (eq(in->str_val,"field") && in->expr_ref->kind==EXPR_STRUCT_LIT && may_end(bc,p[x].loans)) captured(bc,in->expr_ref,in->part);
            if (eq(in->str_val,"field") && in->part && in->expr_ref->kind==EXPR_STRUCT_LIT && may_end(bc,p[x].loans) && field_static(bc,in->expr_ref->full,in->part) && may_end(bc,as_asked(bc,x,p[x].loans,field_static(bc,in->expr_ref->full,in->part),field_value(in->expr_ref,in->part)))) { not_static(bc,in,-1); return; }
            if (receiver && owner>=0) lends=union_loans(bc,lends,owner_loans);
            else if (receiver && !pointer && in->bin_op!=TOK_MUT && (f->locals[x].window || (f->locals[x].view && f->locals[x].parts) || (text_seen(bc->l,x) && eq(call_of(in),"as_str"))) && p[x].loans) lends=union_loans(bc,lends,p[x].loans);  /* it lends the place its name stands for */
            else if (receiver) {
                /* Track receiver borrow only if it can escape into the return value (checked at CALL). */
                /* A receiver that is itself a reference lends what it refers to, not its own place. */
                lends=include(bc,lends,(LoanNode){.origin=x,.kind=in->bin_op==TOK_MUT?BORROWED_MUT:BORROWED_SHARED,.through=pointer});
            }
            if (eq(in->str_val,"arg")) given[given_count-1].lends=lends;
            payload=union_loans(bc,payload,lends);
        }
        if (in->op==MIR_CALL || in->op==MIR_FFI_CALL) {
            MirLocal *result=&f->locals[z];
            bool may_hold_ref = result->parts || result_refs(bc->l,in,result->type_name);
            keep_given(bc,p,in,given,given_count,owner,owner_loans);
            Item *known=called(bc,in);
            for (int k=0;known && k<given_count;k++) if (param_static(bc->l->s,known,given[k].index) && may_end(bc,given[k].receiver?given[k].lends:as_asked(bc,given[k].place,given[k].loans,known->params[given[k].index].type,argument_of(in,given[k].index)))) { not_static(bc,in,given[k].index); return; }
            if (in->op==MIR_FFI_CALL && in->expr_ref) NAMED(i,bc->l->s->externs,in->str_val) { TypeExpr *t=bc->l->s->all_extern_fns[i]->ret_type; if (t && t->kind==TY_REF && t->lasts) payload=0; }  /* there for good */
            const unsigned char *gives=known?known_of(bc->all,bc->l->s,known,true):NULL;
            for (int k=0;!known && k<given_count && z>=0 && in->expr_ref->kind==EXPR_CALL;k++) {  /* `S(r)` */
                char at[16]; snprintf(at,sizeof(at),"%d",given[k].index);
                if (may_end(bc,given[k].loans) && constructor(bc->l,in->expr_ref,in->str_val) && field_static(bc,full_type(bc->l,z),at) && may_end(bc,as_asked(bc,given[k].place,given[k].loans,field_static(bc,full_type(bc->l,z),at),argument_of(in,given[k].index)))) { not_static(bc,in,given[k].index); return; }
            }
            if (gives && may_hold_ref) {  /* what it found in an argument is not lent by the argument */
                payload=0; bool told=false; for (int j=0;j<known->attr_count;j++) told|=eq(known->attrs[j].name,"fresh");  /* a text of its own, whatever its type says */
                told|=only_str(known->ret_type) && known->body && !clack_only_views(known->texts);  /* it returns copies */
                told|=known->gives_lasting || (known->ret_type && type_static(bc->l->s,known->ret_type,true));  /* `-> &'static str`: only what `gives` says of the body */
                for (int k=0;k<known->param_count;k++) told|=gives[k]!=0;
                bool guard=known->param_count && known->params[0].is_self && known->params[0].self_ref && (known->span.file_id==bc->l->s->library_file || known->span.file_id==bc->l->s->traits_file) && guard_in(bc->l->s,known->ret_type); told|=guard;
                for (int k=0;k<given_count;k++) {
                    int how=given[k].index<known->param_count?gives[given[k].index]:ITSELF;
                    if (given[k].receiver && guard) how=ITSELF;
                    if (how || !told) payload=union_loans(bc,payload,lent_again(bc,p,known,given[k].index,(how&(ITSELF|INSIDE))==INSIDE || (known->gives_inner && !(given[k].index<64 && known->given_whole>>given[k].index&1))?given[k].held:given[k].lends));  /* told of another: not of this one */
                    if (how&ITSELF_BEHIND) payload=union_loans(bc,payload,behind(bc,given[k].lends));
                    if (how&INSIDE_BEHIND && is_ref(bc->l,given[k].place)) payload=union_loans(bc,payload,behind(bc,given[k].held));
                }
            }
            static const char *const others[]={"unwrap_or","or","get_or_insert","insert","replace",NULL};  /* what these are given is as good as what was there */
            if (copied_text(in->expr_ref) && only_str(full_type(bc->l,z)) && !gives_element(bc,known)) value.loans=0;  /* a copy was made of what it gave */
            else if (given_count && in->expr_ref->text==TEXT_SAME) value.loans=in_view(bc,&given[0]);  /* `t.clone()` of a view is that view */
            else if (result->parts && given_count && given[0].receiver && hands_on(bc->l,in,given[0].place)) {  /* the option is taken apart, or the view is cut: what was in it goes on */
                value.loans=0; for (int k=0;k<given_count;k++) value.loans=union_loans(bc,value.loans,k && one_of_these(in->str_val,others)?given[k].loans:in_view(bc,&given[k]));
            } else if (may_hold_ref && given_count==1 && given[0].receiver && eq(in->str_val,"clone") && library_method(bc->l,in->expr_ref,"clone") && (given[0].held || given[0].loans)) {
                /* What a copy refers to is what the first one refers to, and not the first one. */
                size_t of=strspn(f->locals[given[0].place].type_name,"&"),is=strspn(result->type_name,"&");
                value.loans=of>is?given[0].loans:given[0].held;
            } else if (result->bytes && given_count && given[0].receiver && !f->locals[given[0].place].bytes) value.loans=text_through(f->locals[given[0].place].full)?in_view(bc,&given[0]):payload;
            else if (constructor(bc->l,in->expr_ref,in->str_val) || may_hold_ref)
                value.loans=in->expr_ref->kind==EXPR_METHOD_CALL && in->expr_ref->lends && lends_element(in->str_val)?for_reading(bc,payload):payload;
            else if (given_count && given[0].receiver && library_method(bc->l,in->expr_ref,in->str_val) && !makes_new(in->str_val) && !cut_of_new(in->expr_ref) &&
                     text_refs(bc->l->s,result->type_name,true)) {
                /* What was inside the receiver is now in the result: `o.unwrap()`, `v.pop()`, `m.get(k)`. */
                value.loans=given[0].held;
                if (!strncmp(in->str_val,"unwrap_or",9)) for (int k=1;k<given_count;k++) value.loans=union_loans(bc,value.loans,given[k].loans);
            }
            else if (result->refers) value.loans=payload;
            if (known && known->ret_type && !known->generic_count && complete(known->ret_type)) value.loans=not_the_name(bc,known->ret_type,value.loans);
            if (items_copied(in->expr_ref,in->str_val)) value.loans=read_out(bc,value.loans);
            if ((eq(in->str_val,"Ok") || eq(in->str_val,"Err")) && in->expr_ref->kind==EXPR_CALL && constructor(bc->l,in->expr_ref,in->str_val) && !own_variant(bc->l,in->expr_ref->callee?in->expr_ref->callee:in->expr_ref->lhs,in->str_val))
                value.loans=placed(bc,value.loans,part_number(bc,eq(in->str_val,"Ok")?"?Ok":"?Err"));
            /* `handle.join()` of a scoped thread: the handle refers to the scope, what the thread gave cannot. Nor can a closure's value refer to a `bool` that it only asks. */
            if (value.loans && known && (known->span.file_id==bc->l->s->library_file || known->span.file_id==bc->l->s->traits_file || (given_count && of_a_closure(bc,full_type(bc->l,given[0].place))))) value.loans=as_far_as_fits(bc,z,value.loans);
            if (eq(in->str_val,"vec") && in->expr_ref->op==TOK_SEMI && (gives_away(bc,payload) || f->locals[z].is_linear)) borrow_error(bc,z,in->span,f->locals[z].is_linear?1:3);
            if (given_count && given[0].receiver && !result->bytes && takes_bytes(in,f->locals[given[0].place].bytes)) value.loans=0;  /* a number, or a list of its own */
            given_count=0; owner=-1; payload=0;
        } else if (in->op==MIR_NOP && eq(in->str_val,"aggregate")) {
            /* `[x; n]` and `vec![x; n]` would hand out one `&mut` n times. */
            if (in->expr_ref->kind==EXPR_ARRAY_REPEAT && (gives_away(bc,payload) || f->locals[z].is_linear)) borrow_error(bc,z,in->span,f->locals[z].is_linear?1:3);
            value.loans=payload; payload=0;
        } else if (z>=0 && x>=0 && in->op==MIR_NOP && (eq(in->str_val,"project") || eq(in->str_val,"next"))) {
            /* A pattern or a loop may bind references into x itself, or copies of what is in there. */
            int was=p[x].loans; if (in->variant) p[x].loans=of_variant(bc,was,in->variant);
            if (in->within) for (const TypeExpr *t=full_type(bc->l,x);t && t->kind==TY_REF && !t->is_mut && t->inner && t->inner->kind==TY_REF && !t->inner->is_mut;t=t->inner) p[x].loans=read_out(bc,p[x].loans);  /* `match &o` of an o that is a `&` itself: the names are in what that refers to */
            bool item=!part && eq(in->str_val,"next") && is_items(full_type(bc->l,x));
            value.loans=item?of_items(bc,is_ref(bc->l,x) && in->bin_op==TOK_AMP?read_out(bc,p[x].loans):p[x].loans):is_ref(bc->l,x)?inexact(bc,in->bin_op==TOK_AMP?read_out(bc,p[x].loans):p[x].loans):in_field(bc,p[x].loans,part,false);
            if (!in->part && eq(in->str_val,"project") && lent_text(f->locals[x].full)) value.loans=p[x].loans;  /* a name for all of a `&str` is that view again */
            if (f->locals[z].for_good) value.loans=0;
            else if (f->locals[z].window || in->bin_op==TOK_DOTDOT) { int all=is_ref(bc->l,x) || f->locals[x].window || f->locals[x].claims?p[x].loans:behind(bc,p[x].loans); value.loans=for_reading(bc,item?of_items(bc,all):inexact(bc,all)); }  /* it points into what x refers to */
            if (text_seen(bc->l,z)) value.loans=union_loans(bc,value.loans,for_reading(bc,inexact(bc,p[x].loans)));  /* it is a `&` in Rust, and `n.as_str()` of it lasts as long as that */
            if (value.loans && in->part && field_static(bc,full_type(bc->l,x),in->part)) {  /* what the field refers to lasts: only the field itself is lent */
                int own=0; if (is_ref(bc->l,x) || f->locals[x].window) for (int k=value.loans;k;k=bc->nodes[k].next) if (!bc->nodes[k].depth) own=include(bc,own,bc->nodes[k]);
                value.loans=own;
            }
            /* A `&mut` seen through a `&` is good only as long as that `&` is: nobody uses it meanwhile. */
            if (f->locals[z].lent) value.loans=for_reading(bc,inexact(bc,p[x].loans));
            if (f->locals[x].bytes==BYTE_VALUES && eq(in->str_val,"next")) value.loans=0;  /* a number */
            p[x].loans=was;
        } else if (z>=0 && x>=0 && (in->op==MIR_UNOP || in->op==MIR_INDEX) && text_refs(bc->l->s,f->locals[z].type_name,true)) {
            Expr *e=in->expr_ref;
            bool read=in->op==MIR_INDEX || (e && e->kind==EXPR_FIELD) || dereference(e);
            if (e && e->kind==EXPR_UNARY && (e->op==TOK_MINUS || e->op==TOK_BANG)) value.loans=0;  /* a number of its own; `-x` of a type of the program is a call */
            else if (!read) value.loans=inexact(bc,p[x].loans);
            else if (dereference(e) && text_behind(full_type(bc->l,z))) value.loans=text_itself(bc,p[x].loans);
            else if (dereference(e) && f->locals[x].bytes==A_BYTE) value.loans=0;  /* a number */
            else if (f->locals[x].refs<0) value.loans=0;
            else {
                value.loans=is_ref(bc->l,x) || (f->locals[x].window && copies_ref(bc->l,e))?read_out(bc,p[x].loans):p[x].loans;
                if (in->op==MIR_INDEX && f->locals[x].bytes && !f->locals[z].bytes) value.loans=0;  /* a number */
                else if (in->op==MIR_INDEX && is_items(full_type(bc->l,x))) value.loans=of_items(bc,value.loans);
                else if (!dereference(e)) value.loans=in_field(bc,value.loans,in->op==MIR_INDEX?0:part,false);
                if (in->op!=MIR_INDEX && through_guard(bc,x,in->part)) value.loans=read_out(bc,value.loans);
                if (value.loans && in->op!=MIR_INDEX && in->part && field_static(bc,full_type(bc->l,x),in->part)) value.loans=0;
            }
        }
        bool store=in->op==MIR_NOP && eq(in->str_val,"store") && x>=0 && y>=0;
        bool one=store || (z<0 && eq(in->str_val,"owner")) || in->op==MIR_UNOP || in->op==MIR_BORROW_MUT || in->op==MIR_BORROW_SHARED;
        /* Writing over a linear value, in a field, an element or behind a reference, would lose it. */
        if (store && (f->locals[y].is_linear || (!f->ast_item->generic_count && linear(bc->l->s,full_type(bc->l,y)))) && !(p[x].out&(part?out_bit(part):1))) borrow_error(bc,x,in->span,0);
        if (store && in->only_named && x>=0 && part) p[x].out=part_back(bc,p[x].out,part);  /* it is full again */
        if (!(in->only_named && !store && x>=0 && p[x].status==INIT && !(p[x].out&1))) use(bc,p,x,one?part:0,in->op==MIR_MOVE,in->op==MIR_BORROW_MUT || in->bin_op==TOK_MUT,in->span);
        if (store && in->part && may_end(bc,p[y].loans) && field_static(bc,full_type(bc->l,x),in->part) && may_end(bc,as_asked(bc,y,p[y].loans,field_static(bc,full_type(bc->l,x),in->part),in->expr_ref?in->expr_ref->rhs:NULL))) { not_static(bc,in,-1); return; }
        TypeExpr *lasting=store && p[y].loans && (in->int_val || maybe_ref(bc->l,x))?static_target(bc,p[x].loans):NULL;
        if (lasting && ends_in_static(bc,y,p[y].loans,lasting,in->expr_ref?in->expr_ref->rhs:NULL)) { not_static(bc,in,-1); return; }
        if (store && p[y].loans) {  /* through a reference, what it was borrowed from holds the new value too */
            if (in->int_val || maybe_ref(bc->l,x) || through_guard(bc,x,in->part?in->part:in->expr_ref?field_at_base(in->expr_ref->lhs):NULL)) deposit(bc,p,x,p[y].loans,0);
            else { p[x].loans=union_loans(bc,p[x].loans,placed(bc,p[y].loans,part)); on(bc->held,x); }
        }
        use(bc,p,y,0,store,false,in->span);
        if (z>=0) {
            if (value.loans && !f->locals[z].window && !f->locals[z].keeps && !f->locals[z].refers && !text_seen(bc->l,z) && plain_value(bc->l,z)) value.loans=0;
            /* What has no `&mut` in it by its type only reads, whatever else was in the thing it comes from. */
            TypeExpr *t=value.loans?full_type(bc->l,z):NULL; Seen seen; seen_init(&seen,true,false,false);
            if (t && !type_refs(bc->l->s,t,&seen)) value.loans=mapped(bc,value.loans,SHARED_ONLY);
            if (t && t->kind!=TY_REF && !f->locals[z].window && !f->locals[z].lent && type_static(bc->l->s,t,false)) value.loans=0;  /* each reference in there is a field that was given what lasts */
            if (value.loans && in->op==MIR_UNOP && x>=0 && t && t->kind==TY_REF && !t->is_mut && taken_static(bc,x,in->part)) value.loans=0;
            if (p[z].status==INIT && f->locals[z].is_linear && !emptied(bc,p,z)) borrow_error(bc,z,in->span,0);
            if (lent_directly(bc,p,z)) borrow_error(bc,z,in->span,in->op==MIR_NOP && eq(in->str_val,"next")?4:3);
            EACH(k,bc->held,bc->words) if (p[k].loans) p[k].loans=without_through(bc,p[k].loans,z);
            value.loans=without_through(bc,value.loans,z);
            p[z]=value; if (value.loans || value.out) on(bc->held,z);
        }
    }
    if (bc->d->error_count) return;
    EACH(i,bc->held,bc->words) if (!is_on(bc->live[b->id]+(size_t)b->inst_count*(size_t)bc->words,i)) p[i].loans=0;
    Span sp=b->cond_expr?b->cond_expr->span:f->ast_item->span;
    if (b->term==TERM_RETURN || b->term==TERM_PANIC) {
        int escaping=b->ret_local>=0?p[b->ret_local].loans:0;
        TypeExpr *declared=f->ast_item->ret_type; Seen seen; seen_init(&seen,false,false,false);
        if (b->term==TERM_RETURN && !f->ast_item->generic_count && (!declared || (complete(declared) && !type_refs(bc->l->s,declared,&seen)))) escaping=0;
        if (b->term==TERM_RETURN) for (int k=escaping;k;k=bc->nodes[k].next) for (int j=0;j<bc->params;j++) {
            int o=bc->nodes[k].origin,what=o==j || o==bc->lent[j]?ITSELF:bc->lent[j]>=0 && o==bc->inner[j]?INSIDE:0;
            if (what && bc->nodes[k].depth) what|=what==ITSELF?ITSELF_BEHIND:INSIDE_BEHIND;
            if (what & ~bc->fn->gives[j]) { bc->fn->gives[j]|=(unsigned char)what; bc->all->again|=bc->fn->asked; }
        }
        while (escaping && bc->nodes[escaping].through) escaping=bc->nodes[escaping].next;
        if (escaping) {
            int origin=bc->nodes[escaping].origin;
            borrow_error(bc,origin,f->locals[b->ret_local].span,4);
            return;
        }
        use(bc,p,b->ret_local,0,true,false,sp);
        for (int i=0;i<bc->n;i++) if ((p[i].status==INIT || p[i].status==MIXED) && f->locals[i].is_linear && !emptied(bc,p,i)) borrow_error(bc,i,f->locals[i].span,0);
    } else {
        use(bc,p,b->cond_local,0,false,false,sp);
        bool literal=b->cond_expr && b->cond_expr->kind==EXPR_BOOL;
        if (!literal || b->cond_expr->bool_val) enqueue(bc,b->target_true,p);
        if (!literal || !b->cond_expr->bool_val) enqueue(bc,b->target_false,p);
    }
}
static void ownership(Program *all,Checked *fn) {
    Lower *l=&fn->l; DiagList *d=all->d;
    fn->state=CHECKING; all->depth++;
    Arena tmp; arena_init(&tmp);
    /* What the caller reaches through a parameter outlives this function, wherever the parameter itself goes. It is a place
     * of its own, lent to the parameter, so a local stored there by any route is seen to escape. */
    MirFunc with=*l->f,*f=&with;
    Lower scratch=*l; scratch.a=&tmp; scratch.f=f;
    Borrow bc={.l=&scratch,.d=d,.outside=f->local_count,.all=all};
    int params=l->f->ast_item->param_count;
    bc.inside=f->local_count;
    if (!f->local_count) { arena_free(&tmp); fn->state=CHECKED; all->depth--; return; }
    MirLocal *locals=arena_alloc(&tmp,sizeof(MirLocal)*3*(size_t)f->local_count);
    int *lent=arena_alloc(&tmp,sizeof(int)*(size_t)f->local_count),*inner=arena_alloc(&tmp,sizeof(int)*(size_t)f->local_count);
    memcpy(locals,f->locals,sizeof(MirLocal)*(size_t)f->local_count);  /* what is found out of these from here on ends with `tmp` */
    f->locals=locals;
    for (int i=0;i<bc.outside;i++) {
        MirLocal v=locals[i];
        lent[i]=-1;
        if (!v.is_param || (!is_ref(&scratch,i) && !has_room(&bc,i)) || param_static(l->s,l->f->ast_item,i)) continue;
        if (v.full && v.full->kind==TY_REF) v.full=v.full->inner;
        v.id=lent[i]=f->local_count; v.type_name=(char *)referent(v.type_name); v.is_linear=false;
        locals[f->local_count++]=v;
    }
    /* What the references inside that refer to is another place yet: reading one out leaves the first and keeps the second. */
    bc.inside=f->local_count;
    for (int i=0;i<bc.outside;i++) {
        inner[i]=-1;
        if (lent[i]<0 || !has_room(&bc,i) || (i<params && type_static(l->s,behind_refs(full_type(&scratch,i)),l->f->ast_item->params[i].said))) continue;  /* nor where it lasts: `v: &V` of a struct that has only `&'static` */
        MirLocal v=locals[i]; v.full=NULL; v.type_name="_"; v.refs=0; v.is_linear=false;
        v.id=inner[i]=f->local_count; locals[f->local_count++]=v;
    }
    bc.n=f->local_count; bc.fn=fn; bc.lent=lent; bc.inner=inner; bc.params=params;
    bc.itself=arena_alloc(&tmp,sizeof(bool)*(size_t)bc.n); memset(bc.itself,0,sizeof(bool)*(size_t)bc.n);
    bc.nodes=expand(&tmp,NULL,0,&bc.node_cap,sizeof(LoanNode));
    bc.node_count=1; /* empty loan list */
    bc.seen=arena_alloc(&tmp,sizeof(State*)*f->block_count);
    memset(bc.seen,0,sizeof(State*)*f->block_count);
    bc.words=(bc.n+63)/64;
    bc.live=arena_alloc(&tmp,sizeof(uint64_t*)*(size_t)f->block_count); bc.held=arena_alloc(&tmp,sizeof(uint64_t)*(size_t)bc.words);
    liveness(&bc);
    size_t room=sizeof(Place)*CHUNK*(size_t)chunks(&bc);
    Place *p=arena_alloc(&tmp,room); memset(p,0,room);
    bc.now=arena_alloc(&tmp,sizeof(Chunk *)*(size_t)chunks(&bc));
    for (int i=0;i<bc.n;i++) if (f->locals[i].is_param) p[i].status=INIT;
    for (int i=0;i<bc.outside;i++) if (lent[i]>=0) {
        bool shared=*f->locals[i].type_name=='&' && strncmp(f->locals[i].type_name,"&mut ",5);
        p[i].loans=include(&bc,0,(LoanNode){.origin=lent[i],.through=true,.exact=true,.kind=shared?BORROWED_SHARED:BORROWED_MUT});
        if (inner[i]<0) continue;
        TypeExpr *t=full_type(&scratch,i); Seen seen; seen_init(&seen,true,false,false);
        bool mut=!t || type_refs(scratch.s,t->kind==TY_REF?t->inner:t,&seen);
        p[i].loans=include(&bc,p[i].loans,(LoanNode){.origin=inner[i],.through=true,.kind=mut?BORROWED_MUT:BORROWED_SHARED,.read_only=shared,.exact=true,.depth=1});
    }
    if (shows(&bc)) show_locals(&bc);
    in_order(&bc); Place *first=arena_alloc(&tmp,sizeof(Place)*bc.n); memcpy(first,p,sizeof(Place)*bc.n);
    bc.ever=arena_alloc(&tmp,sizeof(uint64_t)*(size_t)bc.words); memset(bc.ever,0,sizeof(uint64_t)*(size_t)bc.words);
 again:
    enqueue(&bc,0,p);
    for (State *s;!d->error_count && (s=next_waiting(&bc));) {
        for (int c=0;c<chunks(&bc);c++) memcpy(p+c*CHUNK,s->parts[c]->p,sizeof(s->parts[c]->p));
        bc.from=s;
        MirBlock *b=&f->blocks[s->block];
        check_block(&bc,b,p);
        /* Parameters are the first locals, in order. */
        if (b->term==TERM_RETURN) for (int i=0;i<params;i++) if (lent[i]>=0)
            for (int k=union_loans(&bc,p[lent[i]].loans,inner[i]>=0?p[inner[i]].loans:0);k;k=bc.nodes[k].next) for (int j=0;j<params;j++) {
                int what=lent[j]<0?0:lent[j]==bc.nodes[k].origin?ITSELF:inner[j]==bc.nodes[k].origin?INSIDE:0;
                if (what & ~fn->keeps[i*params+j]) { fn->keeps[i*params+j]|=(unsigned char)what; all->again|=fn->asked; }
            }
    }
    if (bc.unsettled && !bc.settled && !d->error_count) { bc.settled=true; memset(bc.seen,0,sizeof(State*)*f->block_count); memcpy(p,first,sizeof(Place)*bc.n); goto again; }
    if (f->ast_item->swaps && params==2) {  /* it has no body: what is in the one is in the other from then on */
        if (~fn->keeps[1]&INSIDE || ~fn->keeps[2]&INSIDE) all->again|=fn->asked;
        fn->keeps[1]|=INSIDE; fn->keeps[2]|=INSIDE;
    }
    /* One parameter with both in it, as `(&mut Vec<&T>, &T)`: what one part of it refers to may now hold the other. */
    for (int i=0;i<params;i++) if (lent[i]>=0) {
        int what=(bc.itself[lent[i]]?ITSELF:0)|(inner[i]>=0 && bc.itself[inner[i]]?INSIDE:0);
        if (what & ~fn->keeps[i*params+i]) { fn->keeps[i*params+i]|=(unsigned char)what; all->again|=fn->asked; }
    }
    if (getenv("CLACK_SHOW_ROOM")) { size_t b=arena_used(&tmp); if (b>50000000) fprintf(stderr,"%zu MB %s: %d places, %d blocks, %d states, %d loans\n",b>>20,f->name,bc.n,f->block_count,bc.states,bc.node_count); }
    arena_free(&tmp);
    fn->state=CHECKED; all->depth--;
}
static void text(StrBuf *s,const char *v) {
    if (!v) sb_push_str(s,"-:"); else { sb_printf(s,"%zu:",strlen(v)); sb_push_str(s,v); }
}
static void serialize_expr(StrBuf *s,Expr *e) {
    if (!e) { sb_push_char(s,'_'); return; }
    sb_printf(s,"(%d,%d,%lld,%d,%d;",e->kind,e->op,(long long)e->int_val,e->bool_val,e->is_mut_ref);
    text(s,e->str_val); text(s,e->method_name); text(s,e->resolved_type);
    for (int i=0;i<e->path_len;i++) text(s,e->path_segs[i]);
    if (e->names_item) sb_push_str(s,"item:");
    serialize_expr(s,e->lhs); serialize_expr(s,e->rhs); serialize_expr(s,e->callee);
    for (int i=0;i<e->arg_count;i++) serialize_expr(s,e->args[i]);
    for (int i=0;i<e->stmt_count;i++) {
        Stmt *st=e->stmts[i]; if (!st) continue;
        text(s,st->let_pat?st->let_pat->name:NULL); serialize_expr(s,st->let_init); serialize_expr(s,st->expr);
    }
    serialize_expr(s,e->tail_expr); serialize_expr(s,e->cond); serialize_expr(s,e->then_branch); serialize_expr(s,e->else_branch);
    sb_push_char(s,')');
}
static void serialize(StrBuf *s,MirFunc *f) {
    text(s,f->name); sb_printf(s," F%d,%d,%d,%d,%d\n",f->local_count,f->block_count,f->is_total,f->is_pure,f->is_never_panics);
    for (int i=0;i<f->local_count;i++) {
        MirLocal *v=&f->locals[i]; text(s,v->name); text(s,v->type_name);
        sb_printf(s," L%d,%d,%d,%d,%d\n",i,v->is_mut,v->is_copy,v->is_linear,v->is_param);
    }
    for (int i=0;i<f->block_count;i++) {
        MirBlock *b=&f->blocks[i]; sb_printf(s,"B%d\n",i);
        for (int j=0;j<b->inst_count;j++) {
            MirInst *in=&b->insts[j];
            sb_printf(s,"I%d,%d,%d,%d,%d,%lld,%a,%d,%u,%u;",in->op,in->dst,in->src1,in->src2,in->bin_op,
                (long long)in->int_val,in->float_val,in->span.file_id,in->span.start,in->span.end);
            text(s,in->str_val);
            if (in->op>=MIR_REQUIRE && in->op<=MIR_INVARIANT) serialize_expr(s,in->expr_ref);
            sb_push_char(s,'\n');
        }
        sb_printf(s,"T%d,%d,%d,%d,%d\n",b->term,b->cond_local,b->target_true,b->target_false,b->ret_local);
    }
}
void clack_mir_sha256(const MirProgram *mir,char out[65]) {
    StrBuf data; sb_init(&data); sb_push_str(&data,"clack-mir-v1\n");
    for (int i=0;i<mir->func_count;i++) serialize(&data,&mir->funcs[i]);
    clack_sha256_hex_buf((const uint8_t*)data.data,data.len,out); sb_free(&data);
}
/* A function, from its parameters to its end. Returns where its value is. */
static int lower_function(Lower *l,Item *it) {
    l->b=block(l);
        for (int j=0;j<it->param_count;j++) {
            Param *p=&it->params[j];
            char *t=typename_of(l,p->type);
            if (p->is_self) for (int k=0;k<l->s->impl_count;k++) {
                Item *impl=l->s->all_impls[k];
                for (int m=0;m<impl->method_count;m++) if (impl->methods[m]==it && impl->target_type) {
                    t=impl->target_type;
                    if (p->self_ref) {
                        size_t n=strlen(t)+8; char *ref=arena_alloc(l->a,n);
                        snprintf(ref,n,"&%s%s",p->self_mut?"mut ":"",t); t=ref;
                    }
                }
            }
            int id=local(l,p->name,t,p->span,p->is_mut,true);
            l->f->locals[id].in_place=p->lent;
            set_refs(l,id,p->type);
            if (!p->is_self && p->type && complete(p->type)) typed(l,id,p->type);
        }
        for (int j=0;j<it->requires_count;j++) emit(l,MIR_REQUIRE,-1,-1,-1,it->requires_clauses[j]);
        int result=lower_value(l,it->body,it->generic_count?NULL:it->ret_type); finish(l,result,it->body);
        for (int j=0;j<l->f->local_count;j++) owes(l,j);  /* `Vec::new()` learns what it holds from what goes into it */
    return result;
}
#include "views.h"
/* ---- tasks ----
 * The body of a task is a function of its own. Its parameters are what it uses of the function it is written in: that is
 * known here, and so are their types. `async move`, spawn and spawn_blocking take those values; join! and select! copy them. */
struct Task { struct Task *next; MirFunc f; Lower l; };
typedef struct { Lower *l; const char *bound[256]; int bound_count; Expr *used[31]; int used_count; } Uses;
static void uses(Uses *u,Expr *e);
static void binds(Uses *u,Pattern *p) {
    if (!p) return;
    if ((p->kind==PAT_IDENT || p->kind==PAT_AT) && u->bound_count<256) u->bound[u->bound_count++]=p->name;
    for (int i=0;i<p->sub_count;i++) binds(u,p->subpats[i]);
}
static void uses(Uses *u,Expr *e) {
    if (!e) return;
    if (e->kind==EXPR_IDENT && e->path_len<2) {
        char *n=e->path_len?e->path_segs[0]:e->str_val;
        if (!n || lookup(u->l,n)<0) return;
        for (int i=0;i<u->bound_count;i++) if (eq(u->bound[i],n)) return;
        for (int i=0;i<u->used_count;i++) if (eq(u->used[i]->str_val,n)) return;
        if (u->used_count==31) { diag_add(u->l->d,DIAG_ERROR,"CL3006",e->span,"a task uses at most 31 variables; put them into a struct",NULL); return; }
        Expr *c=arena_alloc(u->l->a,sizeof(*c)); *c=*e; c->str_val=n; c->path_len=0; c->awaited=false;
        u->used[u->used_count++]=c;
        return;
    }
    if (e->kind==EXPR_CLOSURE) { uses(u,e->rhs); return; }
    int before=u->bound_count;
    for (int i=0;i<e->stmt_count;i++) {
        Stmt *st=e->stmts[i]; if (!st) continue;
        uses(u,st->let_init); uses(u,st->expr);
        if (st->kind==STMT_LET) binds(u,st->let_pat);
    }
    uses(u,e->cond); uses(u,e->for_iter);
    if (e->kind==EXPR_FOR && e->for_var && u->bound_count<256) u->bound[u->bound_count++]=e->for_var;
    uses(u,e->lhs); uses(u,e->rhs==e->then_branch?NULL:e->rhs); uses(u,e->callee==e->lhs?NULL:e->callee);
    uses(u,e->then_branch); uses(u,e->else_branch==e->then_branch?NULL:e->else_branch);
    uses(u,e->tail_expr==e->then_branch || e->tail_expr==e->rhs?NULL:e->tail_expr);
    uses(u,e->invariant_expr);
    for (int i=0;i<e->arg_count;i++) uses(u,e->args[i]);
    for (int i=0;i<e->field_count;i++) uses(u,e->fields[i].value);
    for (int i=0;i<e->arm_count;i++) {
        int arm=u->bound_count;
        binds(u,e->arms[i].pat); uses(u,e->arms[i].guard); uses(u,e->arms[i].body);
        u->bound_count=arm;
    }
    u->bound_count=before;
}
/* Whether e may change what the `&mut` of this name refers to, or hand it on. `value`: e itself goes to somebody. */
static bool changes_through(Lower *l,Expr *e,const char *n,bool value) {
    if (!e) return false;
    if (e->kind==EXPR_IDENT || e->kind==EXPR_PATH) return value && e->path_len<2 && eq(name(e),n);
    Expr *on=e->kind==EXPR_ASSIGN?e->lhs:e->kind==EXPR_METHOD_CALL?e->callee?e->callee:e->lhs:e->kind==EXPR_UNARY && e->op==TOK_AMP && e->is_mut_ref?operand(e):NULL,*root=on;
    while (root && (root->kind==EXPR_FIELD || root->kind==EXPR_INDEX || root->kind==EXPR_UNARY)) root=root->kind==EXPR_UNARY?operand(root):root->lhs?root->lhs:root->callee;
    if (root && root->kind==EXPR_IDENT && eq(name(root),n)) {
        bool acts=e->kind!=EXPR_METHOD_CALL || clack_mutates_receiver(name(e));
        if (!acts) NAMED(i,l->s->fns,name(e)) { Item *f=l->s->all_fns[i]; acts|=f->is_method && f->param_count && f->params[0].is_self && (f->params[0].self_mut || !f->params[0].self_ref); }
        if (acts) return true;
    }
    if (e->kind==EXPR_CLOSURE) return changes_through(l,e->rhs,n,true);
    bool looks=e->kind==EXPR_FIELD || e->kind==EXPR_UNARY || e->kind==EXPR_BINARY || e->kind==EXPR_CAST;
    Expr *parts[]={e->lhs,e->rhs==e->then_branch?NULL:e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr==e->then_branch || e->tail_expr==e->rhs?NULL:e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(*parts);i++) if (changes_through(l,parts[i],n,!looks && parts[i]!=on && !(e->kind==EXPR_INDEX && parts[i]==e->lhs))) return true;
    for (int i=0;i<e->arg_count;i++) if (changes_through(l,e->args[i],n,e->kind!=EXPR_MACRO_CALL || eq(name(e),"vec"))) return true;
    for (int i=0;i<e->field_count;i++) if (changes_through(l,e->fields[i].value,n,true)) return true;
    for (int i=0;i<e->arm_count;i++) if (changes_through(l,e->arms[i].guard,n,true) || changes_through(l,e->arms[i].body,n,true)) return true;
    for (int i=0;i<e->stmt_count;i++) if (e->stmts[i] && (changes_through(l,e->stmts[i]->let_init,n,true) || changes_through(l,e->stmts[i]->expr,n,true))) return true;
    return false;
}
/* How an arm of join! or select! uses x: 0 looks at it where it is, 1 changes it there, 2 takes it, 3 has a copy (of a number, say). -1: it is no
 * arm, or the name is that of a copy a closure made that was written out there. */
static int arm_use(Lower *l,Expr *e,const char *n,int x) {
    if (!e->arm_group || e->task_moves || x<0) return -1;
    int how=-1; bool copied=true;
    for (ArmUse *u=e->arm_uses;u;u=u->next) if (eq(u->name,n)) { if (u->how>how) how=u->how; copied&=u->copied; }
    TypeExpr *t=full_type(l,x); bool ref=t && t->kind==TY_REF;
    if (how<0) return ref?t->is_mut:-1;  /* a closure works with what is there through a reference of its own */
    if (e->moves && !ref) return 2;
    return how==0 && copied?3:how==2 && ref?1:how;
}
static bool parts_meet(const char *a,const char *b) {
    size_t n=strlen(a),m=strlen(b); if (n>m) return parts_meet(b,a);
    return !strncmp(a,b,n) && (!n || n==m || b[n]=='.');
}
/* A number that `one` changes where it is, and the other reads: in Rust a block looks at it there. The other may have a copy of its own only
 * when that was made before: of an argument, or in `async move`, of an arm that stands first. */
static bool stale(const Expr *one,const ArmUse *a,const Expr *other,const ArmUse *b,bool other_first) {
    return a->how==1 && !one->moves && b->copied && !(other_first && (other->moves || !other->arm_block));
}
/* Arms run at the same time, so what one of them changes no other may use. */
static void arms_agree(Lower *l,Expr *e) {
    if (l->arms!=e->arm_group) { l->arms=e->arm_group; l->arm_count=l->held_count=0; }
    for (int i=0;i<l->arm_count;i++) for (ArmUse *a=l->arm[i]->arm_uses;a;a=a->next) for (ArmUse *b=e->arm_uses;b;b=b->next)
        if ((((a->how==1 || b->how==1) && !a->copied && !b->copied) || stale(l->arm[i],a,e,b,false) || stale(e,b,l->arm[i],a,true)) && eq(a->name,b->name) && parts_meet(a->path,b->path) && lookup(l,(char *)a->name)>=0) {
            if (!l->d->error_count) diag_add(l->d,DIAG_ERROR,"CL4004",e->span,"two arms of one join! or select! use the same variable, and one of them changes it",a->name);
            return;
        }
    if (l->arm_count<32) l->arm[l->arm_count++]=e;
}
/* What an arm has through a reference of the function around it, it has until all arms are over: an arm after it cannot change what that refers to. */
static void hold(Lower *l,Expr *e,int slot,const TypeExpr *of) {
    if (slot<0 || !e->arm_group || !of || of->kind!=TY_REF) return;
    l->arm_holds=expand(l->a,l->arm_holds,l->held_count,&l->held_cap,sizeof(*l->arm_holds));
    l->arm_holds[l->held_count++]=slot;
}
static int lower_task(Lower *l,Expr *e) {
    Item *it=e->task; bool first=!it->params;
    int made=temp(l,e); emit(l,MIR_NOP,made,-1,-1,e)->str_val="closure";
    if (first) {
        Uses u={.l=l};
        uses(&u,it->body);
        it->params=arena_alloc(l->a,(size_t)(u.used_count+1)*sizeof(*it->params));
        memset(it->params,0,(size_t)(u.used_count+1)*sizeof(*it->params));
        it->param_count=e->arg_count=u.used_count;
        e->args=arena_alloc(l->a,(size_t)(u.used_count+1)*sizeof(*e->args));
        for (int i=0;i<u.used_count;i++) e->args[i]=u.used[i];
    }
    if (e->arm_group) arms_agree(l,e);
    int before=e->arm_group?l->held_count:0;
    for (int i=0;i<e->arg_count && open_block(l);i++) {
        Expr *c=e->args[i];
        int x=lookup(l,c->str_val),how=arm_use(l,e,c->str_val,x);
        TypeExpr *whole=full_type(l,x),*t=behind_refs(whole);
        if (first) it->params[i]=(Param){.name=c->str_val,.span=c->span,.is_mut=l->f->locals[x].is_mut,.type=t?t:new_type(l,TY_INFER,NULL,NULL)};
        bool lent=how==0 || how==1,ref=whole && whole->kind==TY_REF;
        if (first) { Param *p=&it->params[i]; p->lent=lent && !ref?how+1:0; p->taken=how==2; if ((p->passed=lent && ref)) p->type=whole; }
        if (how<0 && !l->d->error_count && ((whole && whole->kind==TY_REF && whole->is_mut) || !strncmp((l->f->locals[x].type_name?l->f->locals[x].type_name:""),"&mut ",5)))
            if (changes_through(l,it->body,c->str_val,true))
            diag_add(l->d,DIAG_ERROR,"CL4004",c->span,"a task cannot change what is around it through a `&mut`","It works with a copy. Let it return the new value.");
        if (!l->d->error_count && linear(l->s,t) && (!e->task_moves || whole->kind==TY_REF))
            diag_add(l->d,DIAG_ERROR,"CL4002",c->span,"a linear value cannot be copied","The arms of join! and select! get copies, and so does a task of what is behind a `&`. Give it to a task: `task::spawn(async move { .. })`.");
        if (how==0 || how==1) {  /* the arms are over before anything after them runs: they work with what is there */
            Expr *ref=arena_alloc(l->a,sizeof(*ref)),*place=c; memset(ref,0,sizeof(*ref));
            if (whole && whole->kind==TY_REF) { place=arena_alloc(l->a,sizeof(*place)); memset(place,0,sizeof(*place)); place->kind=EXPR_UNARY; place->op=TOK_STAR; place->rhs=c; place->span=c->span; }
            ref->kind=EXPR_UNARY; ref->op=TOK_AMP; ref->is_mut_ref=how==1; ref->rhs=place; ref->span=c->span; ref->resolved_type=how?"&mut _":"&_";
            bool parts=false; for (ArmUse *u=e->arm_uses;u;u=u->next) if (eq(u->name,c->str_val)) { parts=u->path && *u->path; if (!parts) break; }
            if (!parts) hold(l,e,lower(l,ref),whole);
            else for (ArmUse *u=e->arm_uses;u;u=u->next) if (eq(u->name,c->str_val)) {  /* only the fields that it names: another arm may have a `&mut` to the next one */
                bool inside=false,earlier=true,change=false;  /* one reference for each place, to all of it that the arm names */
                for (ArmUse *o=e->arm_uses;o;o=o->next) {
                    if (o==u) { earlier=false; continue; }
                    if (!eq(o->name,u->name) || !parts_meet(o->path,u->path)) continue;
                    size_t n=strlen(o->path),m=strlen(u->path); inside|=n<m || (n==m && earlier); change|=o->how==1;
                }
                if (inside) continue;
                change|=u->how==1;
                Expr *one=arena_alloc(l->a,sizeof(*one)); *one=*ref; one->rhs=c; one->is_mut_ref=change; one->resolved_type=change?"&mut _":"&_";
                for (const char *at=u->path;*at;) {
                    size_t n=strcspn(at,"."); Expr *field=arena_alloc(l->a,sizeof(*field)); memset(field,0,sizeof(*field));
                    field->kind=EXPR_FIELD; field->lhs=one->rhs; field->method_name=field->str_val=arena_strndup(l->a,at,n); field->span=c->span; one->rhs=field; at+=n+(at[n]=='.');
                }
                hold(l,e,lower(l,one),whole);
            }
            continue;
        }
        bool moves=e->task_moves || how==2;
        int from=moves?lower_value(l,c,NULL):lower(l,c);
        if (from<0 || !open_block(l)) continue;
        int slot=temp(l,c);
        if (moves) { transfer(l,slot,from,c); used_up(l,slot,c); }  /* the task owes it from here on */
        else emit(l,MIR_NOP,slot,from,-1,c);
    }
    for (int i=0;i<before && open_block(l);i++) emit(l,MIR_NOP,-1,l->arm_holds[i],-1,e)->str_val="held";
    if (!first) return made;
    struct Task *t=arena_alloc(l->a,sizeof(*t)); memset(t,0,sizeof(*t));
    t->f=(MirFunc){.name=it->name,.ast_item=it};
    /* An arm of select! is stopped when another one wins, one of join! with the caller, and any other by `abort`. */
    t->l=(Lower){.a=l->a,.s=l->s,.f=&t->f,.d=l->d,.late=l->late,.stoppable=e->stop_scope || (e->task_moves?l->late->aborts:l->stoppable || l->stop)};
    int result=lower_function(&t->l,it);
    TypeExpr *ret=!it->body->tail_expr?new_type(l,TY_TUPLE,NULL,NULL):result>=0?full_type(&t->l,result):NULL;
    if (ret && !it->ret_type && complete(ret)) it->ret_type=ret;
    *l->late->last=t; l->late->last=&t->next; l->late->task_count++;
    return made;
}
/* The type a function of a channel gives, from its text in channels_c.h; `carried` is what the channel is for. */
static TypeExpr *sync_said(Lower *l,const char **s,TypeExpr *carried) {
    size_t n=0; const char *at=*s;
    if (*at=='(' && at[1]==')') { *s+=2; return new_type(l,TY_TUPLE,NULL,NULL); }
    while (isalnum((unsigned char)at[n])) n++;
    char *name=arena_strndup(l->a,at,n);
    *s+=n;
    if (eq(name,"T")) return carried;
    TypeExpr *t=*at=='('?new_type(l,TY_TUPLE,NULL,NULL):new_type(l,TY_NAMED,name,NULL);
    if (**s!='<' && **s!='(') return t;
    t->args=arena_alloc(l->a,2*sizeof(*t->args));
    while (**s!='>' && **s!=')') { ++*s; t->args[t->arg_count++]=sync_said(l,s,carried); }
    ++*s;
    return t;
}
static bool sync_call(Lower *l,Expr *e,int x) {
    Expr *f=e->callee?e->callee:e->lhs; const char *gives=NULL; TypeExpr *carried=NULL;
    if (e->kind==EXPR_METHOD_CALL) {
        TypeExpr *on=f?behind_refs(f->full?f->full:place_type(l,f)):NULL;
        if (!on || on->kind!=TY_NAMED || !clack_is_sync_type(on->name)) return false;
        if (eq(name(e),"clone")) { l->f->locals[x].full=NULL; typed(l,x,on); return true; }
        gives=clack_sync_returns(on->name,name(e)); carried=on->arg_count?on->args[0]:NULL;
    } else if (e->kind==EXPR_CALL && f && f->str_val && clack_library_fn(f->str_val)) {
        const char *full=clack_library_fn(f->str_val),*n=full;
        if (strncmp(full,"task::",6)) return false;
        for (const char *c=full+6;(c=strstr(c,"::"));c+=2) n=c+2;
        if (n!=full) gives=clack_sync_returns(arena_strndup(l->a,full+6,(size_t)(n-full-6)),n);
        else if (eq(full,"task::__await") && e->arg_count && (carried=behind_refs(e->args[0]->full)) && carried->kind==TY_NAMED && clack_is_sync_type(carried->name)) {
            gives=clack_sync_returns(carried->name,"__await"); carried=carried->arg_count?carried->args[0]:NULL;
        }
        if (f->targ_count==1) carried=f->targs[0];
        else if (eq(full,"task::watch::channel") && e->arg_count) carried=e->args[0]->full;
    }
    if (!gives) return false;
    if (hole(l->f->locals[x].full,LIBRARY)) l->f->locals[x].full=NULL;  /* this says more */
    typed(l,x,sync_said(l,&gives,carried?carried:new_type(l,TY_INFER,LIBRARY,NULL)));  /* no channel carries a reference */
    return true;
}
/* A better answer than that nothing is known of what the library gives. */
static void told(Lower *l,int x,TypeExpr *t) {
    if (t && hole(l->f->locals[x].full,LIBRARY)) l->f->locals[x].full=NULL;
    typed(l,x,t);
}
/* What two threads would change at once if a value of this type went to another one: a `Cell` or `RefCell` behind an `Arc` or a `&`, and not
 * behind a lock. NULL where there is none, or where the program says `unsafe impl Send` or `Sync`. */
typedef struct { Seen own,shared; } Raced;
static bool vouched(const SemaProgram *s,const char *name) {
    for (int i=0;i<s->impl_count;i++) {
        const Item *im=s->all_impls[i]; const char *n=im->trait_ref?im->trait_ref->name:NULL,*at=n?strrchr(n,':'):NULL; if (at) n=at+1;
        if (n && (eq(n,"Send") || eq(n,"Sync")) && (eq(im->target_type,name) || (im->target_ref && eq(im->target_ref->name,name)))) return true;
    }
    return false;
}
static const char *raced(const SemaProgram *s,const TypeExpr *t,bool shared,Raced *r) {
    const char *found=NULL;
    if (!t || t->kind==TY_FN || t->kind==TY_DYN) return NULL;
    if (t->kind==TY_REF) return raced(s,t->inner,shared || !t->is_mut,r);
    if (t->inner && (found=raced(s,t->inner,shared,r))) return found;
    for (int i=0;i<t->arg_count;i++) if ((found=raced(s,t->args[i],shared,r))) return found;
    if (t->kind!=TY_NAMED || !t->name) return NULL;
    Seen *seen=shared?&r->shared:&r->own;
    for (int i=0;i<seen->n;i++) if (eq(seen->names[i],t->name)) return NULL;
    if (seen->n==(int)(sizeof(seen->names)/sizeof(seen->names[0]))) return NULL;
    seen->names[seen->n++]=t->name;
    NAMED(i,s->types,t->name) {
        Item *it=type_at(s,i); if (!it) continue;
        const char *of=it->target_ref && it->target_ref->name?it->target_ref->name:it->name;
        bool cell=eq(of,"Cell__std") || eq(of,"RefCell__std");
        if (cell && shared) return *of=='C'?"Cell":"RefCell";
        if (vouched(s,it->name) || vouched(s,of)) return NULL;
        bool inner=eq(of,"Arc__std") || eq(of,"Weak__std") || eq(of,"RwLock__std") || eq(of,"OnceLock__std")?true:eq(of,"Mutex__std") || !strncmp(of,"TaskMutex",9)?false:shared;
        for (int j=0;j<it->field_count;j++) if ((found=raced(s,it->fields[j].type,inner,r))) return found;
        for (int j=0;j<it->variant_count;j++) {
            EnumVariant *v=&it->variants[j];
            for (int k=0;k<v->tuple_count;k++) if ((found=raced(s,v->tuple_types[k],inner,r))) return found;
            for (int k=0;k<v->struct_field_count;k++) if ((found=raced(s,v->struct_fields[k].type,inner,r))) return found;
        }
    }
    return NULL;
}
static void goes_to_thread(Lower *l,Expr *task) {
    if (l->f->ast_item->generic_count) return;
    for (int i=0;i<task->arg_count && !l->d->error_count;i++) {
        Raced r={0}; int x=lookup(l,task->args[i]->str_val); if (x<0) continue;
        TypeExpr *t=full_type(l,x); const char *what=raced(l->s,t,false,&r); if (!what) continue;
        Span at=task->args[i]->span;
        if (t->kind==TY_NAMED && t->name) NAMED(k,l->s->types,t->name) { Item *it=type_at(l->s,k); if (it && it->captures) at=it->span; }  /* the closure that thread::spawn was given */
        char *say=arena_alloc(l->a,96); snprintf(say,96,"a `%s` cannot be used by several threads at once",what);
        diag_add(l->d,DIAG_ERROR,"CL3003",at,say,"Use a `Mutex`, an `RwLock` or an atomic.");
    }
}
/* What std::task gives back depends on the task. */
static void task_type(Lower *l,Expr *e,int x) {
    Expr *f=e->callee;
    if (sync_call(l,e,x)) return;
    if (e->kind!=EXPR_CALL || !f || !f->str_val || !strstr(f->str_val,"task::") || !e->arg_count) return;
    const char *n=strstr(f->str_val,"task::")+6;
    Expr *a=e->args[0];
    if (eq(n,"spawn") || eq(n,"spawn_blocking")) {
        if (a->kind==EXPR_CLOSURE && a->task) goes_to_thread(l,a);
        if (a->kind!=EXPR_CLOSURE || !a->task || !a->task->ret_type) return;
        TypeExpr *h=new_type(l,TY_NAMED,"JoinHandle",NULL);
        h->args=arena_alloc(l->a,sizeof(*h->args)); h->args[0]=a->task->ret_type; h->arg_count=1;
        told(l,x,h);
        return;
    }
    TypeExpr *t=a->full;
    if (!t || !t->name || !eq(t->name,"JoinHandle") || t->arg_count!=1) { if (eq(n,"__await")) told(l,x,t); return; }
    if (eq(n,"__output") || eq(n,"__part")) told(l,x,t->args[0]);
    else if (eq(n,"join") || eq(n,"__await")) {
        TypeExpr *r=new_type(l,TY_NAMED,"Result",NULL);
        r->args=arena_alloc(l->a,2*sizeof(*r->args)); r->args[0]=t->args[0]; r->args[1]=new_type(l,TY_NAMED,"String",NULL); r->arg_count=2;
        told(l,x,r);
    }
}
bool clack_build_and_check_mir(Arena *arena,const SemaProgram *sema,MirProgram *out,DiagList *diags) {
    *out=(MirProgram){0};
    out->funcs=arena_alloc(arena,(sema->fn_count+1)*sizeof(MirFunc));
    Program all={.fns=arena_alloc(arena,(size_t)(sema->fn_count+1)*sizeof(Checked)),.d=diags};
    all.of=arena_alloc(arena,(size_t)(sema->fn_count+1)*sizeof(int)); memset(all.of,0,(size_t)(sema->fn_count+1)*sizeof(int));
    index_methods(sema); Late late={0}; late.last=&late.tasks; int aside=0;
    find_stops(arena,sema,&late); clack_slice_stops(sema,late.stops,&late.aborts,true);
    for (int i=0;i<sema->fn_count;i++) {
        Item *it=sema->all_fns[i]; if (!it->body) continue;
        MirFunc *f=&out->funcs[out->func_count++];
        *f=(MirFunc){.name=it->name,.ast_item=it,.is_total=it->is_total,.is_pure=it->is_pure,.is_never_panics=it->is_never_panics};
        Lower l={.a=arena,.s=sema,.f=f,.d=diags,.late=&late,.stoppable=late.stops && late.stops[i]};
        lower_function(&l,it); go_on(diags,&aside);
        size_t pairs=sizeof(bool)*((size_t)it->param_count*(size_t)it->param_count+1);
        unsigned char *keeps=arena_alloc(arena,pairs); memset(keeps,0,pairs);
        unsigned char *gives=arena_alloc(arena,(size_t)it->param_count+1); memset(gives,0,(size_t)it->param_count+1);
        clack_slice_facts(it,keeps,gives,false);
        all.fns[all.count++]=(Checked){.l=l,.keeps=keeps,.gives=gives}; all.of[i]=all.count;
    }
    {
        Lower *fns=arena_alloc(arena,(size_t)(all.count+1)*sizeof(*fns)); for (int i=0;i<all.count;i++) fns[i]=all.fns[i].l;
        if (!diags->error_count) find_views(fns,all.count);
        for (int i=0;i<all.count && !diags->error_count;i++) if (!all.fns[i].l.f->ast_item->generic_count) { parts_of(&all.fns[i].l); refers_of(&all.fns[i].l); }
        for (struct Task *t=late.tasks;t && !diags->error_count;t=t->next) { parts_of(&t->l); refers_of(&t->l); }
    }
    if (late.task_count) {  /* they are checked like any other function, after those they are written in */
        int fns=out->func_count,total=fns+late.task_count;
        Checked *checked=arena_alloc(arena,(size_t)total*sizeof(Checked)); memcpy(checked,all.fns,(size_t)all.count*sizeof(Checked)); all.fns=checked;
        MirFunc *funcs=arena_alloc(arena,(size_t)total*sizeof(MirFunc));
        for (struct Task *t=late.tasks;t;t=t->next) {
            size_t pairs=sizeof(bool)*((size_t)t->f.ast_item->param_count*(size_t)t->f.ast_item->param_count+1);
            unsigned char *keeps=arena_alloc(arena,pairs); memset(keeps,0,pairs);
            all.fns[all.count++]=(Checked){.l=t->l,.keeps=keeps};
        }
        do {
            all.again=false;
            for (int i=0;i<all.count;i++) { all.fns[i].state=UNCHECKED; all.fns[i].asked=false; }
            for (int i=0;i<all.count && !diags->error_count;i++) if (all.fns[i].state==UNCHECKED) { ownership(&all,&all.fns[i]); go_on(diags,&aside); }
        } while (all.again && !diags->error_count);
        memcpy(funcs,out->funcs,(size_t)fns*sizeof(MirFunc));
        for (struct Task *t=late.tasks;t;t=t->next) funcs[out->func_count++]=t->f;
        out->funcs=funcs;
    } else do {
        all.again=false;
        for (int i=0;i<all.count;i++) { all.fns[i].state=UNCHECKED; all.fns[i].asked=false; }
        for (int i=0;i<all.count && !diags->error_count;i++) if (all.fns[i].state==UNCHECKED) { ownership(&all,&all.fns[i]); go_on(diags,&aside); }
    } while (all.again && !diags->error_count);
    for (int i=0;i<all.count && !diags->error_count;i++) if (all.fns[i].gives) clack_slice_facts(all.fns[i].l.f->ast_item,all.fns[i].keeps,all.fns[i].gives,true);
    too_late(diags,&late); diags->error_count+=aside;
    return !diags->error_count;
}
