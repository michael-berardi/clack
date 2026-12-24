/* Whether a value of one type may hold a reference to a value of another, or to a part of it. `HashMap<&str, i32>` holds nothing that refers
 * to a guard of itself: only a text can be behind its references, and there is none in the guard but behind a `&`, which stays when the guard
 * goes. What is not known for sure may hold anything. */
typedef struct { const char *names[256]; const Item *been[256]; int n,items; bool any,text; } Kinds;
static void add_kind(Kinds *k,const char *n) {
    for (int i=0;i<k->n;i++) if (eq(k->names[i],n)) return;
    if (k->n==256) k->any=true; else k->names[k->n++]=n;
}
static bool first_time(Kinds *k,const Item *it) {
    for (int i=0;i<k->items;i++) if (k->been[i]==it) return false;
    if (k->items==256) { k->any=true; return false; }
    k->been[k->items++]=it; return true;
}
typedef void Walk(const SemaProgram *,const TypeExpr *,Kinds *,Kinds *,int);
/* The number with which an Arc, a Mutex or a Condvar of the library counts or finds its handle: nothing gives a reference to that. */
static bool own_count(const SemaProgram *s,const Item *it,const StructField *f) {
    return it->span.file_id==s->library_file && !f->is_pub && (eq(f->name,"n") || eq(f->name,"m") || eq(f->name,"c")) && f->type && f->type->kind==TY_NAMED && eq(f->type->name,"i64");
}
static void walk_item(const SemaProgram *s,const Item *it,Walk *walk,Kinds *a,Kinds *b,int steps) {
    if (it->target_ref) for (int i=0;i<it->target_ref->arg_count;i++) walk(s,it->target_ref->args[i],a,b,steps);
    for (int j=0;j<it->field_count;j++) if (!own_count(s,it,&it->fields[j])) walk(s,it->fields[j].type,a,b,steps);
    for (int j=0;j<it->variant_count;j++) {
        EnumVariant *v=&it->variants[j];
        for (int k=0;k<v->tuple_count;k++) walk(s,v->tuple_types[k],a,b,steps);
        for (int k=0;k<v->struct_field_count;k++) walk(s,v->struct_fields[k].type,a,b,steps);
    }
}
/* 1: a number, or a text (2); 3: a container the compiler knows, with what is in it said; 0: another type. */
static int plain_kind(const TypeExpr *t) {
    static const char *const plain[]={"i8","i16","i32","i64","i128","isize","u16","u32","u64","u128","usize","bool","f32","f64","char","()","!",NULL};
    if (eq(t->name,"str") || eq(t->name,"String") || eq(t->name,"u8")) return 2;
    for (int i=0;plain[i];i++) if (eq(t->name,plain[i])) return 1;
    return t->arg_count && (eq(t->name,"Vec") || eq(t->name,"Option") || eq(t->name,"Result") || eq(t->name,"Map"))?3:0;
}
static const TypeExpr *found_out(const TypeExpr *t) { while (t && t->kind==TY_INFER && t->inner) t=t->inner; return t; }
static bool same_text(const TypeExpr *a,const TypeExpr *b,int steps) {
    a=found_out(a); b=found_out(b);
    if (!a || !b || steps>40) return a==b;
    if (a->kind!=b->kind || a->kind==TY_INFER || a->is_mut!=b->is_mut || a->arg_count!=b->arg_count || a->array_len!=b->array_len || !(a->name==b->name || eq(a->name,b->name)) || !same_text(a->inner,b->inner,steps+1)) return false;
    for (int i=0;i<a->arg_count;i++) if (!same_text(a->args[i],b->args[i],steps+1)) return false;
    return true;
}
/* The copy of a generic type that is meant where it is written as in the program, `HashMap<&str, i32>`, and not by the name of the copy; all
 * copies where that is not clear. */
typedef struct { int at; bool named,all; } Copies;
static bool is_copy_of(const Item *it,const TypeExpr *t) { return it->target_ref && it->target_ref->arg_count && eq(it->target_ref->name,t->name); }
static void next_copy(const SemaProgram *s,const TypeExpr *t,Copies *c) {
    if (c->named) { c->at=s->types.next[c->at]; return; }
    int n=s->struct_count+s->enum_count,i=c->at+1;
    if (c->all) { while (i<n && !is_copy_of(type_at(s,i),t)) i++; c->at=i<n?i:-1; } else c->at=-1;
}
static Copies copies_of(const SemaProgram *s,const TypeExpr *t) {
    Copies c={.at=clack_named(&s->types,t->name)}; c.named=c.at>=0; int n=s->struct_count+s->enum_count;
    if (c.named || !t->arg_count) return c;
    for (int i=0;i<n;i++) if (is_copy_of(type_at(s,i),t)) { TypeExpr one=*type_at(s,i)->target_ref; one.is_mut=t->is_mut; one.kind=t->kind; if (same_text(&one,t,0)) { c.at=i; return c; } }
    c.all=true; c.at=-1; next_copy(s,t,&c); return c;
}
/* `in`: the kinds of all that is a part of such a value, however deep, or behind a `&mut` in it, but not of what is behind a `&`. */
static void parts_in(const SemaProgram *s,const TypeExpr *t,Kinds *in,Kinds *none,int steps) {
    t=found_out(t); if (in->any) return;
    if (!t || steps>60 || t->raw) { in->any=true; return; }
    if (t->kind==TY_REF) { add_kind(in,"&"); if (t->is_mut) parts_in(s,t->inner,in,none,steps+1); return; }  /* a `&&T` can be of the reference itself */
    if (t->kind==TY_ARRAY || t->kind==TY_SLICE) { parts_in(s,t->inner,in,none,steps+1); return; }
    for (int i=0;i<t->arg_count;i++) parts_in(s,t->args[i],in,none,steps+1);
    if (t->kind==TY_TUPLE) return;
    if (t->kind!=TY_NAMED || !t->name) { in->any=true; return; }
    int plain=plain_kind(t); if (plain==2) in->text=true; else if (plain) add_kind(in,t->name);
    if (plain) return;
    bool found=false;
    for (Copies c=copies_of(s,t);c.at>=0;next_copy(s,t,&c)) {
        const Item *it=type_at(s,c.at); found=true; if (!first_time(in,it)) continue;
        if (!it->field_count && !it->variant_count && it->span.file_id==s->library_file) in->text=true;  /* `Path` and the like: a text without a size */
        add_kind(in,it->target_ref && it->target_ref->name?it->target_ref->name:it->name); walk_item(s,it,parts_in,in,none,steps+1);
    }
    if (!found) in->any=true;
}
/* `of`: the kinds of all that may be behind a reference in such a value, at any depth. `been`: where this has been already. */
static void behind_in(const SemaProgram *s,const TypeExpr *t,Kinds *of,Kinds *been,int steps) {
    t=found_out(t); if (of->any) return;
    if (!t || steps>60 || t->raw) { of->any=true; return; }
    if (t->kind==TY_REF) {
        /* A part of a list or of a tuple is what is behind it as well: what these are of is what counts. */
        const TypeExpr *to=found_out(t->inner);
        while (to && (to->kind==TY_ARRAY || to->kind==TY_SLICE || (eq(to->name,"Vec") && to->arg_count==1))) to=found_out(to->kind==TY_NAMED?to->args[0]:to->inner);
        int plain=to && to->kind==TY_NAMED && to->name?plain_kind(to):0; bool found=false;
        if (plain==2) of->text=true;
        else if (plain) add_kind(of,to->name);
        else if (to && to->kind==TY_REF) add_kind(of,"&");  /* a name that is a reference can be referred to like any other */
        else if (to && to->kind==TY_NAMED && to->name && !plain) for (Copies c=copies_of(s,to);c.at>=0;next_copy(s,to,&c)) {
            const Item *it=type_at(s,c.at); found=true;
            if (!it->field_count && !it->variant_count) of->any=true;
            add_kind(of,it->target_ref && it->target_ref->name?it->target_ref->name:it->name);
        }
        if (to && to->kind==TY_REF) add_kind(of,"&"); else if (!plain && !found) of->any=true;
        behind_in(s,t->inner,of,been,steps+1); return;
    }
    if (t->kind==TY_ARRAY || t->kind==TY_SLICE) { behind_in(s,t->inner,of,been,steps+1); return; }
    for (int i=0;i<t->arg_count;i++) behind_in(s,t->args[i],of,been,steps+1);
    if (t->kind==TY_TUPLE) return;
    if (t->kind!=TY_NAMED || !t->name) { of->any=true; return; }
    int plain=plain_kind(t); if (plain==2) of->text|=!eq(t->name,"u8");  /* a text can be a part of another one, whatever its type says */
    if (plain) return;
    bool found=false;
    for (Copies c=copies_of(s,t);c.at>=0;next_copy(s,t,&c)) {
        const Item *it=type_at(s,c.at); found=true;
        if (is_guard(it)) { of->any=true; return; }  /* its list is that of its cell */
        if (first_time(been,it)) walk_item(s,it,behind_in,of,been,steps+1);
    }
    of->any|=!found || been->any;
}
static bool may_refer(const SemaProgram *s,const TypeExpr *holder,const TypeExpr *to) {
    Kinds of={.n=0},been={.n=0},in={.n=0};
    if (!holder || !to) return true;
    behind_in(s,holder,&of,&been,0); if (of.any) return true;
    if (!of.n && !of.text) return false;
    parts_in(s,to,&in,NULL,0); if (in.any || (in.text && of.text)) return true;
    for (int i=0;i<of.n;i++) for (int k=0;k<in.n;k++) if (eq(of.names[i],in.names[k])) return true;
    return false;
}
