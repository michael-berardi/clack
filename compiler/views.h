/* Text that is a part of other text. `s.trim()`, `&s[1..]` and what a function cuts out of what it is given are `&str` in Rust: no
 * bytes are copied, and what they are cut from stays lent. Here a text has room for that (`cap` 0: its bytes are not its own), and this
 * finds out where it can be used: it follows every text from where it is made to all the places it goes to. A place (a variable, a
 * parameter, a field, what a function returns) holds views when nothing else ever comes there. Where that is not so, or not known,
 * the text is copied. The marks are for code generation, and for the borrow checker, which then sees to it that what is
 * cut from is still there. Included by mir.c. */
enum { A_VIEW=1, A_LITERAL=2, ITS_OWN=4, A_POINTER=8, NOT_KNOWN=16, OF_OTHERS=A_VIEW|A_LITERAL };  /* what has come to a place; all together in `texts` */
typedef struct Held { const char *name; unsigned char *texts; TypeExpr *type; Pattern *pat; bool param,mut; int inside; struct Held *up; } Held;
/* Where a value goes: it is only looked at; to C, which wants a zero behind it; to somebody who keeps it; or to a place. */
typedef struct { enum { LOOKED_AT, TO_C, KEPT, PLACED } how; unsigned char *texts; bool stays; } Goes;  /* `stays`: the place is still there when the function is done */
typedef struct Around { const char *label; bool block; Goes to; struct Around *up; } Around;
typedef struct { Lower *l; Item *fn; Held *held; Around *loops; Goes back; Goes *here; int inside; bool changed,marking; unsigned char *none; } Views;
typedef enum { LASTS, OWN_PLACE, FOR_NOW, COPIED } Root;  /* what a text is cut from */
static const Goes looked={LOOKED_AT,NULL,false},to_c={TO_C,NULL,false},kept={KEPT,NULL,false},owned={KEPT,NULL,true};  /* `owned`: a String is asked for */
static Goes to_place(unsigned char *texts) { return (Goes){PLACED,texts,false}; }
static void text_goes(Views *v,Expr *e,Goes to);
static Root cut_from(Views *v,Expr *e);
static void out_of_sight(Views *v,TypeExpr *t,int deep);

static bool named_text(const TypeExpr *t) { return t && t->kind==TY_NAMED && (eq(t->name,"String") || eq(t->name,"str")); }
static bool lent_text(const TypeExpr *t) { return t && t->kind==TY_REF && !t->is_mut && named_text(t->inner); }
/* An option or a result with a text of its own in it: who takes that out has it. */
static bool own_option(const TypeExpr *t) { return t && t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result")) && t->arg_count && t->args[0] && t->args[0]->kind==TY_NAMED && eq(t->args[0]->name,"String"); }
/* What Rust gives here is a `String` for sure, or an option or a result of one, and not a `&` to it: nothing else has its bytes. */
static bool gives_own(const Expr *e) {
    if (e->full && e->full->handed_out) return !e->full->in_list;
    const TypeExpr *t=found_out(e->known);
    if (t && t->kind==TY_NAMED && t->arg_count && (eq(t->name,"Option") || eq(t->name,"Result"))) t=found_out(t->args[0]);
    return t && t->kind==TY_NAMED && eq(t->name,"String");
}
/* Nothing but views, numbers and options and tuples of them, or one list of those: 1; no text at all: 0; anything else: -1. */
static int of_views(Views *v,TypeExpr *t) {
    if (!t) return 0;
    if (lent_text(t)) return 1;
    if (t->kind==TY_SLICE || t->kind==TY_ARRAY) return t->inner && t->inner->kind!=TY_SLICE && t->inner->kind!=TY_ARRAY && !(t->inner->kind==TY_NAMED && eq(t->inner->name,"Vec"))?of_views(v,t->inner):-1;
    if (t->kind==TY_TUPLE || (t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result") || eq(t->name,"Vec")))) {
        int all=0;
        for (int i=0;i<t->arg_count;i++) { int one=t->args[i]->kind==TY_SLICE || t->args[i]->kind==TY_ARRAY || (t->args[i]->kind==TY_NAMED && eq(t->args[i]->name,"Vec"))?-1:of_views(v,t->args[i]); if (one<0) return -1; all|=one; }
        return all;
    }
    return t->kind==TY_NAMED && number_width(t->name)?0:t->kind==TY_NAMED && (eq(t->name,"bool") || eq(t->name,"char"))?0:-1;
}
static bool is_number(Expr *e) { const char *t=ty(e); return number_width(t) || eq(t,"bool") || eq(t,"char") || eq(t,"()"); }
static void comes(Views *v,Goes to,int what) {
    if (v->marking && to.how==PLACED && what) clack_slice_comes(v->fn,to.texts,what);
    if (to.how!=PLACED || (*to.texts|what)==*to.texts) return;
    *to.texts|=(unsigned char)what; v->changed=true;
}
/* A text that has a name is changed: a view is none any longer. */
static void changes_text(Views *v,unsigned char *texts) { comes(v,to_place(texts),*texts&OF_OTHERS?NOT_KNOWN:ITS_OWN); }
/* Also where nothing came yet: that is taken back as soon as something else does. */
static bool only_views(const unsigned char *texts) { return texts && !(*texts&~OF_OTHERS); }
bool clack_only_views(unsigned char texts) { return texts && only_views(&texts); }
static void mark(Views *v,Expr *e,int as) {
    if (!v->marking) return;
    if (e->text_seen_as && (int)e->text!=as) as=TEXT_COPY;  /* one expression in two places */
    e->text=as; e->text_seen_as=true;
}
static Held *held_as(Views *v,Expr *e) {
    if (!e || (e->kind!=EXPR_IDENT && e->kind!=EXPR_PATH) || e->path_len>1 || e->names_item) return NULL;
    for (Held *h=v->held;h;h=h->up) if (eq(h->name,name(e))) return h;
    return NULL;
}
static void name_text(Views *v,const char *n,unsigned char *texts,TypeExpr *t,Pattern *p,bool param,bool mut) {
    if (!n || eq(n,"_")) return;
    Held *h=arena_alloc(v->l->a,sizeof(*h)); *h=(Held){n,texts,t,p,param,mut,v->inside,v->held}; v->held=h;
}
static bool given_up_on(Views *v,Held *h) { return h->inside!=v->inside || (*h->texts&NOT_KNOWN); }
/* What a text that has a name is: a part of others, a value of its own, or neither for sure. */
static Root named_root(Views *v,Held *h) {
    if (!h || given_up_on(v,h)) return COPIED;
    if (h->param) return lent_text(h->type)?LASTS:named_text(h->type)?OWN_PLACE:of_views(v,h->type)==1 && only_views(h->texts)?LASTS:COPIED;  /* a `&&str` may point to a copy */
    return only_views(h->texts) || *h->texts==A_POINTER?LASTS:*h->texts==ITS_OWN && !lent_text(h->type)?OWN_PLACE:COPIED;  /* a `&str` that is a copy here is not in the program's sight: the borrow checker looks at what it was cut from */
}
static TypeExpr *of_field(Views *v,Expr *e);
static bool is_text(Views *v,Expr *e);
/* Whether Rust calls this a `&str`, or an option of one, for sure. A clone of that is the same part again; one of a `&String` is a text of its own. */
static bool says_str(const Expr *e) {
    while (e && e->kind==EXPR_BLOCK && !e->stmt_count && e->tail_expr) e=e->tail_expr;
    const TypeExpr *t=e?e->known:NULL;  /* `full` says `str` of both */
    while (t && ((t->kind==TY_INFER && t->inner) || (t->kind==TY_NAMED && eq(t->name,"Option") && t->arg_count))) t=t->kind==TY_INFER?t->inner:t->args[0];
    if (t && t->kind==TY_REF) { while (t && (t->kind==TY_REF || (t->kind==TY_INFER && t->inner))) t=t->inner; if (t && t->kind==TY_NAMED) return eq(t->name,"str"); }
    const char *said=e?ty((Expr *)e):""; if (!strncmp(said,"Option<",7)) said+=7;
    return !strncmp(said,"&str",4);
}
/* `s.lines()` and `s.split(..)`: a list of parts. */
static bool gives_list(Expr *e) { return e->kind==EXPR_METHOD_CALL && ((eq(name(e),"lines") && !e->arg_count) || (eq(name(e),"split") && e->arg_count==1)); }
static TypeExpr *list_of_views(Lower *l) {
    TypeExpr *list=new_type(l,TY_NAMED,"Vec",NULL); list->args=arena_alloc(l->a,sizeof(*list->args)); list->arg_count=1;
    list->args[0]=new_type(l,TY_REF,NULL,new_type(l,TY_NAMED,"String",NULL)); return list;
}
/* The whole type of an expression, as far as that is known. */
static TypeExpr *type_of(Views *v,Expr *e) {
    if (!e) return NULL;
    Held *h=held_as(v,e); if (h && h->type && complete(h->type) && of_views(v,h->type)==1) return h->type;  /* the checker calls these a `Vec<String>` */
    if (gives_list(e) && is_text(v,e->callee?e->callee:e->lhs) && !method_of(v->l,said(v->l,e->callee?e->callee:e->lhs),name(e))) return list_of_views(v->l);
    if (e->kind==EXPR_INDEX && e->rhs && e->rhs->kind!=EXPR_RANGE) { TypeExpr *one=element_type(v->l,type_of(v,e->lhs?e->lhs:e->callee)); if (one && of_views(v,one)==1) return one; }
    if (e->full && complete(e->full)) return e->full;
    if (e->known && complete(e->known)) return e->known;
    if (h && h->type && complete(h->type)) return h->type;
    if (e->kind==EXPR_FIELD) return of_field(v,e);
    if (e->kind==EXPR_INDEX) return e->rhs && e->rhs->kind!=EXPR_RANGE?element_type(v->l,type_of(v,e->lhs?e->lhs:e->callee)):NULL;
    if (dereference(e)) { TypeExpr *t=type_of(v,operand(e)); return t && t->kind==TY_REF?t->inner:t; }
    if (e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref) { TypeExpr *t=type_of(v,operand(e)); if (lent_text(t)) return new_type(v->l,TY_REF,NULL,t); }  /* `&v` of a `v = s.trim()` */
    if (e->kind==EXPR_METHOD_CALL && !e->arg_count && (clack_trims(name(e)) || eq(name(e),"as_str")) && is_text(v,e->callee?e->callee:e->lhs)) return new_type(v->l,TY_REF,NULL,new_type(v->l,TY_NAMED,"String",NULL));
    return e->full;
}
/* The same, but a `&str` where Rust says so, though it is a text of its own here: `chars.as_str()`. */
static TypeExpr *said_type(Views *v,Expr *e) {
    TypeExpr *t=type_of(v,e),*said=e?(TypeExpr *)found_out(e->known):NULL;
    if (!named_text(t) || !said || said->kind!=TY_REF || said->is_mut) return t;
    TypeExpr *in=(TypeExpr *)found_out(said->inner); return named_text(in)?new_type(v->l,TY_REF,NULL,in):t;
}
static bool is_text(Views *v,Expr *e) {
    if (!e) return false;
    if (e->kind==EXPR_UNARY && (e->op==TOK_AMP || e->op==TOK_STAR)) return is_text(v,operand(e));
    const char *t=ty(e); while (*t=='&') t++;
    if (eq(t,"String") || eq(t,"str")) return true;
    if (e->kind==EXPR_METHOD_CALL && e->of_range) return is_text(v,e->callee?e->callee:e->lhs);
    return untold(t) && named_text(behind_refs(type_of(v,e)));
}
static TypeExpr *of_field(Views *v,Expr *e) { return field_type(v->l,type_of(v,e->lhs?e->lhs:e->callee),name(e)); }
/* The value a field, an element or a variable is in; its text is there as long as that is. */
static Root place_of(Views *v,Expr *e) {
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || dereference(e))) e=dereference(e)?operand(e):e->lhs?e->lhs:e->callee;
    if (!e || (e->kind!=EXPR_IDENT && e->kind!=EXPR_PATH)) return FOR_NOW;
    Held *h=held_as(v,e);
    return h && h->inside==v->inside?OWN_PLACE:COPIED;
}
static unsigned char *field_texts(Views *v,Expr *e);
/* What has come into the list, the option or the like that this place holds. */
static unsigned char *texts_in(Views *v,Expr *e) {
    while (e && (dereference(e) || (e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref) || e->lent_cut)) e=e->lent_cut?e->callee?e->callee:e->lhs:operand(e);
    Held *h=held_as(v,e); if (h) return h->inside==v->inside?h->texts:NULL;
    if (e && e->kind==EXPR_INDEX && e->rhs && e->rhs->kind!=EXPR_RANGE) { Expr *list=e->lhs?e->lhs:e->callee; TypeExpr *one=element_type(v->l,type_of(v,list)); return one && of_views(v,one)==1?texts_in(v,list):NULL; }
    return e && e->kind==EXPR_FIELD?field_texts(v,e):NULL;
}
/* .. and into this field. A tuple has none of its own: what is in it is known of the whole. */
static unsigned char *field_texts(Views *v,Expr *e) {
    Expr *base=e->lhs?e->lhs:e->callee; TypeExpr *all=behind_refs(type_of(v,base));
    if (all && all->kind==TY_TUPLE) return of_views(v,all)==1?texts_in(v,base):NULL;
    TypeExpr *t=of_field(v,e); return !t?NULL:hole(t,LIBRARY)?v->none:&t->texts;  /* a type nobody knows is made anew each time it is asked for */
}
static bool in_views(Views *v,Expr *list) { const unsigned char *texts=texts_in(v,list); return texts && *texts && only_views(texts); }
static bool cuts(Views *v,Expr *e) {
    Expr *on=e->callee?e->callee:e->lhs; const char *n=name(e);
    if (e->kind!=EXPR_METHOD_CALL || !on || !is_text(v,on) || method_of(v->l,said(v->l,on),n)) return false;
    return eq(n,"slice") || (clack_trims(n) && !e->arg_count);
}
static bool new_text(Expr *e);
static bool binds_name(const Pattern *p,const char *n) {
    if (!p) return false;
    if ((p->kind==PAT_IDENT || p->kind==PAT_AT) && eq(p->name,n)) return true;
    for (int i=0;i<p->sub_count;i++) if (binds_name(p->subpats[i],n)) return true;
    return false;
}
/* Whether an `if` or a `match` gives a `&str`: one of its ends says so, and the others are the same. The checker may have left its type open. */
static bool lent_out(Views *v,Expr *e) {
    while (e && e->kind==EXPR_BLOCK && !e->stmt_count && !e->here) e=e->tail_expr;
    if (!e) return false;
    if (e->kind==EXPR_IF) return e->else_branch && (lent_out(v,e->then_branch) || lent_out(v,e->else_branch));
    if (e->kind==EXPR_MATCH) {
        for (int i=0;i<e->arm_count;i++) {
            Expr *of=e->arms[i].body; while (of && of->kind!=EXPR_IDENT && of->kind!=EXPR_PATH) of=of->kind==EXPR_BLOCK?of->stmt_count?NULL:of->tail_expr:of->kind==EXPR_UNARY?operand(of):of->callee?of->callee:of->lhs;
            if (of && !binds_name(e->arms[i].pat,name(of)) && lent_out(v,e->arms[i].body)) return true;
        }
        return false;
    }
    if (e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref) { Expr *of=operand(e); return is_text(v,of) || cuts(v,of); }
    return (cuts(v,e) && !new_text(e)) || lent_text(type_of(v,e));
}
/* `s.slice(a, b)` by that name is not from Rust: it has always been a text of its own, while s goes on to be changed. */
static bool new_text(Expr *e) { return e->kind==EXPR_METHOD_CALL && !e->of_range && eq(name(e),"slice"); }
/* `s.slice(a, b).trim()` or `s.trim().slice(a, b)`, kept: a text of its own too. */
static bool cut_of_new(Expr *e) {
    if (e->text==TEXT_VIEW) return false;
    for (;e && e->kind==EXPR_METHOD_CALL && (new_text(e) || (clack_trims(name(e)) && !e->arg_count));e=e->callee?e->callee:e->lhs) if (new_text(e)) return true;
    return false;
}
static Item *called_fn(Views *v,Expr *e) {
    Expr *on=e->callee?e->callee:e->lhs; const char *of;
    if (e->kind==EXPR_METHOD_CALL) return method_of(v->l,said(v->l,on),name(e));
    if (e->kind!=EXPR_CALL) return NULL;
    Item *f=user_fn(v->l,on,name(on));
    return f?f:type_fn(v->l,on,name(on),&of);
}
static bool gives_views(const Item *f) { return f && f->body && only_views(&f->texts); }
static Root lesser(Root a,Root b) { return a>b?a:b; }
/* What the texts and references given to a function are. */
static Root given_from(Views *v,Expr *e,Item *f) {
    Root all=LASTS; int self=e->kind==EXPR_METHOD_CALL?1:0;
    for (int i=0;i<e->arg_count+self;i++) {
        Expr *a=self && !i?e->callee?e->callee:e->lhs:e->args[i-self];
        TypeExpr *t=i<f->param_count && !f->params[i].is_self?f->params[i].type:NULL;
        if (t && t->kind!=TY_REF && of_views(v,t)==0) continue;
        while (a->kind==EXPR_UNARY && a->op==TOK_AMP) a=operand(a);
        if (is_text(v,a)) { all=lesser(all,cut_from(v,a)); continue; }
        if (is_number(a)) continue;
        Held *h=held_as(v,a);
        all=lesser(all,t && t->kind!=TY_REF && h && only_views(h->texts)?LASTS:place_of(v,a));
    }
    return all;
}
static Root cut_from(Views *v,Expr *e) {
    if (!e) return COPIED;
    switch (e->kind) {
    case EXPR_STR: return LASTS;
    case EXPR_IDENT: case EXPR_PATH: {
        Held *h=held_as(v,e);
        if (h) return named_root(v,h);
        for (int i=0;i<v->l->s->const_count;i++) { Item *c=v->l->s->all_consts[i]; if (eq(c->name,name(e)) && c->kind==ITEM_CONST && lent_text(c->value_type)) return LASTS; }
        return COPIED;
    }
    case EXPR_UNARY: return (e->op==TOK_AMP && !e->is_mut_ref) || e->op==TOK_STAR?cut_from(v,operand(e)):COPIED;
    case EXPR_BLOCK: return !e->stmt_count && !e->here?cut_from(v,e->tail_expr):COPIED;
    case EXPR_FIELD: {
        TypeExpr *t=of_field(v,e);
        if (lent_text(t)) return only_views(field_texts(v,e))?LASTS:COPIED;
        return named_text(t)?place_of(v,e):COPIED;
    }
    case EXPR_INDEX: {
        Expr *of=e->lhs?e->lhs:e->callee;
        TypeExpr *t=element_type(v->l,type_of(v,of));
        if (lent_text(t)) return in_views(v,of)?LASTS:COPIED;
        return named_text(t) && (of->kind==EXPR_FIELD || of->kind==EXPR_IDENT) && e->rhs && e->rhs->kind!=EXPR_RANGE?place_of(v,e):COPIED;
    }
    case EXPR_METHOD_CALL: {
        Expr *on=e->callee?e->callee:e->lhs;
        if (cuts(v,e)) return new_text(e)?FOR_NOW:cut_from(v,on);
        Item *f=called_fn(v,e);
        if (!f && is_text(v,on) && !e->arg_count && eq(name(e),"as_str")) return cut_from(v,on);
        return !f?is_text(v,on)?FOR_NOW:COPIED:gives_views(f)?given_from(v,e,f):named_text(f->ret_type)?FOR_NOW:COPIED;
    }
    case EXPR_CALL: { Item *f=called_fn(v,e); return !f?FOR_NOW:gives_views(f)?given_from(v,e,f):FOR_NOW; }
    case EXPR_MACRO_CALL: return FOR_NOW;
    default: return COPIED;
    }
}
/* A text, or an option of some, that is a part of others and goes on. `cut`: it is made here, and can as well be made as a copy. */
/* `&s` of a text of its own, or a parameter: code generation has always known that those belong to somebody else. */
static bool as_before(Views *v,Expr *e,Goes to,Root from) {
    while (e->kind==EXPR_UNARY && (e->op==TOK_AMP || e->op==TOK_STAR)) e=operand(e);
    if ((e->kind==EXPR_METHOD_CALL || e->kind==EXPR_CALL) && to.stays) return false;  /* who takes it frees it */
    Held *h=held_as(v,e); return from==OWN_PLACE || (h && h->param && lent_text(h->type));
}
static void part_goes(Views *v,Expr *e,Goes to,Root from,bool cut) {
    bool views=from==LASTS || from==OWN_PLACE;
    if (to.how==PLACED) {
        comes(v,to,views?A_VIEW:NOT_KNOWN);
        if (views && to.stays && !v->fn->stores_texts) v->fn->stores_texts=v->changed=true;
        if (views && only_views(to.texts)) mark(v,e,TEXT_VIEW); else if (!cut) mark(v,e,TEXT_COPY);
    } else if (to.how==LOOKED_AT) { if (cut && from!=COPIED) mark(v,e,TEXT_VIEW); else if (!cut && from==COPIED) mark(v,e,TEXT_COPY); }
    else if (!cut && (to.how==TO_C || !as_before(v,e,to,from))) mark(v,e,to.how==TO_C?TEXT_ZERO:TEXT_COPY);
}
static void binds_texts(Views *v,Pattern *p,TypeExpr *t,unsigned char *from,bool mut) {
    if (!p) return;
    if (p->kind==PAT_IDENT || p->kind==PAT_AT) {
        comes(v,to_place(&p->texts),p->by_ref || p->kind==PAT_AT?NOT_KNOWN:*from);
        if (v->marking) p->text=only_views(from)?only_views(&p->texts)?TEXT_VIEW:TEXT_COPY:0;
        name_text(v,p->name,&p->texts,t,p,false,mut || p->is_mut);
        if (p->kind==PAT_AT) for (int i=0;i<p->sub_count;i++) binds_texts(v,p->subpats[i],t,v->none,mut);
        return;
    }
    for (int i=0;i<p->sub_count;i++) {
        if (p->kind==PAT_OR || p->kind==PAT_REF) { binds_texts(v,p->subpats[i],t,from,mut); continue; }
        TypeExpr *all=behind_refs(t),*part=p->kind==PAT_SLICE?NULL:matched_type(v->l,all?all:t,p,i);
        bool through=p->kind==PAT_TUPLE || (all && all->kind==TY_NAMED && (eq(all->name,"Option") || eq(all->name,"Result")));
        const char *n=p->variant?p->variant:p->name;
        if ((!all || own_text(all)) && p->kind==PAT_ENUM && (eq(n,"Some") || eq(n,"Ok") || eq(n,"Err"))) through=true;
        unsigned char *held=through?from:part && part->kind!=TY_INFER && of_views(v,part)==1?&part->texts:v->none;
        binds_texts(v,p->subpats[i],part,held,mut);
    }
}
static void block_goes(Views *v,Expr *e,Goes to);
static void looks_at(Views *v,Expr *e) { text_goes(v,e,looked); }
/* A value goes into a field, or is given to a function by value. */
static void goes_into(Views *v,Expr *e,TypeExpr *t,unsigned char *texts) { text_goes(v,e,of_views(v,t)==1?(Goes){PLACED,texts,true}:kept); }
static void constructed(Views *v,Expr *e,const char *n,const char *type) {
    const SemaProgram *s=v->l->s; bool found=false;
    for (int i=clack_named(type?&s->types:&s->variants,type?type:n);i>=0;i=type?s->types.next[i]:s->variants.next[i]) {
        Item *of=type?i<s->struct_count?NULL:s->all_enums[i-s->struct_count]:s->variant[i].of; EnumVariant *w=of && !type?&of->variants[s->variant[i].at]:NULL;
        for (int j=0;type && of && !w && j<of->variant_count;j++) if (eq(of->variants[j].name,n)) w=&of->variants[j];
        if (!w || of->generic_count) continue;
        found=true;
        for (int k=0;k<e->arg_count && k<w->tuple_count;k++) goes_into(v,e->args[k],w->tuple_types[k],&w->tuple_types[k]->texts);
        for (int k=0;k<e->field_count;k++) for (int m=0;m<w->struct_field_count;m++)
            if (eq(w->struct_fields[m].name,e->fields[k].name)) goes_into(v,e->fields[k].value,w->struct_fields[m].type,&w->struct_fields[m].type->texts);
    }
    if (!found) NAMED(i,s->types,n) {
        Item *it=struct_at(s,i); if (!it || it->generic_count) continue;
        found=true;
        for (int k=0;k<e->arg_count && k<it->field_count;k++) goes_into(v,e->args[k],it->fields[k].type,&it->fields[k].type->texts);
        for (int k=0;k<e->field_count;k++) for (int m=0;m<it->field_count;m++)
            if (eq(it->fields[m].name,e->fields[k].name)) goes_into(v,e->fields[k].value,it->fields[m].type,&it->fields[m].type->texts);
    }
    if (found) return;
    for (int k=0;k<e->arg_count;k++) text_goes(v,e->args[k],kept);
    for (int k=0;k<e->field_count;k++) text_goes(v,e->fields[k].value,kept);
}
static bool one_of_these(const char *n,const char *const *all) { for (;*all;all++) if (eq(n,*all)) return true; return false; }
/* A call of a function or a method of the program, or of the library where that is written in the language. */
static void call_goes(Views *v,Expr *e,Item *f,Goes to) {
    int self=e->kind==EXPR_METHOD_CALL?1:0; bool pure=!f->body && strstr(f->name,"_pure_");
    int gives=of_views(v,f->ret_type); bool leaves=gives<0 && !named_text(f->ret_type) && to.how!=LOOKED_AT;  /* texts that are given back are copied here instead */
    for (int i=0;i<e->arg_count+self;i++) {
        Expr *a=self && !i?e->callee?e->callee:e->lhs:e->args[i-self]; Param *p=i<f->param_count?&f->params[i]:NULL;
        if (!p) { text_goes(v,a,kept); continue; }
        bool lent=p->is_self?p->self_ref || !named_text(p->type):p->type && p->type->kind==TY_REF;
        if (p->is_self && !p->self_ref && is_text(v,a)) lent=false;
        if (lent && ((p->is_self && p->self_mut) || (p->type && p->type->is_mut))) { Held *h=held_as(v,a); if (h && is_text(v,a)) changes_text(v,h->texts); }
        if (!lent) { if (p->is_self) text_goes(v,a,is_text(v,a)?kept:looked); else goes_into(v,a,p->type,&p->texts); continue; }
        text_goes(v,a,f->body || pure?looked:to_c);
        TypeExpr *all=behind_refs(p->is_self?type_of(v,a):p->type);  /* what is lent here holds texts */
        if (f->body && (!all || (!named_text(all) && of_views(v,all)==1))) comes(v,to_place(&p->texts),all && in_views(v,a)?A_VIEW:NOT_KNOWN);
        /* `P::new(&make())`: what it is given is gone after this statement. */
        Expr *of=a; while (of->kind==EXPR_UNARY && of->op==TOK_AMP) of=operand(of);
        if (!f->body || !is_text(v,of)) continue;
        if (f->stores_texts && !v->fn->stores_texts) v->fn->stores_texts=v->changed=true;
        if ((leaves || f->stores_texts) && cut_from(v,of)>=FOR_NOW) comes(v,to_place(&p->texts),NOT_KNOWN);
    }
    if (gives!=1) { comes(v,to,named_text(f->ret_type) || own_option(f->ret_type)?ITS_OWN:gives==0?0:NOT_KNOWN); return; }
    if (gives_views(f)) part_goes(v,e,to,given_from(v,e,f),false); else comes(v,to,NOT_KNOWN);
}
/* A method of a list of texts. */
static bool list_goes(Views *v,Expr *e,Expr *on,Goes to) {
    static const char *const looks[]={"len","is_empty","contains","join","sort","sort_unstable","reverse","dedup","clear","truncate","swap","reserve",NULL},*const gives[]={"pop","remove","swap_remove",NULL};
    const char *n=name(e); Held *h=held_as(v,on); Expr *last=e->arg_count?e->args[e->arg_count-1]:NULL;
    if (one_of_these(n,looks)) { looks_at(v,on); for (int i=0;i<e->arg_count;i++) looks_at(v,e->args[i]); comes(v,to,is_number(e)?0:ITS_OWN); return true; }
    if ((eq(n,"iter") || eq(n,"into_iter")) && !e->arg_count && to.how==PLACED && !to.stays) { text_goes(v,on,to); return true; }
    if (!h || h->inside!=v->inside) return false;
    if ((eq(n,"push") && e->arg_count==1) || (eq(n,"insert") && e->arg_count==2)) { if (last!=e->args[0]) looks_at(v,e->args[0]); text_goes(v,last,to_place(h->texts)); return true; }
    if (one_of_these(n,gives)) { for (int i=0;i<e->arg_count;i++) looks_at(v,e->args[i]); if (only_views(h->texts)) { if (*h->texts) part_goes(v,e,to,LASTS,false); } else comes(v,to,NOT_KNOWN); return true; }
    return false;
}
/* `v.get(i)`, `v.first()` and `m.get(k)` of a list or a map of whole texts. */
static bool lends_text(Views *v,Expr *e,TypeExpr *of) {
    static const char *const element[]={"get","first","last",NULL};
    if (!of || of->kind==TY_REF || !one_of_these(name(e),element)) return false;
    if (e->arg_count && e->args[0]->kind==EXPR_RANGE) return false;
    TypeExpr *one=of->kind==TY_NAMED && eq(of->name,"Map")?eq(name(e),"get") && of->arg_count>1?of->args[1]:NULL:(of->kind==TY_NAMED && eq(of->name,"Vec")) || of->kind==TY_SLICE || of->kind==TY_ARRAY?element_type(v->l,of):NULL;
    return named_text(one);
}
/* A `String` that a call gives, by value: what is made of it is nobody else's. */
static bool made_here(Expr *e) { return (e->kind==EXPR_CALL || e->kind==EXPR_METHOD_CALL) && e->full && e->full->kind==TY_NAMED && eq(e->full->name,"String") && !says_str(e); }
static void method_goes(Views *v,Expr *e,Goes to) {
    static const char *const reads[]={"len","is_empty","contains","starts_with","ends_with","find","rfind","eq","ne","cmp","to_string","to_uppercase","to_lowercase","replace","parse_i64","parse_f64","parse_f32","as_bytes","bytes","as_ptr",NULL};  /* `as_bytes`: what it gives lies in the text, so it cannot be of a copy */
    static const char *const takes_out[]={"unwrap","expect","unwrap_or","unwrap_or_default","or","cloned","copied",NULL};
    static const char *const asks[]={"is_some","is_none","is_ok","is_err",NULL};
    Expr *on=e->callee?e->callee:e->lhs; const char *n=name(e); Item *f=called_fn(v,e);
    if (f) { call_goes(v,e,f,to); return; }
    const char *t=ty(on); while (*t=='&') t++;
    TypeExpr *whole=behind_refs(type_of(v,on));
    bool wrapped=!strncmp(t,"Option",6) || !strncmp(t,"Result",6) || (whole && whole->kind==TY_NAMED && (eq(whole->name,"Option") || eq(whole->name,"Result")));
    if (is_text(v,on)) {
        if (cuts(v,e)) {
            if (new_text(e) && to.how!=LOOKED_AT) { looks_at(v,on); for (int i=0;i<e->arg_count;i++) looks_at(v,e->args[i]); comes(v,to,ITS_OWN); return; }
            text_goes(v,on,looked);
            for (int i=0;i<e->arg_count;i++) looks_at(v,e->args[i]);
            part_goes(v,e,to,cut_from(v,on),true); return;
        }
        if (gives_list(e)) {  /* the list is new; what is in it are parts */
            Root from=cut_from(v,on); looks_at(v,on); for (int i=0;i<e->arg_count;i++) looks_at(v,e->args[i]);
            if (to.how!=PLACED) return;
            if (from==LASTS || from==OWN_PLACE) part_goes(v,e,to,from,true); else comes(v,to,NOT_KNOWN);
            return;
        }
        if (eq(n,"as_str") && !e->arg_count) {
            Root from=cut_from(v,on); if (from==FOR_NOW) { text_goes(v,on,to); return; }
            looks_at(v,on); part_goes(v,e,to,from,false); return;
        }
        bool read=one_of_these(n,reads);
        if (clack_mutates_receiver(n)) { Held *h=held_as(v,on); if (h) changes_text(v,h->texts); if (on->kind==EXPR_FIELD) { unsigned char *in=field_texts(v,on); if (in) changes_text(v,in); } }
        if (eq(n,"clone") && !e->arg_count && says_str(on) && cut_from(v,on)==LASTS) { mark(v,e,TEXT_SAME); text_goes(v,on,to); return; }  /* a `&str` is copied, not what it refers to */
        text_goes(v,on,read || eq(n,"as_bytes")?looked:to_c);  /* the bytes are lent, and end where they end */
        for (int i=0;i<e->arg_count;i++) text_goes(v,e->args[i],read || eq(n,"push_str")?looked:to_c);
        comes(v,to,eq(n,"to_string") || (eq(n,"clone") && (cut_from(v,on)==OWN_PLACE || made_here(on))) || eq(n,"to_uppercase") || eq(n,"to_lowercase") || eq(n,"replace") || gives_own(e)?ITS_OWN:is_number(e)?0:NOT_KNOWN);
        return;
    }
    if (wrapped && (eq(n,"cloned") || eq(n,"copied")) && !says_str(on)) { looks_at(v,on); comes(v,to,ITS_OWN); return; }  /* of an `Option<&String>` */
    bool out=own_text(whole) || own_option(whole);
    if ((wrapped || out) && one_of_these(n,takes_out)) {
        text_goes(v,on,to);
        for (int i=0;i<e->arg_count;i++) text_goes(v,e->args[i],eq(n,"expect")?looked:to);
        if (eq(n,"unwrap_or_default") && !(to.how==PLACED && (*to.texts&ITS_OWN))) comes(v,to,A_LITERAL);  /* or an empty `String` */
        return;
    }
    if (wrapped && one_of_these(n,asks)) { looks_at(v,on); return; }
    if (whole && whole->kind==TY_NAMED && eq(whole->name,"Vec") && of_views(v,whole)==1 && list_goes(v,e,on,to)) return;
    /* `let mut v = Vec::new(); v.push(text)`: what it holds is seen only here */
    if ((!whole || !complete(whole) || (eq(whole->name,"Vec") && !whole->arg_count)) && eq(t,"Vec") && eq(n,"push") && e->arg_count==1 && is_text(v,e->args[0]) && list_goes(v,e,on,to)) return;
    static const char *const taken[]={"pop","remove","swap_remove",NULL};
    if (whole && whole->kind==TY_NAMED && eq(whole->name,"Vec") && one_of_these(n,taken) && whole->arg_count==1 && whole->args[0]->kind==TY_NAMED && eq(whole->args[0]->name,"String")) {
        Held *h=held_as(v,on);  /* a list that is known to hold parts was seen above: what is in this one is its own */
        if (h && h->inside==v->inside && !only_views(h->texts)) { looks_at(v,on); for (int i=0;i<e->arg_count;i++) looks_at(v,e->args[i]); comes(v,to,ITS_OWN); return; }
    }
    if (lends_text(v,e,whole) && to.how==PLACED) {  /* a text that lies in the list */
        looks_at(v,on); for (int i=0;i<e->arg_count;i++) looks_at(v,e->args[i]);
        Expr *of=on; while (of->kind==EXPR_UNARY && of->op==TOK_AMP) of=operand(of);
        part_goes(v,e,to,place_of(v,of),false); return;
    }
    text_goes(v,on,on->kind==EXPR_IDENT || on->kind==EXPR_FIELD?looked:kept);
    { unsigned char *in=texts_in(v,on); if (in && ((*in&A_VIEW) || clack_mutates_receiver(n))) comes(v,to_place(in),NOT_KNOWN); }  /* what this does with the texts in it is not known */
    static const char *const known[]={"Vec","Map","Option","Result",NULL},*const finds[]={"get","get_mut","contains_key","contains","remove",NULL};
    bool followed=whole?whole->kind!=TY_NAMED || one_of_these(whole->name,known):!untold(t);
    for (int i=0;i<e->arg_count;i++) { text_goes(v,e->args[i],eq(t,"Map") && one_of_these(n,finds)?looked:kept); if (!followed) out_of_sight(v,e->args[i]->full,0); }
    comes(v,to,is_number(e)?0:gives_own(e)?ITS_OWN:NOT_KNOWN);
}
static void place_goes(Views *v,Expr *e,Goes to) {
    Held *h=held_as(v,e);
    if (h && h->inside!=v->inside) { out_of_sight(v,type_of(v,e),0); if (!h->param || !lent_text(h->type)) comes(v,to_place(h->texts),NOT_KNOWN); comes(v,to,NOT_KNOWN); return; }
    if (e->kind==EXPR_IDENT || e->kind==EXPR_PATH) {
        if (!h) NAMED(i,v->l->s->fns,name(e)) {  /* a function that is given to somebody: who calls it knows nothing of this */
            Item *f=v->l->s->all_fns[i]; comes(v,to_place(&f->texts),NOT_KNOWN);
            for (int k=0;k<f->param_count;k++) comes(v,to_place(&f->params[k].texts),NOT_KNOWN);
        }
        if (is_text(v,e)) {
            Root from=cut_from(v,e);
            if (from==LASTS && h && *h->texts==A_LITERAL && to.how!=PLACED) return;  /* it is there for good */
            if (from==LASTS) part_goes(v,e,to,from,false); else comes(v,to,from==OWN_PLACE?ITS_OWN:NOT_KNOWN);
        } else if (h && only_views(h->texts) && *h->texts) { if (*h->texts&A_VIEW) part_goes(v,e,to,LASTS,false); else comes(v,to,A_LITERAL); }
        else if (h && !*h->texts && (!h->param || of_views(v,behind_refs(h->type))==1)) {  /* nothing came there yet. Of a list of whole texts nobody keeps count: they go with it */
            TypeExpr *whole=behind_refs(type_of(v,e)); if (whole && complete(whole) && of_views(v,whole)<0) comes(v,to,NOT_KNOWN);
            return;
        }
        else comes(v,to,is_number(e)?0:!h && eq(name(e),"None")?0:h && *h->texts==ITS_OWN && (own_option(h->type) || own_text(h->type))?ITS_OWN:NOT_KNOWN);
        return;
    }
    TypeExpr *t=e->kind==EXPR_FIELD?of_field(v,e):NULL;
    TypeExpr *one=e->kind==EXPR_INDEX && e->rhs && e->rhs->kind!=EXPR_RANGE?element_type(v->l,type_of(v,e->lhs?e->lhs:e->callee)):NULL;
    if (one && of_views(v,one)==1) { if (in_views(v,e->lhs?e->lhs:e->callee)) part_goes(v,e,to,LASTS,false); else comes(v,to,NOT_KNOWN); }
    else if (t && of_views(v,t)==1) { if (only_views(field_texts(v,e))) part_goes(v,e,to,LASTS,false); else comes(v,to,NOT_KNOWN); }
    else comes(v,to,is_number(e)?0:named_text(t)?ITS_OWN:NOT_KNOWN);
    Expr *base=e->lhs?e->lhs:e->callee; if (dereference(e)) base=operand(e);
    if (base) looks_at(v,base);
    if (e->kind==EXPR_INDEX) looks_at(v,e->rhs);
}
/* A value of this type goes where nobody follows what it refers to, as a task or a channel: what is in it has to be copies. */
static void out_of_sight(Views *v,TypeExpr *t,int deep) {
    if (!t || deep>8) return;
    if (t->inner) out_of_sight(v,t->inner,deep+1);
    for (int i=0;i<t->arg_count;i++) out_of_sight(v,t->args[i],deep+1);
    if (t->kind==TY_NAMED && t->name) NAMED(i,v->l->s->types,t->name) {
        Item *it=type_at(v->l->s,i); if (it->generic_count) continue;
        for (int j=0;j<it->field_count;j++) if (of_views(v,it->fields[j].type)==1) comes(v,to_place(&it->fields[j].type->texts),NOT_KNOWN); else out_of_sight(v,it->fields[j].type,deep+1);
        for (int k=0;k<it->variant_count;k++) {
            EnumVariant *w=&it->variants[k];
            for (int j=0;j<w->tuple_count;j++) if (of_views(v,w->tuple_types[j])==1) comes(v,to_place(&w->tuple_types[j]->texts),NOT_KNOWN); else out_of_sight(v,w->tuple_types[j],deep+1);
            for (int j=0;j<w->struct_field_count;j++) if (of_views(v,w->struct_fields[j].type)==1) comes(v,to_place(&w->struct_fields[j].type->texts),NOT_KNOWN); else out_of_sight(v,w->struct_fields[j].type,deep+1);
        }
    }
}
static void changed_there(Views *v,Expr *e) {  /* `&mut x`, or a `+=`: something else may be in there from here on */
    while (e && (dereference(e) || e->kind==EXPR_INDEX)) e=dereference(e)?operand(e):e->lhs?e->lhs:e->callee;
    Held *h=held_as(v,e); if (h) changes_text(v,h->texts);
    unsigned char *in=e && e->kind==EXPR_FIELD?field_texts(v,e):NULL; if (in) changes_text(v,in);
}
static void loop_goes(Views *v,Expr *e,Goes to) {
    Held *held=v->held; Around here={e->label,e->labelled_block,to,v->loops};
    looks_at(v,e->cond);
    if (e->kind==EXPR_FOR) {
        Expr *of=e->for_iter; bool over=of && of->kind!=EXPR_RANGE;
        if (over) text_goes(v,of,to_place(&e->texts)); else text_goes(v,of,kept);
        TypeExpr *all=over?type_of(v,of):NULL,*one=all?element_type(v->l,all):NULL;
        name_text(v,e->for_var,over && (!one || named_text(behind_refs(one)) || of_views(v,one)==1)?&e->texts:v->none,one,NULL,false,false);
    }
    v->loops=&here; block_goes(v,e->then_branch?e->then_branch:e->tail_expr,looked);
    v->loops=here.up; v->held=held;
}
/* Whether this is a `String` of its own, so that a name for it is one, as if `: String` was written there. Where one end of an `if` or a `match`
 * is, the others are, too. */
static bool owns(Views *v,Expr *e) {
    static const char *const makes[]={"to_string","to_uppercase","to_lowercase","replace",NULL};
    while (e && e->kind==EXPR_BLOCK && !e->here && !e->labelled_block && e->tail_expr) e=e->tail_expr;
    if (!e) return false;
    if (e->kind==EXPR_IF) return e->else_branch && (owns(v,e->then_branch) || owns(v,e->else_branch));
    if (e->kind==EXPR_MATCH) { for (int i=0;i<e->arm_count;i++) if (owns(v,e->arms[i].body)) return true; return false; }
    if (gives_own(e) || (e->kind==EXPR_MACRO_CALL && eq(name(e),"format"))) return true;
    Expr *f=e->callee?e->callee:e->lhs; Item *fn=called_fn(v,e);
    if (fn) return named_text(fn->ret_type) && eq(fn->ret_type->name,"String");
    return (e->kind==EXPR_METHOD_CALL && is_text(v,f) && one_of_these(name(e),makes)) || (e->kind==EXPR_CALL && f && f->path_len>1 && eq(f->path_segs[f->path_len-2],"String") && (eq(name(f),"from") || eq(name(f),"new")));
}
static void statement(Views *v,Stmt *st) {
    if (!st) return;
    if (st->kind==STMT_LET) {
        Pattern *p=st->let_pat; TypeExpr *t=st->let_type && complete(st->let_type)?st->let_type:NULL;
        if (!p) { looks_at(v,st->let_init); return; }
        if (!t && p->kind==PAT_IDENT && owns(v,st->let_init)) t=new_type(v->l,TY_NAMED,"String",NULL);
        bool views=t?of_views(v,t)==1:!named_text(st->let_type);
        if (p->kind==PAT_IDENT) {
            Goes to=to_place(&p->texts);
            if (!views) comes(v,to,named_text(t)?ITS_OWN:NOT_KNOWN);
            text_goes(v,st->let_init,views?to:kept);
            if (v->marking) p->text=only_views(&p->texts)?TEXT_VIEW:0;
            TypeExpr *is=t?t:said_type(v,st->let_init); Expr *of=st->let_init;
            if ((!is || !complete(is)) && of && (of->kind==EXPR_IF || of->kind==EXPR_MATCH) && lent_out(v,of)) is=new_type(v->l,TY_REF,NULL,new_type(v->l,TY_NAMED,"String",NULL));
            name_text(v,p->name,&p->texts,is,p,false,st->let_mut || p->is_mut);
        } else {
            unsigned char *from=views && st->let_init?&st->let_init->texts:v->none;
            text_goes(v,st->let_init,views?to_place(from):kept);
            binds_texts(v,p,t?t:type_of(v,st->let_init),from,st->let_mut);
        }
    } else if (st->expr) looks_at(v,st->expr);
}
static void block_goes(Views *v,Expr *e,Goes to) {
    if (!e) return;
    if (e->kind!=EXPR_BLOCK && e->kind!=EXPR_UNSAFE && !e->stmt_count) { text_goes(v,e,to); return; }
    Held *held=v->held; Goes *here=v->here,mine=to; if (e->here) v->here=&mine;
    for (int i=0;i<e->stmt_count;i++) {
        Stmt *st=e->stmts[i];
        if (st && st->kind==STMT_EXPR && !st->has_semi && !e->tail_expr && i==e->stmt_count-1) text_goes(v,st->expr,to); else statement(v,st);
    }
    if (e->tail_expr) text_goes(v,e->tail_expr,to); else if (e->kind==EXPR_UNSAFE) text_goes(v,e->then_branch?e->then_branch:operand(e),to);
    v->here=here; if (!e->loose) v->held=held;
}
static void goes(Views *v,Expr *e,Goes to);
static void text_goes(Views *v,Expr *e,Goes to) {
    if (!e) return;
    if (to.how==KEPT && e->owned_copy) to=owned;
    goes(v,e,to);
    /* What goes to a place of views is one, however it was made: code generation must not make a text of its own there. */
    if (v->marking && !e->text_seen_as && to.how==PLACED && *to.texts && only_views(to.texts) && !is_number(e) && e->kind!=EXPR_RETURN && e->kind!=EXPR_BREAK) mark(v,e,TEXT_VIEW);
}
static void goes(Views *v,Expr *e,Goes to) {
    switch (e->kind) {
    case EXPR_INT: case EXPR_FLOAT: case EXPR_BOOL: case EXPR_CHAR: case EXPR_CONTINUE: return;
    case EXPR_STR: comes(v,to,A_LITERAL); return;
    case EXPR_IDENT: case EXPR_PATH: case EXPR_FIELD: case EXPR_INDEX: place_goes(v,e,to); return;
    case EXPR_BLOCK: case EXPR_UNSAFE: if (e->labelled_block) loop_goes(v,e,to); else block_goes(v,e,to); return;
    case EXPR_IF: looks_at(v,e->cond); block_goes(v,e->then_branch,to); block_goes(v,e->else_branch,to); return;
    case EXPR_MATCH: {
        Expr *of=e->cond?e->cond:e->lhs; Held *held=v->held;
        text_goes(v,of,to_place(&e->texts));
        for (int i=0;i<e->arm_count;i++) {
            binds_texts(v,e->arms[i].pat,type_of(v,of),&e->texts,false);
            looks_at(v,e->arms[i].guard); text_goes(v,e->arms[i].body,to); v->held=held;
        }
        return;
    }
    case EXPR_WHILE: case EXPR_LOOP: case EXPR_FOR: loop_goes(v,e,to); return;
    case EXPR_BREAK: {
        Around *at=v->loops; while (at && (e->label?!eq(at->label,e->label):at->block)) at=at->up;
        text_goes(v,operand(e),at?at->to:kept); return;
    }
    case EXPR_RETURN: text_goes(v,operand(e)?operand(e):e->tail_expr,v->here?*v->here:v->back); return;
    case EXPR_TRY: {
        Expr *of=e->callee?e->callee:operand(e); TypeExpr *t=behind_refs(type_of(v,of)); const char *n=ty(of); while (*n=='&') n++;
        if (!(t && t->kind==TY_NAMED && eq(t->name,"Option")) && strncmp(n,"Option",6)) comes(v,v->here?*v->here:v->back,NOT_KNOWN);  /* the error goes back, too */
        text_goes(v,of,to); return;
    }
    case EXPR_UNARY: {
        Expr *of=operand(e);
        if (e->op==TOK_AMP && e->is_mut_ref) { changed_there(v,of); looks_at(v,of); comes(v,to,NOT_KNOWN); return; }
        if (e->op==TOK_STAR) { if (is_text(v,e) || is_text(v,of)) { Root from=cut_from(v,of); looks_at(v,of); if (from==LASTS) part_goes(v,e,to,from,false); else comes(v,to,NOT_KNOWN); } else { looks_at(v,of); comes(v,to,is_number(e)?0:NOT_KNOWN); } return; }
        if (e->op!=TOK_AMP) { looks_at(v,of); return; }
        while (of->kind==EXPR_BLOCK && !of->stmt_count && !of->here && of->tail_expr) of=of->tail_expr;
        if (of->lent_cut) { looks_at(v,of->callee?of->callee:of->lhs); for (int i=0;i<of->arg_count;i++) looks_at(v,of->args[i]); comes(v,to,NOT_KNOWN); return; }
        if (!is_text(v,of)) { text_goes(v,of,looked); comes(v,to,NOT_KNOWN); return; }
        if (of->kind!=EXPR_IDENT && of->kind!=EXPR_FIELD && of->kind!=EXPR_INDEX && !dereference(of)) { text_goes(v,of,to); return; }
        Root from=cut_from(v,of); looks_at(v,of);
        if (from==FOR_NOW || from==COPIED) comes(v,to,NOT_KNOWN);
        else if (!(of->kind==EXPR_INDEX && to.how==TO_C && from==OWN_PLACE)) part_goes(v,e,to,from,false);  /* a whole text in a list has its zero: who gets it may be after the place */
        return;
    }
    case EXPR_BINARY: {
        bool joins=e->op==TOK_PLUS && is_text(v,e);
        text_goes(v,e->lhs,joins?kept:looked); looks_at(v,e->rhs); comes(v,to,joins?ITS_OWN:0); return;
    }
    case EXPR_ASSIGN: {
        Held *h=held_as(v,e->lhs);
        if (e->op!=TOK_EQ) { changed_there(v,e->lhs); looks_at(v,e->rhs); }
        else if (h && h->inside==v->inside) text_goes(v,e->rhs,h->type && named_text(h->type) && (*h->texts&ITS_OWN)?kept:to_place(h->texts));
        else if (e->lhs->kind==EXPR_FIELD) { TypeExpr *t=of_field(v,e->lhs); unsigned char *in=field_texts(v,e->lhs); if (t && in) goes_into(v,e->rhs,t,in); else text_goes(v,e->rhs,kept); }
        else { changed_there(v,e->lhs); text_goes(v,e->rhs,kept); }
        if (e->lhs->kind!=EXPR_IDENT) looks_at(v,e->lhs->lhs?e->lhs->lhs:e->lhs->kind==EXPR_UNARY?operand(e->lhs):e->lhs->callee);
        if (e->lhs->kind==EXPR_INDEX) looks_at(v,e->lhs->rhs);
        return;
    }
    case EXPR_CAST: looks_at(v,operand(e)); comes(v,to,is_number(e)?0:NOT_KNOWN); return;
    case EXPR_TUPLE: for (int i=0;i<e->arg_count;i++) text_goes(v,e->args[i],to); return;
    case EXPR_STRUCT_LIT: {
        const char *n=name(e); constructed(v,e,n,e->path_len>1 && !eq(e->path_segs[e->path_len-2],"Self")?e->path_segs[e->path_len-2]:NULL);
        if (operand(e)) text_goes(v,operand(e),looked);
        if (e->tail_expr) text_goes(v,e->tail_expr,looked);
        comes(v,to,NOT_KNOWN); return;
    }
    case EXPR_CALL: {
        Expr *f=e->callee?e->callee:e->lhs; const char *n=name(f); Item *fn=called_fn(v,e);
        if (fn) { call_goes(v,e,fn,to); return; }
        if (eq(n,"%default")) { comes(v,to,to.how==PLACED && *to.texts==ITS_OWN?ITS_OWN:NOT_KNOWN); return; }  /* `unwrap_or_default` of a text of its own: an empty one */
        if ((eq(n,"new") || eq(n,"with_capacity")) && f->path_len>1 && eq(f->path_segs[f->path_len-2],"Vec")) { for (int i=0;i<e->arg_count;i++) looks_at(v,e->args[i]); return; }  /* nothing is in it yet */
        if (f && f->path_len<2 && !held_as(v,f) && (eq(n,"Some") || eq(n,"Ok") || eq(n,"Err")) && !own_variant(v->l,f,n)) { for (int i=0;i<e->arg_count;i++) text_goes(v,e->args[i],to); return; }
        if (constructor(v->l,e,n)) { constructed(v,e,n,f->path_len>1 && !eq(f->path_segs[f->path_len-2],"Self")?f->path_segs[f->path_len-2]:NULL); comes(v,to,NOT_KNOWN); return; }
        bool makes=f && f->path_len>1 && eq(f->path_segs[f->path_len-2],"String");
        Item *c=NULL; if (f && f->path_len<2) NAMED(i,v->l->s->externs,n) c=v->l->s->all_extern_fns[i];
        bool pure=c && strstr(c->name,"_pure_");
        for (int i=0;i<e->arg_count;i++) { text_goes(v,e->args[i],makes || pure?looked:to_c); out_of_sight(v,e->args[i]->full,0); }
        out_of_sight(v,e->full,0);
        bool reads=own_text(e->full) || (f && f->path_len>1 && e->full && e->full->kind==TY_NAMED && eq(e->full->name,"String"));  /* a new text, or why there is none */
        comes(v,to,is_number(e)?0:makes || reads || gives_own(e) || (c && named_text(c->ret_type))?ITS_OWN:NOT_KNOWN); return;
    }
    case EXPR_METHOD_CALL: method_goes(v,e,to); return;
    case EXPR_MACRO_CALL: {
        bool list=eq(name(e),"vec");
        TypeExpr *all=list?type_of(v,e):NULL; bool texts=list && to.how==PLACED && e->op!=TOK_SEMI && e->arg_count;
        for (int i=0;i<e->arg_count && texts;i++) texts=is_text(v,e->args[i]);
        if (list && to.how==PLACED && e->op!=TOK_SEMI && (all && complete(all)?of_views(v,all)==1:texts)) { for (int i=0;i<e->arg_count;i++) text_goes(v,e->args[i],to); return; }
        for (int i=0;i<e->arg_count;i++) text_goes(v,e->args[i],list?kept:looked);
        comes(v,to,is_number(e)?0:eq(name(e),"format")?ITS_OWN:NOT_KNOWN); return;
    }
    case EXPR_ARRAY_LIT: case EXPR_ARRAY_REPEAT:
        for (int i=0;i<e->arg_count;i++) text_goes(v,e->args[i],kept);
        if (e->lhs) text_goes(v,e->lhs,kept);
        if (e->rhs) text_goes(v,e->rhs,kept);
        comes(v,to,NOT_KNOWN); return;
    case EXPR_CLOSURE: {
        Expr *body=e->task?e->task->body:e->rhs; Goes back=v->back,*here=v->here; Around *loops=v->loops; Held *held=v->held;
        v->back=kept; v->here=NULL; v->loops=NULL; v->inside++;
        for (int i=0;i<e->closure_param_count;i++) name_text(v,e->closure_params[i].name,v->none,NULL,NULL,false,false);
        text_goes(v,body,kept); if (e->task) out_of_sight(v,e->task->ret_type,0);
        v->inside--; v->back=back; v->here=here; v->loops=loops; v->held=held; comes(v,to,NOT_KNOWN); return;
    }
    default:
        text_goes(v,e->lhs,kept); text_goes(v,e->rhs,kept); text_goes(v,e->callee,kept); text_goes(v,e->cond,kept); text_goes(v,e->tail_expr,kept);
        for (int i=0;i<e->arg_count;i++) text_goes(v,e->args[i],kept);
        comes(v,to,NOT_KNOWN);
    }
}
/* ---- the same for the borrow checker ---- */
static void has_parts(Lower *l,int id,bool text,bool *more) {  /* `text`: it surely is one */
    if (id<0 || l->f->locals[id].parts) return;
    MirLocal *v=&l->f->locals[id]; const char *t=v->type_name; TypeExpr *all=behind_refs(v->full);
    v->parts=true; *more=true;
    while (t && *t=='&') t++;
    if (!text && (all?!named_text(all):!(eq(t,"String") || eq(t,"str")))) return;
    v->type_name="&str"; v->full=new_type(l,TY_REF,NULL,new_type(l,TY_NAMED,"String",NULL)); v->is_copy=true; v->seen=false; v->refs=1;
}
/* Every reference in this type is a `&str`. A `&String` may be a pointer, which a copy of the value leaves as it is. */
static bool only_str(const TypeExpr *t) {
    if (!t) return false;
    if (t->kind==TY_REF) return !t->is_mut && t->inner && t->inner->kind==TY_NAMED && eq(t->inner->name,"str");
    if (t->kind!=TY_TUPLE && !(t->kind==TY_NAMED && (eq(t->name,"Option") || eq(t->name,"Result") || eq(t->name,"Vec") || !t->arg_count))) return false;
    for (int i=0;i<t->arg_count;i++) if (!only_str(t->args[i])) return false;
    return t->kind==TY_TUPLE || t->arg_count || number_width(t->name) || eq(t->name,"bool") || eq(t->name,"char") || eq(t->name,"String");
}
static bool lent_part(const TypeExpr *t) { return t && t->kind==TY_REF && !t->is_mut; }
/* What is read here is a `&`, or an option or a tuple of `&str`: a copy of it does not lend where it was read from. */
static bool copies_ref(Lower *l,Expr *e) {
    TypeExpr *t=!e?NULL:e->full && complete(e->full)?e->full:e->known && complete(e->known)?e->known:place_type(l,e);
    return lent_part(t) || (t && (t->kind==TY_TUPLE || t->arg_count) && only_str(t));
}
static bool copied_text(const Expr *e) { return e && e->text==TEXT_COPY; }
/* The i-th thing a call is given. */
static Expr *given_expr(const MirInst *in) {
    Expr *e=in->expr_ref; int i=(int)in->int_val; if (!e || !eq(in->str_val,"arg")) return NULL;
    if (e->kind==EXPR_METHOD_CALL) { if (!i) return e->callee?e->callee:e->lhs; i--; }
    return i<e->arg_count?e->args[i]:NULL;
}
/* Where a value of its own is asked for, a copy is made of what this refers to: that may change from then on. */
static bool copied_out(Borrow *bc,const Expr *e,int id) {
    if (!e || !e->owned_copy || e->text==TEXT_VIEW || bc->l->f->locals[id].parts) return false;
    TypeExpr *t=e->known; while (t && (t->kind==TY_REF || (t->kind==TY_INFER && t->inner))) t=t->inner;
    Seen seen={.n=0}; return t && complete(t) && !type_refs(bc->l->s,t,&seen);
}
/* A call of the library that gives what was in `from`: `o.unwrap()` and the like, or a part of a view. */
/* The `&str` that a `&&str` refers to, through however many: itself, if it is one. */
static const TypeExpr *text_through(const TypeExpr *t) {
    while (t && t->kind==TY_REF && !t->is_mut && !lent_text(t)) t=t->inner;
    return lent_text(t)?t:NULL;
}
static bool hands_on(Lower *l,const MirInst *in,int from) {
    static const char *const through[]={"unwrap","expect","unwrap_or","unwrap_or_default","or","cloned","copied",NULL},*const part[]={"slice","trim","trim_start","trim_end","as_str","lines","split",NULL},*const taken[]={"pop","remove","swap_remove",NULL};
    if (!in->expr_ref || !library_method(l,in->expr_ref,in->str_val)) return false;
    if (from>=0 && in->expr_ref->text==TEXT_VIEW && l->f->locals[from].parts && one_of_these(in->str_val,taken)) return true;  /* out of a list of parts */
    return one_of_these(in->str_val,through) || (from>=0 && one_of_these(in->str_val,part) && text_through(l->f->locals[from].full));
}
/* What a part of this, or the same view again, refers to. A `&str` holds nothing, but what it is cut from stays lent through every part of it. */
static int in_view(Borrow *bc,const Given *of) {
    const TypeExpr *t=bc->l->f->locals[of->place].full,*text=text_through(t); int loans=of->loans;
    if (!text) return of->held;
    for (;t!=text;t=t->inner) loans=read_out(bc,loans);  /* and not the name that holds the `&str` */
    return loans;
}
/* `&t` is given where a `&str` is asked for, and t is one: what t refers to is lent, and not t. */
static int lent_again(Borrow *bc,const Place *p,const Item *fn,int index,int set) {
    const Param *to=index<fn->param_count?&fn->params[index]:NULL; int all=0;
    if (!to || !(to->is_self?to->self_ref && !to->self_mut:lent_text(to->type))) return set;
    for (int j=set;j;j=bc->nodes[j].next) {
        LoanNode one=bc->nodes[j]; one.next=0;
        if (one.kind==BORROWED_SHARED && !one.through && lent_text(bc->l->f->locals[one.origin].full)) all=union_loans(bc,all,p[one.origin].loans); else all=include(bc,all,one);
    }
    return all;
}
static bool untold_type(const TypeExpr *t) {
    while (t && t->kind==TY_INFER) t=t->inner;
    if (t && t->kind==TY_TUPLE) for (int i=0;i<t->arg_count;i++) if (untold_type(t->args[i])) return true;
    return !t;
}
/* `(s.trim(), 4)`: the type checker may not have known the first one yet when it saw the tuple. */
static void tell_tuple(Lower *l,MirBlock *b,int j) {
    MirLocal *to=b->insts[j].dst>=0?&l->f->locals[b->insts[j].dst]:NULL; TypeExpr *all=to?to->full:NULL;
    if (!all || all->kind!=TY_TUPLE) return;
    for (int k=j-1;k>=0 && eq(b->insts[k].str_val,"field");k--) {
        const MirInst *in=&b->insts[k]; if (!in->part || !isdigit((unsigned char)*in->part) || in->src1<0) continue;
        int i=atoi(in->part); TypeExpr *is=l->f->locals[in->src1].full;
        if (i>=all->arg_count || !untold_type(all->args[i]) || !l->f->locals[in->src1].parts || !(lent_text(is) || (is && is->kind==TY_TUPLE && !untold_type(is)))) continue;
        if (all==to->full) { all=arena_alloc(l->a,sizeof(*all)); *all=*to->full; all->args=arena_alloc(l->a,sizeof(*all->args)*(size_t)all->arg_count); memcpy(all->args,to->full->args,sizeof(*all->args)*(size_t)all->arg_count); }
        all->args[i]=is;
    }
    to->full=all;
}
static void same_tuple(MirLocal *to,TypeExpr *is) { if (is && is->kind==TY_TUPLE && to->full!=is && untold_type(to->full) && !untold_type(is)) to->full=is; }
/* Whether the part of a tuple that is taken out there is a `&str`. */
static bool text_of_tuple(Lower *l,const MirInst *in) {
    const TypeExpr *all=in->part && isdigit((unsigned char)*in->part) && !strchr(in->part,'.')?behind_refs(l->f->locals[in->src1].full):NULL; int i=all?atoi(in->part):0;
    if (!all || all->kind!=TY_TUPLE || i>=all->arg_count) return false;
    same_tuple(&l->f->locals[in->dst],all->args[i]); return lent_text(all->args[i]);
}
/* `s = &v` of a `v = t.trim()`, that only now is known to be a `&str`: s is a `&&str`. */
static void tell_borrowed(Lower *l,const MirInst *in) {
    if (in->src1<0 || in->dst<0) return;
    MirLocal *to=&l->f->locals[in->dst]; TypeExpr *of=l->f->locals[in->src1].full;
    if (!to->full || to->full->kind!=TY_REF || to->full->is_mut || !untold_type(to->full->inner)) return;
    if (in->op==MIR_BORROW_SHARED && l->f->locals[in->src1].parts && lent_text(of)) to->full=new_type(l,TY_REF,NULL,of);
    else if ((in->op==MIR_ASSIGN || in->op==MIR_MOVE) && of && of->kind==TY_REF && !of->is_mut && text_through(of) && !lent_text(of)) to->full=of;
}
static void parts_of(Lower *l) {
    bool more;
    do {
        more=false;
        for (int i=0;i<l->f->block_count;i++) {
            MirBlock *b=&l->f->blocks[i]; bool any=false; int into=-1;
            for (int j=0;j<b->inst_count;j++) {
                MirInst *in=&b->insts[j]; Expr *e=in->expr_ref;
                bool part=in->src1>=0 && l->f->locals[in->src1].parts;
                tell_borrowed(l,in);
                if (in->op==MIR_ASSIGN || in->op==MIR_MOVE) { if (part && in->dst>=0 && !copied_text(e)) same_tuple(&l->f->locals[in->dst],l->f->locals[in->src1].full); if (part && in->dst>=0 && !copied_text(e)) has_parts(l,in->dst,eq(l->f->locals[in->src1].type_name,"&str"),&more); if (part && eq(in->str_val,"field")) any=true; }
                if (eq(in->str_val,"arg")) { any|=part && !copied_text(given_expr(in)); if (!in->int_val) into=in->bin_op==TOK_MUT?in->src1:-1; }
                else if (part && in->dst>=0 && ((in->op==MIR_NOP && (eq(in->str_val,"project") || eq(in->str_val,"next"))) || in->op==MIR_UNOP || in->op==MIR_INDEX)) {
                    TypeExpr *all=eq(in->str_val,"next") || in->op==MIR_INDEX?full_type(l,in->src1):NULL;
                    has_parts(l,in->dst,(all && named_text(behind_refs(element_type(l,behind_refs(all))))) || (eq(in->str_val,"project") && (text_of_tuple(l,in) || (!in->part && eq(l->f->locals[in->src1].type_name,"&str")))),&more);
                }
                else if (in->op==MIR_CALL) {
                    if (in->dst>=0 && e && e->text==TEXT_VIEW && !l->f->locals[in->dst].parts && gives_list(e) && library_method(l,e,in->str_val)) l->f->locals[in->dst].full=list_of_views(l);
                    if (any && into>=0 && (eq(in->str_val,"push") || eq(in->str_val,"insert")) && library_method(l,e,in->str_val)) has_parts(l,into,false,&more);  /* `v.push(part)` */
                    if (e && (e->text==TEXT_VIEW || (e->text==TEXT_SAME && !copied_text(e->callee?e->callee:e->lhs)) || (any && !copied_text(e) && !cut_of_new(e) && (constructor(l,e,in->str_val) || hands_on(l,in,-1))))) has_parts(l,in->dst,e->text==TEXT_VIEW && !e->means && (eq(in->str_val,"slice") || clack_trims(in->str_val) || eq(in->str_val,"as_str")),&more);
                    any=false;
                } else if (in->op==MIR_NOP && eq(in->str_val,"aggregate")) { if (any && e && e->kind==EXPR_TUPLE) { tell_tuple(l,b,j); has_parts(l,in->dst,false,&more); } any=false; }
            }
        }
    } while (more);
}
/* What is a reference in Rust and a copy here still locks what it was copied from: `Some(x)`, `(x, 1)` or a list of those, where `x` is
 * the name of an element behind a `&`. So a list is not cleared while somebody who got an `Option<&T>` out of it goes on using that. */
static bool refers_too(Lower *l,int id) {
    const MirLocal *v=id>=0?&l->f->locals[id]:NULL;
    return v && !v->taken_out && !v->parts && (v->window || v->keeps || v->refers || eq(v->type_name,"&String"));
}
/* A list was asked for here: that is a copy. */
static bool own_list(Lower *l,int id) { const TypeExpr *t=id>=0 && (l->f->locals[id].is_mut || *l->f->locals[id].name=='%')?full_type(l,id):NULL; return t && t->kind==TY_NAMED && eq(t->name,"Vec"); }
/* What a method of such a list, or of one item or an option of it, gives. */
static int bytes_of_call(const MirInst *in,int from) {
    static const char *const same[]={"iter","into_iter","unwrap","expect","unwrap_or",NULL};
    if (one_of_these(in->str_val,same) || in->expr_ref->lent_cut) return from;
    return from==BYTE_PLACES && lends_element(in->str_val)?A_BYTE:0;
}
static bool text_bytes(Lower *l,const MirInst *in,int from) {
    const Expr *e=in->expr_ref; if (from<0 || e->kind!=EXPR_METHOD_CALL || !(eq(in->str_val,"as_bytes") || eq(in->str_val,"bytes"))) return false;
    const Expr *on=e->callee?e->callee:e->lhs; const char *t=l->f->locals[from].type_name; while (t && *t=='&') t++;
    const TypeExpr *full=behind_refs(full_type(l,from));
    return on && on->kind!=EXPR_STR && (eq(t,"String") || eq(t,"str") || named_text(full) || (full && full->text));
}
/* Whether nothing of the text is in what a method gives: of a list, `to_vec()`; of an item, its number. */
static bool takes_bytes(const MirInst *in,int of) {
    return of==BYTE_VALUES || (of==BYTE_PLACES && eq(in->str_val,"slice")) || (of==A_BYTE && eq(in->str_val,"clone"));
}
static void refers_of(Lower *l) {
    static const char *const through[]={"unwrap","expect","or","unwrap_or",NULL},*const into[]={"push","insert","push_back",NULL};
    bool more;
    do {
        more=false;
        for (int i=0;i<l->f->block_count;i++) {
            MirBlock *b=&l->f->blocks[i]; bool any=false,byte=false; int first=-1,on=-1;
            for (int j=0;j<b->inst_count;j++) {
                MirInst *in=&b->insts[j]; int to=-1,of=in->src1>=0?l->f->locals[in->src1].bytes:0,is=0; bool given=in->dst<0 && (eq(in->str_val,"arg") || eq(in->str_val,"field"));
                if (given) { byte|=of==A_BYTE; Expr *it=given_expr(in); any|=!(it && ((it->text && it->text!=TEXT_COPY) || says_str(it))) && refers_too(l,in->src1);  /* of a `&str` the views say it */
                    if (eq(in->str_val,"arg") && !in->int_val) { first=in->src1; on=in->bin_op==TOK_MUT?first:-1; } }
                else if (in->op==MIR_ASSIGN || in->op==MIR_MOVE) { if (in->src1>=0 && !(of && own_list(l,in->dst))) { is=of; if (l->f->locals[in->src1].refers) to=in->dst; } }
                else if (in->op==MIR_BORROW_SHARED) is=of;
                else if (in->op==MIR_NOP && of>=BYTE_PLACES) is=A_BYTE;  /* the next one, or what is in an option of one */
                else if (in->op==MIR_CALL) {
                    if ((any || byte) && constructor(l,in->expr_ref,in->str_val)) { if (any) to=in->dst; if (byte) is=A_BYTE; }
                    else if (library_method(l,in->expr_ref,in->str_val)) {
                        if (first>=0 && l->f->locals[first].refers && one_of_these(in->str_val,through)) to=in->dst;
                        else if (any && one_of_these(in->str_val,into)) to=on;
                        else if (text_bytes(l,in,first) && !own_list(l,in->dst)) { to=in->dst; is=eq(in->str_val,"bytes")?BYTE_VALUES:BYTE_PLACES; }
                        if (first>=0 && l->f->locals[first].bytes && (is=bytes_of_call(in,l->f->locals[first].bytes)) && is!=A_BYTE) to=in->dst;
                    }
                    any=byte=false; first=on=-1;
                } else if (in->op==MIR_NOP && eq(in->str_val,"aggregate")) { if (any && in->expr_ref && in->expr_ref->kind!=EXPR_STRUCT_LIT) to=in->dst; if (byte && in->expr_ref && in->expr_ref->kind==EXPR_TUPLE) is=A_BYTE; any=byte=false; }
                if (to>=0 && !l->f->locals[to].refers) l->f->locals[to].refers=more=true;
                if (is && in->dst>=0 && !l->f->locals[in->dst].bytes && !l->f->locals[in->dst].taken_out) { l->f->locals[in->dst].bytes=(unsigned char)is; more=true; }
            }
        }
    } while (more);
}
static bool reaches_json(const SemaProgram *s,const TypeExpr *t,int deep) {
    if (!t || deep>8) return false;
    if (reaches_json(s,t->inner,deep+1)) return true;
    for (int i=0;i<t->arg_count;i++) if (reaches_json(s,t->args[i],deep+1)) return true;
    if (t->kind!=TY_NAMED || !t->name) return false;
    if (eq(t->name,"Json")) return true;
    NAMED(i,s->types,t->name) {
        Item *it=type_at(s,i); if (!it) continue;
        for (int j=0;j<it->field_count;j++) if (reaches_json(s,it->fields[j].type,deep+1)) return true;
        for (int k=0;k<it->variant_count;k++) {
            for (int j=0;j<it->variants[k].tuple_count;j++) if (reaches_json(s,it->variants[k].tuple_types[j],deep+1)) return true;
            for (int j=0;j<it->variants[k].struct_field_count;j++) if (reaches_json(s,it->variants[k].struct_fields[j].type,deep+1)) return true;
        }
    }
    return false;
}
static void find_views(Lower *fns,int count) {
    if (!count) return;
    unsigned char none=NOT_KNOWN; Views v={.none=&none}; clack_slice_places(fns[0].s);
    do {
        v.changed=false;
        for (int pass=0;pass<1+(int)v.marking;pass++) for (int i=0;i<count;i++) {
            Item *it=fns[i].f->ast_item; if (it->generic_count || !it->body) continue;
            v.l=&fns[i]; v.fn=it; v.held=NULL; v.loops=NULL; v.here=NULL; v.inside=0;
            bool outside=it->is_extern_c || it->is_no_mangle || it->is_test || it->is_bench || it->is_cell || eq(it->name,"main");
            Goes own=to_place(&it->texts);
            /* What `next()` of an iterator of the library gives may lie in the iterator, which is changed while the text is in use. */
            bool within=it->param_count && it->params[0].is_self && it->params[0].self_mut && (it->span.file_id==fns[i].s->library_file || it->span.file_id==fns[i].s->traits_file);
            bool mutates_json=false;
            for (int k=0;k<it->param_count && !mutates_json;k++) {
                Param *p=&it->params[k];
                TypeExpr *pt=p->is_self && !p->type?full_type(&fns[i],k):p->type;
                if (reaches_json(fns[i].s,pt,0)) mutates_json=true;
            }
            if (outside || within || it->ensures_count || it->param_count>32 || mutates_json) comes(&v,own,NOT_KNOWN);
            v.back=of_views(&v,it->ret_type)==1?own:kept;
            for (int k=0;k<it->param_count;k++) {
                Param *p=&it->params[k];
                if (outside) comes(&v,to_place(&p->texts),NOT_KNOWN);
                TypeExpr *t=p->type;
                if (p->is_self) { const char *n=k<fns[i].f->local_count?fns[i].f->locals[k].type_name:NULL; const char *of=n; while (of && *of=='&') of++;
                    if (eq(of,"String") || eq(of,"str")) { t=new_type(&fns[i],TY_NAMED,"String",NULL); if (*n=='&') t=new_type(&fns[i],TY_REF,NULL,t); } else if (!t) t=full_type(&fns[i],k); }
                name_text(&v,p->name,&p->texts,t,NULL,true,p->is_mut);
            }
            block_goes(&v,it->body,v.back);
        }
        if (!v.changed && !v.marking) { v.marking=true; v.changed=true; } else if (v.marking) break;
    } while (v.changed);
    clack_slice_viewed(fns[0].s);
}
