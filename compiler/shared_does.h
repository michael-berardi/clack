/* What is done with a `Box`, an `Arc` and a `Weak` as a whole (shared.h): copied, released, and the functions of the library that do more
 * than look at the value. Their bodies in the library say the same to the stages before; what runs is this. */
/* The type of the value that the n-th kind of `dyn` has. */
static Text one_behind(CG *g,Item *dyn,int n) { return one_of_it(g,user_type(g,type(g,dyn->variants[n].tuple_types[0]))); }
/* `at` is where the value of `whole` is: what is in it ends, and the memory stays. */
static void one_ends(CG *g,Item *it,Text whole,Text at) {
    Item *dyn=one_dyn(g,it); Text t=one_of_it(g,it);
    if (!dyn) { drop(g,val(t,one_value(g,t,at))); return; }
    line(g,"switch (%s.v.tag) {",whole);
    for (int i=0;i<dyn->variant_count;i++) if (dyn->variants[i].tuple_count) {
        Text of=one_behind(g,dyn,i); if (!managed(g,of)) continue;
        line(g,"case %d:",i); g->indent++; drop(g,val(of,one_value(g,of,at))); line(g,"break;"); g->indent--;
    }
    line(g,"default: break;"); line(g,"}");
}
/* `out` is a Box with a copy of what `from` has. */
static void box_copied(CG *g,Item *it,Text from,int does) {
    const TypeExpr *list=it->fields[0].type; bool parts=g->parts; g->parts=clack_only_views(list->texts); Text t=one_of_it(g,it),ct=storage(g,t);
    line(g,"%s out = {0};",ctype(g,it->name)); line(g,"if (%s.v) {",from); g->indent++;
    line(g,"%s *to = clack_alloc(sizeof(%s));",ct,ct); line(g,"*to = %s;",duplicate_as(g,t,one_value(g,t,fmt(g,"%s.v",from)),does)); line(g,"out.v = to;");
    g->indent--; line(g,"}"); g->parts=parts;
}
static void one_glue(CG *g,Item *it,int does) {
    int kind=one_kind(g,it); bool clone=does==CLONE || does==LOOK; Text ct=ctype(g,it->name),t=one_of_it(g,it);
    if (clone && kind!=ONE_BOX) {  /* also where only the compiler asked: there is one value, and one more that has it */
        line(g,"%s out = src;",ct); line(g,"if (%s) clack_share_%s(%s);",one_pointer(g,it,"out"),kind==ONE_ARC?"more":"seen",one_pointer(g,it,"out")); return;
    }
    if (does==CLONE && it->on_clone) { line(g,"%s out = %s(&src);",ct,symbol(g,it->on_clone,it->name)); return; }
    if (clone) { box_copied(g,it,"src",does); return; }
    line(g,"void *at = %s;",one_pointer(g,it,"(*src)")); line(g,"if (!at) return;");
    if (does==OWN) { if (kind==ONE_BOX) own(g,val(t,one_dyn(g,it)?"src->v":one_value(g,t,"at")),"mine"); return; }
    line(g,"%s = NULL;",one_pointer(g,it,"(*src)"));
    if (kind==ONE_ARC) line(g,"if (!clack_share_less(at)) return;");
    if (kind!=ONE_WEAK) one_ends(g,it,"(*src)","at");
    line(g,kind==ONE_BOX?"clack_free(at);":"clack_share_unseen(at);");
}
/* The sizes of all that such a `dyn` may be. */
static void one_sizes(CG *g,Item *dyn) {
    line(g,"static const size_t cl_sizes[] = {"); g->indent++;
    for (int i=0;i<dyn->variant_count;i++) line(g,"%s,",dyn->variants[i].tuple_count?fmt(g,"sizeof(%s)",storage(g,one_behind(g,dyn,i))):"0");
    g->indent--; line(g,"};");
}
/* `to` gets the value of the Arc `from`, whose block is at `at` and goes. */
static void one_out(CG *g,Item *it,Text from,Text to) {
    Item *dyn=one_dyn(g,it); Text t=one_of_it(g,it);
    if (!dyn) line(g,"%s = %s;",to,one_value(g,t,"at"));
    else {
        one_sizes(g,dyn); line(g,"void *cl_box = clack_alloc(cl_sizes[%s.v.tag]);",from); line(g,"memcpy(cl_box, at, cl_sizes[%s.v.tag]);",from);
        line(g,"%s = %s.v;",to,from); line(g,"%s = cl_box;",fmt(g,"(*(void **)&%s.u)",to));
    }
    if (!empty(t)) own(g,val(t,to),"true");
    line(g,"clack_share_unseen(at);");
}
static bool one_written(CG *g,Item *fn,Text owner) {
    if (!g->p || (fn->span.file_id!=g->p->library_file && fn->span.file_id!=g->p->traits_file)) return false;
    Text n=last(fn->source_name?fn->source_name:fn->name); Item *it=owner?user_type(g,owner):NULL; int kind=one_kind(g,it);
    static Text const free_ones[]={"arc__inside__","arc__as_dyn__","weak__inside__","weak__as_dyn__",NULL}; bool conv=false;
    if (!owner) for (int i=0;free_ones[i];i++) conv|=eq(n,free_ones[i]);
    if (!kind && !conv) return false;
    Value v[2]={{0}}; for (int i=0;i<fn->param_count && i<2;i++) v[i]=deref(g,lookup(g->vars,fn->params[i].is_self?"self":fn->params[i].name));
    for (int i=0;i<fn->param_count && i<2;i++) {  /* what this function only reads its caller keeps, and what is kept in here is a copy then */
        Text t=param_type(g,&fn->params[i],owner); if (v[i].seen && *t!='&' && managed(g,t)) { Text own=fresh(g); line(g,"%s %s = %s;",ctype(g,t),own,duplicate(g,t,v[i].code)); v[i].code=own; }
    }
    Text a=v[0].code,at=kind && a?one_pointer(g,it,a):NULL;
    if (conv) {  /* the Box says what is in there; both go into one */
        line(g,"%s out = {0};",ctype(g,g->ret));
        if (eq(n,"arc__inside__") || eq(n,"weak__inside__")) line(g,"out.v = %s;",one_pointer(g,user_type(g,v[0].type),a)); else line(g,"out.v = %s;",v[1].code);
        line(g,"return out;"); return true;
    }
    Text t=one_of_it(g,it),ct=storage(g,t); Item *dyn=one_dyn(g,it);
    if (eq(n,"drop")) return true;  /* see one_glue */
    if (eq(n,"new") && !fn->param_count) { line(g,"return (%s){0};",ctype(g,g->ret)); return true; }
    if (eq(n,"new")) {
        line(g,"%s out = {0};",ctype(g,g->ret));
        if (dyn) {
            one_sizes(g,dyn); line(g,"out.v = %s;",a); line(g,"void *from = %s, *at = clack_share_new(cl_sizes[%s.tag]);",one_pointer(g,it,"out"),a);
            line(g,"memcpy(at, from, cl_sizes[%s.tag]); clack_free(from);",a); line(g,"%s = at;",one_pointer(g,it,"out"));
            if (kind==ONE_ARC) own(g,val(t,"out.v"),"false");
        } else {
            line(g,"%s *at = %s(sizeof(%s));",ct,kind==ONE_BOX?"clack_alloc":"clack_share_new",ct); line(g,"*at = %s;",empty(t)?"0":a); line(g,"out.v = at;");
            if (kind==ONE_ARC && !empty(t)) own(g,val(t,one_value(g,t,"at")),"false");
        }
        line(g,"return out;"); return true;
    }
    if (kind==ONE_BOX) {
        if (eq(n,"leak")) { line(g,a_slice(g->ret)?"return *(%s *)%s;":"return (%s)%s;",ctype(g,g->ret),at); return true; }
        if (eq(n,"clone")) { box_copied(g,it,a,CLONE); line(g,"return out;"); return true; }
        if (!eq(n,"out__")) return false;
        if (empty(t)) line(g,"clack_free(%s);",at); else { line(g,"%s out = %s;",ct,one_value(g,t,at)); line(g,"clack_free(%s); return out;",at); }
        return true;
    }
    static const struct { Text n,gives; } asks[]={{"strong_count","strong"},{"weak_count","weak"},{"sole__","sole"}};
    for (size_t i=0;i<sizeof(asks)/sizeof(*asks);i++) if (eq(n,asks[i].n)) { line(g,"return %s ? clack_share_%s(%s) : 0;",at,asks[i].gives,at); return true; }
    if (eq(n,"ptr_eq")) { line(g,"return %s == %s;",at,one_pointer(g,it,v[1].code)); return true; }
    if (eq(n,"clone") || eq(n,"downgrade")) {
        line(g,"%s out = {0}; out.v = %s.v;",ctype(g,g->ret),a);
        line(g,"if (%s) clack_share_%s(%s);",at,kind==ONE_ARC && eq(n,"clone")?"more":"seen",at); line(g,"return out;"); return true;
    }
    if (eq(n,"upgrade")) { line(g,"%s out = {0};",ctype(g,g->ret)); line(g,"if (%s && clack_share_up(%s)) { out.is_some = true; out.val.v = %s.v; }",at,at,a); line(g,"return out;"); return true; }
    if (eq(n,"try_unwrap") || eq(n,"into_inner")) {
        bool whole=eq(n,"try_unwrap");
        line(g,"%s out = {0}; void *at = %s;",ctype(g,g->ret),at);
        line(g,"if (clack_share_%s(at)) {",whole?"take":"less"); g->indent++;
        line(g,whole?"out.is_ok = true;":"out.is_some = true;"); if (!empty(t)) one_out(g,it,a,whole?"out.ok":"out.val"); else line(g,"clack_share_unseen(at);");
        g->indent--; line(g,whole?"} else out.err = %s;":"}",a); line(g,"return out;"); return true;
    }
    return false;
}
/* The body of `fn`, where it is one of these; otherwise nothing is written. */
static bool one_body(CG *g,Item *fn,Text owner) {
    size_t from=g->out->len; if (one_written(g,fn,owner)) return true;
    if (g->out->data) g->out->data[g->out->len=from]=0;
    return false;
}
