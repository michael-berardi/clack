/* Stage-0 name resolution, type and trust boundary checks. */
#include <ctype.h>
#include "clack.h"
#include "slice.h"
#include "package.h"
#include "serde_library.h"
#include "generic_library.h"

static bool eq(const char *a, const char *b) { return a && b && !strcmp(a,b); }
static const char *last(const char *s) {
    const char *p = s ? strrchr(s, ':') : NULL;
    return p ? p+1 : s;
}
static char *ename(Expr *e) {
    if (!e) return NULL;
    if (e->method_name) return e->method_name;
    if (e->path_len) return e->path_segs[e->path_len-1];
    return e->str_val;
}
static Expr *operand(Expr *e) { return e->rhs ? e->rhs : e->lhs; }
static bool attr(Item *it, const char *name) {
    for (int i=0;i<it->attr_count;i++) if (eq(it->attrs[i].name,name)) return true;
    return false;
}
typedef struct Binding {
    char *name, *type;
    struct Binding *next;
    Span at;     /* where it is written */
    bool mut;
    bool late;    /* `let x;`: it may get its value once, `mut` or not */
    bool shared;  /* part of what a shared reference refers to */
    bool refers;  /* a name a pattern or a loop gives through a `&`: a `&` in Rust */
    bool lent_mut;  /* the same through a `&mut` */
    TypeExpr *full; /* its type as it is written, where it is */
    TypeExpr *found;  /* or as generic.c found that of what it is made of */
    Stmt *open;   /* the `let` that made it from a bare number, such as `let mut i = 0;` */
    Expr *closure; /* it holds this one, and every call of it is written out */
    int chain;    /* it holds what an iterator chain gave; 2: what is still to come, the next one last */
} Binding;
/* A name of Rust's standard library: see stdlib_sema.h. `as`: what it is called in the program. */
typedef struct StdName { const char *mod,*name; char *as; char kind; bool open; } StdName;
typedef struct Call {
    int from, to;
    Span span;
    struct Call *next;
} Call;
typedef struct Looping { Expr *of; struct Looping *up; char *value; bool broken; Expr *bare; } Looping;  /* bare: a `break` without a value */
typedef struct {
    Arena *a;
    SemaProgram *p;
    SourceSet *ss;
    DiagList *d;
    Item *fn;
    Binding *env;
    int contract; /* 1: precondition, 2: postcondition */
    int current,depth,unsafe_depth; struct Looping *loop; bool through_ref,through_mut;
    bool too_deep,again;  /* again: the type of an open number was found out, so this function is checked once more */
    unsigned *effects;
    Call *calls;
    char *self;
    Expr *here;   /* the body of a closure that is written out in this function: `return` and `?` leave that */
    int inlined;  /* how many bodies of other functions are around this */
    ModuleAst *ready;  /* what closures.c has in Clack */
    int serial;   /* for the names closures.c makes */
    const char *base_dir;
    Item *aliases;
    char *mod_name; /* module being collected; NULL for the root */
    bool settled;  /* every item has its name: what is looked up can be kept */
    struct Index *indexes;
    struct Lookup *lookups[4];  /* types, C functions and the cases of enums by name; see find_fast */
    bool named;  /* .. which may be kept: no item gets another name now */
    struct Methods *methods;
    struct Uses *uses;
    struct Led *led;  /* what std_whole has found, by file and name */
    struct Known **known; uint64_t *known_hash; int known_cap,known_count;  /* what `resolve` has found */
    char **mods; int mod_count,mod_cap; /* the path of every module */
    const PackageSet *packages; int package; /* the one being collected */
    bool *forbids; /* which packages do without `unsafe` */
    StdName *std; int std_count; int *std_tok_at,*std_tok_next; unsigned std_tok_mask; bool std_used,*std_file; int std_files; /* `std_file`: which files speak of Rust's library */
    int library_file; /* the library's own source, or -1 */
    bool serde; /* the program names serde_json */
    int traits_file;
    struct Lookup *called; /* the same by source_name, once their names are settled */
    Item **types; int type_count; /* structs, enums and aliases, once packages give some the same name */
    Item **declared; int declared_count;  /* C functions that are declared twice, two by two */
} Sema;
/* The types of serde_json by the name that a reader knows. */
static const char *as_known(Sema *s,const char *text) {
    static const char mark[]="__serde_json";
    if (!text || !strstr(text,mark)) return text;
    char *out=arena_strdup(s->a,text);
    for (char *at;(at=strstr(out,mark));) memmove(at,at+sizeof(mark)-1,strlen(at+sizeof(mark)-1)+1);
    return out;
}
static void error(Sema *s, const char *code, Span sp, const char *msg, const char *note) {
    msg=as_known(s,msg); note=as_known(s,note);
    diag_add(s->d,DIAG_ERROR,code,sp,msg,note);
}
static bool enter(Sema *s,Span sp) {
    if (s->too_deep) return false;
    if (s->depth>=512) {
        error(s,"CL3099",sp,"semantic analysis nesting limit exceeded",NULL);
        s->too_deep=true;
        return false;
    }
    s->depth++;
    return true;
}
static void *grow(Sema *s, void *old, int n, size_t sz) {
    if (n && (n & (n-1))) return old;
    void *r=arena_alloc(s->a, sz*(n ? 2*(size_t)n : 1));
    if (n) memcpy(r,old,sz*n);
    return r;
}
#define ADD(v,n,x) do { (v)=grow(s,(v),(n),sizeof(*(v))); (v)[(n)++]=(x); } while (0)
static NameIndex by_name(Arena *a,const char **names,int n);
static int name_slot(const NameIndex *x,const char *n);
static Item *find(Item **items,int n,const char *name) {
    name=last(name); if (!name) return NULL;
    for (int i=0;i<n;i++) { const char *has=items[i]->name; if (has && *has==*name && !strcmp(has,name)) return items[i]; }
    return NULL;
}
/* The same for the types and the C functions of a program whose items all have their names: by hash. */
enum { STRUCTS, ENUMS, EXTERNS, CASES, LOOKUPS };
typedef struct Lookup { Item **items; int n; NameIndex by,place; const char **names; Item **of; } Lookup;  /* place: with the module before the name */
static Item *find_fast(Sema *s,int kind,Item **items,int n,const char *name);
#define KIND_struct STRUCTS
#define KIND_enum ENUMS
#define KIND_extern_fn EXTERNS
#define FIND(k,n) find_fast(s,KIND_##k,s->p->all_##k##s,s->p->k##_count,n)
static void collect(Sema *, ModuleAst *, Item **, int, const char *, int);
static bool same_signature(Sema *,Item *,Item *);
static char *type(Sema *,TypeExpr *);
/* What is in a file that is included stands in the one that includes it: where `at` is in `file`, if it is there at all. */
static bool stands_at(const Included *all,Span in,Span at) {
    for (int steps=0;at.file_id!=in.file_id && steps<16;steps++) {
        const Included *of=all; while (of && of->file_id!=at.file_id) of=of->next;
        if (!of) return false;
        at=of->site;
    }
    return at.file_id==in.file_id && at.start>=in.start && at.start<in.end;
}
static int home(Sema *s,int file) { while (file>=0 && file<s->ss->count && s->ss->files[file].included) file=s->ss->files[file].within.file_id; return file; }
static bool lies_in(Sema *s,Span in,Span at) {
    while (at.file_id!=in.file_id && at.file_id>=0 && at.file_id<s->ss->count && s->ss->files[at.file_id].included) { SourceFile *of=&s->ss->files[at.file_id]; at.file_id=of->within.file_id; at.start=of->within.start; }
    return at.file_id==in.file_id && at.start>=in.start && at.start<in.end;
}
static bool same_module(const char *a,const char *b) { return a==b || eq(a,b); }
/* `a` and `b` joined as a module path; either may be empty, and the root is NULL. */
static char *join_path(Sema *s,const char *a,const char *b) {
    bool left=a && *a,right=b && *b;
    if (!left && !right) return NULL;
    size_t size=(left?strlen(a):0)+(right?strlen(b):0)+3;
    char *r=arena_alloc(s->a,size);
    snprintf(r,size,"%s%s%s",left?a:"",left && right?"::":"",right?b:"");
    return r;
}
/* The package a module is in: the first part of its path says so. */
static int package_of(Sema *s,const char *module) {
    if (!s->packages || !module) return 0;
    size_t first=strcspn(module,":");
    for (int i=1;i<s->packages->n;i++) if (strlen(s->packages->v[i].mount)==first && !strncmp(s->packages->v[i].mount,module,first)) return i;
    return 0;
}
/* The root module of the package that a module is in. */
static const char *root_of(Sema *s,const char *module) { int i=package_of(s,module); return i?s->packages->v[i].mount:NULL; }
static bool collect_file(Sema *s,int id,const char *name,Span at,const char *dir,int depth,Item *into) {
    for (int i=0;i<s->p->module_count;i++) if (s->p->modules[i]->file_id==id) {
        error(s,"CL3001",at,"repeated or cyclic module",name);
        return false;
    }
    SourceFile *sf=&s->ss->files[id];
    TokenList ts={0};
    if (!clack_lex_file(s->a,s->ss,id,sf->is_rust_dialect,&ts,s->d)) { clack_token_list_free(&ts); return false; }
    sf=&s->ss->files[id];  /* what it includes was put beside it */
    bool within=clack_cfg.in_package;
    int package=clack_cfg.package;
    clack_cfg.in_package=s->package!=0; clack_cfg.package=s->package;
    clack_cfg.file=sf->path;
    ModuleAst *m=clack_parse(s->a,&ts,id,name,s->d);
    clack_cfg.in_package=within; clack_cfg.package=package;
    clack_token_list_free(&ts);
    if (!m) return false;
    m->rust_dialect |= sf->is_rust_dialect;
    if (into) clack_slice_module(s->ss,at,id);
    if (into) { into->mod_items=m->items; into->mod_item_count=m->item_count; }
    char *outer=s->mod_name; s->mod_name=join_path(s,outer,name);
    collect(s,m,m->items,m->item_count,dir,depth+1);
    s->mod_name=outer;
    return true;
}
static void load_mod(Sema *s,Item *it,const char *dir,int depth) {
    if (s->mod_count==s->mod_cap) {
        char **grown=arena_alloc(s->a,sizeof(char *)*(size_t)(s->mod_cap=s->mod_cap?2*s->mod_cap:16));
        if (s->mod_count) memcpy(grown,s->mods,sizeof(char *)*(size_t)s->mod_count);
        s->mods=grown;
    }
    s->mods[s->mod_count++]=join_path(s,s->mod_name,it->name);
    static const char *suffix[]={".clack",".cl",".rt",".rs","/mod.clack","/mod.cl","/mod.rs"};
    const char *stands=NULL;  /* `#[path = ".."]`: from the folder of the file that says it */
    for (int i=0;i<it->attr_count;i++) if (eq(it->attrs[i].name,"path")) stands=it->attrs[i].arg;
    char base[4096],path[4096];
    clack_path_join_buf(dir,it->name,base,sizeof(base));
    if (!it->mod_is_external) {
        char *outer=s->mod_name; s->mod_name=join_path(s,outer,it->name);
        collect(s,NULL,it->mod_items,it->mod_item_count,base,depth+1);
        s->mod_name=outer;
        return;
    }
    int id=-1;
    if (stands) {
        char here[4096];
        clack_dirname(s->ss->files[it->span.file_id].path,here,sizeof(here));
        clack_path_join_buf(here,stands,path,sizeof(path));
        for (int j=0;j<s->ss->count;j++) if (eq(s->ss->files[j].path,path)) id=j;
        if (id<0 && !(s->package && s->packages->v[s->package].bundle)) id=sourceset_load(s->ss,path);
        clack_dirname(path,base,sizeof(base));
    }
    for (int pass=0;pass<2 && id<0 && !stands;pass++) {
        if (pass && eq(dir,s->base_dir)) break;
        if (pass) clack_path_join_buf(s->base_dir,it->name,base,sizeof(base));
        for (int i=0;i<7;i++) {
            if (snprintf(path,sizeof(path),"%s%s",base,suffix[i]) >= (int)sizeof(path)) continue;
            for (int j=0;j<s->ss->count;j++) if (eq(s->ss->files[j].path,path)) id=j;
            bool bundled=s->package && s->packages->v[s->package].bundle;  /* its files are all in the set already */
            if (id<0 && !bundled && !clack_file_exists(path)) { sourceset_missing(s->ss,path); continue; }
            if (id<0 && bundled) continue;
            if (id<0) id=sourceset_load(s->ss,path);
            break;
        }
    }
    if (id<0 || id>=s->ss->count) {
        error(s,"CL3001",it->span,"cannot load module",it->name);
        return;
    }
    collect_file(s,id,it->name,it->span,base,depth,it);
}
static void duplicate(Sema *s,Span sp,const char *name) {
    error(s,"CL3002",sp,"duplicate definition",name);
}
static void function(Sema *s, ModuleAst *m, Item *f, bool external, bool axiom) {
    SemaProgram *p=s->p;
    f->source_name=f->name;
    f->module=s->mod_name;
    f->package=s->package;
    f->c_name=f->name;
    f->is_extern_c |= external;
    for (int i=0;external && i<f->attr_count;i++) if (eq(f->attrs[i].name,"link_name") && f->attrs[i].arg) {
        const char *from=f->attrs[i].arg; if (*from=='"') from++;
        size_t n=strspn(from,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_$");
        if (!n || from[n+(from[n]=='"')]) error(s,"CL5003",f->attrs[i].span,"`link_name` takes the name of a C symbol",NULL);
        f->link_name=arena_strndup(s->a,from,n);
    }
    f->is_axiom |= axiom || attr(f,"axiom");
    f->is_total |= attr(f,"total") || (m && m->default_total);
    f->is_never_panics |= attr(f,"never_panics") || (m && m->default_never_panics);
    f->is_pure |= attr(f,"pure");
    f->is_unconfined |= attr(f,"unconfined");
    if (external || (f->is_extern_c && !f->body)) {
        if (!f->is_axiom) error(s,"CL5003",f->span,"extern \"C\" declaration requires explicit #[axiom]",
                                "Review the FFI contract before trusting it.");
        Item *other=FIND(extern_fn,f->name);
        if (other && other->package!=f->package && f->package && !same_signature(s,other,f)) {  /* packages may each declare it, also in a way of their own */
            const char *mount=s->packages->v[f->package].mount; size_t size=strlen(f->name)+strlen(mount)+3;
            if (!f->link_name) f->link_name=f->name;
            f->name=arena_alloc(s->a,size); snprintf(f->name,size,"%s__%s",f->source_name,mount); f->c_name=f->name;
        } else if (other && other->package==f->package) {  /* what the names of its types stand for is known later: see declared_alike() */
            Item **more=arena_alloc(s->a,sizeof(Item *)*(size_t)(s->declared_count+2)); if (s->declared_count) memcpy(more,s->declared,sizeof(Item *)*(size_t)s->declared_count);
            more[s->declared_count++]=other; more[s->declared_count++]=f; s->declared=more; return;
        }
        else if (other && !same_signature(s,other,f)) duplicate(s,f->span,f->name);
        ADD(p->all_extern_fns,p->extern_fn_count,f);
    } else ADD(p->all_fns,p->fn_count,f);
}
/* Two modules may each have a type of one name; types_of_packages() gives them names of their own. */
static bool twins(const Item *a,const Item *b) { return a!=b && a->package==b->package && eq(a->source_name,b->source_name) && !same_module(a->module,b->module); }
/* Every name a `use` brings in becomes one entry: `use a::{b, c::d as e};` is `a::b` and `a::c::d`, the latter named e. */
static void add_use(Sema *s,Item *use,const char *before,const char *tree,size_t len) {
    SemaProgram *p=s->p;
    const char *open=memchr(tree,'{',len);
    if (open) {
        size_t lead=strlen(before)+(size_t)(open-tree)+1;
        char *prefix=arena_alloc(s->a,lead);
        snprintf(prefix,lead,"%s%.*s",before,(int)(open-tree),tree);
        int depth=0;
        for (const char *c=open+1,*from=c;c<tree+len;c++) {
            if (*c=='{') depth++;
            if (depth ? *c=='}' : *c==',' || *c=='}') {
                if (depth) { depth--; continue; }
                if (c>from) add_use(s,use,prefix,from,(size_t)(c-from));
                if (*c=='}') break;
                from=c+1;
            }
        }
        return;
    }
    size_t size=strlen(before)+len+1;
    char *whole=arena_alloc(s->a,size);
    snprintf(whole,size,"%s%.*s",before,(int)len,tree);
    Item *it=arena_alloc(s->a,sizeof(*it)); *it=*use;
    char *alias=strstr(whole," as ");
    if (alias) { *alias=0; alias+=4; }
    size_t n=strlen(whole);
    if (n>6 && !strcmp(whole+n-6,"::self")) whole[n-6]=0;  /* `use a::{self, b};` names the module a too */
    const char *colon=strrchr(whole,':');
    it->use_path=whole; it->name=alias?alias:colon?(char *)colon+1:whole;
    ADD(p->all_uses,p->use_count,it);
}
/* A module has its name among the types, so a function or a constant beside it may have the same: `mod up; fn up() { up::go() }`. */
static bool is_value(const Item *it) { return it->kind==ITEM_FN || it->kind==ITEM_CONST || it->kind==ITEM_STATIC; }
static void collect(Sema *s, ModuleAst *m, Item **items, int count, const char *dir,int depth) {
    SemaProgram *p=s->p;
    if (depth>128) { error(s,"CL3001",(Span){0},"module nesting limit exceeded",NULL); return; }
    if (m) {
        ADD(p->modules,p->module_count,m);
        m->path=s->mod_name;
        p->has_rust_dialect |= m->rust_dialect;
        s->forbids[s->package] |= m->forbid_unsafe;
    }
    for (int i=0;i<count;i++) {
        Item *it=items[i];
        if (!it) continue;
        it->module=s->mod_name; it->source_name=it->name; it->package=s->package;
        if (it->kind!=ITEM_IMPL && it->kind!=ITEM_USE && it->kind!=ITEM_EXTERN_BLOCK) {
            for (int j=0;j<i;j++) {
                Item *prev=items[j];
                if (prev && prev->kind!=ITEM_IMPL && prev->kind!=ITEM_USE && eq(prev->name,it->name) && !(prev->kind==ITEM_MOD && is_value(it)) && !(it->kind==ITEM_MOD && is_value(prev)))
                    duplicate(s,it->span,it->name);
            }
        }
        switch (it->kind) {
        case ITEM_MOD: load_mod(s,it,dir,depth); break;
        case ITEM_FN: function(s,m,it,false,false); break;
        case ITEM_STRUCT:
            for (int j=0;j<it->field_count;j++) for (int k=0;k<j;k++)
                if (eq(it->fields[j].name,it->fields[k].name)) duplicate(s,it->fields[j].span,it->fields[j].name);
            it->is_linear |= attr(it,"linear");
            ADD(p->all_structs,p->struct_count,it); break;
        case ITEM_ENUM:
            for (int j=0;j<it->variant_count;j++) for (int k=0;k<j;k++)
                if (eq(it->variants[j].name,it->variants[k].name)) duplicate(s,it->variants[j].span,it->variants[j].name);
            it->is_linear |= attr(it,"linear");
            ADD(p->all_enums,p->enum_count,it); break;
        case ITEM_TYPE_ALIAS: if (it->value_type) { it->next_alias=s->aliases; s->aliases=it; } break;
        case ITEM_CONST: case ITEM_STATIC: ADD(p->all_consts,p->const_count,it); break;
        case ITEM_USE: if (it->use_path) add_use(s,it,"",it->use_path,strlen(it->use_path)); break;
        case ITEM_IMPL:
            ADD(p->all_impls,p->impl_count,it);
            for (int j=0;j<it->method_count;j++) {
                if (find(it->methods,j,it->methods[j]->name)) duplicate(s,it->methods[j]->span,it->methods[j]->name);
                if (it->methods[j]->kind!=ITEM_FN) { Item *c=it->methods[j]; c->source_name=c->name; c->module=s->mod_name; c->package=s->package; c->is_pub|=it->trait_ref!=NULL; continue; }  /* a type or a constant of the impl: see generic.c */
                function(s,m,it->methods[j],false,false);
                it->methods[j]->is_method=true; it->methods[j]->is_pub|=it->trait_ref!=NULL;
            }
            break;
        case ITEM_EXTERN_BLOCK:
            for (int j=0;j<it->extern_fn_count;j++) if (it->extern_fns[j]->kind==ITEM_STATIC) {  /* a variable of C */
                Item *c=it->extern_fns[j]; c->source_name=c->c_name=c->name; c->module=s->mod_name; c->package=s->package; c->is_extern_c=true;
                if (!it->is_axiom && !attr(it,"axiom") && !attr(c,"axiom")) error(s,"CL5003",c->span,"extern \"C\" declaration requires explicit #[axiom]","Review the FFI contract before trusting it.");
                ADD(p->all_consts,p->const_count,c);
            } else function(s,m,it->extern_fns[j],true,it->is_axiom || attr(it,"axiom"));
            break;
        case ITEM_TRAIT:
            ADD(p->all_traits,p->trait_count,it);
            for (int j=0;j<it->method_count;j++) { it->methods[j]->module=s->mod_name; it->methods[j]->package=s->package; it->methods[j]->is_pub=true; }  /* what a default does is looked up here; who can name the trait can call it */
            break;
        default: break;
        }
    }
}
static char *wrap(Sema *s,const char *prefix,const char *type,const char *suffix) {
    size_t len=strlen(prefix)+strlen(type)+strlen(suffix)+1;
    char *r=arena_alloc(s->a,len);
    snprintf(r,len,"%s%s%s",prefix,type,suffix);
    return r;
}
static bool same_signature(Sema *s,Item *a,Item *b) {
    if (a->param_count!=b->param_count || a->is_variadic!=b->is_variadic || !eq(type(s,a->ret_type),type(s,b->ret_type))) return false;
    for (int i=0;i<a->param_count;i++) if (!eq(type(s,a->params[i].type),type(s,b->params[i].type))) return false;
    return true;
}
static char *type_inner(Sema *,TypeExpr *);
/* The type of an address. It reads like any `usize`; only `*` of it is refused, and knows it by this very text. */
static char ADDRESS[]="usize";
void clack_no_star(DiagList *d,Expr *e) { diag_add(d,DIAG_ERROR,"CL3003",e->span,"only C can read or write what a raw pointer points to","Declare the C function with a `&mut T` to get the value itself, or have C copy it."); }
static char *type(Sema *s,TypeExpr *t) {
    if (!t) return "()";
    if (t && t->raw) return ADDRESS;
    if (!enter(s,t->span)) return "_";
    char *r=type_inner(s,t);
    s->depth--;
    return r;
}
static char *type_inner(Sema *s,TypeExpr *t) {
    if (!t) return "()";
    switch (t->kind) {
    case TY_NAMED: return eq(t->name,"Self") && s->self ? s->self : t->name;
    case TY_REF: return wrap(s,t->is_mut?"&mut ":"&",type(s,t->inner),"");
    case TY_ARRAY: {
        if (t->array_len<0) error(s,"CL3003",t->span,"the length of an array is made of numbers and constants here",t->name);
        TypeExpr *n=t->arg_count?t->args[0]:NULL; while (n && n->kind==TY_INFER) n=n->inner;  /* generic.c has the length there */
        char end[40]; snprintf(end,sizeof(end),";%lld]",n && n->kind==TY_NAMED && isdigit((unsigned char)*n->name)?atoll(n->name):(long long)t->array_len);
        return wrap(s,"[",type(s,t->inner),end);
    }
    case TY_SLICE: return wrap(s,"[",type(s,t->inner),"]");
    case TY_TUPLE: return t->arg_count?"tuple":"()";
    case TY_FN: return "fn";
    default: return "_";
    }
}
static char *deref(char *t) { return t && *t=='&' ? t+(!strncmp(t,"&mut ",5)?5:1) : t; }
static bool integer(const char *t) {
    return t && (*t=='u'||*t=='i') && (eq(t+1,"8")||eq(t+1,"16")||eq(t+1,"32")||eq(t+1,"64")||eq(t+1,"128")||eq(t+1,"size"));
}
static int int_width(const char *t) {
    if (!integer(t)) return 0;
    if (eq(t+1,"size")) return 64;
    return (int)strtol(t+1, NULL, 10);
}
static bool unknown(const char *t) { return !t || eq(t,"_") || eq(t,"!") || (*t>='A' && *t<='Z' && !t[1]); }
/* Float literals without a type of their own, and sums of them, are of the type that is wanted; `as`: it is told to them. */
static bool float_literals(Expr *e,char *as) {
    if (!e) return false;
    if (e->kind==EXPR_FLOAT) { if (e->num_suffix && !eq(e->num_suffix,"f32")) return false; }
    else if (e->kind==EXPR_UNARY && e->op==TOK_MINUS) { if (!float_literals(operand(e),as)) return false; }
    else if (e->kind!=EXPR_BINARY || (e->op!=TOK_PLUS && e->op!=TOK_MINUS && e->op!=TOK_STAR && e->op!=TOK_SLASH && e->op!=TOK_PERCENT) ||
             !float_literals(e->lhs,NULL) || !float_literals(e->rhs,NULL)) return false;
    else if (as) { float_literals(e->lhs,as); float_literals(e->rhs,as); }
    if (as) e->resolved_type=as;
    return true;
}
static bool a_list(char *t) { while (t && *t=='&') t=deref(t); return t && (*t=='[' || eq(t,"Vec")); }
static bool calculates(TokenKind op) {
    return op==TOK_PLUS || op==TOK_MINUS || op==TOK_STAR || op==TOK_SLASH || op==TOK_PERCENT || op==TOK_AMP || op==TOK_PIPE || op==TOK_CARET || op==TOK_SHL || op==TOK_SHR ||
        op==TOK_PLUSEQ || op==TOK_MINUSEQ || op==TOK_STAREQ || op==TOK_SLASHEQ || op==TOK_PERCENTEQ || op==TOK_AMPEQ || op==TOK_PIPEEQ || op==TOK_CARETEQ || op==TOK_SHLEQ || op==TOK_SHREQ;
}
/* `x * 2` where x is a `&i64`: Rust calculates with what it refers to. */
static char *number_behind(Sema *s,Expr **e,char *t) {
    if (!*e || !t || *t!='&' || !strncmp(t,"&mut ",5)) return t;
    char *in=deref(t);
    if (!integer(in) && !eq(in,"f64") && !eq(in,"f32") && !eq(in,"bool")) return t;
    Expr *star=arena_alloc(s->a,sizeof(*star)); *star=(Expr){.kind=EXPR_UNARY,.op=TOK_STAR,.span=(*e)->span,.rhs=*e,.resolved_type=in};
    *e=star; return in;
}
/* The same for whole numbers: `7 & 3` in `x ^ 7 & 3`. */
static bool int_literals(Expr *e,char *as) {
    if (!e) return false;
    if (e->kind==EXPR_INT) { if (e->num_suffix) return false; }
    else if (e->kind!=EXPR_BINARY || e->op==TOK_ANDAND || e->op==TOK_OROR || (e->op>=TOK_EQEQ && e->op<=TOK_GE) || !int_literals(e->lhs,as) || !int_literals(e->rhs,as)) return false;
    if (as) e->resolved_type=as;
    return true;
}
/* Whether every value e gives is a name that is a reference in Rust, or does not come back. */
static bool refers(const Expr *e) {
    if (!e) return false;
    if (e->kind==EXPR_IDENT) return e->window;
    if (e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) return refers(e->tail_expr);
    if (e->kind==EXPR_IF) return e->else_branch && (refers(e->then_branch) || eq(e->then_branch->resolved_type,"!")) && (refers(e->else_branch) || eq(e->else_branch->resolved_type,"!"));
    if (e->kind==EXPR_MATCH) {
        for (int i=0;i<e->arm_count;i++) if (!refers(e->arms[i].body) && !eq(e->arms[i].body->resolved_type,"!")) return false;
        return true;
    }
    return false;
}
/* A shared `&` is expected and the type of what is given is not known here: code generation may lend it without a `&`. */
static void looked_at(Expr *e) {
    if (!e) return;
    e->looked_at=true;
    if (e->kind==EXPR_IF) { looked_at(e->then_branch); looked_at(e->else_branch); }
    else if (e->kind==EXPR_MATCH) for (int i=0;i<e->arm_count;i++) looked_at(e->arms[i].body);
    else if (e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) looked_at(e->tail_expr);
}
/* Whether `e` is only of numbers whose type nothing has said yet; with `want`, they are of that type from now on. */
static bool still_open(Sema *s,Expr *e,char *want,bool *any) {
    if (!e) return false;
    if (e->kind==EXPR_INT) return !e->num_suffix;
    if (e->kind==EXPR_UNARY) return e->op==TOK_MINUS && still_open(s,operand(e),want,any);
    if (e->kind==EXPR_BINARY) return e->op!=TOK_ANDAND && e->op!=TOK_OROR && !(e->op>=TOK_EQEQ && e->op<=TOK_GE) &&
        still_open(s,e->lhs,want,any) && (e->op==TOK_SHL || e->op==TOK_SHR || still_open(s,e->rhs,want,any));
    if (e->kind!=EXPR_IDENT || e->path_len>1 || e->names_item) return false;
    Binding *b=s->env; while (b && !eq(b->name,ename(e))) b=b->next;
    if (!b || !b->open) return false;
    *any=true;
    if (want && !b->open->let_type) {
        TypeExpr *t=arena_alloc(s->a,sizeof(*t)); *t=(TypeExpr){.kind=TY_NAMED,.name=want,.span=b->open->span};
        b->open->let_type=t; s->again=true;
    }
    return true;
}
/* What an arm gives: only a number written out, without a type? */
static bool gives_literal(Expr *e) {
    if (!e) return false;
    if (e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) return gives_literal(e->tail_expr);
    if (e->kind==EXPR_IF) return e->else_branch && gives_literal(e->then_branch) && gives_literal(e->else_branch);
    if (e->kind==EXPR_UNARY && e->op==TOK_MINUS) e=operand(e);
    return int_literals(e,NULL);
}
static bool settle(Sema *s,Expr *e,char *want) {
    bool any=false;
    return integer(want) && still_open(s,e,NULL,&any) && any && still_open(s,e,want,&any);
}
/* serde_json::Value */
static Item *serde_value(Sema *s) {
    for (int i=0;s->serde && i<s->p->enum_count;i++) if (eq(s->p->all_enums[i]->module,"serde_json") && eq(s->p->all_enums[i]->source_name,"Value")) return s->p->all_enums[i];
    return NULL;
}
/* What stands here is written to, and with it every place on the way. */
static void written_to(Expr *e) {
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || (e->kind==EXPR_UNARY && e->op==TOK_STAR))) {
        e->makes=true;
        e=e->kind==EXPR_UNARY?operand(e):e->lhs?e->lhs:e->callee;
    }
}
static char *visit(Sema *s,Expr *e);
/* `v[a..b].m()` and `&mut v[a..b][i]` that change something: it is that part of v itself, `&mut v[a..b]`, and no copy. */
static bool part_in_place(Sema *s,Expr **at) {
    while (*at && ((*at)->kind==EXPR_FIELD || (*at)->kind==EXPR_INDEX) && ((*at)->lhs || (*at)->callee)) at=(*at)->lhs?&(*at)->lhs:&(*at)->callee;
    Expr *of=*at; if (!of || of->kind!=EXPR_METHOD_CALL || !of->of_range || !eq(of->method_name,"slice")) return false;
    const char *t=of->resolved_type; while (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1;
    if (!t || eq(t,"String") || eq(t,"str")) return false;
    Expr *e=arena_alloc(s->a,sizeof(*e)); *e=(Expr){.kind=EXPR_UNARY,.op=TOK_AMP,.is_mut_ref=true,.in_place=true,.span=of->span,.rhs=of}; *at=e; visit(s,e); return true;
}
static char *plain(char *t) { while (t && *t=='&') t=deref(t); return t; }
static bool json_type(Sema *s,const char *t) { Item *v=serde_value(s); return v && eq(t,v->name); }
/* The T of a `Result<T, E>` or an `Option<T>`. */
static TypeExpr *within(TypeExpr *t) { return t && t->kind==TY_NAMED && t->arg_count && (eq(last(t->name),"Result") || eq(last(t->name),"Option"))?t->args[0]:NULL; }
/* Tells the `serde_json::from_str(..)` that `e` starts with what it has to make, from what `e` is to be. With `wrapped`, `e` is to give an
 * option or a result with a `want` in it. */
static const char *behind(const char *t) { while (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1; return t; }
static Item *own_case(Sema *s,Expr *e);
static void to_make(Sema *s,Expr *e,TypeExpr *want,bool wrapped) {
    if (!e || !s->serde || !want) return;
    char *n=ename(e); Expr *from=e->callee?e->callee:e->lhs;
    switch (e->kind) {
    case EXPR_IF: to_make(s,e->then_branch,want,wrapped); to_make(s,e->else_branch,want,wrapped); break;
    case EXPR_MATCH: for (int i=0;i<e->arm_count;i++) to_make(s,e->arms[i].body,want,wrapped); break;
    case EXPR_BLOCK: case EXPR_UNSAFE: to_make(s,e->tail_expr,want,wrapped); break;
    case EXPR_CLOSURE: to_make(s,e->rhs,want,wrapped); break;
    case EXPR_TRY: if (!wrapped) to_make(s,operand(e),want,true); break;
    case EXPR_METHOD_CALL:
        if (!wrapped) {
            if (!strncmp(n,"unwrap",6) || eq(n,"expect")) to_make(s,from,want,true);
        } else if (eq(n,"map_err") || eq(n,"ok") || eq(n,"ok_or") || eq(n,"ok_or_else") || eq(n,"or_else") || eq(n,"context") || eq(n,"with_context") || eq(n,"filter")) to_make(s,from,want,true);
        else if (eq(n,"and_then") && e->arg_count) to_make(s,e->args[0],want,true);
        else if (eq(n,"map") && e->arg_count) to_make(s,e->args[0],want,false);
        break;
    case EXPR_CALL: {
        char *f=from?ename(from):NULL;
        if (!f) break;
        if (!wrapped && e->arg_count==1 && (eq(f,"Some") || eq(f,"Ok")) && !own_case(s,from)) to_make(s,e->args[0],within(want),false);
        else if (wrapped && !e->made && from->path_len>1 && eq(from->path_segs[0],"serde_json")) e->made=want;
        break;
    }
    default: break;
    }
    if (!wrapped && within(want) && e->kind!=EXPR_IF && e->kind!=EXPR_MATCH && e->kind!=EXPR_BLOCK) to_make(s,e,within(want),true);
}
/* How long the array is that e gives, where generic.c found that out; -1 where it did not. */
static int64_t known_length(const Expr *e,bool behind) {
    const TypeExpr *t=e?e->known:NULL;
    while (t && (t->kind==TY_INFER || (behind && t->kind==TY_REF))) t=t->inner;
    if (!t || t->kind!=TY_ARRAY) return -1;
    if (!t->arg_count) return t->array_len;
    t=t->args[0]; while (t && t->kind==TY_INFER) t=t->inner;
    return t && t->kind==TY_NAMED && isdigit((unsigned char)*t->name)?atoll(t->name):-1;
}
/* Two values of one type behind as many `&`, as generic.c has found them, where only one of them is said to be behind one here:
 * what a pattern takes out of something that is lent is itself lent. */
static int refs_known(const Expr *e) {
    int n=0; const TypeExpr *t=e?e->known:NULL;
    for (;t && (t->kind==TY_INFER || t->kind==TY_REF);t=t->inner) n+=t->kind==TY_REF;
    return t?n:-1;
}
static bool json_known(Sema *s,const Expr *e) {
    const TypeExpr *t=e?e->known:NULL; while (t && (t->kind==TY_INFER || t->kind==TY_REF)) t=t->inner;
    return t && t->kind==TY_NAMED && json_type(s,t->name);
}
static bool as_far_behind(const Expr *l,const Expr *r,char *a,char *b) {
    int n=refs_known(l); if (n<0 || n!=refs_known(r) || (*a=='&')==(*b=='&')) return false;
    while (*a=='&') a=deref(a); while (*b=='&') b=deref(b);
    return eq(a,b);
}
static void check_type(Sema *s,Expr *e,char *want,char *got);
/* `&9` where a `&u8` is wanted, also at the end of a branch: the number is a u8. */
static bool lent_literal(Sema *s,Expr *e,char *want) {
    if (!e) return false;
    if (e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref) {
        Expr *of=e->rhs?e->rhs:e->lhs?e->lhs:e->callee;
        if (!clack_constant(of) || !gives_literal(of)) return false;
        check_type(s,of,deref(want),of->resolved_type); of->resolved_type=deref(want); e->resolved_type=want; return true;
    }
    bool some=false;
    if ((e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) && e->tail_expr) some=lent_literal(s,e->tail_expr,want);
    else if (e->kind==EXPR_IF && e->else_branch) { some=lent_literal(s,e->then_branch,want); some|=lent_literal(s,e->else_branch,want); }
    else if (e->kind==EXPR_MATCH) for (int i=0;i<e->arm_count;i++) some|=lent_literal(s,e->arms[i].body,want);
    if (some && (e->kind!=EXPR_IF && e->kind!=EXPR_MATCH)) e->resolved_type=want;
    return some;
}
/* The `;n]` of `[[u8;3];n]`; NULL for a `[[u8;3]]`. */
static char *own_length(char *t) {
    int deep=0; for (;t && *t;t++) { deep+=(*t=='[' || *t=='(')-(*t==']' || *t==')'); if (*t==';' && deep==1) return t; }
    return NULL;
}
static void check_type(Sema *s,Expr *e,char *want,char *got) {
    if (!e || s->too_deep || unknown(want)) return;
    if (*want=='[' && got && !strncmp(got,"Vec",3) && (e->kind==EXPR_METHOD_CALL || e->kind==EXPR_CALL)) {  /* `5u64.to_be_bytes()` */
        const Expr *f=e->callee?e->callee:e->lhs,*on=e->kind==EXPR_METHOD_CALL?f:e->arg_count?e->args[0]:NULL; const char *n=e->kind==EXPR_METHOD_CALL?ename(e):f?ename((Expr *)f):NULL,*t=on?on->resolved_type:NULL;
        if (n && (strstr(n,"to_be_bytes") || strstr(n,"to_le_bytes") || strstr(n,"to_ne_bytes"))) {
            char end[16]; while (t && *t=='&') t++;
            snprintf(end,sizeof(end),";%d]",eq(t,"f64")?8:eq(t,"f32")?4:int_width(t)/8);
            if (!strncmp(want,"[u8;",4) && eq(want+3,end)) return;
        }
    }
    if (got && eq(want,"&Vec") && !strncmp(got,"&[",2)) return;  /* a part of a list beside all of it; code generation knows what is in them */
    if (*want=='&' && got && *got=='&' && !eq(want,got) && (integer(deref(want)) || eq(deref(want),"f32")) && lent_literal(s,e,want)) {
        /* What the other branches give still has to fit. */
        if (e->kind==EXPR_IF) { check_type(s,e->then_branch,want,e->then_branch->resolved_type); check_type(s,e->else_branch,want,e->else_branch->resolved_type); }
        if (e->kind==EXPR_MATCH) for (int i=0;i<e->arm_count;i++) if (e->arms[i].body) check_type(s,e->arms[i].body,want,e->arms[i].body->resolved_type);
        if ((e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) && e->tail_expr) check_type(s,e->tail_expr,want,e->tail_expr->resolved_type);
        e->resolved_type=want; return;
    }
    if (*want=='&' && strncmp(want,"&mut ",5) && *got!='&' && (eq(deref(want),got) || (eq(got,"Vec") && want[1]=='[') || (eq(got,"String") && eq(want,"&str"))) && (refers(e) || (e && e->kind==EXPR_IDENT && refs_known(e)==1 && deref(want)[0]!='&'))) return;
    if (*want=='&' && want[1]=='&' && *got=='&' && got[1]!='&' && e && e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref && refers(operand(e)) && (eq(want+1,got) || (eq(want,"&&str") && eq(got,"&String")))) return;  /* `&name` of a name that is a `&` itself */
    if (!strncmp(want,"&mut &",6) && eq(want+5,got) && e && e->kind==EXPR_IDENT && refs_known(e)==2) return;  /* the `&T` in an `Option<&T>` that is seen through a `&mut` */
    if (e->kind==EXPR_LOOP && e->exit_count && (integer(want) || eq(want,"f32"))) {
        for (int i=0;i<e->exit_count;i++) check_type(s,e->exits[i],want,e->exits[i]->resolved_type);
        e->resolved_type=want; return;
    }
    if (*want=='&' && strncmp(want,"&mut ",5) && unknown(got)) looked_at(e);
    if (eq(want,"f32") && float_literals(e,NULL)) { float_literals(e,want); return; }
    if (integer(want) || eq(want,"f32")) {
        /* A join's inferred type may come from just one arm. Check every
         * value-producing path, even when the join already has type want. */
        if (e->kind==EXPR_IF && e->then_branch && e->else_branch) {
            check_type(s,e->then_branch,want,e->then_branch->resolved_type);
            check_type(s,e->else_branch,want,e->else_branch->resolved_type);
            e->resolved_type=want; return;
        }
        if (e->kind==EXPR_MATCH) {
            for (int i=0;i<e->arm_count;i++) {
                Expr *v=e->arms[i].body;
                if (v) check_type(s,v,want,v->resolved_type);
            }
            e->resolved_type=want; return;
        }
        if ((e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) && e->tail_expr) {
            check_type(s,e->tail_expr,want,e->tail_expr->resolved_type);
            e->resolved_type=want; return;
        }
        if (integer(want) && e->kind==EXPR_BINARY && int_literals(e,NULL)) {
            check_type(s,e->lhs,want,e->lhs->resolved_type); check_type(s,e->rhs,want,e->rhs->resolved_type);
            int_literals(e,want); return;
        }
        bool neg=e->kind==EXPR_UNARY && e->op==TOK_MINUS && operand(e) && operand(e)->kind==EXPR_INT;
        if (integer(want) && (e->kind==EXPR_INT || neg)) {
            int width=atoi(want+1);
            int64_t n=neg?operand(e)->int_val:e->int_val;
            bool bad=neg && n==INT64_MIN && *want=='u',least=neg && n==INT64_MIN;
            if (neg && !least) n=-n;
            if (*want=='u' && n<0) bad=neg || (width>0 && width<64);  /* without a sign it is 2^63 or more */
            if (width>0 && width<64) {
                int64_t limit=INT64_C(1)<<(width-(*want=='i'));
                bad |= n>=limit || n < -limit;
            }
            if (bad) error(s,"CL3003",e->span,"integer literal outside target type range",want);
            e->resolved_type=want; return;
        }
    }
    if (want && got && eq(got,"!") && *want=='[') return;  /* what never gets there has no length */
    bool want_fixed_arr = want && *deref(want)=='[' && own_length(deref(want))!=NULL;
    if (want_fixed_arr && unknown(got) && *want=='[' && known_length(e,false)==atoll(own_length(*want=='&'?deref(want):want)+1)) return;
    if (want_fixed_arr && *want=='&' && got && *got=='&' && unknown(deref(got)) && (strncmp(want,"&mut ",5) || !strncmp(got,"&mut ",5)) && known_length(e,true)==atoll(own_length(*want=='&'?deref(want):want)+1)) return;
    if (want_fixed_arr && *want=='&' && unknown(got) && known_length(e,true)==atoll(own_length(*want=='&'?deref(want):want)+1)) return;
    if (want_fixed_arr && got && *got!='[' && s->fn && s->fn->source_name && eq(s->fn->source_name,"array_of__")) return;  /* the library, where the length was compared */
    if (want_fixed_arr && got && eq(got,"!")) return;
    if (want_fixed_arr && unknown(got)) {
        error(s,"CL3003",e->span,"cannot coerce unknown-length value into fixed-size array",want);
        return;
    }
    if (unknown(got)||eq(want,got)) return;
    if (*want=='&' && strncmp(want,"&mut ",5) && *got!='&' && eq(deref(want),got)) { const TypeExpr *t=e->known; while (t && t->kind==TY_INFER) t=t->inner; if (e->as_plain || (t && t->kind==TY_REF)) return; }  /* a name that a pattern gives: a `&` in Rust */
    if (*want!='&' && !integer(want) && (!strncmp(got,"&_",2) || (*got=='&' && eq(deref(got),want)))) { const TypeExpr *t=e->known; while (t && t->kind==TY_INFER) t=t->inner; if (t && t->kind==TY_REF && !t->is_mut) return; }  /* beside a name that a pattern gives */
    { const char *a=want,*b=got; while (*a=='&' && *b=='&' && (strncmp(a,"&mut ",5) || !strncmp(b,"&mut ",5))) { a=deref((char *)a); b=deref((char *)b); } if (a!=want && !want_fixed_arr && unknown(b)) return; }  /* `&mut &_` */
    if (*want!='&' && eq(got,"&mut _")) return;  /* the variable of a loop over `&mut v`: read as what it refers to */
    /* A reference to something whose type is not known here, such as an element: code generation knows, and checks (refers_to). */
    if (!want_fixed_arr && *want=='&' && *got=='&' && unknown(deref(got)) && (strncmp(want,"&mut ",5) || !strncmp(got,"&mut ",5))) return;
    if (*want=='&' && *got=='&' && unknown(deref(want)) && (strncmp(want,"&mut ",5) || !strncmp(got,"&mut ",5))) return;
    if (integer(want) && integer(got) && (e->kind==EXPR_BINARY || e->kind==EXPR_UNARY)) {
        if ((*want == 'i') == (*got == 'i') && int_width(got) <= int_width(want)) return;
    }
    if (eq(want,"Self") || eq(got,"Self") || (*want=='&' && *got=='&' && eq(deref(want),deref(got)) && strncmp(want,"&mut ",5))) return;
    if ((eq(want,"String") && eq(got,"&str")) || (eq(want,"&str") && (eq(got,"String") || eq(got,"&String") || eq(got,"&mut String")))) return;
    if (eq(want,"&String") && eq(got,"&str")) {  /* the type inference knows which of the two it is */
        const TypeExpr *t=e->known; while (t && t->kind==TY_INFER) t=t->inner;
        if (t && t->kind==TY_REF && !t->is_mut) { t=t->inner; while (t && t->kind==TY_INFER) t=t->inner; if (t && t->kind==TY_NAMED && eq(t->name,"String")) return; }
    }
    if (eq(want,"&mut &str") && eq(got,"&mut &String") && e->kind==EXPR_UNARY && e->rhs && e->rhs->kind==EXPR_IDENT) return;  /* `swap(&mut a, &mut b)` of two `&String`, whose names hold the text itself */
    if (!strncmp(want,"&&",2) && !strncmp(got,"&&",2)) {  /* `&&w[0]`, of a list of texts */
        const char *a=want,*b=got; while (*a=='&' && *b=='&' && strncmp(a,"&mut ",5) && strncmp(b,"&mut ",5)) a++,b++;
        if (*a=='[' && !own_length((char *)a) && eq(b,"Vec")) return;  /* `&part` of a `let part = v.as_slice();` */
        if (unknown((char *)b) || ((eq(a,"str") || eq(a,"String")) && (eq(b,"str") || eq(b,"String")))) return;
    }
    if (!strncmp(want,"&mut &[",7) && !own_length(want+6) && eq(got,"&mut &Vec")) return;  /* `&mut &v[1..]` */
    if (*want=='&' && *got=='&' && *deref(want)=='[' && !own_length(deref(want)) && eq(deref(got),"Vec") && (strncmp(want,"&mut ",5) || !strncmp(got,"&mut ",5))) return;  /* `&v` as a `&[T]`: what is in it, code generation compares */
    if (*deref(want)=='[' && *deref(got)=='[') {
        char *a=own_length(deref(want)),*b=own_length(deref(got));
        /* Allow [T; N] -> [T] slice coercion or matching [T; N] -> [T; N], never [T] -> [T; N]. */
        if (!a || (b && eq(a,b))) return;
    }
    if (integer(got) && settle(s,e,want)) return;
    char msg[256]; snprintf(msg,sizeof(msg),"type mismatch: expected %s, found %s",want,got);
    const char *hint=clack_std_dir_hint(got);
    /* `got` only names the outer Result, not the entry it contains. */
    if (!hint && eq(deref(got),"Result")) {
        const TypeExpr *t=e->known;
        while (t && (t->kind==TY_INFER || t->kind==TY_REF)) t=t->inner;
        if (t && t->arg_count && t->args[0]) hint=clack_std_dir_hint(t->args[0]->name);
    }
    error(s,"CL3003",e->span,msg,hint);
}
/* What is a reference to a reference, where a function takes a `&T`: `f(&v)` of a `v` that is a `&T` already is `f(v)`, and `f(v)` of a `&mut &T` is `f(*v)`. */
static char *one_less(Sema *s,Expr *e,const char *want,char *got) {
    while (*want=='&' && strncmp(want,"&mut ",5) && want[1]!='&' && !unknown(want+1) && *got=='&' && *deref(got)=='&') {
        if (e->kind==EXPR_UNARY && e->op==TOK_AMP) { Expr *of=operand(e); *e=*of; }
        else if (strncmp(got,"&mut ",5) || strncmp(deref(got),"&mut ",5)) { Expr *of=arena_alloc(s->a,sizeof(*of)); *of=*e; *e=(Expr){.kind=EXPR_UNARY,.op=TOK_STAR,.span=of->span,.rhs=of,.resolved_type=deref(got)}; }
        else break;
        got=deref(got);
    }
    if (!strncmp(want,"&&",2) && *got=='&' && got[1]!='&' && (eq(want+1,got) || (eq(want,"&&str") && eq(got,"&String"))) && e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref) {  /* `f(&m)` of an m that a pattern gives as a `&T`, and that is the T itself here */
        const TypeExpr *t=operand(e)->known; while (t && t->kind==TY_INFER) t=t->inner;
        if (t && t->kind==TY_REF) { Expr *of=arena_alloc(s->a,sizeof(*of)); *of=*e; *e=(Expr){.kind=EXPR_UNARY,.op=TOK_AMP,.span=of->span,.rhs=of,.resolved_type=(char *)want}; return (char *)want; }
    }
    return got;
}
/* `text + &more` and `text += &more` only read what they add. */
static bool text_name(const char *t) { return eq(t,"String") || eq(t,"str") || eq(t,"&str"); }
static bool adds_text(Expr *e,char *a,char *b) {
    if ((e->op!=TOK_PLUS && e->op!=TOK_PLUSEQ) || !eq(a,"String") || *b!='&') return false;
    while (*b=='&') b=deref(b);
    return eq(b,"String") || unknown(b);
}
void clack_check_type(Arena *a,DiagList *d,Expr *e,char *want,char *got) { Sema s={.a=a,.d=d}; check_type(&s,e,want,got); }
/* `near`: 2 when the item is of the module itself or a `use` says its name, 1 when a `use` of everything brings it in, 0 when
 * it is merely the only one of that name. */
typedef struct { Item *item; int fits,near; } Found;
static Found resolve(Sema *,Item **,int,Expr *,const char *);
static size_t hash_of(const char *c) { uint64_t h=1469598103934665603u; for (;*c;c++) h=(h^(unsigned char)*c)*1099511628211u; return (size_t)(h^h>>29); }
/* The methods of all impls by name, in their order; the impl and the number of each function; the names of functions that take a closure. */
typedef struct NamedMethod { Item *im,*fn; struct NamedMethod *next,*last; } NamedMethod;
typedef struct Methods { int impls,fns; size_t mask,all; NamedMethod **by_name; struct { Item *fn,*im; int at; } *of; const char **takers; } Methods;
static size_t where_is(const Item *f,size_t mask) { uint64_t h=(uint64_t)(uintptr_t)f*0x9E3779B97F4A7C15u; return (size_t)(h>>32)&mask; }
static size_t slot_of(const Methods *m,const Item *f) { size_t at=where_is(f,m->all); while (m->of[at].fn && m->of[at].fn!=f) at=(at+1)&m->all; return at; }
static Methods *methods_of(Sema *s) {
    SemaProgram *p=s->p; Methods *m=s->methods; if (m && m->impls==p->impl_count && m->fns==p->fn_count) return m;
    size_t n=0,size=64,all=64; for (int i=0;i<p->impl_count;i++) n+=(size_t)p->all_impls[i]->method_count;
    while (size<n*2+2*(size_t)p->fn_count) size*=2;
    all=size; m=arena_alloc(s->a,sizeof(*m)); *m=(Methods){.impls=p->impl_count,.fns=p->fn_count,.mask=size-1,.all=all-1};
    m->by_name=arena_alloc(s->a,size*sizeof(*m->by_name)); memset(m->by_name,0,size*sizeof(*m->by_name));
    m->takers=arena_alloc(s->a,size*sizeof(*m->takers)); memset(m->takers,0,size*sizeof(*m->takers));
    m->of=arena_alloc(s->a,all*sizeof(*m->of)); memset(m->of,0,all*sizeof(*m->of));
    for (int i=0;i<p->fn_count;i++) {
        Item *f=p->all_fns[i]; size_t at=slot_of(m,f); if (!m->of[at].fn) { m->of[at].fn=f; m->of[at].at=i; }
        const char *names[]={f->takes_closure?f->source_name:NULL,f->takes_closure?f->name:NULL};
        for (int k=0;k<2;k++) if (names[k]) { size_t to=hash_of(names[k])&m->mask; while (m->takers[to] && strcmp(m->takers[to],names[k])) to=(to+1)&m->mask; m->takers[to]=names[k]; }
    }
    for (int i=0;i<p->impl_count;i++) for (int j=0;j<p->all_impls[i]->method_count;j++) {
        Item *im=p->all_impls[i],*f=im->methods[j]; size_t at=slot_of(m,f); if (!m->of[at].fn) { m->of[at].fn=f; m->of[at].at=-1; } if (!m->of[at].im) m->of[at].im=im;
        if (!f->name) continue;
        NamedMethod *one=arena_alloc(s->a,sizeof(*one)); *one=(NamedMethod){im,f,NULL,one};
        size_t to=hash_of(f->name)&m->mask; while (m->by_name[to] && strcmp(m->by_name[to]->fn->name,f->name)) to=(to+1)&m->mask;
        if (m->by_name[to]) { m->by_name[to]->last->next=one; m->by_name[to]->last=one; } else m->by_name[to]=one;
    }
    return s->methods=m;
}
static NamedMethod *methods_named(Sema *s,const char *n) {
    if (!n) return NULL;
    Methods *m=methods_of(s); size_t at=hash_of(n)&m->mask; while (m->by_name[at] && strcmp(m->by_name[at]->fn->name,n)) at=(at+1)&m->mask;
    return m->by_name[at];
}
static Item *impl_with(Sema *s,const Item *f) { Methods *m=methods_of(s); size_t at=slot_of(m,f); return m->of[at].im; }
static int fn_number(Sema *s,const Item *f) { Methods *m=methods_of(s); size_t at=slot_of(m,f); return m->of[at].fn?m->of[at].at:-1; }
static bool takes_one(Sema *s,const char *n) {
    if (!n) return false;
    Methods *m=methods_of(s); size_t at=hash_of(n)&m->mask; while (m->takers[at] && strcmp(m->takers[at],n)) at=(at+1)&m->mask;
    return m->takers[at]!=NULL;
}
static bool const_named(Sema *s,const char *name) { return name && resolve(s,s->p->all_consts,s->p->const_count,NULL,name).fits; }
static void bind(Sema *s,char *name,char *t,Span sp,bool mut) {
    if (!name || eq(name,"_")) return;
    if (s->contract) {
        bool hides=const_named(s,name);
        for (int i=0;s->fn && i<s->fn->param_count;i++) hides |= eq(s->fn->params[i].name,name);
        if (hides) error(s,"CL5004",sp,"contract binding shadows a parameter or constant",name);
    }
    Binding *b=arena_alloc(s->a,sizeof(*b));
    *b=(Binding){.name=name,.type=t,.next=s->env,.at=sp,.mut=mut}; s->env=b;
}
static char *variant(Pattern *p) { return p ? (p->variant ? p->variant : p->name) : NULL; }
static EnumVariant *lookup_variant(Item *en,const char *name) {
    if (en) for (int i=0;i<en->variant_count;i++) if (eq(en->variants[i].name,last(name))) return &en->variants[i];
    return NULL;
}
static Lookup *lookup_of(Sema *s,int kind,Item **items,int n) {
    Lookup *x=s->lookups[kind]; if (x && x->items==items && x->n==n) return x;
    int all=0; for (int i=0;i<n;i++) all+=kind==CASES?items[i]->variant_count:1;
    x=arena_alloc(s->a,sizeof(*x)); *x=(Lookup){.items=items,.n=n,.names=arena_alloc(s->a,sizeof(char *)*(size_t)(all+1)),.of=arena_alloc(s->a,sizeof(Item *)*(size_t)(all+1))};
    int k=0; for (int i=0;i<n;i++) for (int j=0;j<(kind==CASES?items[i]->variant_count:1);j++) { x->names[k]=kind==CASES?items[i]->variants[j].name:items[i]->name; x->of[k++]=items[i]; }
    x->by=by_name(s->a,x->names,all); return s->lookups[kind]=x;
}
static Item *find_fast(Sema *s,int kind,Item **items,int n,const char *name) {
    if (!s->named || n<8) return find(items,n,name);
    Lookup *x=lookup_of(s,kind,items,n); int at=clack_named(&x->by,last(name)); return at<0?NULL:x->of[at];
}
/* The first enum that has a case of this name, and the next one after `at`; -1 where there is none. */
static int next_with_case(Sema *s,const char *name,int at) {
    name=last(name); if (!name) return -1;
    if (!s->named) { for (int i=at+1;i<s->p->enum_count;i++) if (lookup_variant(s->p->all_enums[i],name)) return i; return -1; }
    Lookup *x=lookup_of(s,CASES,s->p->all_enums,s->p->enum_count); int k=at<0?clack_named(&x->by,name):x->by.next[at]; return k;
}
static Item *enum_at_case(Sema *s,int at) { return s->named?s->lookups[CASES]->of[at]:s->p->all_enums[at]; }
#define EACH_WITH_CASE(i,it,name) for (int i=next_with_case(s,name,-1);i>=0 && ((it)=enum_at_case(s,i));i=next_with_case(s,name,i))
/* `Some`, `None`, `Ok` and `Err` alone are the library's, whatever cases the enums of the program have. */
static bool library_case(const char *n) { return eq(n,"Some") || eq(n,"None") || eq(n,"Ok") || eq(n,"Err"); }
static Item *type_named(Sema *s,const char *n);
/* `Level::None(..)` of an enum of the program that has such a case. */
static Item *own_case(Sema *s,Expr *e) {
    if (!e || e->path_len<2) return NULL;
    const char *q=e->path_segs[e->path_len-2]; Item *it=type_named(s,eq(q,"Self")?s->self:q);
    return it && it->kind==ITEM_ENUM && lookup_variant(it,e->path_segs[e->path_len-1])?it:NULL;
}
/* Whether there is a shared reference on the way: `&T`, or a `&mut` to one. Nothing is changed through that. */
static bool shared_way(const char *t) {
    while (t && *t=='&') { if (strncmp(t,"&mut ",5)) return true; t+=5; }
    return false;
}
/* Of two branches with references of one kind, the type that says more; of a `&` and a `&mut`, the `&`. One that never ends (`!`) says
 * nothing about the other. */
static bool two_texts(char *a,char *b) { return a && b && ((!strcmp(a,"&String") && !strcmp(b,"&str")) || (!strcmp(a,"&str") && !strcmp(b,"&String"))); }  /* a `&String` and a `&str` */
/* A name that a pattern gives through a `&` is seen here as what it refers to: next to a real `&` to the same it is one as well. */
static bool also_ref(const Expr *e,char *t,char *other) { return t && other && *t!='&' && *other=='&' && strncmp(other,"&mut ",5) && eq(deref(other),t) && refers(e); }
/* `&[T; 2]` next to a `&[T; 3]` or a `&[T]`: `&[T]`. Anything else stays a. */
static char *as_slices(Sema *s,char *a,char *b) {
    if (eq(b,"&[();0]") && a && !strncmp(a,"&[",2)) { char *t=a; a=b; b=t; }  /* `&[]` */
    if (eq(a,"&[();0]") && b && !strncmp(b,"&[",2)) { char *y=strrchr(b,';'); if (!y) return b; size_t n=(size_t)(y-b); b=arena_strndup(s->a,b,n+1); b[n]=']'; return b; }
    if (eq(a,"&Vec") && b && !strncmp(b,"&[",2)) { char *t=a; a=b; b=t; }  /* `&v[1..]` */
    if (eq(b,"&Vec") && a && !strncmp(a,"&[",2)) { char *x=strrchr(a,';'); if (!x) return a; size_t n=(size_t)(x-a); a=arena_strndup(s->a,a,n+1); a[n]=']'; return a; }
    char *x=a && !strncmp(a,"&[",2)?strrchr(a,';'):NULL,*y=b && !strncmp(b,"&[",2)?strrchr(b,';'):NULL;
    if (!x || (y && !strcmp(x,y)) || !b || strncmp(a,b,(size_t)(x-a)) || (!y && strcmp(b+(x-a),"]"))) return a;
    size_t n=(size_t)(x-a); a=arena_strndup(s->a,a,n+1); a[n]=']'; return a;
}
/* What generic.c found to be a `&[T]`, next to the `&[T; 2]` a: the same T, without a length. */
static char *lent_slice(Sema *s,const Expr *e,char *a,char *b) {
    bool star=e->kind==EXPR_UNARY && e->op==TOK_STAR;  /* `*x` of a `&&[T]`, which is seen as a `&[T]` there */
    const TypeExpr *t=e->known; while (t && t->kind==TY_INFER) t=t->inner;
    if (!t || (t->kind!=TY_REF && !star) || t->is_mut || !a || strncmp(a,"&[",2) || !strrchr(a,';')) return b;
    if (t->kind==TY_REF) t=t->inner;
    while (t && t->kind==TY_INFER) t=t->inner;
    if (!t || t->kind!=TY_SLICE) return b;
    size_t n=(size_t)(strrchr(a,';')-a); a=arena_strndup(s->a,a,n+1); a[n]=']'; return a;
}
static char *joined(Sema *s,char *a,char *b) {
    if (eq(b,"!")) return a;
    if (two_texts(a,b)) return "&str";
    if (a && b && *a=='&' && *b=='&') {
        bool x=!strncmp(a,"&mut ",5),y=!strncmp(b,"&mut ",5);
        if (x==y) return unknown(deref(a))?b:a;
        char *say=unknown(deref(a))?b:a;
        return wrap(s,"&",deref(say),"");
    }
    return unknown(a)?b:a;
}
/* Whether an arm of a match or the pattern of a `let` gives a name below this one. */
static bool names_below(const Pattern *p) {
    for (int i=0;i<p->sub_count;i++) if (p->subpats[i]->kind==PAT_IDENT || p->subpats[i]->kind==PAT_AT || names_below(p->subpats[i])) return true;
    return false;
}
static void add_part(Sema *s,Pattern *p,Pattern *part,char *field) {
    Pattern **parts=arena_alloc(s->a,sizeof(*parts)*(size_t)(p->sub_count+1));
    if (p->sub_count) memcpy(parts,p->subpats,sizeof(*parts)*(size_t)p->sub_count);
    parts[p->sub_count]=part; p->subpats=parts;
    if (field) {
        char **names=arena_alloc(s->a,sizeof(*names)*(size_t)(p->sub_count+1));
        if (p->sub_count) memcpy(names,p->field_names,sizeof(*names)*(size_t)p->sub_count);
        names[p->sub_count]=field; p->field_names=names;
    }
    p->sub_count++;
}
static Pattern *anything(Sema *s,Span at) {
    Pattern *p=arena_alloc(s->a,sizeof(*p)); memset(p,0,sizeof(*p)); p->kind=PAT_WILDCARD; p->span=at; return p;
}
/* `V(a, .., z)` of a variant or struct with `arity` parts: `..` stands for the ones that are not written. */
static void spread(Sema *s,Pattern *p,int arity) {
    int rest=-1;
    for (int i=0;i<p->sub_count;i++) if (p->subpats[i]->kind==PAT_REST) {
        if (rest>=0) error(s,"CL3003",p->subpats[i]->span,"`..` can stand once in a pattern",NULL);
        rest=i;
    }
    if (rest>=0) {
        int count=p->sub_count,after=count-rest-1; Pattern **old=p->subpats;
        p->sub_count=0; p->subpats=NULL;
        for (int i=0;i<rest;i++) add_part(s,p,old[i],NULL);
        for (int i=rest+after;i<arity;i++) add_part(s,p,anything(s,old[rest]->span),NULL);
        for (int i=rest+1;i<count;i++) add_part(s,p,old[i],NULL);
    }
    if (p->sub_count!=arity) { char msg[64]; snprintf(msg,sizeof(msg),"this has %d parts, and the pattern %d",arity,p->sub_count); error(s,"CL3003",p->span,msg,variant(p)); }
}
/* A pattern that names a struct takes it apart by its fields. */
static void struct_pattern(Sema *s,Pattern *p,Item *it) {
    p->kind=PAT_STRUCT;
    if (!p->field_names && (p->sub_count || !it->field_count)) {  /* `P(a, b)` of `struct P(i64, i64)` */
        if (it->field_count && !isdigit((unsigned char)*it->fields[0].name)) { error(s,"CL3003",p->span,"the fields of this struct have names: write `P { name, .. }`",it->name); return; }
        spread(s,p,it->field_count);
        Pattern **parts=p->subpats; int count=p->sub_count; p->sub_count=0; p->subpats=NULL;
        for (int i=0;i<count && i<it->field_count;i++) add_part(s,p,parts[i],it->fields[i].name);
        return;
    }
    for (int i=0;i<p->sub_count;i++) {
        bool known=false;
        for (int j=0;j<it->field_count;j++) known|=eq(it->fields[j].name,p->field_names[i]);
        if (!known) error(s,"CL3007",p->subpats[i]->span,"this struct has no such field",p->field_names[i]);
        for (int k=0;k<i;k++) if (eq(p->field_names[k],p->field_names[i])) error(s,"CL3003",p->subpats[i]->span,"a field is named twice",p->field_names[i]);
    }
    for (int j=0;!p->has_rest && j<it->field_count;j++) {
        bool there=it->fields[j].is_ghost;
        for (int i=0;i<p->sub_count;i++) there|=eq(it->fields[j].name,p->field_names[i]);
        if (!there) { error(s,"CL3007",p->span,"a field is missing from this pattern; write it, or `..`",it->fields[j].name); break; }
    }
}
/* The element of `[T]`, `[T;N]`. */
static char *element_of(Sema *s,char *t) {
    if (!t || *t!='[') return "_";
    int depth=0; size_t n=1;
    for (;t[n] && (depth || (t[n]!=';' && t[n]!=']'));n++) depth+=t[n]=='['?1:t[n]==']'?-1:0;
    return arena_strndup(s->a,t+1,n-1);
}
/* The pattern that e, the value of the constant c or a part of it, is. What has no such form is compared with `==`. */
static Item *named_const(Sema *,Expr *,const char *);
static char *visit(Sema *,Expr *);
static bool number_of(const Expr *e,int64_t *n) {
    bool minus=e && e->kind==EXPR_UNARY && e->op==TOK_MINUS; if (minus) e=operand((Expr *)e);
    if (!e || (e->kind!=EXPR_INT && (minus || e->kind!=EXPR_CHAR))) return false;
    *n=minus?-e->int_val:e->int_val; return true;
}
static bool as_pattern(Sema *s,Pattern *p,Expr *e,Item *c,int depth) {
    if (!e || depth>8) return false;
    int64_t n;
    if (e->kind==EXPR_IDENT || e->kind==EXPR_PATH) {
        Item *of=named_const(s,e,ename(e));
        if (of && of->kind==ITEM_CONST && of->init_expr) return as_pattern(s,p,of->init_expr,c?of:NULL,depth+1);
        if (e->path_len>1) { Item *en=FIND(enum,e->path_segs[e->path_len-2]); if (en && lookup_variant(en,ename(e)) && !lookup_variant(en,ename(e))->tuple_count) { p->kind=PAT_ENUM; p->name=en->name; p->variant=ename(e); return true; } }
    }
    if (e->kind==EXPR_UNARY && e->op==TOK_AMP) { Expr *of=operand(e); if (of && (of->kind==EXPR_ARRAY_LIT || of->kind==EXPR_METHOD_CALL)) return as_pattern(s,p,of,c,depth+1); }
    if (number_of(e,&n)) { p->kind=PAT_INT; p->int_val=n; return true; }
    if (e->kind==EXPR_BOOL) { p->kind=PAT_BOOL; p->bool_val=e->bool_val; return true; }
    Expr *text=e->kind==EXPR_METHOD_CALL && e->num_suffix && eq(e->num_suffix,"b")?e->callee:e;
    if (text->kind==EXPR_STR) { p->kind=PAT_STR; p->str_val=text->str_val; p->str_len=text->str_len; return true; }
    if (e->kind==EXPR_ARRAY_LIT || (e->kind==EXPR_TUPLE && e->arg_count)) {
        Pattern **parts=arena_alloc(s->a,sizeof(*parts)*(size_t)(e->arg_count+1)); bool all=true;
        for (int i=0;i<e->arg_count && all;i++) { parts[i]=arena_alloc(s->a,sizeof(Pattern)); *parts[i]=(Pattern){.span=p->span}; all=as_pattern(s,parts[i],e->args[i],NULL,depth+1); }
        if (all) { p->kind=e->kind==EXPR_TUPLE?PAT_TUPLE:PAT_SLICE; p->subpats=parts; p->sub_count=e->arg_count; return true; }
    }
    if (!c) return false;
    Expr *v=arena_alloc(s->a,sizeof(*v)); memset(v,0,sizeof(*v)); v->kind=EXPR_IDENT; v->str_val=c->name; v->names_item=true; v->span=p->span;
    p->kind=PAT_VALUE; p->value=v; return true;
}
/* The least or the greatest number of a type, as a pattern has it: the bits of an u64 where the type has no sign. */
static bool whole_limits(const char *t,int64_t *min,int64_t *max) {
    if (eq(t,"char")) { *min=0; *max=0x10ffff; return true; }
    if (!t || !integer(t)) return false;
    int bits=isdigit((unsigned char)t[1])?atoi(t+1):64; if (bits>64) return false;
    if (*t=='u') { *min=0; *max=(int64_t)(UINT64_MAX>>(64-bits)); }
    else { *max=(int64_t)(UINT64_MAX>>(65-bits)); *min=-*max-1; }
    return true;
}
/* `LOW..=HIGH`: what the constants are, where they are written out; else code generation works them out. */
static void range_ends(Sema *s,Pattern *p) {
    Expr **ends[]={&p->value,&p->value_end}; int64_t *to[]={&p->int_val,&p->range_end};
    for (int i=0;i<2;i++) {
        Expr *e=*ends[i]; Item *c=NULL;
        for (int deep=0;e && deep<8 && (e->kind==EXPR_IDENT || e->kind==EXPR_PATH);deep++) { c=named_const(s,e,ename(e)); if (!c || c->kind!=ITEM_CONST) break; e=c->init_expr; }
        int64_t min,max;
        if (e && !c && e->path_len==2 && (eq(ename(e),"MIN") || eq(ename(e),"MAX")) && whole_limits(e->path_segs[0],&min,&max)) { *to[i]=eq(ename(e),"MIN")?min:max; *ends[i]=NULL; continue; }
        if (e && number_of(e,to[i])) *ends[i]=NULL; else if (*ends[i]) visit(s,*ends[i]);
    }
}
/* A constant in a pattern stands for its value, as in Rust. */
static void constant_pattern(Sema *s,Pattern *p) {
    bool path=p->kind==PAT_ENUM && !p->sub_count && !p->field_names && !p->has_rest;
    if (p->kind==PAT_RANGE) { range_ends(s,p); return; }
    if (p->kind==PAT_VALUE && p->value && (p->value->kind==EXPR_IDENT || p->value->kind==EXPR_PATH)) {
        Item *c=named_const(s,p->value,ename(p->value)); if (c && c->kind==ITEM_CONST && c->init_expr) as_pattern(s,p,c->init_expr,c,0);
        return;
    }
    if (!path && !(p->kind==PAT_IDENT && !p->is_mut && !p->by_ref)) return;
    char *name=p->name,*segs[2]={p->name,p->variant};
    Expr at={.kind=EXPR_PATH,.span=p->span,.path_segs=segs,.path_len=2};
    bool two=path && p->variant && p->variant!=p->name;
    if (two) name=p->variant;
    if (!name) return;
    Found f=resolve(s,s->p->all_consts,s->p->const_count,two?&at:NULL,name);
    if (f.fits==1 && f.item->kind==ITEM_CONST && f.item->init_expr) as_pattern(s,p,f.item->init_expr,f.item,0);
}
static bool in_program(Sema *,const char *);
static bool library_type(const char *);
/* A type that generic.c found out, as the checks here write it; "_" where that has another name by now, as a `Receiver<T>` of one T has. */
static bool said_so(const TypeExpr *t) {
    while (t && (t->kind==TY_REF || (t->kind==TY_INFER && t->inner))) t=t->inner;
    if (!t || (t->kind!=TY_NAMED && t->kind!=TY_ARRAY && t->kind!=TY_SLICE && t->kind!=TY_TUPLE && t->kind!=TY_FN)) return false;
    if ((t->kind==TY_ARRAY || t->kind==TY_SLICE) && !said_so(t->inner)) return false;
    return t->kind!=TY_NAMED || !t->arg_count || (library_type(t->name) && !strstr(t->name,"__"));
}
static char *type_said(Sema *s,TypeExpr *t) { return said_so(t)?type(s,t):"_"; }
/* `full`: all of the type, where it is known; `t` leaves out what is in an Option or a tuple. */
static TypeExpr *found_out(TypeExpr *t) { while (t && t->kind==TY_INFER) t=t->inner; return t; }
static void pattern(Sema *s,Pattern *p,char *t,TypeExpr *full,bool matching,bool mut) {
    if (!p || !enter(s,p->span)) return;
    full=found_out(full);
    if (full && (!t || eq(t,"_"))) t=type_said(s,full);
    TypeExpr *inside=full; while (inside && inside->kind==TY_REF) inside=found_out(inside->inner);
    if (matching) constant_pattern(s,p);
    bool lent=t && !strncmp(t,"&mut ",5) && !shared_way(t);  /* seen through a `&mut`, each part is one as well */
    bool before=s->through_ref,mut_before=s->through_mut;
    if (t && *t=='&') { if (strncmp(t,"&mut ",5)) s->through_ref=true; else s->through_mut=true; }
    if (p->kind==PAT_OR) for (int i=0;i<p->sub_count;i++) pattern(s,p->subpats[i],t,full,matching,mut);
    else if (p->kind==PAT_REF) {
        char *in=eq(t,"&str")?t:deref(t);  /* a name of a loop over texts is said to be one text: `for &name in NAMES.iter()` */
        pattern(s,p->subpats[0],in,full && full->kind==TY_REF?full->inner:NULL,matching,mut);
    }
    else if (p->kind==PAT_REST) error(s,"CL3003",p->span,"`..` cannot stand here",NULL);
    else if (p->kind==PAT_AT) {
        if (matching && const_named(s,p->name)) error(s,"CL5001",p->span,"pattern binding shadows a constant",p->name);
        if (lent && names_below(p)) error(s,"CL4004",p->span,"`@` would name the same thing twice, and it could be changed through both names",p->name);
        bind(s,p->name,t,p->span,mut||p->is_mut);
        if (p->subpats[0]->kind!=PAT_REST) pattern(s,p->subpats[0],t,full,matching,mut);
    } else if (p->kind==PAT_SLICE) {
        char *held=deref(t); while (held && *held=='&') held=deref(held);
        char *each=element_of(s,held); int rests=0;
        if (lent && *each!='&') each=wrap(s,"&mut ",each,"");
        for (int i=0;i<p->sub_count;i++) {
            Pattern *part=p->subpats[i];
            if (part->kind==PAT_REST) rests++;
            else if (part->kind==PAT_AT && part->subpats[0]->kind==PAT_REST) {
                rests++;
                part->has_rest=lent || (t && *t=='&');  /* a part of what is lent, and no copy of it */
                bind(s,part->name,part->has_rest?*each && !eq(each,"_")?wrap(s,lent?"&mut [":"&[",lent?element_of(s,held):each,"]"):lent?"&mut [_]":"&Vec":held && *held=='['?wrap(s,"[",element_of(s,held),"]"):"_",part->span,false);
            } else pattern(s,part,each,NULL,matching,mut);
        }
        if (rests>1) error(s,"CL3003",p->span,"`..` can stand once in a pattern",NULL);
    } else {
        char *of=deref(t); while (of && *of=='&') of=deref(of);
        Item *en=FIND(enum,of);
        if (!en && p->variant && p->name && !eq(p->variant,p->name)) en=FIND(enum,p->name);  /* `E::V(..)` says it itself */
        EnumVariant *v=lookup_variant(en,variant(p));
        if ((p->kind==PAT_ENUM || p->kind==PAT_STRUCT) && !v) {
            const char *n=eq(variant(p),"Self") && s->self?s->self:variant(p);
            Item *it=FIND(struct,n);
            if (it) struct_pattern(s,p,it);
            else if (p->sub_count) {
                /* the variant of an enum that is not known by the type of what is matched */
                Item *owner=NULL,*x; int owners=0;
                EACH_WITH_CASE(i,x,variant(p)) {
                    if (lookup_variant(x,variant(p)) && (!p->variant?!library_case(p->name): !strcmp(p->name,last(x->name)) || eq(x->name,p->name))) owner=x,owners++;
                }
                if (owners==1) v=lookup_variant(owner,variant(p));
                else if (eq(variant(p),"Some") || eq(variant(p),"Ok") || eq(variant(p),"Err")) spread(s,p,1);
                else for (int i=0;i<p->sub_count;i++) if (p->subpats[i]->kind==PAT_REST) error(s,"CL3003",p->subpats[i]->span,"it is not known here how many parts `..` stands for; write `_` for each",variant(p));
            }
        }
        if (matching && !v && p->kind==PAT_ENUM && p->variant && p->variant!=p->name && !p->sub_count && !FIND(struct,variant(p))) {
            Item *cases=FIND(enum,last(p->name));
            if (cases?!lookup_variant(cases,variant(p)):in_program(s,p->name)) error(s,"CL3005",p->span,cases?"this enum has no such case":"undefined name",variant(p));
        }
        if (v && !p->field_names && v->tuple_count) spread(s,p,v->tuple_count);
        if (v && p->field_names) for (int i=0;i<p->sub_count;i++) {
            bool there=v->tuple_count && p->field_names[i] && *p->field_names[i]>='0' && *p->field_names[i]<='9';
            for (int j=0;j<v->struct_field_count;j++) there|=eq(v->struct_fields[j].name,p->field_names[i]);
            if (!there && p->field_names[i]) error(s,"CL3007",p->subpats[i]->span,"this case has no such field",p->field_names[i]);
        }
        if (v && p->field_names && !p->has_rest && p->sub_count<v->struct_field_count) error(s,"CL3007",p->span,"a field is missing from this pattern; write it, or `..`",variant(p));
        if (p->kind==PAT_IDENT || (p->kind==PAT_ENUM && !p->sub_count && !p->variant)) {
            if (matching && const_named(s,p->name)) {
                diag_add_with_suggestion(s->d,DIAG_ERROR,"CL5001",p->span,
                    "pattern binding shadows a constant", "This binds a fresh value, not a comparison. Use a guard to compare it.",
                    p->span,"matched_value","rename the binding, then compare it to the constant in a guard");
            }
            if (!v) bind(s,p->name,t,p->span,mut||p->is_mut);
            if (!v && s->env && eq(s->env->name,p->name)) { s->env->refers=s->through_ref; s->env->lent_mut=s->through_mut; }
        }
        Item *st=p->kind==PAT_STRUCT?FIND(struct,eq(variant(p),"Self") && s->self?s->self:variant(p)):NULL;
        if (p->kind==PAT_TUPLE && inside && inside->kind==TY_TUPLE) spread(s,p,inside->arg_count);
        for (int i=0;i<p->sub_count;i++) {
            char *sub="_"; TypeExpr *all=NULL;
            if (p->kind==PAT_TUPLE && inside && inside->kind==TY_TUPLE && i<inside->arg_count) all=inside->args[i];
            else if (!v && !st && !i && inside && inside->kind==TY_NAMED && (eq(inside->name,"Option") || eq(inside->name,"Result"))) { int at=eq(last(variant(p)),"Err"); if (at<inside->arg_count) all=inside->args[at]; }
            if (all) sub=type_said(s,all);
            if (v && i<v->tuple_count) sub=type(s,v->tuple_types[i]);
            if (v && p->field_names) for (int j=0;j<v->struct_field_count;j++)
                if (eq(v->struct_fields[j].name,p->field_names[i])) sub=type(s,v->struct_fields[j].type);
            if (st && p->field_names) for (int j=0;j<st->field_count;j++)
                if (eq(st->fields[j].name,p->field_names[i])) sub=type(s,st->fields[j].type);
            if (lent && (*sub!='&' || all)) sub=wrap(s,"&mut ",sub,"");  /* a `&str` in there is a `&mut &str` */
            pattern(s,p->subpats[i],sub,all,matching,mut);
        }
    }
    s->through_ref=before; s->through_mut=mut_before;
    s->depth--;
}
/* ---- exhaustiveness ----
 * Whether some value is matched by none of the rows: the usual way, column by column. A row is `width` patterns; NULL and a
 * name that is no variant match everything. What the type of a column can be is read off the patterns in it and, where it is
 * known, the declared type; what cannot be told counts as not covered, so a match is never accepted that can miss a value. */
typedef struct { Pattern ***rows; int count,cap; } Matrix;
typedef struct { Sema *s; long budget; char missing[96]; struct { const char *name; TypeExpr *of; } full[256]; int fulls; } Cover;  /* `full`: the whole type behind some of the names */
static char *column(Cover *c,TypeExpr *t) {
    while (t && (t->kind==TY_REF || t->kind==TY_INFER)) t=t->inner;
    char *n=arena_strdup(c->s->a,t?type(c->s,t):"_"); if (!n) n=arena_strdup(c->s->a,"_");
    if (t && (t->arg_count || t->inner) && c->fulls<(int)(sizeof c->full/sizeof *c->full)) { c->full[c->fulls].name=n; c->full[c->fulls++].of=t; }
    return n;
}
static TypeExpr *full_column(Cover *c,const char *t) { for (int i=0;i<c->fulls;i++) if (c->full[i].name==t) return c->full[i].of; return NULL; }
static void add_row(Cover *c,Matrix *m,Pattern **row) {
    if (m->count==m->cap) {
        int cap=m->cap?m->cap*2:8; Pattern ***rows=arena_alloc(c->s->a,sizeof(*rows)*(size_t)cap);
        if (m->count) memcpy(rows,m->rows,sizeof(*rows)*(size_t)m->count);
        m->rows=rows; m->cap=cap;
    }
    m->rows[m->count++]=row;
}
/* A row without `|`, `@` and `&` in its first column. */
static void add_flat(Cover *c,Matrix *m,Pattern **row,int width) {
    Pattern *p=width?row[0]:NULL;
    if (p && (p->kind==PAT_OR || p->kind==PAT_AT || p->kind==PAT_REF)) {
        for (int i=0;i<p->sub_count && --c->budget>0;i++) {
            Pattern **one=arena_alloc(c->s->a,sizeof(*one)*(size_t)width); memcpy(one,row,sizeof(*one)*(size_t)width);
            one[0]=p->subpats[i]->kind==PAT_REST?NULL:p->subpats[i];
            add_flat(c,m,one,width);
        }
        return;
    }
    add_row(c,m,row);
}
static bool variant_somewhere(Sema *s,const char *name) {
    Item *it; EACH_WITH_CASE(i,it,name) { EnumVariant *v=lookup_variant(it,name); if (v && !v->tuple_count && !v->struct_field_count) return true; }
    return eq(name,"None");
}
typedef enum { C_NONE, C_BOOL, C_OPTION, C_RESULT, C_ENUM, C_ONE, C_SLICE, C_WHOLE, C_OPEN, C_SAID } Shape;
/* The errors of tokio's channels are texts here, and are matched by the names that they have there: how many a type has. */
static int said_by(Pattern *p,const char **names) {
    const char *of=p->kind==PAT_ENUM && p->variant && p->name?p->name:NULL,*type=of?last(of):NULL; int n=0;
    if (!type || (!eq(type,"RecvError") && !eq(type,"TryRecvError"))) return 0;
    if (eq(type,"TryRecvError")) names[n++]="Empty";
    names[n++]=strstr(of,"mpsc") || eq(last(p->variant),"Disconnected")?"Disconnected":"Closed";
    if (eq(type,"RecvError") || strstr(of,"broadcast") || eq(last(p->variant),"Lagged")) names[n++]="Lagged";
    return n;
}
/* How many rows the matrix of one constructor has, and whether all values of it are covered. `parts` new columns come first. */
static bool covered(Cover *c,Matrix *m,char **types,int width);
static bool under(Cover *c,Matrix *m,char **types,int width,int parts,char **part_types,const char *ctor,int field_count,char **fields,int slice) {
    Matrix next={0};
    for (int i=0;i<m->count && --c->budget>0;i++) {
        Pattern **row=m->rows[i],*p=row[0];
        bool wild=!p || p->kind==PAT_WILDCARD || (p->kind==PAT_IDENT && !(ctor && eq(p->name,ctor)));
        if (!wild && slice<0 && ctor && !eq(p->kind==PAT_BOOL?(p->bool_val?"true":"false"):last(variant(p)),ctor) && p->kind!=PAT_TUPLE && p->kind!=PAT_STRUCT) continue;
        c->budget-=8;
        Pattern **to=arena_alloc(c->s->a,sizeof(*to)*(size_t)(parts+width));
        memset(to,0,sizeof(*to)*(size_t)(parts+width));
        if (!wild && slice>=0) {
            int rest=-1;
            for (int k=0;k<p->sub_count;k++) if (p->subpats[k]->kind==PAT_REST || (p->subpats[k]->kind==PAT_AT && p->subpats[k]->subpats[0]->kind==PAT_REST)) rest=k;
            if (rest<0?p->sub_count!=slice:p->sub_count-1>slice) continue;
            int after=rest<0?0:p->sub_count-rest-1;
            for (int k=0;k<(rest<0?p->sub_count:rest);k++) to[k]=p->subpats[k];
            for (int k=0;k<after;k++) to[slice-after+k]=p->subpats[rest+1+k];
        } else if (!wild) {
            for (int k=0;k<p->sub_count;k++) {
                int at=k;
                if (p->field_names && fields) { at=-1; for (int f=0;f<field_count;f++) if (eq(fields[f],p->field_names[k])) at=f; }
                if (at>=0 && at<parts) to[at]=p->subpats[k];
            }
        }
        memcpy(to+parts,row+1,sizeof(*to)*(size_t)(width-1));
        add_flat(c,&next,to,parts+width-1);
    }
    char **next_types=arena_alloc(c->s->a,sizeof(*next_types)*(size_t)(parts+width));
    for (int i=0;i<parts;i++) next_types[i]=part_types && part_types[i]?part_types[i]:"_";
    memcpy(next_types+parts,types+1,sizeof(*types)*(size_t)(width-1));
    return covered(c,&next,next_types,parts+width-1);
}
/* Whole numbers and characters: between two places where a pattern begins or ends, all of them are matched by the same rows. */
static int by_size(const void *a,const void *b) { uint64_t x=*(const uint64_t *)a,y=*(const uint64_t *)b; return x<y?-1:x>y; }
static bool in_reach_of(const Pattern *p,uint64_t flip,uint64_t least,uint64_t most,uint64_t *lo,uint64_t *hi) {
    if (p->value || p->value_end) return false;  /* not known here */
    *lo=p->kind==PAT_RANGE && p->from_open?least:(uint64_t)p->int_val^flip;
    *hi=p->kind==PAT_INT?*lo:p->to_open?most:(uint64_t)p->range_end^flip;
    if (p->kind==PAT_RANGE && !p->to_open && !p->range_inclusive) { if (*hi==least) return false; --*hi; }
    return *lo<=*hi;
}
static bool whole_covered(Cover *c,Matrix *m,char **types,int width,const char *t) {
    Sema *s=c->s; int64_t min=0,max=0; whole_limits(t,&min,&max);
    uint64_t flip=*t=='i'?1ull<<63:0,least=(uint64_t)min^flip,most=(uint64_t)max^flip,lo,hi;
    uint64_t *from=arena_alloc(s->a,sizeof(*from)*(size_t)(2*m->count+3)); int n=0;
    from[n++]=least; if (eq(t,"char")) { from[n++]=0xd800; from[n++]=0xe000; }
    for (int i=0;i<m->count;i++) {
        Pattern *p=m->rows[i][0]; if (!p || (p->kind!=PAT_INT && p->kind!=PAT_RANGE) || !in_reach_of(p,flip,least,most,&lo,&hi)) continue;
        from[n++]=lo; if (hi<most) from[n++]=hi+1;
    }
    qsort(from,(size_t)n,sizeof(*from),by_size);
    for (int k=0;k<n;k++) {
        if ((k && from[k]==from[k-1]) || from[k]>most || (eq(t,"char") && from[k]>=0xd800 && from[k]<0xe000)) continue;
        if ((c->budget-=m->count)<=0) return false;
        Matrix rest={0};
        for (int i=0;i<m->count;i++) {
            Pattern *p=m->rows[i][0]; bool number=p && (p->kind==PAT_INT || p->kind==PAT_RANGE);
            if (number?in_reach_of(p,flip,least,most,&lo,&hi) && lo<=from[k] && from[k]<=hi:!p || p->kind==PAT_WILDCARD || p->kind==PAT_IDENT) add_flat(c,&rest,m->rows[i]+1,width-1);
        }
        if (covered(c,&rest,types+1,width-1)) continue;
        if (!*c->missing && !eq(t,"char")) snprintf(c->missing,sizeof(c->missing),flip?"%lld":"%llu",(long long)(from[k]^flip));
        return false;
    }
    return true;
}
static bool covered(Cover *c,Matrix *m,char **types,int width) {
    Sema *s=c->s;
    if (--c->budget<=0) return false;
    if (!width) return m->count>0;
    if (!m->count) return false;
    for (int i=0;i<m->count;i++) {  /* a row of nothing but `_` */
        int k=0; while (k<width && (!m->rows[i][k] || m->rows[i][k]->kind==PAT_WILDCARD)) k++;
        if (k==width) return true;
    }
    char *t=types[0]; TypeExpr *whole=full_column(c,t); while (t && *t=='&') t=deref(t);
    Item *en=FIND(enum,t),*st=NULL;
    Shape shape=C_NONE; int tuple=-1,longest=0,said=0; const char *says[3];
    if (eq(t,"bool")) shape=C_BOOL;
    else if (eq(t,"Option")) shape=C_OPTION;
    else if (eq(t,"Result")) shape=C_RESULT;
    else if (en) shape=C_ENUM;
    /* what the patterns themselves say */
    for (int i=0;i<m->count;i++) {
        Pattern *p=m->rows[i][0];
        if (!p || p->kind==PAT_WILDCARD) continue;
        if (p->kind==PAT_BOOL) shape=C_BOOL;
        else if (p->kind==PAT_TUPLE) { shape=C_ONE; if (p->sub_count>tuple) tuple=p->sub_count; }
        else if (p->kind==PAT_STRUCT) { shape=C_ONE; st=FIND(struct,eq(variant(p),"Self") && s->self?s->self:variant(p)); }
        else if (p->kind==PAT_SLICE) { shape=C_SLICE; if (p->sub_count>longest) longest=p->sub_count; }
        else if (p->kind==PAT_INT || p->kind==PAT_STR || p->kind==PAT_RANGE || p->kind==PAT_VALUE) { int64_t a,b; if (shape==C_NONE) shape=p->kind!=PAT_STR && whole_limits(t,&a,&b)?C_WHOLE:C_OPEN; }
        else if ((p->kind==PAT_ENUM || p->kind==PAT_IDENT) && shape==C_NONE) {
            const char *n=last(variant(p));
            Item *owner=NULL; int owners=0;
            for (int k=0;p->kind==PAT_ENUM && k<s->p->enum_count;k++) {
                Item *x=s->p->all_enums[k];
                if (lookup_variant(x,n) && (!p->variant?!library_case(n): eq(x->name,p->name) || eq(last(x->name),p->name))) owner=x,owners++;
            }
            if (owners==1) en=owner,shape=C_ENUM;
            else if (p->kind==PAT_ENUM && !owners && (eq(n,"Some") || eq(n,"None"))) shape=C_OPTION;
            else if (p->kind==PAT_ENUM && !owners && (eq(n,"Ok") || eq(n,"Err"))) shape=C_RESULT;
            else if (p->kind==PAT_ENUM && !owners && (said=said_by(p,says))) shape=C_SAID;
            else if (p->kind==PAT_ENUM) shape=C_OPEN;
        }
    }
    /* A name is a variant where the type has one of that name. Where the type is not known, a name that is a variant somewhere
     * does not count as one that matches everything. */
    Matrix flat={0};
    for (int i=0;i<m->count;i++) {
        Pattern *p=m->rows[i][0];
        bool named=p && p->kind==PAT_IDENT && (en?lookup_variant(en,p->name)!=NULL:shape==C_OPTION?eq(p->name,"None"):
                   (eq(t,"_") || shape==C_OPEN) && variant_somewhere(s,p->name));
        if (named) {
            Pattern *v=arena_alloc(s->a,sizeof(*v)); *v=*p; v->kind=PAT_ENUM; v->variant=p->name;
            Pattern **row=arena_alloc(s->a,sizeof(*row)*(size_t)width); memcpy(row,m->rows[i],sizeof(*row)*(size_t)width);
            row[0]=v; add_row(c,&flat,row);
        } else add_row(c,&flat,m->rows[i]);
    }
    m=&flat;
    bool all=false;
    if (shape==C_BOOL || shape==C_OPTION || shape==C_RESULT || shape==C_ENUM || shape==C_SAID) {
        int count=shape==C_ENUM?en->variant_count:shape==C_SAID?said:2; all=true;
        for (int i=0;i<count;i++) {
            const char *v=shape==C_ENUM?en->variants[i].name:shape==C_SAID?says[i]:shape==C_BOOL?(i?"true":"false"):shape==C_OPTION?(i?"Some":"None"):(i?"Ok":"Err");
            bool there=false;
            for (int k=0;k<m->count;k++) {
                Pattern *p=m->rows[k][0];
                if (p && p->kind==PAT_BOOL) there|=eq(p->bool_val?"true":"false",v);
                else if (p && p->kind==PAT_ENUM) there|=eq(last(variant(p)),v);
            }
            if (!there) { all=false; if (!*c->missing) snprintf(c->missing,sizeof(c->missing),"%s",v); }
        }
        if (all) {
            for (int i=0;i<count;i++) {
                const char *v=shape==C_ENUM?en->variants[i].name:shape==C_SAID?says[i]:shape==C_BOOL?(i?"true":"false"):shape==C_OPTION?(i?"Some":"None"):(i?"Ok":"Err");
                EnumVariant *ev=shape==C_ENUM?&en->variants[i]:NULL;
                int parts=ev?ev->tuple_count+ev->struct_field_count:shape==C_BOOL || (shape==C_OPTION && !i) || (shape==C_SAID && !eq(v,"Lagged"))?0:1;
                char **part_types=arena_alloc(s->a,sizeof(*part_types)*(size_t)(parts+1)),**fields=NULL;
                if (ev && ev->struct_field_count) fields=arena_alloc(s->a,sizeof(*fields)*(size_t)parts);
                for (int k=0;k<parts;k++) {
                    part_types[k]=!ev && whole && whole->kind==TY_NAMED && whole->arg_count>(shape==C_RESULT?!i:0)?column(c,whole->args[shape==C_RESULT?!i:0]):"_";
                    if (ev && k<ev->tuple_count) part_types[k]=column(c,ev->tuple_types[k]);
                    else if (ev) { fields[k]=ev->struct_fields[k-ev->tuple_count].name; part_types[k]=type(s,ev->struct_fields[k-ev->tuple_count].type); }
                }
                if (!under(c,m,types,width,parts,part_types,v,parts,fields,-1)) { if (!*c->missing) snprintf(c->missing,sizeof(c->missing),"%s(..)",v); return false; }
            }
            return true;
        }
    } else if (shape==C_ONE) {
        int parts=st?st->field_count:tuple;
        char **part_types=arena_alloc(s->a,sizeof(*part_types)*(size_t)(parts+1)),**fields=arena_alloc(s->a,sizeof(*fields)*(size_t)(parts+1));
        for (int k=0;k<parts;k++) { fields[k]=st?st->fields[k].name:NULL; part_types[k]=st?column(c,st->fields[k].type):whole && whole->kind==TY_TUPLE && k<whole->arg_count?column(c,whole->args[k]):"_"; }
        return under(c,m,types,width,parts,part_types,NULL,parts,st?fields:NULL,-1);
    } else if (shape==C_SLICE) {
        /* every length up to one more than the longest pattern: longer ones are matched by the same rows as that one */
        char *each=element_of(s,t),*semi=t && *t=='['?t+1+strlen(each):NULL;  /* the `;` of `[T;3]`, and not one inside T */
        int from=0,to=longest+1;
        if (semi && *semi==';' && isdigit((unsigned char)semi[1])) { from=atoi(semi+1); from=to=from>longest?longest+1:from; }  /* what is between the first and the last ones is in no pattern */
        for (int n=from;n<=to;n++) {
            if (n>1000) return false;
            char **part_types=arena_alloc(s->a,sizeof(*part_types)*(size_t)(n+1));
            for (int k=0;k<n;k++) part_types[k]=each;
            if (!under(c,m,types,width,n,part_types,NULL,n,NULL,n)) { if (!*c->missing) snprintf(c->missing,sizeof(c->missing),"a slice of %d",n); return false; }
        }
        return true;
    }
    else if (shape==C_WHOLE) return whole_covered(c,m,types,width,t);
    /* Not all constructors are there: the rows that match anything here have to cover the rest. */
    Matrix rest={0};
    for (int i=0;i<m->count;i++) {
        Pattern *p=m->rows[i][0];
        if (!p || p->kind==PAT_WILDCARD || p->kind==PAT_IDENT) add_flat(c,&rest,m->rows[i]+1,width-1);
    }
    return covered(c,&rest,types+1,width-1);
}
/* Whether these patterns, without the guarded ones, cover every value of the type. */
static bool covers(Sema *s,Pattern **pats,int count,char *t,TypeExpr *whole,char *missing,size_t size) {
    Cover c={.s=s,.budget=2000000}; Matrix m={0};
    for (int i=0;i<count;i++) {
        Pattern **row=arena_alloc(s->a,sizeof(*row)); row[0]=pats[i];
        add_flat(&c,&m,row,1);
    }
    whole=found_out(whole); char *types[1]={t?t:"_"}; if (whole) { char *full=column(&c,whole),*bare=types[0]; while (bare && *bare=='&') bare=deref(bare); if (eq(full,bare) || (eq(bare,"_") && (whole->kind==TY_TUPLE || whole->kind==TY_ARRAY))) types[0]=full; }
    bool all=covered(&c,&m,types,1);
    if (missing) snprintf(missing,size,"%s",c.budget<=0?"the patterns are too many to check; add `_`":*c.missing?c.missing:"_");
    return all;
}
/* The whole type of what is matched, as far as it can be told here. */
static TypeExpr *matched(Sema *s,Expr *e) {
    if (!e) return NULL;
    if (e->known) return e->known;
    if (e->kind==EXPR_UNARY && e->op==TOK_AMP) return matched(s,operand(e));
    if (e->kind==EXPR_IDENT && !e->names_item) { for (Binding *b=s->env;b;b=b->next) if (eq(b->name,ename(e))) return b->full; return NULL; }
    if (e->kind!=EXPR_TUPLE || !e->arg_count) return NULL;
    TypeExpr *t=arena_alloc(s->a,sizeof(*t)); memset(t,0,sizeof(*t)); t->kind=TY_TUPLE; t->span=e->span;
    t->args=arena_alloc(s->a,sizeof(*t->args)*(size_t)e->arg_count); t->arg_count=e->arg_count;
    for (int i=0;i<e->arg_count;i++) if (!(t->args[i]=matched(s,e->args[i]))) {
        TypeExpr *one=t->args[i]=arena_alloc(s->a,sizeof(*one)); memset(one,0,sizeof(*one)); one->span=e->span;
        char *n=e->args[i]->resolved_type; while (n && *n=='&') n=deref(n);
        one->kind=n && (integer(n) || eq(n,"char") || eq(n,"bool"))?TY_NAMED:TY_INFER; one->name=one->kind==TY_NAMED?n:NULL;
    }
    return t;
}
static void exhaustive(Sema *s,Expr *e,char *t) {
    if (s->too_deep) return;
    if (!e->arm_count) { error(s,"CL3011",e->span,"empty match expression",NULL); return; }
    Pattern **pats=arena_alloc(s->a,sizeof(*pats)*(size_t)e->arm_count); int count=0;
    for (int j=0;j<e->arm_count;j++) if (e->arms[j].pat && !e->arms[j].guard) pats[count++]=e->arms[j].pat;
    char missing[96];
    if (!covers(s,pats,count,t,matched(s,e->cond?e->cond:e->lhs),missing,sizeof(missing))) error(s,"CL3004",e->span,"non-exhaustive match; missing case",arena_strdup(s->a,missing));
}
/* ---- which function or constant a path names ---- */
static const char *qualifier(Expr *e) { return e && e->path_len>1 ? e->path_segs[e->path_len-2] : NULL; }
static bool std_path(Expr *e) {
    return e && ((e->path_len>1 && eq(e->path_segs[0],"std")) || (e->str_val && !strncmp(e->str_val,"std::",5)));
}
/* Modules of the standard library, which may be written without the std:: prefix. */
bool clack_std_module(const char *n) {
    static const char *const mods[]={"fs","path","env","process","io","http","net","thread","sync","term","ipc","json","crypto",
        "sha256","encoding","hex","base64","time","math","ml","gpu","float","regex","unicode","task",NULL};
    for (int i=0;mods[i];i++) if (eq(n,mods[i])) return true;
    return false;
}
/* Later stages find an item by its name alone, so those that share one get distinct names here: the module path joins the
 * name. A function in a module named like a standard one is always renamed, or the library's would win. */
static void unique_among(Sema *s,Item **items,int n,Item **others,int other_n) {
    const char **own=arena_alloc(s->a,sizeof(*own)*(size_t)(n+1)),**theirs=arena_alloc(s->a,sizeof(*theirs)*(size_t)(other_n+1));
    for (int i=0;i<n;i++) own[i]=items[i]->is_method?NULL:items[i]->source_name;
    for (int i=0;i<other_n;i++) theirs[i]=others[i]->source_name;
    NameIndex mine=by_name(s->a,own,n),other=by_name(s->a,theirs,other_n);
    for (int i=0;i<n;i++) {
        Item *f=items[i];
        if (f->is_method || (f->is_extern_c && !f->body)) continue;
        const char *module=f->module?f->module:"root";
        bool shared=f->kind==ITEM_FN && f->module && clack_std_module(last(module));
        int first=f->module?clack_named(&mine,f->source_name):-1;
        shared|=first>=0 && (first!=i || mine.next[i]>=0);
        shared|=clack_named(&other,f->source_name)>=0;
        if (!shared) continue;
        size_t size=strlen(module)+strlen(f->source_name)+24;
        char *flat=arena_alloc(s->a,size),*unique=arena_alloc(s->a,size),*to=flat;
        for (const char *m=module;*m;m++) { if (*m==':') { *to++='_'; m++; } else *to++=*m; }
        *to=0;
        snprintf(unique,size,"%s__%s",flat,f->source_name);
        for (int k=2;find(items,n,unique) || find(others,other_n,unique);k++) snprintf(unique,size,"%s__%s_%d",flat,f->source_name,k);
        f->name=unique;
    }
}
static void unique_names(Sema *s) {
    SemaProgram *p=s->p;
    unique_among(s,p->all_fns,p->fn_count,p->all_extern_fns,p->extern_fn_count);
    unique_among(s,p->all_consts,p->const_count,NULL,0);
    for (int i=0;i<p->fn_count;i++) for (int j=0;j<i;j++) {
        Item *f=p->all_fns[i],*g=p->all_fns[j];
        if (f->is_no_mangle && g->is_no_mangle && f->body && g->body && eq(f->c_name,g->c_name)) duplicate(s,f->span,f->c_name);
    }
}
static void fit(Found *r,Item *it) { if (it!=r->item) { r->item=it; r->fits++; } }
/* The `use`s of each module, and of each file, in the order they are written in. */
typedef struct Uses { int count; size_t mask; struct Group { const char *module; int file; Item **all; int n,cap; } *modules,*files; } Uses;
static struct Group *group_of(Uses *u,const char *module,int file) {
    struct Group *all=file>=0?u->files:u->modules; size_t at=(file>=0?(size_t)file*2654435761u:hash_of(module?module:""))&u->mask;
    while (all[at].all && (file>=0?all[at].file!=file:!same_module(all[at].module,module))) at=(at+1)&u->mask;
    return &all[at];
}
static Item **uses_in(Sema *s,const char *module,int file,int *n) {
    SemaProgram *p=s->p; Uses *u=s->uses;
    if (!u || u->count!=p->use_count) {
        size_t size=64; while (size<(size_t)p->use_count*2) size*=2;
        u=arena_alloc(s->a,sizeof(*u)); *u=(Uses){p->use_count,size-1,arena_alloc(s->a,size*sizeof(struct Group)),arena_alloc(s->a,size*sizeof(struct Group))};
        memset(u->modules,0,size*sizeof(struct Group)); memset(u->files,0,size*sizeof(struct Group)); s->uses=u;
        for (int i=0;i<p->use_count;i++) for (int k=0;k<2;k++) {
            Item *it=p->all_uses[i]; int in=k?home(s,it->span.file_id):-1; if (k && in<0) continue;
            struct Group *g=group_of(u,it->module,in); g->module=it->module; g->file=in;
            if (g->n==g->cap) { Item **more=arena_alloc(s->a,sizeof(*more)*(size_t)(g->cap?g->cap*2:8)); if (g->n) memcpy(more,g->all,sizeof(*more)*(size_t)g->n); g->all=more; g->cap=g->cap?g->cap*2:8; }
            g->all[g->n++]=it;
        }
    }
    struct Group *g=group_of(u,module,file); *n=g->n; return g->all;
}
/* The names that a list of items has, by hash, and those that `use`s bring in: whether a name is there at all is asked of every call. */
typedef struct Index { Item **items; int n,uses; size_t mask; Item **by_name; const char **said; struct Same { Item *it; struct Same *next,*last; } **same; struct Index *next; } Index;
static size_t said_at(const Index *x,const char *n) { size_t at=hash_of(n)&x->mask; while (x->said[at] && !eq(x->said[at],n)) at=(at+1)&x->mask; return at; }
static void say(Index *x,const char *n) { if (n) x->said[said_at(x,n)]=n; }
static Index *index_of(Sema *s,Item **items,int n) {
    for (Index *x=s->indexes;x;x=x->next) if (x->items==items && x->n==n && x->uses==s->p->use_count) return x;
    size_t size=64; while (size<(size_t)(n+s->p->use_count)*2) size*=2;
    Index *x=arena_alloc(s->a,sizeof(*x)); *x=(Index){items,n,s->p->use_count,size-1,arena_alloc(s->a,size*sizeof(Item*)),arena_alloc(s->a,size*sizeof(char*)),arena_alloc(s->a,size*sizeof(struct Same*)),s->indexes};
    memset(x->by_name,0,size*sizeof(Item*)); memset(x->said,0,size*sizeof(char*)); memset(x->same,0,size*sizeof(struct Same*)); s->indexes=x;
    for (int i=0;i<n;i++) if (!items[i]->is_method) {
        say(x,items[i]->source_name);
        if (items[i]->source_name) {
            struct Same *one=arena_alloc(s->a,sizeof(*one)),**first=&x->same[said_at(x,items[i]->source_name)]; *one=(struct Same){items[i],NULL,one};
            if (*first) { (*first)->last->next=one; (*first)->last=one; } else *first=one;
        }
        if (!items[i]->name) continue;
        size_t at=hash_of(items[i]->name)&x->mask; while (x->by_name[at] && !eq(x->by_name[at]->name,items[i]->name)) at=(at+1)&x->mask;
        if (!x->by_name[at]) x->by_name[at]=items[i];
    }
    for (int i=0;i<s->p->use_count;i++) say(x,s->p->all_uses[i]->name);
    return x;
}
static Item *in_module(Item **items,int n,const char *module,const char *name) {
    for (int i=0;i<n;i++) if (!items[i]->is_method && eq(items[i]->source_name,name) && same_module(items[i]->module,module)) return items[i];
    return NULL;
}
/* Takes `crate::`, `self::`, `super::` or the name of a package off a path. True if there was one: the rest then starts at
 * *base exactly. A module of that name nearby goes before the package. */
static bool is_module(Sema *s,const char *path);
static bool anchored(Sema *s,const char *here,const char **path,const char **base) {
    const char *p=*path; *base=root_of(s,here);
    if (!strncmp(p,"crate::",7)) { *path=p+7; return true; }
    bool found=false; *base=here;
    if (!strncmp(p,"self::",6)) { p+=6; found=true; }
    while (!strncmp(p,"super::",7)) {
        const char *up=*base,*cut=up?strrchr(up,':'):NULL;
        *base=cut?arena_strndup(s->a,up,(size_t)(cut-1-up)):NULL;
        p+=7; found=true;
    }
    *path=p;
    if (!found && s->packages) {
        size_t first=strcspn(p,":");
        const Package *me=&s->packages->v[package_of(s,here)];
        for (int i=0;i<me->use_count;i++) {
            if (strlen(me->uses[i].alias)!=first || strncmp(me->uses[i].alias,p,first) || is_module(s,join_path(s,here,me->uses[i].alias))) continue;
            *base=s->packages->v[me->uses[i].to].mount; *path=p[first]?p+first+2:p+first;
            return true;
        }
    }
    return found;
}
/* The item a whole path names, starting from `base`. */
static Item *at_path(Sema *s,Item **items,int n,const char *base,const char *path) {
    const char *name=last(path);
    size_t prefix=(size_t)(name-path);
    const char *module=join_path(s,base,prefix>=2?arena_strndup(s->a,path,prefix-2):NULL);
    if (!(s->fn || s->settled) || !n) {
        const Lookup *x=items==s->types?s->called:NULL; if (!x || x->items!=items || x->n!=n) return in_module(items,n,module,name);
        const char *place=join_path(s,module,name);
        for (int i=place?clack_named(&x->place,place):-1;i>=0;i=x->place.next[i]) if (!items[i]->is_method && eq(items[i]->source_name,name) && same_module(items[i]->module,module)) return items[i];
        return NULL;
    }
    Index *x=index_of(s,items,n); for (struct Same *one=x->same[said_at(x,name)];one;one=one->next) if (same_module(one->it->module,module)) return one->it;
    return NULL;
}
static bool is_module(Sema *s,const char *path) {
    if (!path || !*path) return true;
    for (int i=0;i<s->mod_count;i++) if (eq(s->mods[i],path)) return true;
    return false;
}
/* The module that `path` names in the module `base`, by way of the `use`s there if need be. False when there is none. */
static bool module_at(Sema *s,const char *base,const char *path,int hops,char **found) {
    if (eq(path,"crate")) { *found=(char *)root_of(s,base); return true; }
    if (eq(path,"self")) { *found=(char *)base; return true; }
    size_t up=strlen(path);
    if (eq(path,"super") || (up>7 && eq(path+up-7,"::super"))) {  /* the module itself, not something in it */
        const char *in=base; if (up>5 && !module_at(s,base,arena_strndup(s->a,path,up-7),hops,found)) return false;
        if (up>5) in=*found;
        const char *cut=in?strrchr(in,':'):NULL; *found=cut?arena_strndup(s->a,in,(size_t)(cut-1-in)):NULL; return true;
    }
    const char *start,*rest=path;
    bool fixed=anchored(s,base,&rest,&start);
    *found=join_path(s,start,rest);
    if (is_module(s,*found)) return true;
    const char *colon=strstr(rest,"::");
    size_t first=colon?(size_t)(colon-rest):strlen(rest);
    int count=0; Item **uses=hops?uses_in(s,start,-1,&count):NULL;
    for (int i=0;i<count;i++) {
        Item *u=uses[i];
        if (strlen(u->name)==first && !strncmp(u->name,rest,first) && !eq(last(u->use_path),"*") &&
            module_at(s,start,join_path(s,u->use_path,colon?colon+2:NULL),hops-1,found)) return true;
    }
    if (fixed) return false;
    *found=join_path(s,root_of(s,base),rest);
    return is_module(s,*found);
}
typedef struct Walk { const char *module,*path; struct Walk *next; } Walk;
typedef struct Via { Item *use; const struct Via *next; } Via;
/* What `path` names in the module `base`: an item there, or else what a `use` in that module brings in (`use a::b;`,
 * `use a::b::name as c;`, `use a::b::*;`), followed from module to module. A `use` that says the name wins over a `*`; two
 * that lead to different items leave it ambiguous. `seen` ends circles, and so does `via`: no `use` is its own source. */
static Found walk(Sema *s,Item **items,int n,const char *base,const char *path,Walk **seen,const Via *via) {
    Found r={0};
    for (Walk *w=*seen;w;w=w->next) if (same_module(w->module,base) && eq(w->path,path)) return r;
    Walk *step=arena_alloc(s->a,sizeof(*step)); *step=(Walk){base,path,*seen}; *seen=step;
    Item *it=at_path(s,items,n,base,path);
    if (it) return (Found){it,1,2};
    const char *colon=strstr(path,"::");
    size_t first=colon?(size_t)(colon-path):strlen(path);
    int count; Item **uses=uses_in(s,base,-1,&count);
    for (int star=0;star<2 && !r.fits;star++) for (int i=0;i<count;i++) {
        Item *u=uses[i];
        const char *from=u->use_path,*tail=last(from),*start;
        if (eq(tail,"*")!=(star==1)) continue;
        Found f={0};
        if (star) {
            char *module;
            if (tail>=from+2 && module_at(s,base,arena_strndup(s->a,from,(size_t)(tail-from-2)),8,&module)) f=walk(s,items,n,module,path,seen,via);
        } else {
            if (strlen(u->name)!=first || strncmp(u->name,path,first)) continue;
            bool busy=false;
            for (const Via *v=via;v;v=v->next) busy|=v->use==u;
            if (busy) continue;
            Via now={u,via};
            const char *rest=join_path(s,from,colon?colon+2:NULL);
            bool fixed=anchored(s,base,&rest,&start);
            f=walk(s,items,n,start,rest,seen,&now);
            if (!f.fits && !fixed) f=walk(s,items,n,root_of(s,base),rest,seen,&now);
        }
        if (f.fits) fit(&r,f.item);
        if (f.fits>1) r.fits+=f.fits;
        if (r.fits) r.near=star?1:2;
    }
    if (!r.fits && colon) r=walk(s,items,n,join_path(s,base,arena_strndup(s->a,path,first)),colon+2,seen,via);
    return r;
}
/* The items with this name in the source, in their order: by the index where there is one. */
static Item *next_called(Item **items,int n,int *i,const Index *x,struct Same **at,const char *name) {
    if (x) { struct Same *one=*at; if (!one) return NULL; *at=one->next; return one->it; }
    while (++*i<n) if (!items[*i]->is_method && eq(items[*i]->source_name,name)) return items[*i];
    return NULL;
}
#define EACH_CALLED(i,one,name) struct Same *same_=index?index->same[said_at(index,name)]:NULL; int i=-1; for (Item *one;(one=next_called(items,n,&i,index,&same_,name));)
static Found look_up(Sema *s,Item **items,int n,Expr *e,const char *name) {
    Found r={0};
    Walk *seen=NULL;
    const char *here=s->fn?s->fn->module:s->mod_name,*base,*path=name;
    Index *index=(s->fn || s->settled) && name && n?index_of(s,items,n):NULL;
    if (e && e->names_item) {
        if (index) { size_t at=hash_of(name)&index->mask; while (index->by_name[at] && !eq(index->by_name[at]->name,name)) at=(at+1)&index->mask; return index->by_name[at]?(Found){index->by_name[at],1,2}:r; }
        for (int i=0;i<n;i++) if (!items[i]->is_method && eq(items[i]->name,name)) return (Found){items[i],1,2};
        return r;
    }
    if (index && !index->said[said_at(index,name)]) return r;
    /* Most names are of a type or of the library: no item has it, and no `use` gives it to one. */
    bool possible=index!=NULL;
    for (int i=0;i<n && !possible;i++) possible=!items[i]->is_method && eq(items[i]->source_name,name);
    for (int i=0;i<s->p->use_count && !possible;i++) possible=eq(s->p->all_uses[i]->name,name) && !eq(last(s->p->all_uses[i]->use_path),name);
    if (!possible) return r;
    if (e && e->path_len>1) {
        char *whole=NULL;
        for (int i=0;i<e->path_len;i++) whole=join_path(s,whole,e->path_segs[i]);
        path=whole;
    }
    bool fixed=anchored(s,here,&path,&base);
    r=walk(s,items,n,fixed?base:here,path,&seen,NULL);
    if (r.fits || fixed) return r;
    int mine=package_of(s,here);
    if (!strstr(path,"::")) {
        EACH_CALLED(i,one,name) if (one->package==mine) fit(&r,one);
        return r;
    }
    r=walk(s,items,n,root_of(s,here),path,&seen,NULL);
    if (r.fits) return r;
    /* A module may also be named without the ones around it, as long as that leaves no doubt. */
    size_t q=strlen(path)-strlen(name)-2;
    EACH_CALLED(i,one,name) {
        const char *m=one->module; size_t len=m?strlen(m):0;
        if (one->package!=mine || len<q+2) continue;
        if (!strncmp(m+len-q,path,q) && m[len-q-1]==':') fit(&r,one);
    }
    return r;
}
#undef EACH_CALLED
/* A program of 200,000 lines asks this millions of times, mostly for the same names: each is looked up once for each module. */
struct Known { const char *path,*module; Item **items; int n,uses; bool item; Found found; };
static Found resolve(Sema *s,Item **items,int n,Expr *e,const char *name) {
    const char *module=s->fn?s->fn->module:s->mod_name; bool item=e && e->names_item; int parts=!item && e && e->path_len>1?e->path_len:0;
    if (!name || !(s->fn || s->settled)) return look_up(s,items,n,e,name);
    uint64_t h=1469598103934665603u^(uint64_t)(uintptr_t)items^(uint64_t)n<<1^item;
    for (const char *c=module?module:"";*c;c++) h=(h^(unsigned char)*c)*1099511628211u;
    for (int i=0;i<(parts?parts:1);i++) { h=(h^':')*1099511628211u; for (const char *c=parts?e->path_segs[i]:name;*c;c++) h=(h^(unsigned char)*c)*1099511628211u; }
    if (parts) for (const char *c=name;*c;c++) h=(h^(unsigned char)*c)*1099511628211u;
    if ((s->known_count+1)*2>s->known_cap) {
        int cap=s->known_cap?s->known_cap*2:4096; struct Known **more=arena_alloc(s->a,sizeof(*more)*(size_t)cap); memset(more,0,sizeof(*more)*(size_t)cap);
        uint64_t *hashes=arena_alloc(s->a,sizeof(*hashes)*(size_t)cap);
        for (int i=0;i<s->known_cap;i++) if (s->known[i]) { size_t at=s->known_hash[i]&(size_t)(cap-1); while (more[at]) at=(at+1)&(size_t)(cap-1); more[at]=s->known[i]; hashes[at]=s->known_hash[i]; }
        s->known=more; s->known_hash=hashes; s->known_cap=cap;
    }
    size_t at=h&(size_t)(s->known_cap-1);
    for (;s->known[at];at=(at+1)&(size_t)(s->known_cap-1)) {
        struct Known *k=s->known[at];
        if (s->known_hash[at]!=h || k->items!=items || k->n!=n || k->uses!=s->p->use_count || k->item!=item || !same_module(k->module,module)) continue;
        const char *p=k->path; bool same=true;
        for (int i=0;i<parts && same;i++) { size_t len=strlen(e->path_segs[i]); same=!strncmp(p,e->path_segs[i],len) && p[len]==' '; p+=same?len+1:0; }
        if (same && eq(p,name)) return k->found;
    }
    StrBuf b={0}; for (int i=0;i<parts;i++) { sb_push_str(&b,e->path_segs[i]); sb_push_char(&b,' '); } sb_push_str(&b,name);
    struct Known *k=arena_alloc(s->a,sizeof(*k)); *k=(struct Known){arena_strndup(s->a,b.data,b.len),module,items,n,s->p->use_count,item,{0}}; sb_free(&b);
    k->found=look_up(s,items,n,e,name);
    at=h&(size_t)(s->known_cap-1); while (s->known[at]) at=(at+1)&(size_t)(s->known_cap-1);
    s->known[at]=k; s->known_hash[at]=h; s->known_count++;
    return k->found;
}
/* What a `use std::..;` calls `first` in a module, by its full path; also one that `use super::*;` brings along. */
static char *library_led(Sema *s,const char *here,const char *first,int hops) {
    int count; Item **uses=uses_in(s,here,-1,&count);
    for (int star=0;star<2;star++) for (int i=0;i<count;i++) {
        Item *u=uses[i]; const char *path=u->use_path,*tail=last(path); char *found;
        if (star?!eq(tail,"*"):!eq(u->name,first)) continue;
        if (!strncmp(path,"std::",5)) { if (!star) return (char *)path; continue; }
        if (!hops || tail-path<3) continue;
        if (!module_at(s,u->module,arena_strndup(s->a,path,(size_t)(tail-path-2)),8,&found)) continue;
        char *full=library_led(s,found,star?first:tail,hops-1); if (full) return full;
    }
    return NULL;
}
/* The library function that a name written here is by such a `use`. */
static char *library_import(Sema *s,Expr *e) {
    const char *here=s->fn?s->fn->module:s->mod_name,*first=ename(e);
    if (!e || e->names_item || !first) return NULL;
    if (e->path_len>1) first=e->path_segs[0];
    char *full=library_led(s,here,first,4);
    for (int k=1;full && k<e->path_len;k++) full=join_path(s,full,e->path_segs[k]);
    return full && clack_is_library_fn(full)?full:NULL;
}
/* From here on the expression names this item and nothing else: later stages go by the item's own name. */
static void rewrite(Sema *s,Expr *e,Item *found,const char *name) {
    if (!e) return;
    e->names_item=true;
    if (eq(found->name,name) && e->path_len<2) return;
    e->path_segs=arena_alloc(s->a,sizeof(char *)); e->path_segs[0]=found->name;
    e->path_len=1; e->str_val=found->name;
}
static void rewrite_library(Sema *s,Expr *e,char *full) {
    int n=1;
    for (const char *c=full;(c=strstr(c,"::"));c+=2) n++;
    e->path_segs=arena_alloc(s->a,sizeof(char *)*(size_t)n); e->path_len=0; e->str_val=full;
    for (const char *c=full;c;) {
        const char *end=strstr(c,"::");
        e->path_segs[e->path_len++]=arena_strndup(s->a,c,end?(size_t)(end-c):strlen(c));
        c=end?end+2:NULL;
    }
}
static Item *ambiguous(Sema *s,Expr *e,const char *name,bool report) {
    if (report) error(s,"CL3002",e?e->span:(Span){0},"ambiguous name; write the full module path before it",name);
    return NULL;
}
static const char *stands_in(const ModuleAst *m,Span at);
#include "stdlib_sema.h"
/* What a package does not mark `pub` is its own business, and may change with any version of it. */
/* The value of a constant, the default of a trait and the copy of a generic function are looked at from elsewhere, too: what
 * counts is also the package whose file the name is written in. */
static bool written_in(Sema *s,Span at,int package) {
    for (int i=0;i<s->p->module_count;i++) if (s->p->modules[i]->file_id==home(s,at.file_id)) return package_of(s,s->p->modules[i]->path)==package;
    return false;
}
static void for_all_to_use(Sema *s,Item *it,const char *here,Expr *e) {
    if (e && e->names_item && it->span.file_id==s->library_file) return;  /* the compiler wrote the call: a name that is written was asked about before */
    if (s->packages && !(e && e->handed_over) && !it->is_pub && it->package!=package_of(s,here) && !(e && e->span.file_id && written_in(s,e->span,it->package)))
        error(s,"CL3011",e?e->span:(Span){0},"private to its package; only what is marked `pub` can be used from another",it->source_name);
}
static Item *type_named(Sema *s,const char *n);
static Item *alias_named(Sema *s,const char *n) {
    for (Item *a=s->aliases;a;a=a->next_alias) if (eq(a->name,n)) return a;
    return NULL;
}
/* A `main` that gives something else than a Result, or an alias of one, has nothing to say: the entry only calls it. See clack_says_why. */
static void says_nothing(Sema *s) {
    for (int i=0;i<s->p->fn_count;i++) {
        Item *first=s->p->all_fns[i]; if (!first->is_entry) continue;
        const TypeExpr *t=first->ret_type;
        for (int steps=0;t && t->kind==TY_NAMED && strncmp(t->name,"std::",5) && steps<64;steps++) { Item *a=type_named(s,t->name)?NULL:alias_named(s,t->name); if (!a) break; t=a->value_type; }
        if (t && t->kind==TY_NAMED && eq(last(t->name),"Result") && !type_named(s,t->name)) continue;
        Expr *said=first->body->tail_expr;
        first->body->tail_expr=said->args[0];
    }
}
static bool relative(Expr *e) { return e && e->path_len>1 && (eq(e->path_segs[0],"crate") || eq(e->path_segs[0],"self") || eq(e->path_segs[0],"super")); }
/* The function an expression names, declared here or in C, or NULL. The expression is rewritten to that function's unique
 * name, or to the full path of the library function it stands for. */
static Item *named_fn(Sema *s,Expr *e,const char *name,bool report) {
    Item *std=std_item(s,e,'f'); if (std) { rewrite(s,e,std,""); return std; }
    if (!name || std_path(e)) return NULL;
    SemaProgram *p=s->p;
    for (int steps=0;e && e->path_len>1 && steps<64;steps++) {  /* `Alias::new(..)` of a type of this program is that type's */
        char **q=&e->path_segs[e->path_len-2]; Item *a=type_named(s,*q)?NULL:alias_named(s,*q);
        if (a && a->value_type->kind==TY_NAMED && !type_named(s,last(a->value_type->name)) && (eq(last(a->value_type->name),"Vec") || eq(last(a->value_type->name),"Map") || eq(last(a->value_type->name),"String"))) { *q=(char *)last(a->value_type->name); return NULL; }  /* of a type of the language */
        if (!a || a->value_type->kind!=TY_NAMED || a->value_type->arg_count) break;
        Item *it=type_named(s,last(a->value_type->name));
        if (!it && !alias_named(s,last(a->value_type->name))) break;
        *q=it?it->name:(char *)last(a->value_type->name);
    }
    Found fn=resolve(s,p->all_fns,p->fn_count,e,name),ext=resolve(s,p->all_extern_fns,p->extern_fn_count,e,name);
    const char *here=s->fn?s->fn->module:s->mod_name;
    bool single=!e || e->path_len<2;
    bool fn_own=fn.item && same_module(fn.item->module,here),ext_own=ext.item && same_module(ext.item->module,here);
    char *library=library_import(s,e);
    if (library && !(single && (fn_own || ext_own))) {
        if (fn.near==2 || ext.near==2) return ambiguous(s,e,name,report);
        rewrite_library(s,e,library); return NULL;
    }
    if (fn.fits && ext.fits) {  /* the one in this module wins, then the one a `use` says, as between two functions */
        if (single && fn_own==ext_own && fn.near==ext.near) return ambiguous(s,e,name,report);
        if (fn_own==ext_own?ext.near>fn.near:ext_own) fn=(Found){0}; else ext=(Found){0};
    }
    if (fn.fits>1 || ext.fits>1) return ambiguous(s,e,name,report);
    Item *it=fn.item?fn.item:ext.item;
    if (it) { if (report) for_all_to_use(s,it,here,e); rewrite(s,e,it,name); return it; }
    const char *q=qualifier(e);
    if ((q && clack_std_module(q)) || (relative(e) && e->path_len==2)) return NULL;
    /* `Vec::new` is the library's, whatever other type has a `new`: only a name without a type before it may be any type's. */
    Item *any=NULL;
    if (q && eq(q,"Self") && s->self) q=s->self;
    for (NamedMethod *of=methods_named(s,name);of;of=of->next) {
        Item *m=of->fn;
        if (q && eq(of->im->target_type,q)) { Item *t=type_named(s,q); return t && t->kind==ITEM_ENUM && lookup_variant(t,name)?NULL:m; }  /* a variant goes first */
        if (!any && !q && !eq(name,"drop")) any=m;  /* `drop(x)` is the language's */
    }
    return any;
}
static bool in_c(Sema *s,Item *it) {
    for (int i=0;i<s->p->extern_fn_count;i++) if (s->p->all_extern_fns[i]==it) return true;
    return false;
}
static Item *named_const(Sema *s,Expr *e,const char *name) {
    Item *std=std_item(s,e,'c'); if (std) { rewrite(s,e,std,""); return std; }
    if (!name || std_path(e)) return NULL;
    Found c=resolve(s,s->p->all_consts,s->p->const_count,e,name);
    if (c.fits>1) return ambiguous(s,e,name,true);
    if (c.item) { for_all_to_use(s,c.item,s->fn?s->fn->module:s->mod_name,e); rewrite(s,e,c.item,name); }
    return c.item;
}
/* The method that a call on a value of this type means: the type's own. Where the type is not known here, any of that name
 * will do for its effects, and `vague` says that several types have one. */
static Item *named_method(Sema *s,const char *name,char *recv,bool *vague) {
    char *t=recv; Item *any=NULL;
    while (t && *t=='&') t=deref(t);
    if (eq(t,"Self") && s->self) t=s->self;
    size_t len=t?strcspn(t,"<"):0;
    bool told=!unknown(t) || type_named(s,t);  /* a type of this program may have a name of one letter */
    for (NamedMethod *one=methods_named(s,name);one;one=one->next) {
        const char *of=one->im->target_type; Item *m=one->fn;
        if (told) { if (of && strcspn(of,"<")==len && !strncmp(of,t,len)) return m; }
        else if (any) *vague=true;
        else any=m;
    }
    return any;
}
static bool library_type(const char *);
/* Whether a name that nothing in the program has is not one of the library's either. */
static bool nowhere(Sema *s,Expr *e,const char *name) {
    if (!name || std_path(e) || library_import(s,e)) return false;
    if (e->path_len<2) {  /* a constant: any other name in capitals is a type or a case */
        for (int i=0;s->fn && i<s->fn->generic_count;i++) if (eq(s->fn->generics[i],name)) return false;
        return e->kind==EXPR_IDENT && *name>='A' && *name<='Z' && !eq(name,"Self") && !library_type(name) && !eq(name,"Less") && !eq(name,"Equal") && !eq(name,"Greater");
    }
    const char *of=e->path_segs[e->path_len-2];
    if (eq(of,"Self") || eq(of,"Ordering") || alias_named(s,of) || clack_std_module(e->path_segs[0])) return false;
    return !library_type(of) || (integer(of) && !eq(name,"MAX") && !eq(name,"MIN") && !eq(name,"BITS"));
}
static char *visit(Sema *,Expr *);
static void over_option(Sema *,Expr *);
static void wanted(Expr *,TypeExpr *);
static char *lookup(Sema *s,Expr *e) {
    char *name=ename(e);
    if (e->path_len<2 && !e->names_item) for (Binding *b=s->env;b;b=b->next) if (eq(b->name,name)) {
        if (b->closure) error(s,"CL3003",e->span,"a closure can be called, or given to a method of the library that takes one","It cannot be kept in a struct or a list, returned, or given to a function.");
        return b->type;
    }
    Item *c=named_const(s,e,name);
    if (c && c->is_extern_c && !c->init_expr && !s->unsafe_depth) error(s,"CL3103",e->span,"a variable of C requires an unsafe block",name);
    if (c) return c->value_type?type(s,c->value_type):c->init_expr?c->init_expr->resolved_type:"_";
    if (s->contract==2 && eq(name,"result")) return type(s,s->fn->ret_type);
    if (own_case(s,e)) return own_case(s,e)->name;
    Item *cases=e->path_len>1?FIND(enum,e->path_segs[e->path_len-2]):NULL;
    if (cases) {
        if (!lookup_variant(cases,name) && !named_fn(s,e,name,false)) error(s,"CL3005",e->span,"this enum has no such case",name);
        return e->path_segs[e->path_len-2];
    }
    if (eq(name,"None")) return "Option";
    if (named_fn(s,e,name,true)) return "fn";
    if (FIND(struct,name)) return name;
    { Item *with; EACH_WITH_CASE(i,with,name) return with->name; }
    if (name && e->kind==EXPR_IDENT && *name>='a' && *name<='z' && !eq(name,"old") && !eq(name,"new"))
        error(s,"CL3005",e->span,"undefined variable",name);
    else if (relative(e) || nowhere(s,e,name)) error(s,"CL3005",e->span,"undefined name",e->str_val?e->str_val:name);
    return "_";
}
static bool io_path(Expr *e) {
    if (!e) return false;
    static const char *const mods[]={"fs","process","io","http","net","thread","sync","term","ipc","task",NULL};
    for (int i=0;mods[i];i++) {
        size_t n=strlen(mods[i]);
        if (e->path_len>=2 && eq(e->path_segs[0],"std") && eq(e->path_segs[1],mods[i])) return true;
        if (e->path_len>=2 && eq(e->path_segs[0],mods[i])) return true;
        if (e->str_val) {
            const char *sv=e->str_val;
            if (!strncmp(sv,"std::",5)) sv+=5;
            if (!strncmp(sv,mods[i],n) && !strncmp(sv+n,"::",2)) return true;
        }
    }
    return false;
}
static void effects(Sema *s,Span sp,unsigned flags) {
    if (s->current<0) return;
    s->effects[s->current] |= flags;
    if ((flags&1) && (s->fn->is_total || s->fn->is_never_panics))
        error(s,"CL3101",sp,"potential panic in #[total] or #[never_panics] function",NULL);
    if ((flags&2) && (s->fn->is_total || s->fn->is_pure) && !s->fn->is_unconfined)
        error(s,"CL3102",sp,"IO in #[total] or #[pure] function","Use #[unconfined] to opt into IO effects.");
}
static bool builtin_call(Sema *s,Expr *target,const char *name) {
    if (relative(target)) return false;
    if (target && target->kind!=EXPR_IDENT && target->kind!=EXPR_PATH) return true;
    if (target && ((target->path_len>1 && eq(target->path_segs[0],"std")) ||
        (target->str_val && !strncmp(target->str_val,"std::",5)))) return true;
    for (Binding *b=s->env;b;b=b->next)
        if (eq(name,b->name) && (eq(b->type,"fn") || unknown(b->type))) return true;
    static const char *const builtins[]={
        "drop","swap","replace","take","min","max","abs","sqrt","pow","exit","sleep",
        "with_capacity","size_of","size_of__","size_of_val__","address__","raw_slice__","raw_list__","one_slice__","to_change__","for_good__","zeroed__","load__","store__","align_of","black_box","print","println","eprint","eprintln","read_line",
        "assert","assert_eq","assert_ne","unimplemented","unreachable","prove","Self",NULL
    };
    for (int i=0;builtins[i];i++) if (eq(name,builtins[i])) return true;
    return false;
}
static void check_format(Sema *s,Expr *e) {
    if (!e->arg_count || !e->args[0] || e->args[0]->kind!=EXPR_STR) return;
    int slots=0; const char *text=e->args[0]->str_val,*over=text?text+(e->args[0]->str_len?(size_t)e->args[0]->str_len:strlen(text)):NULL;
    for (const char *p=text;p && p<over;p++) {
        if ((*p=='{' || *p=='}') && p[1]==*p) { p++; continue; }
        if (*p!='{') continue;
        const char *end=memchr(p+1,'}',(size_t)(over-p-1));
        if (!end) break;
        if (p[1]=='}' || p[1]==':') slots++;
        else return; /* named or positional formatting */
        if (memchr(p,'$',(size_t)(end-p))) return;
        p=end;
    }
    if (slots!=e->arg_count-1)
        error(s,"CL3012",e->span,"format placeholder count does not match argument count",NULL);
}
/* Whether a place starts from a variable that is part of what a shared reference refers to. */
static bool part_of_shared(Sema *s,Expr *e) {
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || (e->kind==EXPR_UNARY && e->op==TOK_STAR))) e=e->kind==EXPR_UNARY?operand(e):e->lhs?e->lhs:e->callee;
    if (e && (e->kind==EXPR_IDENT || e->kind==EXPR_PATH) && e->path_len<2 && !e->names_item)
        for (Binding *b=s->env;b;b=b->next) if (eq(b->name,ename(e))) return b->shared;
    return false;
}
/* Whether a place is reached through a shared reference: nothing behind one may be changed, however the last step is made. */
static bool behind_shared(Sema *s,Expr *e) {
    if (part_of_shared(s,e)) return true;
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || (e->kind==EXPR_UNARY && e->op==TOK_STAR))) {
        bool star=e->kind==EXPR_UNARY;  /* `*r` goes through one reference, `r.x` and `r[i]` through all there are */
        e=star?operand(e):e->lhs?e->lhs:e->callee;
        if (e && e->resolved_type && *e->resolved_type=='&' && (star?strncmp(e->resolved_type,"&mut ",5)!=0:shared_way(e->resolved_type))) return true;
    }
    return false;
}
/* `x.iter_mut()` is `&mut x`, and `r.into_iter()` of a reference is that reference lent once more, in a loop or anywhere else; the later
 * stages need to know only those forms. Not for a type of this program, which may have a method of that name. Where the type of x is not
 * known here, the borrow checker finds it and does the same. */
static char *goes_over(Sema *s,Expr *e,const char *name,Expr *on,char *t) {
    bool mut=eq(name,"iter_mut"),again=eq(name,"into_iter") && t && *t=='&';
    char *of=t; while (of && *of=='&') of=deref(of);
    if (!on || e->arg_count || unknown(of) || FIND(struct,of) || FIND(enum,of) || !(mut || again)) return NULL;
    if (again) {
        Expr *star=arena_alloc(s->a,sizeof(*star)); memset(star,0,sizeof(*star));
        star->kind=EXPR_UNARY; star->op=TOK_STAR; star->rhs=on; star->span=on->span; star->resolved_type=deref(t);
        mut=!strncmp(t,"&mut ",5); on=star;
    } else t=wrap(s,"&mut ",t,"");
    if (mut && behind_shared(s,on)) error(s,"CL3008",e->span,"cannot be changed through a shared reference","A &mut needs a mutable reference all the way.");
    Span at=e->span; memset(e,0,sizeof(*e));
    e->kind=EXPR_UNARY; e->op=TOK_AMP; e->is_mut_ref=mut; e->rhs=on; e->span=at;
    return t;
}
/* Both the generic and ordinary call checks see the library's internal names. */
const char *clack_call_name(void *sema,const Item *fn,const char *name) {
    Sema *s=sema;
    if (fn && fn->span.file_id==s->library_file && !fn->is_method) {
        for (int i=0;i<s->std_count;i++) {
            const StdName *n=&s->std[i];
            if (n->open && n->kind=='f' && n->name && eq(n->as,fn->source_name)) return join_path(s,n->mod,n->name);
        }
    }
    return fn && fn->source_name?fn->source_name:name;
}
const char *clack_arity_message(Arena *a,const char *name,int least,int most,int given) {
    if (!name) name="closure";
    size_t cap=strlen(name)+112;
    char *msg=arena_alloc(a,cap);
    if (least==most) snprintf(msg,cap,"wrong number of arguments to `%s`: expected %d, got %d",name,least,given);
    else snprintf(msg,cap,"wrong number of arguments to `%s`: expected %d to %d, got %d",name,least,most,given);
    return msg;
}
const char *clack_arity_note(const char *name,int given) {
    size_t n=name?strlen(name):0;
    return !given && n>=18 && eq(name+n-18,"io::read_to_string")?"All of the standard input is `std::io::read_stdin()`; of a file it is `std::fs::read_to_string(path)`.":NULL;
}
/* Whether all that a function does is this call of itself, with arguments that end in nothing else: a name, a number or a calculation. */
static bool plain_arg(const Expr *e) {
    if (!e) return true;
    if (e->kind==EXPR_IDENT || e->kind==EXPR_INT || e->kind==EXPR_FLOAT || e->kind==EXPR_BOOL || e->kind==EXPR_CHAR || e->kind==EXPR_STR) return true;
    return (e->kind==EXPR_UNARY || e->kind==EXPR_BINARY) && plain_arg(e->lhs) && plain_arg(e->rhs);
}
static bool only_calls_itself(const Item *f,const Expr *e) {
    const Expr *b=f->body; if (f->is_async || f->is_extern_c) return false;
    while (b && b!=e) {
        if (b->kind==EXPR_BLOCK && !b->stmt_count) b=b->tail_expr;
        else if (b->kind==EXPR_BLOCK && b->stmt_count==1 && !b->tail_expr && b->stmts[0] && b->stmts[0]->kind==STMT_EXPR) b=b->stmts[0]->expr;
        else if (b->kind==EXPR_RETURN) b=b->tail_expr?b->tail_expr:b->rhs?b->rhs:b->lhs;
        else return false;
    }
    for (int i=0;b && i<e->arg_count;i++) if (!plain_arg(e->args[i])) return false;
    return b!=NULL;
}
/* Whether a method or a function of the library gets as many arguments as it takes, where its type is known here. The borrow checker
 * counts for the others. */
static void count_args(Sema *s,Expr *e,const char *of,const char *name,const char *called) {
    int least,most;
    if (clack_library_args(of,name,&least,&most) && (e->arg_count<least || e->arg_count>most))
        error(s,"CL3006",e->span,clack_arity_message(s->a,called,least,most,e->arg_count),clack_arity_note(called,e->arg_count));
}
static void count_function(Sema *s,Expr *e,Expr *target) {
    if (!target || target->path_len<2) return;
    char *path=NULL;
    for (int i=0;i<target->path_len;i++) path=join_path(s,path,target->path_segs[i]);
    const char *full=clack_library_fn(path),*at;
    if (!full) full=path;
    for (at=full+strlen(full);at>full && at[-1]!=':';) at--;
    count_args(s,e,arena_strndup(s->a,full,(size_t)(at-full)),at,path);
}
/* ---- raw pointers: a `*const T` is the address, a number. Only C reads or writes what is there. ---- */
static Expr *made(Sema *s,ExprKind k,TokenKind op,Expr *rhs,Span at) {
    Expr *e=arena_alloc(s->a,sizeof(*e)); memset(e,0,sizeof(*e)); e->kind=k; e->op=op; e->rhs=rhs; e->span=at; return e;
}
/* An argument for a C function: `&mut x as *mut T`, `v.as_mut_ptr()` and `&mut x` where C is said to take a pointer. Where the
 * declaration takes a `&` of Clack, it is that `&`. Elsewhere no address of a value of the program is given out: nothing would
 * know then what is changed through it, or whether the value is still there. */
static void raw_argument(Sema *s,Expr **arg,TypeExpr *to) {
    if (to && to->kind==TY_FN) {  /* `on_signal as *const () as libc::sighandler_t` */
        Expr *f=*arg; while (f && f->kind==EXPR_CAST) f=operand(f);
        if (f && f!=*arg && (f->kind==EXPR_IDENT || f->kind==EXPR_PATH) && eq(visit(s,f),"fn")) { f->checked=true; *arg=f; }
        return;
    }
    if (!to || (!to->raw && to->kind!=TY_REF)) return;
    for (Expr *way=*arg;to->raw && way && way->kind==EXPR_IF && way->else_branch;) {  /* `if v.is_empty() { null_mut() } else { v.as_mut_ptr() }`: each way by itself */
        Expr *ends[]={way->then_branch,way->else_branch}; for (int i=0;i<2;i++) if (ends[i] && (ends[i]->kind==EXPR_BLOCK || ends[i]->kind==EXPR_UNSAFE) && ends[i]->tail_expr) raw_argument(s,&ends[i]->tail_expr,to);
        way=way->else_branch->kind==EXPR_IF?way->else_branch:NULL; if (!way) return;
    }
    Expr *in=*arg,*cast=NULL;
    for (bool on=true;on && in;) {  /* `.cast()` says what it points to, and the declaration does that */
        Expr *under=in->kind==EXPR_METHOD_CALL?in->callee?in->callee:in->lhs:NULL;
        if (in->kind==EXPR_CAST && in->cast_type && in->cast_type->raw) { cast=in; in=operand(in); }
        else if (under && eq(in->method_name,"cast") && !in->arg_count && (under->kind==EXPR_METHOD_CALL || under->kind==EXPR_CAST)) in=under;
        else on=false;
    }
    if (!in) return;
    if (in->kind==EXPR_METHOD_CALL && !in->arg_count && (eq(in->method_name,"as_ptr") || eq(in->method_name,"as_mut_ptr"))) {
        Expr *of=in->callee?in->callee:in->lhs; char *t=visit(s,of);
        Expr *bytes=of->kind==EXPR_UNARY && of->op==TOK_AMP?operand(of):of,*text=bytes && bytes->kind==EXPR_METHOD_CALL && eq(bytes->method_name,"as_bytes")?bytes->callee:NULL;
        if (to->kind==TY_REF && to->inner && (eq(to->inner->name,"str") || eq(to->inner->name,"String")) && text && text->kind==EXPR_STR && text->str_len && !text->str_val[text->str_len-1]) {  /* `c"abc"`: declared here as a text, which ends in a zero byte by itself */
            of=arena_alloc(s->a,sizeof(*of)); *of=*text; of->str_len--; if (!of->str_len) of->str_val=""; t="str";
        }
        if (*t=='&') of=made(s,EXPR_UNARY,TOK_STAR,of,in->span);
        bool mut=eq(in->method_name,"as_mut_ptr"); in=made(s,EXPR_UNARY,TOK_AMP,of,in->span); in->is_mut_ref=mut;
    } else if (!(in->kind==EXPR_UNARY && in->op==TOK_AMP)) { if (cast) cast->handed=true; return; }
    if (to->raw) { cast=made(s,EXPR_CAST,TOK_EOF,in,in->span); cast->cast_type=to; cast->handed=true; in=cast; }
    in->handed=true; *arg=in;
}
/* `ptr::null()` and `p.is_null()`. */
static bool raw_call(Sema *s,Expr *e,Expr *target,const char *name,const char *recv) {
    if (e->arg_count || !name) return false;
    Expr zero={.kind=EXPR_INT,.span=e->span,.num_suffix="usize"};
    if (e->kind==EXPR_METHOD_CALL && eq(name,"is_null") && eq(recv,"usize")) {
        Expr *none=arena_alloc(s->a,sizeof(*none)); *none=zero;
        *e=(Expr){.kind=EXPR_BINARY,.op=TOK_EQEQ,.lhs=target,.rhs=none,.span=e->span}; return true;
    }
    if (e->kind!=EXPR_CALL || (!eq(name,"null") && !eq(name,"null_mut")) || !target || (target->path_len>1 && !eq(target->path_segs[target->path_len-2],"ptr")) || named_fn(s,target,name,false)) return false;
    Expr *none=arena_alloc(s->a,sizeof(*none)); *none=zero;
    TypeExpr *to=arena_alloc(s->a,sizeof(*to)); *to=(TypeExpr){.kind=TY_NAMED,.name="usize",.raw=true,.span=e->span};
    *e=(Expr){.kind=EXPR_CAST,.rhs=none,.cast_type=to,.span=e->span}; return true;
}
static char *call(Sema *s,Expr *e) {
    bool method=e->kind==EXPR_METHOD_CALL;
    Expr *target=e->callee ? e->callee : e->lhs;
    if (!method && target && target->made_type) e->made=target->made_type;
    char *name=method ? ename(e) : target ? ename(target) : ename(e);
    name=(char*)last(name);
    bool macro=e->kind==EXPR_MACRO_CALL;
    if (macro && eq(name,"module_path")) {  /* the module is known here */
        char *path=join_path(s,clack_cfg.pkg_name,s->mod_name);
        e->kind=EXPR_STR; e->str_val=path?path:"main"; e->str_len=strlen(e->str_val);
        return "str";
    }
    if (macro && name) {
        size_t len=strlen(name);
        if (len && name[len-1]=='!') name=arena_strndup(s->a,name,len-1);
        if (eq(name,"println") || eq(name,"format")) check_format(s,e);
    }
    if (name && *name=='%' && !method) {  /* made by closures.c */
        for (int i=0;i<e->arg_count;i++) visit(s,e->args[i]);
        return eq(name,"%default")?"_":!strncmp(name,"%is_",4)?"bool":eq(name,"%partial_cmp")?"Option":"Ordering";
    }
    char *recv=method ? visit(s,target) : NULL;
    if (raw_call(s,e,target,name,recv)) return visit(s,e);
    if (method && e->arg_count==1 && (eq(name,"get") || eq(name,"get_mut")) && (json_type(s,plain(recv)) || (unknown(plain(recv)) && (json_known(s,target) || (e->means && impl_with(s,e->means) && json_type(s,impl_with(s,e->means)->target_type))))) && integer(visit(s,e->args[0])))  /* `value.get(0)`: in a list, by its place */
        e->method_name=name=eq(name,"get")?"item__":"item_mut__";
    if (method && !e->arg_count && (eq(name,"as_slice") || eq(name,"as_mut_slice"))) {  /* `v.as_slice()` is `&v` */
        char *in=recv; bool mut=name[3]=='m'; while (in && *in=='&') in=deref(in);
        if (in && (*in=='[' || eq(in,"Vec"))) {
            if (*recv=='&' && !mut) { Expr *was=target; bool awaited=e->awaited; *e=*was; e->awaited|=awaited; return visit(s,e); }  /* it is seen as one already */
            Expr *star=target;
            if (*recv=='&') { star=arena_alloc(s->a,sizeof(*star)); *star=(Expr){.kind=EXPR_UNARY,.op=TOK_STAR,.span=target->span,.rhs=target}; }
            *e=(Expr){.kind=EXPR_UNARY,.op=TOK_AMP,.is_mut_ref=mut,.span=e->span,.rhs=star,.known=e->known,.full=e->full};
            return visit(s,e);
        }
    }
    if (method && ((eq(name,"to_vec") && !e->arg_count) || (eq(name,"extend_from_slice") && e->arg_count==1))) {  /* `v[0..]`, and `v.extend(x[0..])` */
        char *in=recv; while (in && *in=='&') in=deref(in);
        bool open_=unknown(in); for (int i=0;open_ && i<s->p->fn_count;i++) open_=!(s->p->all_fns[i]->is_method && eq(s->p->all_fns[i]->source_name?s->p->all_fns[i]->source_name:s->p->all_fns[i]->name,name));
        const TypeExpr *is=target?target->known:NULL; while (is && (is->kind==TY_INFER || is->kind==TY_REF)) is=is->inner;  /* what generic.c found, where this stage does not know it */
        if (open_ || e->of_lists || (in && (*in=='[' || eq(in,"Vec"))) || (is && (is->kind==TY_SLICE || is->kind==TY_ARRAY || (is->kind==TY_NAMED && eq(is->name,"Vec"))))) {
            Expr **of=e->arg_count?&e->args[0]:&target,*from=*of; bool lent=!e->arg_count && recv && *recv=='&';
            if (e->arg_count) { if (from->kind==EXPR_UNARY && from->op==TOK_AMP) from=operand(from); else { char *t=visit(s,from); lent=t && *t=='&'; } }
            if (lent) { Expr *star=arena_alloc(s->a,sizeof(*star)); *star=(Expr){.kind=EXPR_UNARY,.op=TOK_STAR,.span=from->span,.rhs=from}; from=star; }
            if (!from->of_range && from->kind!=EXPR_ARRAY_LIT && from->kind!=EXPR_ARRAY_REPEAT) {
                Expr *copy=arena_alloc(s->a,sizeof(*copy)),*zero=arena_alloc(s->a,sizeof(*zero)),**arg=arena_alloc(s->a,sizeof(*arg)); *arg=zero; *zero=(Expr){.kind=EXPR_INT,.span=from->span};
                *copy=(Expr){.kind=EXPR_METHOD_CALL,.span=from->span,.callee=from,.method_name="slice",.str_val="slice",.args=arg,.arg_count=1,.of_range=true}; from=copy;
            }
            if (!e->arg_count) { from->known=e->known; from->full=e->full; from->span=e->span; *e=*from; visit(s,e); return "Vec"; }
            e->args[0]=from; e->method_name=name="extend"; if (e->str_val) e->str_val="extend";
        }
    }
    char *over=method ? goes_over(s,e,name,target,recv) : NULL;
    if (over) return over;
    if (!method && target && target->kind!=EXPR_IDENT && target->kind!=EXPR_PATH) visit(s,target);
    if (method && s->contract==1 && eq(name,"new"))
        error(s,"CL5002",e->span,".new is not available inside requires",NULL);
    if (method && recv && !e->means && clack_only_vec(name) && (*deref(recv)=='[' || (target->kind==EXPR_METHOD_CALL && target->of_range && eq(target->method_name,"slice") && (eq(plain(recv),"Vec") || !strncmp(plain(recv),"Vec<",4)))))
        error(s,"CL3003",e->span,"cannot resize fixed-size array or slice",deref(recv));
    if (eq(name,"panic") || eq(name,"todo") || eq(name,"unimplemented") || eq(name,"unreachable") ||
        (method && (eq(name,"unwrap") || eq(name,"expect") || eq(name,"unwrap_err"))) ||
        (macro && (eq(name,"assert") || eq(name,"assert_eq") || eq(name,"assert_ne")))) effects(s,e->span,1);
    bool io=io_path(target)||io_path(e);  /* as written: naming the function rewrites the path */
    bool vague=false;
    bool before=s->contract && !method && e->arg_count==1 && target && target->path_len<2 && eq(name,"old");  /* the contract's word, whatever the program calls its own */
    bool of_local=false;  /* what a name of this function holds is called, whatever functions there are */
    if (!method && !macro && target && target->kind==EXPR_IDENT && target->path_len<2 && !target->names_item) for (Binding *b=s->env;b && !of_local;b=b->next) of_local=eq(b->name,name);
    Item *f=method?e->of_lists?NULL:e->means && eq(e->means->name,name)?e->means:named_method(s,name,recv,&vague):macro || before || of_local?NULL:named_fn(s,target?target:e,name,true),*ext=NULL;
    /* Qualified calls may already name a specialization of mem__drop. Decide once, after resolving user functions. */
    if (e->kind==EXPR_CALL && !of_local && e->arg_count==1) {
        if (f) e->intrinsic_drop=f->span.file_id==s->library_file && eq(f->source_name?f->source_name:f->name,"mem__drop");
        else if (eq(name,"drop")) e->intrinsic_drop=!target || target->path_len<2 || eq(target->str_val,"mem::drop") ||
            eq(target->str_val,"std::mem::drop") || eq(target->str_val,"core::mem::drop");
    }
    if (f && !method && f->is_method && f->param_count && f->params[0].is_self && e->arg_count==f->param_count && target->path_len>1) {  /* `Type::method(x, ..)` is `x.method(..)` */
        char *owner=target->path_segs[target->path_len-2];
        e->handed_over|=target->handed_over;
        e->kind=EXPR_METHOD_CALL; e->method_name=e->str_val=f->name; e->callee=e->args[0]; e->lhs=NULL; e->args++; e->arg_count--;
        char *r=call(s,e),*t=e->callee->resolved_type; while (t && *t=='&') t=deref(t);
        Item *of=type_named(s,owner);
        if (of && !unknown(t) && !eq(t,of->name) && type_named(s,t)) error(s,"CL3003",e->callee->span,"this is a value of another type",t);
        return r;
    }
    if (target && std_path(target)) io|=io_path(target);
    char *whole=recv; while (whole && *whole=='&') whole=deref(whole);
    bool perhaps=f && method && !e->means && unknown(whole) && !type_named(s,whole) && clack_is_library_method(name);  /* or the library's method of that name */
    vague|=perhaps;
    /* A Json is a handle that all its holders change: `&Json` suffices, and no reference points into one. Where the type is not known
     * here and it may be one, the borrow checker decides. */
    bool handle=!f && (eq(whole,"Json") || (unknown(whole) && !part_of_shared(s,target) && (eq(name,"push") || eq(name,"set") || eq(name,"remove"))));
    if (method && !vague && target && !handle && (f?f->param_count && f->params[0].is_self && f->params[0].self_ref && f->params[0].self_mut:clack_mutates_receiver(name)) &&
        ((recv && shared_way(recv)) || behind_shared(s,target)))
        error(s,"CL3008",e->span,"cannot be changed through a shared reference","Take &mut self or a &mut reference.");
    if (method && target && (f?f->param_count && f->params[0].is_self && f->params[0].self_mut:clack_mutates_receiver(name))) {
        if (f && f->params[0].self_ref && part_in_place(s,&target)) { if (e->lhs==e->callee) e->lhs=target; if (e->callee) e->callee=target; else e->lhs=target; }
        written_to(target);
    }
    if (method && !f && !e->arg_count && (eq(name,"as_ptr") || eq(name,"as_mut_ptr"))) { error(s,"CL3003",e->span,"the address of a value can only be handed to a C function, right where it is called",NULL); return ADDRESS; }
    if (method && !f && !vague) count_args(s,e,whole,name,name);
    if (method && !f && !vague && (eq(whole,"String") || eq(whole,"str"))) {
        static const char *const any[]={"unwrap","expect","unwrap_err","unwrap_or","is_some","is_none","is_ok","is_err",NULL};  /* code generation answers for these */
        int least,most; bool known=clack_library_args("String",name,&least,&most);
        for (int i=0;any[i];i++) known|=eq(name,any[i]);
        if (!known) { char *near=clack_near_text_method(s->a,name); error(s,"CL3009",e->span,wrap(s,"`String` has no method `",name,"`"),clack_std_dir_note(name)?clack_std_dir_note(name):near?wrap(s,"Did you mean `",near,"`?"):NULL); }
    }
    if (!method && !macro && !f) count_function(s,e,target);
    if (f && !method && in_c(s,f)) { ext=f; f=NULL; }
    if ((f || ext) && !method) io=false;  /* a module of this program named like the library's; the function has its own effects */
    if (io || eq(name,"println")||eq(name,"println!")||eq(name,"print")||eq(name,"eprintln")||eq(name,"eprint")||eq(name,"read_line")) effects(s,e->span,2);
    if (f && s->fn && s->fn->is_total && !macro) {
        if (f==s->fn)
            error(s,"CL3104",e->span,"direct recursion in #[total] function",name);
        else if (!f->is_total)
            error(s,"CL3104",e->span,"#[total] function cannot call non-total function",name);
    }
    if (f && s->current>=0) {
        NamedMethod *of=vague?methods_named(s,name):NULL;
        for (int i=fn_number(s,f);i>=0;) {
            Call *c=arena_alloc(s->a,sizeof(*c));
            *c=(Call){s->current,i,e->span,s->calls}; s->calls=c;
            for (i=-1;of && i<0;of=of->next) if (of->fn!=f && of->fn->is_method) i=fn_number(s,of->fn);
        }
    }
    if (!f) f=ext;
    if (f && f->is_method && method && !vague) for_all_to_use(s,f,s->fn?s->fn->module:s->mod_name,e);
    bool library=e->span.file_id==s->library_file || (s->fn && s->fn->span.file_id==s->library_file);
    if (f && f->is_extern_c) f->is_called=true;
    if (f && f->is_extern_c && library) ;  /* the library's own C part */
    else if (f && f->is_extern_c && !f->body && s->forbids[s->fn?s->fn->package:0])
        error(s,"CL3105",e->span,"extern C call disallowed under #![forbid(unsafe_code)]",name);
    else if (f && f->body && f->is_unsafe && f->kind==ITEM_FN && !s->unsafe_depth)
        error(s,"CL3103",e->span,"the call of an unsafe function requires an unsafe block",name);
    else if (f && f->is_extern_c && !f->body && !s->unsafe_depth)
        error(s,"CL3103",e->span,"extern C call requires an unsafe block",name);
    if (!method && eq(name,"spawn") && e->arg_count>=1 && e->args[0]) {
        char *cb=ename(e->args[0]);
        if (cb) {
            Item *cb_fn=named_fn(s,e->args[0],cb,false),*cb_ext=cb_fn && in_c(s,cb_fn)?cb_fn:NULL;
            if (cb_ext) cb_fn=NULL;
            if (cb_ext && cb_ext->is_extern_c && !s->unsafe_depth)
                error(s,"CL3103",e->args[0]->span,"extern C callback in thread::spawn requires an unsafe block",cb);
            if (cb_fn && cb_fn->param_count!=1)
                error(s,"CL3006",e->args[0]->span,"thread::spawn callback must take exactly one i64 argument",cb);
        }
    }
    int off=method && f && f->param_count && f->params[0].is_self;
    if (f && f->param_count!=e->arg_count+off && !(f->is_variadic && e->arg_count>f->param_count) && !method && e->kind!=EXPR_MACRO_CALL)
        error(s,"CL3006",e->span,clack_arity_message(s->a,clack_call_name(s,f,name),f->param_count,f->param_count,e->arg_count),clack_arity_note(clack_call_name(s,f,name),e->arg_count));
    if (f && f==s->fn && !method && !library && e->kind==EXPR_CALL && only_calls_itself(f,e)) {
        bool said=false;  /* a function is looked at more than once, and a generic one for each type */
        for (int i=0;i<s->d->count && !said;i++) said=eq(s->d->items[i].code,"CL3015") && s->d->items[i].span.start==e->span.start && s->d->items[i].span.file_id==e->span.file_id;
        if (!said) diag_add(s->d,DIAG_WARNING,"CL3015",e->span,"this function only calls itself, and never comes to an end","There is no way through it that does anything else. Is another function meant, or a case missing where it stops?");
    }
    for (int i=0;i<e->arg_count;i++) {
        if (f && f->is_extern_c && !f->body && !method && i<f->param_count && f->params[i].type && f->params[i].type->kind==TY_FN) {
            Expr *in=e->args[i]; while (in && in->kind==EXPR_CAST) in=operand(in);  /* `f as *const () as sighandler_t`: the name of a callback */
            if (in && in!=e->args[i] && (in->kind==EXPR_IDENT || in->kind==EXPR_PATH) && named_fn(s,in,ename(in),false)) e->args[i]=in;
        }
        if (f && f->is_extern_c && !f->body && !method && i<f->param_count) raw_argument(s,&e->args[i],f->params[i].type);
        if (f && !vague && i+off<f->param_count) wanted(e->args[i],f->params[i+off].type);
        char *t=visit(s,e->args[i]);
        if (f && !vague && i+off<f->param_count && !f->generic_count && !(f->span.file_id==s->library_file && *deref(t)=='[' && eq(deref(type(s,f->params[i+off].type)),"Vec"))) { to_make(s,e->args[i],f->params[i+off].type,false); char *to=type(s,f->params[i+off].type); t=one_less(s,e->args[i],to,t); if (!((f->for_types || (f->is_extern_c && !f->body)) && eq(to,"&String") && eq(t,"&str"))) check_type(s,e->args[i],to,t); }
    }
    if (vague) {
        for (NamedMethod *of=methods_named(s,name);of;of=of->next) {
            Item *m=of->fn;
            if (m->is_method && !eq(type(s,m->ret_type),type(s,f->ret_type))) return "_";
        }
    }
    if (perhaps) return f->ret_type && f->ret_type->kind==TY_REF && f->ret_type->is_mut?"&mut _":"_";  /* no more than how it can be used if it is ours */
    if (f) {
        if (f->ret_type && eq(f->ret_type->name,"Self")) {
            Item *it=impl_with(s,f); if (it) return it->target_type;
        }
        return type(s,f->ret_type);
    }
    if (own_case(s,target)) return own_case(s,target)->name;
    if (eq(name,"Some")) return "Option";
    if (eq(name,"Ok")||eq(name,"Err")) return "Result";
    if (eq(name,"len")||eq(name,"capacity")) return "usize";
    if (eq(name,"is_empty")||eq(name,"is_some")||eq(name,"is_ok")||eq(name,"contains")) return "bool";
    if (method && e->of_range && eq(name,"slice")) return eq(whole,"str")?"String":whole && *whole=='['?"Vec":whole;
    if (eq(name,"clone")) return eq(deref(recv),"str")?"String":deref(recv);
    if (method && (integer(whole) || eq(whole,"f32") || eq(whole,"f64")) && !eq(name,"to_string")) {
        int least,most;
        if (clack_library_args(whole,name,&least,&most)) return !strncmp(name,"is_",3)?"bool":whole;
    }
    if (method && unknown(whole) && !e->arg_count && eq(name,"iter_mut")) return "&mut _";  /* the borrow checker makes it `&mut target` */
    if (method && unknown(whole) && !e->arg_count && eq(name,"into_iter") && recv && *recv=='&') return recv;
    if (eq(name,"format") || (eq(name,"to_string") && (method || !target || target->path_len<2 || !eq(target->path_segs[0],"serde_json")))) return "String";
    if (method && (eq(whole,"str") || eq(whole,"String")) && (eq(name,"to_lowercase") || eq(name,"to_uppercase") || eq(name,"to_ascii_lowercase") || eq(name,"to_ascii_uppercase") ||
        eq(name,"replace") || eq(name,"replacen") || eq(name,"replace_once") || eq(name,"repeat") || eq(name,"to_owned"))) return "String";  /* a text of its own, whatever it was made of */
    if (eq(name,"vec")) return "Vec";
    if (!method && eq(name,"for_good__")) return e->known?wrap(s,"&mut ",type(s,e->known->inner),""):"&mut _";
    if (!method && eq(name,"to_change__")) return e->known?wrap(s,"&mut ",type(s,e->known->inner),""):"&mut _";
    if (!method && eq(name,"one_slice__")) { char *of=e->args[0]->resolved_type; return wrap(s,"&[",of && *of=='&'?deref(of):of,"]"); }
    if (!method && (eq(name,"raw_slice__") || eq(name,"raw_list__"))) {
        if (!s->unsafe_depth) error(s,"CL3103",e->span,"slice::from_raw_parts requires an unsafe block",NULL);
        return eq(name,"raw_list__")?"Vec":wrap(s,"&[",type(s,e->targs[0]),"]");
    }
    if (eq(name,"panic") || eq(name,"todo") || eq(name,"unreachable") || eq(name,"unimplemented")) return "!";
    if (!method && target && (eq(target->str_val,"process::exit") || eq(target->str_val,"std::process::exit"))) return "!";
    if (eq(name,"old") && e->arg_count && (!target || target->path_len<2)) {  /* E::old(..) is a variant of yours */
        if (!method && e->arg_count>1) error(s,"CL3006",e->span,clack_arity_message(s->a,name,1,1,e->arg_count),NULL);
        return e->args[0]->resolved_type;
    }
    if (target && target->path_len>1 && eq(target->path_segs[0],"serde_json")) {
        size_t n=strlen(name);
        if (n>2 && eq(name+n-2,"__") && strstr(" put__ part__ begin__ end__ read__ ",name)) {
            if (e->span.file_id!=s->traits_file) error(s,"CL3003",e->span,"this name is kept for the language",name);
            return "_";
        }
        Item *v=n>2 && eq(name+n-2,"__")?serde_value(s):NULL;
        return v?v->name:"_";
    }
    if (target && target->path_len>1) {
        char *owner=target->path_segs[target->path_len-2];
        if (FIND(enum,owner)||eq(name,"new")||eq(name,"from")||(eq(owner,"String") && eq(name,"with_capacity"))||eq(owner,"Json")) return owner;
    }
    if (FIND(struct,name)) return name;
    { Item *with; EACH_WITH_CASE(i,with,name) return with->name; }
    if (!method && !macro && !builtin_call(s,target,name)) {
        const char *hint = name;
        if (!target || target->path_len < 2) {
            if (eq(name,"replace_once")) hint = "did you mean `std::fs::replace_once(path, old, new)` for files, or `text.replace_once(old, new)` for strings?";
            else if (eq(name,"read_to_string") || eq(name,"read_bytes") || eq(name,"read_range") || eq(name,"write_atomic") || eq(name,"read_dir") || eq(name,"read_dir_names")) hint = wrap(s,"did you mean `std::fs::",name,"(...)`?");
            else if (eq(name,"println") || eq(name,"eprintln") || eq(name,"print") || eq(name,"eprint") || eq(name,"format") || eq(name,"panic") || eq(name,"vec")) hint = wrap(s,"this is a macro; call it with `!`: `",name,"!(...)`");
        }
        error(s,"CL3009",e->span,"undefined function",hint);
    }
    return "_";
}
/* A field that is left out would be empty or zero without a word. */
static void all_given(Sema *s,Expr *e,StructField *fields,int n) {
    for (int i=0;i<n;i++) {
        int j=0; while (j<e->field_count && !eq(e->fields[j].name,fields[i].name)) j++;
        if (j==e->field_count && !fields[i].is_ghost) error(s,"CL3007",e->span,"missing field",fields[i].name);
    }
}
static ClosureEnv closure_env(Sema *s);
static void wanted(Expr *e,TypeExpr *t);
/* `let f = |x| ..;`, the i-th statement of e: what it takes from around it gets a `let` of its own before it. */
static char *self_type(Sema *s,Item *f) {
    Item *im=f->is_method?impl_with(s,f):NULL; return im?im->target_type:NULL;
}
static Binding *bound(Sema *s,const char *n);
/* What a call gives by the type its function is declared with, also through `?` and `unwrap`; NULL where that says nothing. */
static TypeExpr *declared_of(Sema *s,Expr *e,int deep) {
    if (!e || deep>8) return NULL;
    bool opens=e->kind==EXPR_TRY || (e->kind==EXPR_METHOD_CALL && (eq(e->method_name,"unwrap") || eq(e->method_name,"expect")));
    if (opens) {
        TypeExpr *of=declared_of(s,e->callee?e->callee:e->lhs?e->lhs:e->rhs,deep+1);
        return of && of->kind==TY_NAMED && of->arg_count && (eq(of->name,"Result") || eq(of->name,"Option"))?of->args[0]:NULL;
    }
    Item *f=NULL;
    if (e->kind==EXPR_METHOD_CALL) f=e->means;
    else if (e->kind==EXPR_CALL) { Expr *to=e->callee?e->callee:e->lhs; if (to && (to->kind==EXPR_IDENT || to->kind==EXPR_PATH) && !(to->path_len<2 && !to->names_item && bound(s,ename(to)))) f=named_fn(s,to,ename(to),false); }
    return f && !f->generic_count && !f->is_async?f->ret_type:NULL;
}
static bool hold_closure(Sema *s,Expr *e,int i) {
    Stmt *st=e->stmts[i],**lets=NULL; int n=0; ClosureEnv env=closure_env(s);
    if (st->let_init->checked || !st->let_pat || st->let_pat->kind!=PAT_IDENT) return false;
    st->let_init=clack_hold(&env,st->let_init,st->let_mut,&lets,&n); st->let_init->checked=true; st->let_init->resolved_type="fn";
    if (!n) return true;
    Stmt **all=arena_alloc(s->a,sizeof(*all)*(size_t)(e->stmt_count+n));
    memcpy(all,e->stmts,sizeof(*all)*(size_t)i); memcpy(all+i,lets,sizeof(*all)*(size_t)n); memcpy(all+i+n,e->stmts+i,sizeof(*all)*(size_t)(e->stmt_count-i));
    e->stmts=all; e->stmt_count+=n; return true;
}
#include "addresses.h"
static char *block(Sema *s,Expr *e) {
    Binding *save=s->env;
    Expr *around=s->here; struct Looping *loops=s->loop; Item *fn=s->fn; char *self=s->self;
    if (e->home) {
        if (++s->inlined>64) { if (!s->too_deep) error(s,"CL3003",e->span,"a function that takes a closure cannot call itself",e->home->source_name); s->too_deep=true; }
        s->fn=e->home; s->self=self_type(s,e->home);
        if (s->too_deep) { s->fn=fn; s->self=self; s->inlined--; return "_"; }
    }
    if (e->here) { s->here=e; s->loop=NULL; wanted(e->tail_expr,e->closure_ret); }
    else if (e->async_block || e->stop_scope) s->loop=NULL;  /* no `break` leaves it */
    char *t="()";
    for (int i=0;i<e->stmt_count;i++) {
        Stmt *st=e->stmts[i]; if (!st) continue;
        if (st->kind==STMT_LET && address_handed(s,e,i)) { i--; continue; }
        if (st->kind==STMT_LET && st->let_init && st->let_init->kind==EXPR_CLOSURE && hold_closure(s,e,i)) st=e->stmts[i];
        if (st->kind==STMT_LET) {
            wanted(st->let_init,st->let_type);
            bool chain=st->let_init && st->let_init->kind==EXPR_METHOD_CALL && !st->let_type;
            bool turned=false;
            if (st->let_mut && (!st->let_type || st->type_found) && st->let_init && st->let_pat && st->let_pat->kind==PAT_IDENT) { ClosureEnv env=closure_env(s); turned=clack_hold_chain(&env,st->let_init,st->let_pat->name,e,i+1); }
            char *init=visit(s,st->let_init); Binding *before=s->env;
            if (st->let_init && eq(init,"!")) t="!";
            chain=chain && st->let_init->kind==EXPR_BLOCK && eq(init,"Vec") && !st->let_init->want && !st->let_init->targ_count;
            if (!st->let_type && clack_is_find(st->let_init) && (eq(init,"i64") || eq(init,"Option") || eq(init,"_")) && clack_used_as_option(e,i)) {
                Expr *on=st->let_init->callee?st->let_init->callee:st->let_init->lhs; const char *of=on->resolved_type?on->resolved_type:"";
                while (*of=='&') of+=!strncmp(of,"&mut ",5)?5:1;
                if (eq(of,"String") || eq(of,"str")) {
                    TypeExpr *t=arena_alloc(s->a,sizeof *t),*in=arena_alloc(s->a,sizeof *in),**args=arena_alloc(s->a,sizeof *args); memset(t,0,sizeof *t); memset(in,0,sizeof *in);
                    in->kind=TY_NAMED; in->name="usize"; in->span=st->span; *args=in; t->kind=TY_NAMED; t->name="Option"; t->span=st->span; t->args=args; t->arg_count=1; st->let_type=t; init="Option";
                }
            }
            char *decl=st->let_type?type(s,st->let_type):init;
            to_make(s,st->let_init,st->let_type,false);
            if (st->let_type) init=one_less(s,st->let_init,decl,init);
            check_type(s,st->let_init,decl,init);
            int goes=0;  /* asked before the name is there: in `let it = it.clone();` the second is the one before */
            if (!chain && !st->let_type && st->let_init && st->let_init->kind==EXPR_METHOD_CALL) { ClosureEnv env=closure_env(s); goes=clack_iterates(&env,st->let_init); }
            pattern(s,st->let_pat,unknown(decl)?init:decl,st->parted,false,st->let_mut);
            if (st->let_pat && st->let_pat->kind!=PAT_IDENT && st->let_pat->kind!=PAT_WILDCARD && !covers(s,&st->let_pat,1,unknown(decl)?init:decl,matched(s,st->let_init),NULL,0))
                error(s,"CL3004",st->let_pat->span,"this pattern does not match every value; use `let .. else`, `if let` or `match`",NULL);
            bool any=false;
            if (!st->let_init && s->env!=before) s->env->late=true;
            if (st->let_type && st->let_pat && st->let_pat->kind==PAT_IDENT && s->env!=before) s->env->full=st->let_type;
            if (st->let_init && st->let_pat && st->let_pat->kind==PAT_IDENT && s->env && s->env!=before && s->env->name==st->let_pat->name) s->env->found=st->let_init->known?st->let_init->known:declared_of(s,st->let_init,0);
            if (goes) { chain=true; turned|=goes==2; }  /* `let it = v.iter();`: gone through later */
            if ((chain || turned) && s->env!=before) s->env->chain=turned?2:goes && st->let_init->kind==EXPR_METHOD_CALL && eq(st->let_init->method_name,"iter")?3:1;  /* 3: the list of `v.iter()` is v itself */
            if (s->env!=before && st->let_init && st->let_pat && st->let_pat->kind==PAT_IDENT && strchr(st->let_pat->name,'\'')) {  /* what a held closure has of such a one */
                Expr *of=st->let_init; if (of->kind==EXPR_UNARY && of->op==TOK_AMP) of=of->rhs?of->rhs:of->lhs;
                Binding *b=of && of->kind==EXPR_IDENT && of->path_len<2?bound(s,ename(of)):NULL; if (b && b->chain) s->env->chain=b->chain;
            }
            if (st->let_init && st->let_init->kind==EXPR_CLOSURE && s->env!=before) s->env->closure=st->let_init;
            if (!st->let_type && s->env!=save && s->env!=before && still_open(s,st->let_init,NULL,&any)) s->env->open=st;
        } else {
            char *v=visit(s,st->expr);
            if (st->kind==STMT_PROVE) check_type(s,st->expr,"bool",v);
            if (eq(v,"!")) t=v;
        }
    }
    if (e->tail_expr) t=visit(s,e->tail_expr);
    s->here=around; s->loop=loops; if (e->home) { s->inlined--; s->fn=fn; s->self=self; }
    if (e->here && (unknown(t) || eq(t,"!"))) t="_";  /* where its end is not reached, a `return` in it is */
    s->env=save; return t;
}
static bool late(Sema *s,Expr *e) {
    if (e && e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item) for (Binding *b=s->env;b;b=b->next) if (eq(b->name,ename(e))) return b->late;
    return false;
}
/* What is changed there is a name, or in one, that a `let` made without `mut`: said with where that is. */
static void not_writable(Sema *s,Span at,Expr *place,const char *msg) {
    Expr *e=place; while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX)) e=e->lhs?e->lhs:e->callee;
    Binding *b=e && e->kind==EXPR_IDENT && !e->names_item?bound(s,ename(e)):NULL;
    if (b && !b->mut && !(b->type && *b->type=='&') && clack_not_mut(s->d,s->ss,s->a,at,msg,b->name,b->at)) return;
    error(s,"CL3008",at,msg,"Use let mut or a mutable reference.");
}
static bool writable(Sema *s,Expr *e) {
    if (!e || s->too_deep) return false;
    if (e->kind==EXPR_UNARY && e->op==TOK_STAR) {
        Expr *ptr=operand(e);
        if (ptr && eq(ptr->resolved_type,"_")) return true;  /* the borrow checker finds out, or refuses it */
        return ptr && ptr->resolved_type && !strncmp(ptr->resolved_type,"&mut ",5);
    }
    if (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX) {
        Expr *base=e->lhs?e->lhs:e->callee;
        char *t=base?base->resolved_type:NULL;
        if (t && *t=='&') return !strncmp(t,"&mut ",5);
        return eq(t,"_") || writable(s,base);  /* as above */
    }
    if ((e->kind==EXPR_CALL || e->kind==EXPR_METHOD_CALL || e->kind==EXPR_TRY || e->kind==EXPR_BLOCK || e->kind==EXPR_MATCH || e->kind==EXPR_IF || e->kind==EXPR_UNSAFE) && e->resolved_type && *e->resolved_type!='&') return true;  /* nobody else has it: `cell.borrow_mut().x = 1` */
    if (e->kind!=EXPR_IDENT && e->kind!=EXPR_PATH) return false;
    if (e->path_len<2 && !e->names_item) for (Binding *b=s->env;b;b=b->next) if (eq(b->name,ename(e))) return b->mut;
    Item *c=named_const(s,e,ename(e));
    return c && c->kind==ITEM_STATIC;
}
/* A variable, or a part of one, that was not made with `mut`. What the compiler writes itself has names of its own. */
static bool never_mut(Sema *s,Expr *e) {
    if (!e || !e->resolved_type || eq(e->resolved_type,"_") || !strncmp(e->resolved_type,"&mut ",5) || !strncmp(e->resolved_type,"refmut_",7)) return false;  /* it is lent on: `visit(f)` of an `f: &mut dyn FnMut()` */
    Expr *root=e; while (root && (root->kind==EXPR_FIELD || root->kind==EXPR_INDEX)) root=root->lhs?root->lhs:root->callee;
    if (!root || (root->kind!=EXPR_IDENT && root->kind!=EXPR_PATH) || root->path_len>1 || root->names_item) return false;
    const char *n=ename(root); if (!n || strchr(n,'\'') || strchr(n,'%')) return false;
    for (Binding *b=s->env;b;b=b->next) if (eq(b->name,n)) return !b->lent_mut && !(b->type && (!strncmp(b->type,"&mut ",5) || strchr(b->type,'_'))) && !writable(s,e);  /* the borrow checker knows more types */
    return false;
}
/* The other arms of such a match share what the closure gives; only what is put around that is new. */
static void known_later(Expr *e) {
    if (!e || e->resolved_type) return;
    if (e->kind==EXPR_CALL) for (int i=0;i<e->arg_count;i++) known_later(e->args[i]);
    e->resolved_type=e->kind==EXPR_CALL?"Result":"_";
}
/* The body of a task: a function of its own, which only sees the names around it. */
static char *task_body(Sema *s,Expr *e) {
    Expr *around=s->here; struct Looping *loops=s->loop; Binding *save=s->env;
    e->closure_ret=e->task->ret_type; s->here=e; s->loop=NULL;
    wanted(e->rhs,e->closure_ret);
    char *t=visit(s,e->rhs);
    if (e->closure_ret) check_type(s,e->rhs,type(s,e->closure_ret),t);
    s->here=around; s->loop=loops; s->env=save;
    return "fn";
}
/* A text, however many references there are to it: `==` looks through them on both sides. */
static bool text_behind(const char *t) { while (t && *t=='&' && !text_name(t)) t+=!strncmp(t,"&mut ",5)?5:1; return text_name(t); }
/* The T of a `&mut [T]`. */
static TypeExpr *answered(TypeExpr *t) { while (t && t->kind==TY_INFER && t->inner) t=t->inner; return t; }
static TypeExpr *part_known(TypeExpr *t) {
    t=answered(t); t=t && t->kind==TY_REF?answered(t->inner):NULL;
    t=t && (t->kind==TY_SLICE || t->kind==TY_ARRAY)?answered(t->inner):t && t->kind==TY_NAMED && t->arg_count==1?answered(t->args[0]):NULL; return t && t->kind!=TY_INFER?t:NULL;
}
static char *infer(Sema *s,Expr *e) {
    char *a,*b,*name=ename(e);
    Binding *save=s->env;
    switch (e->kind) {
    case EXPR_INT: if (e->open && !e->resolved_type) return "_"; return e->num_suffix?e->num_suffix:e->resolved_type?e->resolved_type:"i64";
    case EXPR_FLOAT: return e->num_suffix ? e->num_suffix : "f64";
    case EXPR_CHAR: return "char";
    case EXPR_BOOL: return "bool";
    case EXPR_STR: return "&str";
    case EXPR_IDENT: case EXPR_PATH:
        e->window=false;
        if (e->path_len<2 && !e->names_item) for (Binding *b=s->env;b;b=b->next) if (eq(b->name,ename(e))) { e->window=b->refers; break; }
        return lookup(s,e);
    case EXPR_BLOCK: return block(s,e);
    case EXPR_UNARY:
        if (e->op==TOK_AMP && e->is_mut_ref) written_to(operand(e));
        a=visit(s,operand(e));
        if (e->op==TOK_AMP && e->is_mut_ref && !e->in_place) {
            Expr *of=operand(e); const char *t=a; while (t && *t=='&') t+=!strncmp(t,"&mut ",5)?5:1;
            if (of->kind==EXPR_METHOD_CALL && of->of_range && eq(of->method_name,"slice")) e->in_place=t && !eq(t,"String") && !eq(t,"str");
            else if (part_in_place(s,e->rhs?&e->rhs:&e->lhs)) a=visit(s,operand(e));
        }
        if (e->lent_here && a && *a=='&' && strncmp(a,"&mut ",5) && refs_known(e)>0) {
            int n=0; for (const char *c=a;*c=='&';c++) n++;
            if (n>=refs_known(e)) { *e=*operand(e); return a; }
        }
        if (e->lent_here && a && !strncmp(a,"&mut ",5) && a[5]!='&') {  /* `filter(|e| f(e))` of an `iter_mut()`: what the `&mut` leads to */
            Expr *star=arena_alloc(s->a,sizeof(*star)); *star=(Expr){.kind=EXPR_UNARY,.op=TOK_STAR,.span=e->span,.rhs=operand(e),.resolved_type=a+5}; e->rhs=star; e->lhs=NULL; return wrap(s,"&",a+5,"");
        }
        if (e->in_place && !(a && (eq(deref(a),"String") || eq(deref(a),"str")))) {  /* a part of a list has a length of its own that nobody changes: `[T]`, not `Vec<T>` */
            char *of=a && *a=='&'?deref(a):a; size_t n=of?strlen(of):0;
            return n>5 && !strncmp(of,"Vec<",4)?wrap(s,"&mut [",arena_strndup(s->a,of+4,n-5),"]"):eq(of,"Vec")?part_known(e->known)?wrap(s,"&mut [",type(s,part_known(e->known)),"]"):"&mut [_]":wrap(s,"&mut ",of,"");
        }
        if (e->op==TOK_AMP && e->is_mut_ref && behind_shared(s,operand(e)))
            error(s,"CL3008",e->span,"cannot be changed through a shared reference","A &mut needs a mutable reference all the way.");
        else if (e->op==TOK_AMP && e->is_mut_ref && !s->too_deep && never_mut(s,operand(e)))
            not_writable(s,e->span,operand(e),"`&mut` of what is not `mut`");
        if (e->op==TOK_AMP && !e->is_mut_ref && eq(a,"String") && operand(e)->kind==EXPR_METHOD_CALL && operand(e)->of_range) return "&str";  /* `&text[a..b]` */
        if (eq(a,"!")) return "!";
        if (e->op==TOK_AMP) return wrap(s,e->is_mut_ref?"&mut ":"&",a,"");
        if (e->op==TOK_STAR && a==ADDRESS) { clack_no_star(s->d,e); return "_"; }
        if (e->op==TOK_STAR) return eq(a,"String") && !refers(operand(e))?"str":deref(a);
        if (e->op==TOK_MINUS || e->op==TOK_BANG || e->op==TOK_TILDE) { Expr **of=e->rhs?&e->rhs:&e->lhs; return number_behind(s,of,a); }
        if (e->op==TOK_MINUS && eq(a,"bool")) error(s,"CL3003",e->span,"expected numeric operand",NULL);
        return eq(a,"!")?"!":a;
    case EXPR_ASSIGN: case EXPR_BINARY: case EXPR_RANGE:
        a=visit(s,e->lhs); b=visit(s,e->rhs);
        if (e->kind==EXPR_ASSIGN) written_to(e->lhs);
        if (calculates(e->op)) { if (e->kind==EXPR_BINARY) a=number_behind(s,&e->lhs,a); b=number_behind(s,&e->rhs,b); }
        if (e->kind==EXPR_BINARY && *a=='&' && unknown(deref(a))) a="_";  /* `&n * 2`: what n is comes out later */
        if (!s->too_deep && e->kind==EXPR_ASSIGN && (!(e->op==TOK_EQ && late(s,e->lhs)) && (!writable(s,e->lhs) || behind_shared(s,e->lhs))))
            not_writable(s,e->span,e->lhs,"assignment to an immutable place");
        if (e->op==TOK_ANDAND || e->op==TOK_OROR) {
            check_type(s,e->lhs,"bool",a); check_type(s,e->rhs,"bool",b); return eq(a,"!")?"!":"bool";
        }
        if (e->op!=TOK_SHL && e->op!=TOK_SHR && e->op!=TOK_SHLEQ && e->op!=TOK_SHREQ) {
            if (e->lhs && ((e->lhs->kind==EXPR_INT && (!e->lhs->num_suffix || (e->rhs && e->rhs->kind!=EXPR_INT))) || (e->lhs->kind==EXPR_BINARY && int_literals(e->lhs,NULL) && !int_literals(e->rhs,NULL))) && integer(b)) { check_type(s,e->lhs,b,a); a=b; }
            else {
                int was=s->d->error_count;
                bool same=e->op==TOK_EQEQ || e->op==TOK_NEQ;
                if (!(same && ((a_list(a) && a_list(b)) || json_type(s,deref(a)) || json_type(s,deref(b)) || as_far_behind(e->lhs,e->rhs,a,b))) && !(e->op>=TOK_EQEQ && e->op<=TOK_GE && also_ref(e->lhs,a,b))) check_type(s,e->rhs,a,adds_text(e,a,b) || (same && text_behind(a) && text_behind(b)) || (same && !unknown(a) && eq(behind(a),behind(b)))?a:b);  /* a Vec, a slice and an array compare; code generation looks at what is in them. A JSON value equals text, a number or a bool */
                if (s->d->error_count>was && integer(a)) settle(s,e->lhs,b);
            }
        }
        if (eq(a,"!") || eq(b,"!")) return "!";
        if (e->kind==EXPR_ASSIGN) return "()";
        if (e->kind==EXPR_RANGE) return "Range";
        if (e->op>=TOK_LT && e->op<=TOK_GE && !unknown(a) && !e->any_order) {
            char *da=deref(a);
            if (!integer(da) && !eq(da,"f32") && !eq(da,"f64") && !eq(da,"char") &&
                !eq(da,"bool") && !eq(da,"String") && !eq(da,"&str") && !eq(da,"str") &&
                *da!='[' && *da!='(' && !eq(da,"tuple") && !eq(da,"Option") && !eq(da,"Result") && !eq(da,"Vec"))
                error(s,"CL3003",e->span,"ordering comparison not supported for this type",da);
        }
        if (e->op>=TOK_EQEQ && e->op<=TOK_GE) return "bool";
        if (eq(a,"bool") && e->op!=TOK_AMP && e->op!=TOK_PIPE && e->op!=TOK_CARET)
            error(s,"CL3003",e->span,"arithmetic on bool",NULL);
        return a;
    case EXPR_CAST:
        a=visit(s,operand(e));
        if (*a=='&' && e->cast_type && e->cast_type->raw && !e->handed)
            error(s,"CL3003",e->span,"the address of a value can only be handed to a C function, right where it is called","Write the cast in the argument: `f(&mut x as *mut T)`.");
        if (operand(e)->kind==EXPR_UNARY && operand(e)->op==TOK_AMP && e->cast_type && !e->cast_type->raw && integer(type(s,e->cast_type)))
            error(s,"CL3003",e->span,"a reference is not a number",NULL);
        return eq(a,"!")?"!":type(s,e->cast_type);
    case EXPR_METHOD_CALL:
        if (e->num_suffix && eq(e->num_suffix,"b")) { call(s,e); char *t=arena_alloc(s->a,32); snprintf(t,32,"[u8;%zu]",e->callee->str_len); return t; }  /* `*b"abc"` */
        { char *r=call(s,e); if (!eq(r,"!")) { Expr *on=e->callee?e->callee:e->lhs; if (on && eq(on->resolved_type,"!")) return "!"; for (int i=0;i<e->arg_count;i++) if (e->args[i] && eq(e->args[i]->resolved_type,"!")) return "!"; } return r; }
    case EXPR_CALL: {
        char *r=call(s,e);
        if (!eq(r,"!")) { for (int i=0;i<e->arg_count;i++) if (e->args[i] && eq(e->args[i]->resolved_type,"!")) return "!"; }
        return r;
    }
    case EXPR_MACRO_CALL: return call(s,e);
    case EXPR_FIELD: {
        a=visit(s,e->lhs?e->lhs:e->callee);
        if (eq(a,"!")) return "!";
        if (s->contract==1 && eq(name,"new")) error(s,"CL5002",e->span,".new is not available inside requires","Use the entry value, not a post-state value.");
        if (s->contract && (eq(name,"new")||eq(name,"old"))) return deref(a);
        Item *it=FIND(struct,deref(a));
        if (it) {
            for (int i=0;i<it->field_count;i++) if (eq(name,it->fields[i].name)) return type(s,it->fields[i].type);
            error(s,"CL3007",e->span,"unknown field",name);
        }
        return "_";
    }
    case EXPR_INDEX:
        a=plain(visit(s,e->lhs)); b=visit(s,e->rhs);
        if (eq(a,"!") || eq(b,"!")) return "!";
        if (json_type(s,a)) return a;
        if (!unknown(b) && !integer(b)) {
            char *k=b; while (*k=='&') k=deref(k);
            if ((!unknown(a) && !eq(a,"Map")) || (!eq(k,"String") && !eq(k,"str") && !unknown(k))) error(s,"CL3003",e->span,eq(a,"Map")?"the key of a map is a text":"index must be an integer",NULL);
        }
        if (a && *a=='[') return element_of(s,a);
        return "_";
    case EXPR_STRUCT_LIT: {
        if (eq(name,"Self")) name=s->self;
        if (e->path_len>=2) {
            Item *en=FIND(enum,e->path_segs[e->path_len-2]);
            if (en) {
                EnumVariant *v=NULL;
                for (int vi=0;vi<en->variant_count;vi++) if (eq(en->variants[vi].name,name)) { v=&en->variants[vi]; break; }
                bool div=false;
                for (int i=0;i<e->field_count;i++) {
                    FieldInit *f=&e->fields[i];
                    for (int j=0;v && j<v->struct_field_count;j++) if (eq(f->name,v->struct_fields[j].name)) wanted(f->value,v->struct_fields[j].type);
                    a=visit(s,f->value); if (eq(a,"!")) div=true;
                    if (!v) continue;
                    int j=0; while (j<v->struct_field_count && !eq(f->name,v->struct_fields[j].name)) j++;
                    if (j==v->struct_field_count) error(s,"CL3007",f->span,"unknown field",f->name);
                    else { to_make(s,f->value,v->struct_fields[j].type,false); check_type(s,f->value,type(s,v->struct_fields[j].type),a); }
                    for (int k=0;k<i;k++) if (eq(f->name,e->fields[k].name)) duplicate(s,f->span,f->name);
                }
                if (e->rhs) error(s,"CL3007",e->rhs->span,"`..` takes the other fields of a struct, not those of an enum",NULL);
                else if (v) all_given(s,e,v->struct_fields,v->struct_field_count);
                return div?"!":en->name;
            }
        }
        Item *it=FIND(struct,name);
        bool div=false;
        for (int i=0;i<e->field_count;i++) {
            FieldInit *f=&e->fields[i];
            for (int j=0;it && j<it->field_count;j++) if (eq(f->name,it->fields[j].name)) wanted(f->value,it->fields[j].type);
            a=visit(s,f->value); if (eq(a,"!")) div=true;
            if (!it) continue;
            int j=0; while (j<it->field_count && !eq(f->name,it->fields[j].name)) j++;
            if (j==it->field_count) error(s,"CL3007",f->span,"unknown field",f->name);
            else { to_make(s,f->value,it->fields[j].type,false); check_type(s,f->value,type(s,it->fields[j].type),a); }
            for (int k=0;k<i;k++) if (eq(f->name,e->fields[k].name)) duplicate(s,f->span,f->name);
        }
        if (e->rhs) { a=visit(s,e->rhs); if (eq(a,"!")) div=true; if (it) check_type(s,e->rhs,it->name,a); }
        else if (it) all_given(s,e,it->fields,it->field_count);
        return div?"!":name;
    }
    case EXPR_ARRAY_LIT: case EXPR_ARRAY_REPEAT: case EXPR_TUPLE: {
        a=visit(s,e->lhs); char *rb=visit(s,e->rhs);
        bool div=eq(a,"!") || eq(rb,"!");
        for (int i=0;i<e->arg_count;i++) {
            b=visit(s,e->args[i]); if (eq(b,"!")) div=true;
            if (!i) a=b;
            else if (e->kind==EXPR_ARRAY_LIT) {
                if (unknown(b)||unknown(deref(b))) b=lent_slice(s,e->args[i],a,b);
                a=as_slices(s,a,b);
                check_type(s,e->args[i],a,b);
            }
        }
        if (div) return "!";
        if (e->kind==EXPR_TUPLE) return e->arg_count?"tuple":"()";
        char end[40];
        Expr *len=e->rhs?e->rhs:e->arg_count>1?e->args[1]:NULL;
        if (e->kind==EXPR_ARRAY_LIT) snprintf(end,sizeof(end),";%d]",e->arg_count);
        else if (len && len->kind==EXPR_INT) snprintf(end,sizeof(end),";%lld]",(long long)len->int_val);
        else if (known_length(e,false)>=0) snprintf(end,sizeof(end),";%lld]",(long long)known_length(e,false));  /* `[0; N]` */
        else strcpy(end,"]");
        return wrap(s,"[",a,end);
    }
    case EXPR_IF: {
        char *ct=visit(s,e->cond); bool cdiv=eq(ct,"!");
        check_type(s,e->cond,"bool",ct);
        a=visit(s,e->then_branch); b=visit(s,e->else_branch);
        if (cdiv) return "!";
        if (!e->else_branch) return "()";
        if (integer(b) && gives_literal(e->then_branch) && !gives_literal(e->else_branch)) { check_type(s,e->then_branch,b,a); return b; }
        if (b && *b=='&' && !eq(a,b) && integer(deref(b)) && lent_literal(s,e->then_branch,b)) a=e->then_branch->resolved_type;
        if (also_ref(e->then_branch,a,b)) a=b;
        a=as_slices(s,a,b); if (!two_texts(a,b)) check_type(s,e->else_branch,a,b);
        return joined(s,a,b);
    }
    case EXPR_MATCH: {
        bool has_guard=false, has_unguarded_catchall=false, open=true;
        a=visit(s,e->cond?e->cond:e->lhs); b="!";
        for (int i=0;i<e->arm_count;i++) {
            MatchArm *arm=&e->arms[i]; pattern(s,arm->pat,a,e->parted,true,false);
            Expr *over=e->cond?e->cond:e->lhs;  /* `match &mut r` of an r that is a shared reference: its parts cannot be changed */
            if (over && !strncmp(a,"&mut ",5) && shared_way(a)) for (Binding *b=s->env;b!=save;b=b->next) b->shared=true;
            if (arm->guard) has_guard=true;
            else if (!arm->pat || arm->pat->kind==PAT_WILDCARD || arm->pat->kind==PAT_IDENT || arm->pat->kind==PAT_AT)
                has_unguarded_catchall=true;
            check_type(s,arm->guard,"bool",visit(s,arm->guard));
            char *body=visit(s,arm->body);
            if (integer(body) && integer(b) && open && !gives_literal(arm->body)) {  /* the numbers so far take the type of this one */
                for (int k=0;k<i;k++) if (gives_literal(e->arms[k].body)) check_type(s,e->arms[k].body,body,e->arms[k].body->resolved_type);
                b=body;
            }
            open&=!integer(body) || gives_literal(arm->body);
            if (*body=='&' && *b=='&' && !eq(b,body) && integer(deref(body))) { bool all=true; for (int k=0;k<i;k++) all&=lent_literal(s,e->arms[k].body,body); if (all) b=body; }
            bool lent=*body=='&' && *b!='&' && *b!='!'; for (int k=0;k<i && lent;k++) lent=eq(e->arms[k].body->resolved_type,"!") || also_ref(e->arms[k].body,b,body);
            if (lent) b=body;
            b=as_slices(s,b,body); if (!two_texts(b,body)) check_type(s,arm->body,b,body);
            b=joined(s,b,body);
            s->env=save;
        }
        if (has_guard && !has_unguarded_catchall) effects(s,e->span,1);
        exhaustive(s,e,a);
        if (e->as_result) {  /* the borrow checker finds out which it is */
            for (int i=0;i<2;i++) known_later(e->as_result[i].body);
            if (eq(b,"Option")) b="_";
        }
        return b;
    }
    case EXPR_FOR: case EXPR_LOOP: case EXPR_WHILE:
        if (s->fn && s->fn->is_total && e->kind!=EXPR_FOR && !e->labelled_block)
            error(s,"CL3104",e->span,"unbounded loop not allowed in #[total] function (no termination measure)",NULL);
        if (e->for_iter) {
            Expr *over=e->for_iter;
            over_option(s,over); a=visit(s,over); b="_";
            if (!e->by_ref && over->kind==EXPR_METHOD_CALL && !over->arg_count && eq(over->method_name,"iter")) {  /* `for x in v.iter()` is `for x in &v` */
                Expr *of=over->callee?over->callee:over->lhs; char *t=of?of->resolved_type:NULL,*held=t?deref(t):NULL;
                if (held && (*held=='[' || eq(held,"Vec") || eq(held,"Map")) && strncmp(t,"&mut ",5)) {
                    if (*t=='&') e->for_iter=of;
                    else {
                        Expr *ref=arena_alloc(s->a,sizeof(*ref)); memset(ref,0,sizeof(*ref));
                        ref->kind=EXPR_UNARY; ref->op=TOK_AMP; ref->rhs=of; ref->span=over->span; e->for_iter=ref;
                    }
                    over=e->for_iter; a=visit(s,over);
                }
            }
            if (over->kind==EXPR_UNARY && over->is_mut_ref && !strncmp(a,"&mut &mut ",10)) {   /* `&mut *x` of an x that is a `&mut` */
                Expr *star=arena_alloc(s->a,sizeof(*star)); memset(star,0,sizeof(*star));
                star->kind=EXPR_UNARY; star->op=TOK_STAR; star->rhs=operand(over); star->span=over->span;
                star->resolved_type=a+10; over->rhs=star; over->resolved_type=a=a+5;
            }
            if (!strncmp(a,"&mut ",5) && shared_way(a))
                error(s,"CL3008",over->span,"elements cannot be changed through a shared reference",a);
            if (over->kind==EXPR_RANGE && over->lhs) b=over->lhs->resolved_type;
            else if (!strncmp(a,"&mut ",5)) {   /* what it hands out are references, to elements whose type is known for an array only */
                char *held=deref(a);
                while (*held=='&') held=deref(held);
                b=wrap(s,"&mut ",*held=='['?element_of(s,held):"_","");
            }
            bind(s,e->for_var,b,e->span,false);
            if (s->env && eq(s->env->name,e->for_var) && (*a=='&'?strncmp(a,"&mut ",5)!=0:refers(over))) s->env->refers=true;
        }
        check_type(s,e->cond,"bool",visit(s,e->cond));
        check_type(s,e->invariant_expr,"bool",visit(s,e->invariant_expr));
        {
            Looping in={.of=e,.up=s->loop,.value="!"};
            e->exit_count=0; s->loop=&in;
            visit(s,e->then_branch?e->then_branch:e->tail_expr);
            s->loop=in.up; s->env=save;
            if (e->exit_count) {  /* `break value`: all of them give the same type */
                for (int i=0;i<e->exit_count;i++) check_type(s,e->exits[i],in.value,e->exits[i]->resolved_type);
                if (in.bare && !unknown(in.value) && !eq(in.value,"()") && !eq(in.value,"!")) error(s,"CL3003",in.bare->span,"this `break` gives no value, and another one of the loop does",NULL);
                return in.value;
            }
            return e->kind==EXPR_LOOP && !in.broken?"!":"()";
        }
    case EXPR_UNSAFE:
        if (s->forbids[s->fn?s->fn->package:0])
            error(s,"CL3105",e->span,"unsafe block disallowed under #![forbid(unsafe_code)]",NULL);
        s->p->unsafe_block_count++;
        s->unsafe_depth++;
        a=(e->stmt_count || e->tail_expr)?block(s,e):visit(s,e->then_branch?e->then_branch:operand(e));
        s->unsafe_depth--;
        return a;
    case EXPR_TRY: {
        visit(s,operand(e));
        if (s->here) return "_";
        const char *rt = s->fn && s->fn->ret_type ? s->fn->ret_type->name : NULL;
        if (!rt || (!eq(rt,"Result") && !eq(rt,"Option"))) effects(s,e->span,1);
        return "_";
    }
    case EXPR_RETURN: case EXPR_BREAK: case EXPR_CONTINUE: {
        Expr *v=operand(e); if (e->kind==EXPR_RETURN && s->fn) wanted(v,s->here?s->here->closure_ret:s->fn->ret_type);
        a=visit(s,v);
        if (e->kind==EXPR_RETURN && s->here) { if (s->here->closure_ret) check_type(s,v?v:e,type(s,s->here->closure_ret),a); return "!"; }
        if (e->kind!=EXPR_RETURN) {
            Looping *to=s->loop;
            while (to && (e->label?!eq(to->of->label,e->label):to->of->labelled_block)) to=to->up;
            if (!to) error(s,"CL3013",e->span,e->label?"there is no loop with this label around here":e->kind==EXPR_BREAK?"`break` outside a loop":"`continue` outside a loop",e->label);
            else if (e->kind==EXPR_CONTINUE && to->of->labelled_block) error(s,"CL3013",e->span,"a labelled block cannot be continued, only left with `break`",e->label);
            else if (e->kind==EXPR_BREAK) {
                to->broken=true;
                if (v && to->of->kind!=EXPR_LOOP) error(s,"CL3013",e->span,"only `loop` and a labelled block give a value with `break`",NULL);
                else if (v) {
                    Expr *loop=to->of; Expr **more=arena_alloc(s->a,sizeof(*more)*(size_t)(loop->exit_count+1));
                    if (loop->exit_count) memcpy(more,loop->exits,sizeof(*more)*(size_t)loop->exit_count);
                    more[loop->exit_count++]=v; loop->exits=more;
                    if (integer(a) && integer(to->value) && !gives_literal(v)) to->value=a;
                    else to->value=joined(s,to->value,a);
                } else to->bare=e;
            }
        }
        if (e->kind==EXPR_RETURN && s->fn) to_make(s,v,s->fn->ret_type,false);
        if (e->kind==EXPR_RETURN && s->fn) {
            char *ret=type(s,s->fn->ret_type);
            check_type(s,v?v:e,ret,a);
            if (eq(ret,"!") && (!a || !eq(a,"!"))) error(s,"CL3003",e->span,"a function that never returns (`-> !`) cannot return",s->fn->name);
        }
        return "!";
    }
    case EXPR_CLOSURE:
        if (e->task) return task_body(s,e);
        error(s,"CL3003",e->span,"a closure can be called, or given to a method of the library that takes one","It cannot be kept in a struct or a list, returned, or given to a function.");
        return "fn";
    case EXPR_SORT:
        visit(s,e->lhs); for (int i=0;i<2;i++) bind(s,e->arms[i].pat->name,"_",e->span,false);
        visit(s,e->rhs); s->env=save; return "()";
    }
    return "_";
}
/* `P(1, 2)` of `struct P(i64, i64);` and `U` of `struct U;` are `P { 0: 1, 1: 2 }` and `U {}` from here on. */
static void as_literal(Sema *s,Expr *e) {
    bool call=e->kind==EXPR_CALL;
    Expr *of=call?e->callee?e->callee:e->lhs:e;
    if (!of || (of->kind!=EXPR_IDENT && of->kind!=EXPR_PATH) || of->names_item) return;
    char *n=ename(of); if (eq(n,"Self")) n=s->self;
    if (!n || (of->path_len>1 && FIND(enum,of->path_segs[of->path_len-2]))) return;
    if (of->path_len<2) for (Binding *b=s->env;b;b=b->next) if (eq(b->name,n)) return;
    Item *it=FIND(struct,n);
    if (!it || (call?!it->no_parts && (!it->field_count || *it->fields[0].name>'9'):it->field_count>0 || it->no_parts)) return;
    if (call && e->arg_count!=it->field_count) { error(s,"CL3006",e->span,clack_arity_message(s->a,n,it->field_count,it->field_count,e->arg_count),NULL); return; }
    FieldInit *fields=arena_alloc(s->a,sizeof(*fields)*(size_t)(e->arg_count+1));
    for (int i=0;i<e->arg_count;i++) fields[i]=(FieldInit){.name=it->fields[i].name,.value=e->args[i],.span=e->args[i]->span};
    Expr lit={.kind=EXPR_STRUCT_LIT,.span=e->span,.str_val=it->name,.fields=fields,.field_count=e->arg_count};
    *e=lit;
}
/* ---- closures: what closures.c asks ---- */
static char *closure_type(void *at,Expr *e) { Sema *s=at; char *t=visit(s,e); if (e) e->checked=true; return t; }
static Binding *bound(Sema *s,const char *n) { Binding *b=s->env; while (b && !eq(b->name,n)) b=b->next; return b; }
static Expr *closure_held(void *at,const char *n) { Binding *b=bound(at,n); return b?b->closure:NULL; }
static char *closure_local(void *at,const char *n,bool *mut) { Binding *b=bound(at,n); if (b && mut) *mut=b->mut; return b && !b->closure?b->type?b->type:"_":NULL; }
static TypeExpr *closure_found(void *at,const char *n) { Binding *b=bound(at,n); return b?b->full?b->full:b->found:NULL; }
static int closure_chain(void *at,const char *n) { Binding *b=bound(at,n); return b?b->chain:0; }
static bool closure_fn(void *at,Expr *e) {
    Sema *s=at; const char *n=ename(e); if (e->path_len<2 && !e->names_item && bound(s,n)) return false;
    for (int i=0;i<s->p->fn_count;i++) if (eq(s->p->all_fns[i]->source_name,n) || eq(s->p->all_fns[i]->name,n)) return named_fn(s,e,n,false)!=NULL;
    return false;
}
static bool closure_type_own(void *at,const char *n) { return type_named(at,n)!=NULL; }
static int closure_copied(void *at,const char *t) {
    Sema *s=at;
    if (*t=='&') return strncmp(t,"&mut ",5)!=0;
    if (integer(t) || eq(t,"f32") || eq(t,"f64") || eq(t,"bool") || eq(t,"char") || eq(t,"()") || eq(t,"fn")) return 1;
    if (eq(t,"String") || eq(t,"Vec") || eq(t,"Map") || eq(t,"Json")) return 0;
    Item *it=type_named(s,t); return it?it->is_copy && !it->is_linear:-1;
}
/* What the library adds to a text, a list or a number is not the program's own. A type of the library's own has its methods as one of the
 * program has: `iter()` of a channel is no list. */
static bool of_library(Sema *s,Item *im) {
    if (im->span.file_id!=s->library_file || !im->target_type) return im->span.file_id==s->library_file;
    return eq(im->target_type,"Ordering") || (!strstr(im->target_type,"__std") && !type_named(s,im->target_type));
}
static bool closure_any_own(void *at,const char *n) {
    Sema *s=at;
    for (NamedMethod *m=methods_named(s,n);m;m=m->next) if (!of_library(s,m->im)) return true;
    return false;
}
static bool closure_own(void *at,const char *n,Expr *on) {
    Sema *s=at; bool vague=false; Expr *root=on;
    while (root && (root->kind==EXPR_METHOD_CALL || root->kind==EXPR_FIELD || root->kind==EXPR_UNARY || root->kind==EXPR_INDEX)) root=root->callee?root->callee:root->lhs?root->lhs:root->rhs;
    if (root && root->kind==EXPR_IDENT && root->str_val && strchr(root->str_val,'\'') && !bound(s,root->str_val)) return false;  /* a name of a loop that is still being written: generic.c has said so of a type of the program */
    char *t=closure_type(at,on);
    char *of=t; while (of && *of=='&') of=deref(of);
    return !(unknown(of) && !type_named(s,of)) && named_method(s,n,t,&vague)!=NULL;
}
static int closure_takes(void *at,const char *n,const char *t) {
    Sema *s=at; bool vague=false; Item *f=named_method(s,n,(char *)t,&vague);
    return !f || !f->param_count || !f->params[0].is_self?0:!f->params[0].self_ref?1:f->params[0].self_mut?2:3;
}
static Item *closure_taker(void *at,Expr *e,char **type,bool *refers) {
    Sema *s=at; Expr *of=e->callee?e->callee:e->lhs; const char *n=e->kind==EXPR_METHOD_CALL?e->method_name:of && (of->kind==EXPR_IDENT || of->kind==EXPR_PATH)?ename(of):NULL;
    bool any=takes_one(s,n);
    if (s->contract || (!any && !(n && of->path_len<2 && e->kind==EXPR_CALL))) return NULL;  /* a contract calls no such function, and `old(..)` there is not one */
    Item *f;
    if (e->kind==EXPR_METHOD_CALL && e->of_lists) return NULL;
    if (e->kind==EXPR_METHOD_CALL) {
        bool vague=false; char *t=closure_type(s,of); f=e->means && eq(e->means->name,n)?e->means:named_method(s,n,t,&vague); *refers=t && *t=='&';
        if (f && f->takes_closure && vague) { error(s,"CL3003",e->span,"it is not known here which method this is; give what it is called on a type",n); return NULL; }
    } else {
        if (of->path_len<2 && !of->names_item && bound(s,n)) return NULL;
        f=named_fn(s,of,n,false);
    }
    if (!f || !f->takes_closure) return NULL;
    *type=self_type(s,f); return f;
}
static void closure_named(void *at,Expr *e) { if (e->path_len<2 && !e->names_item && bound(at,ename(e))) return;  /* a closure that a name of this function holds */
    if (named_fn(at,e,ename(e),true)) e->handed_over=true; }
static Item *closure_here(void *at) { return ((Sema *)at)->fn; }
static void closure_constant(void *at,Pattern *p,Item *in) { Sema *s=at; Item *was=s->fn; if (in) s->fn=in; constant_pattern(s,p); s->fn=was; }
/* `for x in o` and `.. in o.iter()` of an Option or a Result: a loop over a list of one or none. */
static void over_option(Sema *s,Expr *e) {
    Expr *on=e; bool lent=false,mut=false;
    if (e->kind==EXPR_RANGE) return;
    if (e->kind==EXPR_METHOD_CALL && !e->arg_count && (eq(e->method_name,"iter") || eq(e->method_name,"iter_mut") || eq(e->method_name,"into_iter"))) {
        if (closure_any_own(s,e->method_name)) return;
        on=e->callee?e->callee:e->lhs; lent=*e->method_name=='i' && e->method_name[1]=='t'; mut=eq(e->method_name,"iter_mut");
    }
    char *t=closure_type(s,on),*of=t; while (of && *of=='&') of=deref(of);
    if (!of || (strncmp(of,"Option",6) && strncmp(of,"Result",6)) || (of[6] && of[6]!='<')) return;
    clack_over_option(s->a,e,on,*of=='R',lent && *t!='&',mut,++s->serial);
}
static ClosureEnv closure_env(Sema *s) {
    return (ClosureEnv){.a=s->a,.d=s->d,.sema=s,.serial=&s->serial,.type_of=closure_type,.held=closure_held,.local=closure_local,.found=closure_found,.copied=closure_copied,
        .any_own=closure_any_own,.own=closure_own,.takes=closure_takes,.is_chain=closure_chain,.taker=closure_taker,.named=closure_named,.here=closure_here,.constant=closure_constant,.is_fn=closure_fn,.own_type=closure_type_own,.ready=&s->ready};
}
/* The type that is written where e goes, for the expressions in it that ask for that. */
static void wanted(Expr *e,TypeExpr *t) {
    if (!e || !t) return;
    if (e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) { wanted(e->tail_expr,t); if (e->kind==EXPR_UNSAFE) wanted(e->then_branch,t); }
    else if (e->kind==EXPR_IF) { wanted(e->then_branch,t); wanted(e->else_branch,t); }
    else if (e->kind==EXPR_MATCH) for (int i=0;i<e->arm_count;i++) wanted(e->arms[i].body,t);
    else if (e->kind==EXPR_CALL && e->arg_count==1 && t->kind==TY_NAMED && t->arg_count) {
        const char *n=ename(e->callee?e->callee:e->lhs);
        if ((eq(t->name,"Option") && eq(n,"Some")) || (eq(t->name,"Result") && eq(n,"Ok"))) wanted(e->args[0],t->args[0]);
    } else if (e->kind==EXPR_TUPLE && t->kind==TY_TUPLE) for (int i=0;i<e->arg_count && i<t->arg_count;i++) wanted(e->args[i],t->args[i]);
    else if (e->kind==EXPR_METHOD_CALL) {
        static const char *const out[]={"unwrap","expect","unwrap_or","unwrap_or_default","unwrap_or_else",NULL};
        Expr *on=e->callee?e->callee:e->lhs; bool map=eq(e->method_name,"map"); if (!e->want) e->want=t;
        if ((map || eq(e->method_name,"and_then")) && e->arg_count==1 && e->args[0]->kind==EXPR_CLOSURE && t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result")) && t->arg_count)
            wanted(e->args[0]->rhs,map?t->args[0]:t);
        /* `o.map(|v| v.iter().collect()).unwrap_or_default()`: what the closure gives is what is wanted here */
        for (int i=0;out[i];i++) if (eq(e->method_name,out[i]) && on && on->kind==EXPR_METHOD_CALL && eq(on->method_name,"map") && on->arg_count==1 && on->args[0]->kind==EXPR_CLOSURE) wanted(on->args[0]->rhs,t);
    }
}
static char *visit(Sema *s,Expr *e) {
    if (!e) return "()";
    if (e->checked) { e->checked=false; return e->resolved_type; }
    if (!enter(s,e->span)) return "_";
    if (e->kind==EXPR_METHOD_CALL || e->kind==EXPR_CALL || e->kind==EXPR_FOR) { ClosureEnv env=closure_env(s); clack_expand(&env,e); }
    if (e->kind==EXPR_CALL || e->kind==EXPR_IDENT || e->kind==EXPR_PATH) as_literal(s,e);
    char *t=infer(s,e);
    s->depth--;
    return e->resolved_type=t?t:"_";
}
/* `_` stands for a type to be found out: fine for a variable, but nothing tells what a function's or a field's own is. */
static bool left_open(TypeExpr *t) {
    if (!t) return false;
    if (t->kind==TY_INFER || left_open(t->inner)) return true;
    if (t->kind==TY_NAMED && eq(t->name,"Result") && t->arg_count<2) return true;  /* `io::Result` has the error by now */
    if (t->kind==TY_NAMED && !t->arg_count && (eq(t->name,"Vec") || eq(t->name,"Map") || eq(t->name,"Option"))) return true;  /* of what? */
    for (int i=0;i<t->arg_count;i++) if (left_open(t->args[i])) return true;
    return false;
}
static void check_function(Sema *s,Item *f) {
    if (f->takes_closure) return;  /* checked where it is called */
    s->fn=f; s->env=NULL; s->self=NULL; s->unsafe_depth=f->in_unsafe || f->is_unsafe;
    { Item *im=impl_with(s,f); if (im) s->self=im->target_type; }
    for (int i=0;i<f->param_count;i++) {
        Param *p=&f->params[i];
        for (Binding *b=s->env;b;b=b->next) if (eq(b->name,p->name)) duplicate(s,p->span,p->name);
        if (f->body && left_open(p->type)) error(s,"CL3003",p->span,"the type of a parameter cannot be left open",p->name);
        char *t=p->is_self && s->self?s->self:type(s,p->type);
        if (p->is_self && p->self_ref) t=wrap(s,p->self_mut?"&mut ":"&",t,"");
        bind(s,p->name,t,p->span,p->is_mut); if (s->env && s->env->name==p->name) s->env->full=p->type;
    }
    if (f->body && left_open(f->ret_type)) error(s,"CL3003",f->ret_type->span,"the type a function returns cannot be left open",f->name);
    s->contract=1;
    for (int i=0;i<f->requires_count;i++) check_type(s,f->requires_clauses[i],"bool",visit(s,f->requires_clauses[i]));
    s->contract=2;
    for (int i=0;i<f->ensures_count;i++) check_type(s,f->ensures_clauses[i],"bool",visit(s,f->ensures_clauses[i]));
    s->contract=0;
    DiagList was=*s->d; Binding *env=s->env; Call *calls=s->calls;
    if (f->body) do {
        s->again=false; s->env=env; s->calls=calls;
        s->d->count=was.count; s->d->error_count=was.error_count; s->d->warning_count=was.warning_count;
        wanted(f->body,f->ret_type);
        char *made=visit(s,f->body); to_make(s,f->body,f->ret_type,false);
        char *ret=type(s,f->ret_type);
        check_type(s,f->body,ret,made);
        if (eq(ret,"!") && (!made || !eq(made,"!"))) error(s,"CL3003",f->body->span,"a function that never returns (`-> !`) can reach its end",f->name);
    } while (s->again && !s->too_deep);
}
/* Traverse by-value layout edges only: references and heap containers
 * terminate the walk. A gray node is already on the current layout path. */
static void layout_type(Sema *,TypeExpr *,unsigned char *);
static void field_type(Sema *s,TypeExpr *t,const char *name,unsigned char *marks) {
    if (left_open(t)) error(s,"CL3003",t->span,"the type of a field cannot be left open",name);
    layout_type(s,t,marks);
}
static void layout_item(Sema *s,int index,unsigned char *marks) {
    int n=s->p->struct_count;
    Item *it=index<n?s->p->all_structs[index]:s->p->all_enums[index-n];
    if (marks[index]==1) error(s,"CL3010",it->span,"recursive type has infinite size",it->name);
    if (marks[index]) return;
    marks[index]=1;
    for (int i=0;i<it->field_count;i++) field_type(s,it->fields[i].type,it->fields[i].name,marks);
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        for (int j=0;j<v->tuple_count;j++) field_type(s,v->tuple_types[j],v->name,marks);
        for (int j=0;j<v->struct_field_count;j++) field_type(s,v->struct_fields[j].type,v->struct_fields[j].name,marks);
    }
    marks[index]=2;
}
static void layout_type(Sema *s,TypeExpr *t,unsigned char *marks) {
    if (!t || !enter(s,t->span)) return;
    if (t->kind==TY_ARRAY) layout_type(s,t->inner,marks);
    if (t->kind==TY_NAMED) {
        const char *n=last(t->name);
        for (int k=0;k<2;k++) {
            int count=k?s->p->enum_count:s->p->struct_count; if (!count) continue;
            Lookup *x=lookup_of(s,k?ENUMS:STRUCTS,k?s->p->all_enums:s->p->all_structs,count);
            for (int i=clack_named(&x->by,n);i>=0;i=x->by.next[i]) layout_item(s,k?s->p->struct_count+i:i,marks);
        }
    }
    if (t->kind==TY_TUPLE || (t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result"))))
        for (int i=0;i<t->arg_count;i++) layout_type(s,t->args[i],marks);
    s->depth--;
}
/* `a::S`, `crate::a::S` and an alias of S are all S. A type has one name in the whole program, and from here on no other. */
static Item *type_named(Sema *s,const char *n) {
    if (s->named) { if (!n || strchr(n,':')) return NULL; Item *it=FIND(struct,n); return it?it:FIND(enum,n); }
    for (int i=0;i<s->p->struct_count+s->p->enum_count;i++) {
        Item *it=i<s->p->struct_count?s->p->all_structs[i]:s->p->all_enums[i-s->p->struct_count];
        if (eq(it->name,n)) return it;
    }
    return NULL;
}
/* With packages, two types may have one name, and a `use` may give one another. The later of them gets another, with its package in it, and every place that
 * writes the name is looked at from the module it stands in. */
static bool renames(Item *u) { return u->use_path && !eq(u->name,last(u->use_path)) && !eq(last(u->use_path),"*") && strncmp(u->use_path,"std::",5); }
static bool library_type(const char *n);
/* `type Result<T> = ..`, as a program or a package may have for itself: what is not in reach of it means the library's. */
/* A type of the program with the name of what `cmp` gives, or a trait with that of one of the library: it gets a name of its own, as the
 * later stages know those of the library by theirs. */
static bool like_library(Sema *s,const Item *it) {
    if (!it->span.end || it->span.file_id==s->library_file || (s->traits_file>0 && it->span.file_id==s->traits_file) || it->kind==ITEM_TYPE_ALIAS) return false;
    const char *n=it->source_name?it->source_name:it->name; if (it->kind!=ITEM_TRAIT) return eq(n,"Ordering");
    for (int i=0;i<s->p->trait_count;i++) { Item *t=s->p->all_traits[i]; if (t!=it && (t->span.file_id==s->library_file || (s->traits_file>0 && t->span.file_id==s->traits_file)) && eq(t->name,n)) return true; }
    return false;
}
static bool hides_library(const Item *it) { return it->kind==ITEM_TYPE_ALIAS && library_type(it->source_name); }
/* Whether a name that both the library and the program have is that of the library here: nothing in this module brings in the other. */
static bool means_library(Sema *s,const char *here,const char *path,Span at) {
    if (std_root(path) || at.file_id==s->library_file || (s->traits_file>0 && at.file_id==s->traits_file)) return true;
    size_t n=strcspn(path,":"); char *first=arena_strndup(s->a,path,n); bool other=false;
    if (!path[n]) for (int i=0;i<s->type_count;i++) if (eq(s->types[i]->source_name,path) && same_module(s->types[i]->module,here)) return false;
    int count; Item **uses=uses_in(s,here,-1,&count);
    for (int i=0;i<count;i++) {
        bool std=std_root(uses[i]->use_path);
        if (eq(uses[i]->name,first)) return std;
        other|=!std && eq(uses[i]->name,"*");
    }
    return !path[n] && !other;
}
static Item *type_seen(Sema *s,const char *here,const char *path,Span at,int steps) {
    const char *n=last(path); Item *own=NULL; int fits=0,owned=0,mine=package_of(s,here); bool hides=false,like=false;
    if (s->type_count && (!s->called || s->called->items!=s->types || s->called->n!=s->type_count)) {
        Lookup *x=s->called=arena_alloc(s->a,sizeof(*x)); *x=(Lookup){.items=s->types,.n=s->type_count,.names=arena_alloc(s->a,sizeof(char *)*(size_t)s->type_count)};
        for (int i=0;i<s->type_count;i++) x->names[i]=s->types[i]->source_name?s->types[i]->source_name:"";
        x->by=by_name(s->a,x->names,s->type_count);
        const char **places=arena_alloc(s->a,sizeof(char *)*(size_t)s->type_count);
        for (int i=0;i<s->type_count;i++) places[i]=s->types[i]->source_name?join_path(s,s->types[i]->module,s->types[i]->source_name):NULL;
        x->place=by_name(s->a,places,s->type_count);
    }
    for (int i=s->type_count && n?clack_named(&s->called->by,n):-1;i>=0;i=s->called->by.next[i]) { fits++; hides|=s->types[i]->kind==ITEM_TYPE_ALIAS && hides_library(s->types[i]); like|=(s->types[i]->kind==ITEM_TRAIT || !strcmp(n,"Ordering")) && like_library(s,s->types[i]); if (s->types[i]->package==mine) { own=s->types[i]; owned++; } }
    bool plain=!strstr(path,"::");
    if (hides) own=NULL;  /* only where it is defined, or a `use` brings it in */
    if (like && means_library(s,here,path,at)) return NULL;
    for (int i=0;!fits && plain && i<s->p->use_count;i++) {  /* `use a::T as U;` */
        Item *u=s->p->all_uses[i];
        if (eq(u->name,n) && same_module(u->module,here) && renames(u)) return type_seen(s,here,u->use_path,at,steps);
    }
    for (int i=0;!fits && plain && steps<8 && i<s->p->use_count;i++) {  /* and what `use super::*;` brings along */
        Item *u=s->p->all_uses[i];
        if (!eq(u->name,"*") || !same_module(u->module,here) || !strncmp(u->use_path,"std::",5)) continue;
        const char *base,*rest=u->use_path; bool fixed=anchored(s,here,&rest,&base); size_t size=strlen(rest);
        char *in=arena_strndup(s->a,rest,size>3?size-3:0);
        Item *found=type_seen(s,join_path(s,fixed?base:here,in),path,at,steps+1); if (found) return found;
    }
    if (!fits) return own;
    bool only=owned==1 && own && plain;  /* the package has one of the name: it is meant, unless a `use` here says another */
    if (only && same_module(own->module,here)) return own;
    Walk *seen=NULL; const char *base,*rest=path;
    bool fixed=anchored(s,here,&rest,&base);
    Found f=walk(s,s->types,s->type_count,fixed?base:here,rest,&seen,NULL);
    if (!f.fits && only) return own;
    if (!f.fits && !fixed) f=walk(s,s->types,s->type_count,root_of(s,here),rest,&seen,NULL);
    if (f.item && !f.item->is_pub && f.item->package!=mine) error(s,"CL3011",at,"private to its package; only what is marked `pub` can be used from another",f.item->source_name);
    return f.item?f.item:own;
}
/* The module that a place in a file stands in: the file's own, or one written in it with braces. */
static const char *stands_in(const ModuleAst *m,Span at) {
    const char *here=m->path; Item **items=m->items; int count=m->item_count;
    for (int i=0;i<count;i++) {
        Item *it=items[i];
        if (!it || it->kind!=ITEM_MOD || it->mod_is_external || !stands_at(m->included,it->span,at)) continue;
        Item *in=NULL; for (int j=0;j<it->mod_item_count && !in;j++) in=it->mod_items[j];
        if (!in) break;
        here=in->module; items=it->mod_items; count=it->mod_item_count; i=-1;
    }
    return here;
}
/* serde's trait of errors, which has `custom`: `serde::de::Error` or `serde::ser::Error`, by whatever name a `use` gives it. */
static bool serde_error(Sema *s,const char *here,const char *path) {
    for (int steps=0;s->serde && path && steps<6;steps++) {
        if (eq(path,"serde::de::Error") || eq(path,"serde::ser::Error")) return true;
        if (!strncmp(path,"serde::",7)) return false;
        const char *rest=strstr(path,"::"),*next=NULL; size_t first=rest?(size_t)(rest-path):strlen(path);
        for (int i=0;i<s->p->use_count && !next;i++) {
            Item *u=s->p->all_uses[i];
            if (strncmp(u->use_path,"serde::",7) || !same_module(u->module,here)) continue;
            if (strlen(u->name)==first && !strncmp(u->name,path,first)) next=join_path(s,u->use_path,rest?rest+2:NULL);
            else if (!rest && eq(path,"Error") && (eq(u->use_path,"serde::de::*") || eq(u->use_path,"serde::ser::*"))) return true;
        }
        path=next;
    }
    return false;
}
static Item *type_from(Sema *s,const char *here,const char *path,Span at) { return type_seen(s,here,path,at,0); }
/* A type of the library that the program has one of the same name as: it is `Child__std` by now, and `Child` is the program's. */
static bool renamed_std(Sema *s,const Item *it) { return it->span.file_id==s->library_file && strstr(it->name,"__std"); }
/* The innermost function that a place is in. */
static Item *fn_around(Sema *s,Span at) {
    Item *in=NULL;
    for (int i=0;i<s->p->fn_count;i++) { Item *f=s->p->all_fns[i]; if (f->body && lies_in(s,f->span,at) && (!in || lies_in(s,in->span,f->span))) in=f; }
    return in;
}
/* `use Level::{Low, High};`: from here on `Low` is written `Level::Low`, so that no other enum with such a case is meant. */
static void cases_in_use(Sema *s) {
    SemaProgram *p=s->p;
    for (int i=0;i<p->use_count;i++) {
        Item *u=p->all_uses[i]; const char *path=u->use_path,*end=path?strrchr(path,':'):NULL; bool all=eq(u->name,"*");
        if (!end || end==path || !strncmp(path,"std::",5) || !strncmp(path,"core::",6)) continue;
        char *of=arena_strndup(s->a,path,(size_t)(end-1-path)); const char *type=last(of),*n=end+1; bool some=false;
        for (int k=0;k<p->enum_count && !some;k++) some=eq(p->all_enums[k]->source_name?p->all_enums[k]->source_name:p->all_enums[k]->name,type) && (all || lookup_variant(p->all_enums[k],n));
        if (!some) continue;
        Item *in=fn_around(s,u->span);
        for (int k=0;k<p->module_count;k++) {
            ModuleAst *m=p->modules[k]; if (m->file_id!=home(s,u->span.file_id)) continue;
            for (int j=0;j<m->path_count;j++) {
                Expr *e=m->paths[j]; if (e->path_len>1 || e->names_item || !e->str_val || e->kind==EXPR_STRUCT_LIT || (!all && !eq(e->str_val,u->name)) || !same_module(stands_in(m,e->span),u->module)) continue;
                if (in && !lies_in(s,in->span,e->span)) continue;
                if (all) {
                    bool there=false,other=false;
                    for (int q=0;q<p->enum_count;q++) there|=eq(p->all_enums[q]->source_name?p->all_enums[q]->source_name:p->all_enums[q]->name,type) && lookup_variant(p->all_enums[q],e->str_val);
                    for (int q=0;q<p->use_count;q++) other|=q!=i && eq(p->all_uses[q]->name,e->str_val) && same_module(p->all_uses[q]->module,u->module);
                    if (!there || other) continue;
                }
                char *whole=join_path(s,of,all?e->str_val:(char *)n); int parts=1; for (const char *c=whole;(c=strstr(c,"::"));c+=2) parts++;
                e->path_segs=arena_alloc(s->a,sizeof(char *)*(size_t)parts); e->path_len=parts; e->kind=EXPR_PATH; e->str_val=whole;
                const char *from=whole; for (int q=0;q<parts;q++) { const char *to=strstr(from,"::"); e->path_segs[q]=arena_strndup(s->a,from,to?(size_t)(to-from):strlen(from)); from=to?to+2:from; }
            }
        }
    }
}
/* `static F: fn() = f;`: `F()` calls what it holds. Written `{ F }()`, as the call of any other value; for a local of the same name that is no
 * change. */
static bool of_function(Sema *s,const TypeExpr *t) {
    for (int deep=0;t && deep<8;deep++) {
        if (t->kind==TY_FN) return true;
        Item *a=t->kind==TY_NAMED && t->name?alias_named(s,last(t->name)):NULL; if (!a) return false;
        t=a->value_type;
    }
    return false;
}
static void values_called(Sema *s) {
    SemaProgram *p=s->p; Item **held=NULL; int n=0;
    for (int i=0;i<p->const_count;i++) if (of_function(s,p->all_consts[i]->value_type)) ADD(held,n,p->all_consts[i]);
    Item **as=NULL; int other=0;  /* `use m::F as g;` */
    for (int i=0;n && i<p->use_count;i++) for (int q=0;q<n && p->all_uses[i]->use_path;q++)
        if (eq(last(p->all_uses[i]->use_path),held[q]->source_name)) { ADD(as,other,p->all_uses[i]); break; }
    for (int k=0;n && k<p->module_count;k++) {
        ModuleAst *m=p->modules[k];
        for (int j=0;j<m->callee_count;j++) {
            Expr *e=m->callees[j]; const char *name=ename(e); bool any=false;
            if (e->kind!=EXPR_IDENT && e->kind!=EXPR_PATH) continue;
            for (int i=0;i<n && name && !any;i++) any=eq(last(name),held[i]->source_name);
            for (int i=0;i<other && name && !any;i++) any=e->path_len<2 && eq(as[i]->name,name);
            if (!any) continue;
            s->fn=NULL; s->env=NULL; s->mod_name=(char *)stands_in(m,e->span);
            Found c=resolve(s,p->all_consts,p->const_count,e,name);
            if (c.fits!=1 || !of_function(s,c.item->value_type)) continue;
            Expr *value=arena_alloc(s->a,sizeof(*value)); *value=*e;
            *e=(Expr){.kind=EXPR_BLOCK,.span=value->span,.tail_expr=value}; for (int q=0;q<m->path_count;q++) if (m->paths[q]==e) { m->paths[q]=value; break; }
        }
    }
}
/* Whether `of::..` is said of a type with cases, so that what follows is one of them and no struct of that name somewhere else. */
static bool has_cases(Sema *s,const char *here,const char *of,Span at) {
    if (eq(last(of),"Self")) return true;
    Item *it=type_from(s,here,of,at); return it && it->kind==ITEM_ENUM;
}
static void types_of_packages(Sema *s) {
    cases_in_use(s); values_called(s);
    SemaProgram *p=s->p;
    bool some=s->packages && s->packages->n>1;
    for (int i=0;i<p->use_count && !some;i++) some=renames(p->all_uses[i]);
    for (Item *a=s->aliases;a && !some;a=a->next_alias) { some=hides_library(a); for (Item *b=a->next_alias;b && !some;b=b->next_alias) some=eq(a->name,b->name); }
    int own_types=p->struct_count+p->enum_count;
#define OWN_TYPE(i) ((i)<p->struct_count?p->all_structs[i]:p->all_enums[(i)-p->struct_count])
    for (int i=0;i<own_types && !some;i++) for (int j=0;j<i && !some;j++) some=twins(OWN_TYPE(i),OWN_TYPE(j));
    for (int i=0;i<own_types && !some;i++) some=like_library(s,OWN_TYPE(i));
    for (int i=0;i<p->trait_count && !some;i++) some=like_library(s,p->all_traits[i]);
    for (Item *a=s->aliases;a && !some;a=a->next_alias) for (int i=0;i<own_types && !some;i++) some=OWN_TYPE(i)->span.file_id!=s->library_file && eq(a->source_name,OWN_TYPE(i)->source_name);
#undef OWN_TYPE
    for (int i=0;i<p->trait_count && !some;i++) for (int j=0;j<i && !some;j++) some=twins(p->all_traits[i],p->all_traits[j]);
    if (!some) return;
    int cap=p->struct_count+p->enum_count+p->trait_count;
    for (Item *a=s->aliases;a;a=a->next_alias) cap++;
    s->types=arena_alloc(s->a,sizeof(Item *)*(size_t)(cap+1));
    for (int i=0;i<p->struct_count;i++) if (!renamed_std(s,p->all_structs[i])) s->types[s->type_count++]=p->all_structs[i];
    for (int i=0;i<p->enum_count;i++) if (!renamed_std(s,p->all_enums[i]) && p->all_enums[i]->span.end) s->types[s->type_count++]=p->all_enums[i];  /* and not the Ordering that ordering() made */
    for (Item *a=s->aliases;a;a=a->next_alias) s->types[s->type_count++]=a;
    for (int i=0;i<p->trait_count;i++) if (p->all_traits[i]->span.file_id!=s->library_file) s->types[s->type_count++]=p->all_traits[i];
    for (int i=0;i<s->type_count;i++) for (int j=0;j<s->type_count;j++) {
        Item *it=s->types[i];
        bool own=it->package && eq(s->packages->v[it->package].mount,"serde_json");  /* always, so that later stages know it by name */
        if (!it->package || (!own && (i==j || it->package==s->types[j]->package || !eq(it->source_name,s->types[j]->source_name)))) continue;
        const char *mount=s->packages->v[it->package].mount;
        size_t size=strlen(mount)+strlen(it->source_name)+3;
        it->name=arena_alloc(s->a,size); snprintf(it->name,size,"%s__%s",it->source_name,mount);
        break;
    }
    int nth=0;
    for (int i=0;i<s->type_count;i++) {  /* and two of one package, in modules of their own */
        Item *it=s->types[i]; bool twice=false;
        for (int j=0;j<s->type_count && !twice;j++) twice=twins(it,s->types[j]) && s->types[j]->kind!=ITEM_TYPE_ALIAS;
        if (it->span.file_id==s->library_file && eq(it->name,"Ordering")) continue;  /* this one keeps its name, the other gets one */
        twice|=like_library(s,it);
        if (twice && it->kind!=ITEM_TYPE_ALIAS) { size_t size=strlen(it->name)+16; char *n=arena_alloc(s->a,size); snprintf(n,size,"%s__in%d",it->name,++nth); it->name=n; }
    }
    for (Item *a=s->aliases;a;a=a->next_alias) {
        bool twice=hides_library(a);
        for (int j=0;j<s->type_count;j++) twice|=a!=s->types[j] && eq(a->source_name,s->types[j]->source_name);
        if (twice) { size_t size=strlen(a->source_name)+24; a->name=arena_alloc(s->a,size); snprintf(a->name,size,"%s__type%d",a->source_name,++nth); }
    }
    for (int i=0;i<p->module_count;i++) {
        ModuleAst *m=p->modules[i];
        if (s->traits_file>0 && m->file_id==s->traits_file) continue;  /* the library's own */
        for (int j=0;j<m->type_count;j++) {
            TypeExpr *t=m->types[j];
            Item *it=t->name && strncmp(t->name,"std::",5)?type_from(s,stands_in(m,t->span),t->name,t->span):NULL;
            if (it) t->name=it->name;
        }
        for (int j=0;j<m->trait_ref_count;j++) {
            TypeExpr *t=m->trait_refs[j];
            if (t->name && serde_error(s,stands_in(m,t->span),t->name)) { t->name="SerdeError__"; continue; }
            Item *it=t->name && strncmp(t->name,"std::",5)?type_from(s,stands_in(m,t->span),t->name,t->span):NULL;
            if (it && it->kind==ITEM_TRAIT) t->name=it->name;
        }
        for (int j=0;j<m->path_count;j++) {
            Expr *e=m->paths[j]; bool changed=false;
            if (!e->path_len) { Item *it=type_from(s,stands_in(m,e->span),e->str_val,e->span); if (it && !(it->kind==ITEM_TYPE_ALIAS && e->kind==EXPR_IDENT)) e->str_val=it->name; continue; }
            if (eq(e->path_segs[0],"std")) continue;
            if (s->serde && e->path_len>1 && !e->on_type) {
                char *of=NULL; for (int q=0;q<e->path_len-1;q++) of=join_path(s,of,e->path_segs[q]);
                if (serde_error(s,stands_in(m,e->span),of)) { e->path_segs+=e->path_len-2; e->path_len=2; e->path_segs[0]="SerdeError__"; e->str_val=join_path(s,"SerdeError__",e->path_segs[1]); continue; }
            }
            for (int k=e->path_len-(e->kind==EXPR_STRUCT_LIT?1:2);k>=0 && k>=e->path_len-2 && !changed;k--) {
                char *whole=NULL;
                for (int q=0;q<=k;q++) whole=join_path(s,whole,e->path_segs[q]);
                char *of=NULL; for (int q=0;k==e->path_len-1 && q<k;q++) of=join_path(s,of,e->path_segs[q]);
                Item *it=of && has_cases(s,stands_in(m,e->span),of,e->span)?NULL:type_from(s,stands_in(m,e->span),whole,e->span);  /* `Change::Held { .. }` is a case, whatever else is called `Held` */
                if (it) { e->path_segs[k]=it->name; changed=true; }
            }
            if (!changed && e->kind==EXPR_PATH) {  /* `package::Unit`, a value, and `package::Pair` of `Pair(1, 2)` */
                char *whole=NULL,*of=NULL;
                for (int q=0;q<e->path_len;q++) { of=whole; whole=join_path(s,whole,e->path_segs[q]); }
                Item *it=of && has_cases(s,stands_in(m,e->span),of,e->span)?NULL:type_from(s,stands_in(m,e->span),whole,e->span);
                if (it && it->kind==ITEM_STRUCT && (it->is_unit || it->no_parts || (it->field_count && isdigit((unsigned char)*it->fields[0].name)))) { e->path_segs+=e->path_len-1; e->path_segs[0]=it->name; e->path_len=1; changed=true; }
            }
            if (!changed) continue;
            char *whole=NULL;
            for (int q=0;q<e->path_len;q++) whole=join_path(s,whole,e->path_segs[q]);
            e->str_val=whole;
        }
        for (int j=0;j<m->pat_count;j++) {
            Pattern *pat=m->pats[j]; const char *in=stands_in(m,pat->span);
            Item *whole=pat->variant && pat->name && pat->variant!=pat->name && !has_cases(s,in,pat->name,pat->span)?type_from(s,in,join_path(s,(char *)pat->name,pat->variant),pat->span):NULL;  /* `shapes::Pair(a, b)` */
            if (whole && whole->kind==ITEM_STRUCT) { pat->variant=pat->name=whole->name; continue; }
            Item *it=type_from(s,in,pat->name,pat->span);
            if (it && m->pats[j]->variant==m->pats[j]->name) m->pats[j]->variant=it->name;  /* `Wrapper(x)` */
            if (it) m->pats[j]->name=it->name;
        }
    }
    for (int i=0;i<p->impl_count;i++) {
        Item *impl=p->all_impls[i];
        Item *it=impl->target_type && !strchr(impl->target_type,'<')?type_from(s,impl->module,impl->target_type,impl->span):NULL;
        if (it) impl->target_type=it->name;
    }
}
/* The enum that `name` is a variant of where it is written: `use E::{A, B as C};` or `use E::*;` there brings it in, or a `use`
 * of a module that does. */
static Item *case_from(Sema *s,const char *here,const char *name,Span at,int steps,const char **is) {
    int count; Item **uses=uses_in(s,here,-1,&count);
    for (int star=0;star<2;star++) for (int i=0;i<count && steps<8;i++) {
        Item *u=uses[i]; const char *tail=last(u->use_path); size_t lead=(size_t)(tail-u->use_path);
        if (lead<3 || !strncmp(u->use_path,"std::",5) || eq(tail,"*")!=(star==1) || (!star && !eq(u->name,name))) continue;
        const char *of=arena_strndup(s->a,u->use_path,lead-2),*one=star?name:tail; char *module;
        Item *en=s->type_count?type_from(s,here,of,at):type_named(s,last(of));
        if (en && en->kind==ITEM_ENUM && lookup_variant(en,one)) { *is=one; return en; }
        if (module_at(s,here,of,8,&module) && !same_module(module,here) && (en=case_from(s,module,one,at,steps+1,is))) return en;
    }
    return NULL;
}
static bool item_here(const ModuleAst *m,const char *here,const char *name) {
    for (int i=0;i<m->item_count;i++) if (m->items[i] && m->items[i]->kind!=ITEM_USE && m->items[i]->kind!=ITEM_IMPL && m->items[i]->name && eq(m->items[i]->source_name?m->items[i]->source_name:m->items[i]->name,name) && same_module(m->items[i]->module,here)) return true;
    return false;
}
/* Every variant that is written alone, `Live(n)`, says its enum from here on: `Holder::Live(n)`. */
static void cases_alone(Sema *s) {
    SemaProgram *p=s->p;
    for (int i=0;i<p->module_count;i++) {
        ModuleAst *m=p->modules[i];
        if (m->file_id==s->library_file || (s->traits_file>0 && m->file_id==s->traits_file)) continue;
        for (int j=0;j<m->path_count;j++) {
            Expr *e=m->paths[j]; const char *n=e->str_val,*is;
            if (e->path_len || !n || *n<'A' || *n>'Z' || (e->kind!=EXPR_IDENT && e->kind!=EXPR_STRUCT_LIT)) continue;
            const char *here=stands_in(m,e->span); if (item_here(m,here,n)) continue;
            Item *en=case_from(s,here,n,e->span,0,&is); if (!en) continue;
            if (e->kind==EXPR_IDENT) e->kind=EXPR_PATH;
            e->path_segs=arena_alloc(s->a,sizeof(char *)*2); e->path_segs[0]=en->name; e->path_segs[1]=(char *)is; e->path_len=2; e->str_val=join_path(s,en->name,is);
        }
        for (int j=0;j<m->pat_count;j++) {
            Pattern *t=m->pats[j]; const char *n=t->name,*is;
            if (!n || *n<'A' || *n>'Z' || (t->variant && t->variant!=t->name) || strstr(n,"::") || (t->kind!=PAT_ENUM && t->kind!=PAT_IDENT)) continue;
            const char *here=stands_in(m,t->span); if (item_here(m,here,n)) continue;
            Item *en=case_from(s,here,n,t->span,0,&is); if (!en) continue;
            t->kind=PAT_ENUM; t->name=en->name; t->variant=(char *)is;
        }
    }
}
static bool library_type(const char *n) {
    static const char *const names[]={"i8","i16","i32","i64","i128","isize","u8","u16","u32","u64","u128","usize","f32","f64","bool","char","str","String","Vec","Map","Option",
        "Result","Json","Self","!","_","int","float","void","unit","CmdOutput","ProcessOutput","HttpResponse","JoinHandle",NULL};
    if (clack_is_sync_type(n)) return true;
    for (int i=0;names[i];i++) if (eq(n,names[i])) return true;
    return !strncmp(n,"Clack",5);
}
/* `type R<T> = Result<T, String>;`: what stands on the right, with the types that are given. */
static TypeExpr *filled(Sema *s,ModuleAst *m,TypeExpr *t,Item *a,TypeExpr **args,bool trait) {
    if (!t) return NULL;
    if (t->kind==TY_PARAM) for (int i=0;i<a->generic_count;i++) if (eq(a->generics[i],t->name)) return args[i];
    TypeExpr *n=arena_alloc(s->a,sizeof(*n)); *n=*t; n->inner=filled(s,m,t->inner,a,args,false); n->of_trait=filled(s,m,t->of_trait,a,args,true);
    if (t->arg_count) n->args=arena_alloc(s->a,sizeof(*n->args)*(size_t)t->arg_count);
    for (int i=0;i<t->arg_count;i++) n->args[i]=filled(s,m,t->args[i],a,args,t->kind==TY_DYN || t->kind==TY_IMPL);
    if (n->kind==TY_NAMED && trait) ADD(m->trait_refs,m->trait_ref_count,n);
    else if (n->kind==TY_NAMED) ADD(m->types,m->type_count,n);
    return n;
}
/* `thread::JoinHandle` and `std::task::JoinHandle`: one type. */
static bool names_handle(const char *path) {
    if (!strncmp(path,"std::",5)) path+=5;
    return eq(path,"task::JoinHandle") || eq(path,"thread::JoinHandle");
}
/* `mpsc::Sender` after `use std::task::mpsc;`, and `std::task::mpsc::Sender`: the types of std::task have names of their own from here on. */
static void sync_types(Sema *s) {
    for (int i=0;i<s->p->module_count;i++) for (int j=0;j<s->p->modules[i]->type_count;j++) {
        TypeExpr *t=s->p->modules[i]->types[j];
        if (t->kind!=TY_NAMED || !t->name) continue;
        const char *path=t->name,*colon=strstr(path,"::"),*found=clack_sync_type(path);
        size_t first=colon?(size_t)(colon-path):strlen(path);
        for (int k=0;!found && k<s->p->use_count;k++) {
            Item *u=s->p->all_uses[k];
            if (!same_module(u->module,s->p->modules[i]->path) || strncmp(u->use_path,"std::",5) || strlen(u->name)!=first || strncmp(u->name,path,first)) continue;
            found=clack_sync_type(join_path(s,u->use_path,colon?colon+2:NULL));
        }
        if (!found && names_handle(path)) found="JoinHandle";
        if (found) t->name=(char *)found;
    }
}
/* Whether a path starts with a module of the program or with a package. */
static bool in_program(Sema *s,const char *path) {
    size_t n=strcspn(path,":");
    if ((n==5 && (!strncmp(path,"crate",n) || !strncmp(path,"super",n))) || (n==4 && !strncmp(path,"self",n))) return true;
    for (int i=0;i<s->p->module_count;i++) for (int j=0;j<s->p->modules[i]->item_count;j++) {
        Item *it=s->p->modules[i]->items[j];
        if (it->kind==ITEM_MOD && it->name && strlen(it->name)==n && !strncmp(it->name,path,n)) return true;
    }
    for (int i=0;s->packages && i<s->packages->n;i++) for (int k=0;k<s->packages->v[i].use_count;k++) if (strlen(s->packages->v[i].uses[k].alias)==n && !strncmp(s->packages->v[i].uses[k].alias,path,n)) return true;
    return false;
}
/* `use package::name;` of something the package does not have. What could not be read may have had the name: that is all there is to say then. */
static void uses_exist(Sema *s) {
    SemaProgram *p=s->p;
    if (s->d->error_count) return;
    for (int i=0;s->packages && i<p->use_count;i++) {
        Item *u=p->all_uses[i]; const Package *from=&s->packages->v[package_of(s,u->module)];
        const char *path=u->use_path,*n=last(path); int to=-1;
        for (int k=0;k<from->use_count;k++) { size_t len=strlen(from->uses[k].alias); if (!strncmp(path,from->uses[k].alias,len) && !strcmp(path+len,n-2)) to=from->uses[k].to; }
        if (to<0 || n<path+3 || eq(n,"*") || !clack_slice_new_use(s->ss,u->span)) continue;
        clack_cfg.package=package_of(s,u->module); const ClackMacro *macro=clack_exported(s->a,arena_strndup(s->a,path,(size_t)(n-2-path)),n); clack_cfg.package=0;
        if (macro) continue;
        bool there=eq(s->packages->v[to].mount,"serde_json") && (eq(n,"json") || eq(n,"Map") || clack_library_fn(join_path(s,"serde_json",n)));
#define ANY(list,count) for (int j=0;j<(count) && !there;j++) there=(list)[j]->package==to && eq((list)[j]->source_name,n)
        ANY(p->all_fns,p->fn_count); ANY(p->all_extern_fns,p->extern_fn_count); ANY(p->all_consts,p->const_count);
        ANY(p->all_structs,p->struct_count); ANY(p->all_enums,p->enum_count); ANY(p->all_traits,p->trait_count);
#undef ANY
        for (Item *a=s->aliases;a && !there;a=a->next_alias) there=a->package==to && eq(a->source_name,n);
        for (int j=0;j<p->use_count && !there;j++) there=package_of(s,p->all_uses[j]->module)==to && (eq(p->all_uses[j]->name,n) || eq(p->all_uses[j]->name,"*"));
        for (int m=0;m<p->module_count && !there;m++) for (int j=0;j<p->modules[m]->item_count && !there;j++) { Item *it=p->modules[m]->items[j]; there=it->package==to && it->name && eq(it->name,n); }
        if (!there) error(s,"CL3005",u->span,"this package has nothing of this name",n);
    }
}
static void declared_alike(Sema *s) {
    for (int i=0;i<s->declared_count;i+=2) if (!same_signature(s,s->declared[i],s->declared[i+1])) duplicate(s,s->declared[i+1]->span,s->declared[i+1]->name);
}
static bool worked_out(Sema *,const Item *,const Expr *,int64_t *,int);
/* What Clack has no such thing for says so once, and not with an error for each name of it. */
static bool not_by_hand(Sema *s) {
    static const char *const poll="a task is a thread in Clack, so nothing is polled by hand: `.await` waits for it, `join!` and `select!` for more than one, and `tokio::time::timeout` for so long",
        *const alloc="Clack has one allocator, and a program cannot put another in its place";
    SemaProgram *p=s->p;
    for (int i=0;i<p->use_count;i++) {
        const char *path=p->all_uses[i]->use_path; if (!path) continue;
        if (eq(path,"std::future::poll_fn") || eq(path,"std::task::Poll") || eq(path,"std::task::Context") || eq(path,"std::task::Waker") || eq(path,"futures::future::poll_fn")) { error(s,"CL3005",p->all_uses[i]->span,poll,path); return true; }
        if (eq(path,"std::alloc::GlobalAlloc")) { error(s,"CL3005",p->all_uses[i]->span,alloc,path); return true; }
    }
    for (int i=0;i<p->module_count;i++) for (int j=0;j<p->modules[i]->path_count;j++) {
        Expr *e=p->modules[i]->paths[j]; if (e->path_len<3 || !eq(e->path_segs[0],"std")) continue;
        if ((eq(e->path_segs[1],"future") && eq(e->path_segs[2],"poll_fn")) || (eq(e->path_segs[1],"task") && eq(e->path_segs[2],"Poll")) || (e->path_len>3 && eq(e->path_segs[2],"Future") && eq(e->path_segs[3],"poll"))) { error(s,"CL3005",e->span,poll,"poll"); return true; }
    }
    for (int i=0;i<p->impl_count;i++) if (p->all_impls[i]->trait_ref && p->all_impls[i]->trait_ref->name && eq(last(p->all_impls[i]->trait_ref->name),"GlobalAlloc")) { error(s,"CL3005",p->all_impls[i]->span,alloc,"GlobalAlloc"); return true; }
    return false;
}
static void one_name_each(Sema *s) {
    sync_types(s);
    types_of_packages(s);
    cases_alone(s);
    for (int i=0;i<s->p->module_count;i++) for (int j=0;j<s->p->modules[i]->type_count;j++) {
        TypeExpr *t=s->p->modules[i]->types[j];
        for (int steps=0;t->kind==TY_NAMED && t->name && steps<64;steps++) {
            if (eq(t->name,"std::cmp::Ordering") || eq(t->name,"cmp::Ordering")) t->name="Ordering";
            static const char *const whole[]={"std::result::Result","std::option::Option","std::string::String","std::vec::Vec",NULL};
            for (int k=0;whole[k];k++) if (eq(t->name,whole[k])) t->name=(char *)last(whole[k]);
            if (!strncmp(t->name,"std::",5)) break;
            if (library_type(t->name)) break;  /* what the program calls so where this stands has a name of its own by now */
            const char *n=last(t->name);
            Item *it=type_named(s,n),*a=it?NULL:alias_named(s,n);
            if (a && t->arg_count && !a->generic_count) a=NULL;
            int64_t many; Item in={.module=(char *)stands_in(s->p->modules[i],t->span)}; Expr of={.kind=EXPR_IDENT,.str_val=t->name,.span=t->span};
            if (!it && !a && n==t->name && !t->arg_count && !library_type(n) && worked_out(s,&in,&of,&many,0)) { char *c=arena_alloc(s->a,24); snprintf(c,24,"%lld",(long long)many); t->name=c; break; }  /* `Buf<LEN>` */
            if (!it && !a && n==t->name && !library_type(n)) {  /* `use std::str::Chars;`: see iterators_kept.h */
                Item *from=NULL;
                for (int k=0;k<s->p->use_count && !from;k++) { Item *u=s->p->all_uses[k]; if (eq(u->name,n) && same_module(u->module,in.module) && (!strncmp(u->use_path,"std::str::",10) || !strncmp(u->use_path,"std::slice::",12) || !strncmp(u->use_path,"std::vec::",10) || !strncmp(u->use_path,"std::iter::",11))) from=u; }
                if (from) { t->name=(char *)from->use_path; break; }
            }
            if (it) t->name=it->name;
            else if (!a && !library_type(n) && (n==t->name || in_program(s,t->name))) error(s,"CL3003",t->span,"there is no type of this name",n);
            if (!a) break;
            Span at=t->span;
            if (a->generic_count) {
                TypeExpr **args=arena_alloc(s->a,sizeof(*args)*(size_t)a->generic_count); bool all=t->arg_count<=a->generic_count;
                for (int k=0;k<a->generic_count;k++) { args[k]=k<t->arg_count?t->args[k]:a->generic_defaults[k]?filled(s,s->p->modules[i],a->generic_defaults[k],a,args,false):NULL; all&=args[k]!=NULL; }
                if (!all) { error(s,"CL3003",at,"this name for a type takes another number of types",n); break; }
                *t=*filled(s,s->p->modules[i],a->value_type,a,args,false);
            } else *t=*a->value_type;
            t->span=at;
        }
    }
    for (int i=0;i<s->p->impl_count;i++) {
        Item *impl=s->p->all_impls[i];
        for (int steps=0;impl->target_type && !strchr(impl->target_type,'<') && steps<64;steps++) {
            Item *it=type_named(s,last(impl->target_type)),*a=it?NULL:alias_named(s,last(impl->target_type));
            if (it) impl->target_type=it->name;
            if (!a || a->value_type->kind!=TY_NAMED) break;
            impl->target_type=a->value_type->name;
        }
    }
}
/* What `cmp` gives, in a program that has to do with it. */
static void ordering(Sema *s) {
    static const char *const names[]={"Less","Equal","Greater"},*const words[]={"Ordering","cmp(","sort_","min","max","binary_search_by",NULL};
    bool needed=false; SemaProgram *p=s->p;
    for (int i=0;i<s->ss->count && !needed;i++) for (int j=0;i!=s->library_file && words[j] && s->ss->files[i].data;j++) needed|=strstr(s->ss->files[i].data,words[j])!=NULL;
    if (!needed) return;
    for (int i=0;i<p->struct_count+p->enum_count;i++) {
        Item *is=i<p->struct_count?p->all_structs[i]:p->all_enums[i-p->struct_count]; if (!eq(is->name,"Ordering") || (is->span.end && is->span.file_id!=s->library_file)) continue;
        if (is->span.file_id==s->library_file) is->wanted=true;  /* what closures.c writes out may be all that names it */
        return;
    }
    Item *it=arena_alloc(s->a,sizeof(*it)); memset(it,0,sizeof(*it));
    it->kind=ITEM_ENUM; it->name=it->source_name="Ordering"; it->is_copy=it->is_pub=true;
    it->variants=arena_alloc(s->a,3*sizeof(*it->variants)); memset(it->variants,0,3*sizeof(*it->variants)); it->variant_count=3;
    for (int i=0;i<3;i++) it->variants[i].name=(char *)names[i];
    Item **all=arena_alloc(s->a,sizeof(*all)*(size_t)(p->enum_count+1));
    if (p->enum_count) memcpy(all,p->all_enums,sizeof(*all)*(size_t)p->enum_count);
    all[p->enum_count++]=it; p->all_enums=all;
}
static int name_slot(const NameIndex *x,const char *n) {
    uint32_t h=2166136261u;
    for (const char *c=n;*c;c++) h=(h^(uint8_t)*c)*16777619u;
    int at=(int)((h^h>>15)&(uint32_t)(x->cap-1));
    while (x->slots[at] && strcmp(x->names[x->slots[at]-1],n)) at=(at+1)&(x->cap-1);
    return at;
}
int clack_named(const NameIndex *x,const char *n) { return x->cap && n?x->slots[name_slot(x,n)]-1:-1; }
static NameIndex by_name(Arena *a,const char **names,int n) {
    NameIndex x={.names=names,.cap=16};
    while (x.cap<2*n) x.cap*=2;
    size_t slots=sizeof(int)*(size_t)x.cap,each=sizeof(int)*(size_t)(n+1);
    x.slots=arena_alloc(a,slots); memset(x.slots,0,slots); x.tails=arena_alloc(a,slots); x.next=arena_alloc(a,each);
    for (int i=0;i<n;i++) {
        x.next[i]=-1; if (!names[i]) continue;
        int at=name_slot(&x,names[i]);
        if (x.slots[at]) x.next[x.tails[at]]=i; else x.slots[at]=i+1;
        x.tails[at]=i;
    }
    return x;
}
void clack_index_names(Arena *a,SemaProgram *p) {
    int methods=0,variants=0,k=0;
    for (int i=0;i<p->impl_count;i++) methods+=p->all_impls[i]->method_count;
    for (int i=0;i<p->enum_count;i++) variants+=p->all_enums[i]->variant_count;
    const char **v[6]; int n[6]={p->fn_count,p->struct_count+p->enum_count,methods,p->extern_fn_count,variants,p->impl_count};
    for (int i=0;i<6;i++) v[i]=arena_alloc(a,sizeof(char *)*(size_t)(n[i]+1));
    p->method=arena_alloc(a,sizeof(*p->method)*(size_t)(methods+1));
    for (int i=0;i<n[0];i++) v[0][i]=p->all_fns[i]->name;
    for (int i=0;i<n[1];i++) v[1][i]=(i<p->struct_count?p->all_structs[i]:p->all_enums[i-p->struct_count])->name;
    for (int i=0;i<p->impl_count;i++) for (int j=0;j<p->all_impls[i]->method_count;j++) {
        v[2][k]=p->all_impls[i]->methods[j]->name; p->method[k++]=(struct Method){p->all_impls[i],p->all_impls[i]->methods[j]};
    }
    for (int i=0;i<n[3];i++) v[3][i]=p->all_extern_fns[i]->name;
    p->variant=arena_alloc(a,sizeof(*p->variant)*(size_t)(variants+1));
    k=0; for (int i=0;i<p->enum_count;i++) for (int j=0;j<p->all_enums[i]->variant_count;j++) { p->variant[k]=(struct VariantOf){p->all_enums[i],j}; v[4][k++]=p->all_enums[i]->variants[j].name; }
    for (int i=0;i<n[5];i++) v[5][i]=p->all_impls[i]->target_type;
    NameIndex *to[6]={&p->fns,&p->types,&p->methods,&p->externs,&p->variants,&p->impls};
    for (int i=0;i<6;i++) *to[i]=by_name(a,v[i],n[i]);
}
/* serde_json is a package that is always there: its types are read when a module of the program names it. */
static void serde_package(Sema *s) {
    for (int i=0;i<s->p->module_count;i++) s->serde|=s->p->modules[i]->serde;
    if (!s->serde) return;
    int n=s->packages?s->packages->n:1;
    PackageSet *all=arena_alloc(s->a,sizeof(*all)); all->n=n+1; all->v=arena_alloc(s->a,sizeof(Package)*(size_t)(n+1));
    if (s->packages) memcpy(all->v,s->packages->v,sizeof(Package)*(size_t)n); else all->v[0]=(Package){.name="",.version=NULL};
    all->v[n]=(Package){.name="serde_json",.mount="serde_json",.entry="clack/serde_json.cl",.dir=".",.bundle=""};
    for (int i=0;i<=n;i++) {
        Package *k=&all->v[i]; PackageName *uses=arena_alloc(s->a,sizeof(PackageName)*(size_t)(k->use_count+1));
        if (k->use_count) memcpy(uses,k->uses,sizeof(PackageName)*(size_t)k->use_count);
        uses[k->use_count]=(PackageName){"serde_json",n}; k->uses=uses; k->use_count++;
    }
    bool *forbids=arena_alloc(s->a,sizeof(bool)*(size_t)(n+1)); memcpy(forbids,s->forbids,sizeof(bool)*(size_t)n); forbids[n]=false;
    s->forbids=forbids; s->packages=all; s->package=n;
    StrBuf text={0};
    for (int i=0;clack_serde_library[i];i++) sb_push_str(&text,clack_serde_library[i]);
    int id=sourceset_add_memory(s->ss,"clack/serde_json.cl",text.data,text.len);
    sb_free(&text);
    if (s->mod_count==s->mod_cap) {
        char **grown=arena_alloc(s->a,sizeof(char *)*(size_t)(s->mod_cap=s->mod_cap?2*s->mod_cap:16));
        if (s->mod_count) memcpy(grown,s->mods,sizeof(char *)*(size_t)s->mod_count);
        s->mods=grown;
    }
    s->mods[s->mod_count++]="serde_json";
    collect_file(s,id,"serde_json",(Span){0},".",0,NULL);
    s->package=0;
}
/* ---- what `#[serde(..)]` says ---- */
/* The function that `key = "path"` names; with `in`, the one of that name in the module at the path. */
static Item *serde_fn(Sema *s,Item *it,const char *arg,const char *key,const char *in) {
    size_t n=strlen(key); const char *at=arg?strstr(arg,key):NULL;
    while (at && ((at!=arg && at[-1]!=',') || strncmp(at+n,"=\"",2))) at=strstr(at+1,key);
    if (!at) return NULL;
    at+=n+2; const char *end=strchr(at,'"');
    if (!end) return NULL;
    Expr *e=arena_alloc(s->a,sizeof(*e)); memset(e,0,sizeof(*e));
    e->kind=EXPR_PATH; e->span=it->span; e->str_val=arena_strndup(s->a,at,(size_t)(end-at)); if (in) e->str_val=join_path(s,e->str_val,(char *)in);
    e->path_segs=arena_alloc(s->a,sizeof(char *)*16);
    for (const char *c=e->str_val;c && e->path_len<16;) {
        const char *to=strstr(c,"::");
        e->path_segs[e->path_len++]=arena_strndup(s->a,c,to?(size_t)(to-c):strlen(c)); c=to?to+2:NULL;
    }
    if (e->path_len<2) { e->kind=EXPR_IDENT; e->path_len=0; }
    s->fn=NULL; s->mod_name=it->module; s->self=it->name;
    Item *f=named_fn(s,e,ename(e),false);
    s->self=NULL; s->mod_name=NULL;
    return f && f->body?f:NULL;  /* what a list or an option has by itself, the compiler writes out */
}
static void serde_words(Sema *s,const Attr *a) {
    static const char *const words[]={"rename","rename_all","rename_all_fields","default","skip_serializing_if","skip","skip_serializing","skip_deserializing","flatten","tag",
        "content","untagged","deny_unknown_fields","alias","transparent","other","bound","crate","with","serialize_with","deserialize_with",NULL};
    bool quoted=false; int deep=0; const char *at=a->arg;
    for (const char *c=at;c && *c;) {
        size_t n=strcspn(c,"=(,"); bool known=false;
        for (int i=0;words[i];i++) known|=strlen(words[i])==n && !strncmp(c,words[i],n);
        if (n && !known) error(s,"CL3003",a->span,"this serde attribute is not supported",arena_strndup(s->a,c,n));
        for (;*c && (quoted || deep || *c!=',');c++) { if (*c=='"') quoted=!quoted; if (!quoted) deep+=(*c=='(')-(*c==')'); }
        if (*c) c++;
    }
}
static void serde_fields(Sema *s,Item *it,StructField *f,int n) {
    for (int i=0;i<n;i++) for (int j=0;j<f[i].attr_count;j++) if (eq(f[i].attrs[j].name,"serde")) {
        serde_words(s,&f[i].attrs[j]);
        Item *test=serde_fn(s,it,f[i].attrs[j].arg,"skip_serializing_if",NULL),*made=serde_fn(s,it,f[i].attrs[j].arg,"default",NULL);
        Item *write=serde_fn(s,it,f[i].attrs[j].arg,"serialize_with",NULL),*read=serde_fn(s,it,f[i].attrs[j].arg,"deserialize_with",NULL);
        if (!write) write=serde_fn(s,it,f[i].attrs[j].arg,"with","serialize");
        if (!read) read=serde_fn(s,it,f[i].attrs[j].arg,"with","deserialize");
        if (write) f[i].write_fn=write;
        if (read) f[i].read_fn=read;
        if (test) f[i].skip_if=test;
        if (made) f[i].default_fn=made;
    }
}
static void serde_item(Sema *s,Item *it) {
    for (int j=0;j<it->attr_count;j++) if (eq(it->attrs[j].name,"serde")) {
        serde_words(s,&it->attrs[j]);
        Item *made=serde_fn(s,it,it->attrs[j].arg,"default",NULL); if (made) it->default_fn=made;
    }
    serde_fields(s,it,it->fields,it->field_count);
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        for (int j=0;j<v->attr_count;j++) if (eq(v->attrs[j].name,"serde")) serde_words(s,&v->attrs[j]);
        serde_fields(s,it,v->struct_fields,v->struct_field_count);
    }
}
static void serde_names(Sema *s) {
    if (!s->serde) return;
    for (int i=0;i<s->p->struct_count;i++) serde_item(s,s->p->all_structs[i]);
    for (int i=0;i<s->p->enum_count;i++) serde_item(s,s->p->all_enums[i]);
}
/* For generic.c, which has names of its own for variables and types. */
static void from_item(Sema *s,const Item *from) { s->fn=NULL; s->env=NULL; s->mod_name=from?from->module:NULL; }
static Item *generic_fn(void *sema,const Item *from,Expr *e) { Sema *s=sema; from_item(s,from); Item *f=named_fn(s,e,ename(e),false); return f && f->kind==ITEM_FN && !in_c(s,f)?f:NULL; }
static void generic_use(void *sema,const Item *from,Item *it,Expr *e) { Sema *s=sema; from_item(s,from); for_all_to_use(s,it,s->fn?s->fn->module:s->mod_name,e); }
static Item *generic_c(void *sema,const Item *from,Expr *e) { Sema *s=sema; from_item(s,from); Item *f=named_fn(s,e,ename(e),false); return f && in_c(s,f)?f:NULL; }
static Item *generic_const(void *sema,const Item *from,Expr *e) {
    Sema *s=sema; from_item(s,from);
    if (std_item(s,e,'c')) return named_const(s,e,ename(e));
    return std_path(e) || resolve(s,s->p->all_consts,s->p->const_count,e,ename(e)).fits!=1?NULL:named_const(s,e,ename(e));
}
/* The number that a variant is given: what can be worked out here of literals, constants and other variants. */
static int64_t cut_to(const char *t,int64_t n) {
    int w=int_width(t); if (!w || w>=64) return n;
    uint64_t low=(uint64_t)n&((1ull<<w)-1); return *t=='i' && low>>(w-1)?(int64_t)(low|~((1ull<<w)-1)):(int64_t)low;
}
static bool worked_out(Sema *s,const Item *in,const Expr *e,int64_t *n,int depth) {
    int64_t a,b;
    if (!e || depth>32) return false;
    if (e->kind==EXPR_INT || e->kind==EXPR_CHAR) { *n=e->int_val; return true; }
    if (e->kind==EXPR_BLOCK && !e->stmt_count) return worked_out(s,in,e->tail_expr,n,depth+1);
    if (e->kind==EXPR_PATH && e->path_len>1 && integer(e->path_segs[e->path_len-2])) {
        const char *t=e->path_segs[e->path_len-2],*what=e->path_segs[e->path_len-1]; int w=int_width(t);
        if (eq(what,"BITS")) { *n=w; return true; }
        if ((!eq(what,"MAX") && !eq(what,"MIN")) || w>64 || (w==64 && *t=='u' && eq(what,"MAX"))) return false;
        int64_t top=*t=='u'?(int64_t)((1ull<<w)-1):(int64_t)((1ull<<(w-1))-1); *n=eq(what,"MAX")?top:*t=='u'?0:-top-1; return true;
    }
    if (e->kind==EXPR_IDENT || e->kind==EXPR_PATH) {
        Expr of=*e; Item *c=generic_const(s,in,&of);
        return c && c->kind==ITEM_CONST && worked_out(s,c,c->init_expr,n,depth+1);
    }
    if (e->kind==EXPR_CALL && !e->arg_count) {  /* `size_of::<u64>()` */
        const Expr *f=e->callee?e->callee:e->lhs; TypeExpr *of=f && f->targ_count==1?f->targs[0]:e->targ_count==1?e->targs[0]:NULL;
        if (!f || !eq(ename((Expr *)f),"size_of") || !of || of->kind!=TY_NAMED || of->raw) return false;
        *n=integer(of->name)?int_width(of->name)/8:eq(of->name,"f64")?8:eq(of->name,"f32") || eq(of->name,"char")?4:eq(of->name,"bool")?1:0;
        return *n>0;
    }
    if (e->kind==EXPR_CAST && operand((Expr *)e)->kind==EXPR_PATH && operand((Expr *)e)->path_len>1) {  /* `Kind::Count as usize` */
        const Expr *of=operand((Expr *)e);
        for (int i=0;i<s->p->enum_count;i++) for (int k=0;eq(s->p->all_enums[i]->name,of->path_segs[of->path_len-2]) && k<s->p->all_enums[i]->variant_count;k++) {
            const Item *en=s->p->all_enums[i]; if (!eq(en->variants[k].name,of->path_segs[of->path_len-1])) continue;
            *n=cut_to(e->cast_type?e->cast_type->name:NULL,en->numbered?en->variants[k].number:k); return e->cast_type && integer(e->cast_type->name);
        }
    }
    if (e->kind==EXPR_CAST) {
        if (!worked_out(s,in,operand((Expr *)e),n,depth+1) || !e->cast_type || !e->cast_type->name || !integer(e->cast_type->name)) return false;
        *n=cut_to(e->cast_type->name,*n); return true;
    }
    if (e->kind==EXPR_UNARY && worked_out(s,in,operand((Expr *)e),&a,depth+1)) {
        if (e->op==TOK_MINUS) { *n=(int64_t)(0-(uint64_t)a); return true; }
        return false;
    }
    if (e->kind!=EXPR_BINARY || !worked_out(s,in,e->lhs,&a,depth+1) || !worked_out(s,in,e->rhs,&b,depth+1)) return false;
    switch (e->op) {
    case TOK_PLUS: return !__builtin_add_overflow(a,b,n);
    case TOK_MINUS: return !__builtin_sub_overflow(a,b,n);
    case TOK_STAR: return !__builtin_mul_overflow(a,b,n);
    case TOK_SLASH: case TOK_PERCENT: if (!b || (b==-1 && a==INT64_MIN)) return false; *n=e->op==TOK_SLASH?a/b:a%b; return true;
    case TOK_AMP: *n=a&b; return true;
    case TOK_PIPE: *n=a|b; return true;
    case TOK_CARET: *n=a^b; return true;
    case TOK_SHL: if (b<0 || b>62) return false; *n=(int64_t)((uint64_t)a<<b); return true;
    case TOK_SHR: if (b<0 || b>62) return false; *n=a>>b; return true;
    default: return false;
    }
}
static void numbers(Sema *s) {
    for (int i=0;i<s->p->enum_count;i++) {
        Item *it=s->p->all_enums[i]; if (!it->numbered) continue;
        int64_t next=0;
        for (int k=0;k<it->variant_count;k++) {
            EnumVariant *v=&it->variants[k];
            if (v->value && !worked_out(s,it,v->value,&next,0)) error(s,"CL3003",v->value->span,"the number of a variant is made of literals and constants here",v->name);
            v->number=next;
            for (int j=0;j<k;j++) if (it->variants[j].number==next) { error(s,"CL3002",v->span,"two variants have the same number",v->name); break; }
            next=(int64_t)((uint64_t)next+1);
        }
    }
    s->fn=NULL; s->env=NULL; s->mod_name=NULL;
}
/* The lengths of arrays, as numbers from here on, and constants that are made of others. */
static void lengths(Sema *s) {
    for (int i=0;i<s->p->const_count;i++) {
        Item *c=s->p->all_consts[i]; int64_t n; TypeExpr *t=c->value_type;
        if (c->kind!=ITEM_CONST || !c->init_expr || c->init_expr->kind==EXPR_INT || !t || t->kind!=TY_NAMED || !integer(t->name) || t->raw) continue;
        if (!worked_out(s,c,c->init_expr,&n,0) || n<0 || cut_to(t->name,n)!=n) continue;
        Expr *is=arena_alloc(s->a,sizeof(*is)); *is=(Expr){.kind=EXPR_INT,.int_val=n,.num_suffix=t->name,.span=c->init_expr->span}; c->init_expr=is;
    }
    for (int i=0;i<s->p->module_count;i++) {
        ModuleAst *m=s->p->modules[i]; int64_t n; Item in={0};
        for (int j=0;j<m->array_count;j++) {
            TypeExpr *t=m->arrays[j]; if (t->array_len>=0 || !t->length) continue;
            in.module=(char *)stands_in(m,t->span);
            if (worked_out(s,&in,t->length,&n,0) && n>=0) { t->array_len=n; if (t->kind==TY_NAMED) { t->name=arena_alloc(s->a,24); snprintf(t->name,24,"%lld",(long long)n); t->array_len=0; } }
            else if (t->kind==TY_NAMED) error(s,"CL3003",t->span,"this is made of numbers and constants here",NULL);
        }
        for (int j=0;j<m->repeat_count;j++) {
            Expr *e=m->repeats[j]; in.module=(char *)stands_in(m,e->span);
            if (!worked_out(s,&in,e->rhs,&n,0) || n<0) continue;
            Expr *many=arena_alloc(s->a,sizeof(*many)); *many=(Expr){.kind=EXPR_INT,.int_val=n,.num_suffix="usize",.span=e->rhs->span}; e->rhs=many;
        }
    }
    s->fn=NULL; s->env=NULL; s->mod_name=NULL;
}
/* `Ord`, `Display`, `Iterator`, `Box` and so on. What the program calls the same goes before them. */
static void traits_of_language(Sema *s,bool methods) {
    StrBuf text={0};
    for (int i=0;clack_generic_library[i];i++) sb_push_str(&text,clack_generic_library[i]);
    for (int i=0;s->serde && clack_serde_traits[i];i++) sb_push_str(&text,clack_serde_traits[i]);
    for (int i=0;methods && methods_text[i];i++) sb_push_str(&text,methods_text[i]);
    for (int i=0;s->serde && s->std_used && clack_serde_std[i];i++) sb_push_str(&text,clack_serde_std[i]);
    uint32_t std=(uint32_t)text.len;
    for (int i=0;s->std_used && std_text[i];i++) sb_push_str(&text,std_text[i]);
    int id=sourceset_add_memory(s->ss,"clack/traits.cl",text.data,text.len);
    s->traits_file=s->p->traits_file=id;
    sb_free(&text);
    TokenList ts={0}; ModuleAst *m=NULL;
    s->library_file=s->p->library_file=id;
    if (clack_lex(s->a,&s->ss->files[id],false,&ts,s->d)) { if (s->std_used) std_tokens(s,&ts,std); m=clack_parse(s->a,&ts,id,NULL,s->d); }
    clack_token_list_free(&ts);
    if (!m) return;
    clack_closure_params(s->a,&m,1);
    for (int i=0;i<m->item_count;i++) {
        Item *it=m->items[i];
        if ((it->kind!=ITEM_STRUCT && it->kind!=ITEM_ENUM) || (!FIND(struct,it->name) && !FIND(enum,it->name) && !alias_named(s,it->name))) continue;
        if (eq(it->name,"Ordering")) continue;  /* the compiler itself means this one by the name: that of the program gets another, see like_library */
        char *was=it->name,*n=wrap(s,"",was,"__std"); it->name=n;
        for (int j=0;j<m->type_count;j++) if (eq(m->types[j]->name,was)) m->types[j]->name=n;
        for (int j=0;j<m->path_count;j++) { Expr *e=m->paths[j]; if (e->path_len) { if (eq(e->path_segs[0],was)) e->path_segs[0]=n; } else if (eq(e->str_val,was)) e->str_val=n; }
        for (int j=0;j<m->pat_count;j++) if (eq(m->pats[j]->name,was)) m->pats[j]->name=n;
        for (int j=0;j<m->item_count;j++) if (eq(m->items[j]->target_type,was)) m->items[j]->target_type=n;
    }
    collect(s,m,m->items,m->item_count,".",0);
    for (int i=0;i<m->item_count;i++) {
        Item *it=m->items[i]; const char *cut=strstr(it->name?it->name:"","__std");
        if (it->kind==ITEM_FN) it->swaps=attr(it,"swaps");
        if ((it->kind!=ITEM_STRUCT && it->kind!=ITEM_ENUM) || !cut || it->span.start<std) continue;
        it->source_name=arena_strndup(s->a,it->name,(size_t)(cut-it->name)); it->is_text=attr(it,"text"); it->is_pointer=attr(it,"pointer"); it->is_read_only=attr(it,"read_only");
    }
}
bool clack_sema_check(Arena *arena, SourceSet *ss, ModuleAst *root_mod,
                      const char *base_dir, const PackageSet *packages, SemaProgram *out_prog, DiagList *diags) {
    *out_prog=(SemaProgram){.library_file=-2,.traits_file=-2,.ss=ss};
    if (!root_mod) return false;
    Sema s={.a=arena,.ss=ss,.d=diags,.p=out_prog,.current=-1,.base_dir=base_dir?base_dir:".",.library_file=-2,
        .packages=packages && packages->n?packages:NULL};
    size_t some=sizeof(bool)*(size_t)(s.packages?packages->n:1);
    s.forbids=arena_alloc(arena,some); memset(s.forbids,0,some);
    collect(&s,root_mod,root_mod->items,root_mod->item_count,base_dir?base_dir:".",0);
    for (int i=1;s.packages && i<packages->n;i++) {
        const Package *k=&packages->v[i];
        s.package=i; s.base_dir=k->dir;
        int id=sourceset_load(ss,k->entry);
        if (s.mod_count==s.mod_cap) {
            char **grown=arena_alloc(arena,sizeof(char *)*(size_t)(s.mod_cap=s.mod_cap?2*s.mod_cap:16));
            if (s.mod_count) memcpy(grown,s.mods,sizeof(char *)*(size_t)s.mod_count);
            s.mods=grown;
        }
        s.mods[s.mod_count++]=arena_strdup(arena,k->mount);
        if (id<0) { error(&s,"CL3001",(Span){0},"cannot read the source of a package",k->entry); continue; }
        collect_file(&s,id,k->mount,(Span){0},k->dir,0,NULL);
    }
    s.package=0;
    serde_package(&s); s.traits_file=-1;
    std_names(&s); iter_makers(&s);
    clack_closure_params(arena,out_prog->modules,out_prog->module_count);
    bool abstract=s.std_used || s.packages || clack_cfg.whole,methods=s.std_used || clack_cfg.whole;
    for (int i=0;i<out_prog->module_count;i++) { abstract|=out_prog->modules[i]->abstract; methods|=out_prog->modules[i]->methods; }
    /* A type with an `iter()` or a `find()` of its own: whose it is has to be known of every value, also of one out of a tuple. */
    for (int i=0;i<out_prog->impl_count && !abstract;i++) for (int j=0;j<out_prog->all_impls[i]->method_count;j++) {
        const char *n=out_prog->all_impls[i]->methods[j]->name; abstract|=eq(n,"iter") || eq(n,"iter_mut") || eq(n,"into_iter") || eq(n,"find") || eq(n,"rfind");
    }
    clack_slice_program(&abstract,&methods);
    out_prog->whole=abstract && methods;
    if (abstract) traits_of_language(&s,methods);
    ordering(&s);
    unique_names(&s);
    if (not_by_hand(&s)) return false;
    one_name_each(&s); declared_alike(&s); uses_exist(&s); says_nothing(&s);
    serde_names(&s); numbers(&s); lengths(&s);
    if (abstract && !diags->error_count) {
        const GenericHost host={&s,generic_fn,generic_const,generic_c,generic_use,s.aliases};
        s.settled=s.named=true; clack_generics(arena,ss,out_prog,&host,diags);
        if (clack_watch && !diags->error_count) clack_watch->all(ss,out_prog);
        s.settled=s.named=false; memset(s.lookups,0,sizeof(s.lookups)); s.indexes=NULL; s.methods=NULL; s.known=NULL; s.known_hash=NULL; s.known_cap=s.known_count=0;  /* the program is another one now */
        s.fn=NULL; s.self=NULL; s.env=NULL;
    }
    if (abstract && diags->error_count) return false;  /* what is left has parts that only generic.c knows */
    s.named=true;
    int layouts=out_prog->struct_count+out_prog->enum_count;
    unsigned char *marks=arena_alloc(arena,layouts+1);
    memset(marks,0,layouts+1);
    for (int i=0;i<layouts;i++) layout_item(&s,i,marks);
    int n=out_prog->fn_count;
    s.effects=arena_alloc(arena,(n+1)*sizeof(unsigned));
    memset(s.effects,0,(n+1)*sizeof(unsigned));
    clack_slice_effects(ss,out_prog,s.effects,false);
    for (int i=0;i<out_prog->const_count;i++) {
        Item *c=out_prog->all_consts[i];
        s.mod_name=c->module; if (c->is_extern_c && !c->init_expr) continue;
        char *t=visit(&s,c->init_expr);
        if (c->value_type) check_type(&s,c->init_expr,type(&s,c->value_type),t);
    }
    s.mod_name=NULL;
    for (int i=0;i<out_prog->extern_fn_count;i++) check_function(&s,out_prog->all_extern_fns[i]);
    for (int i=0;i<n;i++) { s.current=i; check_function(&s,out_prog->all_fns[i]); }
    bool changed;
    do {
        changed=false;
        for (Call *c=s.calls;c;c=c->next) {
            unsigned old=s.effects[c->from];
            s.effects[c->from]|=s.effects[c->to];
            changed |= old!=s.effects[c->from];
        }
    } while (changed);
    clack_slice_effects(ss,out_prog,s.effects,true);
    for (Call *c=s.calls;c;c=c->next) {
        s.current=c->from; s.fn=out_prog->all_fns[c->from]; effects(&s,c->span,s.effects[c->to]);
    }
    /* Reject any mutual-recursion call cycle reachable from a #[total] function */
    for (int start=0;start<n;start++) {
        if (!out_prog->all_fns[start]->is_total) continue;
        unsigned char *vis=arena_alloc(arena,n+1);
        memset(vis,0,n+1);
        int *q=arena_alloc(arena,(n+1)*sizeof(int));
        int qh=0, qt=0;
        for (Call *c=s.calls;c;c=c->next) if (c->from==start && !vis[c->to]) { vis[c->to]=1; q[qt++]=c->to; }
        bool cyc=false;
        while (qh<qt && !cyc) {
            int u=q[qh++];
            if (u==start) { cyc=true; break; }
            for (Call *c=s.calls;c;c=c->next) if (c->from==u && !vis[c->to]) { vis[c->to]=1; q[qt++]=c->to; }
        }
        if (cyc) error(&s,"CL3104",out_prog->all_fns[start]->span,"recursive call cycle in #[total] function",out_prog->all_fns[start]->name);
    }
    if (s.std_used) {  /* of the library's C part, only what the program calls */
        int k=0;
        for (int i=0;i<out_prog->extern_fn_count;i++) { Item *f=out_prog->all_extern_fns[i]; if (f->span.file_id!=s.library_file || f->is_called) out_prog->all_extern_fns[k++]=f; }
        out_prog->extern_fn_count=k;
    }
    /* Functions that take a closure are in their callers now. */
    int left=0; for (int i=0;i<out_prog->fn_count;i++) if (!out_prog->all_fns[i]->takes_closure) out_prog->all_fns[left++]=out_prog->all_fns[i];
    out_prog->fn_count=left;
    for (int i=0;i<out_prog->impl_count;i++) { Item *it=out_prog->all_impls[i]; int k=0; for (int j=0;j<it->method_count;j++) if (!it->methods[j]->takes_closure) it->methods[k++]=it->methods[j]; it->method_count=k; }
    clack_index_names(arena,out_prog);
    return !diags->error_count;
}
