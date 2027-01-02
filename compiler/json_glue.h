/* Part of codegen_c.c: serde. For each type that is read or written as JSON one C function that does it, made from the type and
 * its `#[serde(..)]`. They call clack_jr_ and clack_jw_ of the runtime. serde_json itself, as the program sees it, is in serde_library.h. */

/* ---- what the attributes say ---- */
/* The value of `key` in `#[serde(key = "value")]`, "" where it stands alone, NULL where it is not there. */
static Text serde(CG *g,const Attr *attrs,int count,Text key) {
    size_t n=strlen(key);
    for (int i=0;i<count;i++) for (Text at=eq(attrs[i].name,"serde")?attrs[i].arg:NULL;at && *at;) {
        Text end=at; int deep=0; bool quoted=false;
        for (;*end && (quoted || deep || *end!=',');end++) {
            if (*end=='"') quoted=!quoted;
            if (!quoted) deep+=(*end=='(')-(*end==')');
        }
        if (!strncmp(at,key,n) && (at+n==end || at[n]=='=' || at[n]=='(')) {
            Text from=at+n;
            if (from<end) from++;
            if (at[n]=='(') return arena_strndup(&g->mem,from,(size_t)(end-from-1));
            if (*from=='"' && end>from+1) return arena_strndup(&g->mem,from+1,(size_t)(end-from-2));
            return arena_strndup(&g->mem,from,(size_t)(end-from));
        }
        at=*end?end+1:end;
    }
    return NULL;
}
#define SERDE(of,key) serde(g,(of)->attrs,(of)->attr_count,key)
static bool derives(Item *it,Text trait) {
    size_t n=strlen(trait);
    for (int i=0;i<it->attr_count;i++) if (eq(it->attrs[i].name,"derive"))
        for (Text at=it->attrs[i].arg;at && (at=strstr(at,trait));at+=n)
            if ((at==it->attrs[i].arg || at[-1]==',' || at[-1]==':') && (!at[n] || at[n]==',')) return true;
    return false;
}
/* `rename = "a"` or `rename(serialize = "a", deserialize = "b")` */
static Text renamed(CG *g,Text rename,bool writes) {
    if (!rename || !strchr(rename,'=')) return rename;
    Attr one={.name="serde",.arg=(char *)rename};
    return serde(g,&one,1,writes?"serialize":"deserialize");
}
static Text in_case(CG *g,Text name,Text rule,bool variant) {
    if (!rule || !*rule) return name;
    bool upper=eq(rule,"UPPERCASE") || starts(rule,"SCREAMING"),camel=eq(rule,"camelCase"),pascal=eq(rule,"PascalCase");
    bool parts=eq(rule,"snake_case") || eq(rule,"kebab-case") || starts(rule,"SCREAMING");
    char dash=strchr(rule,'-')?'-':'_';
    StrBuf b={0}; bool start=true;
    for (Text c=name;*c;c++) {
        bool big=isupper((unsigned char)*c)!=0;
        if (variant) {
            if (parts && big && c!=name) sb_push_char(&b,dash);
            sb_push_char(&b,(char)(upper?toupper((unsigned char)*c):pascal || (camel && c!=name)?*c:tolower((unsigned char)*c)));
        } else if (*c=='_' && (camel || pascal)) start=true;
        else {
            char out=*c=='_'?dash:upper?(char)toupper((unsigned char)*c):*c;
            if (start && (pascal || (camel && b.len))) out=(char)toupper((unsigned char)out);
            else if (start && camel) out=(char)tolower((unsigned char)out);
            start=false; sb_push_char(&b,out);
        }
    }
    if (!b.len) sb_push_str(&b,"");
    return save(g,&b);
}
static Text bare(Text name) { return starts(name,"r#")?name+2:name; }
static Text rule_of(CG *g,Text rules,bool writes) { return renamed(g,rules,writes); }
static Text field_name(CG *g,StructField *f,Text rules,bool writes) {
    Text own=renamed(g,SERDE(f,"rename"),writes);
    return own?own:in_case(g,bare(f->name),rule_of(g,rules,writes),false);
}
static Text variant_name(CG *g,Item *it,EnumVariant *v,bool writes) {
    Text own=renamed(g,SERDE(v,"rename"),writes);
    return own?own:in_case(g,bare(v->name),rule_of(g,SERDE(it,"rename_all"),writes),true);
}
static Text field_rules(CG *g,Item *it,EnumVariant *v) {
    if (!v) return SERDE(it,"rename_all");
    Text own=SERDE(v,"rename_all");
    return own?own:SERDE(it,"rename_all_fields");
}
static bool left_out(CG *g,StructField *f,bool writes) { return f->is_ghost || SERDE(f,"skip") || SERDE(f,writes?"skip_serializing":"skip_deserializing"); }
static bool tuple_like(StructField *f,int n) { return n && isdigit((unsigned char)*f->name); }
static Text serde_name(CG *g,Text name) {
    for (int i=0;i<g->p->struct_count;i++) if (serde_type(g->p->all_structs[i],name)) return g->p->all_structs[i]->name;
    for (int i=0;i<g->p->enum_count;i++) if (serde_type(g->p->all_enums[i],name)) return g->p->all_enums[i]->name;
    return "i64";
}
static Text quoted(CG *g,Text s) { return fmt(g,"CLACK_STR(%s, %zu)",quote(g,s),strlen(s)); }

/* ---- one function for each type ---- */
typedef struct { StrBuf body,*out; int indent; Drop *drops; bool dead,ending; } Aside;
/* False when it is there already; else its body goes to `a` until aside_end. */
static bool aside(CG *g,Aside *a,Glue **list,Text t,Text what,Text sig,Text *name) {
    for (Glue *p=*list;p;p=p->next) if (eq(p->type,t)) { *name=p->name; return false; }
    *name=fmt(g,"cl_%s_%s_%d",what,mangled(g,t),++g->json_fns);
    Glue *p=arena_alloc(&g->mem,sizeof *p);
    *p=(Glue){t,*name,false,*list}; *list=p;
    sb_printf(&g->protos,sig,*name,storage(g,t)); sb_push_str(&g->protos,";\n");
    *a=(Aside){.out=g->out,.indent=g->indent,.drops=g->drops,.dead=g->dead,.ending=g->ending};
    g->out=NULL; g->indent=0; g->drops=NULL; g->dead=g->ending=false;
    return true;
}
static void aside_begin(CG *g,Aside *a,Text sig,Text name,Text t) {
    g->out=&a->body;
    line(g,"%s {",fmt(g,sig,name,storage(g,t))); g->indent++;
}
static void aside_end(CG *g,Aside *a) {
    g->indent--; line(g,"}\n");
    sb_push_str(&g->helpers,a->body.data); sb_free(&a->body);
    g->out=a->out; g->indent=a->indent; g->drops=a->drops; g->dead=a->dead; g->ending=a->ending;
}
static bool may_serde(CG *g,Item *it,Text trait,Span at) {
    if (derives(it,trait) || (*trait=='S'?it->on_write:it->on_read) || (it->module && eq(it->module,"serde_json"))) return true;
    error(g,at.end?at:it->span,fmt(g,"`%s` is used as JSON here and does not derive %s",written(it),trait));
    return false;
}
static void writes(CG *g,Text t,Text code);
static Text reads(CG *g,Text t,Text place);
#define WRITE_SIG "static void %s(ClackJsonOut *o, const %s *v)"
#define READ_SIG "static bool %s(ClackJsonIn *in, %s *out)"

/* The function that `default = "f"` and `skip_serializing_if = "f"` name, called for a value of type t. */
static Text test_of(CG *g,Item *fn,Text name,Text t,Text code) {
    if (!fn) {
        Text n=last(name);
        if (eq(n,"is_none") && option(t)) return fmt(g,"!(%s).is_some",code);
        if (eq(n,"is_some") && option(t)) return fmt(g,"!!(%s).is_some",code);
        if (eq(n,"is_empty") && (string(t) || generic(t,"Vec") || generic(t,"Map"))) return fmt(g,"!(%s).len",code);
        if (eq(n,"is_null") && serde_type(user_type(g,t),"Value")) return fmt(g,"(%s).tag == 0",code);
        if (eq(n,"not") && eq(t,"bool")) return fmt(g,"!(%s)",code);
        return NULL;
    }
    Text owner=owner_of(g,fn),p=fn->param_count?param_type(g,&fn->params[0],owner):"";
    return fmt(g,"%s(%s(%s))",symbol(g,fn,owner),*p=='&'?"(void *)(uintptr_t)&":"",code);
}
/* A serializer or deserializer of the program: `impl Serialize`, or what `serialize_with` names. */
static void writes_by(CG *g,Item *fn,Text owner,Text code) {
    Text rt=type(g,fn->ret_type),r=fresh(g);
    line(g,"%s %s = %s((void *)(uintptr_t)&(%s), (%s){ .at = (size_t)(uintptr_t)o });",storage(g,rt),r,symbol(g,fn,owner),code,storage(g,"JsonWriter__"));
    line(g,"if (!%s.is_ok && !o->error.data) o->error = clack_str_clone(%s.err.%s);",r,r,ident(g,"message"));
    drop(g,val(rt,r));
}
static void reader_by(CG *g,Item *fn,Text owner,Text t) {
    Text rt=type(g,fn->ret_type);
    line(g,"ClackString raw;"); line(g,"if (!clack_jr_aside(in, &raw)) return false;");
    line(g,"raw.cap = 1;"); line(g,"ClackJsonIn part = clack_jr_here(in, raw);");
    line(g,"%s r = %s((%s){ .at = (size_t)(uintptr_t)&part });",storage(g,rt),symbol(g,fn,owner),storage(g,"JsonReader__"));
    line(g,"bool ok = r.is_ok;"); line(g,"if (ok) *out = r.ok;"); line(g,"else {"); g->indent++; line(g,"clack_jr_custom(&part, r.err.%s, r.err.%s, r.err.%s);",ident(g,"message"),ident(g,"at_line"),ident(g,"at_column")); drop(g,val(arg(g,rt,1),"r.err")); g->indent--; line(g,"}");
    line(g,"return clack_jr_joined(in, &part, ok, true);");
    (void)t;
}
/* Puts the default of a type at a place that is all zeros. */
static void defaults(CG *g,Text t,Text place,Span at) {
    if (generic(t,"Vec")) line(g,"%s = clack_vec_new(sizeof(%s));",place,storage(g,elem(g,t)));
    else if (generic(t,"Map")) line(g,"%s = %s;",place,empty_map(g,elem(g,t)));
    else if (string(t)) line(g,"%s = clack_str_new();",place);
    else if (generic(t,"Tuple")) { for (int i=0;arg(g,t,i);i++) defaults(g,arg(g,t,i),fmt(g,"%s.f%d",place,i),at); }
    else {
        Item *it=user_type(g,t),*own=it?method(g,it->name,"default"):NULL;
        if (!it || serde_type(it,"Value")) return;  /* zero, false, None, null */
        if (own) { line(g,"%s = %s();",place,symbol(g,own,it->name)); return; }
        if (!derives(it,"Default")) { error(g,at,fmt(g,"`%s` has no default: derive Default, or give it a `fn default() -> Self`",written(it))); return; }
        if (it->kind==ITEM_STRUCT) for (int i=0;i<it->field_count;i++)
            defaults(g,type(g,it->fields[i].type),fmt(g,"%s.%s",place,ident(g,it->fields[i].name)),at);
        else for (int i=0;i<it->variant_count;i++) for (int k=0;k<it->variants[i].attr_count;k++)
            if (eq(it->variants[i].attrs[k].name,"default")) line(g,"%s.tag = %d;",place,i);
    }
}

/* ---- writing ---- */
/* What is known of the object that is being written: its brace is still to come, it may be empty, or there is something in it. Where that is
 * known, the name of a field is one text with the brace or the comma before it. */
typedef enum { UNOPENED, PERHAPS, SOME } Written;
/* `name` as a JSON text has it, as clack_jw_str writes it, and then `after`. */
static Text json_name(CG *g,Text before,Text name,Text after) {
    StrBuf b={0}; sb_printf(&b,"%s\"",before);
    for (const unsigned char *c=(const unsigned char *)name;*c;c++) {
        static const char from[]="\"\\\b\f\n\r\t",to[]="\"\\bfnrt"; const char *at=strchr(from,*c);
        if (at) { sb_push_char(&b,'\\'); sb_push_char(&b,to[at-from]); } else if (*c<32) sb_printf(&b,"\\u%04x",*c); else sb_push_char(&b,(char)*c);
    }
    sb_printf(&b,"\"%s",after);
    return save(g,&b);
}
static void writes_name(CG *g,Written *w,Text name) {
    if (*w==PERHAPS) line(g,"clack_jw_key(o, %s);",quoted(g,name));
    else { Text s=json_name(g,*w==SOME?",":"{",name,":"); line(g,"clack_jw_name(o, %s, %zu);",quote(g,s),strlen(s)); }
    *w=SOME;
}
/* The same with a text as its value: the tag of an enum. */
static void writes_tag(CG *g,Written *w,Text name,Text value) {
    writes_name(g,w,name);
    Text s=json_name(g,"",value,""); line(g,"clack_jw_raw(o, %s, %zu);",quote(g,s),strlen(s));
}
static void writes_end(CG *g,Written *w) { if (*w==UNOPENED) line(g,"clack_jw_open(o, '{');"); line(g,"clack_jw_close(o, '}');"); }
/* The entries of a struct or a map, without the braces: what `flatten` and `tag` put into the object around it. */
static void writes_entries(CG *g,Text t,Text code,Span at);
static void writes_fields(CG *g,StructField *f,int n,Text from,Text rules,Written *w) {
    for (int i=0;i<n;i++) {
        if (left_out(g,&f[i],true)) continue;
        Text t=type(g,f[i].type),code=fmt(g,"%s%s",from,ident(g,f[i].name)),cond=SERDE(&f[i],"skip_serializing_if");
        if (cond) {
            Text test=test_of(g,f[i].skip_if,cond,t,code);
            if (!test) { error(g,f[i].span,fmt(g,"skip_serializing_if: there is no `%s` for a value of this type",cond)); continue; }
            if (*w==UNOPENED) { line(g,"clack_jw_open(o, '{');"); *w=PERHAPS; }
            line(g,"if (!(%s)) {",test); g->indent++;
        }
        Written was=*w;
        if (SERDE(&f[i],"flatten")) {
            if (*w==UNOPENED) { line(g,"clack_jw_open(o, '{');"); *w=was=PERHAPS; }
            if (*w==SOME) line(g,"o->fresh = false;");
            writes_entries(g,t,code,f[i].span);
        } else { writes_name(g,w,field_name(g,&f[i],rules,true)); if (f[i].write_fn) writes_by(g,f[i].write_fn,owner_of(g,f[i].write_fn),code); else writes(g,t,code); }
        if (cond) { *w=was; g->indent--; line(g,"}"); }
    }
}
static void writes_map(CG *g,Text t,Text code) {
    Text et=elem(g,t),list=fresh(g),i=fresh(g);
    line(g,"ClackMapEntry **%s = clack_jw_sorted(&%s);",list,code);
    line(g,"for (size_t %s = 0; %s < %s.len; ++%s) {",i,i,code,i); g->indent++;
    line(g,"clack_jw_key(o, %s[%s]->key);",list,i);
    writes(g,et,fmt(g,"(*CLACK_MAP_VAL(%s[%s], %s))",list,i,storage(g,et)));
    g->indent--; line(g,"}");
    line(g,"clack_free(%s);",list);
}
static void writes_entries(CG *g,Text t,Text code,Span at) {
    while (*t=='&') { code=behind_code(g,t,code); t=behind_type(g,t); }
    Item *it=user_type(g,t);
    if (generic(t,"Map")) { line(g,"{"); g->indent++; writes_map(g,t,code); g->indent--; line(g,"}"); }
    else if (option(t)) {
        line(g,"if (%s.is_some) {",code); g->indent++; writes_entries(g,arg(g,t,0),fmt(g,"%s.val",code),at); g->indent--; line(g,"}");
    } else if (serde_type(it,"Value")) {
        line(g,"if (%s.tag == 5) {",code); g->indent++; writes_map(g,fmt(g,"Map<String,%s>",t),fmt(g,"%s.u.%s.f0",code,ident(g,"Object"))); g->indent--; line(g,"}");
    } else if (it && it->kind==ITEM_STRUCT && !it->on_write && !tuple_like(it->fields,it->field_count)) {
        Written w=PERHAPS;
        if (may_serde(g,it,"Serialize",at)) writes_fields(g,it->fields,it->field_count,fmt(g,"%s.",code),field_rules(g,it,NULL),&w);
    } else if (it && it->kind==ITEM_ENUM && !may_serde(g,it,"Serialize",at)) return;
    else if (it && (it->kind==ITEM_ENUM || it->on_write)) {  /* its own object, without the braces: a HashMap, too */
        Text buf=fresh(g);
        line(g,"{"); g->indent++;
        line(g,"ClackJsonOut %s = {.wide = o->wide, .pretty = o->pretty, .depth = o->depth - 1}, *outer = o; o = &%s;",buf,buf);
        writes(g,t,code);
        line(g,"o = outer; if (!o->error.data) o->error = %s.error; else clack_str_drop(&%s.error);",buf,buf); line(g,"clack_jw_spliced(o, &%s);",buf);
        g->indent--; line(g,"}");
    } else error(g,at,"only a struct with named fields, a map or an enum can go into the object around it");
}
static void writes_variant(CG *g,Item *it,int i) {
    EnumVariant *v=&it->variants[i];
    Text tag=SERDE(it,"tag"),content=SERDE(it,"content"),from=fmt(g,"v->u.%s.",ident(g,v->name)),name=variant_name(g,it,v,true);
    bool untagged=SERDE(it,"untagged") || SERDE(v,"untagged"),unit=!v->tuple_count && !v->struct_field_count;
    Text t=v->tuple_count==1?type(g,v->tuple_types[0]):NULL;
    if (untagged) tag=content=NULL;
    Written w=UNOPENED;
    if (tag) {
        writes_tag(g,&w,tag,name);
        if (!content) {
            if (v->struct_field_count) writes_fields(g,v->struct_fields,v->struct_field_count,from,field_rules(g,it,v),&w);
            else if (t) { line(g,"o->fresh = false;"); writes_entries(g,t,fmt(g,"%sf0",from),v->span); }
            else if (!unit) error(g,v->span,"a variant with several values has no place in an object with a `tag`");
            line(g,"clack_jw_close(o, '}');"); return;
        }
        if (!unit) writes_name(g,&w,content);
    } else if (!untagged) {
        if (unit) { Text s=json_name(g,"",name,""); line(g,"clack_jw_raw(o, %s, %zu);",quote(g,s),strlen(s)); return; }
        writes_name(g,&w,name);
    } else if (unit) line(g,"clack_jw_raw(o, \"null\", 4);");
    if (t) writes(g,t,fmt(g,"%sf0",from));
    else if (v->tuple_count) {
        line(g,"clack_jw_open(o, '[');");
        for (int k=0;k<v->tuple_count;k++) { line(g,"clack_jw_item(o);"); writes(g,type(g,v->tuple_types[k]),fmt(g,"%sf%d",from,k)); }
        line(g,"clack_jw_close(o, ']');");
    } else if (v->struct_field_count) {
        Written in=UNOPENED;
        writes_fields(g,v->struct_fields,v->struct_field_count,from,field_rules(g,it,v),&in);
        writes_end(g,&in);
    }
    if (!untagged) line(g,"clack_jw_close(o, '}');");
}
static Text writer(CG *g,Text t) {
    Aside a; Text name;
    if (!aside(g,&a,&g->writers,t,"write",WRITE_SIG,&name)) return name;
    Item *it=user_type(g,t);
    aside_begin(g,&a,WRITE_SIG,name,t);
    line(g,"(void)v;");
    if (generic(t,"Vec")) {
        Text et=elem(g,t);
        line(g,"clack_jw_open(o, '[');");
        line(g,"for (size_t i = 0; i < v->len; ++i) {"); g->indent++;
        line(g,"clack_jw_item(o);"); writes(g,et,fmt(g,"((%s *)v->data)[i]",storage(g,et)));
        g->indent--; line(g,"}"); line(g,"clack_jw_close(o, ']');");
    } else if (generic(t,"Map")) {
        line(g,"clack_jw_open(o, '{');"); writes_map(g,t,"(*v)"); line(g,"clack_jw_close(o, '}');");
    } else if (option(t)) {
        line(g,"if (!v->is_some) { clack_jw_raw(o, \"null\", 4); return; }"); writes(g,arg(g,t,0),"v->val");
    } else if (result(t)) {
        line(g,"clack_jw_open(o, '{');"); line(g,"if (v->is_ok) {"); g->indent++;
        line(g,"clack_jw_key(o, CLACK_STR(\"Ok\", 2));"); writes(g,arg(g,t,0),"v->ok"); g->indent--;
        line(g,"} else {"); g->indent++;
        line(g,"clack_jw_key(o, CLACK_STR(\"Err\", 3));"); writes(g,arg(g,t,1),"v->err"); g->indent--;
        line(g,"}"); line(g,"clack_jw_close(o, '}');");
    } else if (generic(t,"Tuple")) {
        line(g,"clack_jw_open(o, '[');");
        for (int i=0;arg(g,t,i);i++) { line(g,"clack_jw_item(o);"); writes(g,arg(g,t,i),fmt(g,"v->f%d",i)); }
        line(g,"clack_jw_close(o, ']');");
    } else if (!it) error(g,(Span){0},fmt(g,"a value of type %s cannot be written as JSON",t));
    else if (!may_serde(g,it,"Serialize",g->serde_at)) {}
    else if (it->on_write) writes_by(g,it->on_write,it->name,"*v");
    else if (it->kind==ITEM_ENUM) {
        line(g,"switch (v->tag) {"); g->indent++;
        for (int i=0;i<it->variant_count;i++) {
            line(g,"case %d: {",i); g->indent++;
            if (!SERDE(&it->variants[i],"skip") && !SERDE(&it->variants[i],"skip_serializing")) writes_variant(g,it,i);
            line(g,"break;"); g->indent--; line(g,"}");
        }
        g->indent--; line(g,"}");
    } else {
        int one=-1;
        if (SERDE(it,"transparent") || (it->field_count==1 && tuple_like(it->fields,1)))
            for (int i=0;i<it->field_count && one<0;i++) if (!left_out(g,&it->fields[i],true)) one=i;
        if (one>=0) writes(g,type(g,it->fields[one].type),fmt(g,"v->%s",ident(g,it->fields[one].name)));
        else if (!it->field_count) line(g,it->is_unit?"clack_jw_raw(o, \"null\", 4);":it->no_parts?"clack_jw_raw(o, \"[]\", 2);":"clack_jw_raw(o, \"{}\", 2);");
        else if (tuple_like(it->fields,it->field_count)) {
            line(g,"clack_jw_open(o, '[');");
            for (int i=0;i<it->field_count;i++) if (!left_out(g,&it->fields[i],true)) {
                line(g,"clack_jw_item(o);"); writes(g,type(g,it->fields[i].type),fmt(g,"v->%s",ident(g,it->fields[i].name)));
            }
            line(g,"clack_jw_close(o, ']');");
        } else {
            Text tag=SERDE(it,"tag"); Written w=UNOPENED;
            if (tag) writes_tag(g,&w,tag,written(it));
            writes_fields(g,it->fields,it->field_count,"v->",field_rules(g,it,NULL),&w);
            writes_end(g,&w);
        }
    }
    aside_end(g,&a);
    return name;
}
/* Writes one value of type t. */
static void writes(CG *g,Text t,Text code) {
    t=canon(g,t);
    while (*t=='&') { code=behind_code(g,t,code); t=behind_type(g,t); }
    t=canon(g,t);
    if (string(t)) line(g,"clack_jw_str(o, %s);",code);
    else if (eq(t,"bool")) line(g,"clack_jw_raw(o, %s ? \"true\" : \"false\", %s ? 4 : 5);",code,code);
    else if (eq(t,"char")) line(g,"clack_jw_char(o, %s);",code);
    else if (eq(t,"u128") || eq(t,"i128")) line(g,"clack_jw_wide(o, (clack_u128)%s, %s);",code,uns(t)?"false":"true");
    else if (integer(t)) line(g,"clack_jw_%s(o, %s);",uns(t)?"u64":"i64",code);
    else if (floating(t)) line(g,"clack_jw_%s(o, %s);",t,code);
    else if (empty(t)) line(g,"clack_jw_raw(o, \"null\", 4);");
    else if (eq(t,"Json")) line(g,"{ ClackString s = clack_json_stringify(%s); clack_jw_raw(o, s.data, s.len); clack_str_drop(&s); }",code);
    else line(g,"%s(o, &(%s));",writer(g,t),code);
}

/* ---- reading ---- */
/* "expected `a` or `b`" */
static Text one_of(CG *g,Text *names,int n,Text what) {
    if (!n) return fmt(g,"there are no %s",what);
    if (n==1) return fmt(g,"expected `%s`",names[0]);
    if (n==2) return fmt(g,"expected `%s` or `%s`",names[0],names[1]);
    StrBuf b={0}; sb_push_str(&b,"expected one of ");
    for (int i=0;i<n;i++) sb_printf(&b,"%s`%s`",i?", ":"",names[i]);
    return save(g,&b);
}
/* Goes to `to` where `key`, which has n bytes, is a name of this field. */
static void goes_to_named(CG *g,Text key,size_t n,Text name,const Attr *attrs,int count,Text to) {
    if (strlen(name)==n) line(g,"if (!memcmp(%s.data, %s, %zu)) goto %s;",key,quote(g,name),n,to);
    for (int i=0;i<count;i++) if (eq(attrs[i].name,"serde")) for (Text at=attrs[i].arg;at && (at=strstr(at,"alias=\""));) {
        at+=7; Text end=strchr(at,'"');
        if (!end) break;
        if ((size_t)(end-at)==n) line(g,"if (!memcmp(%s.data, %s, %zu)) goto %s;",key,quote(g,arena_strndup(&g->mem,at,n)),n,to);
        at=end;
    }
}
/* The next length above `than` that a name of these fields has; -1 when there is none. */
static long longer_name(CG *g,StructField *f,int n,Text rules,long than) {
    long best=-1;
    #define LONGER(k) do { long is=(long)(k); if (is>than && (best<0 || is<best)) best=is; } while (0)
    for (int i=0;i<n;i++) if (!left_out(g,&f[i],false) && !SERDE(&f[i],"flatten")) {
        LONGER(strlen(field_name(g,&f[i],rules,false)));
        for (int k=0;k<f[i].attr_count;k++) if (eq(f[i].attrs[k].name,"serde")) for (Text at=f[i].attrs[k].arg;at && (at=strstr(at,"alias=\""));) { at+=7; Text end=strchr(at,'"'); if (!end) break; LONGER(end-at); at=end; }
    }
    #undef LONGER
    return best;
}
/* Whether the text `key` is one of the names of this field or variant. */
static Text is_named(CG *g,Text key,Text name,const Attr *attrs,int count) {
    Text test=fmt(g,"clack_str_eq(%s, %s)",key,quoted(g,name));
    for (int i=0;i<count;i++) if (eq(attrs[i].name,"serde")) for (Text at=attrs[i].arg;at && (at=strstr(at,"alias=\""));) {
        at+=7; Text end=strchr(at,'"');
        if (!end) break;
        test=fmt(g,"%s || clack_str_eq(%s, %s)",test,key,quoted(g,arena_strndup(&g->mem,at,(size_t)(end-at)))); at=end;
    }
    return test;
}
/* A name of a type loses the `&` of a `&str`, so this looks at the type as it is written. */
static bool borrows(const TypeExpr *t) {
    if (!t) return false;
    bool any=t->kind==TY_REF || borrows(t->inner);
    for (int i=0;i<t->arg_count;i++) any|=borrows(t->args[i]);
    return any;
}
static void owned_only(CG *g,const TypeExpr *t,Span at) {
    if (borrows(t)) error(g,at,"a reference cannot be read from JSON: nobody owns what it would refer to. Use `String`, or the type itself");
}
static Text reads_field(CG *g,StructField *f,Text t,Text place) {
    if (!f->read_fn) owned_only(g,f->type,f->span);
    if (!f->read_fn) return reads(g,sized(g,f->type),place);
    Text name=fmt(g,"cl_read_with_%d",++g->json_fns);
    sb_printf(&g->protos,READ_SIG ";\n",name,storage(g,t));
    Aside a={.out=g->out,.indent=g->indent,.drops=g->drops,.dead=g->dead,.ending=g->ending};
    g->indent=0; g->drops=NULL; g->dead=g->ending=false;
    aside_begin(g,&a,READ_SIG,name,t); reader_by(g,f->read_fn,owner_of(g,f->read_fn),t); aside_end(g,&a);
    return fmt(g,"%s(in, &%s)",name,place);
}
/* The fields of an object, or of a list in their order, to `to` and the name. Ends with a `return` where something is wrong. */
static void reads_fields(CG *g,StructField *f,int n,Text to,Text rules,Text expected,bool deny,bool kept) {
    int real=0,flat=0; Text *names=arena_alloc(&g->mem,sizeof(Text)*(size_t)(n+1));
    for (int i=0;i<n;i++) if (!left_out(g,&f[i],false)) { if (SERDE(&f[i],"flatten")) flat++; else names[real++]=field_name(g,&f[i],rules,false); }
    if (n) line(g,"bool had[%d] = {0}; (void)had;",n);
    if (!flat) {
        line(g,"if (clack_jr_kind(in) == '[') {"); g->indent++;
        line(g,"if (!clack_jr_open(in, '[', \"\")) return false;");
        int at=0;
        for (int i=0;i<n;i++) if (!left_out(g,&f[i],false)) {
            Text place=fmt(g,"%s%s",to,ident(g,f[i].name)),t=type(g,f[i].type);
            line(g,"if (clack_jr_next(in)) {"); g->indent++;
            if (kept) drop(g,val(t,place));
            if (kept && managed(g,t)) zero(g,val(t,place));
            line(g,"if (!%s) return false;",reads_field(g,&f[i],t,place)); line(g,"had[%d] = true;",i);
            g->indent--; line(g,"} else if (in->kind) return false;");
            if (!SERDE(&f[i],"default") && !kept) line(g,"else return clack_jr_length(in, %d, %s);",at,quote(g,fmt(g,"%s with %d element%s",expected,real,real==1?"":"s")));
            else line(g,"else goto read;");
            at++;
        }
        line(g,"if (clack_jr_next(in)) return clack_jr_long(in);"); line(g,"if (in->kind) return false;");
        line(g,"goto read;");
        g->indent--; line(g,"}");
    }
    line(g,"if (!clack_jr_open(in, '{', %s)) return false;",quote(g,expected));
    if (flat) { line(g,"ClackJsonOut rest = {0};"); line(g,"clack_jw_open(&rest, '{');"); }
    /* The fields mostly come in the order in which they are written here: after each, the next one is looked for first. */
    int next=-1,id=++g->json_fns;
    for (int i=n-1;i>=0;i--) if (!left_out(g,&f[i],false) && !SERDE(&f[i],"flatten")) next=i;
    if (next>=0) { Text s=json_name(g,"",field_name(g,&f[next],rules,false),":"); line(g,"if (clack_jr_guess(in, %s, %zu)) goto f%d_%d;",quote(g,s),strlen(s),id,next); }
    line(g,"for (ClackString key; clack_jr_key(in, &key);) {"); g->indent++;
    Text bad=flat?"goto bad":"return false";
    if (next>=0) {
        line(g,"switch (key.len) {");
        for (long len=-1;(len=longer_name(g,f,n,rules,len))>=0;) {
            line(g,"case %ld:",len); g->indent++;
            for (int i=0;i<n;i++) if (!left_out(g,&f[i],false) && !SERDE(&f[i],"flatten")) goes_to_named(g,"key",(size_t)len,field_name(g,&f[i],rules,false),f[i].attrs,f[i].attr_count,fmt(g,"f%d_%d",id,i));
            line(g,"break;"); g->indent--;
        }
        line(g,"}");
    }
    if (flat) {
        line(g,"clack_jw_key(&rest, key);"); line(g,"ClackString raw;");
        line(g,"if (!clack_jr_aside(in, &raw)) goto bad;"); line(g,"clack_jw_raw(&rest, raw.data, raw.len);");
    } else if (deny) line(g,"return clack_jr_unknown(in, \"field\", key, %s);",quote(g,one_of(g,names,real,"fields")));
    else line(g,"if (!clack_jr_skip(in)) return false;");
    if (next>=0) line(g,"continue;");
    for (int i=next;i>=0;i=next) {
        Text place=fmt(g,"%s%s",to,ident(g,f[i].name)),t=type(g,f[i].type),name=field_name(g,&f[i],rules,false);
        for (next=i+1;next<n && (left_out(g,&f[next],false) || SERDE(&f[next],"flatten"));) next++;
        if (next>=n) next=-1;
        line(g,"f%d_%d: {",id,i); g->indent++;
        line(g,"if (had[%d]) { clack_jr_twice(in, %s); %s; }",i,quote(g,name),bad);
        line(g,"had[%d] = true;",i);
        if (kept) drop(g,val(t,place));
        if (kept && managed(g,t)) zero(g,val(t,place));
        line(g,"if (!%s) %s;",reads_field(g,&f[i],t,place),bad);
        if (next>=0) { Text s=json_name(g,"",field_name(g,&f[next],rules,false),":"); line(g,"if (clack_jr_guess(in, %s, %zu)) goto f%d_%d;",quote(g,s),strlen(s),id,next); }
        line(g,"continue;");
        g->indent--; line(g,"}");
    }
    g->indent--; line(g,"}");
    line(g,"if (in->kind) %s;",bad);
    if (flat) {
        line(g,"clack_jw_close(&rest, '}');");
        for (int i=0;i<n;i++) if (!left_out(g,&f[i],false) && SERDE(&f[i],"flatten")) {
            Text t=type(g,f[i].type),place=fmt(g,"%s%s",to,ident(g,f[i].name)); bool perhaps=option(t);
            Item *it=user_type(g,perhaps?arg(g,t,0):t);
            line(g,"{"); g->indent++;
            if (kept) drop(g,val(t,place));
            if (kept && managed(g,t)) zero(g,val(t,place));
            line(g,"ClackJsonIn part = clack_jr_part((ClackString){rest.data, clack_jw_len(&rest), 0}), *whole = in; in = &part;");
            line(g,"bool ok = %s;",reads(g,t,place));
            line(g,"in = whole;");
            if (perhaps) line(g,"if (!ok) { clack_jr_free(&part); } else");
            line(g,"if (!clack_jr_joined(in, &part, ok, false)) goto bad;");
            if (it && it->kind==ITEM_STRUCT && !serde_type(it,"Value")) {  /* what it took is not there for the next one */
                StrBuf keys={0}; int count=0; Text own=field_rules(g,it,NULL);
                for (int k=0;k<it->field_count;k++) if (!left_out(g,&it->fields[k],false) && !SERDE(&it->fields[k],"flatten"))
                    sb_printf(&keys,"%s%s",count++?", ":"",quoted(g,field_name(g,&it->fields[k],own,false)));
                if (count) line(g,"clack_jr_without(&rest, (ClackString[]){%s}, %d);",save(g,&keys),count);
            }
            g->indent--; line(g,"}");
        }
        line(g,"clack_free(rest.data);");
    } else line(g,"goto read; read:;");
    for (int i=0;i<n;i++) {
        if (f[i].is_ghost || (!left_out(g,&f[i],false) && SERDE(&f[i],"flatten"))) continue;
        Text t=type(g,f[i].type),place=fmt(g,"%s%s",to,ident(g,f[i].name)),own=SERDE(&f[i],"default");
        bool skipped=left_out(g,&f[i],false);
        if (kept && !own) continue;  /* it has what the default of the whole has */
        if (!skipped && !own && option(t) && !f[i].read_fn) continue;
        line(g,"if (!had[%d]) {",i); g->indent++;
        if (kept) drop(g,val(t,place));
        if (own && *own) {
            if (f[i].default_fn) line(g,"%s = %s();",place,symbol(g,f[i].default_fn,owner_of(g,f[i].default_fn)));
            else if (eq(last(own),"new") || eq(last(own),"default")) defaults(g,t,place,f[i].span);
            else error(g,f[i].span,fmt(g,"default: there is no function `%s`",own));
        } else if (own || skipped) defaults(g,t,place,f[i].span);
        else line(g,"return clack_jr_missing(in, %s);",quote(g,field_name(g,&f[i],rules,false)));
        g->indent--; line(g,"}");
    }
    line(g,"return true;");
    if (flat) line(g,"bad: clack_free(rest.data); return false;");
}
/* What a variant holds, read from where `in` is, in a function of its own. */
static Text reads_payload(CG *g,Text t,Item *it,int i) {
    EnumVariant *v=&it->variants[i];
    Text name=fmt(g,"cl_read_in_%s_%d",ident(g,v->name),++g->json_fns),from=fmt(g,"out->u.%s.",ident(g,v->name)),ct=storage(g,t);
    sb_printf(&g->protos,READ_SIG ";\n",name,ct);
    Aside a={.out=g->out,.indent=g->indent,.drops=g->drops,.dead=g->dead,.ending=g->ending};
    g->indent=0; g->drops=NULL; g->dead=g->ending=false;
    aside_begin(g,&a,READ_SIG,name,t);
    line(g,"out->tag = %d;",i);
    for (int k=0;k<v->tuple_count;k++) owned_only(g,v->tuple_types[k],v->span);
    if (v->tuple_count==1) line(g,"return %s;",reads(g,sized(g,v->tuple_types[0]),fmt(g,"%sf0",from)));
    else if (v->tuple_count) {
        Text expected=fmt(g,"tuple variant %s::%s",written(it),v->name);
        line(g,"if (!clack_jr_open(in, '[', %s)) return false;",quote(g,expected));
        for (int k=0;k<v->tuple_count;k++) {
            line(g,"if (!clack_jr_next(in)) return !in->kind && clack_jr_length(in, %d, %s);",k,quote(g,fmt(g,"%s with %d elements",expected,v->tuple_count)));
            line(g,"if (!%s) return false;",reads(g,sized(g,v->tuple_types[k]),fmt(g,"%sf%d",from,k)));
        }
        line(g,"if (clack_jr_next(in)) return clack_jr_long(in);"); line(g,"return !in->kind;");
    } else if (v->struct_field_count)
        reads_fields(g,v->struct_fields,v->struct_field_count,from,field_rules(g,it,v),fmt(g,"struct variant %s::%s",written(it),v->name),SERDE(it,"deny_unknown_fields")!=NULL,false);
    else line(g,"return clack_jr_unit(in, \"unit variant %s::%s\");",written(it),v->name);
    aside_end(g,&a);
    return name;
}
static void reads_enum(CG *g,Text t,Item *it) {
    Text tag=SERDE(it,"tag"),content=SERDE(it,"content"); bool untagged=SERDE(it,"untagged")!=NULL;
    if (untagged) {
        line(g,"ClackString raw;"); line(g,"if (!clack_jr_aside(in, &raw)) return false;");
        for (int i=0;i<it->variant_count;i++) if (!SERDE(&it->variants[i],"skip") && !SERDE(&it->variants[i],"skip_deserializing")) {
            line(g,"{"); g->indent++;
            line(g,"ClackJsonIn part = clack_jr_part(raw);");
            line(g,"bool ok = %s(&part, out);",reads_payload(g,t,it,i)); line(g,"clack_jr_free(&part);"); line(g,"if (ok) return true;");
            drop(g,val(t,"(*out)")); line(g,"*out = (%s){0};",storage(g,t));
            g->indent--; line(g,"}");
        }
        line(g,"return clack_jr_outside(in, clack_str_from_cstr(%s));",quote(g,fmt(g,"data did not match any variant of untagged enum %s",written(it)))); return;
    }
    Text *names=arena_alloc(&g->mem,sizeof(Text)*(size_t)(it->variant_count+1)); int n=0,other=-1;
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        if (SERDE(v,"skip") || SERDE(v,"skip_deserializing")) continue;
        if (SERDE(v,"other")) other=i;
        else names[n++]=variant_name(g,it,v,false);
    }
    line(g,"int which = -1;"); line(g,"ClackString name;");
    if (tag) {
        line(g,"ClackString raw, body = {0}; ClackJsonOut rest = {0};");
        line(g,"if (clack_jr_kind(in) != '{') return clack_jr_unexpected(in, %s);",quote(g,fmt(g,"%s tagged enum %s",content?"adjacently":"internally",written(it))));
        line(g,"if (!clack_jr_aside(in, &raw)) return false;");
        line(g,"if (!clack_jr_tagged(in, raw, %s, %s, &name, &body, &rest)) return false;",quote(g,tag),content?quote(g,content):"NULL");
    } else {
        line(g,"char kind = clack_jr_kind(in);");
        line(g,"if (kind == '\"') { if (!clack_jr_text(in, &name, \"\")) return false; }");
        line(g,"else if (kind != '{') return clack_jr_no_enum(in);");
        line(g,"else if (!clack_jr_open(in, '{', \"\") || !clack_jr_variant(in, &name)) return false;");
    }
    bool first=true;
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        if (SERDE(v,"skip") || SERDE(v,"skip_deserializing") || i==other) continue;
        line(g,"%sif (%s) which = %d;",first?"":"else ",is_named(g,"name",variant_name(g,it,v,false),v->attrs,v->attr_count),i); first=false;
    }
    if (other>=0) line(g,"if (which < 0) which = %d;",other);
    else {
        line(g,"if (which < 0) {"); g->indent++;
        if (tag) line(g,"in->pos = in->key_end;");
        line(g,"clack_jr_unknown(in, \"variant\", name, %s);",quote(g,one_of(g,names,n,"variants")));
        if (tag) line(g,"clack_str_drop(&name); clack_free(rest.data);");
        line(g,"return false;"); g->indent--; line(g,"}");
    }
    if (tag) {
        line(g,"clack_str_drop(&name);"); line(g,"bool ok = false;");
        line(g,"ClackJsonIn part = clack_jr_%s;",content?"here(in, body)":"part((ClackString){rest.data, clack_jw_len(&rest), 0})");
    } else line(g,"if (kind == '{') {"),g->indent++,line(g,"if (!clack_jr_colon(in)) return false;");
    line(g,"switch (which) {"); g->indent++;
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i]; bool unit=!v->tuple_count && !v->struct_field_count;
        if (SERDE(v,"skip") || SERDE(v,"skip_deserializing")) continue;
        if (!tag) line(g,"case %d: if (!%s(in, out)) return false; break;",i,reads_payload(g,t,it,i));
        else if (unit && !content) line(g,"case %d: out->tag = %d; ok = true; break;",i,i);
        else if (content) line(g,"case %d: if (body.data) ok = %s(&part, out); else { ok = %s; out->tag = %d; if (!ok) { clack_jr_missing(&part, %s); part.line = 0; } } break;",i,reads_payload(g,t,it,i),unit?"true":"false",i,quote(g,content));
        else line(g,"case %d: ok = %s(&part, out); break;",i,reads_payload(g,t,it,i));
    }
    g->indent--; line(g,"}");
    if (tag) { line(g,"clack_free(rest.data);"); line(g,"return clack_jr_joined(in, &part, ok, %s);",content?"false":"true"); return; }
    line(g,"return clack_jr_end_of_enum(in);"); g->indent--; line(g,"}");
    line(g,"switch (which) {"); g->indent++;
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        if (v->tuple_count || v->struct_field_count) line(g,"case %d: return clack_jr_error(in, clack_str_from_cstr(\"invalid type: unit variant, expected %s variant\"));",i,
            v->tuple_count==1?"newtype":v->tuple_count?"tuple":"struct");
    }
    g->indent--; line(g,"}");
    line(g,"out->tag = which;"); line(g,"return true;");
}
static Text reader(CG *g,Text t) {
    Aside a; Text name;
    if (!aside(g,&a,&g->readers,t,"read",READ_SIG,&name)) return name;
    Item *it=user_type(g,t);
    aside_begin(g,&a,READ_SIG,name,t);
    if (integer(t)) {
        bool u=uns(t); Text bits=eq(t,"usize") || eq(t,"isize")?"64":t+1;
        if (eq(t,"char")) line(g,"return clack_jr_char(in, out);");
        else if (eq(bits,"128")) {
            line(g,"clack_u128 v;"); line(g,"if (!clack_jr_wide(in, &v, %s, \"%s\")) return false;",u?"false":"true",t); line(g,"*out = (%s)v; return true;",ctype(g,t));
        } else {
            line(g,"%s v;",u?"uint64_t":"int64_t");
            if (u) line(g,"if (!clack_jr_u64(in, &v, UINT%s_MAX, \"%s\")) return false;",bits,t);
            else line(g,"if (!clack_jr_i64(in, &v, INT%s_MIN, INT%s_MAX, \"%s\")) return false;",bits,bits,t);
            line(g,"*out = (%s)v; return true;",ctype(g,t));
        }
    } else if (floating(t)) {
        line(g,"double v;"); line(g,"if (!clack_jr_f64(in, &v, \"%s\")) return false;",t); line(g,"*out = (%s)v; return true;",ctype(g,t));
    } else if (eq(t,"Json")) {
        line(g,"ClackString raw, err = {0};"); line(g,"if (!clack_jr_aside(in, &raw)) return false;");
        line(g,"*out = clack_json_parse(raw, &err);"); line(g,"return *out || clack_jr_error(in, err);");
    } else if (generic(t,"Vec")) {
        Text et=elem(g,t),ec=storage(g,et);
        line(g,"if (!clack_jr_open(in, '[', \"a sequence\")) return false;");
        line(g,"*out = clack_vec_new(sizeof(%s));",ec);
        line(g,"while (clack_jr_next(in)) {"); g->indent++;
        line(g,"%s one = {0};",ec); line(g,"bool ok = %s;",reads(g,et,"one"));
        line(g,"if (out->len < out->cap) ((%s *)out->data)[out->len++] = one; else clack_vec_push_raw(out, &one);",ec);
        line(g,"if (!ok) return false;");
        Text many=arg(g,t,1);
        if (many) {
            Text expected=quote(g,eq(many,"#0")?"an empty array":fmt(g,"an array of length %s",many+1));
            line(g,"if (out->len == %s) { if (clack_jr_next(in)) return clack_jr_long(in); return !in->kind; }",many+1);
            g->indent--; line(g,"}"); line(g,"return !in->kind && (out->len == %s || clack_jr_length(in, out->len, %s));",many+1,expected);
        } else { g->indent--; line(g,"}"); line(g,"return !in->kind;"); }
    } else if (generic(t,"Map")) {
        Text et=elem(g,t),ec=storage(g,et);
        line(g,"if (!clack_jr_open(in, '{', \"a map\")) return false;");
        line(g,"*out = clack_map_new(sizeof(%s));",ec);
        line(g,"for (ClackString key; clack_jr_key(in, &key);) {"); g->indent++;
        line(g,"ClackString own = clack_str_from_len(key.data, key.len);"); line(g,"%s one = {0};",ec);
        line(g,"bool ok = %s;",reads(g,et,"one"));
        line(g,"%s *was = clack_map_get_raw(out, own);",ec);
        line(g,"if (was) {"); g->indent++; drop(g,val(et,"(*was)")); line(g,"*was = one;"); g->indent--; line(g,"} else clack_map_set_raw(out, own, &one);");
        line(g,"clack_str_drop(&own);"); line(g,"if (!ok) return false;");
        g->indent--; line(g,"}"); line(g,"if (in->kind) return false;"); line(g,"clack_map_sort(out);"); line(g,"return true;");
    } else if (option(t)) {
        line(g,"if (clack_jr_null(in)) return true;"); line(g,"if (in->kind) return false;");
        if (text_option(g,t)) { line(g,"if (!%s) { clack_str_there(&out->val, false); return false; }",reads(g,arg(g,t,0),"out->val")); line(g,"clack_str_there(&out->val, true); return true;"); }
        else { line(g,"out->is_some = true;"); line(g,"return %s;",reads(g,arg(g,t,0),"out->val")); }
    } else if (result(t)) {
        line(g,"ClackString key;"); line(g,"if (!clack_jr_open(in, '{', \"enum Result\")) return false;");
        line(g,"if (!clack_jr_variant(in, &key)) return false;");
        line(g,"if (clack_str_eq(key, CLACK_STR(\"Ok\", 2))) { out->is_ok = true; if (!clack_jr_colon(in) || !%s) return false; }",reads(g,arg(g,t,0),"out->ok"));
        line(g,"else if (clack_str_eq(key, CLACK_STR(\"Err\", 3))) { if (!clack_jr_colon(in) || !%s) return false; }",reads(g,arg(g,t,1),"out->err"));
        line(g,"else return clack_jr_unknown(in, \"variant\", key, \"expected `Ok` or `Err`\");"); line(g,"return clack_jr_end_of_enum(in);");
    } else if (generic(t,"Tuple")) {
        int n=0; while (arg(g,t,n)) n++;
        Text expected=quote(g,fmt(g,"a tuple of size %d",n));
        line(g,"if (!clack_jr_open(in, '[', %s)) return false;",expected);
        for (int i=0;i<n;i++) {
            line(g,"if (!clack_jr_next(in)) return !in->kind && clack_jr_length(in, %d, %s);",i,expected);
            line(g,"if (!%s) return false;",reads(g,arg(g,t,i),fmt(g,"out->f%d",i)));
        }
        line(g,"if (clack_jr_next(in)) return clack_jr_long(in);"); line(g,"return !in->kind;");
    } else if (!it) { error(g,g->serde_at,fmt(g,"a value of type %s cannot be read from JSON",t)); line(g,"return false;"); }
    else if (serde_type(it,"Value") || serde_type(it,"Number")) {
        bool value=serde_type(it,"Value"); Text number=serde_name(g,"Number"),to=value?fmt(g,"out->u.%s.f0",ident(g,"Number")):"(*out)";
        line(g,"char kind = clack_jr_kind(in);");
        if (value) {
            line(g,"if (kind == '\"') { out->tag = 3; return clack_jr_str(in, &out->u.%s.f0); }",ident(g,"String"));
            line(g,"if (kind == '[') { out->tag = 4; return %s; }",reads(g,fmt(g,"Vec<%s>",t),fmt(g,"out->u.%s.f0",ident(g,"Array"))));
            line(g,"if (kind == '{') { out->tag = 5; return %s; }",reads(g,fmt(g,"Map<String,%s>",t),fmt(g,"out->u.%s.f0",ident(g,"Object"))));
            line(g,"if (kind == 't') { out->tag = 1; return clack_jr_bool(in, &out->u.%s.f0); }",ident(g,"Bool"));
            line(g,"if (kind == 'n') return clack_jr_null(in);");
        }
        line(g,"if (kind != '0') return clack_jr_unexpected(in, \"%s\");",value?"any valid JSON value":"a JSON number");
        line(g,"uint64_t u = 0; double f = 0;"); line(g,"kind = clack_jr_any_number(in, &u, &f);"); line(g,"if (!kind) return false;");
        if (value) line(g,"out->tag = 2;");
        storage(g,number);
        line(g,"if (kind == 'u') { %s.tag = 0; %s.u.%s.f0 = u; }",to,to,ident(g,"PosInt"));
        line(g,"else if (kind == 'i') { %s.tag = 1; %s.u.%s.f0 = (int64_t)u; }",to,to,ident(g,"NegInt"));
        line(g,"else { %s.tag = 2; %s.u.%s.f0 = f; }",to,to,ident(g,"Float")); line(g,"return true;");
    } else if (!may_serde(g,it,"Deserialize",g->serde_at)) line(g,"return false;");
    else if (it->on_read) reader_by(g,it->on_read,it->name,t);
    else if (it->kind==ITEM_ENUM) reads_enum(g,t,it);
    else {
        int one=-1;
        if (SERDE(it,"transparent") || (it->field_count==1 && tuple_like(it->fields,1)))
            for (int i=0;i<it->field_count && one<0;i++) if (!left_out(g,&it->fields[i],false)) one=i;
        if (one>=0) {
            owned_only(g,it->fields[one].type,it->fields[one].span);
            for (int i=0;i<it->field_count;i++) if (i!=one) defaults(g,type(g,it->fields[i].type),fmt(g,"out->%s",ident(g,it->fields[i].name)),it->span);
            line(g,"return %s;",reads(g,sized(g,it->fields[one].type),fmt(g,"out->%s",ident(g,it->fields[one].name))));
        } else if (it->is_unit) line(g,"return clack_jr_unit(in, \"unit struct %s\");",written(it));
        else {
            Text whole=SERDE(it,"default"); bool tuple=it->no_parts || tuple_like(it->fields,it->field_count);
            if (whole && *whole && it->default_fn) line(g,"*out = %s();",symbol(g,it->default_fn,owner_of(g,it->default_fn)));
            else if (whole) defaults(g,t,"(*out)",it->span);
            reads_fields(g,it->fields,it->field_count,"out->",field_rules(g,it,NULL),fmt(g,"%sstruct %s",tuple?"tuple ":"",written(it)),SERDE(it,"deny_unknown_fields")!=NULL,whole!=NULL);
        }
    }
    aside_end(g,&a);
    return name;
}
/* A C condition that reads one value of type t to a place that is all zeros, and is true when that went well. What a place got before
 * something was wrong stays there, for its owner to release. */
static Text reads(CG *g,Text t,Text place) {
    t=canon(g,t);
    if (string(t)) return fmt(g,"clack_jr_str(in, &%s)",place);
    if (eq(t,"bool")) return fmt(g,"clack_jr_bool(in, &%s)",place);
    if (empty(t)) return "clack_jr_unit(in, \"unit\")";
    if (*t=='&') { error(g,g->serde_at,"a reference cannot be read from JSON: nobody owns what it would refer to"); return "false"; }
    return fmt(g,"%s(in, &%s)",reader(g,t),place);
}

/* ---- serde_json as the program calls it ---- */
/* A new Value with what x has. `failed`: the text that takes what went wrong in an `impl Serialize`; without one, the program stops there. */
static Value to_json_or(CG *g,Value x,Text failed) {
    Text v=serde_name(g,"Value");
    Value got=deref(g,x);
    if (eq(got.type,v)) return x.movable && eq(x.type,v)?x:copy(g,got);
    storage(g,v);
    Value out;
    if (string(got.type)) {
        out=tmp(g,v,fmt(g,"{ .tag = 3, .u.%s.f0 = %s }",ident(g,"String"),x.fixed?fmt(g,"clack_str_clone(%s)",got.code):transfer(g,copy(g,val("String",got.code))).code));
        return out;
    }
    if (eq(got.type,"bool")) return tmp(g,v,fmt(g,"{ .tag = 1, .u.%s.f0 = %s }",ident(g,"Bool"),got.code));
    if (integer(got.type) && !eq(got.type,"char") && !wide(got.type)) {
        Text n=ident(g,"Number"),plus=ident(g,"PosInt"),minus=ident(g,"NegInt");
        if (uns(got.type)) return tmp(g,v,fmt(g,"{ .tag = 2, .u.%s.f0 = { .tag = 0, .u.%s.f0 = %s } }",n,plus,got.code));
        out=tmp(g,v,fmt(g,"{ .tag = 2 }"));
        Text i=fresh(g); line(g,"int64_t %s = %s;",i,got.code);
        line(g,"if (%s < 0) { %s.u.%s.f0.tag = 1; %s.u.%s.f0.u.%s.f0 = %s; } else %s.u.%s.f0.u.%s.f0 = (uint64_t)%s;",i,out.code,n,out.code,n,minus,i,out.code,n,plus,i);
        return out;
    }
    out=tmp(g,v,NULL);
    line(g,"{"); g->indent++;
    line(g,"ClackJsonOut text = {.wide = true}, *o = &text;");
    writes(g,got.type,got.code);
    if (failed) { line(g,"%s = text.error;",failed); line(g,"if (!%s.data) {",failed); g->indent++; }
    else line(g,"clack_assert_cond(!text.error.data, \"a value that JSON cannot hold\", %s);",loc(g,NULL));
    line(g,"ClackJsonIn part = clack_jr_part((ClackString){text.data, clack_jw_len(&text), 0}), *in = &part;");
    line(g,"clack_assert_cond(%s, \"a value that JSON cannot hold\", %s);",reads(g,v,out.code),loc(g,NULL));
    line(g,"clack_jr_free(in);");
    if (failed) { g->indent--; line(g,"}"); }
    line(g,"clack_free(text.data);");
    g->indent--; line(g,"}");
    return out;
}
static Value to_json(CG *g,Value x) { return to_json_or(g,x,NULL); }
static Value json_object(CG *g,Expr *e) {
    Text v=serde_name(g,"Value");
    storage(g,v);
    Value all=tmp(g,v,fmt(g,"{ .tag = 5, .u.%s.f0 = clack_map_new(sizeof(%s)) }",ident(g,"Object"),storage(g,v)));
    Text map=fmt(g,"%s.u.%s.f0",all.code,ident(g,"Object"));
    line(g,"%s.sorted = true;",map);
    for (int i=0;i+1<e->arg_count;i+=2) {
        Drop *mark=g->drops;
        line(g,"{"); g->indent++;
        Value k=deref(g,reading(g,e->args[i],"String",true)),x=to_json(g,reading(g,e->args[i+1],NULL,true));
        if (!string(k.type)) error(g,e->args[i]->span,"the key of a JSON object is text");
        x=transfer(g,x);
        Text was=fresh(g);
        line(g,"%s *%s = clack_map_get_raw(&%s, %s);",storage(g,v),was,map,k.code);
        line(g,"if (%s) {",was); g->indent++; drop(g,val(v,fmt(g,"(*%s)",was))); line(g,"*%s = %s;",was,x.code); g->indent--;
        line(g,"} else clack_map_set_raw(&%s, %s, &%s);",map,k.code,x.code);
        leave(g,mark); g->indent--; line(g,"}");
    }
    return all;
}
static Value json_array(CG *g,Expr *e) {
    Text v=serde_name(g,"Value");
    Value all=tmp(g,v,fmt(g,"{ .tag = 4, .u.%s.f0 = clack_vec_new(sizeof(%s)) }",ident(g,"Array"),storage(g,v)));
    for (int i=0;i<e->arg_count;i++) {
        Drop *mark=g->drops;
        line(g,"{"); g->indent++;
        Value x=transfer(g,to_json(g,reading(g,e->args[i],NULL,true)));
        line(g,"clack_vec_push_raw(&%s.u.%s.f0, &%s);",all.code,ident(g,"Array"),x.code);
        leave(g,mark); g->indent--; line(g,"}");
    }
    return all;
}
static Text json_helper(CG *g,Text what);
static Value serde_call(CG *g,Expr *e,Text n,Text expected) {
    Span was=g->serde_at; g->serde_at=e->span; g->needs_rt=true;
    Text fail=serde_name(g,"Error"),v=serde_name(g,"Value");
    Value r=unit();
    if (eq(n,"object__")) r=json_object(g,e);
    else if (eq(n,"array__")) r=json_array(g,e);
    else if (eq(n,"taken__")) {
        Value x=deref(g,expr(g,e->args[0],NULL));
        r=tmp(g,v,x.code); zero(g,x);
    } else if (starts(n,"pointer")) {
        Value x=deref(g,expr(g,e->args[0],NULL)),path=reading(g,e->args[1],"String",true);
        r=tmp(g,fmt(g,"Option<&%s>",v),fmt(g,"{ .val = %s(&%s, %s) }",json_helper(g,"pointer"),x.code,path.code));
        line(g,"%s.is_some = %s.val != NULL;",r.code,r.code);
    } else if (eq(n,"null__")) { storage(g,v); r=tmp(g,v,NULL); }
    else if (eq(n,"value__")) r=to_json(g,reading(g,e->args[0],NULL,true));
    else if (eq(n,"to_value")) {
        Text failed=fresh(g); line(g,"ClackString %s = {0};",failed);
        Value x=transfer(g,to_json_or(g,reading(g,e->args[0],NULL,true),failed));
        r=tmp(g,fmt(g,"Result<%s,%s>",v,fail),fmt(g,"{ .is_ok = !%s.data, .ok = %s }",failed,x.code));
        line(g,"if (%s.data) %s.err = (%s){ .%s = %s, .%s = 'd' };",failed,r.code,storage(g,fail),ident(g,"message"),failed,ident(g,"kind"));
    } else if (eq(n,"put__") || eq(n,"part__") || eq(n,"begin__") || eq(n,"end__")) {
        Value at=reading(g,e->args[0],"usize",true),x=deref(g,reading(g,e->args[1],eq(n,"put__")?NULL:eq(n,"part__")?"String":"bool",true)),y=unit();
        if (eq(n,"part__")) y=deref(g,reading(g,e->args[2],NULL,true));
        r=tmp(g,fmt(g,"Result<(),%s>",fail),NULL);
        line(g,"{"); g->indent++;
        line(g,"ClackJsonOut *o = (ClackJsonOut *)(uintptr_t)%s;",at.code);
        if (eq(n,"put__")) writes(g,x.type,x.code);
        else if (eq(n,"part__")) { line(g,"if (%s.len) clack_jw_key(o, %s); else clack_jw_item(o);",x.code,x.code); writes(g,y.type,y.code); }
        else if (eq(n,"begin__")) line(g,"clack_jw_open(o, %s ? '[' : '{');",x.code);
        else line(g,"clack_jw_close(o, %s ? ']' : '}');",x.code);
        line(g,"%s.is_ok = true;",r.code);
        g->indent--; line(g,"}");
    } else if (eq(n,"read__")) {
        Text t=canon(g,type(g,e->made));
        Value at=reading(g,e->args[0],"usize",true);
        r=tmp(g,fmt(g,"Result<%s,%s>",t,fail),NULL);
        line(g,"{"); g->indent++;
        line(g,"ClackJsonIn *in = (ClackJsonIn *)(uintptr_t)%s;",at.code);
        line(g,"if (%s) %s.is_ok = true;",reads(g,e->made?sized(g,e->made):t,fmt(g,"%s.ok",r.code)),r.code);
        line(g,"else {"); g->indent++;
        drop(g,val(t,fmt(g,"%s.ok",r.code)));
        line(g,"%s.ok = (%s){0};",r.code,storage(g,t));
        line(g,"ClackString plain = clack_str_clone(in->error);");  /* the function around it may give this error back */
        line(g,"%s.err = (%s){ .%s = clack_jr_said(in), .%s = in->line, .%s = in->column, .%s = in->kind };",r.code,storage(g,fail),ident(g,"message"),ident(g,"at_line"),ident(g,"at_column"),ident(g,"kind"));
        line(g,"in->error = plain;");
        g->indent--; line(g,"}");
        g->indent--; line(g,"}");
    } else if (starts(n,"to_")) {
        Value x=deref(g,reading(g,e->args[0],NULL,true));
        bool bytes=starts(n,"to_vec");
        r=tmp(g,fmt(g,"Result<%s,%s>",bytes?"Vec<u8>":"String",fail),NULL);
        line(g,"{"); g->indent++;
        line(g,"ClackJsonOut text = {.pretty = %s}, *o = &text;",strstr(n,"pretty")?"true":"false");
        writes(g,x.type,x.code);
        line(g,"if (o->error.data) { %s.err = (%s){ .%s = o->error, .%s = 'd' }; clack_free(text.data); }",r.code,storage(g,fail),ident(g,"message"),ident(g,"kind"));
        line(g,"else {"); g->indent++;
        line(g,"%s.is_ok = true;",r.code);
        if (bytes) line(g,"%s.ok = (ClackVec){(uint8_t *)text.data, clack_jw_len(&text), (size_t)(text.end - text.data), 1};",r.code);
        else line(g,"%s.ok = clack_jw_done(o);",r.code);
        g->indent--; line(g,"}");
        g->indent--; line(g,"}");
    } else {  /* from_str, from_slice, from_value */
        owned_only(g,e->made,e->span);
        Text t=e->made?type(g,e->made):result(expected)?arg(g,expected,0):NULL;
        if (!known(t) || strchr(t,'$') || unsaid(t)) {
            error(g,e->span,fmt(g,"it is not known here what serde_json::%s has to make: say the type, as in `let x: T = ..` or `serde_json::%s::<T>(..)`",n,n));
            t="i64";
        }
        t=canon(g,t);
        bool from_value=eq(n,"from_value");
        Value x=deref(g,reading(g,e->args[0],NULL,true));
        r=tmp(g,fmt(g,"Result<%s,%s>",t,fail),NULL);
        if (from_value && eq(t,v)) { line(g,"%s.is_ok = true; %s.ok = %s;",r.code,r.code,transfer(g,copy(g,x)).code); g->serde_at=was; return r; }
        line(g,"{"); g->indent++;
        if (from_value) {
            line(g,"ClackJsonOut text = {.wide = true}, *o = &text;"); writes(g,x.type,x.code);
            line(g,"ClackJsonIn reader = clack_jr_part((ClackString){text.data, clack_jw_len(&text), 0}), *in = &reader;");
        } else {
            bool bytes=generic(x.type,"Vec");
            line(g,"ClackJsonIn reader = {.s = (const char *)%s.data, .n = %s.len}, *in = &reader;",x.code,x.code);
            if (!bytes && !string(x.type)) error(g,e->args[0]->span,fmt(g,"serde_json::%s reads text or bytes, found %s",n,x.type));
        }
        line(g,"if (%s && clack_jr_end(in)) %s.is_ok = true;",reads(g,e->made?sized(g,e->made):t,fmt(g,"%s.ok",r.code)),r.code);
        line(g,"else {"); g->indent++;
        drop(g,val(t,fmt(g,"%s.ok",r.code)));
        line(g,"%s.ok = (%s){0};",r.code,storage(g,t));
        line(g,"%s.err = (%s){ .%s = clack_jr_said(in), .%s = in->line, .%s = in->column, .%s = in->kind };",r.code,storage(g,fail),ident(g,"message"),ident(g,"at_line"),ident(g,"at_column"),ident(g,"kind"));
        g->indent--; line(g,"}");
        line(g,"clack_jr_free(in);%s",from_value?" clack_free(text.data);":"");
        g->indent--; line(g,"}");
    }
    g->serde_at=was;
    return r;
}
/* `value["key"]` and `value[0]`: null where there is nothing. With `make` the place that is written to, which a key makes. */
static Text json_place(CG *g,Text v,Text place,Value index,bool make,Expr *e) {
    static Text const sig="static %s *%s(%s *v, %s, const char *file, int line)";
    bool key=string(index.type);
    if (!key && !integer(index.type)) { error(g,e->span,fmt(g,"a JSON value is indexed by text or by a number, found %s",index.type)); return place; }
    Text name=fmt(g,"cl_json_%s%s",key?"key":"item",make?"_make":""),ct=storage(g,v);
    bool there=false;
    for (Glue *p=g->shows;p;p=p->next) there|=eq(p->name,name);
    if (!there) {
        Glue *p=arena_alloc(&g->mem,sizeof *p); *p=(Glue){name,name,false,g->shows}; g->shows=p;
        Text head=fmt(g,sig,ct,name,ct,key?"ClackString k":"size_t k");
        Text object=ident(g,"Object"),array=ident(g,"Array");
        sb_printf(&g->protos,"%s;\n",head);
        StrBuf b={0};
        sb_printf(&b,"%s {\n",head);
        if (!make) sb_printf(&b,"    static %s none;\n    (void)file; (void)line;\n",ct);
        if (key && make) sb_printf(&b,"    if (!v->tag) { v->tag = 5; v->u.%s.f0 = clack_map_new(sizeof(%s)); v->u.%s.f0.sorted = true; }\n"
            "    clack_assert_cond(v->tag == 5, \"cannot access key in a JSON value that is no object\", file, line);\n"
            "    %s *p = clack_map_get_raw(&v->u.%s.f0, k);\n    if (p) return p;\n    %s none = {0};\n    clack_map_set_raw(&v->u.%s.f0, k, &none);\n"
            "    return clack_map_get_raw(&v->u.%s.f0, k);\n",object,ct,object,ct,object,ct,object,object);
        else if (key) sb_printf(&b,"    %s *p = v->tag == 5 ? clack_map_get_raw(&v->u.%s.f0, k) : NULL;\n    return p ? p : &none;\n",ct,object);
        else if (make) sb_printf(&b,"    clack_assert_cond(v->tag == 4, \"cannot access index of a JSON value that is no array\", file, line);\n"
            "    return (%s *)v->u.%s.f0.data + clack_bounds_check(k, v->u.%s.f0.len, file, line);\n",ct,array,array);
        else sb_printf(&b,"    return v->tag == 4 && k < v->u.%s.f0.len ? (%s *)v->u.%s.f0.data + k : &none;\n",array,ct,array);
        sb_push_str(&b,"}\n\n");
        sb_push_str(&g->helpers,b.data); sb_free(&b);
    }
    return fmt(g,"(*%s(&%s, %s, %s))",name,place,index.code,loc(g,e));
}
/* `value == "text"`, `value == 5`, `value == true` */
static Text json_equals(CG *g,Text v,Text x,Value to) {
    Text number=fmt(g,"%s.u.%s.f0",x,ident(g,"Number"));
    storage(g,v);
    if (string(to.type)) return fmt(g,"(%s.tag == 3 && clack_str_eq(%s.u.%s.f0, %s))",x,x,ident(g,"String"),to.code);
    if (eq(to.type,"bool")) return fmt(g,"(%s.tag == 1 && %s.u.%s.f0 == %s)",x,x,ident(g,"Bool"),to.code);
    if (floating(to.type)) return fmt(g,"(%s.tag == 2 && (%s.tag == 2 ? %s.u.%s.f0 : %s.tag == 1 ? (double)%s.u.%s.f0 : (double)%s.u.%s.f0) == %s)",
        x,number,number,ident(g,"Float"),number,number,ident(g,"NegInt"),number,ident(g,"PosInt"),to.code);
    if (uns(to.type)) return fmt(g,"(%s.tag == 2 && %s.tag == 0 && %s.u.%s.f0 == %s)",x,number,number,ident(g,"PosInt"),to.code);
    return fmt(g,"(%s.tag == 2 && (%s < 0 ? %s.tag == 1 && %s.u.%s.f0 == %s : %s.tag == 0 && %s.u.%s.f0 == (uint64_t)%s))",
        x,to.code,number,number,ident(g,"NegInt"),to.code,number,number,ident(g,"PosInt"),to.code);
}
static Value json_index(CG *g,Expr *e,Value x,Expr *store_rhs,TokenKind store_op) {
    Text v=x.type,at=x.code;
    Value k=reading(g,e->rhs,e->rhs->kind==EXPR_INT?"usize":NULL,!store_rhs);
    if (!store_rhs) {
        Text to=fresh(g);
        line(g,"%s *%s = &%s;",storage(g,v),to,json_place(g,v,at,k,e->makes,e));
        return owned_by(x,val(v,fmt(g,"(*%s)",to)));
    }
    if (store_op!=TOK_EQ) { error(g,e->span,"only `=` puts something into a JSON value"); return unit(); }
    Value b=transfer(g,to_json(g,reading(g,store_rhs,v,true)));
    Text p=fresh(g);
    line(g,"%s *%s = &%s;",storage(g,v),p,json_place(g,v,at,k,true,e));
    Value slot=val(v,fmt(g,"(*%s)",p));
    drop(g,slot); line(g,"%s = %s;",slot.code,b.code);
    return unit();
}
/* Functions for Value as a whole: it holds itself, and none of these can be written out where it is used. */
static Text json_helper(CG *g,Text what) {
    Text v=serde_name(g,"Value"),name=fmt(g,"cl_json_%s",what),ct=storage(g,v);
    for (Glue *p=g->shows;p;p=p->next) if (eq(p->name,name)) return name;
    Glue *p=arena_alloc(&g->mem,sizeof *p); *p=(Glue){name,name,false,g->shows}; g->shows=p;
    Text number=fmt(g,"u.%s.f0",ident(g,"Number")),list=fmt(g,"u.%s.f0",ident(g,"Array")),map=fmt(g,"u.%s.f0",ident(g,"Object")),str=fmt(g,"u.%s.f0",ident(g,"String")),yes=fmt(g,"u.%s.f0",ident(g,"Bool"));
    StrBuf b={0};
    if (eq(what,"equal")) {
        Text head=fmt(g,"static bool %s(const %s *a, const %s *b)",name,ct,ct);
        sb_printf(&g->protos,"%s;\n",head);
        sb_printf(&b,"%s {\n    if (a->tag != b->tag) return false;\n    switch (a->tag) {\n    case 1: return a->%s == b->%s;\n    case 2:\n        if (a->%s.tag != b->%s.tag) return false;\n",head,yes,yes,number,number);
        static Text const kinds[]={"PosInt","NegInt","Float"};
        for (int i=0;i<3;i++) sb_printf(&b,"        if (a->%s.tag == %d) return a->%s.u.%s.f0 == b->%s.u.%s.f0;\n",number,i,number,ident(g,kinds[i]),number,ident(g,kinds[i]));
        sb_printf(&b,"        return false;\n    case 3: return clack_str_eq(a->%s, b->%s);\n",str,str);
        sb_printf(&b,"    case 4:\n        if (a->%s.len != b->%s.len) return false;\n        for (size_t i = 0; i < a->%s.len; ++i)\n"
            "            if (!%s((const %s *)a->%s.data + i, (const %s *)b->%s.data + i)) return false;\n        return true;\n",list,list,list,name,ct,list,ct,list);
        sb_printf(&b,"    case 5:\n        if (a->%s.len != b->%s.len) return false;\n        for (size_t i = 0; i < a->%s.used; ++i) {\n"
            "            const ClackMapEntry *x = clack_map_entry(&a->%s, i);\n            if (!x->key.data) continue;\n"
            "            const %s *y = clack_map_get_raw((ClackMap *)(uintptr_t)&b->%s, x->key);\n            if (!y || !%s(CLACK_MAP_VAL(x, %s), y)) return false;\n        }\n"
            "        return true;\n    default: return true;\n    }\n}\n\n",map,map,map,map,ct,map,name,ct);
    } else if (eq(what,"pointer")) {
        Text head=fmt(g,"static %s *%s(%s *v, ClackString path)",ct,name,ct);
        sb_printf(&g->protos,"%s;\n",head);
        sb_printf(&b,"%s {\n    if (path.len && path.data[0] != '/') return NULL;\n    while (v && path.len) {\n        size_t at;\n"
            "        ClackString key = clack_json_step(&path, &at);\n        if (v->tag == 5) v = clack_map_get_raw(&v->%s, key);\n"
            "        else v = v->tag == 4 && at < v->%s.len ? (%s *)v->%s.data + at : NULL;\n        clack_str_drop(&key);\n    }\n    return v;\n}\n\n",head,map,list,ct,list);
    } else {  /* `{:?}` */
        Text head=fmt(g,"static void %s(ClackString *out, const %s *v)",name,ct),as_json=writer(g,v);
        sb_printf(&g->protos,"%s;\n",head);
        sb_printf(&b,"%s {\n    ClackString s = {0};\n    switch (v->tag) {\n    case 1: s = clack_str_from_cstr(v->%s ? \"Bool(true)\" : \"Bool(false)\"); break;\n",head,yes);
        sb_printf(&b,"    case 2: { ClackJsonOut text = {0}; %s(&text, v); s = clack_str_fmt(\"Number(%%.*s)\", (int)clack_jw_len(&text), text.data); clack_free(text.data); break; }\n",as_json);
        sb_printf(&b,"    case 3: { ClackString q = clack_str_quoted(v->%s); s = clack_str_fmt(\"String(%%s)\", q.data); clack_str_drop(&q); break; }\n",str);
        sb_printf(&b,"    case 4:\n        clack_str_push_str(out, CLACK_STR(\"Array [\", 7));\n        for (size_t i = 0; i < v->%s.len; ++i) {\n"
            "            if (i) clack_str_push_str(out, CLACK_STR(\", \", 2));\n            %s(out, (const %s *)v->%s.data + i);\n        }\n"
            "        clack_str_push_str(out, CLACK_STR(\"]\", 1)); return;\n",list,name,ct,list);
        sb_printf(&b,"    case 5: {\n        clack_str_push_str(out, CLACK_STR(\"Object {\", 8));\n        ClackMapEntry **all = clack_jw_sorted(&v->%s);\n"
            "        for (size_t i = 0; i < v->%s.len; ++i) {\n            if (i) clack_str_push_str(out, CLACK_STR(\", \", 2));\n"
            "            ClackString q = clack_str_quoted(all[i]->key);\n            clack_str_push_str(out, q); clack_str_drop(&q);\n            clack_str_push_str(out, CLACK_STR(\": \", 2));\n"
            "            %s(out, CLACK_MAP_VAL(all[i], %s));\n        }\n        clack_free(all);\n        clack_str_push_str(out, CLACK_STR(\"}\", 1)); return;\n    }\n"
            "    default: s = clack_str_from_cstr(\"Null\");\n    }\n    clack_str_push_str(out, s); clack_str_drop(&s);\n}\n\n",map,map,name,ct);
    }
    sb_push_str(&g->helpers,b.data); sb_free(&b);
    return name;
}
/* A comparison in which one side is a Value. NULL for all others. */
static Text json_equal(CG *g,Value a,Value b) {
    if (!serde_type(user_type(g,a.type),"Value")) { if (!serde_type(user_type(g,b.type),"Value")) return NULL; Value c=a; a=b; b=c; }
    b=deref(g,b);
    if (eq(a.type,b.type)) return fmt(g,"%s(&%s, &%s)",json_helper(g,"equal"),a.code,b.code);
    return string(b.type) || eq(b.type,"bool") || floating(b.type) || integer(b.type)?json_equals(g,a.type,a.code,b):NULL;
}
/* Text of what serde_json has types for: `{}` of a Value is its JSON, and `{:#}` that on several lines. */
static bool json_shown(CG *g,Value x,Text spec,Value *out) {
    Item *it=user_type(g,x.type);
    bool value=serde_type(it,"Value"),debug=spec && strchr(spec,'?'),open=spec && strchr(spec,'#');
    if (!value && !serde_type(it,"Error") && !serde_type(it,"Number")) return false;
    if (value && debug) { *out=tmp(g,"String",NULL); line(g,"%s(&%s, &%s);",json_helper(g,"debug"),out->code,x.code); return true; }
    if (serde_type(it,"Error")) {
        Text m=fmt(g,"%s.%s",x.code,ident(g,"message"));
        if (!debug) { *out=val("String",m); return true; }
        Value q=tmp(g,"String",fmt(g,"clack_str_quoted(%s)",m));
        *out=tmp(g,"String",fmt(g,"clack_str_fmt(\"Error(%%s, line: %%zu, column: %%zu)\", %s.data, %s.%s, %s.%s)",q.code,x.code,ident(g,"at_line"),x.code,ident(g,"at_column")));
        return true;
    }
    *out=tmp(g,"String",NULL);
    line(g,"{"); g->indent++;
    line(g,"ClackJsonOut text = {.pretty = %s}, *o = &text;",open?"true":"false");
    writes(g,x.type,x.code);
    line(g,"%s = clack_jw_done(o);",out->code);
    g->indent--; line(g,"}");
    return true;
}
