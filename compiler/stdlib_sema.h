/* Rust's standard library by its own names (runtime/clack_std.cl, which build.sh makes std_library.h of). Part of sema.c.
 *
 * A file speaks of Rust's library once it names something of it that Clack's own does not have, as `use std::path::Path;`, or says
 * #![rust_std]. Such a name was an error before, so nothing that compiled without this means something else with it. In that file a
 * function that both have, as fs::read_to_string, is Rust's.
 *
 * Every type of the library is `Name__std` in the program, and a function is `module__name`: what the program calls its own stays apart. */
const char *const std_text[]={
#include "std_library.h"
    NULL
};
/* The methods of numbers, texts and lists that are written in Clack (runtime/clack_methods.cl). */
const char *const methods_text[]={
#include "methods_library.h"
    NULL
};
/* Whether one of them has this name: 2 when it takes the library to know what is meant, 1 when a list or a map has one too that the
 * compiler has code for. A program that calls none of them never reads the text. */
int clack_library_method(const char *name) {
    static const char *const both[]={"pop","remove","insert","truncate","as_ref","as_mut","starts_with","ends_with","extend","concat","to_uppercase","to_lowercase","acos","asin","atan","atan2","cbrt","copysign","cosh","exp2","hypot","is_infinite","log","log10","log2","mul_add","sinh","tanh","wrapping_shl","wrapping_shr",NULL};
    static const char *names[1024]; static size_t lens[1024]; static bool ready;
    if (!ready) {
        for (int i=0;methods_text[i];i++) for (const char *at=methods_text[i];(at=strstr(at,"pub fn "));) {
            at+=7; size_t n=strcspn(at,"<(");
            uint32_t h=2166136261u; for (size_t k=0;k<n;k++) h=(h^(unsigned char)at[k])*16777619u;
            for (h&=1023;names[h] && !(lens[h]==n && !strncmp(names[h],at,n));) h=(h+1)&1023;
            names[h]=at; lens[h]=n;
        }
        ready=true;
    }
    size_t n=strlen(name); uint32_t h=2166136261u; for (size_t k=0;k<n;k++) h=(h^(unsigned char)name[k])*16777619u;
    for (h&=1023;names[h];h=(h+1)&1023) if (lens[h]==n && !strncmp(names[h],name,n)) { for (int i=0;both[i];i++) if (eq(both[i],name)) return 1; return 2; }
    return 0;
}
static bool std_root(const char *p) { return !strncmp(p,"std::",5) || !strncmp(p,"core::",6) || !strncmp(p,"alloc::",7); }
static char *std_as_written(Sema *s,const char *p) { return !strncmp(p,"std::",5)?(char *)p:wrap(s,"std",strstr(p,"::"),""); }
/* One entry for everything the library has at its outermost level. */
static void std_index(Sema *s) {
    static const char *const kinds[]={"struct ","enum ","trait ","fn ","const "};
    char *mod="";
    for (int i=0;std_text[i];i++) {
        const char *l=std_text[i];
        if (!strncmp(l,"//@mod ",7)) { mod=arena_strndup(s->a,l+7,strcspn(l+7,"\n")); continue; }
        if (!strncmp(l,"//@name ",8)) {
            char *path=arena_strndup(s->a,l+8,strcspn(l+8," \n")),*of=arena_strndup(s->a,strrchr(l,' ')+1,strcspn(strrchr(l,' ')+1,"\n"));
            const char *n=last(path); StdName e={.mod=arena_strndup(s->a,path,(size_t)(n-path-2)),.name=n,.as=wrap(s,"",of,"__std"),.kind='n',.open=true};
            ADD(s->std,s->std_count,e); continue;
        }
        bool open=!strncmp(l,"pub ",4); if (open) l+=4;
        for (int k=0;k<5;k++) if (!strncmp(l,kinds[k],strlen(kinds[k]))) {
            const char *n=l+strlen(kinds[k]); size_t len=strspn(n,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");
            StdName e={.mod=mod,.as=arena_strndup(s->a,n,len),.kind="ttTfc"[k],.open=open}; e.name=e.as;
            if (k>2) { const char *cut=strstr(e.as,"__"); e.name=cut?cut+2:NULL; } else e.as=wrap(s,"",e.as,"__std");
            ADD(s->std,s->std_count,e);
        }
    }
    for (int i=0;i<s->std_count;i++) for (int j=0;s->std[i].kind=='n' && j<s->std_count;j++) if (s->std[j].kind!='n' && eq(s->std[j].as,s->std[i].as)) s->std[i].kind=s->std[j].kind;
    unsigned tcap=64; while (tcap<2u*(unsigned)s->std_count) tcap*=2;
    s->std_tok_mask=tcap-1;
    s->std_tok_at=arena_alloc(s->a,sizeof(int)*tcap); memset(s->std_tok_at,0,sizeof(int)*tcap);
    s->std_tok_next=arena_alloc(s->a,sizeof(int)*(size_t)(s->std_count+1));
    for (int i=s->std_count-1;i>=0;i--) {
        const StdName *e=&s->std[i];
        if (e->kind=='f' || e->kind=='c') continue;
        size_t alen=strlen(e->as);
        if (alen<=5) continue;
        size_t blen=alen-5;
        unsigned h=2166136261u; for (size_t q=0;q<blen;q++) h=(h^(unsigned char)e->as[q])*16777619u; h^=h>>15;
        unsigned slot=h&s->std_tok_mask;
        s->std_tok_next[i]=s->std_tok_at[slot]; s->std_tok_at[slot]=i+1;
    }
}
/* The entry a whole path starts with, and what follows it. */
static const StdName *std_entry(Sema *s,const char *path,const char **rest) {
    if (!path || !std_root(path)) return NULL;
    path=std_as_written(s,path);
    for (int i=0;i<s->std_count;i++) {
        const StdName *e=&s->std[i]; size_t m=strlen(e->mod),n=e->name?strlen(e->name):0;
        if (!e->open || !n || strncmp(path,e->mod,m) || strncmp(path+m,"::",2) || strncmp(path+m+2,e->name,n)) continue;
        const char *end=path+m+2+n;
        if (*end && strncmp(end,"::",2)) continue;
        *rest=*end?end+2:end; return e;
    }
    return NULL;
}
/* `mpsc` after `use std::sync::*`. */
static bool std_module(Sema *s,const char *path) {
    size_t n=strlen(path);
    for (int i=0;i<s->std_count;i++) { const char *m=s->std[i].mod; if (!strncmp(m,path,n) && (!m[n] || m[n]==':')) return true; }
    return false;
}
static bool std_shadowed(Sema *s,int file,const char *name) {
    SemaProgram *p=s->p;
    for (int i=0;i<p->struct_count;i++) if (home(s,p->all_structs[i]->span.file_id)==file && eq(p->all_structs[i]->source_name,name)) return true;
    for (int i=0;i<p->enum_count;i++) if (home(s,p->all_enums[i]->span.file_id)==file && eq(p->all_enums[i]->source_name,name)) return true;
    for (int i=0;i<p->trait_count;i++) if (home(s,p->all_traits[i]->span.file_id)==file && eq(p->all_traits[i]->name,name)) return true;
    return false;
}
/* What the first part of a path stands for in this file, or in this module where `file` is negative, if a `use` leads to the library. */
static char *std_import(Sema *s,int file,const char *module,const char *first,int hops) {
    int count; Item **uses=uses_in(s,module,file,&count);
    for (int star=0;star<2;star++) for (int i=0;i<count;i++) {
        Item *u=uses[i]; const char *path=u->use_path,*tail=last(path),*rest;
        if (eq(tail,"*")!=(star==1) || (!star && !eq(u->name,first))) continue;
        if (star && (file<0 || std_shadowed(s,file,first)) && std_root(path)) continue;
        char *before=tail-path>=2?arena_strndup(s->a,path,(size_t)(tail-path-2)):NULL,*found;
        if (std_root(path)) {
            if (!star) return std_as_written(s,path);
            char *whole=join_path(s,before,first);
            if (std_entry(s,whole,&rest) || std_module(s,std_as_written(s,whole))) return std_as_written(s,whole);
        } else if (hops && before && module_at(s,u->module,before,8,&found) && (found=std_import(s,-1,found,star?first:tail,hops-1))) return found;
    }
    return NULL;
}
struct Led { const char *first; char *to; int file,uses; };
static char *std_led(Sema *s,int file,const char *first) {
    size_t at=(hash_of(first)^(size_t)file*2654435761u)&4095;
    if (!s->led) { s->led=arena_alloc(s->a,4096*sizeof(*s->led)); memset(s->led,0,4096*sizeof(*s->led)); }
    struct Led *l=&s->led[at];
    if (!l->first || l->file!=file || l->uses!=s->p->use_count || !eq(l->first,first)) { char *to=std_import(s,file,NULL,first,4); *l=(struct Led){first,to,file,s->p->use_count}; }
    return l->to;
}
static char *std_whole(Sema *s,int file,const char *path) {
    if (!path) return NULL;
    if (std_root(path)) return std_as_written(s,path);
    size_t n=strcspn(path,":");
    char *full=std_led(s,file,arena_strndup(s->a,path,n));
    return full && path[n]?join_path(s,full,path+n+2):full;
}
/* `net::UnixStream::pair`, where the module `net` has a `pub use std::os::unix::net::UnixStream;`: what it passes on by its whole name. */
static char *std_passed(Sema *s,const char *here,const char *path) {
    if (!path || std_root(path)) return NULL;
    for (const char *c=path;(c=strstr(c,"::"));c+=2) {
        size_t n=strcspn(c+2,":"); char *in,*full;
        if (!module_at(s,here,arena_strndup(s->a,path,(size_t)(c-path)),8,&in) || !(full=std_import(s,-1,in,arena_strndup(s->a,c+2,n),4))) continue;
        return c[2+n]?join_path(s,full,c+n+4):full;
    }
    return NULL;
}
static bool declares(const Included *all,Item **items,int n,const char *name,size_t len,Span at) {
    for (int i=0;i<n;i++) {
        Item *it=items[i];
        if (it && it->kind==ITEM_MOD && !it->mod_is_external && stands_at(all,it->span,at)) return declares(all,it->mod_items,it->mod_item_count,name,len,at);
    }
    for (int i=0;i<n;i++) {
        Item *it=items[i]; const char *is=it?it->source_name?it->source_name:it->name:NULL;
        if (is && (it->kind==ITEM_STRUCT || it->kind==ITEM_ENUM || it->kind==ITEM_TRAIT || it->kind==ITEM_TYPE_ALIAS) && !strncmp(is,name,len) && !is[len]) return true;
    }
    return false;
}
/* The same for a name that is written at a place: what a `use` in one module of the file brings in is not what another one declares itself. */
static char *std_told(Sema *s,const ModuleAst *m,Span at,const char *path) {
    char *full=std_whole(s,m->file_id,path); if (!full && path) full=std_passed(s,stands_in(m,at),path);
    return full && !std_root(path) && declares(m->included,m->items,m->item_count,path,strcspn(path,":"),at)?NULL:full;
}
static void std_speaks(Sema *s,int file) { file=home(s,file); if (file>=0 && file<s->std_files) s->std_file[file]=true; s->std_used=true; }
static bool std_type(const StdName *e) { return e && e->kind!='f' && e->kind!='c' && e->kind!='T'; }
/* `String::from_utf8`: what a type of the language has in Rust and Clack's own does not. Here these are functions of a module. */
static char *std_own(const char *path) {
    static const char *const own[][2]={{"String::from_utf8","std::string::from_utf8"},{"String::from_utf8_lossy","std::string::from_utf8_lossy"},
        {"String::from_utf16","std::string::from_utf16"},{"String::from_utf16_lossy","std::string::from_utf16_lossy"},{"str::from_utf8","std::str::from_utf8"}};
    if (!strncmp(path,"std::",5) || !strncmp(path,"core::",6)) {  /* `std::f64::MAX` is `f64::MAX` */
        const char *of=strchr(path,':')+2; size_t n=strcspn(of,":");
        return n>1 && n<6 && strchr("iuf",*of) && (isdigit((unsigned char)of[1]) || !strncmp(of+1,"size:",5)) && of[n]==':' && !strchr(of+n+2,':')?(char *)of:NULL;
    }
    for (size_t i=0;i<sizeof(own)/sizeof(*own);i++) if (eq(path,own[i][0])) return (char *)own[i][1];
    return NULL;
}
/* `std::os::raw::c_int` and the others. Only `char` differs between the systems: it has no sign on Linux on ARM. */
static const char *std_c_type(const char *full) {
    static const char *const those[][2]={{"c_char","i8"},{"c_schar","i8"},{"c_uchar","u8"},{"c_void","u8"},{"c_short","i16"},{"c_ushort","u16"},{"c_int","i32"},{"c_uint","u32"},
        {"c_long","i64"},{"c_ulong","u64"},{"c_longlong","i64"},{"c_ulonglong","u64"},{"c_float","f32"},{"c_double","f64"},{NULL,NULL}};
    const char *n=!full?NULL:!strncmp(full,"std::os::raw::",14)?full+14:!strncmp(full,"std::ffi::",10)?full+10:NULL;
    if (n && eq(n,"c_char") && eq(clack_cfg_os(),"linux") && !strncmp(clack_cfg.target?clack_cfg.target:clack_default_target(),"aarch64",7)) return "u8";
    for (int i=0;n && those[i][0];i++) if (eq(n,those[i][0])) return those[i][1];
    return NULL;
}
/* Gives everything in the program that is written as a name of the library that name's own. */
static void std_names(Sema *s) {
    SemaProgram *p=s->p; bool any=false,own_one=false; const char *rest;
    for (int i=0;i<p->trait_count;i++) own_one|=eq(p->all_traits[i]->name,"ToString");
    /* All that can be shown has a `to_string`, and nothing else has: the bound `ToString` is the bound `Display`. */
    for (int i=0;i<p->module_count && !own_one;i++) for (int j=0;j<p->modules[i]->trait_ref_count;j++) {
        TypeExpr *t=p->modules[i]->trait_refs[j]; if (eq(t->name,"ToString") || eq(t->name,"std::string::ToString")) t->name="Display";
    }
    for (int i=0;i<p->use_count && !any;i++) any=std_root(p->all_uses[i]->use_path);
    for (int i=0;i<p->module_count;i++) {
        ModuleAst *m=p->modules[i]; any|=m->per_thread;
        for (int j=0;j<m->type_count && !any;j++) any=m->types[j]->name && std_root(m->types[j]->name);
        for (int j=0;j<m->trait_ref_count && !any;j++) any=m->trait_refs[j]->name && std_root(m->trait_refs[j]->name);
        for (int j=0;j<m->path_count;j++) {
            Expr *x=m->paths[j]; char *own=x->path_len==2 || x->path_len==3?std_own(x->str_val):NULL;
            if (own) rewrite_library(s,x,own);
            any|=x->path_len && std_root(x->str_val);
        }
        any|=m->raw;
    }
    if (!any) return;
    std_index(s);
    s->std_files=s->ss->count; s->std_file=arena_alloc(s->a,(size_t)s->std_files+1); memset(s->std_file,0,(size_t)s->std_files+1);
    for (int i=0;i<p->use_count;i++) {
        const StdName *e=std_entry(s,p->all_uses[i]->use_path,&rest);
        if (e && !clack_is_library_fn(p->all_uses[i]->use_path)) std_speaks(s,p->all_uses[i]->span.file_id);
    }
    for (int i=0;i<p->module_count;i++) {
        ModuleAst *m=p->modules[i];
        if (m->per_thread || (m->raw && m->file_id!=s->library_file)) std_speaks(s,m->file_id);
        for (int j=0;j<m->inner_attr_count;j++) if (eq(m->inner_attrs[j].name,"rust_std")) std_speaks(s,m->file_id);
        for (int j=0;j<m->type_count;j++) {
            TypeExpr *t=m->types[j]; char *full=std_told(s,m,t->span,t->name);
            if (full && eq(full,"std::io::Result") && t->arg_count<2) {
                TypeExpr *err=arena_alloc(s->a,sizeof(*err)); memset(err,0,sizeof(*err)); err->kind=TY_NAMED; err->name="Error__std"; err->span=t->span;
                t->name="Result"; ADD(t->args,t->arg_count,err); std_speaks(s,m->file_id); continue;
            }
            if (full && eq(full,"std::borrow::Cow") && t->arg_count) {  /* what is borrowed is a copy here, so it is what it would own */
                TypeExpr *of=t->args[t->arg_count-1]; Span at=t->span;
                if (of->kind==TY_SLICE) { TypeExpr *in=of->inner; t->kind=TY_NAMED; t->name="Vec"; t->args=NULL; t->arg_count=0; ADD(t->args,t->arg_count,in); }
                else { *t=*of; if (eq(t->name,"str")) t->name="String"; else ADD(m->types,m->type_count,t); }
                t->span=at; std_speaks(s,m->file_id); continue;
            }
            if (full && eq(full,"std::pin::Pin") && t->arg_count==1) {  /* no value moves here while somebody holds a reference to it */
                TypeExpr *of=t->args[0]; Span at=t->span; *t=*of; t->span=at; if (t->kind==TY_NAMED) ADD(m->types,m->type_count,t); std_speaks(s,m->file_id); continue;
            }
            const char *c=std_c_type(full); if (c) { t->name=(char *)c; continue; }
            const StdName *e=std_entry(s,full,&rest);
            if (std_type(e) && !*rest) { t->name=e->as; std_speaks(s,m->file_id); }
            else if (full && strstr(t->name,"::") && !std_root(t->name) && !std_whole(s,m->file_id,t->name)) t->name=full;  /* `x::fmt::Result`: passed on by x */
        }
        for (int j=0;j<m->trait_ref_count;j++) {
            const StdName *e=std_entry(s,std_told(s,m,m->trait_refs[j]->span,m->trait_refs[j]->name),&rest);
            if (e && e->kind=='T' && !*rest) { m->trait_refs[j]->name=e->as; std_speaks(s,m->file_id); }
        }
        for (int j=0;j<m->path_count;j++) {
            Expr *x=m->paths[j]; char *full=std_told(s,m,x->span,x->str_val); const StdName *e=std_entry(s,full,&rest);
            if (!e) continue;
            if (!clack_is_library_fn(full)) std_speaks(s,m->file_id);
            if (e->kind=='f' || e->kind=='c') continue;
            if (eq(e->as,"Cow__std") && *rest) { rewrite_library(s,x,eq(rest,"Borrowed")?"std::borrow::cow_borrowed":eq(rest,"from")?"std::borrow::cow_from":"std::borrow::cow_owned"); continue; }
            if (eq(rest,"new") && (eq(e->name,"PathBuf") || eq(e->name,"OsString"))) rest="default";  /* `Path::new` takes something, `PathBuf::new` makes an empty one */
            rewrite_library(s,x,*rest?wrap(s,wrap(s,"",e->as,"::"),rest,""):e->as);
            if (!*rest) x->path_len=0;
        }
        for (int j=0;j<m->pat_count;j++) {
            const StdName *e=std_entry(s,std_told(s,m,m->pats[j]->span,m->pats[j]->name),&rest);
            if (std_type(e) && !*rest) { if (m->pats[j]->variant==m->pats[j]->name) m->pats[j]->variant=e->as; m->pats[j]->name=e->as; std_speaks(s,m->file_id); }
        }
    }
    for (int i=0;i<p->impl_count;i++) {
        Item *im=p->all_impls[i];
        if (im->target_ref && im->target_ref->kind==TY_NAMED && im->target_type) im->target_type=im->target_ref->name;
    }
}
/* `once(x)` after `use std::iter::once;` is `iter::once(x)`, which the later stages know. */
static void iter_makers(Sema *s) {
    static const char *const names[]={"once","empty","repeat","repeat_n","repeat_with","from_fn",NULL}; bool any=false; SemaProgram *p=s->p;
    for (int i=0;i<p->use_count && !any;i++) any=!strncmp(p->all_uses[i]->use_path,"std::iter::",11) || !strncmp(p->all_uses[i]->use_path,"core::iter::",12);
    for (int i=0;i<p->module_count && any;i++) for (int j=0;j<p->modules[i]->callee_count;j++) {
        ModuleAst *m=p->modules[i]; Expr *x=m->callees[j]; if (x->kind!=EXPR_IDENT || !x->str_val) continue;
        char *full=std_whole(s,m->file_id,x->str_val); if (!full || (strncmp(full,"std::iter::",11) && strncmp(full,"core::iter::",12))) continue;
        const char *n=last(full),*here=stands_in(m,x->span); bool own=false,known=false;
        for (int k=0;names[k];k++) known|=eq(n,names[k]);
        for (int k=0;k<p->fn_count && known && !own;k++) own=!p->all_fns[k]->is_method && eq(p->all_fns[k]->name,x->str_val) && same_module(p->all_fns[k]->module,here);
        if (known && !own) { rewrite_library(s,x,wrap(s,"iter::",n,"")); x->kind=EXPR_PATH; }
    }
}
/* The function or the constant of the library that an expression names. */
static Item *std_item(Sema *s,Expr *e,char kind) {
    if (!s->std_used || !e || e->names_item || !e->str_val || e->span.file_id>=s->std_files || e->span.file_id<0 || e->on_type) return NULL;
    const char *rest; char *path=NULL;
    if (!e->path_len) path=e->str_val;
    for (int i=0;i<e->path_len;i++) path=join_path(s,path,e->path_segs[i]);
    const char *here=s->fn?s->fn->module:s->mod_name;
    int file=home(s,e->span.file_id); char *full=std_whole(s,file,path); if (!full) full=std_passed(s,here,path);
    const StdName *n=std_entry(s,full,&rest);
    if (!n || n->kind!=kind || *rest || (!s->std_file[file] && clack_is_library_fn(full))) return NULL;
    Item **v=kind=='f'?s->p->all_fns:s->p->all_consts; int count=kind=='f'?s->p->fn_count:s->p->const_count;
    if (!std_root(path) && !strchr(path,':')) for (int i=0;i<count;i++)  /* the module has one of its own; another module of the file has the `use` */
        if (!v[i]->is_method && home(s,v[i]->span.file_id)==file && same_module(v[i]->module,here) && eq(v[i]->source_name?v[i]->source_name:v[i]->name,path)) return NULL;
    for (int i=0;i<count;i++) if (!v[i]->is_method && eq(v[i]->name,n->as)) return v[i];
    return NULL;
}
/* In the text of the library itself every type and trait of it gets its whole name. */
static void std_token(Sema *s,TokenList *ts,int i) {
    Token *t=&ts->items[i];
    if (*t->text<'A' || *t->text>'Z' || (i && ts->items[i-1].kind==TOK_DOT) || !s->std_tok_at) return;
    unsigned h=2166136261u; for (size_t q=0;q<t->len;q++) h=(h^(unsigned char)t->text[q])*16777619u; h^=h>>15;
    for (int k=s->std_tok_at[h&s->std_tok_mask]-1;k>=0;k=s->std_tok_next[k]-1) {
        const StdName *e=&s->std[k];
        size_t n=strlen(e->as);
        if (n!=t->len+5 || memcmp(e->as,t->text,t->len)) continue;
        if (eq(e->as,"Error__std") && i && ts->items[i-1].kind==TOK_IMPL && i+1<ts->count && ts->items[i+1].kind==TOK_FOR) return;  /* `impl Error for Error`: the trait and io::Error */
        t->text=e->as; t->len=n; return;
    }
}
static void std_tokens(Sema *s,TokenList *ts,uint32_t from) {
    int deep=0,cases=0;  /* how deep in the braces of an enum; its cases keep their names, also where a type is called the same */
    for (int i=0;i<ts->count;i++) {
        Token *t=&ts->items[i]; TokenKind k=t->kind;
        if (t->span.start<from) continue;
        if (k==TOK_ENUM) { while (i<ts->count && ts->items[i].kind!=TOK_LBRACE) { if (ts->items[i].kind==TOK_IDENT) std_token(s,ts,i); i++; } cases=1; continue; }
        if (cases) {
            cases+=k==TOK_LBRACE || k==TOK_LPAREN || k==TOK_LBRACKET?1:k==TOK_RBRACE || k==TOK_RPAREN || k==TOK_RBRACKET?-1:0;
            if (cases==1 && k==TOK_IDENT) continue;
        }
        deep+=k==TOK_LBRACE?1:k==TOK_RBRACE?-1:0;
        if (k==TOK_IDENT && !(i && (ts->items[i-1].kind==TOK_COLONCOLON || (deep && ts->items[i-1].kind==TOK_TYPE)))) std_token(s,ts,i);  /* `type Output = ..` in an impl is the trait's, not std::process::Output */
    }
}
