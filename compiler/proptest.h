/* Part of codegen_c.c: what `clack test` and `clack bench` run (runtime/clack_check.c).
 *
 * A test with parameters gets them made: for each type one C function that puts a value together out of choices, cl_make_T. A struct gets
 * a value for each field, an enum one of its variants, a list any number of elements. The simplest value of a type is the one that all
 * choices 0 give. Then `requires` says whether the values are admitted, in a function of its own, before the test gets them. */

/* ---- whether a value can be made ---- */
typedef struct Within { Text type; struct Within *up; } Within;
static Text put_type(CG *g,Item *it,int i) { return param_type(g,&it->on_put->params[i],it->name); }
static bool in_library(CG *g,Item *it) { return g->p && (it->span.file_id==g->p->library_file || it->span.file_id==g->p->traits_file); }
/* A type of the library whose fields may have any value. */
static bool free_fields(Item *it) {
    static Text const of[]={"Box","Arc","Duration","Ipv4Addr","Ipv6Addr","IpAddr","SocketAddr","SocketAddrV4","SocketAddrV6","Reverse","Cow","Ordering","Bound","NonZeroUsize","SystemTime",NULL};
    Text n=it->target_ref && it->target_ref->name?it->target_ref->name:it->source_name?it->source_name:it->name;
    for (int i=0;of[i];i++) { size_t k=strlen(of[i]); if (!strncmp(n,of[i],k) && (!n[k] || starts(n+k,"__std"))) return true; }
    return false;
}
static bool no_make(CG *g,Text *why,Text t) { if (!*why) { Item *it=user_type(g,t); *why=it?written(it):t; } return false; }
static bool can_make(CG *g,Text t,Text *why,Within *up);
static bool can_fields(CG *g,StructField *f,int n,Text *why,Within *up) {
    for (int i=0;i<n;i++) if (!f[i].is_ghost && !can_make(g,sized(g,f[i].type),why,up)) return false;
    return true;
}
static bool can_make(CG *g,Text t,Text *why,Within *up) {
    if (!t) return no_make(g,why,"?");
    if (integer(t) || floating(t) || eq(t,"bool") || string(t) || empty(t) || eq(t,"Json")) return true;
    if (*t=='&' || clack_is_sync_type(t) || generic(t,"JoinHandle")) return no_make(g,why,t);
    for (Within *w=up;w;w=w->up) if (eq(w->type,t)) return true;
    Within here={t,up};
    if (generic(t,"Vec") || is_arr(t) || generic(t,"Option")) return can_make(g,arg(g,t,0),why,&here);
    if (generic(t,"Map")) return can_make(g,elem(g,t),why,&here);
    if (generic(t,"Tuple") || result(t)) { for (int i=0;arg(g,t,i);i++) if (!can_make(g,arg(g,t,i),why,&here)) return false; return true; }
    Item *it=user_type(g,t);
    if (!it || one_kind(g,it)==ONE_WEAK || one_dyn(g,it)) return no_make(g,why,t);
    if (one_kind(g,it)) return can_make(g,one_of_it(g,it),why,&here);
    if (it->on_put) { for (int i=1;i<it->on_put->param_count;i++) if (!can_make(g,put_type(g,it,i),why,&here)) return false; return true; }
    if (it->is_linear || it->boxed_dyn || (in_library(g,it) && !free_fields(it))) return no_make(g,why,t);
    if (!can_fields(g,it->fields,it->field_count,why,&here)) return false;
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        for (int j=0;j<v->tuple_count;j++) if (!can_make(g,sized(g,v->tuple_types[j]),why,&here)) return false;
        if (!can_fields(g,v->struct_fields,v->struct_field_count,why,&here)) return false;
    }
    return it->kind!=ITEM_ENUM || it->variant_count || no_make(g,why,t);
}
/* Whether a value of type `what` can be in one of type t: such a variant is not taken where the value is deep already. */
static bool can_hold(CG *g,Text t,Text what,Within *up) {
    if (!t || !strcmp(t,what)) return t!=NULL;
    for (Within *w=up;w;w=w->up) if (eq(w->type,t)) return false;
    Within here={t,up};
    if (strchr(t,'<')) { for (int i=0;arg(g,t,i);i++) if (can_hold(g,arg(g,t,i),what,&here)) return true; if (!user_type(g,t)) return false; }
    Item *it=user_type(g,t); if (!it) return false;
    if (one_kind(g,it)) return can_hold(g,one_of_it(g,it),what,&here);
    for (int i=0;i<it->field_count;i++) if (!it->fields[i].is_ghost && can_hold(g,sized(g,it->fields[i].type),what,&here)) return true;
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        for (int j=0;j<v->tuple_count;j++) if (can_hold(g,sized(g,v->tuple_types[j]),what,&here)) return true;
        for (int j=0;j<v->struct_field_count;j++) if (can_hold(g,sized(g,v->struct_fields[j].type),what,&here)) return true;
    }
    return false;
}

/* ---- what `requires` limits ----
 * Of `n <= stock && v.len() < 4` this makes the limits `n - stock <= 0` and `v.len() <= 3`, for the numbers to be chosen by. What has another
 * form is left out: every input is put to `requires` itself anyway. */
enum { KNOBS=64, LIMITS=96 };
typedef struct { Text path,lo,hi; bool real; } Knob;
typedef struct { int n,knob[4]; int by[4]; Text most; bool real; double fmost; } Limit;
typedef struct { Knob knob[KNOBS]; int knobs; Limit limit[LIMITS]; int limits; Item *fn; Text owner; } Aims;
typedef struct { int n,knob[8]; int64_t by[8]; Text rest; double frest; bool real,bad; } Sum;  /* by*knob + .. + rest */
static void int_ends(CG *g,Text t,Text *lo,Text *hi) {
    if (eq(t,"usize")) t="u64"; else if (eq(t,"isize")) t="i64";
    *lo=*t=='u'?"0":fmt(g,"INT%s_MIN",t+1); *hi=fmt(g,"%sINT%s_MAX",*t=='u'?"U":"",t+1);
}
static Text bare_type(CG *g,Expr *e) { return e?all_behind(g,canon(g,e->resolved_type)):NULL; }
static Text place_path(CG *g,Aims *a,Expr *e) {
    if (!e) return NULL;
    if (e->kind==EXPR_UNARY && (e->op==TOK_STAR || e->op==TOK_AMP)) return place_path(g,a,operand(e));
    if (e->kind==EXPR_BLOCK && !e->stmt_count) return place_path(g,a,e->tail_expr);
    if (e->kind==EXPR_FIELD) { Text on=place_path(g,a,operand(e)); return on && e->str_val?fmt(g,"%s.%s",on,e->str_val):on && e->method_name?fmt(g,"%s.%s",on,e->method_name):NULL; }
    if (e->kind!=EXPR_IDENT || e->names_item) return NULL;
    Text n=last(path(g,e));
    for (int i=0;i<a->fn->param_count;i++) if (eq(a->fn->params[i].is_self?"self":a->fn->params[i].name,n)) return n;
    return NULL;
}
static int knob_of(Aims *a,Text path) { for (int i=0;path && i<a->knobs;i++) if (eq(a->knob[i].path,path)) return i; return -1; }
static void add_knob(CG *g,Aims *a,Sum *s,Text path,Text t,int64_t by) {
    int k=knob_of(a,path);
    if (k<0) {
        if (a->knobs==KNOBS) { s->bad=true; return; }
        Knob *n=&a->knob[k=a->knobs++]; *n=(Knob){.path=path,.real=t && floating(t),.lo="0",.hi="((clack_i128)1 << 40)"};
        if (t && !n->real) int_ends(g,t,&n->lo,&n->hi);
    }
    if (a->knob[k].real) s->real=true;
    for (int i=0;i<s->n;i++) if (s->knob[i]==k) { s->by[i]+=by; return; }
    if (s->n==8) { s->bad=true; return; }
    s->knob[s->n]=k; s->by[s->n++]=by;
}
static Expr *constant_of(CG *g,Expr *e) {
    if (e->kind!=EXPR_IDENT && e->kind!=EXPR_PATH) return NULL;
    Text n=path(g,e);
    for (int i=0;i<g->p->const_count;i++) if (g->p->all_consts[i]->kind==ITEM_CONST && eq(g->p->all_consts[i]->name,n)) return g->p->all_consts[i]->init_expr;
    return NULL;
}
static int width_of(Text t) { int w=t && *t?(int)strtol(t+1,NULL,10):0; return w?w:64; }
static void sum_of(CG *g,Aims *a,Expr *e,int64_t by,Sum *s,int deep) {
    if (!e || s->bad || deep>20) { s->bad=true; return; }
    Text t=bare_type(g,e),at=place_path(g,a,e); Expr *of;
    if (at && t && ((integer(t) && !eq(t,"char") && !wide(t)) || floating(t))) { add_knob(g,a,s,at,t,by); return; }
    switch (e->kind) {
    case EXPR_INT:
        if (t && *t=='u' && e->int_val<0) s->rest=fmt(g,"%s + (clack_i128)%lld * %lluULL",s->rest,(long long)by,(unsigned long long)e->int_val);
        else s->rest=fmt(g,"%s + (clack_i128)%lld * %lldLL",s->rest,(long long)by,(long long)e->int_val);
        s->frest+=(double)by*(double)e->int_val; return;
    case EXPR_FLOAT: s->frest+=(double)by*e->float_val; s->real=true; return;
    case EXPR_BLOCK: if (e->stmt_count) break; sum_of(g,a,e->tail_expr,by,s,deep+1); return;
    case EXPR_IDENT: case EXPR_PATH:
        if ((of=constant_of(g,e))) { sum_of(g,a,of,by,s,deep+1); return; }
        if (e->path_len>=2 && integer(e->path_segs[e->path_len-2]) && !wide(e->path_segs[e->path_len-2])) {
            Text lo,hi,n=e->path_segs[e->path_len-1]; int_ends(g,e->path_segs[e->path_len-2],&lo,&hi);
            if (eq(n,"MAX") || eq(n,"MIN")) { s->rest=fmt(g,"%s + (clack_i128)%lld * %s",s->rest,(long long)by,eq(n,"MAX")?hi:lo); s->frest=NAN; return; }
        }
        break;
    case EXPR_METHOD_CALL:
        of=e->lhs?e->lhs:e->callee; t=bare_type(g,of);
        if (eq(last(e->method_name),"len") && !e->arg_count && (at=place_path(g,a,of)) && t && (string(t) || generic(t,"Vec") || *t=='[' || generic(t,"Map") || (user_type(g,t) && user_type(g,t)->on_put && !eq(user_type(g,t)->source_name,"HashMap")))) { add_knob(g,a,s,fmt(g,"%s.len()",at),NULL,by); return; }
        break;
    case EXPR_CAST: {
        of=operand(e); Text from=bare_type(g,of); bool same=from && t && integer(from) && integer(t) && !wide(from) && !eq(from,"char") && !eq(t,"char");
        if (same) same=wide(t) || (*from=='u' && *t=='i'?width_of(from)<width_of(t) || (of->kind==EXPR_METHOD_CALL && width_of(t)==64):*from==*t && width_of(from)<=width_of(t));
        if (same) { sum_of(g,a,of,by,s,deep+1); return; }
        break; }
    case EXPR_UNARY: if (e->op!=TOK_MINUS) break; sum_of(g,a,operand(e),-by,s,deep+1); return;
    case EXPR_BINARY:
        if (e->op==TOK_PLUS || e->op==TOK_MINUS) { sum_of(g,a,e->lhs,by,s,deep+1); sum_of(g,a,e->rhs,e->op==TOK_PLUS?by:-by,s,deep+1); return; }
        if (e->op==TOK_STAR) {
            Expr *n=e->lhs->kind==EXPR_INT?e->lhs:e->rhs,*x=n==e->lhs?e->rhs:e->lhs;
            if (n->kind==EXPR_INT && n->int_val>0 && n->int_val<1000000 && by>-1000 && by<1000) { sum_of(g,a,x,by*n->int_val,s,deep+1); return; }
        }
        break;
    default: break;
    }
    s->bad=true;
}
/* x <= y, or x < y */
static void limit_to(CG *g,Aims *a,Expr *x,Expr *y,bool less) {
    int had=a->knobs; Sum s={.rest="0"};
    sum_of(g,a,x,1,&s,0); sum_of(g,a,y,-1,&s,0);
    Limit l={.real=s.real,.most=fmt(g,"-(%s)%s",s.rest,less?" - 1":""),.fmost=-s.frest};
    for (int i=0;i<s.n && !s.bad;i++) if (s.by[i]) {
        if (l.n==4 || s.by[i]>2000000000 || s.by[i]<-2000000000 || a->knob[s.knob[i]].real!=s.real) s.bad=true;
        else { l.knob[l.n]=s.knob[i]; l.by[l.n++]=(int)s.by[i]; }
    }
    if (s.bad || !l.n || a->limits==LIMITS || (s.real && isnan(s.frest))) { a->knobs=had; return; }
    a->limit[a->limits++]=l;
}
static void limits_of(CG *g,Aims *a,Expr *e,bool holds) {
    if (!e) return;
    if (e->kind==EXPR_BLOCK && !e->stmt_count) { limits_of(g,a,e->tail_expr,holds); return; }
    if (e->kind==EXPR_UNARY && e->op==TOK_BANG) { limits_of(g,a,operand(e),!holds); return; }
    if (e->kind==EXPR_METHOD_CALL && eq(last(e->method_name),"is_empty") && !e->arg_count) {
        Expr *on=e->lhs?e->lhs:e->callee; Text at=place_path(g,a,on),t=bare_type(g,on);
        if (!at || !t || !(string(t) || generic(t,"Vec") || *t=='[' || generic(t,"Map")) || a->limits==LIMITS) return;
        Sum s={.rest="0"}; add_knob(g,a,&s,fmt(g,"%s.len()",at),NULL,1);
        if (!s.bad) a->limit[a->limits++]=(Limit){.n=1,.knob={s.knob[0]},.by={holds?1:-1},.most=holds?"0":"-1"};
        return;
    }
    if (e->kind==EXPR_METHOD_CALL && eq(last(e->method_name),"contains") && e->arg_count==1 && holds) {
        Expr *on=e->lhs?e->lhs:e->callee;
        if (on && on->kind==EXPR_RANGE) { if (on->lhs) limit_to(g,a,on->lhs,e->args[0],false); if (on->rhs) limit_to(g,a,e->args[0],on->rhs,!on->range_inclusive); }
        return;
    }
    if (e->kind!=EXPR_BINARY) return;
    TokenKind op=e->op;
    if (op==(holds?TOK_ANDAND:TOK_OROR)) { limits_of(g,a,e->lhs,holds); limits_of(g,a,e->rhs,holds); return; }
    if (!holds) op=op==TOK_LT?TOK_GE:op==TOK_LE?TOK_GT:op==TOK_GT?TOK_LE:op==TOK_GE?TOK_LT:op==TOK_EQEQ?TOK_NEQ:op==TOK_NEQ?TOK_EQEQ:TOK_EOF;
    Text t=bare_type(g,e->lhs);
    if (op==TOK_LE || op==TOK_LT) limit_to(g,a,e->lhs,e->rhs,op==TOK_LT);
    else if (op==TOK_GE || op==TOK_GT) limit_to(g,a,e->rhs,e->lhs,op==TOK_GT);
    else if (op==TOK_EQEQ && t && (integer(t) || floating(t))) { limit_to(g,a,e->lhs,e->rhs,false); limit_to(g,a,e->rhs,e->lhs,false); }
    else if (op==TOK_NEQ && t && uns(t) && e->rhs && e->rhs->kind==EXPR_INT && !e->rhs->int_val) limit_to(g,a,e->rhs,e->lhs,true);
}

/* ---- making a value ---- */
static Text maker(CG *g,Text t);
/* C that gives a value of type t. `at`: the name `requires` has for it, where that is known. */
static Text make(CG *g,Text t,Aims *a,Text at) {
    int knob=a && at?knob_of(a,at):-1;
    if (empty(t)) return "0";
    if (eq(t,"bool")) return "(clack_draw(d, 1, 1) != 0)";
    if (eq(t,"char")) return "clack_draw_char(d)";
    if (eq(t,"u128")) return "clack_draw_u128(d)";
    if (eq(t,"i128")) return "clack_draw_int(d, INT128_MIN, INT128_MAX, -1)";
    if (integer(t)) { Text lo,hi; int_ends(g,t,&lo,&hi); return fmt(g,"((%s)clack_draw_int(d, %s, %s, %d))",ctype(g,t),lo,hi,knob); }
    if (floating(t)) return fmt(g,"((%s)clack_draw_float(d, %s, %d))",ctype(g,t),eq(t,"f32")?"true":"false",knob);
    if (at) knob=a?knob_of(a,fmt(g,"%s.len()",at)):-1;
    if (string(t)) return fmt(g,"clack_draw_text(d, %d)",knob);
    if (eq(t,"Json")) return "clack_draw_json(d)";
    return fmt(g,"%s(d, %d)",maker(g,t),knob);
}
static void make_fields(CG *g,StructField *f,int n,Text to,Aims *a,Text at) {
    for (int i=0;i<n;i++) if (!f[i].is_ghost) {
        Text t=sized(g,f[i].type),limited=eq(t,"u32") && eq(f[i].name,"nanos")?"((uint32_t)clack_draw_int(d, 0, 999999999, -1))":NULL;
        line(g,"%s.%s = %s;",to,ident(g,f[i].name),limited?limited:make(g,t,a,at?fmt(g,"%s.%s",at,f[i].name):NULL));
    }
}
static void make_elements(CG *g,Text list,Text knob,Text fixed) {
    line(g,"ClackList l = clack_draw_list(d, %s, %s);",knob,fixed);
    line(g,"while (clack_draw_more(d, &l)) {"); g->indent++; (void)list;
}
static Text maker(CG *g,Text t) {
    Aside a; Text name,ct=ctype(g,t); static const char sig[]="static %2$s %1$s(ClackDraw *d, int knob)";
    Text key=fmt(g,"make:%s",t);
    for (Glue *p=g->readers;p;p=p->next) if (eq(p->type,key)) return p->name;
    name=fmt(g,"cl_make_%s",mangled(g,t));
    Glue *p=arena_alloc(&g->mem,sizeof *p); *p=(Glue){key,name,false,g->readers}; g->readers=p; (void)sig;
    sb_printf(&g->protos,"static %s %s(ClackDraw *d, int knob);\n",ct,name);
    a=(Aside){.out=g->out,.indent=g->indent,.drops=g->drops,.dead=g->dead,.ending=g->ending};
    g->out=&a.body; g->indent=0; g->drops=NULL; g->dead=g->ending=false;
    line(g,"static %s %s(ClackDraw *d, int knob) {",ct,name); g->indent++;
    line(g,"%s out = {0}; (void)knob;",ct);
    Item *it=user_type(g,t); int one=one_kind(g,it);
    if (is_arr(t)) {
        Text et=arg(g,t,0); int64_t n=arr_len(g,t);
        line(g,"for (size_t i = 0; i < (size_t)%lld; ++i) out.data[i] = %s;",(long long)n,make(g,et,NULL,NULL));
    } else if (generic(t,"Vec")) {
        Text et=arg(g,t,0),n=arg(g,t,1),ec=storage(g,et);
        line(g,"out = clack_vec_new(sizeof(%s));",ec);
        make_elements(g,t,"knob",n && *n=='#'?fmt(g,"%s",n+1):"-1");
        line(g,"%s one = %s; clack_vec_push_raw(&out, &one);",ec,make(g,et,NULL,NULL));
        g->indent--; line(g,"}");
    } else if (generic(t,"Map")) {
        Text et=elem(g,t),ec=storage(g,et);
        line(g,"out = clack_map_new(sizeof(%s));",ec);
        make_elements(g,t,"knob","-1");
        line(g,"ClackString key = clack_draw_text(d, -1); %s one = %s;",ec,make(g,et,NULL,NULL));
        line(g,"%s *was = clack_map_get_raw(&out, key);",ec);
        if (managed(g,et)) { line(g,"if (was) {"); g->indent++; drop(g,val(et,"(*was)")); g->indent--; line(g,"}"); } else line(g,"(void)was;");
        line(g,"clack_map_set_raw(&out, key, &one); clack_str_drop(&key);");
        g->indent--; line(g,"}");
    } else if (option(t)) {
        Text et=arg(g,t,0);
        line(g,"clack_draw_in(d);"); line(g,"if (clack_draw(d, 1, 0)) {"); g->indent++; line(g,"out.val = %s;",make(g,et,NULL,NULL)); set_some(g,t,"out","true"); g->indent--; line(g,"}"); line(g,"clack_draw_out(d);");
    } else if (result(t)) {
        line(g,"out.is_ok = !clack_draw(d, 1, 1);"); line(g,"if (out.is_ok) out.ok = %s;",make(g,arg(g,t,0),NULL,NULL)); line(g,"else out.err = %s;",make(g,arg(g,t,1),NULL,NULL));
    } else if (generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) line(g,"out.f%d = %s;",i,make(g,arg(g,t,i),NULL,NULL));
    } else if (one) {
        Text of=one_of_it(g,it),oc=storage(g,of);
        line(g,"clack_draw_in(d);"); line(g,"%s *at = %s(sizeof(%s));",oc,one==ONE_BOX?"clack_alloc":"clack_share_new",oc); line(g,"*at = %s;",make(g,of,NULL,NULL)); line(g,"out.v = at;"); line(g,"clack_draw_out(d);");
    } else if (it && it->on_put) {
        Item *put=it->on_put; Text args="&out";
        make_elements(g,t,"knob","-1");
        for (int i=1;i<put->param_count;i++) { Text pt=put_type(g,it,i); line(g,"%s x%d = %s;",storage(g,pt),i,make(g,pt,NULL,NULL)); args=fmt(g,"%s, x%d",args,i); }
        Text gives=ret_type(g,put,it->name),call=fmt(g,"%s(%s)",symbol(g,put,it->name),args);
        if (managed(g,gives)) drop(g,local(g,gives,call)); else line(g,"(void)%s;",call);
        for (int i=1;i<put->param_count;i++) if (only_reads(g,put,i)) drop(g,val(put_type(g,it,i),fmt(g,"x%d",i)));
        g->indent--; line(g,"}");
    } else if (it && it->kind==ITEM_ENUM) {
        /* The variants without another value of this type in them go first: the simplest of them ends a tree. */
        int *order=arena_alloc(&g->mem,sizeof(int)*(size_t)it->variant_count),n=0,flat=0;
        for (int deep=0;deep<2;deep++) { for (int i=0;i<it->variant_count;i++) {
            EnumVariant *v=&it->variants[i]; bool holds=false;
            for (int j=0;j<v->tuple_count;j++) holds|=can_hold(g,sized(g,v->tuple_types[j]),t,NULL);
            for (int j=0;j<v->struct_field_count;j++) holds|=can_hold(g,sized(g,v->struct_fields[j].type),t,NULL);
            if (holds==(deep==1)) order[n++]=i;
        } if (!deep) flat=n; }
        line(g,"clack_draw_in(d);"); line(g,"switch (clack_draw(d, %d, %d)) {",it->variant_count-1,flat?flat-1:0);
        for (int k=0;k<n;k++) {
            EnumVariant *v=&it->variants[order[k]]; Text to=fmt(g,"out.u.%s",ident(g,v->name));
            line(g,k==n-1?"default:":"case %d:",k); g->indent++; line(g,"out.tag = %d;",order[k]);
            for (int j=0;j<v->tuple_count;j++) line(g,"%s.f%d = %s;",to,j,make(g,sized(g,v->tuple_types[j]),NULL,NULL));
            make_fields(g,v->struct_fields,v->struct_field_count,to,NULL,NULL);
            line(g,"break;"); g->indent--;
        }
        line(g,"}"); line(g,"clack_draw_out(d);");
    } else if (it) {
        line(g,"clack_draw_in(d);"); make_fields(g,it->fields,it->field_count,"out",NULL,NULL); line(g,"clack_draw_out(d);");
        if (free_fields(it) && in_library(g,it) && starts(it->name,"NonZero")) line(g,"if (!out.n) out.n = 1;");
    }
    if (it && it->on_drop && !one) line(g,"out.cl_live = true;");
    line(g,"return out;"); aside_end(g,&a);
    return name;
}

/* ---- one test ---- */
static void new_function(CG *g,Item *fn,Text owner) {
    g->fn=fn; g->owner=owner; g->vars=g->params=g->old=NULL; g->drops=NULL; g->proof_tab=NULL; g->cur_mir=NULL; g->at_file=NULL; g->open=NULL;
    g->dead=g->ending=g->whole=g->has_return=g->unwinds=false; g->keeps=0; g->lends=g->lends_from=NULL; if (g->tops.data) g->tops.data[g->tops.len=0]=0;
}
static Text test_name(CG *g,Item *fn,Text owner) {
    if (!owner && !fn->for_types) return fn->module?fmt(g,"%s::%s",fn->module,fn->source_name?fn->source_name:fn->name):fn->source_name?fn->source_name:fn->name;
    Text n=fn->for_types || !fn->source_name?last(fn->name):fn->source_name;
    if (!owner) return n;
    Item *it=user_type(g,owner); Text of=it?written(it):owner; if (it && it->target_ref) of=it->name;
    if (starts(n,fmt(g,"%s__",of))) n+=strlen(of)+2;
    return it && it->module?fmt(g,"%s::%s::%s",it->module,of,n):fmt(g,"%s::%s",of,n);
}
/* How the test takes parameter i, and the type of the value behind that. */
static Text given_type(CG *g,Item *fn,Text owner,int i) {
    Param *p=&fn->params[i];
    if (p->is_self) return owner;
    Text old=g->owner; g->owner=owner; Text t=sized(g,p->type); g->owner=old;
    return t && *t=='&'?behind_type(g,t):t;
}
static bool by_pointer(CG *g,Item *fn,Text owner,int i) { Text t=param_type(g,&fn->params[i],owner); return t && *t=='&'; }
static Text admits(CG *g,Item *fn,Text owner,Text sym) {
    if (!fn->requires_count) return "NULL";
    new_function(g,fn,owner);
    Text name=fmt(g,"cl_admits_%s",sym);
    line(g,"static bool %s(void **given) {",name); g->indent++;
    size_t top=g->out->len;
    for (int i=0;i<fn->param_count;i++) {
        Param *p=&fn->params[i]; Text t=param_type(g,p,owner),n=fmt(g,"p%d",i);
        if (by_pointer(g,fn,owner,i)) line(g,"%s%s = given[%d];",ctype(g,t),n,i); else line(g,"%s %s = *(%s *)given[%d];",storage(g,t),n,storage(g,t),i);
        Value v=val(t,n); v.param=v.seen=true; bind(g,p->is_self?"self":p->name,v);
    }
    g->params=g->vars; line(g,"bool ok;");
    for (int i=0;i<fn->requires_count;i++) {
        Drop *mark=g->drops; line(g,"ok = %s;",eval(g,fn->requires_clauses[i],"bool").code); leave(g,mark); line(g,"if (!ok) return false;");
    }
    if (g->tops.len) sb_insert(g->out,top,g->tops.data);
    if (g->keeps) sb_insert(g->out,top,"    ClackKept **const cl_panic_at = &clack_kept;\n");
    line(g,"return true;"); g->indent--; line(g,"}\n");
    return name;
}
/* The call of a test, or of a function with a contract, and what of its result means that it went well. */
static void call_given(CG *g,Item *fn,Text owner,Text args,bool test) {
    Text t=ret_type(g,fn,owner),call=fmt(g,"%s(%s)",symbol(g,fn,owner),args);
    if (empty(t)) line(g,"%s;",call);
    else if (test && result(t)) {
        line(g,"%s r = %s;",ctype(g,t),call); line(g,"status = r.is_ok ? 0 : 1;");
        if (string(arg(g,t,1))) line(g,"if (!r.is_ok) clack_io_eprintln(r.err);");
        drop(g,val(t,"r"));
    } else if (test && eq(t,"bool")) line(g,"status = %s ? 0 : 1;",call);
    else if (managed(g,t)) drop(g,local(g,t,call));
    else if (test && integer(t)) line(g,"status = (int)%s;",call);
    else line(g,"(void)%s;",call);
}
static Text knobs_and_limits(CG *g,Aims *a,Text sym) {
    if (!a->limits) return "NULL, 0, NULL, 0";
    line(g,"static const ClackKnob cl_knobs_%s[] = {",sym);
    for (int i=0;i<a->knobs;i++) line(g,"    { %s, %s },",a->knob[i].real?"0":a->knob[i].lo,a->knob[i].real?"0":a->knob[i].hi);
    line(g,"};"); line(g,"static const ClackLimit cl_limits_%s[] = {",sym);
    for (int i=0;i<a->limits;i++) {
        Limit *l=&a->limit[i]; Text k="",b="";
        for (int j=0;j<l->n;j++) { k=fmt(g,"%s%s%d",k,j?", ":"",l->knob[j]); b=fmt(g,"%s%s%d",b,j?", ":"",l->by[j]); }
        line(g,"    { %d, { %s }, { %s }, %s, %s, %.17g },",l->n,k,b,l->real?"0":l->most,l->real?"true":"false",l->real?l->fmost:0.0);
    }
    line(g,"};\n");
    return fmt(g,"cl_knobs_%s, %d, cl_limits_%s, %d",sym,a->knobs,sym,a->limits);
}
static void add_test(CG *g,Item *fn,Text owner,StrBuf *table) {
    bool test=!g->opt->contracts; Text sym=symbol(g,fn,owner),name=test_name(g,fn,owner),why=NULL,panics="NULL",aims="NULL, 0, NULL, 0"; bool alone=false,ignored=test && attr(fn,"ignore"); uint32_t shape=2166136261u;
    for (int i=0;test && i<fn->attr_count;i++) {
        alone|=eq(fn->attrs[i].name,"serial");
        if (!eq(fn->attrs[i].name,"should_panic")) continue;
        Text said=fn->attrs[i].arg; panics=quote(g,!said?"":starts(said,"expected=")?said+9:said);
    }
    for (int i=0;i<fn->param_count && !why;i++) {
        Text t=given_type(g,fn,owner,i);
        if (!can_make(g,t,&why,NULL)) {
            why=fmt(g,"no value of type `%s` can be made for `%s`",why,fn->params[i].is_self?"self":fn->params[i].name);
            if (test) error(g,fn->params[i].type?fn->params[i].type->span:fn->span,fmt(g,"%s: a test can have parameters that are numbers, bool, char, texts, lists, maps, sets, Option, Result, tuples, and structs and enums of these. Take what the value is made from instead, and make it in the test",why));
        }
        for (Text c=t;c && *c;c++) shape=(shape^(unsigned char)*c)*16777619u;
        shape=(shape^',')*16777619u;
    }
    for (Text c=name;*c;c++) shape=(shape^(unsigned char)*c)*16777619u;
    Text entry=fmt(g,"cl_case_%s",sym);
    int schedules=1,how=g->sim && test?simulation(g,fn,&schedules):0;
    if (how && g->opt->wasm) error(g,fn->span,"a simulated test needs threads, which WebAssembly has none of: run it on this machine");
    if (how && fn->param_count) error(g,fn->span,"a simulated test has no parameters: its interleavings are what is tried");
    if (how && !fn->param_count) {  /* in a function of its own: what comes after it is not the end of the process yet */
        new_function(g,fn,owner); line(g,"static int cl_sim_%s(void) {",sym); g->indent++; exit_status(g,fn,true); g->indent--; line(g,"}");
        line(g,"static int %s(ClackDraw *d) {",entry); g->indent++; line(g,"(void)d;"); line(g,"int over = clack_sim_test(%s, %d, %d, %s);",quote(g,name),how,schedules,panics);
        line(g,"return over >= 0 ? over : clack_sim_over(cl_sim_%s());",sym); g->indent--; line(g,"}\n");
    } else if (!why && !fn->param_count) {
        new_function(g,fn,owner); line(g,"static int %s(ClackDraw *d) {",entry); g->indent++;
        if (g->opt->contracts) { line(g,"void *none[1] = {0}; if (!clack_draw_admit(d, NULL, none)) return 2;"); line(g,"int status = 0;"); call_given(g,fn,owner,"",false); line(g,"return status;"); } else { line(g,"(void)d;"); exit_status(g,fn,true); }
        g->indent--; line(g,"}\n");
    } else if (!why) {
        Aims *a=arena_alloc(&g->mem,sizeof *a); *a=(Aims){.fn=fn,.owner=owner};
        for (int i=0;i<fn->requires_count;i++) limits_of(g,a,fn->requires_clauses[i],true);
        Text ok=admits(g,fn,owner,sym); aims=knobs_and_limits(g,a,sym);
        new_function(g,fn,owner);
        line(g,"static int %s(ClackDraw *d) {",entry); g->indent++; line(g,"int status = 0;");
        Text all="",args="";
        for (int i=0;i<fn->param_count;i++) {
            Text t=given_type(g,fn,owner,i),at=fn->params[i].is_self?"self":fn->params[i].name; Item *it=user_type(g,t); bool apart=false;
            for (int k=0;k<a->knobs;k++) apart|=starts(a->knob[k].path,fmt(g,"%s.",at)) && !eq(a->knob[k].path,fmt(g,"%s.len()",at));
            if (apart && it && it->kind==ITEM_STRUCT && !one_kind(g,it) && !it->on_put) {  /* its fields have limits: it is made here */
                line(g,"%s a%d = {0};",storage(g,t),i); make_fields(g,it->fields,it->field_count,fmt(g,"a%d",i),a,at);
                if (it->on_drop) line(g,"a%d.cl_live = true;",i);
            } else line(g,"%s a%d = %s;",storage(g,t),i,make(g,t,a,at));
            all=fmt(g,"%s%s&a%d",all,i?", ":"",i); args=fmt(g,"%s%s%sa%d",args,i?", ":"",by_pointer(g,fn,owner,i)?"&":"",i);
        }
        line(g,"void *all[] = { %s };",all);
        line(g,"if (!clack_draw_admit(d, %s, all)) {",ok); g->indent++;
        for (int i=fn->param_count;i-->0;) drop(g,val(unsized(g,given_type(g,fn,owner,i)),fmt(g,"a%d",i)));
        line(g,"return 2;"); g->indent--; line(g,"}");
        line(g,"if (clack_draw_shows(d)) {"); g->indent++;
        for (int i=0;i<fn->param_count;i++) {
            Text t=unsized(g,given_type(g,fn,owner,i)); Drop *mark=g->drops;
            line(g,"{"); g->indent++; line(g,"clack_draw_say(%s, %s);",quote(g,fn->params[i].is_self?"self":fn->params[i].name),as_string(g,val(t,fmt(g,"a%d",i)),"?").code); leave(g,mark); g->indent--; line(g,"}");
        }
        g->indent--; line(g,"}");
        call_given(g,fn,owner,args,test);
        for (int i=fn->param_count;i-->0;) if (by_pointer(g,fn,owner,i) || !managed(g,param_type(g,&fn->params[i],owner)) || only_reads(g,fn,i)) drop(g,val(unsized(g,given_type(g,fn,owner,i)),fmt(g,"a%d",i)));
        line(g,"return status;"); g->indent--; line(g,"}\n");
    }
    bool given=fn->param_count || g->opt->contracts;
    sb_printf(table,"    { %s, %s, %s, %s, %s, %s, %s, %uu, %s },\n",quote(g,name),why?"NULL":entry,panics,ignored?"true":"false",given?"true":"false",alone?"true":"false",how?"true":"false",(unsigned)shape,aims);
    ClackTests *to=g->opt->tests; if (!to) return;
    if (to->n==to->cap) { ClackTest *v=arena_alloc(to->arena,sizeof *v*(size_t)(to->cap=to->cap?2*to->cap:64)); if (to->n) memcpy(v,to->v,sizeof *v*(size_t)to->n); to->v=v; }
    to->v[to->n++]=(ClackTest){.name=arena_strdup(to->arena,name),.entry=why?NULL:arena_strdup(to->arena,entry),.fn=fn,.ignored=ignored,.given=given,.alone=alone,.panics_with=strlen(panics)>4,.skip=why?arena_strdup(to->arena,why):NULL};
}
static bool has_contract(Item *fn) { return !fn->package && fn->body && (fn->requires_count || fn->ensures_count) && !fn->is_test && !fn->is_bench && !fn->is_unsafe && !fn->check_only && !fn->generic_count; }
static void test_runner(CG *g,StrBuf *table) {
    for (int i=0;i<g->p->fn_count;i++) {
        Item *fn=g->p->all_fns[i];
        if (g->opt->contracts?has_contract(fn) && fn->span.file_id!=g->p->library_file && !owner_of(g,fn):!fn->package && (fn->is_test || attr(fn,"test"))) add_test(g,fn,NULL,table);
    }
    for (int i=0;g->opt->contracts && i<g->p->impl_count;i++) for (int j=0;j<g->p->all_impls[i]->method_count;j++) {
        Item *fn=g->p->all_impls[i]->methods[j]; if (has_contract(fn) && !in_library(g,fn)) add_test(g,fn,g->p->all_impls[i]->target_type,table);
    }
}
/* ---- one benchmark: a function that runs it n times ---- */
static void bench_runner(CG *g,StrBuf *table) {
    for (int i=0;i<g->p->fn_count;i++) {
        Item *fn=g->p->all_fns[i];
        if (fn->package || (!fn->is_bench && !attr(fn,"bench"))) continue;
        if (fn->param_count) { error(g,fn->span,"a benchmark has no parameters: make what it works on in it, or in a `static`"); continue; }
        new_function(g,fn,NULL); Text t=ret_type(g,fn,NULL),sym=symbol(g,fn,NULL);
        line(g,"static void cl_bench_%s(uint64_t n) {",sym); g->indent++;
        line(g,"%s (*volatile run)(void) = %s;",ctype(g,t),sym);  /* the C compiler does not see what is called, so each run takes place */
        line(g,"for (; n; --n) {"); g->indent++;
        if (empty(t)) line(g,"run();");
        else { line(g,"%s r = run(); CLACK_BLACK_BOX(&r);",ctype(g,t)); drop(g,val(t,"r")); }
        g->indent--; line(g,"}"); g->indent--; line(g,"}\n");
        sb_printf(table,"    { %s, cl_bench_%s },\n",quote(g,shown_name(g,fn)),sym);
    }
}
