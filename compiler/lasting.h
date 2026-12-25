/* What lives as long as the program runs. `b"abc"`, `&[1, 2]` of constants and `const X: &[T] = &[..]` are `&'static` in Rust. Here they are
 * data of the C file, written out as such where C can, and otherwise made the first time somebody asks. mir.c asks
 * `clack_lasts` whether a reference to e is one to such data; what it says yes to, `lasting` below has to provide. */
static Text lasting(CG *g,Expr *e,Text t,const Item *of);

typedef struct { const SemaProgram *p; bool (*local)(void *,const Expr *); void *at; int deep; } Lasts;
static Item *type_named(const SemaProgram *p,const char *n) {
    int i=clack_named(&p->types,n);
    return i<0?NULL:i<p->struct_count?p->all_structs[i]:p->all_enums[i-p->struct_count];
}
/* A type that can be changed behind a `&`, or that has a `drop`: every use of such a constant is a value of its own. */
static bool type_lasts(const SemaProgram *p,const TypeExpr *t,int deep) {
    if (!t) return true;
    if (deep>12 || t->kind==TY_INFER || t->kind==TY_DYN) return false;
    if (t->kind!=TY_NAMED) { if (t->kind==TY_REF) return !t->is_mut; for (int i=0;i<t->arg_count && t->kind==TY_TUPLE;i++) if (!type_lasts(p,t->args[i],deep+1)) return false; return type_lasts(p,t->inner,deep+1); }
    if (clack_is_sync_type(t->name) || eq(t->name,"Json") || eq(t->name,"JoinHandle")) return false;
    for (int i=0;i<t->arg_count;i++) if (!type_lasts(p,t->args[i],deep+1)) return false;
    Item *it=type_named(p,t->name); if (!it) return true;
    if (it->on_drop || ((it->span.file_id==p->library_file || it->span.file_id==p->traits_file) && !starts(t->name,"Duration") && !starts(t->name,"Ordering") && !starts(t->name,"PhantomData"))) return false;
    for (int i=0;i<it->field_count;i++) if (!type_lasts(p,it->fields[i].type,deep+1)) return false;
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        for (int j=0;j<v->tuple_count;j++) if (!type_lasts(p,v->tuple_types[j],deep+1)) return false;
        for (int j=0;j<v->struct_field_count;j++) if (!type_lasts(p,v->struct_fields[j].type,deep+1)) return false;
    }
    return true;
}
static Item *constant_named(const Lasts *l,const Expr *e) {
    if (!e || (e->kind!=EXPR_IDENT && e->kind!=EXPR_PATH) || (e->path_len<2 && !e->names_item && l->local(l->at,e))) return NULL;
    Item *c=find(l->p->all_consts,l->p->const_count,last(e->str_val));
    return c && c->kind==ITEM_CONST && c->init_expr?c:NULL;
}
static bool literal_bytes(const Expr *e) { return e && e->kind==EXPR_METHOD_CALL && eq(e->method_name,"as_bytes") && !e->arg_count && e->callee && e->callee->kind==EXPR_STR; }
static bool each_lasts(Lasts *l,const Expr *e);
static bool it_lasts(Lasts *l,const Expr *e) {
    if (!e || ++l->deep>64) return false;
    const Expr *of=e->lhs?e->lhs:e->rhs?e->rhs:e->callee; const Item *it;
    if (clack_constant(e) || e->kind==EXPR_STR || literal_bytes(e)) return true;
    switch (e->kind) {
    case EXPR_IDENT: case EXPR_PATH: {
        const Item *c=constant_named(l,e); if (c) return type_lasts(l->p,c->value_type,0);
        if (e->path_len<2) return eq(e->str_val,"None") && !l->local(l->at,e);
        it=type_named(l->p,e->path_segs[e->path_len-2]);
        return it && !it->on_drop && variant((Item *)it,last(e->str_val),NULL);
    }
    case EXPR_UNARY: return (e->op==TOK_AMP && !e->is_mut_ref) || e->op==TOK_MINUS || e->op==TOK_BANG?it_lasts(l,of):false;
    case EXPR_CAST: return e->cast_type && e->cast_type->kind==TY_NAMED && number_type(e->cast_type->name) && it_lasts(l,of);
    case EXPR_BINARY:
        switch (e->op) {
        case TOK_PLUS: case TOK_MINUS: case TOK_STAR: case TOK_AMP: case TOK_PIPE: case TOK_CARET: case TOK_SHL: case TOK_SHR: return it_lasts(l,e->lhs) && it_lasts(l,e->rhs);
        default: return false;
        }
    case EXPR_ARRAY_LIT: case EXPR_TUPLE: return e->arg_count && each_lasts(l,e);
    case EXPR_ARRAY_REPEAT: return e->lhs && it_lasts(l,e->lhs);
    case EXPR_STRUCT_LIT:
        it=type_named(l->p,last(e->str_val)); if (!it && e->path_len>1) it=type_named(l->p,e->path_segs[e->path_len-2]);
        if (!it || it->on_drop || e->rhs) return false;
        for (int i=0;i<e->field_count;i++) if (!it_lasts(l,e->fields[i].value)) return false;
        return each_lasts(l,e);
    case EXPR_CALL: {
        const Expr *f=e->callee?e->callee:e->lhs; if (!f || (f->kind!=EXPR_IDENT && f->kind!=EXPR_PATH)) return false;
        const char *n=last(f->str_val);
        if (f->path_len<2) { if (!(eq(n,"Some") || eq(n,"Ok") || eq(n,"Err")) || f->names_item || l->local(l->at,f)) return false; }
        else { it=type_named(l->p,f->path_segs[f->path_len-2]); if (!it || it->on_drop || !variant((Item *)it,n,NULL)) return false; }
        return each_lasts(l,e);
    }
    default: return false;
    }
}
static bool each_lasts(Lasts *l,const Expr *e) { for (int i=0;i<e->arg_count;i++) if (!it_lasts(l,e->args[i])) return false; return true; }
bool clack_lasts(const SemaProgram *p,const Expr *e,bool (*local)(void *,const Expr *),void *at) {
    if (clack_empty_list(e)) return true;
    Lasts l={p,local,at,0}; return it_lasts(&l,e);
}
bool clack_type_lasts(const SemaProgram *p,const TypeExpr *t) { return type_lasts(p,t,0); }

static bool is_variable(void *at,const Expr *e) { CG *g=at; return lookup(g->vars,e->str_val).code!=NULL; }
/* The first value of a constant or a `static`: all that is lent in there lasts, also what a `const fn` gives. */
static bool in_constant(CG *g) { return g->constant || (g->fn && g->fn->for_static); }
static bool lent_for_good(CG *g,Expr *e) {
    if (!e || clack_constant(e) || clack_empty_list(e)) return false;  /* unary() has those */
    if (g->constant && !a_place(e)) return true;
    if (clack_lasts(g->p,e,is_variable,g)) return true;
    return in_constant(g) && (e->kind==EXPR_ARRAY_LIT || e->kind==EXPR_ARRAY_REPEAT || e->kind==EXPR_STRUCT_LIT || e->kind==EXPR_TUPLE || e->kind==EXPR_CALL || e->kind==EXPR_METHOD_CALL || e->kind==EXPR_MACRO_CALL);
}
/* e as what C takes for the first value of a `static`, or NULL. What it refers to goes before it into `b`. */
static Text object(CG *g,StrBuf *b,Text ct,Text form) {
    if (!form) return NULL;
    Text n=fmt(g,"cl_kept%d",++g->kept); sb_printf(b,"static %s %s = %s;\n",ct,n,form); return n;
}
static Text form(CG *g,StrBuf *b,Expr *e,Text t);
static Text list_form(CG *g,StrBuf *b,Expr *e,Text t) {
    Text et=arg(g,t,0); if (!known(et) || unsaid(et) || strchr(et,'$') || empty(et)) return NULL;
    Text ct=storage(g,et),n; long long count=e->arg_count; StrBuf all={0}; bool ok=true,zero=true;
    if (e->kind==EXPR_ARRAY_REPEAT) {
        Lasts l={g->p,is_variable,g,0}; Item *c=constant_named(&l,e->rhs); const Expr *many=c?c->init_expr:e->rhs;
        if (!many || many->kind!=EXPR_INT || many->int_val<=0) return NULL;
        count=many->int_val; Text one=form(g,b,e->lhs,et); if (!one) return NULL;
        zero=eq(one,"INT64_C(0)") || eq(one,"UINT64_C(0)") || eq(one,"false") || eq(one,"0") || (strstr(one,"INT64_C(0))") && *one=='(');
        if (!zero && count>1024) return NULL;
        for (long long i=0;i<count && !zero;i++) sb_printf(&all,"%s%s",i?", ":"",one);
    } else {
        zero=!count;
        for (int i=0;i<e->arg_count && ok;i++) { Text one=form(g,b,e->args[i],et); if (one) sb_printf(&all,"%s%s",i?", ":"",one); else ok=false; }
    }
    if (!ok) { sb_free(&all); return NULL; }
    if (!count) { sb_free(&all); return fmt(g,"{NULL, 0, 0, sizeof(%s)}",ct); }
    n=fmt(g,"cl_kept%d",++g->kept);
    if (zero) sb_printf(b,"static %s %s[%lld];\n",ct,n,count); else sb_printf(b,"static %s %s[] = {%s};\n",ct,n,all.data);
    sb_free(&all);
    return fmt(g,"{(uint8_t *)%s, %lld, %lld, sizeof(%s)}",n,count,count,ct);
}
static Text fields_form(CG *g,StrBuf *b,Expr *e,StructField *f,int n) {
    StrBuf all={0}; sb_push_char(&all,'{'); int count=0;
    for (int i=0;i<n;i++) if (!f[i].is_ghost) {
        Expr *v=NULL; for (int j=0;j<e->field_count;j++) if (eq(e->fields[j].name,f[i].name)) v=e->fields[j].value;
        Text t=type(g,f[i].type),one=empty(t)?"0":v?form(g,b,v,t):NULL;
        if (!one) { sb_free(&all); return NULL; }
        sb_printf(&all,"%s.%s = %s",count++?", ":"",ident(g,f[i].name),one);
    }
    if (!count) sb_push_str(&all,"0");
    sb_push_char(&all,'}'); return save(g,&all);
}
static Text variant_form(CG *g,StrBuf *b,Expr *e,Item *it,Text n) {
    int tag=0; EnumVariant *v=it && it->kind==ITEM_ENUM && !it->on_drop?variant(it,n,&tag):NULL;
    if (!v) return NULL;
    if (v->struct_field_count) { Text f=fields_form(g,b,e,v->struct_fields,v->struct_field_count); return f?fmt(g,"{.tag = %d, .u = {.%s = %s}}",tag,ident(g,v->name),f):NULL; }
    if (!v->tuple_count) return fmt(g,"{.tag = %d}",tag);
    if (e->arg_count!=v->tuple_count) return NULL;
    Text all="";
    for (int i=0;i<v->tuple_count;i++) { Text t=type(g,v->tuple_types[i]),one=empty(t)?"0":form(g,b,e->args[i],t); if (!one) return NULL; all=join_arg(g,all,fmt(g,".f%d = %s",i,one)); }
    return fmt(g,"{.tag = %d, .u = {.%s = {%s}}}",tag,ident(g,v->name),all);
}
static Text number_form(CG *g,Expr *e,Text t) {
    StrBuf unused={0},*out=g->out; Drop *drops=g->drops; DiagList *diags=g->diags; bool failed=g->failed;
    struct Lend *lent=g->lends,*from=g->lends_from; g->lends_from=lent;
    g->out=&unused; g->diags=NULL;
    Value x=adapt(g,expr(g,e,t),t,e);
    bool ok=!g->failed && !unused.len && eq(x.type,t) && !wide(t) && !strstr(x.code,"cl_") && !strstr(x.code,"clack_") && !strstr(x.code,"v_") && !strstr(x.code,"p_") && !strstr(x.code,".");
    if (!ok && !g->failed && !unused.len && eq(x.type,t) && floating(t) && e->kind==EXPR_FLOAT) ok=true;
    g->out=out; g->drops=drops; g->diags=diags; g->failed=failed; g->lends=lent; g->lends_from=from; sb_free(&unused);
    return ok?x.code:NULL;
}
static Text form(CG *g,StrBuf *b,Expr *e,Text t) {
    if (!e || !known(t) || unsaid(t) || strchr(t,'$')) return NULL;
    Lasts l={g->p,is_variable,g,0}; Item *c=constant_named(&l,e);
    if (c) {
        Text is=c->value_type?type(g,c->value_type):t; if (!eq(is,t)) return NULL;
        Binding *here=g->vars; g->vars=NULL; Text r=form(g,b,c->init_expr,t); g->vars=here; return r;
    }
    if (integer(t) || floating(t) || eq(t,"bool") || eq(t,"char")) return number_form(g,e,t);
    if (e->kind==EXPR_BLOCK && !e->stmt_count && e->tail_expr) return form(g,b,e->tail_expr,t);
    if (string(t)) {
        while (e->kind==EXPR_UNARY && e->op==TOK_AMP) e=operand(e);
        size_t n=e->kind==EXPR_STR?e->str_len:0;
        return e->kind==EXPR_STR?fmt(g,"{(char *)%s, %zu, 0}",quote_n(g,e->str_val,n),n):NULL;
    }
    if (a_slice(t)) {
        if (literal_bytes(e)) return form(g,b,e,behind_type(g,t));
        return e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref?form(g,b,operand(e),behind_type(g,t)):NULL;
    }
    if (*t=='&') {
        if (literal_bytes(e)) { Text n=object(g,b,"ClackVec",form(g,b,e,t+1)); return n?fmt(g,"&%s",n):NULL; }
        if (e->kind!=EXPR_UNARY || e->op!=TOK_AMP || e->is_mut_ref || empty(t+1)) return NULL;
        Text n=object(g,b,storage(g,t+1),form(g,b,operand(e),t+1)); return n?fmt(g,"&%s",n):NULL;
    }
    if (literal_bytes(e) && eq(t,"Vec<u8>")) { size_t n=e->callee->str_len; return fmt(g,"{(uint8_t *)%s, %zu, %zu, 1}",quote_n(g,e->callee->str_val,n),n,n); }
    if (generic(t,"Vec") && (e->kind==EXPR_ARRAY_LIT || e->kind==EXPR_ARRAY_REPEAT)) return list_form(g,b,e,t);
    Expr *f=e->kind==EXPR_CALL?e->callee?e->callee:e->lhs:e; Text n=f?last(f->str_val):NULL;
    if (option(t)) {
        if (e->kind!=EXPR_CALL) return eq(n,"None") && (e->kind==EXPR_IDENT || e->kind==EXPR_PATH)?"{0}":NULL;
        Text in=eq(n,"Some") && e->arg_count==1?form(g,b,e->args[0],arg(g,t,0)):NULL; return in?some_form(g,t,in):NULL;
    }
    if (generic(t,"Tuple") && e->kind==EXPR_TUPLE) {
        Text all="";
        for (int i=0;i<e->arg_count;i++) { Text at=arg(g,t,i),one=at?empty(at)?"0":form(g,b,e->args[i],at):NULL; if (!one) return NULL; all=join_arg(g,all,one); }
        return fmt(g,"{%s}",all);
    }
    Item *it=user_type(g,t); if (!it || it->on_drop) return NULL;
    if (it->kind==ITEM_ENUM) return e->kind==EXPR_IDENT || e->kind==EXPR_PATH || e->kind==EXPR_CALL || e->kind==EXPR_STRUCT_LIT?variant_form(g,b,e,it,n):NULL;
    return e->kind==EXPR_STRUCT_LIT && !e->rhs?fields_form(g,b,e,it->fields,it->field_count):NULL;
}
/* The name of what e is, made once: `of` is the constant with that value, which every function shares. */
static Text lasting(CG *g,Expr *e,Text t,const Item *of) {
    for (struct Kept *k=g->all_kept;k && of;k=k->next) if (k->of==of && eq(k->type,t)) { if (k->make) line(g,"%s();",k->make); return k->name; }
    StrBuf b={0}; Text n=object(g,&b,storage(g,t),form(g,&b,e,t)),make=NULL;
    if (!n) {
        b.len=0; n=fmt(g,"cl_kept%d",++g->kept); make=fmt(g,"%s_make",n);
        StrBuf body={0},*out=g->out; Drop *drops=g->drops,*loop=g->loop_mark; int indent=g->indent,loops=g->loops; bool dead=g->dead,tmp=g->lent_tmp;
        struct Lend *lent=g->lends,*from=g->lends_from; g->lends=g->lends_from=NULL;
        Text sl=g->stop_label; g->stop_label="cl_once_stop";
        g->out=&body; g->indent=2; g->drops=NULL; g->loop_mark=NULL; g->loops=0; g->dead=false;
        line(g,"%s = %s;",n,transfer(g,eval(g,e,t)).code);
        leave(g,NULL);
        g->out=out; g->indent=indent; g->drops=drops; g->loop_mark=loop; g->loops=loops; g->dead=dead; g->lent_tmp=tmp; g->lends=lent; g->lends_from=from; g->stop_label=sl;
        bool has_stop=body.data && strstr(body.data,"cl_once_stop");
        sb_printf(&b,"static %s %s; static int64_t %s_once;\nstatic void %s(void) {\n    if (!clack_once_first(&%s_once)) return;\n    ClackKept cl_ok; clack_keep(NULL, &cl_ok, &%s_once, clack_once_poison);\n%s    clack_let_go(NULL, &cl_ok);\n    clack_once_done(&%s_once);\n%s}\n",storage(g,t),n,n,make,n,n,body.data?body.data:"",n,has_stop?fmt(g,"    return;\n    cl_once_stop: clack_let_go(NULL, &cl_ok); clack_once_reset(&%s_once);\n",n):"");
        sb_free(&body);
    }
    sb_push_str(&g->helpers,b.data); sb_free(&b); g->needs_rt=true;
    if (of) { struct Kept *k=arena_alloc(&g->mem,sizeof(*k)); *k=(struct Kept){of,t,n,make,g->all_kept}; g->all_kept=k; }
    if (make) line(g,"%s();",make);
    return n;
}
/* A constant with a list in it: it is read where it is, and copied only for who wants one of his own. */
static bool has_list(CG *g,Text t,int deep) {
    if (!t || *t=='&' || deep>12) return false;
    if (generic(t,"Vec")) return true;
    if (option(t) || result(t) || generic(t,"Tuple")) { for (int i=0;arg(g,t,i);i++) if (has_list(g,arg(g,t,i),deep+1)) return true; return false; }
    Item *it=user_type(g,t); if (!it) return false;
    for (int i=0;i<it->field_count;i++) if (has_list(g,type(g,it->fields[i].type),deep+1)) return true;
    for (int i=0;i<it->variant_count;i++) for (int j=0;j<it->variants[i].tuple_count;j++) if (has_list(g,type(g,it->variants[i].tuple_types[j]),deep+1)) return true;
    return false;
}
static Value constant_value(CG *g,Item *c,Text want) {
    Binding *here=g->vars; bool within=g->in_static,in=g->constant; Text t=c->value_type?type(g,c->value_type):want; Value x; if (!t) t="_";
    g->vars=NULL; g->in_static=c->kind==ITEM_STATIC; g->constant=true;
    if (!c->is_mut_static && known(t) && !unsaid(t) && (*t=='&' || has_list(g,t,0)) && type_lasts(g->p,c->value_type,0)) x=val(t,fmt(g,"(*&%s)",lasting(g,c->init_expr,t,c)));
    else x=expr(g,c->init_expr,t);
    g->vars=here; g->in_static=within; g->constant=in;
    return x;
}
