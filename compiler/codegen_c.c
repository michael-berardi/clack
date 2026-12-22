/* Clack stage 0: portable C11 backend. Apache-2.0 */
#include "clack.h"
#include <ctype.h>
#include <stdarg.h>
#include <math.h>

/* Expressions lower to a sequence of full C statements and a side-effect-free
 * value. This is important for ? and for C's unspecified argument ordering.
 * Types here are canonical Clack spellings, not their (often erased) C types. */
typedef const char *Text;
/* Only an anonymous owner may be moved implicitly. Names, projections and
 * C argument snapshots are borrows unless explicitly promoted to owners. */
/* `given` marks an option or result of the library that stands for the plain value in it. */
typedef struct { Text type, code; bool movable, given; } Value;
typedef struct Drop {
    Value value;
    struct Drop *next;
} Drop;
typedef struct Glue {
    Text type, name;
    bool clone;
    struct Glue *next;
} Glue;
typedef struct Binding {
    Text name;
    Value val;
    struct Binding *next;
} Binding;
typedef struct Def {
    Text type, name;
    bool complete, busy;
    size_t at;  /* where in the types it was completed */
    struct Def *next;
} Def;
/* A type the program leaves open, found out from how the value is used; see open_type(). */
typedef struct Open {
    const void *at;  /* the expression or the written type it belongs to, and which part of that */
    int part, id;
    Text type, otherwise;
    struct Open *next;
} Open;
typedef struct {
    Arena mem;
    const SemaProgram *p;
    const MirProgram *mir;
    const SourceSet *ss;
    const CodegenOpts *opt;
    DiagList *diags;
    StrBuf forwards, types, protos, helpers, body;
    Glue *glue;
    Drop *drops, *loop_mark, *return_mark;
    StrBuf *out;
    Def *defs;
    Binding *vars, *params, *old;
    Item *fn;
    const MirFunc *cur_mir;
    /* O(1) per-function proof index keyed by AST Expr* */
    struct ProofEntry { const Expr *expr; MirOp op; TokenKind bin; Text type; bool ok, u32_div; } *proof_tab;
    size_t proof_cap;
    Text owner, ret;
    int indent, serial, eq_depth;
    bool header, needs_rt, failed, has_return;
    Open *open;
    bool learnt;
    bool cast;  /* `as` cuts off, everything else keeps a number whole */
    bool lent;  /* the pattern at hand is matched against something lent with `&mut`: its names are references into that */
} CG;

static bool eq(Text a, Text b) { return a && b && !strcmp(a,b); }
static bool starts(Text a, Text b) { return a && !strncmp(a,b,strlen(b)); }
static Text last(Text name) {
    Text s = name ? strrchr(name, ':') : NULL;
    return s ? s+1 : (name ? name : "");
}
static Value val(Text t, Text x) { return (Value){t,x,false,false}; }
static Value unit(void) { return val("()", "0"); }
static bool empty(Text t) { return eq(t,"()") || eq(t,"void"); }
static bool floating(Text t) { return eq(t,"f32") || eq(t,"f64"); }
static bool string(Text t) { return eq(t,"String") || eq(t,"str") || eq(t,"&str"); }
static bool uns(Text t) { return t && (t[0]=='u' || eq(t,"char")); }
static bool integer(Text t) {
    return t && (((*t=='u' || *t=='i') && (isdigit((unsigned char)t[1]) || eq(t+1,"size"))) || eq(t,"char"));
}
static bool generic(Text t, Text base) { return starts(t,base) && t[strlen(base)]=='<'; }
static bool option(Text t) { return generic(t,"Option"); }
static bool result(Text t) { return generic(t,"Result"); }
static bool known(Text t) {
    return t && *t && !eq(t,"_") && !eq(t,"unknown") && !eq(t,"?") && !eq(t,"<unknown>") && !eq(t,"!");
}
static void error(CG *g, Span sp, Text msg) {
    g->failed = true;
    if (g->diags) diag_add(g->diags,DIAG_ERROR,"CL6001",sp,msg,NULL);
}
static Text vfmt(CG *g, Text fmt, va_list args) {
    va_list copy;
    va_copy(copy,args);
    int n=vsnprintf(NULL,0,fmt,copy);
    va_end(copy);
    if (n<0) { error(g,(Span){0},"C output formatting failed"); return ""; }
    char *s=arena_alloc(&g->mem,(size_t)n+1);
    vsnprintf(s,(size_t)n+1,fmt,args);
    return s;
}
#if defined(__GNUC__) || defined(__clang__)
#define PRINTF_LIKE(n,m) __attribute__((format(printf,n,m)))
#else
#define PRINTF_LIKE(n,m)
#endif
static Text fmt(CG *g, Text format, ...) PRINTF_LIKE(2,3);
static Text fmt(CG *g, Text format, ...) {
    va_list args;
    va_start(args,format);
    Text v=vfmt(g,format,args);
    va_end(args);
    return v;
}
static void line(CG *g, Text format, ...) PRINTF_LIKE(2,3);
static void line(CG *g, Text format, ...) {
    va_list args;
    va_start(args,format);
    for (int i=0;i<g->indent;i++) sb_push_str(g->out,"    ");
    sb_push_str(g->out,vfmt(g,format,args));
    va_end(args);
    sb_push_char(g->out,'\n');
}
static Text save(CG *g, StrBuf *s) {
    Text v=arena_strndup(&g->mem,s->data?s->data:"",s->len);
    sb_free(s);
    return v;
}
static Text quote_n(CG *g, Text text, size_t len) {
    StrBuf s={0};
    sb_push_char(&s,'"');
    for (size_t i=0;i<len;i++) {
        unsigned char ch=(unsigned char)text[i];
        if (ch=='"' || ch=='\\' || ch=='?') sb_printf(&s,"\\%c",ch);
        else if (ch=='\n') sb_push_str(&s,"\\n");
        else if (ch<32 || ch>126) sb_printf(&s,"\\%03o",(unsigned)ch);
        else sb_push_char(&s,(char)ch);
    }
    sb_push_char(&s,'"');
    return save(g,&s);
}
static Text quote(CG *g, Text text) { return quote_n(g,text,text?strlen(text):0); }
static Text last_part(Text path) { for (Text p=path;*p;p++) if (*p=='/' || *p=='\\') path=p+1; return path; }
static Text file(CG *g, Span s) {
    if (g->ss && s.file_id>=0 && s.file_id<g->ss->count && g->ss->files[s.file_id].path) {
        Text path=g->ss->files[s.file_id].path,root=g->opt->source_root;
        bool absolute=*path=='/' || *path=='\\' || (*path && path[1]==':');
        if (!root || !absolute) return path;
        size_t n=strlen(root); while (n && (root[n-1]=='/' || root[n-1]=='\\')) n--;
        return !strncmp(path,root,n) && (path[n]=='/' || path[n]=='\\')?path+n+1:last_part(path);
    }
    return "<clack>";
}
static Text loc(CG *g, Expr *e) {
    Span s=e?e->span:(Span){0};
    return fmt(g,"%s, %u",quote(g,file(g,s)),(unsigned)s.line);
}
static void directive(CG *g, Span s) {
    if (g->opt->emit_line_directives && s.line)
        sb_printf(g->out,"#line %u %s\n",(unsigned)s.line,quote(g,file(g,s)));
}
static size_t proof_hash(const Expr *e, MirOp op) {
    uintptr_t h = (uintptr_t)e ^ ((uintptr_t)op * 2654435761u);
    h ^= h >> 16; h *= 0x45d9f3bu; h ^= h >> 16;
    return (size_t)h;
}
static void index_proofs(CG *g, Item *fn) {
    g->cur_mir = NULL;
    g->proof_tab = NULL;
    g->proof_cap = 0;
    if (!g->mir || !fn) return;
    const MirFunc *mf = NULL;
    for (int i = 0; i < g->mir->func_count; i++) {
        if (g->mir->funcs[i].ast_item == fn) { mf = &g->mir->funcs[i]; break; }
    }
    if (!mf) return;
    g->cur_mir = mf;
    size_t total = 0;
    for (int b = 0; b < mf->block_count; b++) total += (size_t)mf->blocks[b].inst_count;
    size_t cap = 32;
    while (cap < total * 2 + 16) cap <<= 1;
    struct ProofEntry *tab = arena_alloc(&g->mem, cap * sizeof(*tab));
    memset(tab, 0, cap * sizeof(*tab));
    size_t mask = cap - 1;
    for (int b = 0; b < mf->block_count; b++) {
        MirBlock *block = &mf->blocks[b];
        for (int j = 0; j < block->inst_count; j++) {
            MirInst *mi = &block->insts[j];
            if (!mi->expr_ref) continue;
            size_t pos = proof_hash(mi->expr_ref, mi->op) & mask;
            while (tab[pos].expr && (tab[pos].expr != mi->expr_ref || tab[pos].op != mi->op))
                pos = (pos + 1) & mask;
            if (!tab[pos].expr) {
                bool valid_bin = true;
                Text tname = mi->dst >= 0 ? mf->locals[mi->dst].type_name : NULL;
                if (mi->op == MIR_BINOP) {
                    Expr *e = mi->expr_ref;
                    valid_bin = mi->span.file_id == e->span.file_id &&
                                mi->span.start == e->span.start && mi->span.end == e->span.end &&
                                mi->dst >= 0;
                }
                tab[pos] = (struct ProofEntry){
                    mi->expr_ref, mi->op, mi->bin_op, tname,
                    valid_bin && mi->proved_safe, mi->proved_u32_div
                };
            } else {
                Text tname = mi->dst >= 0 ? mf->locals[mi->dst].type_name : NULL;
                if (mi->op == MIR_BINOP && (tab[pos].bin != mi->bin_op || !eq(tab[pos].type, tname)))
                    tab[pos].ok = false;
                tab[pos].ok &= mi->proved_safe;
                tab[pos].u32_div &= mi->proved_u32_div;
            }
        }
    }
    g->proof_tab = tab;
    g->proof_cap = cap;
}
static bool proved(CG *g, Expr *e, MirOp op, TokenKind bin, Text type, bool *u32_div) {
    if (!g->proof_tab || !e) return false;
    size_t mask = g->proof_cap - 1;
    size_t pos = proof_hash(e, op) & mask;
    while (g->proof_tab[pos].expr) {
        struct ProofEntry *pe = &g->proof_tab[pos];
        if (pe->expr == e && pe->op == op) {
            if (op == MIR_BINOP && (pe->bin != bin || !eq(pe->type, type))) return false;
            if (u32_div) *u32_div = pe->u32_div;
            return pe->ok;
        }
        pos = (pos + 1) & mask;
    }
    return false;
}
static bool safe(CG *g, Expr *e, MirOp op) {
    return proved(g,e,op,TOK_EOF,NULL,NULL);
}
static Text path(CG *g, Expr *e) {
    if (!e) return "";
    if (!e->path_len || !e->path_segs) return e->str_val?e->str_val:"";
    Text s=e->path_segs[0];
    for (int i=1;i<e->path_len;i++) s=fmt(g,"%s::%s",s,e->path_segs[i]);
    return s;
}
static Text ident(CG *g, Text s) {
    static Text const reserved[]={"auto","break","case","char","const","continue","default","do","double","else","enum","extern","float","for","goto","if","inline","int","long","register","restrict","return","short","signed","sizeof","static","struct","switch","typedef","union","unsigned","void","volatile","while","bool","true","false","NULL","EOF","NAN","INFINITY","stdout","stderr","stdin","_Bool","_Complex","_Atomic","_Alignas","_Alignof","_Generic","_Noreturn","_Static_assert","_Thread_local","_Imaginary",NULL};
    if (!s || !*s) return "clack_anon";
    for (int i=0;reserved[i];i++) if (eq(s,reserved[i])) return fmt(g,"cl_%s",s);
    StrBuf b={0};
    if (isdigit((unsigned char)*s)) sb_push_str(&b,"f");
    for (;*s;s++) {
        unsigned char c=(unsigned char)*s;
        if (isalnum(c) || c=='_') sb_push_char(&b,(char)c);
        else sb_printf(&b,"_%02x",(unsigned)c);
    }
    return save(g,&b);
}
static Text fresh(CG *g) { return fmt(g,"cl_t%d",++g->serial); }
static void bind(CG *g, Text n, Value x) {
    Binding *v=arena_alloc(&g->mem,sizeof *v);
    x.movable=false;
    *v=(Binding){n,x,g->vars}; g->vars=v;
}
static Value lookup(Binding *b, Text n) {
    for (;b;b=b->next) if (eq(b->name,n)) return b->val;
    return val(NULL,NULL);
}
static Item *find(Item **items,int n,Text s) {
    for (int i=0;i<n;i++) if (eq(items[i]->name,s)) return items[i];
    return NULL;
}
static Item *user_type(CG *g,Text t) {
    Item *it=find(g->p->all_structs,g->p->struct_count,t);
    return it?it:find(g->p->all_enums,g->p->enum_count,t);
}
static EnumVariant *variant(Item *it,Text n,int *tag) {
    if (it) for (int i=0;i<it->variant_count;i++) if (eq(it->variants[i].name,n)) {
        if (tag) *tag=i;
        return &it->variants[i];
    }
    return NULL;
}
static StructField *field(StructField *fields,int n,Text s) {
    for (int i=0;i<n;i++) if (eq(fields[i].name,s)) return &fields[i];
    return NULL;
}
static Text canon(CG *g, Text t) {
    if (!t) return NULL;
    if (strchr(t,' ')) {
        char *p=arena_strdup(&g->mem,t), *q=p;
        for (Text s=t;*s;s++) if (*s!=' ') *q++=*s;
        *q=0; t=p;
    }
    if (starts(t,"&mut")) t=fmt(g,"&%s",t+4);
    if (string(t)) return "String";
    if (eq(t,"Self") && g->owner) return g->owner;
    if (eq(t,"void") || eq(t,"unit")) return "()";
    if (eq(t,"int")) return "i64";
    if (eq(t,"float")) return "f64";
    if (eq(t,"CmdOutput") || eq(t,"ProcessOutput")) return "ClackCmdOutput";
    if (eq(t,"HttpResponse")) return "ClackHttpResponse";
    return t;
}
/* A type that is not written and that nothing at hand tells (`Vec::new()`, `None`, the `_` of `Vec<Vec<_>>`) is open. While it is, it is
 * spelled i64$1, i64$2 and so on. The first thing it meets settles it, and the function is generated again with what was learnt; so in the
 * code that is kept every type is known, and what meets is compared in full. What nothing settles is what it always was (`otherwise`). */
static bool open_itself(Text t) { return starts(t,"i64$"); }
static bool unsaid(Text t) {  /* `_` as a word of its own, not as part of a name */
    for (Text c=t;(c=strchr(c,'_'));c++)
        if ((c==t || !(isalnum((unsigned char)c[-1]) || c[-1]=='_')) && !(isalnum((unsigned char)c[1]) || c[1]=='_')) return true;
    return false;
}
static Open *open_number(CG *g,int id) {
    Open *o=g->open;
    while (o && o->id!=id) o=o->next;
    return o;
}
static Text settled(CG *g,Text t) {
    if (!t || !strchr(t,'$')) return t;
    StrBuf b={0};
    for (Text c=t;*c;) {
        if (*c!='$') { sb_push_char(&b,*c++); continue; }
        char *end; Open *o=open_number(g,(int)strtol(c+1,&end,10));
        if (o && o->type) { b.len-=3; b.data[b.len]=0; sb_push_str(&b,settled(g,o->type)); }
        else sb_push_len(&b,c,(size_t)(end-c));
        c=end;
    }
    return save(g,&b);
}
static Text open_type(CG *g,const void *at,int part,Text otherwise) {
    Open *o=g->open;
    while (o && (o->at!=at || o->part!=part)) o=o->next;
    if (!o) {
        o=arena_alloc(&g->mem,sizeof *o);
        *o=(Open){at,part,g->open?g->open->id+1:1,NULL,otherwise,g->open}; g->open=o;
    }
    return o->type?settled(g,o->type):fmt(g,"i64$%d",o->id);
}
/* Every `_` in t is open from now on; with `inner`, only one inside a part (the `_` of `Vec<_>` is told by what goes in first). */
static Text opened(CG *g,Text t,const void *at,bool inner) {
    if (!t || !unsaid(t)) return t;
    StrBuf b={0}; int depth=0,part=100;
    for (Text c=t;*c;c++) {
        depth+=(*c=='<')-(*c=='>');
        bool word=*c=='_' && (c==t || !(isalnum((unsigned char)c[-1]) || c[-1]=='_')) && !(isalnum((unsigned char)c[1]) || c[1]=='_');
        if (word && (!inner || depth>1)) sb_push_str(&b,open_type(g,at,part++,"i64"));
        else sb_push_char(&b,*c);
    }
    return save(g,&b);
}
/* A bare `Vec` or `Map` is one of anything: written out, so that what it holds is open like any other. */
static Text whole(CG *g,Text t) {
    static const struct { Text bare,full; } of[]={{"Vec","Vec<_>"},{"Map","Map<String,_>"},{"Option","Option<_>"},{"Result","Result<_,_>"}};
    if (!t || !strpbrk(t,"VMOR")) return t;
    StrBuf b={0};
    for (Text c=t;*c;) {
        size_t n=0; while (isalnum((unsigned char)c[n]) || c[n]=='_' || c[n]==':') n++;
        Text as=NULL;
        for (int i=0;i<4 && c[n]!='<';i++) if (n==strlen(of[i].bare) && !strncmp(c,of[i].bare,n)) as=of[i].full;
        if (as) sb_push_str(&b,as); else sb_push_len(&b,c,n?n:1);
        c+=n?n:1;
    }
    return save(g,&b);
}
static Text type(CG *g, TypeExpr *t) {
    if (!t) return "()";
    if (t->kind==TY_INFER) return NULL;
    if (t->kind==TY_REF) {
        if (t->inner && eq(t->inner->name,"str")) return "String";
        Text inner=type(g,t->inner);
        return fmt(g,"&%s",inner?inner:"_");
    }
    if (t->kind==TY_ARRAY || t->kind==TY_SLICE) {
        Text inner=type(g,t->inner);
        return fmt(g,"Vec<%s>",inner?inner:"_");
    }
    bool tuple=t->kind==TY_TUPLE;
    if (!t->arg_count) return tuple?"()":whole(g,canon(g,t->name));
    StrBuf b={0};
    sb_push_str(&b,tuple?"Tuple":last(t->name)); sb_push_char(&b,'<');
    for (int i=0;i<t->arg_count;i++) {
        Text x=type(g,t->args[i]);
        if (i) sb_push_char(&b,',');
        sb_push_str(&b,x?x:"_");
    }
    sb_push_char(&b,'>');
    return save(g,&b);
}
/* Split nested specializations only at top-level commas. */
static Text arg(CG *g,Text t,int i) {
    Text a=t?strchr(t,'<'):NULL;
    if (!a) return NULL;
    int depth=0;
    for (Text p=++a;*p;p++) {
        if (!depth && (*p==',' || *p=='>')) {
            if (!i--) return canon(g,arena_strndup(&g->mem,a,(size_t)(p-a)));
            if (*p=='>') return NULL;
            a=p+1;
        } else if (*p=='<') depth++;
        else if (*p=='>') depth--;
    }
    return NULL;
}
static Text elem(CG *g, Text t) {
    Text a=arg(g,t,generic(t,"Map")?1:0);
    return known(a)?a:"i64";
}
static Text ctype(CG *g, Text t);
static Text storage(CG *g,Text t) { return empty(t)?"uint8_t":ctype(g,t); }
static void fields(CG *g,StrBuf *b,StructField *f,int n,Text pad) {
    int count=0;
    for (int i=0;i<n;i++) if (!f[i].is_ghost) {
        sb_printf(b,"%s%s %s;\n",pad,storage(g,type(g,f[i].type)),ident(g,f[i].name));
        count++;
    }
    if (!count) sb_printf(b,"%suint8_t cl_empty;\n",pad);
}
static Def *declare(CG *g,Text t) {
    for (Def *d=g->defs;d;d=d->next) if (eq(d->type,t)) return d;
    Text name=ident(g,t);
    if (strchr(t,'<')) {
        /* Preserve nesting in the spelling: Option<Vec<u8>> and Vec<Option<u8>>
         * must never share a typedef, even if their C representations agree. */
        StrBuf b={0};
        sb_push_str(&b,"Clack_");
        for (Text p=t;*p;p++) {
            if (*p=='(' && p[1]==')') { sb_push_str(&b,"unit"); p++; }
            else if (*p=='<') sb_push_char(&b,'_');
            else if (*p=='>') { if (p[1]) sb_push_str(&b,"_end"); }
            else if (*p==',') sb_push_char(&b,'_');
            else if (*p=='&') sb_push_str(&b,"ref_");
            else if (isalnum((unsigned char)*p)) sb_push_char(&b,*p);
            else sb_printf(&b,"_%02x",(unsigned char)*p);
        }
        name=save(g,&b);
        for (Def *d=g->defs;d;d=d->next) if (eq(d->name,name)) name=fmt(g,"%s_%d",name,++g->serial);
    }
    Def *d=arena_alloc(&g->mem,sizeof *d);
    *d=(Def){t,name,false,false,0,g->defs}; g->defs=d;
    sb_printf(&g->forwards,"typedef struct %s %s;\n",name,name);
    return d;
}
/* Emit dependencies first. Pointer edges require only the forward declaration. */
static Text aggregate(CG *g,Text t,Item *it) {
    Def *d=declare(g,t);
    if (d->complete) return d->name;
    if (d->busy) { error(g,it?it->span:(Span){0},"recursive by-value C type"); return d->name; }
    d->busy=true;
    StrBuf b={0};
    sb_printf(&b,"struct %s {\n",d->name);
    if (option(t)) sb_printf(&b,"    bool is_some;\n    %s val;\n",storage(g,arg(g,t,0)));
    else if (result(t)) {
        Text ok=storage(g,arg(g,t,0)),err=storage(g,arg(g,t,1));
        sb_printf(&b,"    bool is_ok;\n    %s ok;\n    %s err;\n",ok,err);
    } else if (generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) sb_printf(&b,"    %s f%d;\n",storage(g,arg(g,t,i)),i);
    } else if (it && it->kind==ITEM_ENUM) {
        sb_push_str(&b,"    int tag;\n    union {\n        uint8_t cl_unit;\n");
        for (int i=0;i<it->variant_count;i++) {
            EnumVariant *v=&it->variants[i];
            if (!v->tuple_count && !v->struct_field_count) continue;
            sb_push_str(&b,"        struct {\n");
            for (int j=0;j<v->tuple_count;j++) sb_printf(&b,"            %s f%d;\n",storage(g,type(g,v->tuple_types[j])),j);
            if (v->struct_field_count) fields(g,&b,v->struct_fields,v->struct_field_count,"            ");
            sb_printf(&b,"        } %s;\n",ident(g,v->name));
        }
        sb_push_str(&b,"    } u;\n");
    } else if (it) fields(g,&b,it->fields,it->field_count,"    ");
    sb_push_str(&b,"};\n\n");
    sb_push_str(&g->types,b.data); sb_free(&b);
    d->complete=true; d->busy=false; d->at=g->types.len;
    return d->name;
}
static Text ctype(CG *g, Text t) {
    static const struct { Text t,c; } prim[]={
        {"i8","int8_t"},{"i16","int16_t"},{"i32","int32_t"},{"i64","int64_t"},{"isize","intptr_t"},
        {"u8","uint8_t"},{"u16","uint16_t"},{"u32","uint32_t"},{"u64","uint64_t"},{"usize","size_t"},
        {"char","uint32_t"},{"bool","bool"},{"f32","float"},{"f64","double"},{"()","void"},{NULL,NULL}};
    t=canon(g,t);
    if (!known(t) || open_itself(t)) return "int64_t";
    for (int i=0;prim[i].t;i++) if (eq(t,prim[i].t)) return prim[i].c;
    if (*t=='&') {
        Text inner=t+1;
        Text base=user_type(g,inner)?declare(g,inner)->name:storage(g,inner);
        return fmt(g,"%s *",base);
    }
    bool vec=eq(t,"Vec") || generic(t,"Vec"),map=eq(t,"Map") || generic(t,"Map");
    if (string(t) || eq(t,"Json") || eq(t,"ClackCmdOutput") || eq(t,"ClackHttpResponse") || vec || map) {
        g->needs_rt=true;
        if (string(t)) return "ClackString";
        if (eq(t,"Json")) return "ClackJson *";
        if (vec) return "ClackVec";
        if (map) return "ClackMap";
        return t;
    }
    Item *it=user_type(g,t);
    if (it || result(t) || option(t) || generic(t,"Tuple")) return aggregate(g,t,it);
    return ident(g,last(t));
}

static Item *method(CG *g,Text owner,Text name) {
    for (int i=0;i<g->p->impl_count;i++) {
        Item *it=g->p->all_impls[i];
        if (eq(it->target_type,owner)) for (int j=0;j<it->method_count;j++) {
            Item *m=it->methods[j];
            if (eq(last(m->name),name) || eq(m->name,fmt(g,"%s__%s",owner,name))) return m;
        }
    }
    return NULL;
}
static Text owner_of(CG *g,Item *fn) {
    for (int i=0;i<g->p->impl_count;i++) {
        Item *it=g->p->all_impls[i];
        for (int j=0;j<it->method_count;j++) if (it->methods[j]==fn) return it->target_type;
    }
    return NULL;
}
static Item *function(CG *g,Text n) {
    Item *it=find(g->p->all_fns,g->p->fn_count,n);
    if (!it) it=find(g->p->all_extern_fns,g->p->extern_fn_count,n);
    if (it && !owner_of(g,it)) return it;
    for (int i=0;i<g->p->fn_count;i++) {
        it=g->p->all_fns[i];
        if (eq(last(it->name),last(n)) && !owner_of(g,it)) return it;
    }
    return find(g->p->all_extern_fns,g->p->extern_fn_count,last(n));
}
/* A function as its author would write it, for test and benchmark reports. */
static Text shown_name(CG *g,Item *fn) {
    if (!fn->source_name || eq(fn->name,fn->source_name)) return fn->name;
    return fn->module?fmt(g,"%s::%s",fn->module,fn->source_name):fn->source_name;
}
static Text symbol(CG *g,Item *fn,Text owner) {
    Text n=last(fn->name);
    if (fn->is_no_mangle && fn->c_name) return ident(g,fn->c_name);
    if (fn->is_no_mangle || (fn->is_extern_c && !fn->body) || find(g->p->all_extern_fns,g->p->extern_fn_count,fn->name)==fn) return ident(g,n);
    if (owner) {
        Text prefix=fmt(g,"%s__",ident(g,owner));
        return starts(n,prefix)?ident(g,n):fmt(g,"%s%s",prefix,ident(g,n));
    }
    return fmt(g,"clack_user_%s",ident(g,fn->name));
}
static Text param_type(CG *g,Param *p,Text owner) {
    if (p->is_self && owner) return p->self_ref || p->self_mut || (p->type && p->type->kind==TY_REF)?fmt(g,"&%s",owner):owner;
    Text old=g->owner; g->owner=owner;
    Text t=type(g,p->type); g->owner=old;
    return t;
}
static Text ret_type(CG *g,Item *fn,Text owner) {
    Text old=g->owner; g->owner=owner;
    Text t=type(g,fn->ret_type); g->owner=old;
    return t?t:"()";
}
static Value expr(CG *g,Expr *e,Text expected);
static Value block(CG *g,Expr *e,Text expected);
static Value macro_call(CG *g,Expr *e,Text expected);
static void do_return(CG *g,Value x);
static Expr *operand(Expr *e) { return e->lhs?e->lhs:(e->rhs?e->rhs:e->callee); }
static Text hint(CG *g,Expr *e) { return e && known(e->resolved_type)?whole(g,canon(g,e->resolved_type)):NULL; }
static Text made(CG *g,Expr *e) { return opened(g,hint(g,e),e,true); }  /* what e makes: the type checker leaves inner parts open too */
static Text prefer(Text t,Text fallback) { return known(t) && !empty(t)?t:fallback; }
/* Generate type-specific glue only for types that own runtime storage.
 * Vec/Map erase their element type at the C boundary, and the runtime only
 * releases their backing storage (plus map keys), not their payloads. */
static bool managed(CG *g,Text t) {
    if (!known(t) || empty(t) || *t=='&') return false;
    if (string(t) || eq(t,"Json") || eq(t,"ClackCmdOutput") || eq(t,"ClackHttpResponse") ||
        generic(t,"Vec") || generic(t,"Map") || eq(t,"Vec") || eq(t,"Map")) return true;
    if (option(t) || result(t) || generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) if (managed(g,arg(g,t,i))) return true;
        return false;
    }
    return user_type(g,t)!=NULL;
}
static Text glue(CG *g,Text t,bool clone);
static Text duplicate(CG *g,Text t,Text code) {
    if (!managed(g,t)) return code;
    Text fn=string(t)?"clack_str_clone":eq(t,"Json")?"clack_json_clone":glue(g,t,true);
    return fmt(g,"%s(%s)",fn,code);
}
static void zero(CG *g,Value v) {
    if (eq(v.type,"Json")) line(g,"%s = NULL;",v.code);
    else line(g,"%s = (%s){0};",v.code,ctype(g,v.type));
}
static void drop(CG *g,Value v) {
    if (!managed(g,v.type)) return;
    if (string(v.type)) line(g,"clack_str_drop(&%s);",v.code);
    else if (eq(v.type,"Json")) line(g,"clack_json_free(%s);",v.code);
    else { line(g,"%s(&%s);",glue(g,v.type,false),v.code); return; }
    zero(g,v);
}
static void glue_member(CG *g,bool clone,Text t,Text member) {
    if (!managed(g,t)) return;
    if (clone) line(g,"out.%s = %s;",member,duplicate(g,t,fmt(g,"src.%s",member)));
    else drop(g,val(t,fmt(g,"src->%s",member)));
}
static void glue_fields(CG *g,bool clone,StructField *fields,int count,Text prefix) {
    for (int i=0;i<count;i++) if (!fields[i].is_ghost)
        glue_member(g,clone,type(g,fields[i].type),fmt(g,"%s%s",prefix,ident(g,fields[i].name)));
}
static Text glue(CG *g,Text t,bool clone) {
    for (Glue *p=g->glue;p;p=p->next) if (eq(p->type,t) && p->clone==clone) return p->name;
    Text name=fmt(g,"cl_%s_%d",clone?"clone":"drop",++g->serial),ct=ctype(g,t);
    Glue *p=arena_alloc(&g->mem,sizeof *p);
    *p=(Glue){t,name,clone,g->glue}; g->glue=p;
    /* Publish a prototype first: e.g. a tree can own a Vec of trees. */
    Text sig=fmt(g,"static %s %s(%s %ssrc)",clone?ct:"void",name,ct,clone?"":"*");
    sb_printf(&g->protos,"%s;\n",sig);
    StrBuf body={0},*prev=g->out;
    int indent=g->indent;
    g->out=&body; g->indent=0;
    line(g,"%s {",sig); g->indent++;
    if (clone) line(g,"%s out = src;",ct);
    Text access=clone?"src.":"src->";
    Item *it=user_type(g,t);
    bool map=generic(t,"Map") || eq(t,"Map");
    if (map || generic(t,"Vec") || eq(t,"Vec")) {
        Text et=elem(g,t),ec=storage(g,et);
        /* An inactive payload or a moved handle is all zeros, not a valid
         * runtime constructor argument (the element size would be zero). */
        if (clone && map) line(g,"if (src.val_size) out = clack_map_new(src.val_size);");
        if (clone && !map) line(g,"if (src.elem_size) out = clack_vec_clone_raw(src);");
        if (managed(g,et) || (clone && map)) {
            line(g,"for (size_t i = 0; i < %slen; ++i) {",access); g->indent++;
            Text item=map?fmt(g,"(*(%s *)%sentries[i].val)",ec,access):fmt(g,"((%s *)%sdata)[i]",ec,access);
            if (!clone) drop(g,val(et,item));
            else if (map) {
                line(g,"%s value = %s;",ec,duplicate(g,et,item));
                line(g,"clack_map_set_raw(&out, src.entries[i].key, &value);");
            } else line(g,"((%s *)out.data)[i] = %s;",ec,duplicate(g,et,item));
            g->indent--; line(g,"}");
        }
        if (!clone) line(g,"clack_%s_drop(src);",map?"map":"vec");
    } else if (eq(t,"ClackCmdOutput")) {
        glue_member(g,clone,"String","stdout_str"); glue_member(g,clone,"String","stderr_str");
    } else if (eq(t,"ClackHttpResponse")) {
        glue_member(g,clone,"String","body"); glue_member(g,clone,"String","headers_json");
        glue_member(g,clone,"String","error");
    } else if (option(t) || result(t)) {
        /* Both payload slots are zero-initialized (not a C union). Even a
         * failed out-parameter call can leave an allocated success buffer. */
        glue_member(g,clone,arg(g,t,0),option(t)?"val":"ok");
        if (result(t)) glue_member(g,clone,arg(g,t,1),"err");
    } else if (generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) glue_member(g,clone,arg(g,t,i),fmt(g,"f%d",i));
    } else if (it && it->kind==ITEM_ENUM) {
        line(g,"switch (%stag) {",access); g->indent++;
        for (int i=0;i<it->variant_count;i++) {
            EnumVariant *v=&it->variants[i];
            Text prefix=fmt(g,"u.%s.",ident(g,v->name));
            line(g,"case %d:",i); g->indent++;
            for (int j=0;j<v->tuple_count;j++)
                glue_member(g,clone,type(g,v->tuple_types[j]),fmt(g,"%sf%d",prefix,j));
            glue_fields(g,clone,v->struct_fields,v->struct_field_count,prefix);
            line(g,"break;"); g->indent--;
        }
        g->indent--; line(g,"}");
    } else if (it) glue_fields(g,clone,it->fields,it->field_count,"");
    if (clone) line(g,"return out;");
    else line(g,"*src = (%s){0};",ct);
    g->indent--; line(g,"}\n");
    sb_push_str(&g->helpers,body.data); sb_free(&body);
    g->out=prev; g->indent=indent;
    return name;
}

/* The stack represents live C declarations on the current path. A jump
 * emits cleanup without popping: the fallthrough path still owns them. */
static Value track(CG *g,Value v) {
    if (managed(g,v.type)) {
        Drop *d=arena_alloc(&g->mem,sizeof *d);
        *d=(Drop){v,g->drops}; g->drops=d;
    }
    return v;
}
static void cleanup(CG *g,Drop *mark) {
    for (Drop *d=g->drops;d!=mark;d=d->next) drop(g,d->value);
}
static void leave(CG *g,Drop *mark) { cleanup(g,mark); g->drops=mark; }
static Value local(CG *g,Text t,Text init) {
    if (empty(t)) { if (init) line(g,"%s;",init); return unit(); }
    Text n=fresh(g);
    line(g,"%s %s = %s;",ctype(g,t),n,init?init:"{0}");
    return val(t,n);
}
static Value tmp(CG *g,Text t,Text init) {
    Value v=track(g,local(g,t,init));
    v.movable=managed(g,t);
    return v;
}
static Value copy(CG *g,Value x) {
    if (empty(x.type)) return unit();
    Value v=tmp(g,x.type,duplicate(g,x.type,x.code)); v.given=x.given;
    return v;
}
/* Detach a value for a new owner. Clone lvalues before destroying the old
 * destination, including on self-assignment and assignments from a field. */
static Value transfer(CG *g,Value x) {
    if (!managed(g,x.type)) return x;
    Value v=local(g,x.type,x.movable?x.code:duplicate(g,x.type,x.code)); v.given=x.given;
    if (x.movable) zero(g,x);
    return v;
}
static Value deref(CG *g,Value x) {
    bool given=x.given;
    while (x.type && *x.type=='&') x=val(x.type+1,fmt(g,"(*(%s))",x.code));
    x.given=given;
    return x;
}
static Value unwrapped(CG *g,Value x,Expr *e,bool err) {
    bool opt=option(x.type);
    if (!opt && !result(x.type)) {
        if (eq(x.type,"Json")) line(g,"clack_assert_cond(%s != NULL, \"missing Json value\", %s);",x.code,loc(g,e));
        return x;
    }
    line(g,"clack_assert_cond(%s%s.%s, \"unwrap failed\", %s);",err?"!":"",x.code,opt?"is_some":"is_ok",loc(g,e));
    Text t=arg(g,x.type,err?1:0);
    Value payload=empty(t)?unit():val(t,fmt(g,"%s.%s",x.code,opt?"val":(err?"err":"ok")));
    payload.movable=x.movable && managed(g,t);
    return payload;
}
/* What the library gives as a plain value may come as an option here, and is taken out of it. What the program itself has as an
 * option or a result is not the plain value in it, whatever way it came. */
static Value given(CG *g,Value x,Expr *e,Text want) {
    if (!x.given) error(g,e?e->span:(Span){0},want?fmt(g,"type mismatch: expected %s, found %s",want,x.type):
        fmt(g,"this is an %s, not the value in it: take the value out first, with `match`, `?` or `unwrap()`",x.type));
    return unwrapped(g,x,e,false);
}
/* In C a pointer to the wrong type is only a warning, so what a reference refers to is checked here. Element types are known
 * at this point, unlike in the type checker. A slice of anything may stand for its container, and a bare `Vec` for any. */
static bool refers_to(CG *g,Text want,Text got) {
    if (!known(want) || !known(got) || eq(want,got)) return true;
    if (*want=='&' && *got=='&') return refers_to(g,canon(g,want+1),canon(g,got+1));
    size_t a=strcspn(want,"<"),b=strcspn(got,"<");
    if (a!=b || strncmp(want,got,a)) return false;
    if (!want[a] || !got[b]) return true;
    for (int i=0;;i++) {
        Text w=arg(g,want,i),h=arg(g,got,i);
        if (!w || !h) return !w && !h;
        if (!refers_to(g,w,h)) return false;
    }
}
/* An open type meets another: that is what it is. The first meeting counts; what it meets later is compared with that. */
static void settle(CG *g,Text want,Text got) {
    if (!want || !got || eq(want,got) || !(strchr(want,'$') || strchr(got,'$'))) return;
    if (*want=='&' && *got=='&') { settle(g,canon(g,want+1),canon(g,got+1)); return; }
    /* A value lent where a reference is wanted, or read through one: what counts is what the reference refers to. */
    if (*want=='&' && !open_itself(got)) { settle(g,canon(g,want+strspn(want,"&")),got); return; }
    if (*got=='&' && !open_itself(want)) { settle(g,want,canon(g,got+strspn(got,"&"))); return; }
    if (open_itself(want) || open_itself(got)) {
        bool first=open_itself(want);
        Open *o=open_number(g,(int)strtol((first?want:got)+4,NULL,10));
        Text is=settled(g,first?got:want);
        if (!known(is) || unsaid(is) || !o || o->type) return;
        for (Text c=is;(c=strchr(c,'$'));c++) if (strtol(c+1,NULL,10)==o->id) return;  /* a list cannot hold itself */
        o->type=is; g->learnt=true;
        return;
    }
    size_t a=strcspn(want,"<"),b=strcspn(got,"<");
    if (a!=b || strncmp(want,got,a)) return;
    for (int i=0;arg(g,want,i) && arg(g,got,i);i++) settle(g,arg(g,want,i),arg(g,got,i));
}
static int width(Text t) { int n=(int)strtol(t+1,NULL,10); return eq(t,"char")?32:n?n:64; }
static bool narrower(Text to,Text from) {
    if (open_itself(to) || open_itself(from) || !(integer(to) || floating(to)) || !(integer(from) || floating(from))) return false;
    return floating(from)?!floating(to) || width(from)>width(to):!floating(to) && width(from)>width(to);
}
static Value adapt(CG *g,Value x,Text t,Expr *e) {
    if (!known(t) || empty(t) || empty(x.type) || eq(t,x.type)) return x;
    bool lent=x.given && *t=='&' && *x.type!='&' && (option(x.type) || result(x.type));  /* a library value, without a `&` */
    /* The type checker took it for the plain value, and so does who only looks at one. */
    if (x.given && (open_itself(t) || (lent && e && e->looked_at && t[1]!='&' && !open_itself(t+1) && refers_to(g,canon(g,t+1),canon(g,arg(g,x.type,0)))))) {
        x=unwrapped(g,x,e,false);
        lent=false;
    }
    if (lent && (t[1]=='&' || !(e && e->looked_at))) {  /* perhaps to one who changes it, and could put an option of the program into it */
        error(g,e?e->span:(Span){0},fmt(g,"this holds what the library gave, `%s`: take the value out first, or lend it with `&`",x.type));
        return x;
    }
    settle(g,t,x.type);
    if (t[0]=='&') {
        if (*x.type=='&') {  /* `&&T` is a pointer to a pointer: match the depth, never pass one for the other */
            size_t have=strspn(x.type,"&"),need=strspn(t,"&");
            if (have<need || !refers_to(g,canon(g,t+need),canon(g,x.type+have))) error(g,e?e->span:(Span){0},fmt(g,"type mismatch: expected %s, found %s",t,x.type));
            for (;have>need;have--) x=val(x.type+1,fmt(g,"(*(%s))",x.code));
            return x;
        }
        if (!refers_to(g,canon(g,t+strspn(t,"&")),canon(g,x.type))) error(g,e?e->span:(Span){0},fmt(g,"type mismatch: expected %s, found %s",t,x.type));
        if (!e || (e->kind!=EXPR_IDENT && e->kind!=EXPR_FIELD && e->kind!=EXPR_INDEX && e->kind!=EXPR_UNARY)) x=copy(g,x);
        return val(eq(t,"&_")?fmt(g,"&%s",x.type):t,fmt(g,"&(%s)",x.code));
    }
    x=deref(g,x);
    if ((result(x.type) || option(x.type)) && eq(arg(g,x.type,0),t)) {
        x=given(g,x,e,t);
    }
    if (eq(t,x.type)) return x;
    if ((integer(t) || floating(t) || eq(t,"bool")) && (integer(x.type) || floating(x.type) || eq(x.type,"bool"))) {
        /* The stages before refuse this where they know both types. Here both always are known: nothing is cut off without a cast. */
        if (!g->cast && narrower(t,x.type)) error(g,e?e->span:(Span){0},fmt(g,"type mismatch: expected %s, found %s",t,x.type));
        if (floating(x.type) && integer(t)) {
            x=copy(g,x);
            int bits=(int)strtol(t+1,NULL,10);
            if (!bits) bits=eq(t,"char")?32:64;
            Text lim=fmt(g,"0x1p%d",bits-(uns(t)?0:1));
            return val(t,fmt(g,"(isnan(%s) ? 0 : %s >= %s ? %sINT%d_MAX : %s <= %s ? %s : (%s)%s)",
                x.code,x.code,lim,uns(t)?"U":"",bits,x.code,uns(t)?"0":fmt(g,"-%s",lim),uns(t)?"0":fmt(g,"INT%d_MIN",bits),ctype(g,t),x.code));
        }
        return val(t,fmt(g,"((%s)(%s))",ctype(g,t),x.code));
    }
    /* A list, map or option looks the same in C whatever it holds, so what it holds is checked here. */
    if (!refers_to(g,canon(g,t),canon(g,x.type))) error(g,e?e->span:(Span){0},fmt(g,"type mismatch: expected %s, found %s",t,x.type));
    return x;
}
static Value eval(CG *g,Expr *e,Text t) { return adapt(g,expr(g,e,t),t,e); }
static Value argument(CG *g,Expr *e,Text t) {
    Value x=eval(g,e,t);
    if (!t || *t!='&') x=deref(g,x);
    return x.movable?x:copy(g,x);
}
/* A part of a vector, array or tuple whose type is not written: a reference stays one. Taking what it refers to would leave
 * the program changing a copy. Only a string behind a `&` is held as a string, which `join` and the like expect. */
static Value plain_part(CG *g,Expr *e,Text t) {  /* a value the library gives goes in as the plain one, as into a field or by `push` */
    Value x=argument(g,e,t);
    if (!x.given || known(t)) return x;
    x=unwrapped(g,x,e,false);
    return x.movable?x:copy(g,x);
}
static Value part(CG *g,Expr *e,Text t) {
    if (known(t) || !e) return plain_part(g,e,t);
    Text said=e->resolved_type;
    bool amp=e->kind==EXPR_UNARY && e->op==TOK_AMP,ref=amp || (said && *said=='&');
    bool shared=amp?!e->is_mut_ref:said && *said=='&' && strncmp(said,"&mut ",5);
    if (e->kind==EXPR_IDENT) { Text held=lookup(g->vars,path(g,e)).type; ref=held && *held=='&'; }
    else if (e->full) { ref=e->full->kind==TY_REF; shared=ref && !e->full->is_mut; }  /* the type checker may not have known */
    if (!ref || (shared && (eq(said,"&String") || eq(said,"&str")))) return plain_part(g,e,t);
    Value x=eval(g,e,"&_");
    if (shared && eq(x.type,"&String")) x=deref(g,x);
    return x.movable?x:copy(g,x);
}
static Text literal(CG *g,int64_t n,Text t) {
    if (uns(t)) return fmt(g,"UINT64_C(%llu)",(unsigned long long)n);
    if (n==INT64_MIN) return "INT64_MIN";
    return fmt(g,"%sINT64_C(%lld)",n<0?"-":"",(long long)(n<0?-n:n));
}
static Text opstr(TokenKind op) {
    switch (op) {
    case TOK_PLUS:return "+"; case TOK_MINUS:return "-"; case TOK_STAR:return "*";
    case TOK_SLASH:return "/"; case TOK_PERCENT:return "%"; case TOK_SHL:return "<<";
    case TOK_SHR:return ">>"; case TOK_AMP:return "&"; case TOK_PIPE:return "|";
    case TOK_CARET:return "^"; case TOK_EQEQ:return "=="; case TOK_NEQ:return "!=";
    case TOK_LT:return "<"; case TOK_LE:return "<="; case TOK_GT:return ">";
    case TOK_GE:return ">="; default:return NULL;
    }
}
static Text arithmetic(TokenKind op) {
    switch (op) {
    case TOK_PLUS:return "add"; case TOK_MINUS:return "sub"; case TOK_STAR:return "mul";
    case TOK_SLASH:return "div"; case TOK_PERCENT:return "mod"; case TOK_SHL:return "shl";
    case TOK_SHR:return "shr"; default:return NULL;
    }
}
static Value binary(CG *g,Expr *e,TokenKind op,Value a,Value b,bool wrap);
/* Never compare padding or inactive union storage. */
static Text field_eq(CG *g,Expr *e,Text x,Text y,Text member,Text t) {
    if (empty(t)) return "true";
    Value a=val(t,fmt(g,"%s.%s",x,member)),b=val(t,fmt(g,"%s.%s",y,member));
    return binary(g,e,TOK_EQEQ,a,b,false).code;
}
static Text record_eq(CG *g,Expr *e,Text x,Text y,Item *it) {
    Text pred="true";
    if (it->kind==ITEM_STRUCT) {
        for (int i=0;i<it->field_count;i++) {
            StructField *f=&it->fields[i];
            if (f->is_ghost) continue;
            Text p=field_eq(g,e,x,y,ident(g,f->name),type(g,f->type));
            pred=fmt(g,"(%s && %s)",pred,p);
        }
        return pred;
    }
    Value same=tmp(g,"bool",fmt(g,"%s.tag == %s.tag",x,y));
    line(g,"if (%s) switch (%s.tag) {",same.code,x);
    g->indent++;
    for (int i=0;i<it->variant_count;i++) {
        EnumVariant *v=&it->variants[i];
        if (!v->tuple_count && !v->struct_field_count) continue;
        line(g,"case %d: {",i); g->indent++;
        Text prefix=fmt(g,"u.%s",ident(g,v->name));
        for (int j=0;j<v->tuple_count;j++) {
            Text p=field_eq(g,e,x,y,fmt(g,"%s.f%d",prefix,j),type(g,v->tuple_types[j]));
            line(g,"%s = %s && %s;",same.code,same.code,p);
        }
        for (int j=0;j<v->struct_field_count;j++) {
            StructField *f=&v->struct_fields[j];
            if (f->is_ghost) continue;
            Text p=field_eq(g,e,x,y,fmt(g,"%s.%s",prefix,ident(g,f->name)),type(g,f->type));
            line(g,"%s = %s && %s;",same.code,same.code,p);
        }
        line(g,"break;"); g->indent--; line(g,"}");
    }
    line(g,"default: break;"); g->indent--; line(g,"}");
    return same.code;
}
static Value binary(CG *g,Expr *e,TokenKind op,Value a,Value b,bool wrap) {
    Text t=a.type, x=a.code, y=b.code, sign=opstr(op);
    bool cmp=(op>=TOK_EQEQ && op<=TOK_GE);
    if (!sign) { error(g,e->span,"unsupported binary operator"); return unit(); }
    if (string(t)) {
        if (op==TOK_PLUS) return tmp(g,"String",fmt(g,"clack_str_concat(%s, %s)",x,y));
        if (op==TOK_EQEQ || op==TOK_NEQ) return val("bool",fmt(g,"%sclack_str_eq(%s, %s)",op==TOK_NEQ?"!":"",x,y));
        return val("bool",fmt(g,"(clack_str_cmp(%s, %s) %s 0)",x,y,sign));
    }
    if (eq(t,"Json")) return val("bool",fmt(g,"%sclack_json_eq(%s, %s)",op==TOK_NEQ?"!":"",x,y));
    if (cmp && generic(t,"Vec")) {
        Text et=elem(g,t),ct=storage(g,et),idx=fresh(g);
        Value same=tmp(g,"bool",fmt(g,"%s.len == %s.len",x,y));
        line(g,"for (size_t %s = 0; %s && %s < %s.len; ++%s) {",idx,same.code,idx,x,idx);
        g->indent++;
        Value lhs=val(et,fmt(g,"((%s *)%s.data)[%s]",ct,x,idx));
        Value rhs=val(et,fmt(g,"((%s *)%s.data)[%s]",ct,y,idx));
        Value test=binary(g,e,TOK_EQEQ,lhs,rhs,false);
        line(g,"%s = %s;",same.code,test.code);
        g->indent--; line(g,"}");
        return val("bool",fmt(g,"%s%s",op==TOK_NEQ?"!":"",same.code));
    }
    if (cmp && user_type(g,t)) {
        if (++g->eq_depth>64) {
            error(g,e->span,"recursive aggregate equality requires an explicit implementation");
            --g->eq_depth;
            return val("bool","false");
        }
        Text pred=record_eq(g,e,x,y,user_type(g,t));
        --g->eq_depth;
        return val("bool",fmt(g,"%s%s",op==TOK_NEQ?"!":"",pred));
    }
    if (cmp && generic(t,"Tuple")) {
        Text pred="true";
        for (int i=0;arg(g,t,i);i++) {
            Text p=field_eq(g,e,x,y,fmt(g,"f%d",i),arg(g,t,i));
            pred=fmt(g,"(%s && %s)",pred,p);
        }
        return val("bool",fmt(g,"%s%s",op==TOK_NEQ?"!":"",pred));
    }
    if (cmp && (option(t) || result(t))) {
        bool opt=option(t);
        Text tag=opt?"is_some":"is_ok",f=opt?"val":"ok",v=arg(g,t,0);
        Text ok=empty(v)?"true":binary(g,e,TOK_EQEQ,val(v,fmt(g,"%s.%s",x,f)),val(v,fmt(g,"%s.%s",y,f)),false).code;
        Text err="true";
        if (!opt) {
            Text et=arg(g,t,1);
            if (!empty(et)) err=binary(g,e,TOK_EQEQ,val(et,fmt(g,"%s.err",x)),val(et,fmt(g,"%s.err",y)),false).code;
        }
        return val("bool",fmt(g,"%s(%s.%s == %s.%s && (%s.%s ? %s : %s))",op==TOK_NEQ?"!":"",x,tag,y,tag,x,tag,ok,err));
    }
    if (cmp) return val("bool",fmt(g,"(%s %s %s)",x,sign,y));
    if (floating(t) && op==TOK_PERCENT) return val(t,fmt(g,"fmod(%s, %s)",x,y));
    Text name=arithmetic(op);
    if (!integer(t) || !name) return val(t,fmt(g,"(%s %s %s)",x,sign,y));
    int bits=(int)strtol(t+1,NULL,10);
    if (!bits) bits=eq(t,"char")?32:64;
    bool u=uns(t), shift=op==TOK_SHL || op==TOK_SHR;
    Text where=loc(g,e), ct=ctype(g,t);
    if (wrap && !shift) {
        if (eq(t,"i64")) return val(t,fmt(g,"clack_wrap_%s_i64(%s, %s)",name,x,y));
        return val(t,fmt(g,"((%s)((uint64_t)%s %s (uint64_t)%s))",ct,x,sign,y));
    }
    if (shift) {
        if (bits==64 && !u && !wrap) return tmp(g,t,fmt(g,"clack_%s_i64(%s, %s, %s)",name,x,y,where));
        if (wrap) y=fmt(g,"((uint64_t)%s %% %d)",y,bits);
        else line(g,"clack_assert_cond((uint64_t)%s < %d, \"shift out of range\", %s);",y,bits,where);
        return val(t,fmt(g,"((%s)((%s)%s %s %s))",ct,u || op==TOK_SHL?"uint64_t":"int64_t",x,sign,y));
    }
    bool u32_div=false;
    if (proved(g,e,MIR_BINOP,op,t,&u32_div)) {
        /* Small nonnegative division and remainder can vectorize even on
         * targets without a packed 64-bit multiply-high instruction. Widen
         * the result back to the Clack type before any further arithmetic. */
        Text wide=u32_div?"uint32_t":u?"uint64_t":"int64_t";
        return val(t,fmt(g,"((%s)((%s)(%s) %s (%s)(%s)))",ct,wide,x,sign,wide,y));
    }
    Value r=tmp(g,u?"u64":"i64",fmt(g,"clack_%s_%s64(%s, %s, %s)",name,u?"u":"i",x,y,where));
    /* A negative product may have magnitude exactly 2^63. Guard the next
     * quotient bucket too, even on runtimes using a rounded sign limit. */
    if (!u && bits==64 && op==TOK_STAR)
        line(g,"if (%s > 0 && ((%s < 0) != (%s < 0))) clack_panic(\"integer overflow in i64 multiplication\", %s);",r.code,x,y,where);
    if (bits<64) {
        Text check=u?fmt(g,"%s <= UINT%d_MAX",r.code,bits):fmt(g,"%s >= INT%d_MIN && %s <= INT%d_MAX",r.code,bits,r.code,bits);
        line(g,"clack_assert_cond(%s, \"integer overflow in %s %s\", %s);",check,t,name,where);
    }
    return eq(t,r.type)?r:val(t,fmt(g,"((%s)(%s))",ct,r.code));  /* that it fits was checked just now */
}
static bool has_index_in_place(Expr *e) {
    while (e) {
        if (e->kind==EXPR_INDEX) return true;
        if (e->kind==EXPR_FIELD) e=e->lhs?e->lhs:e->callee;
        else if (e->kind==EXPR_UNARY && e->op==TOK_STAR) e=e->rhs?e->rhs:e->lhs;
        else break;
    }
    return false;
}
static Value index_expr(CG *g,Expr *e,Expr *store_rhs,TokenKind store_op);
/* The type of an expression that is generated later: worked out here, and the code thrown away. */
static Text type_of(CG *g,Expr *e) {
    StrBuf unused={0},*out=g->out; Drop *drops=g->drops; DiagList *diags=g->diags; bool failed=g->failed;
    g->out=&unused; g->diags=NULL;
    Text t=expr(g,e,NULL).type;
    g->out=out; g->drops=drops; g->diags=diags; g->failed=failed;
    sb_free(&unused);
    return t;
}
static Value assign(CG *g,Expr *e) {
    TokenKind op=TOK_EQ;
    switch (e->op) {
    case TOK_PLUSEQ:op=TOK_PLUS;break; case TOK_MINUSEQ:op=TOK_MINUS;break;
    case TOK_STAREQ:op=TOK_STAR;break; case TOK_SLASHEQ:op=TOK_SLASH;break;
    case TOK_PERCENTEQ:op=TOK_PERCENT;break; case TOK_AMPEQ:op=TOK_AMP;break;
    case TOK_PIPEEQ:op=TOK_PIPE;break; case TOK_CARETEQ:op=TOK_CARET;break;
    default:break;
    }
    /* Direct single-level x[i] = rhs evaluates index before RHS and re-checks bounds after RHS.
     * Any deeper projected store through an index (v[i].f = rhs, v[i][j] = rhs, m[k].f = rhs)
     * evaluates RHS first so all container bounds checks & Map lookups see post-RHS storage. */
    if (e->lhs->kind==EXPR_INDEX && !has_index_in_place(e->lhs->lhs))
        return index_expr(g,e->lhs,e->rhs,op);
    if (has_index_in_place(e->lhs)) {
        Text into=type_of(g,e->lhs);  /* a number is written as what it goes into */
        Value rhs_pre=argument(g,e->rhs,integer(into) || floating(into)?into:NULL);
        Value a=expr(g,e->lhs,NULL);
        if (empty(a.type)) return unit();
        Value b=adapt(g,rhs_pre,a.type,e);
        if (op!=TOK_EQ) b=binary(g,e,op,a,b,false);
        b=transfer(g,b);
        drop(g,a);
        line(g,"%s = %s;",a.code,b.code);
        return unit();
    }
    Value a=expr(g,e->lhs,NULL);
    if (op!=TOK_EQ) a=deref(g,a);
    if (empty(a.type)) return unit();
    if (a.given && op==TOK_EQ && (option(a.type) || result(a.type))) {  /* a variable with what the library gave takes another such value, or the plain one */
        Text t=arg(g,a.type,0);
        Value b=expr(g,e->rhs,a.type);
        if (!b.given || !eq(b.type,a.type)) {
            b=transfer(g,adapt(g,b,t,e->rhs));
            b=val(a.type,fmt(g,"((%s){.%s = true, .%s = %s})",ctype(g,a.type),option(a.type)?"is_some":"is_ok",option(a.type)?"val":"ok",b.code));
        } else b=transfer(g,b);
        drop(g,a);
        line(g,"%s = %s;",a.code,b.code);
        return unit();
    }
    Value b=eval(g,e->rhs,a.type);
    if (a.given && !b.given && op==TOK_EQ) error(g,e->span,fmt(g,"type mismatch: expected &%s, found %s",arg(g,a.type+strspn(a.type,"&"),0),b.type));
    if (op!=TOK_EQ) b=binary(g,e,op,a,b,false);
    b=transfer(g,b);
    drop(g,a);
    line(g,"%s = %s;",a.code,b.code);
    return unit();
}

/* The table records the Clack signature and the calling convention for APIs
 * whose C ABI uses out-parameters. Adapter code stays at the call site. */
typedef enum { DIRECT, READ_OUT, WRITE_OUT, ENV_OUT, PARSE_OUT, FLAG_OUT, BYTES, RUN, RUN_TIMEOUT, SPAWN, MATH, MATH_BOOL, EXIT_PROC } Abi;
typedef struct { Text name, symbol, ret; Abi abi; } Builtin;
#define RT(mod,fn,t) {#mod "::" #fn,"clack_" #mod "_" #fn,t,DIRECT}
#define MATH_FN(fn) {"math::" #fn,#fn,"f64",MATH}
#define MATH_PRED(fn) {"math::" #fn,#fn,"bool",MATH_BOOL}
#define FS_WRITE(fn,rt) {"fs::" #fn,"clack_fs_" #rt,"Result<(),String>",WRITE_OUT}
static const Builtin builtins[]={
    RT(io,read_stdin,"String"),RT(io,print,"()"),RT(io,println,"()"),RT(io,eprintln,"()"),
    RT(io,eprint,"()"),RT(io,flush,"()"),RT(io,is_tty,"bool"),
    {"io::read_line","clack_io_read_line","Option<String>",ENV_OUT},
    {"fs::read_to_string","clack_fs_read_to_string","Result<String,String>",READ_OUT},
    {"fs::read_bytes","clack_fs_read_bytes","Result<Vec<u8>,String>",READ_OUT},
    FS_WRITE(write,write_str),FS_WRITE(write_str,write_str),FS_WRITE(write_atomic,write_atomic),FS_WRITE(append,append_str),FS_WRITE(append_str,append_str),
    FS_WRITE(create_dir_all,create_dir_all),FS_WRITE(remove_file,remove_file),FS_WRITE(remove_dir_all,remove_dir_all),
    FS_WRITE(copy,copy_file),FS_WRITE(rename,rename),
    RT(fs,exists,"bool"),RT(fs,is_file,"bool"),RT(fs,is_dir,"bool"),RT(fs,file_size,"i64"),RT(fs,canonicalize,"String"),
    RT(fs,mmap_open,"i64"),RT(fs,mmap_len,"i64"),RT(fs,mmap_read_bytes,"Vec<u8>"),
    RT(fs,mmap_read_f32,"Vec<f32>"),RT(fs,mmap_read_f16_as_f32,"Vec<f32>"),RT(fs,mmap_read_bf16_as_f32,"Vec<f32>"),
    RT(fs,mmap_advise,"bool"),RT(fs,mmap_lock,"bool"),RT(fs,mmap_close,"()"),
    {"fs::read_dir","clack_fs_read_dir","Result<Vec<String>,String>",FLAG_OUT},
    RT(path,join,"String"),RT(path,parent,"String"),RT(path,file_name,"String"),RT(path,extension,"String"),RT(path,stem,"String"),
    RT(env,args,"Vec<String>"),RT(env,set_var,"()"),RT(env,current_dir,"String"),RT(env,home_dir,"String"),
    RT(env,temp_dir,"String"),RT(env,os,"String"),RT(env,arch,"String"),
    {"env::var","clack_env_var","Option<String>",ENV_OUT},
    {"process::run","clack_proc_run","ClackCmdOutput",RUN}, {"process::shell","clack_proc_shell","i64",DIRECT},
    {"process::exit","exit","()",EXIT_PROC},
    {"process::run_timeout","clack_proc_run_timeout","ClackCmdOutput",RUN_TIMEOUT},
    {"process::run_batch","clack_proc_run_batch","String",DIRECT},
    {"process::pipe_spawn","clack_proc_pipe_spawn","i64",RUN},
    {"process::pipe_write","clack_proc_pipe_write","bool",DIRECT},
    {"process::pipe_read_line","clack_proc_pipe_read_line","Option<String>",ENV_OUT},
    {"process::pipe_close_stdin","clack_proc_pipe_close_stdin","()",DIRECT},
    {"process::pipe_wait","clack_proc_pipe_wait","i64",DIRECT},
    {"process::pipe_kill","clack_proc_pipe_kill","()",DIRECT},
    RT(term,raw_enter,"bool"),RT(term,raw_exit,"()"),RT(term,cols,"i64"),RT(term,rows,"i64"),RT(term,read_key,"String"),
    RT(http,request,"ClackHttpResponse"),RT(http,get,"ClackHttpResponse"),RT(http,post_json,"ClackHttpResponse"),
    RT(http,sse_open,"i64"),RT(http,sse_status,"i64"),RT(http,sse_error,"String"),RT(http,sse_close,"()"),
    {"http::sse_next","clack_http_sse_next","Option<String>",ENV_OUT},
    RT(net,tcp_connect,"i64"),RT(net,tcp_listen,"i64"),RT(net,tcp_accept,"i64"),RT(net,unix_connect,"i64"),
    RT(net,unix_listen,"i64"),RT(net,read,"String"),RT(net,write,"i64"),RT(net,close,"()"),
    {"thread::spawn","clack_thread_spawn","i64",SPAWN},RT(thread,join,"i64"),
    RT(thread,available_parallelism,"i64"),RT(thread,set_affinity,"bool"),
    {"sync::mutex_new","clack_mutex_new","i64",DIRECT},{"sync::mutex_lock","clack_mutex_lock","()",DIRECT},
    {"sync::mutex_unlock","clack_mutex_unlock","()",DIRECT},{"sync::mutex_drop","clack_mutex_drop","()",DIRECT},
    {"sync::channel_new","clack_chan_new","i64",DIRECT},{"sync::channel_send","clack_chan_send","bool",DIRECT},
    {"sync::channel_recv","clack_chan_recv","Option<String>",ENV_OUT},
    {"sync::channel_try_recv","clack_chan_try_recv","Option<String>",ENV_OUT},
    {"sync::channel_close","clack_chan_close","()",DIRECT},{"sync::channel_drop","clack_chan_drop","()",DIRECT},
    {"sync::atomic_new","clack_atomic_new","i64",DIRECT},{"sync::atomic_load","clack_atomic_load","i64",DIRECT},
    {"sync::atomic_store","clack_atomic_store","()",DIRECT},{"sync::atomic_fetch_add","clack_atomic_fetch_add","i64",DIRECT},
    {"sync::atomic_cas","clack_atomic_cas","bool",DIRECT},{"sync::atomic_drop","clack_atomic_drop","()",DIRECT},
    RT(ipc,shm_create,"i64"),RT(ipc,shm_open,"i64"),RT(ipc,shm_write,"bool"),
    RT(ipc,shm_read,"Vec<u8>"),RT(ipc,shm_close,"()"),RT(ipc,shm_unlink,"bool"),
    RT(float,set_flush_denormals,"bool"),RT(float,get_flush_denormals,"bool"),
    RT(ml,f16_to_f32,"f32"),RT(ml,f32_to_f16,"u16"),
    RT(ml,bf16_to_f32,"f32"),RT(ml,f32_to_bf16,"u16"),
    RT(ml,fp8_e4m3_to_f32,"f32"),RT(ml,f32_to_fp8_e4m3,"u8"),
    RT(ml,fp8_e5m2_to_f32,"f32"),RT(ml,f32_to_fp8_e5m2,"u8"),
    RT(ml,dot_f32,"f32"),RT(ml,dot_f64,"f64"),RT(ml,dot_i8,"i64"),RT(ml,dot_q8_f32,"f32"),
    RT(ml,dequant_i8_f32,"Vec<f32>"),RT(ml,dequant_q4_f32,"Vec<f32>"),
    RT(ml,matmul_f32,"Vec<f32>"),RT(ml,softmax_f32,"Vec<f32>"),RT(ml,rmsnorm_f32,"Vec<f32>"),
    RT(ml,gelu_f32,"Vec<f32>"),RT(ml,silu_f32,"Vec<f32>"),
    RT(ml,bytes_to_f32,"Vec<f32>"),RT(ml,f32_to_bytes,"Vec<u8>"),
    {"json::parse","clack_json_parse","Result<Json,String>",PARSE_OUT},
    RT(json,stringify,"String"),RT(json,stringify_pretty,"String"),RT(json,stringify_canonical,"String"),
    {"crypto::sha256::hex","clack_sha256_hex","String",BYTES},
    {"crypto::sha256::str","clack_sha256_str","String",DIRECT},
    {"crypto::sha256::file","clack_sha256_file","Result<String,String>",FLAG_OUT},
    {"encoding::hex::encode","clack_hex_encode","String",BYTES},
    {"encoding::hex::decode","clack_hex_decode","Result<Vec<u8>,String>",FLAG_OUT},
    {"encoding::base64::encode","clack_base64_encode","String",BYTES},
    {"encoding::base64::decode","clack_base64_decode","Result<Vec<u8>,String>",FLAG_OUT},
    RT(time,unix_secs,"i64"),RT(time,unix_ms,"i64"),RT(time,monotonic_ns,"i64"),RT(time,sleep_ms,"()"),
    MATH_FN(sin),MATH_FN(cos),MATH_FN(tan),MATH_FN(asin),MATH_FN(acos),MATH_FN(atan),MATH_FN(atan2),
    MATH_FN(sinh),MATH_FN(cosh),MATH_FN(tanh),MATH_FN(exp),MATH_FN(exp2),MATH_FN(expm1),
    MATH_FN(log),MATH_FN(log2),MATH_FN(log10),MATH_FN(log1p),MATH_FN(erf),MATH_FN(erfc),
    MATH_FN(sqrt),MATH_FN(cbrt),MATH_FN(pow),MATH_FN(hypot),MATH_FN(fma),MATH_FN(copysign),
    MATH_FN(floor),MATH_FN(ceil),MATH_FN(round),MATH_FN(trunc),MATH_FN(abs),MATH_FN(min),MATH_FN(max),MATH_FN(clamp),
    MATH_PRED(isfinite),MATH_PRED(isnan),MATH_PRED(isinf),MATH_PRED(signbit),
    RT(regex,is_match,"bool"),RT(regex,replace_all,"String"),{"unicode::nfc","clack_str_nfc","String",DIRECT},
    {"Json::null","clack_json_null","Json",DIRECT},{"Json::bool","clack_json_bool","Json",DIRECT},
    {"Json::int","clack_json_int","Json",DIRECT},{"Json::float","clack_json_float","Json",DIRECT},
    {"Json::str","clack_json_str","Json",DIRECT},{"Json::array","clack_json_array","Json",DIRECT},
    {"Json::object","clack_json_object","Json",DIRECT},{"String::new","clack_str_new","String",DIRECT},
    {"String::from","clack_str_clone","String",DIRECT},{NULL,NULL,NULL,DIRECT}
};
#undef RT
#undef FS_WRITE
#undef MATH_FN
#undef MATH_PRED
static const Builtin *builtin(Text n) {
    if (starts(n,"std::")) n+=5;
    for (const Builtin *b=builtins;b->name;b++) {
        if (eq(b->name,n)) return b;
        Text sub=strstr(b->name,"::");
        if (strstr(n,"::") && sub && eq(sub+2,n)) return b;
    }
    return NULL;
}
/* How many arguments every method and every function of the library takes, by the type or the module it belongs to: `name:n`, or `name:least-most`.
 * The checks before code generation ask here, too, and tests/trust/test_library_args.sh goes through all of it. */
static const struct { Text of,take; } library_takes[]={
    {"String","len:0 is_empty:0 as_str:0 as_bytes:0 bytes:0 parse_i64:0 parse_f64:0 to_string:0 clone:0 trim:0 to_lower:0 to_upper:0 "
        "to_lowercase:0 to_uppercase:0 lines:0 nfc:0 find:1 rfind:1 contains:1 starts_with:1 ends_with:1 eq:1 split:1 concat:1 push:1 "
        "push_str:1 replace:2 slice:2"},
    {"Vec","len:0 is_empty:0 iter:0 iter_mut:0 into_iter:0 clone:0 clear:0 pop:0 first:0 last:0 get:1 push:1 join:1 insert:2 set:2"},
    {"Map","len:0 is_empty:0 iter:0 iter_mut:0 into_iter:0 clone:0 clear:0 keys:0 get:1 contains:1 contains_key:1 has:1 remove:1 insert:2 "
        "set:2"},
    {"Option","is_some:0 is_none:0 is_ok:0 is_err:0 unwrap:0 unwrap_err:0 clone:0 to_string:0 expect:1 unwrap_or:1"},
    {"Result","is_some:0 is_none:0 is_ok:0 is_err:0 unwrap:0 unwrap_err:0 clone:0 to_string:0 expect:1 unwrap_or:1"},
    {"Json","len:0 clone:0 to_string:0 is_null:0 is_bool:0 is_int:0 is_float:0 is_str:0 is_array:0 is_object:0 as_bool:0 as_i64:0 as_f64:0 "
        "as_str:0 as_string:0 stringify:0 stringify_pretty:0 stringify_canonical:0 is_some:0 is_none:0 is_ok:0 is_err:0 unwrap:0 "
        "unwrap_err:0 expect:1 unwrap_or:1 get:1 at:1 has:1 remove:1 push:1 eq:1 set:2"},
    {"number","clone:0 to_string:0 wrapping_neg:0 wrapping_add:1 wrapping_sub:1 wrapping_mul:1 wrapping_div:1 wrapping_rem:1 wrapping_shl:1 "
        "wrapping_shr:1"},
    {"io::","read_stdin:0 print:1 println:1 eprintln:1 eprint:1 flush:0 is_tty:0 read_line:0"},
    {"fs::","read_to_string:1 read_bytes:1 write:2 write_str:2 write_atomic:2 append:2 append_str:2 create_dir_all:1 remove_file:1 "
        "remove_dir_all:1 copy:2 rename:2 exists:1 is_file:1 is_dir:1 file_size:1 canonicalize:1 mmap_open:1 mmap_len:1 "
        "mmap_read_bytes:3 mmap_read_f32:3 mmap_read_f16_as_f32:3 mmap_read_bf16_as_f32:3 mmap_advise:2 mmap_lock:1 mmap_close:1 "
        "read_dir:1"},
    {"path::","join:2 parent:1 file_name:1 extension:1 stem:1"},
    {"env::","args:0 set_var:2 current_dir:0 home_dir:0 temp_dir:0 os:0 arch:0 var:1"},
    {"process::","run:1-3 shell:1 exit:1 run_timeout:4 run_batch:2 pipe_spawn:1-3 pipe_write:2 pipe_read_line:2 pipe_close_stdin:1 pipe_wait:1 "
        "pipe_kill:1"},
    {"term::","raw_enter:0 raw_exit:0 cols:0 rows:0 read_key:1"},
    {"http::","request:5 get:1 post_json:3 sse_open:5 sse_status:1 sse_error:1 sse_close:1 sse_next:1"},
    {"net::","tcp_connect:3 tcp_listen:2 tcp_accept:1 unix_connect:1 unix_listen:1 read:2 write:2 close:1"},
    {"thread::","spawn:2 join:1 available_parallelism:0 set_affinity:1"},
    {"sync::","mutex_new:0 mutex_lock:1 mutex_unlock:1 mutex_drop:1 channel_new:0 channel_send:2 channel_recv:1 channel_try_recv:1 "
        "channel_close:1 channel_drop:1 atomic_new:1 atomic_load:2 atomic_store:3 atomic_fetch_add:3 atomic_cas:4 atomic_drop:1"},
    {"ipc::","shm_create:2 shm_open:1 shm_write:3 shm_read:3 shm_close:1 shm_unlink:1"},
    {"float::","set_flush_denormals:1 get_flush_denormals:0"},
    {"ml::","f16_to_f32:1 f32_to_f16:1 bf16_to_f32:1 f32_to_bf16:1 fp8_e4m3_to_f32:1 f32_to_fp8_e4m3:1 fp8_e5m2_to_f32:1 f32_to_fp8_e5m2:1 "
        "dot_f32:2 dot_f64:2 dot_i8:2 dot_q8_f32:3 dequant_i8_f32:3 dequant_q4_f32:2 matmul_f32:5 softmax_f32:1 rmsnorm_f32:3 "
        "gelu_f32:1 silu_f32:1 bytes_to_f32:1 f32_to_bytes:1"},
    {"json::","parse:1 stringify:1 stringify_pretty:1 stringify_canonical:1"},
    {"crypto::sha256::","hex:1 str:1 file:1"},
    {"encoding::hex::","encode:1 decode:1"},
    {"encoding::base64::","encode:1 decode:1"},
    {"time::","unix_secs:0 unix_ms:0 monotonic_ns:0 sleep_ms:1"},
    {"math::","sin:1 cos:1 tan:1 asin:1 acos:1 atan:1 atan2:2 sinh:1 cosh:1 tanh:1 exp:1 exp2:1 expm1:1 log:1 log2:1 log10:1 log1p:1 erf:1 "
        "erfc:1 sqrt:1 cbrt:1 pow:2 hypot:2 fma:3 copysign:2 floor:1 ceil:1 round:1 trunc:1 abs:1 min:2 max:2 clamp:3 isfinite:1 "
        "isnan:1 isinf:1 signbit:1"},
    {"regex::","is_match:2 replace_all:3"},
    {"unicode::","nfc:1"},
    {"Json::","null:0 bool:1 int:1 float:1 str:1 array:0 object:0"},
    {"String::","new:0 from:1"},
    {"Vec::","new:0 with_capacity:1"},
    {"Map::","new:0 with_capacity:1"}
};
/* Finds what `of.name(..)` or, with `::` at the end of `of`, `of::name(..)` takes. False when there is none of that name. */
bool clack_library_args(Text of,Text name,int *least,int *most) {
    size_t n=name?strlen(name):0;
    of=string(of)?"String":of && *of=='['?"Vec":integer(of)?"number":of;
    for (size_t i=0;n && i<sizeof(library_takes)/sizeof(library_takes[0]);i++) if (eq(of,library_takes[i].of))
        for (Text at=library_takes[i].take;at;at=strchr(at,' ')) {
            at+=*at==' ';
            if (strncmp(at,name,n) || at[n]!=':') continue;
            char *end; *least=(int)strtol(at+n+1,&end,10); *most=*end=='-'?(int)strtol(end+1,NULL,10):*least;
            return true;
        }
    return false;
}
/* Whether some type of the library has a method of this name. */
bool clack_is_library_method(Text name) {
    int a,b;
    for (size_t i=0;i<sizeof(library_takes)/sizeof(library_takes[0]);i++) if (!strchr(library_takes[i].of,':') && clack_library_args(library_takes[i].of,name,&a,&b)) return true;
    return false;
}
/* The library function a path means, under its full name; NULL when it means none. */
Text clack_library_fn(Text path) { const Builtin *b=builtin(path); return b?b->name:NULL; }
bool clack_is_library_fn(const char *path) { return builtin(path)!=NULL; }
const char *clack_library_type(const char *path) { const Builtin *b=builtin(path); return b?b->ret:NULL; }
static Text join_arg(CG *g,Text args,Text next) { return *args?fmt(g,"%s, %s",args,next):next; }
static Value library(CG *g,Expr *e,const Builtin *b,Text expected) {
    Text name=b->symbol,t=b->ret,args="";
    Value x=unit(),y=unit(),z=unit();
    if ((b->abi==RUN_TIMEOUT && e->arg_count!=4) || (b->abi==SPAWN && e->arg_count!=2)) {
        error(g,e->span,b->abi==SPAWN?"std::thread::spawn expects (fn, arg)":
              "std::process::run_timeout expects (program, args, cwd, timeout_ms)");
        return val(b->abi==SPAWN?"i64":"ClackCmdOutput",b->abi==SPAWN?"0":"(ClackCmdOutput){0}");
    }
    for (int i=0;i<e->arg_count;i++) {
        Text want=(b->abi==RUN || b->abi==RUN_TIMEOUT) && i==1?"Vec<String>":NULL;
        if (b->abi==SPAWN && !i) {
            /* The entry point is a function name, not a value: pass its C
             * symbol. Only the exact fn(i64) -> i64 shape matches ClackThreadFn. */
            Expr *f=e->args[0];
            Text fname=f->kind==EXPR_IDENT || f->kind==EXPR_PATH?path(g,f):"";
            Item *fn=*fname && (f->names_item || !lookup(g->vars,last(fname)).code)?function(g,fname):NULL;
            if (!fn || fn->generic_count || fn->param_count!=1 || !eq(ctype(g,param_type(g,&fn->params[0],NULL)),"int64_t") ||
                !eq(ctype(g,ret_type(g,fn,NULL)),"int64_t")) {
                error(g,f->span,"std::thread::spawn expects a function `fn(i64) -> i64` as its first argument");
                return val("i64","0");
            }
            args=fmt(g,"(ClackThreadFn)%s",symbol(g,fn,NULL));
            g->needs_rt=true;
            continue;
        }
        if (b->abi==MATH && i && integer(x.type) && (eq(name,"min") || eq(name,"max") || eq(name,"clamp"))) want=x.type;
        if (b->abi==BYTES && (e->args[i]->kind==EXPR_ARRAY_LIT || e->args[i]->kind==EXPR_MACRO_CALL)) want="Vec<u8>";
        /* Runtime inputs are borrowed for the duration of the call. The
         * last input needs no snapshot against subsequent argument effects. */
        Value a=i+1==e->arg_count?deref(g,eval(g,e->args[i],want)):argument(g,e->args[i],want);
        if (a.given) a=unwrapped(g,a,e->args[i],false);
        args=join_arg(g,args,a.code);
        if (!i) x=a;
        if (i==1) y=a;
        if (i==2) z=a;
    }
    switch (b->abi) {
    case MATH:
        if (integer(x.type) && (eq(name,"abs") || eq(name,"min") || eq(name,"max") || eq(name,"clamp"))) {
            if (eq(name,"abs")) {
                if (uns(x.type)) return x;
                Text n=fmt(g,"%s < 0 ? clack_neg_i64(%s, %s) : %s",x.code,x.code,loc(g,e),x.code);
                Value v=tmp(g,"i64",n);
                int bits=(int)strtol(x.type+1,NULL,10);
                if (bits && bits<64) line(g,"clack_assert_cond(%s <= INT%d_MAX, \"abs overflow\", %s);",v.code,bits,loc(g,e));
                return eq(x.type,"i64")?v:val(x.type,fmt(g,"((%s)(%s))",ctype(g,x.type),v.code));  /* checked in the line above */
            }
            if (eq(name,"clamp")) return tmp(g,x.type,fmt(g,"%s < %s ? %s : (%s > %s ? %s : %s)",x.code,y.code,y.code,x.code,z.code,z.code,x.code));
            return tmp(g,x.type,fmt(g,"%s %s %s ? %s : %s",x.code,eq(name,"min")?"<":">",y.code,x.code,y.code));
        }
        bool is_f32 = eq(x.type, "f32");
        if (eq(name,"abs") || eq(name,"min") || eq(name,"max")) name=fmt(g,"f%s",name);
        else if (eq(name,"clamp")) {
            if (is_f32) return tmp(g,"f32",fmt(g,"(%s < %s ? %s : (%s > %s ? %s : %s))",x.code,y.code,y.code,x.code,z.code,z.code,x.code));
            name="clack_math_clamp";
        }
        if (is_f32 && !eq(name,"clack_math_clamp")) {
            name = fmt(g,"%sf",name);
            t = "f32";
        }
        break;
    case MATH_BOOL:
        return tmp(g,"bool",fmt(g,"(%s(%s) != 0)",name,args));
    case RUN:
        if (e->arg_count<2) args=join_arg(g,args,tmp(g,"Vec<String>","clack_vec_new(sizeof(ClackString))").code);
        if (e->arg_count<3) args=join_arg(g,args,tmp(g,"String","clack_str_new()").code);
        break;
    case BYTES: args=fmt(g,"(const uint8_t *)%s.data, %s.len",x.code,x.code); break;
    case EXIT_PROC: args=fmt(g,"(int)%s",x.code); break;
    case DIRECT: case RUN_TIMEOUT: case SPAWN: break;
    default: {
        Text h=hint(g,e),ok=arg(g,t,0);
        bool as_option=option(h) || option(expected);
        if (as_option) t=fmt(g,"Option<%s>",ok);
        if (b->abi==ENV_OUT && (result(h) || result(expected))) t="Result<String,String>";
        bool opt=option(t);
        Value r=tmp(g,t,NULL);
        Text tag=fmt(g,"%s.%s",r.code,opt?"is_some":"is_ok"),v=fmt(g,"%s.%s",r.code,opt?"val":"ok");
        Text err=opt?"NULL":fmt(g,"&%s.err",r.code);
        if (b->abi==READ_OUT) line(g,"%s = %s(%s, &%s, %s);",tag,name,args,v,err);
        if (b->abi==WRITE_OUT) line(g,"%s = %s(%s, %s);",tag,name,args,err);
        if (b->abi==ENV_OUT) line(g,"%s = %s(%s);",tag,name,join_arg(g,args,fmt(g,"&%s",v)));
        if (b->abi==FLAG_OUT) line(g,"%s = %s(%s, &%s);",v,name,args,tag);
        if (b->abi==PARSE_OUT) {
            line(g,"%s = %s(%s, %s);",v,name,args,err);
            line(g,"%s = (%s != NULL);",tag,v);
        }
        if (!opt && (b->abi==FLAG_OUT || b->abi==ENV_OUT))
            line(g,"if (!%s) %s.err = clack_str_from_cstr(\"%s failed\");",tag,r.code,b->name);
        if (eq(expected,"bool") || (eq(h,"bool") && !result(expected) && !option(expected))) return val("bool",tag);
        if (!result(expected) && !option(expected) && !empty(ok) &&
            (eq(h,ok) || eq(expected,ok) || (eq(h,"Vec") && generic(ok,"Vec")))) return unwrapped(g,r,e,false);
        r.given=!option(h) && !result(h);
        return r;
    }
    }
    return tmp(g,t,fmt(g,"%s(%s)",name,args));
}
static Value user_call(CG *g,Expr *e,Item *fn,Text owner,Value recv) {
    Text args="";
    int skip=recv.code && fn->param_count?1:0;
    int count=skip+e->arg_count;
    Value *values=count?arena_alloc(&g->mem,sizeof(Value)*(size_t)count):NULL;
    if (skip) {
        Text t=param_type(g,&fn->params[0],owner);
        Value x=adapt(g,recv,t,e->lhs?e->lhs:e->callee);
        values[0]=x.movable?x:copy(g,x);
    }
    for (int i=0;i<e->arg_count;i++) {
        Text t=i+skip<fn->param_count?param_type(g,&fn->params[i+skip],owner):NULL;
        TypeExpr *pt=i+skip<fn->param_count?fn->params[i+skip].type:NULL;
        if (pt && pt->kind==TY_REF && pt->inner && pt->inner->kind==TY_INFER) t="&_";  /* a C pointer to whatever it is */
        Expr *a=e->args[i];
        if (pt && pt->kind==TY_REF && pt->is_mut && known(t) && !eq(t,"&_") && a->kind==EXPR_UNARY && a->op==TOK_AMP && a->is_mut_ref) {
            /* `&mut place`: the place itself is lent, so it must be exactly of the type written to. */
            Value x=expr(g,a,t);
            if (*x.type=='&' && strspn(x.type,"&")!=strspn(t,"&")) error(g,a->span,fmt(g,"type mismatch: expected &mut %s, found &mut %s",t+1,x.type+1));
            x=adapt(g,x,t,a);
            values[i+skip]=x.movable?x:copy(g,x);
            continue;
        }
        values[i+skip]=argument(g,a,t);
    }
    /* Delay transfer until all arguments have succeeded (a later ? may exit). */
    for (int i=0;i<count;i++) {
        Value v=values[i];
        if (fn->body && !fn->is_extern_c) v=transfer(g,v);
        args=join_arg(g,args,v.code);
    }
    return tmp(g,ret_type(g,fn,owner),fmt(g,"%s(%s)",symbol(g,fn,owner),args));
}
static Value construct(CG *g,Expr *e,Text n,Text expected) {
    bool opt=eq(n,"Some") || eq(n,"None"),err=eq(n,"Err"),none=eq(n,"None");
    Text t=expected;
    if (!(opt?option(t):result(t))) t=made(g,e);
    if (!(opt?option(t):result(t)) || !known(arg(g,t,0)) || (!opt && !known(arg(g,t,1)))) t=NULL;
    Text want=arg(g,t,err?1:0);
    Value v=unit();
    if (e->arg_count) v=eval(g,e->args[0],want);
    if (!t) {
        if (opt) t=fmt(g,"Option<%s>",none?open_type(g,e,0,"i64"):v.type);
        else t=err?fmt(g,"Result<%s,%s>",open_type(g,e,0,"i64"),v.type):fmt(g,"Result<%s,%s>",v.type,open_type(g,e,1,"String"));
    }
    if (none) return tmp(g,t,NULL);
    v=transfer(g,v);
    return tmp(g,t,fmt(g,"{ .%s = %s, .%s = %s }",opt?"is_some":"is_ok",err?"false":"true",opt?"val":(err?"err":"ok"),v.code));
}
static Value record(CG *g,Expr *e,Item *it,EnumVariant *v,int tag) {
    Value x=tmp(g,it->name,NULL);
    Text dest=x.code;
    if (v) {
        line(g,"%s.tag = %d;",dest,tag);
        dest=fmt(g,"%s.u.%s",dest,ident(g,v->name));
        for (int i=0;i<v->tuple_count && i<e->arg_count;i++) {
            Value a=eval(g,e->args[i],type(g,v->tuple_types[i]));
            line(g,"%s.f%d = %s;",dest,i,transfer(g,a).code);
        }
    }
    for (int i=0;i<e->field_count;i++) {
        FieldInit *f=&e->fields[i];
        StructField *sf=field(v?v->struct_fields:it->fields,v?v->struct_field_count:it->field_count,f->name);
        if (sf && sf->is_ghost) continue;
        Value a=f->value?eval(g,f->value,sf?type(g,sf->type):NULL):lookup(g->vars,f->name);
        if (a.code) line(g,"%s.%s = %s;",dest,ident(g,f->name),transfer(g,a).code);
    }
    return x;
}
static Value named(CG *g,Expr *e,Text want) {
    bool call=e->kind==EXPR_CALL;
    Text full=path(g,call && e->callee?e->callee:e),owner=NULL;
    if (!*full && call) full=path(g,e->lhs);
    if (!*full && e->kind==EXPR_STRUCT_LIT) full=path(g,operand(e));
    if (!*full && e->method_name) full=e->method_name;
    Text n=last(full);
    if (n-full>=2) owner=canon(g,last(arena_strndup(&g->mem,full,(size_t)(n-full-2))));
    if (!call && e->kind!=EXPR_STRUCT_LIT) {
        Value x=n==full && !e->names_item?lookup(g->vars,n):(Value){0};  /* a path names an item, whatever variables there are */
        if (x.code) return x;
        Item *c=e->names_item || n==full?find(g->p->all_consts,g->p->const_count,n):NULL;
        if (c && c->init_expr) {  /* a constant is worked out where it was written: no variable here can stand in for its names */
            Binding *here=g->vars; g->vars=NULL;
            x=expr(g,c->init_expr,c->value_type?type(g,c->value_type):want); g->vars=here;
            return x;
        }
        if (integer(owner) && (eq(n,"MAX") || eq(n,"MIN"))) {
            int bits=(int)strtol(owner+1,NULL,10);
            return val(owner,uns(owner) && eq(n,"MIN")?"0":fmt(g,"%sINT%d_%s",uns(owner)?"U":"",bits?bits:64,n));
        }
    }
    if ((!owner || eq(owner,"Option") || eq(owner,"Result")) &&
        (eq(n,"Some") || eq(n,"None") || eq(n,"Ok") || eq(n,"Err"))) return construct(g,e,n,want);
    Expr *named=e->callee?e->callee:e->lhs;
    bool ours=call && named && named->names_item;  /* a function of the program with that name */
    if (call && eq(n,"new") && !owner && !ours && e->arg_count) return expr(g,e->args[0],want);
    if (call && eq(n,"old") && !owner && !ours && e->arg_count) {
        Binding *save_vars=g->vars; g->vars=g->old;
        Value x=expr(g,e->args[0],want); g->vars=save_vars;
        return x;
    }
    if (call && (eq(owner,"Vec") || eq(owner,"Map") || generic(owner,"Vec") || generic(owner,"Map")) &&
        (eq(n,"new") || eq(n,"with_capacity"))) {
        bool map=eq(owner,"Map") || generic(owner,"Map");
        Text base=map?"Map":"Vec";
        Text t=generic(want,base)?want:generic(owner,base)?opened(g,owner,e,true):made(g,e);
        if (!generic(t,base) || !known(arg(g,t,map?1:0))) t=fmt(g,map?"Map<String,%s>":"Vec<%s>",open_type(g,e,0,"i64"));
        Text ct=storage(g,elem(g,t));
        if (!map && e->arg_count) {
            Value cap=eval(g,e->args[0],"usize");
            return tmp(g,t,fmt(g,"clack_vec_with_cap(sizeof(%s), %s)",ct,cap.code));
        }
        return tmp(g,t,fmt(g,"clack_%s_new(sizeof(%s))",map?"map":"vec",ct));
    }
    const Builtin *b=call?builtin(full):NULL;
    if (b) return library(g,e,b,want);
    Item *it=user_type(g,owner?owner:prefer(want,hint(g,e)));
    int tag=0;
    EnumVariant *v=variant(it,n,&tag);
    if (v) return record(g,e,it,v,tag);
    if (e->kind==EXPR_STRUCT_LIT) {
        it=user_type(g,canon(g,n));
        if (!it) it=user_type(g,prefer(hint(g,e),want));
        if (it) return record(g,e,it,NULL,0);
    }
    if (call) {
        Item *fn=owner?method(g,owner,n):NULL;
        if (!fn) { fn=function(g,full); owner=NULL; }
        if (fn) return user_call(g,e,fn,owner,val(NULL,NULL));
        for (int i=0;i<g->p->module_count;i++) {
            ModuleAst *m=g->p->modules[i];
            for (int j=0;j<m->item_count;j++) {
                Item *u=m->items[j];
                if (u->kind!=ITEM_USE || !u->use_path) continue;
                Text imported=eq(last(u->use_path),n)?u->use_path:fmt(g,"%s::%s",u->use_path,n);
                b=builtin(imported);
                if (b) return library(g,e,b,want);
            }
        }
    }
    error(g,e->span,fmt(g,"cannot lower name '%s' to C",full));
    return val("i64","0");
}

static Value as_string(CG *g,Value x,Text spec) {
    x=deref(g,x);
    Text t=x.type,s=x.code;
    if (string(t)) return x;
    if (eq(t,"Json")) return tmp(g,"String",fmt(g,"clack_json_stringify(%s)",s));
    if (eq(t,"bool")) return tmp(g,"String",fmt(g,"clack_str_from_bool(%s)",s));
    if (empty(t)) return tmp(g,"String","clack_str_from_cstr(\"()\")");
    if (eq(t,"char")) {
        Value str=tmp(g,"String","clack_str_new()");
        Text ch=copy(g,x).code;
        line(g,"if (%s > 0x10ffff || (%s >= 0xd800 && %s <= 0xdfff)) %s = 0xfffd;",ch,ch,ch,ch);
        line(g,"if (%s <= 0x7f) {",ch); g->indent++;
        line(g,"clack_str_push_char(&%s, (char)%s);",str.code,ch);
        for (int n=2;n<=4;n++) {
            g->indent--;
            if (n==4) line(g,"} else {");
            else line(g,"} else if (%s <= 0x%x) {",ch,n==2?0x7ff:0xffff);
            g->indent++;
            line(g,"clack_str_push_char(&%s, (char)(0x%x | (%s >> %d)));",str.code,n==2?0xc0:n==3?0xe0:0xf0,ch,6*(n-1));
            for (int j=n-2;j>=0;j--)
                line(g,"clack_str_push_char(&%s, (char)(0x80 | ((%s >> %d) & 63)));",str.code,ch,6*j);
        }
        g->indent--; line(g,"}");
        return str;
    }
    if (spec && *spec) {
        size_t n=strspn(spec,"0123456789");
        if (spec[n]=='.') {
            n++;
            n+=strspn(spec+n,"0123456789");
        }
        if ((integer(t) || floating(t)) && n<=5 && ((!spec[n] && n) || eq(spec+n,"x") || eq(spec+n,"X"))) {
            Text width=arena_strndup(&g->mem,spec,n);
            bool hex=spec[n]!=0,fp=floating(t) || strchr(width,'.');
            Text conv=fp?"f":(hex?(spec[n]=='x'?"llx":"llX"):(uns(t)?"llu":"lld"));
            Text cast=fp?"double":(hex || uns(t)?"unsigned long long":"long long");
            return tmp(g,"String",fmt(g,"clack_str_fmt(\"%%%s%s\", (%s)%s)",width,conv,cast,s));
        }
    }
    if (integer(t) || floating(t)) return tmp(g,"String",fmt(g,"clack_str_from_%s(%s)",floating(t)?"f64":(uns(t)?"u64":"i64"),s));
    if (option(t) || result(t)) {
        bool opt=option(t);
        Value out=tmp(g,"String",NULL);
        line(g,"if (%s.%s) {",s,opt?"is_some":"is_ok"); g->indent++;
        Drop *mark=g->drops;
        Value a=as_string(g,val(arg(g,t,0),fmt(g,"%s.%s",s,opt?"val":"ok")),NULL);
        line(g,"%s = clack_str_fmt(\"%s(%%s)\", %s.data);",out.code,opt?"Some":"Ok",a.code);
        leave(g,mark);
        g->indent--; line(g,"} else {"); g->indent++;
        if (opt) line(g,"%s = clack_str_from_cstr(\"None\");",out.code);
        else {
            Value b=as_string(g,val(arg(g,t,1),fmt(g,"%s.err",s)),NULL);
            line(g,"%s = clack_str_fmt(\"Err(%%s)\", %s.data);",out.code,b.code);
        }
        leave(g,mark);
        g->indent--; line(g,"}");
        return out;
    }
    return tmp(g,"String",fmt(g,"clack_str_from_cstr(%s)",quote(g,t)));
}
static Value vector_literal(CG *g,Expr *e,Text want) {
    Text t=generic(want,"Vec")?want:made(g,e);
    Text et=arg(g,t,0);
    bool repeat=e->kind==EXPR_ARRAY_REPEAT || (e->kind==EXPR_MACRO_CALL && e->op==TOK_SEMI);
    Expr *first=e->arg_count?e->args[0]:e->lhs;
    Value a=unit();
    if (first) a=part(g,first,known(et)?et:NULL);
    if (!known(et)) et=first?a.type:open_type(g,e,0,"i64");
    if (first && (!eq(et,a.type) || empty(et))) { error(g,e->span,"invalid vector element type"); return unit(); }
    t=fmt(g,"Vec<%s>",et);
    Value v=unit();
    if (repeat) {
        Expr *count=e->arg_count>1?e->args[1]:e->rhs;
        Value n=count?argument(g,count,"usize"):val("usize",literal(g,e->int_val,"usize"));
        v=tmp(g,t,fmt(g,"clack_vec_with_cap(sizeof(%s), %s)",storage(g,et),n.code));
        Text i=fresh(g);
        line(g,"for (size_t %s = 0; %s < %s; ++%s) {",i,i,n.code,i); g->indent++;
        Value item=local(g,et,duplicate(g,et,a.code));
        line(g,"clack_vec_push_raw(&%s, &%s);",v.code,item.code);
        g->indent--; line(g,"}");
    } else {
        v=tmp(g,t,e->arg_count?fmt(g,"clack_vec_with_cap(sizeof(%s), %d)",storage(g,et),e->arg_count):
                  fmt(g,"clack_vec_new(sizeof(%s))",storage(g,et)));
        for (int i=0;i<e->arg_count;i++) {
        if (i) a=argument(g,e->args[i],et);
        if (!eq(a.type,et)) { error(g,e->span,"vector element type mismatch"); break; }
        line(g,"clack_vec_push_raw(&%s, &%s);",v.code,transfer(g,a).code);
        }
    }
    return v;
}
/* The raw setters only overwrite bytes. Dispose the old value after
 * evaluating both arguments, so they can safely read the same slot. */
static void drop_element(CG *g,Expr *e,Value x,Value key) {
    Text et=elem(g,x.type);
    if (!managed(g,et)) return;
    Text ct=storage(g,et),p=fresh(g);
    if (generic(x.type,"Map")) line(g,"%s *%s = clack_map_get_raw(&%s, %s);",ct,p,x.code,key.code);
    else line(g,"%s *%s = clack_vec_get_raw(&%s, %s, %s);",ct,p,x.code,key.code,loc(g,e));
    line(g,"if (%s) {",p); g->indent++;
    drop(g,val(et,fmt(g,"(*%s)",p)));
    g->indent--; line(g,"}");
}
static Value container_method(CG *g,Expr *e,Value x,Text n) {
    bool map=generic(x.type,"Map");
    Text et=elem(g,x.type),ct=storage(g,et),s=x.code;
    if (eq(n,"len")) return val("usize",fmt(g,"%s.len",s));
    if (eq(n,"is_empty")) return val("bool",fmt(g,"(%s.len == 0)",s));
    if (eq(n,"iter") || eq(n,"iter_mut") || eq(n,"into_iter")) return x;
    if (eq(n,"clone")) return copy(g,x);
    if (map && eq(n,"keys")) return tmp(g,"Vec<String>",fmt(g,"clack_map_keys(&%s)",s));
    if (eq(n,"clear")) {
        if (map || managed(g,et)) {
            drop(g,x);
            line(g,"%s = clack_%s_new(sizeof(%s));",s,map?"map":"vec",ct);
        } else line(g,"clack_vec_clear(&%s);",s);
        return unit();
    }
    Value a=unit();
    if (open_itself(et) && e->arg_count && (eq(n,"push") || eq(n,"insert") || eq(n,"set"))) {  /* a `&x` that goes in stays a reference */
        Expr *in=e->args[e->arg_count-1];
        if (in->kind!=EXPR_INT) settle(g,et,hint(g,in));
    }
    if (e->arg_count) a=argument(g,e->args[0],map || eq(n,"join")?"String":(eq(n,"push")?et:"usize"));
    if (eq(n,"join")) {
        if (!string(et)) { error(g,e->span,"join requires a vector of strings"); return unit(); }
        return tmp(g,"String",fmt(g,"clack_str_join(%s, %s)",s,a.code));
    }
    if (map && eq(n,"remove")) drop_element(g,e,x,a);
    if (map && (eq(n,"contains") || eq(n,"contains_key") || eq(n,"has") || eq(n,"remove")))
        return tmp(g,"bool",fmt(g,"clack_map_%s(&%s, %s)",eq(n,"remove")?"remove":"contains",s,a.code));
    if (eq(n,"push") || eq(n,"insert") || eq(n,"set")) {
        Value v=e->arg_count>1?argument(g,e->args[1],et):a;
        settle(g,et,v.type);
        if (!eq(et,v.type)) { error(g,e->span,"container element type mismatch"); return unit(); }
        v=transfer(g,v);
        if (!eq(n,"push")) drop_element(g,e,x,a);
        if (map) line(g,"clack_map_set_raw(&%s, %s, &%s);",s,a.code,v.code);
        else if (eq(n,"push")) line(g,"clack_vec_push_raw(&%s, &%s);",s,v.code);
        else line(g,"clack_vec_set_raw(&%s, %s, &%s, %s);",s,a.code,v.code,loc(g,e));
        return unit();
    }
    if (eq(n,"get") || eq(n,"pop") || eq(n,"first") || eq(n,"last")) {
        Value opt=tmp(g,fmt(g,e->lends==LENDS_PLACE?"Option<&%s>":"Option<%s>",et),NULL);
        if (e->lends==LENDS_PLACE) {  /* where the element is, not a second one */
            Text at=eq(n,"last")?fmt(g,"(%s.len - 1)",s):a.code;
            if (map) line(g,"%s.val = clack_map_get_raw(&%s, %s);",opt.code,s,a.code);
            else line(g,"%s.val = %s < %s.len ? &((%s *)%s.data)[%s] : NULL;",opt.code,at,s,ct,s,at);
            line(g,"%s.is_some = %s.val != NULL;",opt.code,opt.code);
        } else if (map) {
            Text p=fresh(g);
            line(g,"%s *%s = clack_map_get_raw(&%s, %s);",ct,p,s,a.code);
            line(g,"%s.is_some = (%s != NULL);",opt.code,p);
            line(g,"if (%s) %s.val = %s;",p,opt.code,duplicate(g,et,fmt(g,"*%s",p)));
        } else if (eq(n,"pop")) line(g,"%s.is_some = clack_vec_pop_raw(&%s, &%s.val);",opt.code,s,opt.code);
        else {
            Text idx=eq(n,"last")?fmt(g,"(%s.len - 1)",s):a.code;
            line(g,"%s.is_some = (%s < %s.len);",opt.code,idx,s);
            line(g,"if (%s.is_some) %s.val = %s;",opt.code,opt.code,duplicate(g,et,fmt(g,"((%s *)%s.data)[%s]",ct,s,idx)));
        }
        return opt;
    }
    error(g,e->span,fmt(g,"unknown container method '%s'",n));
    return unit();
}
static Value string_method(CG *g,Expr *e,Value x,Text n,Text expected) {
    Text s=x.code;
    int takes,most;  /* the type checker has said so already, where it knew that this is a String */
    if (!clack_library_args("String",n,&takes,&most)) { error(g,e->span,fmt(g,"String has no method '%s'",n)); return unit(); }
    if (takes!=e->arg_count) { error(g,e->span,fmt(g,"String method '%s' takes %d argument%s",n,takes,takes==1?"":"s")); return unit(); }
    if (eq(n,"len")) return val("usize",fmt(g,"%s.len",s));
    if (eq(n,"is_empty")) return val("bool",fmt(g,"(%s.len == 0)",s));
    if (eq(n,"as_str")) return x;
    if (eq(n,"as_bytes") || eq(n,"bytes")) {
        return tmp(g,"Vec<u8>",fmt(g,"clack_str_to_bytes(%s)",s));
    }
    if (eq(n,"parse_i64") || eq(n,"parse_f64")) {
        Text t=n+6;
        bool res=result(expected) || result(hint(g,e));
        Value r=tmp(g,res?fmt(g,"Result<%s,String>",t):fmt(g,"Option<%s>",t),NULL);
        line(g,"%s.%s = clack_str_%s(%s, &%s.%s);",r.code,res?"is_ok":"is_some",n,s,r.code,res?"ok":"val");
        if (res) line(g,"if (!%s.is_ok) %s.err = clack_str_from_cstr(\"invalid %s\");",r.code,r.code,t);
        if ((!option(expected) && !result(expected) && eq(hint(g,e),t)) || eq(expected,t)) return unwrapped(g,r,e,false);
        r.given=!option(hint(g,e)) && !result(hint(g,e));
        return r;
    }
    Text args=s;
    for (int i=0;i<e->arg_count;i++) {
        Value a=argument(g,e->args[i],NULL);
        if (eq(a.type,"char")) {
            a=as_string(g,a,NULL);
            if (eq(n,"push")) n="push_str";
        }
        args=join_arg(g,args,a.code);
    }
    if (eq(n,"find") || eq(n,"rfind")) {
        Value i=tmp(g,"i64",fmt(g,"clack_str_%s(%s)",n,args));
        Text t=option(expected)?expected:hint(g,e);
        if (option(t)) return tmp(g,t,fmt(g,"{ .is_some = %s >= 0, .val = (%s)%s }",i.code,storage(g,arg(g,t,0)),i.code));
        return i;
    }
    if (eq(n,"to_lowercase")) n="to_lower";
    if (eq(n,"to_uppercase")) n="to_upper";
    if (eq(n,"to_string")) n="clone";
    if (eq(n,"push") || eq(n,"push_str")) return tmp(g,"()",fmt(g,"clack_str_%s(&%s)",eq(n,"push")?"push_char":"push_str",args));
    Text ret="String";
    if (eq(n,"contains") || eq(n,"starts_with") || eq(n,"ends_with") || eq(n,"eq")) ret="bool";
    if (eq(n,"split") || eq(n,"lines")) ret="Vec<String>";
    return tmp(g,ret,fmt(g,"clack_str_%s(%s)",ident(g,n),args));
}
static Value json_method(CG *g,Expr *e,Value x,Text n,Text expected) {
    static Text const kinds[]={"null","bool","int","float","str","array","object"};
    static Text const tags[]={"NULL","BOOL","INT","FLOAT","STR","ARRAY","OBJECT"};
    Text s=x.code;
    if (starts(n,"is_")) for (int i=0;i<7;i++) if (eq(n+3,kinds[i])) {
        if (!i) return val("bool",fmt(g,"(!%s || %s->kind == CLACK_JSON_NULL)",s,s));
        return val("bool",fmt(g,"(%s && %s->kind == CLACK_JSON_%s)",s,s,tags[i]));
    }
    if (starts(n,"as_")) {
        int i=eq(n,"as_bool")?1:eq(n,"as_i64")?2:eq(n,"as_f64")?3:4;
        Text t=i==4?"String":n+3;
        Text ok=fmt(g,"(%s && %s->kind == CLACK_JSON_%s)",s,s,tags[i]);
        Text data=fmt(g,"%s->u.%c",s," bifs"[i]);
        if (i==3) {
            ok=fmt(g,"(%s && (%s->kind == CLACK_JSON_INT || %s->kind == CLACK_JSON_FLOAT))",s,s,s);
            data=fmt(g,"(%s->kind == CLACK_JSON_INT ? (double)%s->u.i : %s->u.f)",s,s,s);
        }
        if (option(expected) || option(hint(g,e))) {
            Value r=tmp(g,fmt(g,"Option<%s>",t),NULL);
            line(g,"%s.is_some = %s;",r.code,ok);
            line(g,"if (%s.is_some) %s.val = %s;",r.code,r.code,duplicate(g,t,data));
            return r;
        }
        line(g,"clack_assert_cond(%s, \"Json type mismatch\", %s);",ok,loc(g,e));
        return val(t,data);
    }
    Text args=s,ret="Json",fn=n;
    for (int i=0;i<e->arg_count;i++) {
        Value a=argument(g,e->args[i],NULL);
        if ((eq(n,"push") || eq(n,"set")) && i==e->arg_count-1) a=transfer(g,a);
        args=join_arg(g,args,a.code);
    }
    if (eq(n,"push")) { fn="array_push"; ret="()"; }
    if (eq(n,"set")) { fn="object_set"; ret="()"; }
    if (eq(n,"get")) fn="object_get";
    if (eq(n,"has")) { fn="object_has"; ret="bool"; }
    if (eq(n,"remove")) { fn="object_remove"; ret="bool"; }
    if (eq(n,"at")) fn="array_get";
    if (eq(n,"eq")) ret="bool";
    if (eq(n,"len")) ret="usize";
    if (starts(n,"stringify")) ret="String";
    Text call=fmt(g,"clack_json_%s(%s)",ident(g,fn),args);
    if (eq(n,"get") || eq(n,"at")) {
        Value r=local(g,ret,call); /* borrowed child of the receiver */
        if (option(expected) || option(hint(g,e)))
            return tmp(g,"Option<Json>",fmt(g,"{ .is_some = %s != NULL, .val = clack_json_clone(%s) }",r.code,r.code));
        return r;
    }
    return tmp(g,ret,call);
}
static Value method_call(CG *g,Expr *e,Text want) {
    Expr *recv=e->lhs?e->lhs:e->callee?e->callee:e->rhs;
    Text n=e->method_name?e->method_name:last(path(g,e));
    if (recv && recv->kind==EXPR_FIELD && !*n) {
        n=recv->method_name?recv->method_name:path(g,recv);
        recv=operand(recv);
    }
    Text context=NULL;
    if (recv && (eq(n,"is_some") || eq(n,"is_none") || eq(n,"is_ok") || eq(n,"is_err") ||
                 eq(n,"unwrap") || eq(n,"unwrap_or") || eq(n,"unwrap_err") || eq(n,"expect"))) {
        if (recv->kind==EXPR_CALL) {
            const Builtin *b=builtin(path(g,recv->callee?recv->callee:recv));
            if (b && (option(b->ret) || result(b->ret))) context=b->ret;
        }
        if (recv->kind==EXPR_METHOD_CALL) {
            Text inner=recv->method_name;
            if (eq(inner,"find") || eq(inner,"rfind")) context="Option<usize>";
            if (eq(inner,"get") || eq(inner,"at")) context="Option<Json>";
            if (eq(inner,"parse_i64") || eq(inner,"parse_f64") || starts(inner,"as_"))
                context=eq(n,"is_ok") || eq(n,"is_err")?"Result<_,String>":"Option<_>";
        }
    }
    Value on=expr(g,recv,context),x=deref(g,on);
    Text t=x.type,s=x.code;
    Item *fn=method(g,t,n);
    if (fn) return user_call(g,e,fn,t,on.type && *on.type=='&'?on:x);  /* a reference stays one: what it refers to is not copied */
    if (eq(n,"unwrap") || eq(n,"expect") || eq(n,"unwrap_err")) return unwrapped(g,x,e,eq(n,"unwrap_err"));
    if (eq(n,"is_some") || eq(n,"is_none") || eq(n,"is_ok") || eq(n,"is_err")) {
        if (!option(t) && !result(t) && !eq(t,"Json")) {
            error(g,e->span,"predicate requires an Option or Result value");
            return val("bool","false");
        }
        Text pred=option(t)?fmt(g,"%s.is_some",s):result(t)?fmt(g,"%s.is_ok",s):eq(t,"Json")?fmt(g,"(%s != NULL)",s):"true";
        return val("bool",fmt(g,"%s%s",eq(n,"is_none") || eq(n,"is_err")?"!":"",pred));
    }
    if (eq(n,"unwrap_or") && e->arg_count) {
        if (!option(t) && !result(t)) {
            if (eq(t,"Json")) {
                Value a=argument(g,e->args[0],"Json");
                return local(g,t,fmt(g,"%s ? %s : %s",s,s,a.code));
            }
            return x;
        }
        Text v=arg(g,t,0);
        Value a=argument(g,e->args[0],v);
        return local(g,v,fmt(g,"%s.%s ? %s.%s : %s",s,option(t)?"is_some":"is_ok",s,option(t)?"val":"ok",a.code));
    }
    if ((option(t) || result(t)) && !eq(n,"clone")) {
        x=eq(n,"to_string")?unwrapped(g,x,e,false):given(g,x,e,NULL); t=x.type; s=x.code;  /* their one method that is the value's own */
    }
    if (eq(n,"to_string") && !string(t)) return as_string(g,x,NULL);
    if (string(t)) return string_method(g,e,x,n,want);
    if (eq(t,"Json")) return json_method(g,e,x,n,want);
    if (generic(t,"Vec") || generic(t,"Map")) return container_method(g,e,x,n);
    if (eq(n,"clone")) return copy(g,x);
    if (eq(n,"wrapping_neg")) return binary(g,e,TOK_MINUS,val(t,"0"),x,true);
    if (starts(n,"wrapping_") && e->arg_count) {
        Text op_name=n+9;
        TokenKind op=eq(op_name,"add")?TOK_PLUS:eq(op_name,"sub")?TOK_MINUS:eq(op_name,"shl")?TOK_SHL:
                     eq(op_name,"shr")?TOK_SHR:eq(op_name,"div")?TOK_SLASH:eq(op_name,"rem")?TOK_PERCENT:TOK_STAR;
        Value a=copy(g,x), b=argument(g,e->args[0],t);
        if (op==TOK_SLASH || op==TOK_PERCENT) {
            if (op==TOK_SLASH && !uns(t)) {
                int bits=(int)strtol(t+1,NULL,10);
                Text min=fmt(g,"INT%d_MIN",bits?bits:64);
                return tmp(g,t,fmt(g,"(%s == %s && %s == -1) ? %s : clack_div_i64(%s, %s, %s)",a.code,min,b.code,min,a.code,b.code,loc(g,e)));
            }
            return binary(g,e,op,a,b,false);
        }
        return binary(g,e,op,a,b,true);
    }
    error(g,e->span,fmt(g,"cannot resolve method %s.%s",t,n));
    return unit();
}

/* Format strings are not C format strings. Emit literal chunks as data, and
 * build a bounded printf conversion only from a validated numeric specifier. */
static Value format_args(CG *g,Expr *e,int start) {
    if (start>=e->arg_count) return tmp(g,"String","clack_str_new()");
    Expr *first=e->args[start];
    if (first->kind!=EXPR_STR) return as_string(g,expr(g,first,NULL),NULL);
    Text f=first->str_val?first->str_val:"";
    int count=e->arg_count-start-1;
    Value *args=count?arena_alloc(&g->mem,sizeof(Value)*(size_t)count):NULL;
    for (int i=0;i<count;i++) args[i]=argument(g,e->args[start+1+i],NULL);
    Value buf=tmp(g,"String","clack_str_new()");
    int next=0;
    while (*f) {
        if ((*f=='{' || *f=='}') && f[1]==*f) {
            line(g,"clack_str_push_char(&%s, '%c');",buf.code,*f); f+=2;
        } else if (*f=='{' && strchr(f,'}')) {
            Text end=strchr(f,'}');
            Text colon=memchr(f,':',(size_t)(end-f));
            Text key=arena_strndup(&g->mem,f+1,(size_t)((colon?colon:end)-(f+1)));
            Text spec=colon?arena_strndup(&g->mem,colon+1,(size_t)(end-colon-1)):NULL;
            Value a=val(NULL,NULL);
            if (*key && !isdigit((unsigned char)*key)) a=lookup(g->vars,key);
            else {
                long index=*key?strtol(key,NULL,10):next++;
                if (index>=0 && index<count) a=args[index];
            }
            if (!a.code) error(g,e->span,"missing format argument");
            else {
                Value text=as_string(g,a,spec);
                line(g,"clack_str_push_str(&%s, %s);",buf.code,text.code);
            }
            f=end+1;
        } else {
            Text begin=f++;
            while (*f && *f!='{' && *f!='}') f++;
            line(g,"clack_str_push_cstr(&%s, %s);",buf.code,quote_n(g,begin,(size_t)(f-begin)));
        }
    }
    return buf;
}
static Value macro_call(CG *g,Expr *e,Text expected) {
    Text n=e->method_name?e->method_name:path(g,e);
    if (!*n && e->callee) n=path(g,e->callee);
    if (!*n && e->lhs) n=path(g,e->lhs);
    n=last(n);
    if (*n && n[strlen(n)-1]=='!') n=arena_strndup(&g->mem,n,strlen(n)-1);
    if (eq(n,"vec")) {
        if (e->arg_count==1 && e->args[0]->kind==EXPR_ARRAY_REPEAT) return vector_literal(g,e->args[0],expected);
        return vector_literal(g,e,expected);
    }
    if (eq(n,"include_str")) {
        Text p=e->arg_count?e->args[0]->str_val:NULL;
        if (!p) { error(g,e->span,"include_str! requires a literal path"); return unit(); }
        char dir[4096], joined[8192];
        if (*p!='/' && *p!='\\' && !(p[0] && p[1]==':')) {
            clack_dirname(file(g,e->span),dir,sizeof dir);
            clack_path_join_buf(dir,p,joined,sizeof joined); p=joined;
        }
        size_t size=0;
        char *data=clack_read_file_all(p,&size);
        if (!data) { error(g,e->span,fmt(g,"cannot include %s",p)); return unit(); }
        Text lit=quote_n(g,data,size);
        free(data);
        return tmp(g,"String",fmt(g,"clack_str_from_len(%s, %zu)",lit,size));
    }
    if (eq(n,"cfg")) {
        Expr *a=e->arg_count?e->args[0]:NULL;
        Text key=path(g,a),v=key;
        if (a && a->rhs) { key=path(g,a->lhs); v=path(g,a->rhs); }
        if (eq(v,"debug_assertions")) return val("bool",g->opt->release_mode?"false":"true");
        if (eq(v,"test")) return val("bool",g->opt->emit_test_runner?"true":"false");
        if (eq(v,"unix")) return val("bool","(strcmp(CLACK_OS_NAME, \"windows\") != 0)");
        return val("bool",fmt(g,"(strcmp(%s, %s) == 0)",eq(key,"target_arch") || eq(v,"x86_64") || eq(v,"aarch64")?"CLACK_ARCH_NAME":"CLACK_OS_NAME",quote(g,v)));
    }
    if (eq(n,"assert") || eq(n,"assert_eq") || eq(n,"assert_ne") || eq(n,"prove") || eq(n,"debug_assert")) {
        if (eq(n,"debug_assert") && g->opt->release_mode) return unit();
        int arity=eq(n,"assert_eq") || eq(n,"assert_ne")?2:1;
        if (e->arg_count<arity) { error(g,e->span,"not enough assertion arguments"); return unit(); }
        Value a=argument(g,e->args[0],arity==1?"bool":NULL);
        if (arity==2) {
            Value b=argument(g,e->args[1],a.type);
            a=binary(g,e,eq(n,"assert_eq")?TOK_EQEQ:TOK_NEQ,a,b,false);
        }
        if (e->arg_count>arity) {
            line(g,"if (!(%s)) {",a.code); g->indent++;
            Drop *mark=g->drops;
            Value msg=format_args(g,e,arity);
            line(g,"clack_panic(%s.data, %s);",msg.code,loc(g,e));
            g->drops=mark;
            g->indent--; line(g,"}");
        } else line(g,"clack_assert_cond(%s, \"%s! failed\", %s);",a.code,n,loc(g,e));
        return unit();
    }
    Value s=format_args(g,e,0);
    if (eq(n,"format")) return s;
    if (eq(n,"panic")) line(g,"clack_panic(%s.data, %s);",s.code,loc(g,e));
    else if (eq(n,"eprint")) line(g,"fwrite(%s.data, 1, %s.len, stderr);",s.code,s.code);
    else if (eq(n,"print") || eq(n,"println") || eq(n,"eprintln")) line(g,"clack_io_%s(%s);",n,s.code);
    else error(g,e->span,fmt(g,"unsupported macro '%s!'",n));
    return unit();
}

static Value field_expr(CG *g,Expr *e) {
    Value x=deref(g,expr(g,operand(e),NULL));
    Text t=x.type,n=e->method_name?e->method_name:last(path(g,e));
    if (!*n && e->rhs) n=path(g,e->rhs);
    if (!*n) n=fmt(g,"%lld",(long long)e->int_val);
    Text ft=hint(g,e),cn=ident(g,n);
    Item *it=user_type(g,t);
    StructField *f=it?field(it->fields,it->field_count,n):NULL;
    if (f) {
        if (f->is_ghost) { error(g,e->span,"ghost field has no runtime value"); return unit(); }
        ft=type(g,f->type);
    } else if (generic(t,"Tuple")) ft=arg(g,t,(int)strtol(n,NULL,10));
    else if (eq(t,"ClackCmdOutput")) {
        if (eq(n,"stdout") || eq(n,"stderr")) cn=fmt(g,"%s_str",n);
        if (eq(n,"code") || eq(n,"status")) cn="exit_code";
        if (eq(n,"success")) cn="ok";
        ft=eq(cn,"ok")?"bool":eq(cn,"exit_code")?"i64":"String";
    } else if (eq(t,"ClackHttpResponse")) {
        /* C member names, not ident(): the struct is declared by the runtime. */
        cn=eq(n,"headers")?"headers_json":eq(n,"code")?"status":eq(n,"success")?"ok":n;
        if (!eq(cn,"status") && !eq(cn,"ok") && !eq(cn,"body") && !eq(cn,"headers_json") && !eq(cn,"error")) {
            error(g,e->span,fmt(g,"HttpResponse has no field '%s'",n)); return unit();
        }
        ft=eq(cn,"ok")?"bool":eq(cn,"status")?"i64":"String";
    } else if (eq(n,"len")) ft="usize";
    return val(prefer(ft,"i64"),fmt(g,"%s.%s",x.code,cn));
}
static Value index_expr(CG *g,Expr *e,Expr *store_rhs,TokenKind store_op) {
    Value x=deref(g,expr(g,e->lhs,NULL));
    if (result(x.type) || option(x.type)) x=given(g,x,e->lhs,NULL);
    Text s=x.code,t=x.type,et=string(t)?"u8":elem(g,t);
    if (eq(t,"Json")) {
        Value k=argument(g,e->rhs,NULL);
        if (store_rhs) {
            Value rhs=argument(g,store_rhs,"Json");
            Value item=transfer(g,adapt(g,rhs,"Json",e));
            if (string(k.type)) line(g,"clack_json_object_set(%s, %s, %s);",s,k.code,item.code);
            else {
                line(g,"clack_assert_cond(%s && %s->kind == CLACK_JSON_ARRAY, \"expected Json array\", %s);",s,s,loc(g,e));
                Value idx=local(g,"usize",fmt(g,"clack_bounds_check(%s, %s->u.arr.len, %s)",k.code,s,loc(g,e)));
                line(g,"clack_json_array_set(%s, %s, %s);",s,idx.code,item.code);
            }
            return unit();
        }
        return local(g,"Json",fmt(g,"clack_json_%s_get(%s, %s)",string(k.type)?"object":"array",s,k.code));
    }
    if (generic(t,"Map")) {
        Value k=argument(g,e->rhs,"String");
        if (store_rhs) {
            Value b=eval(g,store_rhs,et);
            Text p=fresh(g);
            line(g,"%s *%s = clack_map_get_raw(&%s, %s);",storage(g,et),p,s,k.code);
            line(g,"clack_assert_cond(%s != NULL, \"missing map key\", %s);",p,loc(g,e));
            Value slot=val(et,fmt(g,"(*%s)",p));
            if (store_op!=TOK_EQ) b=binary(g,e,store_op,slot,b,false);
            b=transfer(g,b);
            drop(g,slot);
            line(g,"%s = %s;",slot.code,b.code);
            return unit();
        }
        Text p=fresh(g);
        line(g,"%s *%s = clack_map_get_raw(&%s, %s);",storage(g,et),p,s,k.code);
        line(g,"clack_assert_cond(%s != NULL, \"missing map key\", %s);",p,loc(g,e));
        return val(et,fmt(g,"(*%s)",p));
    }
    Value i=argument(g,e->rhs,"usize");
    if (store_rhs) {
        Value b=eval(g,store_rhs,et);
        /* Always check bounds AFTER RHS against current container length so RHS resizing cannot OOB! */
        line(g,"%s = clack_bounds_check(%s, %s.len, %s);",i.code,i.code,s,loc(g,e));
        Value slot=val(et,fmt(g,"((%s *)%s.data)[%s]",storage(g,et),s,i.code));
        if (store_op!=TOK_EQ) b=binary(g,e,store_op,slot,b,false);
        b=transfer(g,b);
        drop(g,slot);
        line(g,"%s = %s;",slot.code,b.code);
        return unit();
    }
    if (!safe(g,e,MIR_INDEX)) line(g,"%s = clack_bounds_check(%s, %s.len, %s);",i.code,i.code,s,loc(g,e));
    return val(et,fmt(g,"((%s *)%s.data)[%s]",storage(g,et),s,i.code));
}
static void let_var(CG *g,Text name,Value a) {
    if (!name || eq(name,"_") || empty(a.type)) { line(g,"(void)(%s);",a.code); return; }
    Text n=fmt(g,"v_%s_%d",ident(g,name),++g->serial);
    line(g,"%s %s = %s;",ctype(g,a.type),n,transfer(g,a).code);
    line(g,"(void)%s;",n);
    bool given=a.given;
    a=track(g,val(a.type,n)); a.given=given;
    bind(g,name,a);
}
/* A name for a part of what is matched. */
static void let_part(CG *g,Text name,Value a) {
    if (g->lent && a.type && !empty(a.type)) a=val(fmt(g,"&%s",a.type),fmt(g,"&(%s)",a.code));
    let_var(g,name,a);
}
/* Pattern tests short circuit on the discriminant before accessing a union.
 * Emit bindings in a second walk, only after all tests have succeeded. */
static Text pattern(CG *g,Pattern *p,Value a,bool bindings) {
    if (!p || p->kind==PAT_WILDCARD) return "true";
    Text n=last(p->variant?p->variant:p->name),s=a.code,t=a.type;
    if (p->kind==PAT_INT) return fmt(g,"(%s == %s)",s,literal(g,p->int_val,t));
    if (p->kind==PAT_BOOL) return fmt(g,"(%s == %s)",s,p->bool_val?"true":"false");
    if (p->kind==PAT_STR) return fmt(g,"clack_str_eq(%s, (ClackString){.data=%s, .len=%zu})",s,quote(g,p->str_val),strlen(p->str_val));
    if (p->kind==PAT_RANGE) return fmt(g,"(%s >= %s && %s %s %s)",s,literal(g,p->int_val,t),s,p->range_inclusive?"<=":"<",literal(g,p->range_end,t));
    int tag=0;
    EnumVariant *v=variant(user_type(g,t),n,&tag);
    Text check="true",member=NULL,mt=NULL;
    if (option(t) && (eq(n,"Some") || eq(n,"None"))) {
        check=fmt(g,"%s%s.is_some",eq(n,"None")?"!":"",s);
        member="val"; mt=arg(g,t,0);
    } else if (result(t) && (eq(n,"Ok") || eq(n,"Err"))) {
        bool err=eq(n,"Err");
        check=fmt(g,"%s%s.is_ok",err?"!":"",s); member=err?"err":"ok"; mt=arg(g,t,err?1:0);
    } else if (v) check=fmt(g,"(%s.tag == %d)",s,tag);
    else if (p->kind==PAT_IDENT) {
        if (bindings) let_part(g,p->name,a);
        return "true";
    } else if (p->kind!=PAT_TUPLE) {
        if (!bindings) error(g,p->span,fmt(g,"invalid variant pattern '%s' for %s",n,t));
        return "false";
    }
    for (int i=0;i<p->sub_count;i++) {
        Text f=p->field_names?p->field_names[i]:NULL;
        Pattern *sub=p->subpats?p->subpats[i]:NULL;
        Value x=unit();
        if (member) x=val(mt,fmt(g,"%s.%s",s,member));
        else if (v) {
            Text ft=NULL;
            if (i<v->tuple_count) { f=fmt(g,"f%d",i); ft=type(g,v->tuple_types[i]); }
            else {
                if (!f && sub) f=sub->name;
                StructField *sf=field(v->struct_fields,v->struct_field_count,f);
                if (!sf || sf->is_ghost) continue;
                ft=type(g,sf->type);
            }
            x=val(ft,fmt(g,"%s.u.%s.%s",s,ident(g,n),ident(g,f)));
        } else x=val(arg(g,t,i),fmt(g,"%s.f%d",s,i));
        if (!sub && bindings) let_part(g,f,x);
        Text part=pattern(g,sub,x,bindings);
        if (!eq(part,"true")) check=fmt(g,"(%s && %s)",check,part);
    }
    return check;
}
static void assertion(CG *g,Expr *e,MirOp op,Text name) {
    if (!e || safe(g,e,op)) return;
    Value c=eval(g,e,"bool");
    line(g,"clack_assert_cond(%s, \"%s failed\", %s);",c.code,name,loc(g,e));
}
static void discard(CG *g,Value a) { if (!empty(a.type)) line(g,"(void)(%s);",a.code); }
/* A bare Vec::new() has no payload to infer from. When sema left a
 * placeholder, consult the first typed insertion before committing its ABI. */
static Text container_hint(CG *g,Expr *block,int index,Stmt *st) {
    Expr *init=st->let_init;
    if (!init || !st->let_pat || st->let_pat->kind!=PAT_IDENT) return NULL;
    Text n=st->let_pat->name;
    Text path_name=path(g,init->callee?init->callee:init);
    bool map=eq(path_name,"Map::new");
    if (!map && !eq(path_name,"Vec::new") && !eq(path_name,"Vec::with_capacity") &&
        !(init->kind==EXPR_MACRO_CALL && !init->arg_count && eq(init->method_name?init->method_name:path_name,"vec"))) return NULL;
    Text t=made(g,init);
    if (known(arg(g,t,map?1:0))) return t;
    for (int i=index+1;i<block->stmt_count;i++) {
        Stmt *next=block->stmts[i];
        if (next->let_pat && eq(next->let_pat->name,n)) break;
        Expr *use=next->expr;
        if (!use || use->kind!=EXPR_METHOD_CALL || !eq(path(g,operand(use)),n)) continue;
        if (map?(!eq(use->method_name,"set") && !eq(use->method_name,"insert")):!eq(use->method_name,"push")) continue;
        if (use->arg_count<(map?2:1)) break;
        Expr *a=use->args[map?1:0];
        Text et=hint(g,a);
        if (a->kind==EXPR_STR) et="String";
        if (a->kind==EXPR_BOOL) et="bool";
        if (a->kind==EXPR_FLOAT && !floating(et)) et="f64";
        if (a->kind==EXPR_IDENT && !known(et)) et=lookup(g->vars,path(g,a)).type;
        if (a->kind==EXPR_STRUCT_LIT && !known(et)) et=path(g,a);
        if (known(et) && !empty(et)) return opened(g,fmt(g,map?"Map<String,%s>":"Vec<%s>",et),init,true);
        break;
    }
    return NULL;
}
static Value block(CG *g,Expr *e,Text expected) {
    if (!e) return unit();
    if (e->kind!=EXPR_BLOCK && e->kind!=EXPR_UNSAFE) return eval(g,e,expected);
    Binding *scope=g->vars;
    Drop *mark=g->drops;
    Value tail=unit();
    for (int i=0;i<e->stmt_count;i++) {
        Stmt *st=e->stmts[i];
        directive(g,st->span);
        if (st->kind==STMT_LET) {
            Text t=st->let_type?opened(g,type(g,st->let_type),st->let_type,false):NULL;
            if (!known(t)) t=container_hint(g,e,i,st);
            Value rhs=st->let_init?eval(g,st->let_init,t):tmp(g,prefer(t,"i64"),NULL);
            if (st->let_type) rhs.given=false;  /* the program calls it an option itself */
            if (st->let_pat && st->let_pat->kind!=PAT_IDENT && st->let_pat->kind!=PAT_WILDCARD) pattern(g,st->let_pat,rhs,true);
            else let_var(g,st->let_pat?st->let_pat->name:NULL,rhs);
        } else if (st->kind==STMT_PROVE) assertion(g,st->expr,MIR_PROVE,"prove!");
        else if (st->kind==STMT_EXPR) {
            if (!st->has_semi && !e->tail_expr && i==e->stmt_count-1) tail=eval(g,st->expr,expected);
            else discard(g,expr(g,st->expr,"()"));
        }
    }
    Expr *end=e->tail_expr?e->tail_expr:e->kind==EXPR_UNSAFE?operand(e):NULL;
    if (end) { directive(g,end->span); tail=eval(g,end,expected); }
    g->vars=scope;
    if (g->drops!=mark) {
        /* Materialize even a scalar projection (e.g. s.len) before dropping
         * its backing storage. Only the tail escapes this lexical block. */
        if (empty(expected)) { discard(g,tail); tail=unit(); }
        if (!empty(tail.type)) {
            bool given=tail.given;
            tail=managed(g,tail.type)?transfer(g,tail):local(g,tail.type,tail.code);
            tail.movable=managed(g,tail.type); tail.given=given;
        }
        leave(g,mark);
        track(g,tail);
    }
    return tail;
}

/* Buffer branch bodies so the join variable can be declared before the
 * branches even when its specialization is inferred from a binding in an arm. */
/* Whether a loop or a match over this works on the thing itself: it was lent with `&mut`. (What is not known the borrow checker has
 * refused by now, except where the program never gets.) */
static bool lent_mut(Expr *e,Value v) { return v.type && *v.type=='&' && clack_reach(e)!=REACH_SHARED; }
/* What a reference points to, as a place. The reference itself is worked out once. */
static Value pointed(CG *g,Value v) {
    while (v.type[0]=='&' && v.type[1]=='&') v=val(v.type+1,fmt(g,"(*(%s))",v.code));
    v=local(g,v.type,v.code);
    return val(v.type+1,fmt(g,"(*%s)",v.code));
}
static Value branch(CG *g,Expr *e,Text want) {
    bool match=e->kind==EXPR_MATCH;
    if (!match && !e->else_branch) want="()";
    Value out=unit(),matched=unit();
    Expr *cond=e->cond?e->cond:operand(e);
    Value x=match?eval(g,cond,NULL):argument(g,cond,"bool");
    bool lent=false,was=g->lent,stands=false;
    if (match) {
        lent=lent_mut(cond,x);
        if (lent) x=pointed(g,x);
        else { x=deref(g,x); if (!x.movable) x=copy(g,x); }
    }
    if (match) { matched=tmp(g,"bool","false"); discard(g,x); }
    StrBuf body={0},*prev=g->out;
    g->out=&body;
    int count=match?e->arm_count:e->else_branch?2:1;
    for (int i=0;i<count;i++) {
        Binding *scope=g->vars;
        Drop *arm_mark=g->drops;
        MatchArm *arm=match?&e->arms[i]:NULL;
        if (match) {
            Text check=pattern(g,arm->pat,x,false);
            line(g,"if (!%s && (%s)) {",matched.code,check);
        } else if (!i) line(g,"if (%s) {",x.code);
        else line(g,"else {");
        g->indent++;
        if (match) {
            g->lent=lent; pattern(g,arm->pat,x,true); g->lent=was;
            if (arm->guard) {
                Value guard=eval(g,arm->guard,"bool");
                line(g,"if (%s) {",guard.code); g->indent++;
            }
            line(g,"%s = true;",matched.code);
        }
        Drop *body_mark=g->drops;
        Expr *sub=match?arm->body:i?e->else_branch:e->then_branch;
        Value a=block(g,sub,want);
        if (!empty(a.type) && !empty(want)) {
            if (empty(out.type)) {
                g->out=prev; int depth=g->indent;
                g->indent-=1+(match && arm->guard?1:0);
                out=local(g,a.type,NULL); want=a.type;
                stands=a.given && !option(hint(g,e)) && !result(hint(g,e));
                g->indent=depth; g->out=&body;
            }
            if (!a.given) stands=false;  /* one arm with an option of the program, and the whole is one */
            line(g,"%s = %s;",out.code,transfer(g,a).code);
        } else discard(g,a);
        leave(g,body_mark);
        if (match && arm->guard) { g->indent--; line(g,"}"); }
        leave(g,arm_mark);
        g->indent--; line(g,"}");
        g->vars=scope;
    }
    g->out=prev;
    if (body.data) sb_push_str(prev,body.data);
    sb_free(&body);
    if (match) line(g,"if (!%s) clack_panic(\"non-exhaustive match\", %s);",matched.code,loc(g,e));
    out.movable=managed(g,out.type);
    out=track(g,out); out.given=stands;
    return out;
}
static Value loop(CG *g,Expr *e) {
    Binding *scope=g->vars;
    Drop *outer=g->loop_mark,*mark=g->drops;
    Expr *it=e->for_iter?e->for_iter:e->kind==EXPR_FOR?e->lhs:NULL;
    if (e->kind==EXPR_FOR && it) {
        if (it->kind==EXPR_RANGE) {
            Value lo=it->lhs?argument(g,it->lhs,NULL):val("i64","0");
            Value hi=argument(g,it->rhs,lo.type);
            Text i=fresh(g);
            if (it->range_inclusive || it->op==TOK_DOTDOTEQ) {
                Text more=fresh(g);
                line(g,"bool %s = (%s <= %s);",more,lo.code,hi.code);
                line(g,"for (%s %s = %s; %s; %s = (%s != %s), %s += %s) {",ctype(g,lo.type),i,lo.code,more,more,i,hi.code,i,more);
            } else line(g,"for (%s %s = %s; %s < %s; ++%s) {",ctype(g,lo.type),i,lo.code,i,hi.code,i);
            g->loop_mark=g->drops;
            g->indent++; let_var(g,e->for_var,val(lo.type,i));
        } else {
            Value v=eval(g,it,NULL);
            if (generic(deref(g,v).type,"Vec") && lent_mut(it,v)) {   /* the elements themselves, not copies of them */
                v=pointed(g,v);
                Text et=elem(g,v.type),i=fresh(g);
                line(g,"for (size_t %s = 0; %s < %s.len; ++%s) {",i,i,v.code,i); g->indent++;
                g->loop_mark=g->drops;
                let_var(g,e->for_var,val(fmt(g,"&%s",et),fmt(g,"&((%s *)%s.data)[%s]",storage(g,et),v.code,i)));
                goto body;
            }
            v=deref(g,v); if (!v.movable) v=copy(g,v);
            if (result(v.type) || option(v.type)) v=given(g,v,it,NULL);
            Text et=string(v.type)?"u8":elem(g,v.type),i=fresh(g);
            line(g,"for (size_t %s = 0; %s < %s.len; ++%s) {",i,i,v.code,i); g->indent++;
            g->loop_mark=g->drops;
            let_var(g,e->for_var,val(et,fmt(g,"((%s *)%s.data)[%s]",storage(g,et),v.code,i)));
        }
    } else {
        line(g,"for (;;) {"); g->indent++;
        g->loop_mark=g->drops;
        assertion(g,e->invariant_expr,MIR_INVARIANT,"invariant");
        if (e->kind==EXPR_WHILE) {
            Value c=argument(g,e->cond?e->cond:e->lhs,"bool");
            leave(g,g->loop_mark);
            line(g,"if (!(%s)) break;",c.code);
        }
    }
body:
    if (e->kind==EXPR_FOR) assertion(g,e->invariant_expr,MIR_INVARIANT,"invariant");
    Expr *body=e->then_branch?e->then_branch:e->rhs?e->rhs:e->tail_expr;
    if (!body && (e->kind==EXPR_LOOP || e->for_iter || e->cond)) body=e->lhs;
    discard(g,block(g,body,"()"));
    leave(g,g->loop_mark);
    g->indent--; line(g,"}"); g->vars=scope;
    g->loop_mark=outer;
    leave(g,mark);
    return unit();
}
static void do_return(CG *g,Value x) {
    if (!empty(g->ret) && !empty(x.type)) line(g,"cl_result = %s;",transfer(g,x).code);
    else discard(g,x);
    cleanup(g,g->return_mark);
    g->has_return=true;
    line(g,"goto cl_return;");
}
/* Whether a number of type `from` is always one of type `to`; true for anything else, which is compared elsewhere. */
static bool holds_all(Text to,Text from) {
    if (eq(to,from) || !(integer(to) || floating(to)) || !(integer(from) || floating(from))) return true;
    if (eq(to,"char")) return false;
    int a=width(to),b=width(from);
    if (floating(to)) return floating(from)?a>=b:b<(a==64?53:24);
    return !floating(from) && (uns(from)?a>b || (uns(to) && a==b):!uns(to) && a>=b);
}
static Value try_expr(CG *g,Expr *e) {
    /* Tell out-parameter adapters not to extract a bare success value: a
     * failed call must reach the early-return edge, not an unwrap trap. */
    Expr *sub=operand(e);
    Text context=NULL;
    if (sub && sub->kind==EXPR_CALL) {
        const Builtin *b=builtin(path(g,sub->callee?sub->callee:sub));
        if (b && (result(b->ret) || option(b->ret))) context=b->ret;
    }
    Value x=expr(g,sub,context);
    if (!result(x.type) && !option(x.type)) return x;
    bool opt=option(x.type);
    line(g,"if (!%s.%s) {",x.code,opt?"is_some":"is_ok"); g->indent++;
    Drop *mark=g->drops;
    if (result(g->ret) || option(g->ret)) {
        Value fail=tmp(g,g->ret,NULL);
        if (result(g->ret)) {
            if (!opt) {
                Value why=val(arg(g,x.type,1),fmt(g,"%s.err",x.code)); Text as=arg(g,g->ret,1);
                if (!open_itself(why.type) && !holds_all(as,why.type)) error(g,e->span,fmt(g,"type mismatch: expected %s, found %s",as,why.type));
                why=adapt(g,why,as,e);
                line(g,"%s.err = %s;",fail.code,duplicate(g,why.type,why.code));
            }
            else if (string(arg(g,g->ret,1))) line(g,"%s.err = clack_str_from_cstr(\"expected Some\");",fail.code);
        }
        do_return(g,fail);
    } else line(g,"clack_panic(\"propagation outside Option or Result\", %s);",loc(g,e));
    g->drops=mark;
    g->indent--; line(g,"}");
    Text t=arg(g,x.type,0);
    Value payload=empty(t)?unit():val(t,fmt(g,"%s.%s",x.code,opt?"val":"ok"));
    payload.movable=x.movable && managed(g,t);
    return payload;
}
static Value unary(CG *g,Expr *e,Text want) {
    Expr *sub=operand(e);
    if (e->op==TOK_MINUS && sub && sub->kind==EXPR_INT && sub->int_val==INT64_MIN) return val("i64","INT64_MIN");
    if (e->op==TOK_OLD) {
        Binding *save_vars=g->vars; g->vars=g->old;
        Value a=expr(g,sub,want); g->vars=save_vars;
        return a;
    }
    Value a=expr(g,sub,e->op==TOK_AMP?NULL:want);
    if (e->op==TOK_AMP) {
        if (string(a.type) && !e->is_mut_ref && !(want && *want=='&')) return a;
        bool given=a.given;
        if (given && !e->is_mut_ref && want && *want=='&' && want[1]!='&' && !open_itself(want+1) && *a.type!='&' &&
            (option(a.type) || result(a.type)) && refers_to(g,canon(g,want+1),canon(g,arg(g,a.type,0)))) {
            a=unwrapped(g,a,e,false);  /* `&s` where a `&String` is wanted: `s` is the plain value */
            given=false;
        }
        if (given && e->is_mut_ref)  /* who has it could put an option of the program into it */
            error(g,e->span,fmt(g,"this holds what the library gave, `%s`: take the value out first, or write that type where the variable is made, to lend it with `&mut`",a.type));
        if (a.type && *a.type=='&') {  /* a named reference is lent in place, so the callee can point it elsewhere */
            if (!sub || (sub->kind!=EXPR_IDENT && sub->kind!=EXPR_FIELD && sub->kind!=EXPR_INDEX && !(sub->kind==EXPR_UNARY && sub->op==TOK_STAR))) a=copy(g,a);
            a=val(fmt(g,"&%s",a.type),fmt(g,"&(%s)",a.code));
        } else { a.given=false; a=adapt(g,a,fmt(g,"&%s",a.type),sub); }
        a.given=given;
        return a;
    }
    if (e->op==TOK_STAR) {  /* one level: `*q` of a `&mut &mut T` is the `&mut T` */
        if (!a.type || *a.type!='&') return a;
        Value x=val(a.type+1,fmt(g,"(*(%s))",a.code)); x.given=a.given;
        return x;
    }
    if (e->op==TOK_MINUS) {
        if (floating(a.type)) return val(a.type,fmt(g,"(-%s)",a.code));
        if (eq(a.type,"i64")) {
            if (safe(g,e,MIR_UNOP)) return val(a.type,fmt(g,"(-(%s))",a.code));
            return tmp(g,a.type,fmt(g,"clack_neg_i64(%s, %s)",a.code,loc(g,e)));
        }
        return binary(g,e,TOK_MINUS,val(a.type,"0"),a,false);
    }
    if (e->op==TOK_BANG && eq(a.type,"bool")) return val("bool",fmt(g,"(!%s)",a.code));
    if (e->op==TOK_TILDE || e->op==TOK_BANG) return val(a.type,fmt(g,"((%s)~(%s))",ctype(g,a.type),a.code));
    return a;
}
static Value expr(CG *g,Expr *e,Text want) {
    if (!e) return unit();
    Text h=hint(g,e);
    if (open_itself(want) && (e->kind==EXPR_BINARY || e->kind==EXPR_UNARY)) want=NULL;  /* it was checked as what the type checker took it for */
    switch (e->kind) {
    case EXPR_INT: case EXPR_CHAR: {
        if (open_itself(want) && e->int_val>127) want=NULL;  /* a small number fits every type it may turn out to be, this one is an i64 */
        Text t=e->kind==EXPR_CHAR?"char":(e->num_suffix && integer(e->num_suffix))?e->num_suffix:integer(want)?want:integer(h)?h:"i64";
        return val(t,literal(g,e->int_val,t));
    }
    case EXPR_FLOAT: {
        Text t=(e->num_suffix && eq(e->num_suffix,"f32")) || eq(want,"f32") || eq(h,"f32")?"f32":"f64";
        double v=e->float_val;
        return val(t,isnan(v)?"NAN":isinf(v)?(v<0?"(-INFINITY)":"INFINITY"):fmt(g,"%a%s",v,eq(t,"f32")?"f":""));
    }
    case EXPR_BOOL:return val("bool",e->bool_val?"true":"false");
    case EXPR_STR:
        if (e->str_len && memchr(e->str_val, 0, e->str_len))
            return tmp(g,"String",fmt(g,"clack_str_from_len(%s, %zu)",quote_n(g,e->str_val,e->str_len),e->str_len));
        return tmp(g,"String",fmt(g,"clack_str_from_cstr(%s)",quote(g,e->str_val)));
    case EXPR_IDENT:case EXPR_PATH:case EXPR_CALL:case EXPR_STRUCT_LIT:return named(g,e,want);
    case EXPR_MACRO_CALL:return macro_call(g,e,want);
    case EXPR_METHOD_CALL:return method_call(g,e,want);
    case EXPR_UNARY:return unary(g,e,want);
    case EXPR_BINARY: {
        if (e->op==TOK_ANDAND || e->op==TOK_OROR) {
            Value v=argument(g,e->lhs,"bool");
            line(g,"if (%s%s) {",e->op==TOK_OROR?"!":"",v.code); g->indent++;
            Drop *mark=g->drops;
            Value b=eval(g,e->rhs,"bool");
            line(g,"%s = %s;",v.code,b.code);
            leave(g,mark);
            g->indent--; line(g,"}");
            return v;
        }
        bool cmp=(e->op>=TOK_EQEQ && e->op<=TOK_GE);
        Text left=cmp?NULL:integer(want) || floating(want)?want:integer(h) || floating(h)?h:NULL;
        if (e->lhs && e->lhs->kind==EXPR_INT && e->rhs && e->rhs->kind!=EXPR_INT) {
            Text rhs=hint(g,e->rhs);
            if (integer(rhs)) left=rhs;
        }
        Value a=argument(g,e->lhs,left);
        Text right=e->op==TOK_SHL || e->op==TOK_SHR?NULL:a.type;
        Value b=argument(g,e->rhs,right);
        return binary(g,e,e->op,a,b,false);
    }
    case EXPR_ASSIGN:return assign(g,e);
    case EXPR_CAST: {
        Value x=expr(g,operand(e),NULL);
        g->cast=true; x=adapt(g,x,type(g,e->cast_type),operand(e)); g->cast=false;
        return x;
    }
    case EXPR_FIELD:return field_expr(g,e);
    case EXPR_INDEX:return index_expr(g,e,NULL,TOK_EQ);
    case EXPR_ARRAY_LIT:case EXPR_ARRAY_REPEAT:return vector_literal(g,e,want);
    case EXPR_TUPLE: {
        if (!e->arg_count) return unit();
        Text args="",types="";
        for (int i=0;i<e->arg_count;i++) {
            Value a=part(g,e->args[i],arg(g,want,i));
            args=join_arg(g,args,duplicate(g,a.type,a.code)); types=join_arg(g,types,a.type);
        }
        return tmp(g,canon(g,fmt(g,"Tuple<%s>",types)),fmt(g,"{ %s }",args));
    }
    case EXPR_BLOCK:case EXPR_UNSAFE:return block(g,e,want);
    case EXPR_IF:case EXPR_MATCH:return branch(g,e,want);
    case EXPR_WHILE:case EXPR_LOOP:case EXPR_FOR:return loop(g,e);
    case EXPR_RETURN: {
        Expr *sub=operand(e); if (!sub) sub=e->tail_expr;
        do_return(g,eval(g,sub,g->ret)); return unit();
    }
    case EXPR_BREAK:case EXPR_CONTINUE:
        cleanup(g,g->loop_mark);
        line(g,e->kind==EXPR_BREAK?"break;":"continue;");return unit();
    case EXPR_TRY:return try_expr(g,e);
    default:error(g,e->span,"expression is not supported by the stage-0 C backend");return unit();
    }
}

/* All returns (including ? propagation) converge at the postcondition checks. */
static Text signature(CG *g,Item *fn,Text owner) {
    Text args="";
    for (int i=0;i<fn->param_count;i++) {
        Param *p=&fn->params[i];
        Text t=param_type(g,p,owner),name=p->is_self?"self":p->name;
        Text n=g->header?ident(g,name):fmt(g,"p_%s_%d",ident(g,name),i);
        args=join_arg(g,args,fmt(g,"%s %s",storage(g,t),n));
        if (!g->header) bind(g,name,val(t,n));
    }
    return fmt(g,"%s %s(%s)",ctype(g,ret_type(g,fn,owner)),symbol(g,fn,owner),*args?args:"void");
}
static void emit_once(CG *g,Item *fn,Text owner) {
    if (g->header && (!fn->is_pub || !fn->is_extern_c || !fn->is_no_mangle)) return;
    g->fn=fn; g->owner=owner; g->vars=NULL; g->old=NULL; g->has_return=false;
    if (!g->header) index_proofs(g, fn);
    g->ret=ret_type(g,fn,owner);
    Text sig=signature(g,fn,owner);
    bool exported = fn->is_pub && fn->is_extern_c && fn->is_no_mangle && fn->body && !g->header;
    sb_printf(&g->protos,"%s%s;\n",exported?"CLACK_EXPORT ":"",sig);
    if (g->header || !fn->body) return;
    g->params=g->vars;
    directive(g,fn->span);
    line(g,"%s%s {",exported?"CLACK_EXPORT ":"",sig); g->indent++;
    for (Binding *p=g->params;p;p=p->next) {
        line(g,"(void)%s;",p->val.code);
        if (!fn->is_extern_c) track(g,p->val);
    }
    if (!empty(g->ret)) line(g,"%s cl_result = {0};",ctype(g,g->ret));
    for (int i=0;i<fn->requires_count;i++) assertion(g,fn->requires_clauses[i],MIR_REQUIRE,"requires");
    bool needs_old=false;
    for (int i=0;i<fn->ensures_count;i++) if (!safe(g,fn->ensures_clauses[i],MIR_ENSURE)) needs_old=true;
    if (needs_old) {
        for (Binding *p=g->params;p;p=p->next) {
            Value x=copy(g,deref(g,p->val));
            discard(g,x); bind(g,p->name,x);
        }
        g->old=g->vars; g->vars=g->params;
    }
    g->return_mark=g->drops;
    Value tail=block(g,fn->body,g->ret);
    if (!empty(g->ret) && !empty(tail.type)) line(g,"cl_result = %s;",transfer(g,tail).code);
    else discard(g,tail);
    leave(g,g->return_mark);
    if (g->has_return) line(g,"cl_return: ;");
    g->vars=g->params;
    if (!empty(g->ret)) {
        bind(g,"result",val(g->ret,"cl_result"));
        bind(g,"ret",val(g->ret,"cl_result"));
    }
    for (int i=0;i<fn->ensures_count;i++) assertion(g,fn->ensures_clauses[i],MIR_ENSURE,"ensures");
    leave(g,NULL);
    g->return_mark=NULL;
    if (!empty(g->ret)) line(g,"return cl_result;");
    g->indent--; line(g,"}\n");
}
/* Until no type is open any more. Mostly that is once; each time more is known than before, so it ends. */
static void emit_fn(CG *g,Item *fn,Text owner) {
    StrBuf *parts[]={&g->forwards,&g->types,&g->protos,&g->helpers,&g->body};
    size_t was[5]; for (int i=0;i<5;i++) was[i]=parts[i]->len;
    DiagList *diags=g->diags; Def *defs=g->defs; Glue *glue=g->glue;
    int serial=g->serial; bool failed=g->failed;
    g->open=NULL;
    for (;;) {
        DiagList said={0};
        g->diags=diags?&said:NULL; g->failed=g->learnt=false;
        emit_once(g,fn,owner);
        bool left=false;
        for (Open *o=g->open;o;o=o->next) if (!o->type) left=true;
        if (!left && !g->learnt) {
            for (int i=0;i<said.count;i++) diag_add(diags,said.items[i].level,said.items[i].code,said.items[i].span,said.items[i].message,said.items[i].note);
            diag_free(&said);
            break;
        }
        if (!g->learnt) for (Open *o=g->open;o;o=o->next) if (!o->type) o->type=o->otherwise;
        diag_free(&said);
        for (int i=0;i<5;i++) if ((parts[i]->len=was[i]),parts[i]->data) parts[i]->data[was[i]]=0;
        g->defs=defs; g->glue=glue; g->serial=serial;
        for (Def *d=defs;d;d=d->next) if (d->at>was[1]) d->complete=false;
    }
    g->diags=diags; g->failed|=failed;
}
static bool attr(Item *it,Text n) {
    for (int i=0;i<it->attr_count;i++) if (eq(it->attrs[i].name,n)) return true;
    return false;
}
static void exit_status(CG *g,Item *fn,bool test) {
    Text t=ret_type(g,fn,NULL),name=symbol(g,fn,NULL);
    if (empty(t)) { line(g,"%s();",name); line(g,"return 0;"); }
    else if (result(t)) {
        line(g,"%s r = %s();",ctype(g,t),name);
        if (string(arg(g,t,1))) line(g,"if (!r.is_ok) clack_io_eprintln(r.err);");
        if (!test && integer(arg(g,t,0))) line(g,"int status = r.is_ok ? (int)r.ok : 1;");
        else line(g,"int status = r.is_ok ? 0 : 1;");
        drop(g,val(t,"r"));
        line(g,"return status;");
    } else if (test && eq(t,"bool")) line(g,"return %s() ? 0 : 1;",name);
    else if (managed(g,t)) {
        drop(g,local(g,t,fmt(g,"%s()",name)));
        line(g,"return 0;");
    } else line(g,"return (int)%s();",name);
}
static void test_runner(CG *g) {
    /* The runtime's panic is noreturn. Run tests in isolated children so even
     * bounds/overflow traps count as failures and cannot corrupt JSON output. */
    int count=0;
    line(g,"if (argc == 3 && strcmp(argv[1], \"--clack-test-id\") == 0) {"); g->indent++;
    line(g,"switch (atoi(argv[2])) {"); g->indent++;
    for (int i=0;i<g->p->fn_count;i++) {
        Item *fn=g->p->all_fns[i];
        if (!fn->is_test && !attr(fn,"test")) continue;
        line(g,"case %d: {",count++); g->indent++;
        exit_status(g,fn,true);
        g->indent--; line(g,"}");
    }
    line(g,"default: return 2;");
    g->indent--; line(g,"}"); g->indent--; line(g,"}");
    line(g,"static const char *const names[] = {"); g->indent++;
    for (int i=0;i<g->p->fn_count;i++) {
        Item *fn=g->p->all_fns[i];
        if (fn->is_test || attr(fn,"test")) line(g,"%s,",quote(g,shown_name(g,fn)));
    }
    line(g,"NULL"); g->indent--; line(g,"};");
    sb_push_str(g->out,
        "    const char *mode = getenv(\"CLACK_TEST_JSON\");\n"
        "    bool json = mode && !strcmp(mode, \"1\");\n"
        "    for (int i = 1; i < argc; ++i) if (!strcmp(argv[i], \"--json\")) json = true;\n"
        "    int passed = 0, failed = 0;\n"
        "    if (json) printf(\"{\\\"schema_version\\\":\\\"" CLACK_SCHEMA_VERSION "\\\",\\\"tests\\\":[\");\n"
        "    for (int i = 0; names[i]; ++i) {\n"
        "        ClackVec args = clack_vec_new(sizeof(ClackString));\n"
        "        ClackString flag = clack_str_from_cstr(\"--clack-test-id\");\n"
        "        ClackString id = clack_str_from_i64(i);\n"
        "        clack_vec_push_raw(&args, &flag);\n"
        "        clack_vec_push_raw(&args, &id);\n"
        "        int64_t start = clack_time_monotonic_ns();\n"
        "        ClackString program = clack_str_from_cstr(argv[0]), cwd = clack_str_new();\n"
        "        ClackCmdOutput r = clack_proc_run(program, args, cwd);\n"
        "        long long ns = (long long)((uint64_t)clack_time_monotonic_ns() - (uint64_t)start);\n"
        "        bool ok = r.ok && r.exit_code == 0;\n"
        "        if (ok) ++passed; else ++failed;\n"
        "        if (json) {\n"
        "            printf(\"%s{\\\"name\\\":\\\"%s\\\",\\\"status\\\":\\\"%s\\\",\\\"duration_ns\\\":%lld}\",\n"
        "                   i ? \",\" : \"\", names[i], ok ? \"PASS\" : \"FAIL\", ns);\n"
        "        } else {\n"
        "            printf(\"%s %s (%lld ns)\\n\", ok ? \"PASS\" : \"FAIL\", names[i], ns);\n"
        "            if (!ok && r.stdout_str.len) clack_io_print(r.stdout_str);\n"
        "            if (!ok && r.stderr_str.len) clack_io_eprintln(r.stderr_str);\n"
        "        }\n"
        "        clack_str_drop(&program); clack_str_drop(&cwd);\n"
        "        clack_str_drop(&flag); clack_str_drop(&id); clack_vec_drop(&args);\n"
        "        clack_str_drop(&r.stdout_str); clack_str_drop(&r.stderr_str);\n"
        "    }\n"
        "    if (json) printf(\"],\\\"passed\\\":%d,\\\"failed\\\":%d}\\n\", passed, failed);\n"
        "    else printf(\"%d passed; %d failed\\n\", passed, failed);\n"
        "    return failed != 0;\n");
}
static void bench_runner(CG *g) {
    for (int i=0;i<g->p->fn_count;i++) {
        Item *fn=g->p->all_fns[i];
        if (!fn->is_bench && !attr(fn,"bench")) continue;
        line(g,"{"); g->indent++;
        line(g,"uint64_t samples[30];");
        line(g,"for (int i = 0; i < 30; ++i) {"); g->indent++;
        line(g,"uint64_t start = (uint64_t)clack_time_monotonic_ns();");
        Text t=ret_type(g,fn,NULL);
        if (managed(g,t)) drop(g,local(g,t,fmt(g,"%s()",symbol(g,fn,NULL))));
        else line(g,"(void)%s();",symbol(g,fn,NULL));
        line(g,"uint64_t ns = (uint64_t)clack_time_monotonic_ns() - start;");
        line(g,"int j = i;");
        line(g,"while (j && samples[j - 1] > ns) { samples[j] = samples[j - 1]; --j; }");
        line(g,"samples[j] = ns;"); g->indent--; line(g,"}");
        line(g,"uint64_t median = samples[14] + (samples[15] - samples[14]) / 2;");
        line(g,"printf(\"%%s: median %%llu ns, p95 %%llu ns\\n\", %s, (unsigned long long)median, (unsigned long long)samples[28]);",quote(g,shown_name(g,fn)));
        g->indent--; line(g,"}");
    }
    line(g,"return 0;");
}
static void entry(CG *g) {
    if (g->opt->staticlib_mode) return;
    Item *main_fn=function(g,"main");
    if (!main_fn && !g->opt->emit_bench_runner && !g->opt->emit_test_runner) {
        if (!g->opt->emit_c_header) error(g,(Span){0},"binary requires a main function");
        return;
    }
    line(g,"int main(int argc, char **argv) {"); g->indent++;
    line(g,"clack_rt_init(argc, argv);");
    if (g->opt->emit_test_runner) test_runner(g);
    else if (g->opt->emit_bench_runner) bench_runner(g);
    else exit_status(g,main_fn,false);
    g->indent--; line(g,"}");
}
static void generate(CG *g,StrBuf *out,bool header) {
    g->header=header; g->defs=NULL; g->out=&g->body; g->needs_rt=!header;
    const SemaProgram *p=g->p;
    for (int i=0;i<p->struct_count;i++) {
        Item *it=p->all_structs[i];
        if (!header || it->is_repr_c) aggregate(g,it->name,it);
    }
    if (!header) {
        for (int i=0;i<p->enum_count;i++) aggregate(g,p->all_enums[i]->name,p->all_enums[i]);
        for (int i=0;i<p->extern_fn_count;i++) {
            Item *fn=p->all_extern_fns[i];
            if (find(p->all_fns,p->fn_count,fn->name)!=fn) emit_fn(g,fn,NULL);
        }
    }
    for (int i=0;i<p->fn_count;i++) {
        Item *fn=p->all_fns[i];
        if (!owner_of(g,fn)) emit_fn(g,fn,NULL);
    }
    for (int i=0;i<p->impl_count;i++) {
        Item *impl=p->all_impls[i];
        for (int j=0;j<impl->method_count;j++) emit_fn(g,impl->methods[j],impl->target_type);
    }
    if (!header) entry(g);
    sb_push_str(out,"/* Generated by Clack " CLACK_VERSION ". */\n");
    if (header) sb_push_str(out,"#ifndef CLACK_GENERATED_H\n#define CLACK_GENERATED_H\n#include <stddef.h>\n#include <stdint.h>\n#include <stdbool.h>\n");
    if (g->needs_rt) sb_push_str(out,"#include \"clack_rt.h\"\n");
    if (header) sb_push_str(out,"#ifdef __cplusplus\nextern \"C\" {\n#endif\n");
    StrBuf *sections[]={&g->forwards,&g->types,&g->protos,&g->helpers,&g->body};
    for (int i=0;i<5;i++) {
        StrBuf *s=sections[i];
        if (s->len) { sb_push_char(out,'\n'); sb_push_len(out,s->data,s->len); }
        sb_free(s); *s=(StrBuf){0};
    }
    if (header) sb_push_str(out,"\n#ifdef __cplusplus\n}\n#endif\n#endif /* CLACK_GENERATED_H */\n");
}
bool clack_codegen_c(const SemaProgram *sema,const MirProgram *mir,
                     const SourceSet *ss,const CodegenOpts *opts,
                     StrBuf *out_c,StrBuf *out_h,DiagList *diags) {
    CodegenOpts defaults={0};
    CG g={.p=sema,.mir=mir,.ss=ss,.opt=opts?opts:&defaults,.diags=diags};
    arena_init(&g.mem);
    if (out_c) generate(&g,out_c,false);
    if (out_h && g.opt->emit_c_header) generate(&g,out_h,true);
    arena_free(&g.mem);
    return !g.failed;
}
