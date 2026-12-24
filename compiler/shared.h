/* An `Option` of a text needs no room of its own to say whether there is one: each text has an address, also an empty one, and None has none.
 * `is_some` is that address, so `val` is set after it, and what sets `is_some` last says so with clack_str_there. */
static bool text_option(CG *g,Text t) { return option(t) && eq(storage(g,arg(g,t,0)),"ClackString"); }
/* `Some(code)` as C writes it. */
static Text some_form(CG *g,Text t,Text code) { return text_option(g,t)?fmt(g,"{ .val = %s }",code):fmt(g,"{ .is_some = true, .val = %s }",code); }
/* The value is in x already: whether it counts. */
static void set_some(CG *g,Text t,Text x,Text there) {
    if (text_option(g,t)) line(g,"clack_str_there(&%s.val, %s);",x,there); else line(g,"%s.is_some = %s;",x,there);
}
/* `Box<T>`, `Arc<T>` (which `Rc<T>` is as well) and `Weak<T>` of the library are one pointer in C, to one block of memory with the value in it.
 * Before the value of an `Arc` are its two counts (clack_share_new, clack_rt.h). The library writes them as a struct with a list of one in it,
 * `v`, and that is what every stage before this one sees: `b.v[0]` is the value. What the library does with `v` as a whole is written here
 * instead. An `Arc<dyn Shape>` is an `Arc<Box<dyn Shape>>`: it has the enum of that Box in itself, which says the type, and whose pointer goes
 * to the block that an `Arc<Sq>` has. A moved one is all zeros. */
enum { ONE_BOX=1, ONE_ARC, ONE_WEAK };
static int one_kind(CG *g,Item *it) {
    if (!it || it->kind!=ITEM_STRUCT || it->field_count!=1 || !g->p || (it->span.file_id!=g->p->traits_file && it->span.file_id!=g->p->library_file)) return 0;
    Text n=it->target_ref && it->target_ref->name?it->target_ref->name:it->name;
    if (eq(it->source_name,"Box") && it->span.file_id==g->p->traits_file) return ONE_BOX;
    return eq(n,"Arc__std")?ONE_ARC:eq(n,"Weak__std")?ONE_WEAK:0;
}
static Text one_of_it(CG *g,Item *it) { return elem(g,type(g,it->fields[0].type)); }
/* The enum of a `Box<dyn Shape>` that is in the `Arc` itself. */
static Item *one_dyn(CG *g,Item *it) { Item *in=one_kind(g,it)>ONE_BOX?user_type(g,one_of_it(g,it)):NULL; return in && in->boxed_dyn?in:NULL; }
/* The value at that address. */
static Text one_value(CG *g,Text t,Text at) { return fmt(g,"(*(%s *)%s)",storage(g,t),at); }
static void one_fields(CG *g,StrBuf *b,Item *it) {
    Item *in=one_dyn(g,it);
    if (!in) sb_push_str(b,"    void *v;\n"); else sb_printf(b,"    %s v;\n%s",storage(g,one_of_it(g,it)),in->variants[0].tuple_count?"":"    void *none;\n");
}
/* `b.v[i]` of the x that `b.v` is, and how many there are: none where it was moved. */
static Text one_there(CG *g,Value x) { return x.one==1?fmt(g,"%s != NULL",x.code):x.one==2?fmt(g,"*(void **)&%s.u != NULL",x.code):"0"; }
static Text one_place(CG *g,Value x,Text of,Text i) { return x.one==1?fmt(g,"((%s *)%s)[%s]",storage(g,of),x.code,i):fmt(g,"(&%s)[%s]",x.code,i); }
/* The pointer in the one that `at` is. */
static Text one_pointer(CG *g,Item *it,Text at) {
    Item *in=one_dyn(g,it);
    return !in?fmt(g,"%s.v",at):in->variants[0].tuple_count?fmt(g,"(*(void **)&%s.v.u)",at):fmt(g,"%s.none",at);
}
