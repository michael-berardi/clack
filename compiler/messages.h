/* What a program says when `unwrap`, `expect` or an assertion fails: the texts of Rust, with the values as `{:?}` shows them. Part of
 * codegen_c.c. A text is only made once it is needed, by a function of its own for each type, which gets a copy of the value: so the
 * function that failed keeps its variables in registers, and has one call more on a path that is not taken. */

/* Whether `{:?}` shows a value of this type as Rust does. Where a type has no `Debug`, rustc refuses the program; here the value is left out. */
static bool can_show(CG *g,Text t,int depth) {
    while (t && *t=='&') t=canon(g,behind_type(g,t));
    if (empty(t)) return true;
    if (!known(t) || strchr(t,'$')) return false;
    if (depth>8 || string(t) || integer(t) || floating(t) || eq(t,"bool") || eq(t,"Json") || eq(t,"Ordering")) return true;
    if (is_arr(t)) return can_show(g,arg(g,t,0),depth+1);
    if (generic(t,"Vec") || option(t) || result(t) || generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) if (!can_show(g,arg(g,t,i),depth+1)) return false;
        return true;
    }
    if (generic(t,"Map")) return known(elem(g,t)) && can_show(g,elem(g,t),depth+1);
    Item *it=user_type(g,t);
    if (!it) return false;
    if (it->on_debug || derives(it,"Debug") || serde_type(it,"Value") || serde_type(it,"Error") || serde_type(it,"Number")) return true;
    int one=one_kind(g,it);
    return one==ONE_WEAK || (one && can_show(g,one_of_it(g,it),depth+1));
}
/* Whether the text of an `expect` can wait until it is needed: to make it does nothing else, and cannot fail. */
static bool can_wait(CG *g,Expr *e) {
    if (!e || !still(g,e)) return false;
    if (e->kind==EXPR_STR || e->kind==EXPR_IDENT || e->kind==EXPR_PATH || e->kind==EXPR_INT) return true;
    if (e->kind==EXPR_UNARY) return can_wait(g,operand(e));
    if (e->kind==EXPR_FIELD) return can_wait(g,e->lhs?e->lhs:e->callee);
    if (e->kind==EXPR_METHOD_CALL) return eq(e->method_name,"as_str") && !e->arg_count && can_wait(g,e->lhs?e->lhs:e->callee);
    if (e->kind!=EXPR_MACRO_CALL) return false;
    for (int i=0;i<e->arg_count;i++) if (!can_wait(g,e->args[i])) return false;
    return true;
}
static void put_text(CG *g,Text s) { line(g,"clack_str_push_len(&out, %s, %zu);",quote_n(g,s,strlen(s)),strlen(s)); }
/* A function that is written once for each key; `begin` gives its first line, and `end_fn` puts it with the others. */
typedef struct Told { StrBuf body,*prev; int indent; Drop *drops; } Told;
static Text told_name(CG *g,Text key,Text name,bool *is_new) {
    for (Glue *p=g->shows;p;p=p->next) if (eq(p->type,key)) { *is_new=false; return p->name; }
    Glue *p=arena_alloc(&g->mem,sizeof *p);
    *p=(Glue){key,fmt(g,"%s_%s",name,key_number(g,key)),0,g->shows}; g->shows=p; *is_new=true;
    return p->name;
}
static void told_begin(CG *g,Told *a,Text sig) {
    sb_printf(&g->protos,"%s;\n",sig);
    *a=(Told){.prev=g->out,.indent=g->indent,.drops=g->drops};
    g->out=&a->body; g->indent=0; g->drops=NULL;
    line(g,"%s {",sig); g->indent++;
}
static void told_end(CG *g,Told *a) {
    g->indent--; line(g,"}\n");
    sb_push_str(&g->helpers,a->body.data); sb_free(&a->body);
    g->out=a->prev; g->indent=a->indent; g->drops=a->drops;
}
/* Puts a value of type t at the end of a text. */
static Text says(CG *g,Text t) {
    bool is_new; Text name=told_name(g,fmt(g,"say:%s",t),fmt(g,"cl_say_%s",mangled(g,t)),&is_new);
    if (!is_new) return name;
    Told a; told_begin(g,&a,fmt(g,"CLACK_APART void %s(ClackString *out, %s src)",name,ctype(g,t)));
    Drop *mark=g->drops;
    line(g,"clack_str_push_str(out, %s);",as_string(g,val(t,"src"),"?").code);
    leave(g,mark); told_end(g,&a);
    return name;
}
/* Stops with `what: value`. */
static Text fails_with(CG *g,Text t) {
    bool is_new; Text name=told_name(g,fmt(g,"fail:%s",t),fmt(g,"cl_fail_%s",mangled(g,t)),&is_new);
    if (!is_new) return name;
    Text say=says(g,t); Told a;
    told_begin(g,&a,fmt(g,"CLACK_APART CLACK_NORETURN void %s(%s x, const char *what, size_t n, const char *file, int line)",name,ctype(g,t)));
    line(g,"ClackString out = clack_fail_with(what, n);");
    line(g,"%s(&out, x);",say); line(g,"clack_panic_text(out, file, line);");
    told_end(g,&a);
    return name;
}
/* Stops with both sides of a comparison. `op`: the one that did not hold. */
static Text sides_fail(CG *g,Text l,Text r) {
    bool is_new; Text name=told_name(g,fmt(g,"sides:%s:%s",l,r),fmt(g,"cl_sides_%s",mangled(g,l)),&is_new);
    if (!is_new) return name;
    Text left=empty(l)?NULL:says(g,l),right=empty(r)?NULL:says(g,r); Told a;
    told_begin(g,&a,fmt(g,"CLACK_APART CLACK_NORETURN void %s(%s%s%s%sconst char *op, const char *msg, size_t n, const char *file, int line)",name,
        left?ctype(g,l):"",left?" l, ":"",right?ctype(g,r):"",right?" r, ":""));
    line(g,"ClackString out = clack_fail_sides(op, msg, n);");
    if (left) line(g,"%s(&out, l);",left); else put_text(g,"()");
    put_text(g,"\n right: ");
    if (right) line(g,"%s(&out, r);",right); else put_text(g,"()");
    line(g,"clack_panic_text(out, file, line);");
    told_end(g,&a);
    return name;
}
/* The message that was given, as `text, length` in C. */
static Text said_as(CG *g,Value msg) { msg=deref(g,msg); return fmt(g,"%s.data, %s.len",msg.code,msg.code); }
/* The value was not what `unwrap` and its like take out of x. `msg`: the argument of `expect`, or that of it which is worked out only here. */
static void refused(CG *g,Value x,Expr *e,bool err,Value *msg,Expr *late,Text fallback) {
    bool opt=option(x.type); Text is=fmt(g,"%s.%s",x.code,opt?"is_some":"is_ok"),where=loc(g,e);
    if (opt && !msg && !late) { line(g,"if (CLACK_UNLIKELY(!%s)) clack_panic_none(%s);",is,where); return; }
    Text t=opt?NULL:canon(g,arg(g,x.type,err?0:1)); Value v=opt?unit():deref(g,val(t,fmt(g,"%s.%s",x.code,err?"ok":"err")));
    Text said=late && late->kind==EXPR_STR?late->str_val?fmt(g,"%s, %zu",quote_n(g,late->str_val,late->str_len?late->str_len:strlen(late->str_val)),late->str_len?late->str_len:strlen(late->str_val)):"\"\", 0":NULL;
    if (said) late=NULL;
    bool shown=!opt && can_show(g,t,0),none=shown && empty(v.type);
    if (!late) line(g,"if (CLACK_UNLIKELY(%s%s))",err?"":"!",is);
    else { line(g,"if (CLACK_UNLIKELY(%s%s)) {",err?"":"!",is); }
    g->indent++;
    Drop *mark=g->drops; Value now=late?reading(g,late,NULL,true):msg?*msg:unit();
    Text what=said?said:late || msg?said_as(g,now):fallback?fallback:err?"CLACK_ON_OK":"CLACK_ON_ERR";
    if (none) line(g,"clack_panic_unit(%s, %s);",what,where);
    else if (shown) line(g,"%s(%s, %s, %s);",fails_with(g,v.type),v.code,what,where);
    else line(g,"clack_panic_len(%s, %s);",what,where);
    g->drops=mark; g->indent--;
    if (late) line(g,"}");
}
/* What generic.c made of `a == b`: `a.eq(&b)`, `same_list__(&a, &b)`, or that with a `!`. */
static void mark_sides(Expr *e) {
    while (e && ((e->kind==EXPR_UNARY && e->op==TOK_BANG) || (e->kind==EXPR_BLOCK && !e->stmt_count))) e=e->kind==EXPR_BLOCK?e->tail_expr:operand(e);
    if (!e) return;
    Expr *of[2]={0}; bool call=e->kind==EXPR_CALL && e->arg_count==2;
    if (e->kind==EXPR_BINARY) { of[0]=e->lhs; of[1]=e->rhs; }
    else if (call) { of[0]=e->args[0]; of[1]=e->args[1]; }
    else if (e->kind==EXPR_METHOD_CALL && e->arg_count==1) { of[0]=e->callee?e->callee:e->lhs; of[1]=e->args[0]; }
    for (int i=0;i<2;i++) if (of[i]) of[i]->side=(unsigned char)(i+1);
}
/* `assert_eq!` or `assert_ne!` (`differ`) whose comparison gave `holds`. A message starts at argument `from`. */
static void sides_differ(CG *g,Expr *e,Value holds,bool differ,Value l,Value r,int from) {
    Text op=differ?"!=":"==",where=loc(g,e);
    l=deref(g,l); r=deref(g,r);
    bool shown=l.type && r.type && can_show(g,l.type,0) && can_show(g,r.type,0),said=e->arg_count>from;
    line(g,"if (CLACK_UNLIKELY(!(%s))) {",holds.code); g->indent++;
    Drop *mark=g->drops;
    Text what=said?said_as(g,format_args(g,e,from,NULL)):"NULL, 0";
    if (shown) line(g,"%s(%s%s%s%s\"%s\", %s, %s);",sides_fail(g,l.type,r.type),empty(l.type)?"":l.code,empty(l.type)?"":", ",empty(r.type)?"":r.code,empty(r.type)?"":", ",op,what,where);
    else line(g,"clack_panic_sides(\"%s\", %s, %s);",op,what,where);
    g->drops=mark; g->indent--; line(g,"}");
}
