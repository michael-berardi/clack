/* Stage-0 name resolution, type and trust boundary checks. */
#include "clack.h"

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
    bool mut;
} Binding;
typedef struct Call {
    int from, to;
    Span span;
    struct Call *next;
} Call;
typedef struct {
    Arena *a;
    SemaProgram *p;
    SourceSet *ss;
    DiagList *d;
    Item *fn;
    Binding *env;
    int contract; /* 1: precondition, 2: postcondition */
    int current,depth,unsafe_depth;
    bool too_deep;
    bool forbid_unsafe;
    unsigned *effects;
    Call *calls;
    char *self;
    const char *base_dir;
    char *mod_name; /* module being collected; NULL for the root */
} Sema;
static void error(Sema *s, const char *code, Span sp, const char *msg, const char *note) {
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
static Item *find(Item **items,int n,const char *name) {
    for (int i=0;i<n;i++) if (eq(items[i]->name,last(name))) return items[i];
    return NULL;
}
#define FIND(k,n) find(s->p->all_##k##s,s->p->k##_count,n)
static void collect(Sema *, ModuleAst *, Item **, int, const char *, int);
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
static void load_mod(Sema *s,Item *it,const char *dir,int depth) {
    static const char *suffix[]={".clack",".cl",".rt",".rs","/mod.clack","/mod.cl"};
    char base[4096],path[4096];
    clack_path_join_buf(dir,it->name,base,sizeof(base));
    if (!it->mod_is_external) {
        char *outer=s->mod_name; s->mod_name=join_path(s,outer,it->name);
        collect(s,NULL,it->mod_items,it->mod_item_count,base,depth+1);
        s->mod_name=outer;
        return;
    }
    int id=-1;
    for (int pass=0;pass<2 && id<0;pass++) {
        if (pass && eq(dir,s->base_dir)) break;
        if (pass) clack_path_join_buf(s->base_dir,it->name,base,sizeof(base));
        for (int i=0;i<6;i++) {
            if (snprintf(path,sizeof(path),"%s%s",base,suffix[i]) >= (int)sizeof(path)) continue;
            if (!clack_file_exists(path)) continue;
            for (int j=0;j<s->ss->count;j++) if (eq(s->ss->files[j].path,path)) id=j;
            if (id<0) id=sourceset_load(s->ss,path);
            break;
        }
    }
    if (id<0 || id>=s->ss->count) {
        error(s,"CL3001",it->span,"cannot load module",it->name);
        return;
    }
    for (int i=0;i<s->p->module_count;i++) if (s->p->modules[i]->file_id==id) {
        error(s,"CL3001",it->span,"repeated or cyclic module",it->name);
        return;
    }
    SourceFile *sf=&s->ss->files[id];
    TokenList ts={0};
    if (!clack_lex(s->a,sf,sf->is_rust_dialect,&ts,s->d)) { clack_token_list_free(&ts); return; }
    ModuleAst *m=clack_parse(s->a,&ts,id,it->name,s->d);
    clack_token_list_free(&ts);
    if (!m) return;
    m->rust_dialect |= sf->is_rust_dialect;
    it->mod_items=m->items;
    it->mod_item_count=m->item_count;
    char *outer=s->mod_name; s->mod_name=join_path(s,outer,it->name);
    collect(s,m,m->items,m->item_count,base,depth+1);
    s->mod_name=outer;
}
static void duplicate(Sema *s,Span sp,const char *name) {
    error(s,"CL3002",sp,"duplicate definition",name);
}
static void function(Sema *s, ModuleAst *m, Item *f, bool external, bool axiom) {
    SemaProgram *p=s->p;
    f->source_name=f->name;
    f->module=s->mod_name;
    f->c_name=f->name;
    f->is_extern_c |= external;
    f->is_axiom |= axiom || attr(f,"axiom");
    f->is_total |= attr(f,"total") || (m && m->default_total);
    f->is_never_panics |= attr(f,"never_panics") || (m && m->default_never_panics);
    f->is_pure |= attr(f,"pure");
    f->is_unconfined |= attr(f,"unconfined");
    if (external || (f->is_extern_c && !f->body)) {
        if (!f->is_axiom) error(s,"CL5003",f->span,"extern \"C\" declaration requires explicit #[axiom]",
                                "Review the FFI contract before trusting it.");
        if (FIND(extern_fn,f->name)) duplicate(s,f->span,f->name);
        ADD(p->all_extern_fns,p->extern_fn_count,f);
    } else ADD(p->all_fns,p->fn_count,f);
}
/* A type is known by its name alone, so no two modules may define the same one. */
static void one_type(Sema *s,Item *it) {
    Item *other=FIND(struct,it->name);
    if (!other) other=FIND(enum,it->name);
    if (other && !same_module(other->module,it->module))
        error(s,"CL3002",it->span,"two modules define a type with this name; rename one",it->name);
}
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
static void collect(Sema *s, ModuleAst *m, Item **items, int count, const char *dir,int depth) {
    SemaProgram *p=s->p;
    if (depth>128) { error(s,"CL3001",(Span){0},"module nesting limit exceeded",NULL); return; }
    if (m) {
        ADD(p->modules,p->module_count,m);
        p->has_rust_dialect |= m->rust_dialect;
        s->forbid_unsafe |= m->forbid_unsafe;
    }
    for (int i=0;i<count;i++) {
        Item *it=items[i];
        if (!it) continue;
        it->module=s->mod_name; it->source_name=it->name;
        if (it->kind!=ITEM_IMPL && it->kind!=ITEM_USE && it->kind!=ITEM_EXTERN_BLOCK) {
            for (int j=0;j<i;j++) {
                Item *prev=items[j];
                if (prev && prev->kind!=ITEM_IMPL && prev->kind!=ITEM_USE && eq(prev->name,it->name))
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
            one_type(s,it);
            ADD(p->all_structs,p->struct_count,it); break;
        case ITEM_ENUM:
            for (int j=0;j<it->variant_count;j++) for (int k=0;k<j;k++)
                if (eq(it->variants[j].name,it->variants[k].name)) duplicate(s,it->variants[j].span,it->variants[j].name);
            it->is_linear |= attr(it,"linear");
            one_type(s,it);
            ADD(p->all_enums,p->enum_count,it); break;
        case ITEM_CONST: case ITEM_STATIC: ADD(p->all_consts,p->const_count,it); break;
        case ITEM_USE: if (it->use_path) add_use(s,it,"",it->use_path,strlen(it->use_path)); break;
        case ITEM_IMPL:
            ADD(p->all_impls,p->impl_count,it);
            for (int j=0;j<it->method_count;j++) {
                if (find(it->methods,j,it->methods[j]->name)) duplicate(s,it->methods[j]->span,it->methods[j]->name);
                function(s,m,it->methods[j],false,false);
                it->methods[j]->is_method=true;
            }
            break;
        case ITEM_EXTERN_BLOCK:
            for (int j=0;j<it->extern_fn_count;j++) function(s,m,it->extern_fns[j],true,it->is_axiom || attr(it,"axiom"));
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
static char *type_inner(Sema *,TypeExpr *);
static char *type(Sema *s,TypeExpr *t) {
    if (!t) return "()";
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
        char end[40]; snprintf(end,sizeof(end),";%lld]",(long long)t->array_len);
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
static void check_type(Sema *s,Expr *e,char *want,char *got) {
    if (!e || s->too_deep || unknown(want)) return;
    if (integer(want)) {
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
        bool neg=e->kind==EXPR_UNARY && e->op==TOK_MINUS && operand(e) && operand(e)->kind==EXPR_INT;
        if (e->kind==EXPR_INT || neg) {
            int width=atoi(want+1);
            int64_t n=neg?operand(e)->int_val:e->int_val;
            bool bad=neg && n==INT64_MIN;
            if (neg && !bad) n=-n;
            if (*want=='u' && n<0) bad=true;
            if (width>0 && width<64) {
                int64_t limit=INT64_C(1)<<(width-(*want=='i'));
                bad |= n>=limit || n < -limit;
            }
            if (bad) error(s,"CL3003",e->span,"integer literal outside target type range",want);
            e->resolved_type=want; return;
        }
    }
    bool want_fixed_arr = want && *deref(want)=='[' && strrchr(deref(want),';')!=NULL;
    if (want_fixed_arr && unknown(got)) {
        error(s,"CL3003",e->span,"cannot coerce unknown-length value into fixed-size array",want);
        return;
    }
    if (unknown(got)||eq(want,got)) return;
    /* A reference to something whose type is not known here, such as an element: code generation knows, and checks (refers_to). */
    if (!want_fixed_arr && *want=='&' && *got=='&' && unknown(deref(got)) && (strncmp(want,"&mut ",5) || !strncmp(got,"&mut ",5))) return;
    if (integer(want) && integer(got) && (e->kind==EXPR_BINARY || e->kind==EXPR_UNARY)) {
        if ((*want == 'i') == (*got == 'i') && int_width(got) <= int_width(want)) return;
    }
    if (eq(want,"f32") && e->kind==EXPR_FLOAT && (!e->num_suffix || eq(e->num_suffix,"f32"))) { e->resolved_type=want; return; }
    if (eq(want,"Self") || eq(got,"Self") || (*want=='&' && *got=='&' && eq(deref(want),deref(got)) && strncmp(want,"&mut ",5))) return;
    if ((eq(want,"String") && eq(got,"&str")) || (eq(want,"&str") && eq(got,"String"))) return;
    if (*deref(want)=='[' && *deref(got)=='[') {
        char *a=strrchr(want,';'),*b=strrchr(got,';');
        /* Allow [T; N] -> [T] slice coercion or matching [T; N] -> [T; N], never [T] -> [T; N]. */
        if (!a || (b && eq(a,b))) return;
    }
    char msg[256]; snprintf(msg,sizeof(msg),"type mismatch: expected %s, found %s",want,got);
    error(s,"CL3003",e->span,msg,NULL);
}
/* `near`: the item is of the module itself or was brought in by a `use`, rather than merely the only one of that name. */
typedef struct { Item *item; int fits; bool near; } Found;
static Found resolve(Sema *,Item **,int,Expr *,const char *);
static bool const_named(Sema *s,const char *name) { return name && resolve(s,s->p->all_consts,s->p->const_count,NULL,name).fits; }
static void bind(Sema *s,char *name,char *t,Span sp,bool mut) {
    if (!name || eq(name,"_")) return;
    if (s->contract) {
        bool hides=const_named(s,name);
        for (int i=0;s->fn && i<s->fn->param_count;i++) hides |= eq(s->fn->params[i].name,name);
        if (hides) error(s,"CL5004",sp,"contract binding shadows a parameter or constant",name);
    }
    Binding *b=arena_alloc(s->a,sizeof(*b));
    *b=(Binding){name,t,s->env,mut}; s->env=b;
}
static char *variant(Pattern *p) { return p ? (p->variant ? p->variant : p->name) : NULL; }
static EnumVariant *lookup_variant(Item *en,const char *name) {
    if (en) for (int i=0;i<en->variant_count;i++) if (eq(en->variants[i].name,last(name))) return &en->variants[i];
    return NULL;
}
static void pattern(Sema *s,Pattern *p,char *t,bool matching,bool mut) {
    if (!p || !enter(s,p->span)) return;
    EnumVariant *v=lookup_variant(FIND(enum,deref(t)),variant(p));
    if (p->kind==PAT_IDENT || (p->kind==PAT_ENUM && !p->sub_count && !p->variant)) {
        if (matching && const_named(s,p->name)) {
            diag_add_with_fix(s->d,DIAG_ERROR,"CL5001",p->span,
                "pattern binding shadows a constant", "This binds a fresh value, not a comparison. Use a guard to compare it.",
                p->span,"matched_value","rename the binding, then compare it to the constant in a guard");
        }
        if (!v) bind(s,p->name,t,p->span,mut||p->is_mut);
    }
    for (int i=0;i<p->sub_count;i++) {
        char *sub="_";
        if (v && i<v->tuple_count) sub=type(s,v->tuple_types[i]);
        if (v && p->field_names) for (int j=0;j<v->struct_field_count;j++)
            if (eq(v->struct_fields[j].name,p->field_names[i])) sub=type(s,v->struct_fields[j].type);
        pattern(s,p->subpats[i],sub,matching,mut);
    }
    s->depth--;
}
static bool plain(Pattern *p) {
    if (!p) return false;
    if (p->kind==PAT_WILDCARD || p->kind==PAT_IDENT) return true;
    if (p->kind!=PAT_TUPLE) return false;
    for (int i=0;i<p->sub_count;i++) if (!plain(p->subpats[i])) return false;
    return true;
}
static void exhaustive(Sema *s,Expr *e,char *t) {
    if (s->too_deep) return;
    if (!e->arm_count) { error(s,"CL3011",e->span,"empty match expression",NULL); return; }
    t=deref(t);
    Item *en=FIND(enum,t);
    bool boolean=eq(t,"bool"), option=eq(t,"Option"), result=eq(t,"Result");
    if (!en && !boolean && !option && !result) return;
    for (int i=0;i<(en ? en->variant_count : 2);i++) {
        char *v=en?en->variants[i].name:boolean?(i?"true":"false"):option?(i?"Some":"None"):(i?"Ok":"Err");
        bool covered=false;
        for (int j=0;j<e->arm_count;j++) {
            Pattern *p=e->arms[j].pat;
            if (!p || e->arms[j].guard) continue;
            if (p->kind==PAT_WILDCARD) return;
            if (p->kind==PAT_IDENT && !lookup_variant(en,p->name) && !(option && eq(p->name,"None"))) return;
            if (boolean && p->kind==PAT_BOOL && p->bool_val==(bool)i) covered=true;
            if (!boolean && eq(last(variant(p)),v)) {
                bool full=true;
                for (int k=0;k<p->sub_count;k++) full &= plain(p->subpats[k]);
                covered |= full;
            }
        }
        if (!covered) { error(s,"CL3004",e->span,"non-exhaustive match; missing case",v); break; }
    }
}
/* ---- which function or constant a path names ---- */
static const char *qualifier(Expr *e) { return e && e->path_len>1 ? e->path_segs[e->path_len-2] : NULL; }
static bool std_path(Expr *e) {
    return e && ((e->path_len>1 && eq(e->path_segs[0],"std")) || (e->str_val && !strncmp(e->str_val,"std::",5)));
}
/* Modules of the standard library, which may be written without the std:: prefix. */
static bool std_module(const char *n) {
    static const char *const mods[]={"fs","path","env","process","io","http","net","thread","sync","term","ipc","json","crypto",
        "sha256","encoding","hex","base64","time","math","ml","float","regex","unicode",NULL};
    for (int i=0;mods[i];i++) if (eq(n,mods[i])) return true;
    return false;
}
/* Later stages find an item by its name alone, so those that share one get distinct names here: the module path joins the
 * name. A function in a module named like a standard one is always renamed, or the library's would win. */
static void unique_among(Sema *s,Item **items,int n,Item **others,int other_n) {
    for (int i=0;i<n;i++) {
        Item *f=items[i];
        if (f->is_method || (f->is_extern_c && !f->body)) continue;
        const char *module=f->module?f->module:"root";
        bool shared=f->kind==ITEM_FN && f->module && std_module(last(module));
        for (int j=0;j<n && !shared && f->module;j++) shared=j!=i && !items[j]->is_method && eq(items[j]->source_name,f->source_name);
        for (int j=0;j<other_n && !shared;j++) shared=eq(others[j]->source_name,f->source_name);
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
static Item *in_module(Item **items,int n,const char *module,const char *name) {
    for (int i=0;i<n;i++) if (!items[i]->is_method && eq(items[i]->source_name,name) && same_module(items[i]->module,module)) return items[i];
    return NULL;
}
/* Takes `crate::`, `self::` and `super::` off a path. True if there was one: the rest then starts at *base exactly. */
static bool anchored(Sema *s,const char *here,const char **path,const char **base) {
    const char *p=*path; *base=NULL;
    if (!strncmp(p,"crate::",7)) { *path=p+7; return true; }
    bool found=false; *base=here;
    if (!strncmp(p,"self::",6)) { p+=6; found=true; }
    while (!strncmp(p,"super::",7)) {
        const char *up=*base,*cut=up?strrchr(up,':'):NULL;
        *base=cut?arena_strndup(s->a,up,(size_t)(cut-1-up)):NULL;
        p+=7; found=true;
    }
    *path=p;
    return found;
}
/* The item a whole path names, starting from `base`. */
static Item *at_path(Sema *s,Item **items,int n,const char *base,const char *path) {
    const char *name=last(path);
    size_t prefix=(size_t)(name-path);
    return in_module(items,n,join_path(s,base,prefix>=2?arena_strndup(s->a,path,prefix-2):NULL),name);
}
/* What `path` names through the `use`s of this module: `use a::b;`, `use a::b::name;` or `use a::b::*;`. One that says the
 * name wins over a `*`; two that name different items leave the name ambiguous. */
static Found imported(Sema *s,Item **items,int n,const char *here,const char *path) {
    const char *colon=strchr(path,':');
    size_t first=colon?(size_t)(colon-path):strlen(path);
    Found by[2]={{0},{0}};
    for (int i=0;i<s->p->use_count;i++) {
        Item *u=s->p->all_uses[i];
        if (!same_module(u->module,here)) continue;
        const char *from=u->use_path,*tail=last(from),*base;
        bool star=eq(tail,"*");
        if (!star) tail=u->name;
        char *full=NULL;
        if (star) { if (tail>=from+2) full=join_path(s,arena_strndup(s->a,from,(size_t)(tail-from-2)),path); }
        else if (strlen(tail)==first && !strncmp(tail,path,first)) full=join_path(s,from,colon?colon+2:NULL);
        if (!full) continue;
        const char *rest=full;
        bool fixed=anchored(s,here,&rest,&base);
        Item *it=at_path(s,items,n,base,rest);
        if (!it && !fixed) it=at_path(s,items,n,NULL,rest);
        if (it) { by[star].near=true; fit(&by[star],it); }
    }
    return by[by[0].fits?0:1];
}
static Found resolve(Sema *s,Item **items,int n,Expr *e,const char *name) {
    Found r={0};
    const char *here=s->fn?s->fn->module:s->mod_name,*base;
    if (!e || e->path_len<2) {
        for (int i=0;i<n;i++) if (!items[i]->is_method && eq(items[i]->name,name) && !eq(items[i]->source_name,name)) return (Found){items[i],1,true};
        Item *own=in_module(items,n,here,name);
        if (own) return (Found){own,1,true};
        r=imported(s,items,n,here,name);
        if (r.fits) return r;
        for (int i=0;i<n;i++) if (!items[i]->is_method && eq(items[i]->source_name,name)) fit(&r,items[i]);
        return r;
    }
    char *whole=NULL;
    for (int i=0;i<e->path_len;i++) whole=join_path(s,whole,e->path_segs[i]);
    const char *path=whole;
    if (anchored(s,here,&path,&base)) { r.item=at_path(s,items,n,base,path); r.fits=r.item!=NULL; return r; }
    r.item=at_path(s,items,n,here,path);
    if (r.item) { r.fits=1; return r; }
    r=imported(s,items,n,here,path);
    if (r.fits) return r;
    r.item=at_path(s,items,n,NULL,path);
    if (r.item) { r.fits=1; return r; }
    /* A module may also be named without the ones around it, as long as that leaves no doubt. */
    size_t q=strlen(path)-strlen(name)-2;
    for (int i=0;i<n;i++) {
        const char *m=items[i]->module; size_t len=m?strlen(m):0;
        if (items[i]->is_method || !eq(items[i]->source_name,name) || len<q+2) continue;
        if (!strncmp(m+len-q,path,q) && m[len-q-1]==':') fit(&r,items[i]);
    }
    return r;
}
static void rewrite(Sema *s,Expr *e,Item *found,const char *name) {
    if (!e || (eq(found->name,name) && e->path_len<2)) return;
    e->path_segs=arena_alloc(s->a,sizeof(char *)); e->path_segs[0]=found->name;
    e->path_len=1; e->str_val=found->name;
}
static Item *ambiguous(Sema *s,Expr *e,const char *name,bool report) {
    if (report) error(s,"CL3002",e?e->span:(Span){0},"ambiguous name; write the full module path before it",name);
    return NULL;
}
/* The function an expression names, or NULL. The expression is rewritten to that function's unique name. */
static Item *named_fn(Sema *s,Expr *e,const char *name,bool report) {
    if (!name || std_path(e)) return NULL;
    SemaProgram *p=s->p;
    Found fn=resolve(s,p->all_fns,p->fn_count,e,name),ext=resolve(s,p->all_extern_fns,p->extern_fn_count,e,name);
    const char *here=s->fn?s->fn->module:s->mod_name;
    if (ext.fits && fn.fits) {  /* the one in this module wins, as it does between two functions */
        if (same_module(ext.item->module,here) && !same_module(fn.item->module,here)) return NULL;
        if (ext.near && !fn.near) return NULL;
        if (!same_module(fn.item->module,here) && fn.near==ext.near && (!e || e->path_len<2)) return ambiguous(s,e,name,report);
    }
    if (fn.fits>1) return ambiguous(s,e,name,report);
    if (fn.item) { rewrite(s,e,fn.item,name); return fn.item; }
    const char *q=qualifier(e);
    if (ext.fits || (q && std_module(q))) return NULL;
    Item *any=NULL;
    for (int i=0;i<p->impl_count;i++) for (int j=0;j<p->all_impls[i]->method_count;j++) {
        Item *m=p->all_impls[i]->methods[j];
        if (!eq(m->name,name)) continue;
        if (q && eq(p->all_impls[i]->target_type,q)) return m;
        if (!any) any=m;
    }
    return any;
}
static Item *named_const(Sema *s,Expr *e,const char *name) {
    if (!name || std_path(e)) return NULL;
    Found c=resolve(s,s->p->all_consts,s->p->const_count,e,name);
    if (c.fits>1) return ambiguous(s,e,name,true);
    if (c.item && !eq(c.item->name,name)) rewrite(s,e,c.item,name);
    return c.item;
}
static Item *named_method(Sema *s,const char *name) {
    for (int i=0;i<s->p->fn_count;i++) if (s->p->all_fns[i]->is_method && eq(s->p->all_fns[i]->name,name)) return s->p->all_fns[i];
    return NULL;
}
static char *visit(Sema *,Expr *);
static char *lookup(Sema *s,Expr *e) {
    char *name=ename(e);
    if (e->path_len<2) for (Binding *b=s->env;b;b=b->next) if (eq(b->name,name)) return b->type;
    Item *c=named_const(s,e,name);
    if (c) return c->value_type?type(s,c->value_type):c->init_expr?c->init_expr->resolved_type:"_";
    if (s->contract==2 && eq(name,"result")) return type(s,s->fn->ret_type);
    if (e->path_len>1 && FIND(enum,e->path_segs[e->path_len-2])) return e->path_segs[e->path_len-2];
    if (eq(name,"None")) return "Option";
    if (named_fn(s,e,name,true) || (!std_path(e) && FIND(extern_fn,name))) return "fn";
    if (FIND(struct,name)) return name;
    for (int i=0;i<s->p->enum_count;i++) if (lookup_variant(s->p->all_enums[i],name)) return s->p->all_enums[i]->name;
    if (name && e->kind==EXPR_IDENT && *name>='a' && *name<='z' && !eq(name,"old") && !eq(name,"new"))
        error(s,"CL3005",e->span,"undefined variable",name);
    return "_";
}
static bool io_path(Expr *e) {
    if (!e) return false;
    static const char *const mods[]={"fs","process","io","http","net","thread","sync","term","ipc",NULL};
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
    if (target && target->kind!=EXPR_IDENT && target->kind!=EXPR_PATH) return true;
    if (target && ((target->path_len>1 && eq(target->path_segs[0],"std")) ||
        (target->str_val && !strncmp(target->str_val,"std::",5)))) return true;
    for (Binding *b=s->env;b;b=b->next)
        if (eq(name,b->name) && (eq(b->type,"fn") || unknown(b->type))) return true;
    static const char *const builtins[]={
        "drop","swap","replace","take","min","max","abs","sqrt","pow","exit","sleep",
        "size_of","align_of","black_box","print","println","eprint","eprintln","read_line",
        "assert","assert_eq","assert_ne","unimplemented","unreachable","prove","Self",NULL
    };
    for (int i=0;builtins[i];i++) if (eq(name,builtins[i])) return true;
    return false;
}
static void check_format(Sema *s,Expr *e) {
    if (!e->arg_count || !e->args[0] || e->args[0]->kind!=EXPR_STR) return;
    int slots=0;
    for (const char *p=e->args[0]->str_val;p && *p;p++) {
        if ((*p=='{' || *p=='}') && p[1]==*p) { p++; continue; }
        if (*p!='{') continue;
        const char *end=strchr(p+1,'}');
        if (!end) break;
        if (p[1]=='}' || p[1]==':') slots++;
        else return; /* named or positional formatting */
        p=end;
    }
    if (slots!=e->arg_count-1)
        error(s,"CL3012",e->span,"format placeholder count does not match argument count",NULL);
}
static char *call(Sema *s,Expr *e) {
    bool method=e->kind==EXPR_METHOD_CALL;
    Expr *target=e->callee ? e->callee : e->lhs;
    char *name=method ? ename(e) : target ? ename(target) : ename(e);
    name=(char*)last(name);
    bool macro=e->kind==EXPR_MACRO_CALL;
    if (macro && name) {
        size_t len=strlen(name);
        if (len && name[len-1]=='!') name=arena_strndup(s->a,name,len-1);
        if (eq(name,"println") || eq(name,"format")) check_format(s,e);
    }
    char *recv=method ? visit(s,target) : NULL;
    if (!method && target && target->kind!=EXPR_IDENT && target->kind!=EXPR_PATH) visit(s,target);
    if (method && s->contract==1 && eq(name,"new"))
        error(s,"CL5002",e->span,".new is not available inside requires",NULL);
    if (method && recv && *deref(recv)=='[' &&
        (eq(name,"push")||eq(name,"pop")||eq(name,"clear")||eq(name,"reserve")||
         eq(name,"truncate")||eq(name,"append")||eq(name,"insert")||eq(name,"remove")))
        error(s,"CL3003",e->span,"cannot resize fixed-size array or slice",deref(recv));
    if (eq(name,"panic") || eq(name,"todo") || eq(name,"unimplemented") || eq(name,"unreachable") ||
        (method && (eq(name,"unwrap") || eq(name,"expect") || eq(name,"unwrap_err"))) ||
        (macro && (eq(name,"assert") || eq(name,"assert_eq") || eq(name,"assert_ne")))) effects(s,e->span,1);
    bool io=io_path(target)||io_path(e);  /* as written: naming the function rewrites the path */
    Item *f=method?named_method(s,name):named_fn(s,target?target:e,name,true);
    if (f && !method) io=false;  /* a module of this program named like the library's; the function has its own effects */
    if (io || eq(name,"println")||eq(name,"println!")||eq(name,"print")||eq(name,"eprintln")||eq(name,"eprint")||eq(name,"read_line")) effects(s,e->span,2);
    if (f && s->fn && s->fn->is_total && !macro) {
        if (f==s->fn)
            error(s,"CL3104",e->span,"direct recursion in #[total] function",name);
        else if (!f->is_total)
            error(s,"CL3104",e->span,"#[total] function cannot call non-total function",name);
    }
    if (f && s->current>=0) {
        for (int i=0;i<s->p->fn_count;i++) if (s->p->all_fns[i]==f) {
            Call *c=arena_alloc(s->a,sizeof(*c));
            *c=(Call){s->current,i,e->span,s->calls}; s->calls=c;
        }
    }
    if (!f && !method && !std_path(target)) f=FIND(extern_fn,name);
    if (f && f->is_extern_c && s->forbid_unsafe)
        error(s,"CL3105",e->span,"extern C call disallowed under #![forbid(unsafe_code)]",name);
    else if (f && f->is_extern_c && !s->unsafe_depth)
        error(s,"CL3103",e->span,"extern C call requires an unsafe block",name);
    if (!method && eq(name,"spawn") && e->arg_count>=1 && e->args[0]) {
        char *cb=ename(e->args[0]);
        if (cb) {
            Item *cb_fn=named_fn(s,e->args[0],cb,false),*cb_ext=cb_fn?NULL:FIND(extern_fn,cb);
            if (cb_ext && cb_ext->is_extern_c && !s->unsafe_depth)
                error(s,"CL3103",e->args[0]->span,"extern C callback in thread::spawn requires an unsafe block",cb);
            if (cb_fn && cb_fn->param_count!=1)
                error(s,"CL3006",e->args[0]->span,"thread::spawn callback must take exactly one i64 argument",cb);
        }
    }
    int off=method && f && f->param_count && f->params[0].is_self;
    if (f && f->param_count!=e->arg_count+off && !method && e->kind!=EXPR_MACRO_CALL)
        error(s,"CL3006",e->span,"wrong number of arguments",name);
    for (int i=0;i<e->arg_count;i++) {
        char *t=visit(s,e->args[i]);
        if (f && i+off<f->param_count && !f->generic_count) check_type(s,e->args[i],type(s,f->params[i+off].type),t);
    }
    if (f) {
        if (f->ret_type && eq(f->ret_type->name,"Self")) {
            for (int i=0;i<s->p->impl_count;i++) {
                Item *it=s->p->all_impls[i];
                for (int j=0;j<it->method_count;j++) if (it->methods[j]==f) return it->target_type;
            }
        }
        return type(s,f->ret_type);
    }
    if (eq(name,"Some")) return "Option";
    if (eq(name,"Ok")||eq(name,"Err")) return "Result";
    if (eq(name,"len")||eq(name,"capacity")) return "usize";
    if (eq(name,"is_empty")||eq(name,"is_some")||eq(name,"is_ok")||eq(name,"contains")) return "bool";
    if (eq(name,"clone")) return deref(recv);
    if (eq(name,"format")||eq(name,"to_string")) return "String";
    if (eq(name,"vec")) return "Vec";
    if (eq(name,"panic") || eq(name,"todo") || eq(name,"unreachable") || eq(name,"unimplemented")) return "!";
    if (eq(name,"old") && e->arg_count) return e->args[0]->resolved_type;
    if (target && target->path_len>1) {
        char *owner=target->path_segs[target->path_len-2];
        if (FIND(enum,owner)||eq(name,"new")||eq(name,"from")||eq(owner,"Json")) return owner;
    }
    if (FIND(struct,name)) return name;
    for (int i=0;i<s->p->enum_count;i++) if (lookup_variant(s->p->all_enums[i],name)) return s->p->all_enums[i]->name;
    if (!method && !macro && !builtin_call(s,target,name))
        error(s,"CL3009",e->span,"undefined function",name);
    return "_";
}
static char *block(Sema *s,Expr *e) {
    Binding *save=s->env;
    char *t="()";
    for (int i=0;i<e->stmt_count;i++) {
        Stmt *st=e->stmts[i]; if (!st) continue;
        if (st->kind==STMT_LET) {
            char *init=visit(s,st->let_init);
            char *decl=st->let_type?type(s,st->let_type):init;
            check_type(s,st->let_init,decl,init);
            pattern(s,st->let_pat,unknown(decl)?init:decl,false,st->let_mut);
        } else if (st->kind==STMT_ITEM && st->item) {
            Item *it=st->item;
            bind(s,it->name,type(s,it->value_type),it->span,false);
            visit(s,it->init_expr);
        } else {
            char *v=visit(s,st->expr);
            if (st->kind==STMT_PROVE) check_type(s,st->expr,"bool",v);
            if (eq(v,"!")) t=v;
        }
    }
    if (e->tail_expr) t=visit(s,e->tail_expr);
    s->env=save; return t;
}
static bool writable(Sema *s,Expr *e) {
    if (!e || s->too_deep) return false;
    if (e->kind==EXPR_UNARY && e->op==TOK_STAR) {
        Expr *ptr=operand(e);
        return ptr && ptr->resolved_type && !strncmp(ptr->resolved_type,"&mut ",5);
    }
    if (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX) {
        Expr *base=e->lhs?e->lhs:e->callee;
        char *t=base?base->resolved_type:NULL;
        if (t && *t=='&') return !strncmp(t,"&mut ",5);
        return writable(s,base);
    }
    if (e->kind!=EXPR_IDENT && e->kind!=EXPR_PATH) return false;
    if (e->path_len<2) for (Binding *b=s->env;b;b=b->next) if (eq(b->name,ename(e))) return b->mut;
    Item *c=named_const(s,e,ename(e));
    return c && c->kind==ITEM_STATIC;
}
static char *infer(Sema *s,Expr *e) {
    char *a,*b,*name=ename(e);
    Binding *save=s->env;
    switch (e->kind) {
    case EXPR_INT: return e->num_suffix?e->num_suffix:e->resolved_type?e->resolved_type:"i64";
    case EXPR_FLOAT: return e->num_suffix ? e->num_suffix : "f64";
    case EXPR_CHAR: return "char";
    case EXPR_BOOL: return "bool";
    case EXPR_STR: return "&str";
    case EXPR_IDENT: case EXPR_PATH: return lookup(s,e);
    case EXPR_BLOCK: return block(s,e);
    case EXPR_UNARY:
        a=visit(s,operand(e));
        if (e->op==TOK_AMP) return wrap(s,e->is_mut_ref?"&mut ":"&",a,"");
        if (e->op==TOK_STAR) return deref(a);
        if (e->op==TOK_MINUS && eq(a,"bool")) error(s,"CL3003",e->span,"expected numeric operand",NULL);
        return a;
    case EXPR_ASSIGN: case EXPR_BINARY: case EXPR_RANGE:
        a=visit(s,e->lhs); b=visit(s,e->rhs);
        if (!s->too_deep && e->kind==EXPR_ASSIGN && !writable(s,e->lhs))
            error(s,"CL3008",e->span,"assignment to an immutable place","Use let mut or a mutable reference.");
        if (e->op==TOK_ANDAND || e->op==TOK_OROR) {
            check_type(s,e->lhs,"bool",a); check_type(s,e->rhs,"bool",b); return "bool";
        }
        if (e->op!=TOK_SHL && e->op!=TOK_SHR) {
            if (e->lhs && e->lhs->kind==EXPR_INT && integer(b)) { check_type(s,e->lhs,b,a); a=b; }
            else check_type(s,e->rhs,a,b);
        }
        if (e->kind==EXPR_ASSIGN) return "()";
        if (e->kind==EXPR_RANGE) return "Range";
        if (e->op>=TOK_LT && e->op<=TOK_GE && !unknown(a)) {
            char *da=deref(a);
            if (!integer(da) && !eq(da,"f32") && !eq(da,"f64") && !eq(da,"char") &&
                !eq(da,"bool") && !eq(da,"String") && !eq(da,"&str"))
                error(s,"CL3003",e->span,"ordering comparison not supported for this type",da);
        }
        if (e->op>=TOK_EQEQ && e->op<=TOK_GE) return "bool";
        if (eq(a,"bool") && e->op!=TOK_AMP && e->op!=TOK_PIPE && e->op!=TOK_CARET)
            error(s,"CL3003",e->span,"arithmetic on bool",NULL);
        return a;
    case EXPR_CAST: visit(s,operand(e)); return type(s,e->cast_type);
    case EXPR_CALL: case EXPR_MACRO_CALL: case EXPR_METHOD_CALL: return call(s,e);
    case EXPR_FIELD: {
        a=visit(s,e->lhs?e->lhs:e->callee);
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
        a=deref(visit(s,e->lhs)); b=visit(s,e->rhs);
        if (!unknown(b) && !integer(b)) error(s,"CL3003",e->span,"index must be an integer",NULL);
        if (a && *a=='[') return arena_strndup(s->a,a+1,strcspn(a+1,";]"));
        return "_";
    case EXPR_STRUCT_LIT: {
        if (eq(name,"Self")) name=s->self;
        if (e->path_len>=2) {
            Item *en=FIND(enum,e->path_segs[e->path_len-2]);
            if (en) {
                EnumVariant *v=NULL;
                for (int vi=0;vi<en->variant_count;vi++) if (eq(en->variants[vi].name,name)) { v=&en->variants[vi]; break; }
                for (int i=0;i<e->field_count;i++) {
                    FieldInit *f=&e->fields[i]; a=visit(s,f->value);
                    if (!v) continue;
                    int j=0; while (j<v->struct_field_count && !eq(f->name,v->struct_fields[j].name)) j++;
                    if (j==v->struct_field_count) error(s,"CL3007",f->span,"unknown field",f->name);
                    else check_type(s,f->value,type(s,v->struct_fields[j].type),a);
                    for (int k=0;k<i;k++) if (eq(f->name,e->fields[k].name)) duplicate(s,f->span,f->name);
                }
                return en->name;
            }
        }
        Item *it=FIND(struct,name);
        for (int i=0;i<e->field_count;i++) {
            FieldInit *f=&e->fields[i]; a=visit(s,f->value);
            if (!it) continue;
            int j=0; while (j<it->field_count && !eq(f->name,it->fields[j].name)) j++;
            if (j==it->field_count) error(s,"CL3007",f->span,"unknown field",f->name);
            else check_type(s,f->value,type(s,it->fields[j].type),a);
            for (int k=0;k<i;k++) if (eq(f->name,e->fields[k].name)) duplicate(s,f->span,f->name);
        }
        return name;
    }
    case EXPR_ARRAY_LIT: case EXPR_ARRAY_REPEAT: case EXPR_TUPLE: {
        a=visit(s,e->lhs); visit(s,e->rhs);
        for (int i=0;i<e->arg_count;i++) {
            b=visit(s,e->args[i]);
            if (!i) a=b;
            else if (e->kind==EXPR_ARRAY_LIT) check_type(s,e->args[i],a,b);
        }
        if (e->kind==EXPR_TUPLE) return e->arg_count?"tuple":"()";
        char end[40];
        Expr *len=e->rhs?e->rhs:e->arg_count>1?e->args[1]:NULL;
        if (e->kind==EXPR_ARRAY_LIT) snprintf(end,sizeof(end),";%d]",e->arg_count);
        else if (len && len->kind==EXPR_INT) snprintf(end,sizeof(end),";%lld]",(long long)len->int_val);
        else strcpy(end,"]");
        return wrap(s,"[",a,end);
    }
    case EXPR_IF:
        check_type(s,e->cond,"bool",visit(s,e->cond));
        a=visit(s,e->then_branch); b=visit(s,e->else_branch);
        if (!e->else_branch) return "()";
        check_type(s,e->else_branch,a,b); return unknown(a)?b:a;
    case EXPR_MATCH: {
        bool has_guard=false, has_unguarded_catchall=false;
        a=visit(s,e->cond?e->cond:e->lhs); b="!";
        for (int i=0;i<e->arm_count;i++) {
            MatchArm *arm=&e->arms[i]; pattern(s,arm->pat,a,true,false);
            if (arm->guard) has_guard=true;
            else if (!arm->pat || arm->pat->kind==PAT_WILDCARD || arm->pat->kind==PAT_IDENT)
                has_unguarded_catchall=true;
            check_type(s,arm->guard,"bool",visit(s,arm->guard));
            char *body=visit(s,arm->body);
            check_type(s,arm->body,b,body); if (unknown(b)) b=body;
            s->env=save;
        }
        if (has_guard && !has_unguarded_catchall) effects(s,e->span,1);
        exhaustive(s,e,a); return b;
    }
    case EXPR_FOR: case EXPR_LOOP: case EXPR_WHILE:
        if (s->fn && s->fn->is_total && e->kind!=EXPR_FOR)
            error(s,"CL3104",e->span,"unbounded loop not allowed in #[total] function (no termination measure)",NULL);
        if (e->for_iter) {
            visit(s,e->for_iter);
            bind(s,e->for_var,e->for_iter->kind==EXPR_RANGE && e->for_iter->lhs ? e->for_iter->lhs->resolved_type:"_",e->span,false);
        }
        check_type(s,e->cond,"bool",visit(s,e->cond));
        check_type(s,e->invariant_expr,"bool",visit(s,e->invariant_expr));
        visit(s,e->then_branch?e->then_branch:e->tail_expr); s->env=save; return "()";
    case EXPR_UNSAFE:
        if (s->forbid_unsafe)
            error(s,"CL3105",e->span,"unsafe block disallowed under #![forbid(unsafe_code)]",NULL);
        s->p->unsafe_block_count++;
        s->unsafe_depth++;
        a=(e->stmt_count || e->tail_expr)?block(s,e):visit(s,e->then_branch?e->then_branch:operand(e));
        s->unsafe_depth--;
        return a;
    case EXPR_TRY: {
        visit(s,operand(e));
        const char *rt = s->fn && s->fn->ret_type ? s->fn->ret_type->name : NULL;
        if (!rt || (!eq(rt,"Result") && !eq(rt,"Option"))) effects(s,e->span,1);
        return "_";
    }
    case EXPR_RETURN: case EXPR_BREAK: case EXPR_CONTINUE: {
        Expr *v=operand(e); a=visit(s,v);
        if (e->kind==EXPR_RETURN && s->fn) check_type(s,v?v:e,type(s,s->fn->ret_type),a);
        return "!";
    }
    case EXPR_CLOSURE: {
        Item *outer=s->fn;
        for (int i=0;i<e->closure_param_count;i++) {
            Param *p=&e->closure_params[i]; bind(s,p->name,p->type?type(s,p->type):"_",p->span,p->is_mut);
        }
        visit(s,e->then_branch?e->then_branch:e->tail_expr?e->tail_expr:operand(e));
        s->env=save; s->fn=outer; return "fn";
    }
    }
    return "_";
}
static char *visit(Sema *s,Expr *e) {
    if (!e) return "()";
    if (!enter(s,e->span)) return "_";
    char *t=infer(s,e);
    s->depth--;
    return e->resolved_type=t?t:"_";
}
static void check_function(Sema *s,Item *f) {
    s->fn=f; s->env=NULL; s->self=NULL;
    for (int i=0;i<s->p->impl_count;i++) {
        Item *it=s->p->all_impls[i];
        for (int j=0;j<it->method_count;j++) if (it->methods[j]==f) s->self=it->target_type;
    }
    for (int i=0;i<f->param_count;i++) {
        Param *p=&f->params[i];
        for (Binding *b=s->env;b;b=b->next) if (eq(b->name,p->name)) duplicate(s,p->span,p->name);
        char *t=p->is_self && s->self?s->self:type(s,p->type);
        if (p->is_self && p->self_ref) t=wrap(s,p->self_mut?"&mut ":"&",t,"");
        bind(s,p->name,t,p->span,p->is_mut);
    }
    s->contract=1;
    for (int i=0;i<f->requires_count;i++) check_type(s,f->requires_clauses[i],"bool",visit(s,f->requires_clauses[i]));
    s->contract=2;
    for (int i=0;i<f->ensures_count;i++) check_type(s,f->ensures_clauses[i],"bool",visit(s,f->ensures_clauses[i]));
    s->contract=0;
    if (f->body) check_type(s,f->body,type(s,f->ret_type),visit(s,f->body));
}
/* Traverse by-value layout edges only: references and heap containers
 * terminate the walk. A gray node is already on the current layout path. */
static void layout_type(Sema *,TypeExpr *,unsigned char *);
static void layout_item(Sema *s,int index,unsigned char *marks) {
    int n=s->p->struct_count;
    Item *it=index<n?s->p->all_structs[index]:s->p->all_enums[index-n];
    if (marks[index]==1) error(s,"CL3010",it->span,"recursive type has infinite size",it->name);
    if (marks[index]) return;
    marks[index]=1;
    for (int i=0;i<it->field_count;i++) layout_type(s,it->fields[i].type,marks);
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        for (int j=0;j<v->tuple_count;j++) layout_type(s,v->tuple_types[j],marks);
        for (int j=0;j<v->struct_field_count;j++) layout_type(s,v->struct_fields[j].type,marks);
    }
    marks[index]=2;
}
static void layout_type(Sema *s,TypeExpr *t,unsigned char *marks) {
    if (!t || !enter(s,t->span)) return;
    if (t->kind==TY_ARRAY) layout_type(s,t->inner,marks);
    if (t->kind==TY_NAMED) {
        int n=s->p->struct_count;
        for (int i=0;i<n+s->p->enum_count;i++) {
            Item *it=i<n?s->p->all_structs[i]:s->p->all_enums[i-n];
            if (eq(it->name,last(t->name))) layout_item(s,i,marks);
        }
    }
    if (t->kind==TY_TUPLE || (t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result"))))
        for (int i=0;i<t->arg_count;i++) layout_type(s,t->args[i],marks);
    s->depth--;
}
bool clack_sema_check(Arena *arena, SourceSet *ss, ModuleAst *root_mod,
                      const char *base_dir, SemaProgram *out_prog, DiagList *diags) {
    *out_prog=(SemaProgram){0};
    if (!root_mod) return false;
    Sema s={.a=arena,.ss=ss,.d=diags,.p=out_prog,.current=-1,.base_dir=base_dir?base_dir:"."};
    collect(&s,root_mod,root_mod->items,root_mod->item_count,base_dir?base_dir:".",0);
    unique_names(&s);
    int layouts=out_prog->struct_count+out_prog->enum_count;
    unsigned char *marks=arena_alloc(arena,layouts+1);
    memset(marks,0,layouts+1);
    for (int i=0;i<layouts;i++) layout_item(&s,i,marks);
    int n=out_prog->fn_count;
    s.effects=arena_alloc(arena,(n+1)*sizeof(unsigned));
    memset(s.effects,0,(n+1)*sizeof(unsigned));
    for (int i=0;i<out_prog->const_count;i++) {
        Item *c=out_prog->all_consts[i];
        s.mod_name=c->module;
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
    return !diags->error_count;
}
