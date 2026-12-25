/* What a WebAssembly module shows its host (part of codegen_c.c): functions of numbers. A text or a list is its address and its length, and
 * comes back as both in one 64-bit number, the length in the upper half. For each `#[no_mangle] pub extern "C" fn` there is a function
 * `cl_out_..` that is exported by its name, and for a function of the host one that calls it. What a loader in JavaScript has to know goes
 * into `out->loader` on the way (wasm.c writes the rest of it). */
typedef enum { WASM_NONE, WASM_NUMBER, WASM_WIDE, WASM_BOOL, WASM_CHAR, WASM_ADDRESS, WASM_TEXT, WASM_LIST, WASM_MUT_LIST, WASM_OTHER } WasmShape;
static WasmShape wasm_shape(CG *g,TypeExpr *t,Text *of) {
    *of="";
    if (!t || t->raw) return t?WASM_ADDRESS:WASM_NONE;
    if (t->kind==TY_REF && t->inner && t->inner->kind!=TY_ARRAY) {
        TypeExpr *in=t->inner;
        if (eq(in->name,"str") || eq(in->name,"String")) return t->is_mut?WASM_OTHER:WASM_TEXT;
        TypeExpr *each=in->kind==TY_SLICE?in->inner:eq(in->name,"Vec") && in->arg_count==1 && !t->is_mut?in->args[0]:NULL;
        *of=each && !each->raw?type(g,each):"";
        return (integer(*of) && !strstr(*of,"128")) || floating(*of)?t->is_mut?WASM_MUT_LIST:WASM_LIST:WASM_OTHER;
    }
    if (eq(t->name,"Vec") && t->arg_count==1 && !t->args[0]->raw) {
        *of=type(g,t->args[0]);
        return (integer(*of) && !strstr(*of,"128")) || floating(*of)?WASM_LIST:WASM_OTHER;
    }
    Text n=*of=type(g,t);
    if (empty(n)) return WASM_NONE;
    if (eq(n,"String")) return WASM_TEXT;
    if (eq(n,"bool")) return WASM_BOOL;
    if (eq(n,"char")) return WASM_CHAR;
    if (floating(n)) return WASM_NUMBER;
    if (!integer(n) || strstr(n,"128")) return WASM_OTHER;
    return strstr(n,"64") || strstr(n,"size")?WASM_WIDE:WASM_NUMBER;
}
static Text wasm_says(CG *g,WasmShape s,Text of,bool c) {  /* the same for the loader */
    static Text const names[]={"void","","","bool","char","address","text","list ","mut ","address"};
    return s==WASM_TEXT && c?"c_text":(s==WASM_LIST || s==WASM_MUT_LIST) && c?"address":s==WASM_NUMBER || s==WASM_WIDE || s==WASM_LIST || s==WASM_MUT_LIST?fmt(g,"%s%s",names[s],of):names[s];
}
static void wasm_told(CG *g,Item *fn,Text name,bool in) {
    StrBuf *s=g->opt->wasm; Text of; bool c=fn->link_name!=NULL;
    WasmShape r=wasm_shape(g,fn->ret_type,&of);
    sb_printf(s,"%s\t%s\t%s",in?"host":"module",name,wasm_says(g,r,of,c));
    for (int i=0;i<fn->param_count;i++) { WasmShape p=wasm_shape(g,fn->params[i].type,&of); Text says=wasm_says(g,p,of,c); sb_printf(s,"\t%s\t%s",last(fn->params[i].name),says); }
    sb_push_char(s,'\n');
}
static bool wasm_raw(const Item *fn) { bool raw=fn->ret_type && fn->ret_type->raw; for (int i=0;i<fn->param_count;i++) raw|=fn->params[i].type && fn->params[i].type->raw; return raw; }
/* The C symbol of a function with a name of its own there: one with an address goes through a function that makes 32 bits of it. The library in
 * runtime/clack_wasm.c has the most common ones of C, with 64 bits for a size as everything here. */
static bool wasm_of_c(Text name) {
    static Text const has[]={"strlen","memchr","memcmp","memcpy","memmove","memset","malloc","calloc","realloc","free","abs"};
    for (size_t i=0;i<sizeof has/sizeof *has;i++) if (eq(has[i],name)) return true;
    return false;
}
static Text wasm_symbol(CG *g,Item *fn,Text c_name) { if (g->opt->wasm && !fn->body && !wasm_raw(fn) && wasm_of_c(c_name)) return fmt(g,"clack_c_%s",c_name); return g->opt->wasm && !fn->body && wasm_raw(fn)?fmt(g,"clack_in_%s",c_name):c_name; }
static void wasm_in(CG *g,Item *fn) {
    if (fn->body || !fn->is_extern_c || fn->is_c_static || starts(last(fn->name),"clack_")) return;
    Text c_name=fn->link_name?fn->link_name:last(fn->source_name?fn->source_name:fn->name),of,args="",give="";
    if (clack_named(&g->p->externs,fn->name)<0 && !fn->link_name) return;
    if (wasm_of_c(c_name)) c_name=fmt(g,"clack_c_%s",c_name); else wasm_told(g,fn,c_name,true);
    bool raw=wasm_raw(fn),views=false,other=false;
    WasmShape r=wasm_shape(g,fn->ret_type,&of);
    for (int i=0;i<fn->param_count;i++) { WasmShape s=wasm_shape(g,fn->params[i].type,&of); views|=s==WASM_TEXT || s==WASM_LIST || s==WASM_MUT_LIST; other|=s==WASM_OTHER; }
    views|=r==WASM_TEXT || r==WASM_LIST; other|=r==WASM_OTHER || r==WASM_MUT_LIST;
    if (fn->is_variadic && raw) { error(g,fn->span,"a C function with `...` cannot take an address in WebAssembly; declare it with the arguments that it is called with"); return; }
    if (!raw && (fn->link_name || !views || other)) return;  /* C's own way fits; what is no number goes by its address */
    Binding *was=g->vars; g->vars=NULL;
    Text sig=signature(g,fn,NULL);
    Binding *p=g->vars;
    for (int i=fn->param_count;i-->0;p=p->next) {
        WasmShape s=wasm_shape(g,fn->params[i].type,&of); Text n=p->val.code,t="uint32_t",v=fmt(g,"(uint32_t)(long)%s",n);
        if (fn->link_name && s!=WASM_ADDRESS) { Text as=c_param(g,fn,i); t=as && strchr(as,'(')?"void *":as?as:storage(g,p->val.type); v=as && strchr(as,'(')?fmt(g,"(void *)%s",n):n; }
        else if (s==WASM_TEXT) { t="uint32_t, uint32_t"; v=fmt(g,"(uint32_t)(long)%s.data, (uint32_t)%s.len",n,n); }
        else if (s==WASM_LIST || s==WASM_MUT_LIST) { Text dot=fn->params[i].type->kind==TY_REF?"->":"."; t="uint32_t, uint32_t"; v=fmt(g,"(uint32_t)(long)%s%sdata, (uint32_t)%s%slen",n,dot,n,dot); }
        else if (s!=WASM_ADDRESS) { t=storage(g,p->val.type); v=n; }
        args=*args?fmt(g,"%s, %s",t,args):t; give=*give?fmt(g,"%s, %s",v,give):v;
    }
    g->vars=was;
    Text there=fmt(g,"cl_there_%s",ident(g,c_name)),ret=r==WASM_NONE?"void":r==WASM_ADDRESS?"uint32_t":r==WASM_TEXT || r==WASM_LIST?"uint64_t":ctype(g,ret_type(g,fn,NULL));
    if (fn->link_name && r!=WASM_ADDRESS) ret=ctype(g,ret_type(g,fn,NULL));
    if (raw) line(g,"extern %s %s(%s) __asm__(\"%s\");",ret,there,*args?args:"void",c_name);
    else line(g,"extern %s %s(%s) __attribute__((import_module(\"env\"), import_name(\"%s\")));",ret,there,*args?args:"void",c_name);
    Text call=fmt(g,"%s(%s)",there,give);
    if (r==WASM_ADDRESS) call=fmt(g,"(size_t)%s",call);
    else if (r==WASM_TEXT && !fn->link_name) call=fmt(g,"clack_w_text_in(%s, \"%s\")",call,c_name);
    else if (r==WASM_LIST && !fn->link_name && wasm_shape(g,fn->ret_type,&of)) call=fmt(g,"clack_w_list_in(%s, sizeof(%s), \"%s\")",call,ctype(g,of),c_name);
    /* A C source of the project that has this function goes first, and gets what it does everywhere. */
    line(g,"%s%s { %s%s; }",raw?"":"__attribute__((weak)) ",sig,r==WASM_NONE?"":"return ",call);
}
static void wasm_out(CG *g,Item *fn) {
    if (!fn->body || !fn->is_pub || !fn->is_extern_c || !fn->is_no_mangle) return;
    Text name=fn->c_name?fn->c_name:last(fn->source_name?fn->source_name:fn->name),args="",give="",of;
    StrBuf ready={0}; size_t shown=g->diags->error_count;
    for (int i=0;i<fn->param_count;i++) {
        Param *p=&fn->params[i]; WasmShape s=wasm_shape(g,p->type,&of); Text t=type(g,p->type),ct=ctype(g,t);
        switch (s) {
        case WASM_TEXT: case WASM_LIST: case WASM_MUT_LIST: {
            bool ref=p->type->kind==TY_REF;
            args=join_arg(g,args,fmt(g,"uint32_t a%d, uint32_t n%d",i,i));
            if (s==WASM_TEXT) sb_printf(&ready,"ClackString v%d = clack_w_text(a%d, n%d, \"%s\"); ",i,i,i,name);
            else sb_printf(&ready,"ClackVec v%d = clack_w_list(a%d, n%d, sizeof(%s), \"%s\"); ",i,i,i,ctype(g,of),name);
            give=join_arg(g,give,fmt(g,"%sv%d",s!=WASM_TEXT && ref?"&":"",i)); break;
        }
        case WASM_ADDRESS: args=join_arg(g,args,fmt(g,"uint32_t a%d",i)); give=join_arg(g,give,fmt(g,"a%d",i)); break;
        case WASM_BOOL: args=join_arg(g,args,fmt(g,"uint32_t a%d",i)); give=join_arg(g,give,fmt(g,"a%d != 0",i)); break;
        case WASM_CHAR: args=join_arg(g,args,fmt(g,"uint32_t a%d",i)); give=join_arg(g,give,fmt(g,"clack_w_char(a%d, \"%s\")",i,name)); break;
        case WASM_NUMBER: args=join_arg(g,args,fmt(g,"%s a%d",floating(t)?ct:*t=='i'?"int32_t":"uint32_t",i)); give=join_arg(g,give,fmt(g,"(%s)a%d",ct,i)); break;
        case WASM_WIDE: args=join_arg(g,args,fmt(g,"%s a%d",ct,i)); give=join_arg(g,give,fmt(g,"a%d",i)); break;
        default: error(g,p->type?p->type->span:fn->span,fmt(g,"the host of a WebAssembly module cannot give a `%s`: a function for it takes numbers, bool, char, texts, and lists of numbers (`&[u8]`, `&mut [f64]`, `Vec<i32>`). Take the value as JSON text, or its parts",*t?t:"value of this type"));
        }
    }
    WasmShape r=wasm_shape(g,fn->ret_type,&of);
    if (r==WASM_OTHER || r==WASM_MUT_LIST) error(g,fn->ret_type->span,fmt(g,"a `%s` cannot be given to the host of a WebAssembly module: return a number, bool, char, a String or a `Vec` of numbers. A struct can go as JSON text",type(g,fn->ret_type)));
    if ((size_t)g->diags->error_count==shown) {
        Text call=fmt(g,"%s(%s)",symbol(g,fn,NULL),give); bool own=fn->ret_type && fn->ret_type->kind!=TY_REF;
        wasm_told(g,fn,name,false);
        line(g,"__attribute__((export_name(\"%s\"))) %s cl_out_%s(%s) { %s%s%s; }",name,r==WASM_NONE?"void":r==WASM_ADDRESS || r==WASM_BOOL || r==WASM_CHAR?"uint32_t":r==WASM_TEXT || r==WASM_LIST?"uint64_t":ctype(g,type(g,fn->ret_type)),
             ident(g,name),*args?args:"void",ready.data?ready.data:"",r==WASM_NONE?"":"return ",
             r==WASM_TEXT?fmt(g,"clack_w_give_text(%s, %d)",call,own):r==WASM_LIST?fmt(g,"clack_w_give_list(%s%s, sizeof(%s), %d)",own?"":"*",call,ctype(g,of),own):r==WASM_ADDRESS?fmt(g,"(uint32_t)(long)%s",call):call);
    }
    sb_free(&ready);
}
static void wasm_glue(CG *g) {
    line(g,"ClackString clack_w_text(uint32_t, uint32_t, const char *); ClackVec clack_w_list(uint32_t, uint32_t, size_t, const char *); uint32_t clack_w_char(uint32_t, const char *);");
    line(g,"uint64_t clack_w_give_text(ClackString, bool); uint64_t clack_w_give_list(ClackVec, size_t, bool); ClackString clack_w_text_in(uint64_t, const char *); ClackVec clack_w_list_in(uint64_t, size_t, const char *);");
    line(g,"void clack_w_run(int (*)(int, char **)); void __wasm_call_ctors(void);");
    if (g->opt->staticlib_mode) line(g,"__attribute__((export_name(\"_initialize\"))) void cl_out_initialize(void) { __wasm_call_ctors(); }");
    else line(g,"int main(int, char **);\n__attribute__((export_name(\"_start\"))) void cl_out_start(void) { clack_w_run(main); }");
    for (int i=0;i<g->p->extern_fn_count;i++) wasm_in(g,g->p->all_extern_fns[i]);
    for (int i=0;i<g->p->fn_count;i++) {
        bool there=false; for (int k=0;k<g->p->extern_fn_count && !there;k++) there=g->p->all_extern_fns[k]==g->p->all_fns[i];
        if (there) continue;
        if (g->p->all_fns[i]->body) wasm_out(g,g->p->all_fns[i]); else wasm_in(g,g->p->all_fns[i]);
    }
}
