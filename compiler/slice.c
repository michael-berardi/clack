/* `clack check` after an edit.
 *
 * A check that finds no fault leaves an index: every item of the program with a hash of its head (what others see of it) and of its
 * body, the names each of them mentions, and what the later stages found out about each function that its callers depend on. The next
 * check compares the files with it. What an edit can have changed is checked as always, by the same stages, but in a small program:
 * the functions that may be affected as they are written, and of everything they can name only the heads, with a body that does
 * nothing. What such a body would have said is taken from the index.
 *
 * It errs to one side only: a name leads to every item that has it, wherever that is. Where the edit changes what others were
 * checked with (what a function keeps or gives back, which texts come to a parameter), or something is not understood, all is checked.
 * Only `clack check` works this way. What is built, tested or verified has been analyzed whole. */
#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE
#include "slice.h"
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#endif

SliceMode clack_slice; bool clack_slice_again; const ClackWish *clack_wishes; int clack_wish_count;
enum { NONE=-1 };
typedef enum { E_FN, E_TYPE, E_TRAIT, E_IMPL, E_MOD, E_FILE_MOD, E_USE, E_CONST, E_MACRO, E_CALL, E_EXTERN, E_INNER } EntryKind;
enum { WHOLE=1, GENERIC=2, UNBUILT=4, OF_TRAIT=8, TRAIT_IMPL=16, HAS_BODY=32, FACTS=64, STORES=128, STOPS=256, SPECIAL=512, GLOB=1024, RENAMES=4096, PROMISES=8192 };
/* Plain numbers throughout: the index is this memory, written to a file. Names are places in `text`. */
typedef struct { uint32_t kind,flags; int32_t file,parent; uint32_t name; uint32_t start,end,line,col; uint32_t open,open_line,open_col,close,close_line,close_col;
    uint64_t key,head,body; uint32_t defines,define_count,says,say_count,does,do_count; uint32_t facts,params,effects; uint32_t gives_to,gives_count; uint64_t stays; } Entry;
typedef struct { uint32_t path; int32_t mod; int64_t mtime,size,inode; uint32_t first,count,memory; uint64_t hash; } Filed;
typedef struct { uint32_t entry,place; uint32_t bits; } Mark;     /* a text that a function lets come to a place of an item */
typedef struct { uint32_t kind,name,there; } Outside;
typedef struct { char magic[8]; char question[65]; char pad[7]; uint32_t files,entries,refs,facts,places,marks,outside,text,names,name_cap; uint32_t whole,methods,aborts,functions; int64_t written; } Head;
typedef struct { uint32_t entry,place,bits; } PlaceBits;

#define LIST(T) struct { T *v; int n,cap; }
typedef struct {
    Head h;
    LIST(Filed) files; LIST(Entry) entries; LIST(uint32_t) refs; LIST(unsigned char) facts; LIST(PlaceBits) places; LIST(Mark) marks; LIST(Outside) outside; LIST(char) text;
    uint32_t *slots; int slot_cap,names;   /* by hash: the names in `text` */
    void *map; size_t map_len;
} Index;
static Index was,now;      /* the index as it was read; the one that is being made */
static char index_file[4096];
static int64_t begun;             /* a file that was written after this may not be the one that was read */
#define broken_at() (getenv("CLACK_SLICE_SHOW") && fprintf(stderr,"  not understood: slice.c:%d\n",__LINE__))
static bool broken;               /* something is not understood: nothing is kept, and all is checked */
static void *grown(void *v,int n,int *cap,size_t each) {
    if (n<*cap) return v;
    *cap=*cap?*cap*2:256; v=realloc(v,(size_t)*cap*each); if (!v) { fputs("clack: out of memory\n",stderr); exit(1); } return v;
}
#define PUSH(l,x) do { (l).v=grown((l).v,(l).n,&(l).cap,sizeof(*(l).v)); (l).v[(l).n++]=(x); } while (0)
static bool eq(const char *a,const char *b) { return a==b || (a && b && !strcmp(a,b)); }
static uint64_t mix(uint64_t h,const void *p,size_t n) {
    const unsigned char *s=p; h^=n*0x9E3779B97F4A7C15ull;
    for (;n>=8;n-=8,s+=8) { uint64_t w; memcpy(&w,s,8); h=(h^w)*0xff51afd7ed558ccdull; h^=h>>32; }
    uint64_t w=0; memcpy(&w,s,n); h=(h^w)*0xc4ceb9fe1a85ec53ull; return h^(h>>29);
}

/* ---- names ---- */
static uint32_t text_add(Index *x,const char *s,size_t n) {
    uint32_t at=(uint32_t)x->text.n;
    while (x->text.n+(int)n+1>x->text.cap) { x->text.cap=x->text.cap?x->text.cap*2:4096; x->text.v=realloc(x->text.v,(size_t)x->text.cap); if (!x->text.v) exit(1); }
    memcpy(x->text.v+at,s,n); x->text.v[at+n]=0; x->text.n+=(int)n+1; return at;
}
static uint32_t *name_at(Index *x,const char *s,size_t n) {
    for (uint32_t at=(uint32_t)mix(1,s,n)&(uint32_t)(x->slot_cap-1);;at=(at+1)&(uint32_t)(x->slot_cap-1)) {
        uint32_t t=x->slots[at]; if (!t || (!strncmp(x->text.v+t,s,n) && !x->text.v[t+n])) return &x->slots[at];
    }
}
static uint32_t name_find(Index *x,const char *s,size_t n) { return x->slot_cap?*name_at(x,s,n):0; }
static uint32_t name_id(Index *x,const char *s,size_t n) {
    if (x->names*2>=x->slot_cap) {
        uint32_t *old=x->slots; int cap=x->slot_cap; x->slot_cap=cap?cap*2:4096; x->slots=calloc((size_t)x->slot_cap,sizeof(uint32_t)); if (!x->slots) exit(1);
        for (int i=0;i<cap;i++) if (old[i]) *name_at(x,x->text.v+old[i],strlen(x->text.v+old[i]))=old[i];
        free(old);
    }
    uint32_t *at=name_at(x,s,n); if (!*at) { uint32_t t=text_add(x,s,n); at=name_at(x,s,n); *at=t; x->names++; } return *at;
}
static const char *str(const Index *x,uint32_t t) { return x->text.v+t; }

/* ---- a file as a list of items ----
 * Only their outlines are read here: where each begins, where its body is, and which names stand in it. */
enum { MEMBER=0x80000000u, LEADS=0x40000000u, HIDDEN=0x20000000u, NAME=0x1fffffffu };  /* a name after a dot: a method or a field, never an item of a module; one before `::`; one of a variable: only a type can still be meant */
typedef struct { uint32_t name; int deep; enum { FROM_SEMI, FROM_BRACE, HERE } from; } Local;  /* a variable: where it begins to hide an item with its name */
typedef struct { Index *x; const Token *t; int n,file; const int *skip; int skips; LIST(Local) local; int deep,params; bool hides,in_body; } Split;  /* `skip`: names that are only given here */
static bool token_word(const Token *t) { return t->kind==TOK_IDENT || (t->kind>=TOK_REQUIRES && t->kind<=TOK_NEW_KW); }
static const char *word_of(const Token *t,size_t *n) { if (t->kind==TOK_IDENT) { *n=t->len; return t->text; } const char *s=token_kind_name(t->kind); *n=strlen(s); return s; }
static bool is_word(const Token *t,const char *s) { size_t n; if (!token_word(t)) return false; const char *w=word_of(t,&n); return strlen(s)==n && !memcmp(w,s,n); }
static uint64_t token_hash(uint64_t h,const Token *t) {
    uint32_t k=t->kind; h=mix(h,&k,4);
    if (t->kind==TOK_INT_LIT) h=mix(h,&t->int_val,8); else if (t->kind==TOK_FLOAT_LIT) h=mix(h,&t->float_val,8);
    else if (t->kind==TOK_IDENT || t->kind==TOK_STR_LIT || t->kind==TOK_LABEL || t->kind==TOK_CHAR_LIT) { h=mix(h,t->text?t->text:"",t->text?t->len:0); if (t->kind==TOK_CHAR_LIT) h=mix(h,&t->int_val,8); }
    if (t->num_suffix) h=mix(h,t->num_suffix,strlen(t->num_suffix)); return h;
}
static int past(const Split *s,int i) {  /* the bracket at i, with all that is in it */
    int deep=0;
    for (;i<s->n;i++) {
        TokenKind k=s->t[i].kind; if (k==TOK_EOF) return i;
        if (k==TOK_LPAREN || k==TOK_LBRACE || k==TOK_LBRACKET) deep++;
        else if ((k==TOK_RPAREN || k==TOK_RBRACE || k==TOK_RBRACKET) && --deep<=0) return i+1;
    }
    return i;
}
static void says_name(Split *s,uint32_t from,const char *w,size_t n,uint32_t as) {
    if (!n) return;
    uint32_t id=name_id(s->x,w,n)|as;
    int more=s->x->refs.n-(int)from;
    if (more<24) { for (int i=(int)from;i<s->x->refs.n;i++) if (s->x->refs.v[i]==id) return; }
    else for (int i=s->x->refs.n-24;i<s->x->refs.n;i++) if (s->x->refs.v[i]==id) return;  /* one twice does no harm */
    PUSH(s->x->refs,id);
}
static bool start_of_name(unsigned char c) { return c=='_' || (c>='a' && c<='z') || (c>='A' && c<='Z') || c>127; }
/* Whether the token at i is the name of a parameter or a variable, whose uses mean no item. When in doubt it is none: what is counted too much is only
 * checked too much. `let total = total(3)`: hidden after the `;`, not in the call. It ends with the block it is in. */
static bool local_at(Split *s,int i) {
    const Token *t=&s->t[i]; size_t n; const char *w=word_of(t,&n); TokenKind had=i?s->t[i-1].kind:TOK_EOF,next=t[1].kind;
    if (next==TOK_COLONCOLON || next==TOK_BANG || had==TOK_COLONCOLON || had==TOK_DOT) return false;
    uint32_t id=name_id(s->x,w,n);
    if (!s->in_body) { if (next==TOK_COLON && i<s->params && s->deep==1 && (had==TOK_LPAREN || had==TOK_COMMA || had==TOK_MUT)) PUSH(s->local,((Local){id,1,HERE})); return false; }
    int let=had==TOK_LET?i-1:had==TOK_MUT && i>1 && s->t[i-2].kind==TOK_LET?i-2:-1;
    if (let>0 && (next==TOK_EQ || next==TOK_COLON || next==TOK_SEMI)) {
        TokenKind b=s->t[let-1].kind; if (b!=TOK_SEMI && b!=TOK_LBRACE && b!=TOK_RBRACE) return false;  /* `if let` */
        PUSH(s->local,((Local){id,s->deep,FROM_SEMI})); return true;
    }
    if (had==TOK_FOR && next==TOK_IN) {
        for (int k=i+2,deep=0;k<s->n;k++) {
            TokenKind b=s->t[k].kind; if (b==TOK_LBRACE && !deep) break;
            if (b==TOK_EOF || (!deep && (b==TOK_IF || b==TOK_MATCH || b==TOK_UNSAFE || b==TOK_LOOP || b==TOK_WHILE || b==TOK_PIPE || b==TOK_OROR))) return false;
            if (b==TOK_LPAREN || b==TOK_LBRACKET || b==TOK_LBRACE) deep++; else if (b==TOK_RPAREN || b==TOK_RBRACKET || b==TOK_RBRACE) deep--;
        }
        if (s->t[i+2].kind==TOK_LBRACE) return false;
        PUSH(s->local,((Local){id,s->deep,FROM_BRACE})); return true;
    }
    for (int k=s->local.n-1;k>=0;k--) if (s->local.v[k].name==id && s->local.v[k].from==HERE) return true;
    return false;
}
static void scopes(Split *s,TokenKind k) {
    if (k==TOK_LPAREN || k==TOK_LBRACKET || k==TOK_LBRACE) {
        for (int i=s->local.n-1;k==TOK_LBRACE && i>=0 && s->local.v[i].deep==s->deep;i--) if (s->local.v[i].from==FROM_BRACE) { s->local.v[i].from=HERE; s->local.v[i].deep++; }
        s->deep++;
    } else if (k==TOK_RPAREN || k==TOK_RBRACKET || k==TOK_RBRACE) {
        while (s->in_body && s->local.n && s->local.v[s->local.n-1].deep>=s->deep) s->local.n--;
        s->deep--;
    } else if (k==TOK_SEMI) for (int i=s->local.n-1;i>=0 && s->local.v[i].deep==s->deep;i--) if (s->local.v[i].from==FROM_SEMI) s->local.v[i].from=HERE;
}
static uint32_t names_in(Split *s,int from,int to,uint32_t *count) {
    uint32_t at=(uint32_t)s->x->refs.n;
    for (int i=from;i<to;i++) {
        const Token *t=&s->t[i];
        if (s->hides) scopes(s,t->kind);
        if (token_word(t)) {
            if ((is_word(t,"std") || is_word(t,"core") || is_word(t,"alloc")) && s->t[i+1].kind==TOK_COLONCOLON && !(i && s->t[i-1].kind==TOK_COLONCOLON)) {  /* none of this program's */
                bool all=from<to && s->t[to-1].kind==TOK_SEMI && s->t[i-1].kind==TOK_USE;
                while (i+2<to && s->t[i+1].kind==TOK_COLONCOLON && token_word(&s->t[i+2])) i+=2;
                if (all) break;
                continue;
            }
            size_t n; const char *w=word_of(t,&n); TokenKind had=i?s->t[i-1].kind:TOK_EOF,next=s->t[i+1].kind; bool given=had==TOK_FN || had==TOK_STRUCT || had==TOK_ENUM || had==TOK_TRAIT || had==TOK_MOD || had==TOK_TYPE;
            if (next==TOK_COLON && (*w=='_' || (*w>='a' && *w<='z'))) given=true;  /* a parameter, a field, a variable */
            for (int k=0;k<s->skips && !given;k++) given=s->skip[k]==i;
            if (!given || s->hides) { bool local=s->hides && local_at(s,i); if (!given) says_name(s,at,w,n,had==TOK_DOT?MEMBER:next==TOK_COLONCOLON?LEADS:local?HIDDEN:0); }
        }
        else if (t->kind==TOK_STR_LIT && t->text && t->len<4096) for (size_t k=0,path=strstr(t->text,"::")!=NULL;k<t->len;) {  /* `"{MAX}"`, `with = "a::b"` */
            if (!start_of_name((unsigned char)t->text[k])) { k++; continue; }
            size_t e=k; while (e<t->len && (start_of_name((unsigned char)t->text[e]) || (t->text[e]>='0' && t->text[e]<='9'))) e++;
            if ((k && t->text[k-1]=='{') || path || (!k && e==t->len)) says_name(s,at,t->text+k,e-k,path?LEADS:0);
            k=e;
        }
    }
    *count=(uint32_t)s->x->refs.n-at; return at;
}
static int entry_new(Split *s,EntryKind kind,int parent,int from) {
    Entry e={.kind=kind,.file=s->file,.parent=parent,.start=s->t[from].span.start,.line=s->t[from].span.line,.col=s->t[from].span.col}; PUSH(s->x->entries,e); return s->x->entries.n-1;
}
static void defines(Split *s,int e,const Token *t) {
    size_t n; const char *w=word_of(t,&n); Entry *it=&s->x->entries.v[e]; uint32_t id=name_id(s->x,w,n);
    if (!it->define_count) it->defines=(uint32_t)s->x->refs.n;
    PUSH(s->x->refs,id); it->define_count++; if (!it->name) it->name=id;
}
static uint64_t head_hash(const Split *s,int from,int to) { uint64_t h=7; for (int i=from;i<to;i++) h=token_hash(h,&s->t[i]); return h; }
static void ends(Split *s,int e,int to) { s->x->entries.v[e].end=to?s->t[to-1].span.end:0; }
static int items(Split *s,int i,int parent,uint32_t inherits,TokenKind close);
/* What stands around a list of items: `impl .. {`, `mod x {`. */
static int container(Split *s,int e,int from,int open,uint32_t inherits) {
    Entry *it=&s->x->entries.v[e];
    it->open=s->t[open].span.end; it->head=head_hash(s,from,open+1); uint32_t n,at=names_in(s,from,open,&n);
    it=&s->x->entries.v[e]; it->says=at; it->say_count=n; it->open_line=s->t[open].span.line; it->open_col=s->t[open].span.col+1;
    int end=items(s,open+1,e,inherits,TOK_RBRACE); it=&s->x->entries.v[e];
    if (s->t[end].kind!=TOK_RBRACE) { broken_at(); broken=true; return end; }
    it->close=s->t[end].span.start; it->close_line=s->t[end].span.line; it->close_col=s->t[end].span.col; it->end=s->t[end].span.end;
    return end+1;
}
static void leaf(Split *s,int e,int from,int to) {
    uint32_t n,at=names_in(s,from,to,&n); Entry *it=&s->x->entries.v[e]; it->says=at; it->say_count=n; it->head=head_hash(s,from,to); ends(s,e,to);
}
static int one_item(Split *s,int i,int parent,uint32_t inherits) {
    int from=i; uint32_t flags=inherits; const Token *t=s->t;
    while (t[i].kind==TOK_HASH) {
        int k=i+1; bool inner=t[k].kind==TOK_BANG; if (inner) k++;
        if (inner) { int e=entry_new(s,E_INNER,parent,i); i=past(s,k); leaf(s,e,from,i); if (is_word(&t[k+1],"cfg")) broken_at(),broken=true; return i; }
        if (is_word(&t[k+1],"cfg") && t[k+2].kind==TOK_LPAREN) { int at=k+3; if (!clack_cfg_holds(t,&at)) flags|=UNBUILT; }
        if (is_word(&t[k+1],"cfg_attr")) for (int q=k+3,to=past(s,k);q<to;q++) {
            if (is_word(&t[q],"path") && t[q+1].kind==TOK_EQ) broken_at(),broken=true;
            if (is_word(&t[q],"total") || is_word(&t[q],"never_panics") || is_word(&t[q],"pure")) flags|=WHOLE|SPECIAL|PROMISES;
        }
        static const char *const whole[]={"total","never_panics","pure","unconfined","test","bench","no_mangle","swaps","export_name","macro_export","tokio","link_section","path",NULL};
        for (int q=0;whole[q];q++) if (is_word(&t[k+1],whole[q])) flags|=eq(whole[q],"path")?0:q<3?WHOLE|SPECIAL|PROMISES:WHOLE|SPECIAL;
        i=past(s,k);
    }
    if (t[i].kind==TOK_PUB) { i++; if (t[i].kind==TOK_LPAREN) i=past(s,i); }
    if (token_word(&t[i]) && t[i+1].kind==TOK_BANG) {  /* a macro: what it makes is not known, only which names are in it */
        bool rules=is_word(&t[i],"macro_rules"); int e=entry_new(s,rules?E_MACRO:E_CALL,parent,from); s->x->entries.v[e].flags=flags|WHOLE;
        int k=i+2; if (rules && token_word(&t[k])) defines(s,e,&t[k++]); else if (token_word(&t[k])) k++;
        int to=past(s,k);
        if (!rules) { Entry *it; for (int q=k;q<to;q++) if (token_word(&t[q]) && !(q && t[q-1].kind==TOK_DOT)) defines(s,e,&t[q]); it=&s->x->entries.v[e]; it->name=0; }
        if (t[to].kind==TOK_SEMI) to++;
        leaf(s,e,from,to); return to;
    }
    bool is_const=false,is_extern=false,is_unsafe=false;
    for (;;i++) {
        if (is_word(&t[i],"async") || is_word(&t[i],"default")) continue;
        if (t[i].kind==TOK_UNSAFE) { is_unsafe=true; continue; }
        if (t[i].kind==TOK_CONST && (t[i+1].kind==TOK_FN || t[i+1].kind==TOK_UNSAFE || t[i+1].kind==TOK_EXTERN)) { is_const=true; continue; }
        if (t[i].kind==TOK_EXTERN) { is_extern=true; if (t[i+1].kind==TOK_STR_LIT) i++; continue; }
        break;
    }
    (void)is_unsafe;
    TokenKind k=t[i].kind;
    if (is_extern && k==TOK_LBRACE) {
        int to=past(s,i),e=entry_new(s,E_EXTERN,parent,from); s->x->entries.v[e].flags=flags|WHOLE;
        for (int q=i;q<to;q++) if ((t[q].kind==TOK_FN || t[q].kind==TOK_STATIC) && (token_word(&t[q+1]) || t[q+1].kind==TOK_MUT)) defines(s,e,&t[q+1+(t[q+1].kind==TOK_MUT)]);
        leaf(s,e,from,to); return to;
    }
    if (k==TOK_FN) {
        int e=entry_new(s,E_FN,parent,from); if (!token_word(&t[i+1])) { broken_at(); broken=true; return s->n-1; }
        defines(s,e,&t[i+1]); if (t[i+2].kind==TOK_LT) { flags|=WHOLE; for (int q=i+3,deep=1;q<s->n && deep>0;q++) { if (t[q].kind==TOK_LT) deep++; else if (t[q].kind==TOK_GT) deep--; else if (t[q].kind==TOK_SHR) deep-=2; else if (t[q].kind!=TOK_LABEL && t[q].kind!=TOK_COMMA && t[q].kind!=TOK_COLON && t[q].kind!=TOK_PLUS) flags|=GENERIC; else if (t[q].kind==TOK_EOF) break; } if (!(flags&GENERIC) && !(inherits&WHOLE)) flags&=~(uint32_t)WHOLE; }
        if (is_const || is_extern) flags|=WHOLE;
        int q=i+2;
        for (;t[q].kind!=TOK_EOF && t[q].kind!=TOK_SEMI && t[q].kind!=TOK_LBRACE;) {
            if ((t[q].kind==TOK_REQUIRES || t[q].kind==TOK_ENSURES) && t[q+1].kind==TOK_LBRACE) { q=past(s,q+1); flags|=WHOLE; continue; }
            if (t[q].kind==TOK_LPAREN || t[q].kind==TOK_LBRACKET) { int to=past(s,q); for (int z=q;z<to;z++) if (t[z].kind==TOK_IMPL || is_word(&t[z],"Fn") || is_word(&t[z],"FnMut") || is_word(&t[z],"FnOnce")) flags|=WHOLE|GENERIC; q=to; continue; }
            if (t[q].kind==TOK_IMPL || is_word(&t[q],"Fn") || is_word(&t[q],"FnMut") || is_word(&t[q],"FnOnce")) flags|=WHOLE|GENERIC;
            q++;
        }
        s->hides=t[i+2].kind==TOK_LPAREN; s->params=s->hides?past(s,i+2):0; s->deep=0; s->local.n=0; s->in_body=false;
        if (s->hides && t[q].kind==TOK_LBRACE) for (int z=q,to=past(s,q);z<to;z++) if (t[z].kind==TOK_FN || t[z].kind==TOK_CONST || t[z].kind==TOK_STATIC || is_word(&t[z],"macro_rules")) s->hides=false;  /* an item in there does not see them */
        uint32_t n,at=names_in(s,from,q,&n); Entry *it=&s->x->entries.v[e]; it->says=at; it->say_count=n; it->head=head_hash(s,from,q); it->flags=flags;
        if (t[q].kind==TOK_SEMI) { s->hides=false; ends(s,e,q+1); return q+1; }
        if (t[q].kind!=TOK_LBRACE) { broken_at(); broken=true; return q; }
        s->in_body=true; s->deep=0; int to=past(s,q); at=names_in(s,q,to,&n); s->hides=false; it=&s->x->entries.v[e]; it->does=at; it->do_count=n; it->flags|=HAS_BODY; it->body=head_hash(s,q,to);
        it->open=t[q].span.start; it->open_line=t[q].span.line; it->open_col=t[q].span.col; ends(s,e,to); return to;
    }
    if (k==TOK_STRUCT || k==TOK_ENUM || k==TOK_TYPE || is_word(&t[i],"union")) {
        int e=entry_new(s,E_TYPE,parent,from),q=i+1; defines(s,e,&t[i+1]); s->x->entries.v[e].flags=flags|WHOLE;
        while (t[q].kind!=TOK_EOF && t[q].kind!=TOK_SEMI) {
            if (t[q].kind==TOK_LBRACE && k!=TOK_TYPE) {
                int to=past(s,q);
                LIST(int) cases={0};
                if (k==TOK_ENUM) for (int z=q+1,deep=0;z<to-1;z++) {
                    TokenKind b=t[z].kind; if (b==TOK_LPAREN || b==TOK_LBRACE || b==TOK_LBRACKET) deep++; else if (b==TOK_RPAREN || b==TOK_RBRACE || b==TOK_RBRACKET) deep--;
                    else if (!deep && token_word(&t[z]) && (t[z-1].kind==TOK_LBRACE || t[z-1].kind==TOK_COMMA || t[z-1].kind==TOK_RBRACKET)) PUSH(cases,z);
                }
                s->skip=cases.v; s->skips=cases.n; leaf(s,e,from,to); s->skips=0; free(cases.v); return to;
            }
            q=t[q].kind==TOK_LPAREN || t[q].kind==TOK_LBRACKET || t[q].kind==TOK_LBRACE?past(s,q):q+1;
        }
        leaf(s,e,from,q+1); return q+1;
    }
    if (k==TOK_IMPL || k==TOK_TRAIT) {
        int open=i; bool of=false; while (t[open].kind!=TOK_LBRACE && t[open].kind!=TOK_EOF && t[open].kind!=TOK_SEMI) { if (t[open].kind==TOK_FOR && t[open+1].kind!=TOK_LT) of=true; open=t[open].kind==TOK_LPAREN || t[open].kind==TOK_LBRACKET?past(s,open):open+1; }
        if (t[open].kind!=TOK_LBRACE) { broken_at(); broken=true; return s->n-1; }
        int e=entry_new(s,k==TOK_IMPL?E_IMPL:E_TRAIT,parent,from); uint32_t down=flags&UNBUILT;
        if (k==TOK_TRAIT) { defines(s,e,&t[i+1]); down|=WHOLE|GENERIC|OF_TRAIT; }
        else {
            bool open_type=false; if (t[i+1].kind==TOK_LT) for (int q=i+2,deep=1;q<open && deep>0;q++) { if (t[q].kind==TOK_LT) deep++; else if (t[q].kind==TOK_GT) deep--; else if (t[q].kind==TOK_SHR) deep-=2; else if (t[q].kind!=TOK_LABEL && t[q].kind!=TOK_COMMA && t[q].kind!=TOK_COLON && t[q].kind!=TOK_PLUS) open_type=true; }
            if (open_type) down|=WHOLE|GENERIC; if (of) { flags|=TRAIT_IMPL; down|=TRAIT_IMPL; }
        }
        s->x->entries.v[e].flags=flags|(down&(WHOLE|GENERIC)); return container(s,e,from,open,down);
    }
    if (k==TOK_MOD) {
        bool out=t[i+2].kind==TOK_SEMI; int e=entry_new(s,out?E_FILE_MOD:E_MOD,parent,from); defines(s,e,&t[i+1]); s->x->entries.v[e].flags=flags;
        if (out) { leaf(s,e,from,i+3); return i+3; }
        return container(s,e,from,i+2,flags&UNBUILT);
    }
    if (k==TOK_USE) {
        int e=entry_new(s,E_USE,parent,from),q=i+1; s->x->entries.v[e].flags=flags|WHOLE;
        for (;t[q].kind!=TOK_SEMI && t[q].kind!=TOK_EOF;q++) {
            TokenKind after=t[q+1].kind; if (t[q].kind==TOK_AS) s->x->entries.v[e].flags|=RENAMES; if (t[q].kind==TOK_STAR) s->x->entries.v[e].flags|=GLOB;
            if (after==TOK_COMMA || after==TOK_RBRACE || after==TOK_SEMI) { if (token_word(&t[q])) defines(s,e,&t[q]); else if (t[q].kind==TOK_SELF_LOWER) for (int z=q;z>i;z--) if (t[z].kind==TOK_LBRACE && z>i+2) { if (token_word(&t[z-2])) defines(s,e,&t[z-2]); break; } }
        }
        leaf(s,e,from,q+1); return q+1;
    }
    if (k==TOK_CONST || k==TOK_STATIC) {
        int q=i+1; if (t[q].kind==TOK_MUT) q++; int e=entry_new(s,E_CONST,parent,from); if (token_word(&t[q])) defines(s,e,&t[q]); s->x->entries.v[e].flags=flags|WHOLE;
        while (t[q].kind!=TOK_SEMI && t[q].kind!=TOK_EOF) q=t[q].kind==TOK_LPAREN || t[q].kind==TOK_LBRACKET || t[q].kind==TOK_LBRACE?past(s,q):q+1;
        leaf(s,e,from,q+1); return q+1;
    }
    broken_at(),broken=true; return s->n-1;
}
static int items(Split *s,int i,int parent,uint32_t inherits,TokenKind close) {
    while (!broken && i<s->n && s->t[i].kind!=TOK_EOF && s->t[i].kind!=close) {
        if (s->t[i].kind==TOK_SEMI) { i++; continue; }
        i=one_item(s,i,parent,inherits);
    }
    return i;
}
/* A key says which item it is, wherever it stands: by what it is in, its kind and name, and its number among those that are alike. */
static void keys(Index *x,const Filed *f) {
    enum { SLOTS=1<<14 }; static uint64_t taken[SLOTS]; static uint32_t number[SLOTS],mark[SLOTS],round; round++;
    uint64_t file=mix(3,str(x,f->path),strlen(str(x,f->path)));
    for (uint32_t i=f->first;i<f->first+f->count;i++) {
        Entry *e=&x->entries.v[i]; uint64_t h=e->parent<0?file:x->entries.v[e->parent].key; h=mix(h,&e->kind,4);
        if (e->kind==E_IMPL || e->kind==E_USE || e->kind==E_CALL || e->kind==E_INNER || e->kind==E_EXTERN) h=mix(h,&e->head,8); else { const char *n=str(x,e->name); h=mix(h,n,strlen(n)); }
        uint32_t at=(uint32_t)h&(SLOTS-1),steps=0; while (mark[at]==round && taken[at]!=h && ++steps<SLOTS) at=(at+1)&(SLOTS-1);
        if (steps>=SLOTS) { broken_at(); broken=true; return; }
        if (mark[at]!=round) { mark[at]=round; taken[at]=h; number[at]=0; }
        uint32_t nth=number[at]++; e->key=mix(h,&nth,4);
    }
}
static int file_of(const Index *x,const char *path) { for (int i=0;i<x->files.n;i++) if (eq(str(x,x->files.v[i].path),path)) return i; return NONE; }
static bool look_at(const char *path,Filed *f) {
    size_t len; const char *text=clack_unsaved?clack_unsaved(path,&len):NULL;  /* an editor has it open: what counts is the text */
    if (text) { f->mtime=(int64_t)(mix(3,text,len)>>1); f->size=(int64_t)len; f->inode=NONE; return true; }
    struct stat st; if (stat(path,&st)) return false;
#ifdef __APPLE__
    f->mtime=(int64_t)st.st_ctimespec.tv_sec*1000000000+st.st_ctimespec.tv_nsec;  /* of any change: the other one can be set back */
#elif defined(_WIN32)
    f->mtime=(int64_t)st.st_mtime*1000000000;
#else
    f->mtime=(int64_t)st.st_ctim.tv_sec*1000000000+st.st_ctim.tv_nsec;
#endif
    f->size=(int64_t)st.st_size; f->inode=(int64_t)st.st_ino; return true;
}
static int split(Index *x,const SourceFile *sf,const TokenList *tokens) {
    Filed f={.path=text_add(x,sf->path,strlen(sf->path)),.mod=NONE,.first=(uint32_t)x->entries.n,.memory=sf->in_memory,.hash=mix(5,sf->data,sf->len)};
    if (!sf->in_memory && !look_at(sf->path,&f)) broken_at(),broken=true;
    if (tokens->included) broken_at(),broken=true;  /* `include!` */
    PUSH(x->files,f); int id=x->files.n-1;
    Split s={.x=x,.t=tokens->items,.n=tokens->count,.file=id}; items(&s,0,NONE,0,TOK_EOF); free(s.local.v);
    x->files.v[id].count=(uint32_t)x->entries.n-f.first; if (!broken) keys(x,&x->files.v[id]);
    return id;
}
static bool ours(const SourceFile *sf) { return strncmp(sf->path,"clack/",6)!=0; }  /* not the library's own sources */
/* `file ids` of this run to files of the index. */
static int *filed; static int filed_cap;
static int filed_as(int file_id) { return file_id>=0 && file_id<filed_cap?filed[file_id]-1:NONE; }
static void file_is(int file_id,int id) {
    if (file_id>=filed_cap) { int cap=file_id*2+64; filed=realloc(filed,sizeof(int)*(size_t)cap); if (!filed) exit(1); memset(filed+filed_cap,0,sizeof(int)*(size_t)(cap-filed_cap)); filed_cap=cap; }
    filed[file_id]=id+1;
}
void clack_slice_file(const SourceSet *ss,int file_id,const TokenList *tokens) {
    if (clack_slice!=SLICE_LEARN || broken || !ours(&ss->files[file_id])) return;
    int id=file_of(&now,ss->files[file_id].path); if (id<0) id=split(&now,&ss->files[file_id],tokens);
    file_is(file_id,id);
}
/* The entry that begins right there. */
static int entry_at(const Index *x,int file,uint32_t start) {
    if (file<0) return NONE;
    int lo=(int)x->files.v[file].first,hi=lo+(int)x->files.v[file].count-1;  /* they are in the order in which they begin */
    while (lo<=hi) { int mid=(lo+hi)/2; uint32_t at=x->entries.v[mid].start; if (at==start) { while (mid>(int)x->files.v[file].first && x->entries.v[mid-1].start==start) mid--; return mid; } if (at<start) lo=mid+1; else hi=mid-1; }
    return NONE;
}
void clack_slice_module(const SourceSet *ss,Span at,int file_id) {
    (void)ss; if (clack_slice!=SLICE_LEARN || broken) return;
    int in=filed_as(at.file_id),of=filed_as(file_id); if (in<0 || of<0) return;
    int e=entry_at(&now,in,at.start); if (e<0) { broken_at(); broken=true; return; }
    now.files.v[of].mod=e;
}
static uint32_t of_env(const char *name);
void clack_slice_outside(const char *kind,const char *name,bool there) {
    if (clack_slice==SLICE_OFF) return;
    Index *x=&now; Outside o={text_add(x,kind,strlen(kind)),text_add(x,name,strlen(name)),eq(kind,"env")?of_env(name):there};
    for (int i=0;i<x->outside.n;i++) if (eq(str(x,x->outside.v[i].name),name) && eq(str(x,x->outside.v[i].kind),kind)) return;
    PUSH(x->outside,o);
}
void clack_slice_program(bool *abstract,bool *methods) {
    if (clack_slice==SLICE_LEARN) { now.h.whole=*abstract?clack_cfg.whole?2:1:0; now.h.methods=*methods; }
    else if (clack_slice==SLICE_PART) { *abstract|=was.h.whole!=0; *methods|=was.h.methods!=0; }
}

/* ---- reading and writing the index ---- */
#define PARTS(X) X(files) X(entries) X(refs) X(facts) X(places) X(marks) X(outside) X(text)
static void index_free(Index *x) {
#ifndef _WIN32
    if (x->map) { munmap(x->map,x->map_len); *x=(Index){0}; return; }
#endif
#define X(p) free(x->p.v);
    PARTS(X)
#undef X
    free(x->slots); *x=(Index){0};
}
static size_t aligned(size_t n) { return (n+7)&~(size_t)7; }
static bool index_read(Index *x,const char *path) {
    size_t len=0; char *data=NULL;
#ifndef _WIN32
    int fd=open(path,O_RDONLY); struct stat st; if (fd<0) return false;
    if (!fstat(fd,&st) && st.st_size>(off_t)sizeof(Head)) { len=(size_t)st.st_size; data=mmap(NULL,len,PROT_READ|PROT_WRITE,MAP_PRIVATE,fd,0); if (data==MAP_FAILED) data=NULL; }
    close(fd); if (!data) return false;
#else
    data=clack_read_file_all(path,&len); if (!data || len<=sizeof(Head)) { free(data); return false; }
#endif
    *x=(Index){.map=data,.map_len=len}; memcpy(&x->h,data,sizeof(Head)); size_t at=aligned(sizeof(Head)); bool ok=!memcmp(x->h.magic,"CLSLICE4",8);
#define X(p) if (ok) { size_t n=(size_t)x->h.p*sizeof(*x->p.v); ok=n<=len && at<=len-n; if (ok) { x->p.v=(void *)(data+at); x->p.n=(int)x->h.p; at=aligned(at+n); } }
    PARTS(X)
#undef X
    if (ok) { size_t n=(size_t)x->h.name_cap*sizeof(uint32_t); ok=at<=len && n<=len-at; x->slots=(uint32_t *)(data+at); x->slot_cap=(int)x->h.name_cap; x->names=(int)x->h.names; ok=ok && at+n==len; }
    if (!ok) index_free(x);
    return ok;
}
static void index_write(Index *x,const char *path) {
    memcpy(x->h.magic,"CLSLICE4",8); x->h.names=(uint32_t)x->names; x->h.name_cap=(uint32_t)x->slot_cap; x->h.written=begun;
    size_t len=aligned(sizeof(Head));
#define X(p) x->h.p=(uint32_t)x->p.n; len=aligned(len+(size_t)x->p.n*sizeof(*x->p.v));
    PARTS(X)
#undef X
    len+=(size_t)x->slot_cap*sizeof(uint32_t); char *data=calloc(1,len); if (!data) return;
    memcpy(data,&x->h,sizeof(Head)); size_t at=aligned(sizeof(Head));
#define X(p) if (x->p.n) memcpy(data+at,x->p.v,(size_t)x->p.n*sizeof(*x->p.v)); at=aligned(at+(size_t)x->p.n*sizeof(*x->p.v));
    PARTS(X)
#undef X
    if (x->slot_cap) memcpy(data+at,x->slots,(size_t)x->slot_cap*sizeof(uint32_t));
    clack_write_file_atomic(path,data,len); free(data);
}

/* ---- what an edit can have changed ---- */
static unsigned char *want;       /* by entry of `now`: 1 its head is part of the program, 2 all of it */
static bool *checked;             /* .. it is checked for its own sake */
static int32_t *before;           /* .. what it was in `was`, or NONE */
enum { AS_ITEM=1, AS_MEMBER=2, AS_LEAD=4, AS_TYPE=8 };
typedef struct { uint32_t *from,*to; } Lists;  /* by place in `text`: from[name]..from[name+1] in `to` */
static Lists defining,naming;     /* the entries that define a name; the impls whose head has it */
static bool built(const Index *x,int e) { for (;e>=0;e=x->entries.v[e].parent) if (x->entries.v[e].flags&UNBUILT) return false; return true; }
static bool is_member(const Index *x,int e) { int p=x->entries.v[e].parent; return p>=0 && (x->entries.v[p].kind==E_IMPL || x->entries.v[p].kind==E_TRAIT); }
static void *zeroed(size_t n) { void *p=calloc(1,n+1); if (!p) { fputs("clack: out of memory\n",stderr); exit(1); } return p; }
static Lists lists(const Index *x,bool heads) {
    size_t n=(size_t)x->text.n+2; Lists l={zeroed(n*sizeof(uint32_t)),NULL};
    for (int pass=0;pass<2;pass++) {
        for (int i=0;i<x->entries.n;i++) {
            const Entry *e=&x->entries.v[i]; if ((heads && e->kind!=E_IMPL) || !built(x,i)) continue;
            uint32_t from=heads?e->says:e->defines,count=heads?e->say_count:e->define_count;
            for (uint32_t k=from;k<from+count;k++) { uint32_t name=x->refs.v[k]; if (name&MEMBER) continue; name&=NAME; if (!pass) l.from[name+1]++; else l.to[l.from[name]++]=(uint32_t)i; }
        }
        if (!pass) { for (size_t i=1;i<n;i++) l.from[i]+=l.from[i-1]; l.to=zeroed(((size_t)l.from[n-1]+1)*sizeof(uint32_t)); }
    }
    for (size_t i=n-1;i>0;i--) l.from[i]=l.from[i-1];
    l.from[0]=0; return l;
}
#define EACH(l,name,e) for (uint32_t at_##e=(l).from[name],e;at_##e<(l).from[(name)+1] && ((e=(l).to[at_##e]),true);at_##e++)

/* `use Colour::Red;`, `use Colour::*;`: what they bring in is a part of a type. */
static bool of_type(const Index *x,const Entry *use) {
    for (uint32_t k=use->says;k<use->says+use->say_count;k++) if (x->refs.v[k]&LEADS) EACH(defining,x->refs.v[k]&NAME,d) if (now.entries.v[d].kind==E_TYPE) return true;
    return false;
}
typedef struct { unsigned char *names; bool all; } Spread;
static unsigned char as_what(const Index *x,int i) { EntryKind k=x->entries.v[i].kind; return (unsigned char)(AS_ITEM|(is_member(x,i)?AS_MEMBER:0)|(k==E_TYPE || k==E_TRAIT || k==E_USE || k==E_MACRO?AS_TYPE:0)); }
static void moved(Spread *s,const Index *x,int i) {  /* this item is new, gone or another one */
    const Entry *e=&x->entries.v[i]; if (!built(x,i)) return;
    if (e->kind==E_CALL || e->kind==E_INNER || e->kind==E_MOD || e->kind==E_FILE_MOD || (e->flags&GLOB)) { s->all=true; return; }
    if (e->kind==E_IMPL) { for (uint32_t k=e->says;k<e->says+e->say_count;k++) if (!(x->refs.v[k]&MEMBER)) EACH(defining,x->refs.v[k]&NAME,d) if (now.entries.v[d].kind==E_TYPE || now.entries.v[d].kind==E_TRAIT) s->names[x->refs.v[k]&NAME]|=AS_ITEM|AS_TYPE; return; }
    for (uint32_t k=e->defines;k<e->defines+e->define_count;k++) s->names[x->refs.v[k]]|=as_what(x,i);
}
/* Its head is another one, or it is new or gone. In a trait or an impl of one that changes these: who has the trait does what it asks for no more,
 * and `a + b` never says `add`. */
static void moved_whole(Spread *s,const Index *x,int i) {
    moved(s,x,i); int p=x->entries.v[i].parent;
    if (p>=0 && built(x,i) && (x->entries.v[p].kind==E_TRAIT || (x->entries.v[p].kind==E_IMPL && x->entries.v[p].flags&TRAIT_IMPL))) moved(s,x,p);
}
static bool says_one(const Index *x,const Spread *s,uint32_t from,uint32_t count) {
    for (uint32_t k=from;k<from+count;k++) { uint32_t n=x->refs.v[k]; if (s->names[n&NAME]&(n&MEMBER?AS_MEMBER:n&HIDDEN?AS_TYPE:AS_ITEM)) return true; }
    return false;
}
static void wished(void) {
    for (int w=0;w<clack_wish_count;w++) {
        int f=file_of(&now,clack_wishes[w].path); if (f<0) continue;
        for (uint32_t i=now.files.v[f].first,to=i+now.files.v[f].count;i<to;i++) { const Entry *e=&now.entries.v[i]; if (e->kind==E_FN && e->start<=clack_wishes[w].end && e->end>=clack_wishes[w].start && built(&now,(int)i)) checked[i]=true; }
    }
}
/* Which functions have to be checked. False: all of them, or it cannot be told. */
static bool affected(bool *some) {
    Spread s={.names=zeroed((size_t)now.text.n)}; bool any=false; int count=0,functions=0;
    unsigned char *kept=zeroed((size_t)was.entries.n); wished();
    for (int i=0;i<now.entries.n;i++) {
        const Entry *e=&now.entries.v[i],*o=before[i]>=0?&was.entries.v[before[i]]:NULL;
        if (o) kept[before[i]]=1;
        if (!o || o->head!=e->head || ((o->flags^e->flags)&(WHOLE|UNBUILT|HAS_BODY|GENERIC))) { moved_whole(&s,&now,i); if (o) moved_whole(&s,&was,before[i]); any=true; checked[i]=built(&now,i); }
        else if ((o->body!=e->body || checked[i]) && built(&now,i)) { checked[i]=any=true; if (e->flags&WHOLE) moved(&s,&now,i); }
    }
    for (int i=0;i<was.entries.n;i++) if (!kept[i]) { moved_whole(&s,&was,i); any=true; }
    free(kept);
    bool spreads=false; for (int i=0;i<now.text.n && !spreads;i++) spreads=s.names[i]!=0;
    for (bool more=spreads && !s.all;more;) {  /* what has a part of such a type, or gives one, is another one as well */
        more=false;
        for (int i=0;i<now.entries.n;i++) {
            const Entry *e=&now.entries.v[i]; if (e->kind==E_IMPL || e->kind==E_INNER || e->kind==E_MOD || e->kind==E_FILE_MOD || !e->define_count || !built(&now,i)) continue;
            unsigned char as=as_what(&now,i); if ((s.names[now.refs.v[e->defines]]&as)==as || !says_one(&now,&s,e->says,e->say_count)) continue;
            if (e->kind==E_USE && !(e->flags&RENAMES) && !of_type(&now,e)) continue;
            if (e->kind==E_CALL) { s.all=true; break; }
            for (uint32_t k=e->defines;k<e->defines+e->define_count;k++) s.names[now.refs.v[k]]|=as;
            more=true;
        }
    }
    /* What is checked only where it is used (it takes a closure or any type, or is worked out while compiling) needs those who use it, and
     * these theirs if they are of that kind, too. */
    for (bool more=spreads && !s.all;more;) {
        more=false;
        for (int i=0;i<now.entries.n && !s.all;i++) {
            const Entry *e=&now.entries.v[i]; if (e->kind!=E_FN || !(e->flags&WHOLE) || checked[i] || !built(&now,i)) continue;
            if (says_one(&now,&s,e->says,e->say_count) || says_one(&now,&s,e->does,e->do_count)) { checked[i]=more=true; moved(&s,&now,i); }
        }
    }
    for (int i=0;i<now.entries.n && !s.all;i++) {
        const Entry *e=&now.entries.v[i]; if (!built(&now,i)) continue;
        functions+=e->kind==E_FN;
        if (spreads && !checked[i] && (says_one(&now,&s,e->says,e->say_count) || says_one(&now,&s,e->does,e->do_count) || (e->parent>=0 && now.entries.v[e->parent].kind==E_IMPL && says_one(&now,&s,now.entries.v[e->parent].says,now.entries.v[e->parent].say_count)))) checked[i]=e->kind!=E_USE;
        count+=checked[i] && e->kind==E_FN;
    }
    free(s.names); *some=any; now.h.functions=(uint32_t)functions;
    return !s.all && (functions<400 || count*2<functions);
}

/* ---- the small program ---- */
static unsigned char *seen;  /* by name: how it was mentioned */
 static LIST(uint32_t) mentioned; static LIST(int) taken;
static void take(int e); static const char *why="";
static void mention(uint32_t ref) {
    uint32_t name=ref&NAME; unsigned char as=ref&MEMBER?AS_MEMBER:ref&LEADS?AS_LEAD:ref&HIDDEN?AS_TYPE:AS_ITEM|AS_MEMBER;
    if ((seen[name]&as)!=as) { seen[name]|=as; PUSH(mentioned,name); }
}
static bool within(int e) { int p=now.entries.v[e].parent; return p<0 || want[p]; }
static void open_file(int file) {
    Filed *f=&now.files.v[file]; if (f->mod>=0) take(f->mod);
    for (uint32_t i=f->first;i<f->first+f->count;i++) if (now.entries.v[i].parent<0 && (now.entries.v[i].kind==E_USE || now.entries.v[i].kind==E_INNER)) take((int)i);
}
static void take(int i) {
    Entry *e=&now.entries.v[i]; int how=checked[i] || (e->flags&WHOLE) || e->kind!=E_FN?2:1;
    if (want[i]>=how || (e->flags&UNBUILT)) return;
    if (!want[i] && getenv("CLACK_SLICE_SHOW")) fprintf(stderr,"  %s %d <- %s\n",e->name?str(&now,e->name):"-",e->kind,why);
    bool first=!want[i]; want[i]=(unsigned char)how; PUSH(taken,i);
    if (first) { if (e->parent>=0) take(e->parent); else open_file(e->file); }
}
/* What a `use` that is there leads to, once a name it brings in is asked for: the modules on its way, which may hand on what they have from others. */
static void brings(int i) {
    const Entry *e=&now.entries.v[i]; bool asked=e->flags&GLOB;
    for (uint32_t k=e->defines;k<e->defines+e->define_count && !asked;k++) asked=seen[now.refs.v[k]]&(AS_ITEM|AS_LEAD|AS_TYPE);
    for (uint32_t k=e->says;k<e->says+e->say_count && asked;k++) if (now.refs.v[k]&LEADS || e->flags&RENAMES) mention(now.refs.v[k]);
}
static void taken_in(int i) {  /* what comes with an item */
    Entry *e=&now.entries.v[i]; why=e->name?str(&now,e->name):"-";
    if (e->kind==E_USE && !checked[i]) { brings(i); return; }
    if (e->kind==E_INNER) return;
    for (uint32_t k=e->says;k<e->says+e->say_count;k++) mention(now.refs.v[k]);
    if (want[i]==2) for (uint32_t k=e->does;k<e->does+e->do_count;k++) mention(now.refs.v[k]);
    if (e->kind==E_TYPE || e->kind==E_TRAIT) EACH(defining,e->name,c) if (now.entries.v[c].kind==E_CALL) take((int)c);  /* it may make an impl for it */
    if (e->kind==E_TYPE || e->kind==E_TRAIT) EACH(naming,e->name,m) {
        bool typed=e->kind==E_TYPE; const Entry *im=&now.entries.v[m];
        if (!typed) { typed=true; for (uint32_t k=im->says;k<im->says+im->say_count && typed;k++) if (!(now.refs.v[k]&MEMBER)) EACH(defining,now.refs.v[k]&NAME,d) if (now.entries.v[d].kind==E_TYPE && !want[d]) typed=false; }
        if (typed) take((int)m);
    }
    if (e->kind==E_IMPL || e->kind==E_TRAIT || e->kind==E_MOD) for (int c=i+1;c<now.entries.n && now.entries.v[c].file==e->file && now.entries.v[c].start<e->end;c++) if (now.entries.v[c].parent==i) {
        const Entry *in=&now.entries.v[c];
        if (e->kind==E_TRAIT || (e->flags&TRAIT_IMPL) || in->kind!=E_FN?e->kind!=E_MOD || in->kind==E_USE:(seen[in->name]&~AS_TYPE) && e->kind==E_IMPL) take(c);
    }
}
/* A name that Rust has without a `use`: a macro of the program that is given it does not make it. */
static bool usual(uint32_t name) {
    static const char *const all[]={"Vec","String","Option","Some","None","Result","Ok","Err","Box","Self","new","str","bool","char","u8","u16","u32","u64","i8","i16","i32","i64","f32","f64","usize","isize","u128","i128","Default","Clone","Copy","Drop","Fn","FnMut","FnOnce","From","Into","Iterator","ToString","crate","super","std","core",NULL};
    for (int i=0;all[i];i++) if (eq(str(&now,name),all[i])) return true;
    return false;
}
static LIST(char *) asked_for;    /* names that were not found when a part was checked, though the program has them */
static bool all_asked;           /* the heads of all: what is valid can hang on something that no name leads to */
static void select_parts(void) {
    seen=zeroed((size_t)now.text.n); mentioned.n=taken.n=0;
    for (int i=0;i<asked_for.n;i++) { uint32_t n=name_find(&now,asked_for.v[i],strlen(asked_for.v[i])); if (n) { mention(n); mention(n|LEADS); EACH(defining,n,d) take((int)d); } }
    for (int i=0;i<now.entries.n && all_asked;i++) take(i);
    for (int i=0;i<now.entries.n;i++) {
        const Entry *e=&now.entries.v[i];
        if (checked[i] && before[i]<0) for (uint32_t k=e->defines;k<e->defines+e->define_count;k++) mention(now.refs.v[k]);  /* another one of that name is a fault */
        if (checked[i] || (e->kind==E_FN && e->parent<0 && eq(str(&now,e->name),"main"))) take(i);
    }
    for (int a=0,b=0;a<taken.n || b<mentioned.n;) {
        if (a<taken.n) { taken_in(taken.v[a++]); continue; }
        uint32_t name=mentioned.v[b++]; static char w[200]; snprintf(w,200,"name %s",str(&now,name)); why=w;
        EACH(defining,name,d) {
            const Entry *e=&now.entries.v[d]; bool member=is_member(&now,(int)d);
            if (member) { if (seen[name]==AS_TYPE) continue; if (now.entries.v[e->parent].kind==E_TRAIT || within((int)d)) take((int)d); }
            else if (e->kind==E_USE) { if (want[d]) brings((int)d); }
            else if (e->kind==E_CALL) { bool alone=!usual(name); EACH(defining,name,o) alone&=now.entries.v[o].kind==E_CALL; if (alone) take((int)d); }
            else if (seen[name]&(e->kind==E_FILE_MOD || e->kind==E_MOD?AS_LEAD:e->kind==E_FN || e->kind==E_CONST?AS_ITEM:AS_ITEM|AS_LEAD|AS_TYPE)) { take((int)d); if (e->kind==E_FILE_MOD) for (int f=0;f<now.files.n;f++) if (now.files.v[f].mod==(int)d) open_file(f); }
        }
    }
    if (getenv("CLACK_SLICE_SHOW")) for (int i=0;i<taken.n;i++) { const Entry *e=&now.entries.v[taken.v[i]]; fprintf(stderr,"%d %s %s (%u %u)\n",want[taken.v[i]],(const char *[]){"fn","type","trait","impl","mod","file","use","const","macro","call","extern","inner"}[e->kind],e->kind==E_IMPL?str(&now,now.refs.v[e->says]&NAME):e->name?str(&now,e->name):"",e->say_count,e->do_count); }
    free(seen); seen=NULL;
}
bool clack_lex_part(Arena *arena,const SourceFile *sf,bool rust,size_t from,size_t to,uint32_t line,uint32_t col,TokenList *out,DiagList *diags);
static void put(TokenList *out,TokenKind k,Span at) {
    out->items=grown(out->items,out->count,&out->cap,sizeof(Token)); const char *s=token_kind_name(k);
    out->items[out->count++]=(Token){.kind=k,.span=at,.text=s,.len=strlen(s)};
}
bool clack_slice_lex(Arena *arena,SourceSet *ss,int file_id,bool rust,TokenList *out,DiagList *diags) {
    SourceFile sf=ss->files[file_id]; if (clack_slice!=SLICE_PART || !ours(&sf)) return false;
    int id=file_of(&now,sf.path); if (id<0) { broken_at(); broken=true; return false; }
    file_is(file_id,id); *out=(TokenList){0}; Filed *f=&now.files.v[id]; int open=NONE;
#define CLOSE(until) while (open>=0 && now.entries.v[open].end<=(until)) { Entry *c=&now.entries.v[open]; put(out,TOK_RBRACE,(Span){file_id,c->close,c->end,c->close_line,c->close_col}); open=c->parent; }
    for (uint32_t i=f->first;i<f->first+f->count;i++) {
        Entry *e=&now.entries.v[i]; if (!want[i]) continue;
        CLOSE(e->start)
        bool holds=e->kind==E_IMPL || e->kind==E_TRAIT || e->kind==E_MOD,head=e->kind==E_FN && want[i]==1 && (e->flags&HAS_BODY);
        clack_lex_part(arena,&sf,rust,e->start,holds || head?e->open:e->end,e->line,e->col,out,diags);
        if (holds) open=(int)i;
        if (head) { static const TokenKind nothing[]={TOK_LBRACE,TOK_LOOP,TOK_LBRACE,TOK_RBRACE,TOK_RBRACE}; Span at={file_id,e->open,e->open+1,e->open_line,e->open_col}; for (int k=0;k<5;k++) put(out,nothing[k],at); }
    }
    CLOSE(UINT32_MAX)
    Span end={file_id,(uint32_t)sf.len,(uint32_t)sf.len,1,1}; put(out,TOK_EOF,end); out->items[out->count-1].int_val=rust;
    return true;
}
bool clack_slice_new_use(const SourceSet *ss,Span at) {
    if (clack_slice!=SLICE_PART) return true;
    (void)ss; int e=entry_at(&now,filed_as(at.file_id),at.start); return e>=0 && checked[e];
}

/* ---- what the stages found out ---- */
/* The entry of an item that is there as it was written: no copy for certain types, and nothing that was made of a part of it. */
static int entry_of(const Item *it) {
    if (it->span.file_id<0) return NONE;
    int e=entry_at(&now,filed_as(it->span.file_id),it->span.start); if (e<0) return NONE;
    const Entry *x=&now.entries.v[e]; bool fn=it->kind==ITEM_FN,type=it->kind==ITEM_STRUCT || it->kind==ITEM_ENUM;
    if (fn?x->kind!=E_FN || it->for_types || it->is_cell:type?x->kind!=E_TYPE:true) return NONE;
    if (x->flags&GENERIC || !eq(it->source_name?it->source_name:it->name,str(&now,x->name))) return NONE;
    return e;
}
/* The one that this function is written in, itself or a part of it. */
static int entry_around(const Item *it) {
    int file=filed_as(it->span.file_id),found=NONE; if (file<0) return NONE;
    int lo=(int)now.files.v[file].first,hi=lo+(int)now.files.v[file].count-1;
    while (lo<=hi) { int mid=(lo+hi)/2; if (now.entries.v[mid].start<=it->span.start) { found=mid; lo=mid+1; } else hi=mid-1; }
    while (found>=0 && now.entries.v[found].end<=it->span.start) found=now.entries.v[found].parent;
    return found;
}
void clack_slice_effects(const SourceSet *ss,SemaProgram *p,unsigned *effects,bool done) {
    (void)ss; if (clack_slice==SLICE_OFF || broken) return;
    for (int i=0;i<p->fn_count;i++) {
        int e=entry_of(p->all_fns[i]); if (e<0) continue;
        Entry *x=&now.entries.v[e]; bool known=clack_slice==SLICE_PART && !checked[e];
        if (!done) { if (known) effects[i]|=x->effects; }
        else if (!known) { if (clack_slice==SLICE_PART && before[e]>=0 && (effects[i]&~x->effects) && now.h.aborts&2) broken_at(),broken=true; x->effects=effects[i]; }
    }
}
void clack_slice_stops(const SemaProgram *p,bool *stops,bool *aborts,bool done) {
    if (clack_slice==SLICE_OFF || broken) return;
    if (!done && clack_slice==SLICE_PART) *aborts|=now.h.aborts&1;
    if (done && *aborts) { if (clack_slice==SLICE_PART && !(now.h.aborts&1)) broken_at(),broken=true; now.h.aborts|=1; }
    for (int i=0;stops && i<p->fn_count;i++) {
        int e=entry_of(p->all_fns[i]); if (e<0) continue;
        Entry *x=&now.entries.v[e];
        if (!done) { if (clack_slice==SLICE_PART && (x->flags&STOPS)) stops[i]=true; }
        else if (stops[i]) { if (clack_slice==SLICE_PART && !(x->flags&STOPS) && before[e]>=0) broken_at(),broken=true; x->flags|=STOPS; }
    }
}
bool clack_slice_facts(const Item *fn,unsigned char *keeps,unsigned char *gives,bool done) {
    if (clack_slice==SLICE_OFF || broken) return true;
    int e=entry_of(fn); if (e<0) return false;
    Entry *x=&now.entries.v[e]; size_t n=(size_t)fn->param_count; unsigned char *at=(x->flags&FACTS) && x->params==n?now.facts.v+x->facts:NULL;
    if (!done) { if (clack_slice==SLICE_PART && !checked[e] && at) { for (size_t i=0;i<n;i++) gives[i]|=at[i]; for (size_t i=0;i<n*n;i++) keeps[i]|=at[n+i]; } return at!=NULL; }
    if (clack_slice==SLICE_PART && !checked[e]) return true;
    if (at) {
        bool more=false; for (size_t i=0;i<n;i++) more|=(gives[i]&~at[i])!=0; for (size_t i=0;i<n*n;i++) more|=(keeps[i]&~at[n+i])!=0;
        if (more && clack_slice==SLICE_PART) { broken_at(); broken=true; return true; }  /* its callers were checked with less */
        memcpy(at,gives,n); if (n) memcpy(at+n,keeps,n*n); return true;
    }
    x->facts=(uint32_t)now.facts.n; x->params=(uint32_t)n; x->flags|=FACTS;
    for (size_t i=0;i<n;i++) PUSH(now.facts,gives[i]);
    for (size_t i=0;i<n*n;i++) PUSH(now.facts,keeps[i]);
    return true;
}
/* Whether a closure stays with the function that gets it, or is written out where that is called: what the other functions do decides it. */
void clack_slice_stays(const Item *fn,int param,bool *stays,bool done) {
    if (clack_slice==SLICE_OFF || broken) return;
    int e=fn->span.file_id<0?NONE:entry_at(&now,filed_as(fn->span.file_id),fn->span.start); if (e<0 || now.entries.v[e].kind!=E_FN) return;
    Entry *x=&now.entries.v[e]; uint64_t known=UINT64_C(1)<<(2*(param&31)),is=known<<1;
    if (param>31) { broken_at(); broken=true; return; }
    if (clack_slice==SLICE_PART && (x->stays&known)) {
        if (!checked[e]) *stays=(x->stays&is)!=0;
        else if (done && *stays!=((x->stays&is)!=0)) broken_at(),broken=true;  /* its callers were checked with the other way */
    } else if (done) x->stays|=known|(*stays?is:0);
}
/* Places that texts come to: what a function returns and is given, and the parts of a type, by their number in the item. */
enum { LOOSE=0x40000000 };  /* of a copy for certain types: which one is not said */
typedef struct { unsigned char *at; uint32_t entry,place,had; } Place;
static LIST(Place) spots; static uint32_t *spot_slots; static uint32_t spot_cap;
static uint32_t *spot(const unsigned char *at) { uint32_t i=(uint32_t)(((uintptr_t)at*0x9E3779B97F4A7C15ull)>>32)&(spot_cap-1); while (spot_slots[i] && spots.v[spot_slots[i]-1].at!=at) i=(i+1)&(spot_cap-1); return &spot_slots[i]; }
static uint32_t *first_place;  /* by entry: its first in now.places, plus one */
static uint32_t *known_bits(uint32_t entry,uint32_t place) {
    for (uint32_t i=first_place?first_place[entry]:0;i && i<=(uint32_t)now.places.n && now.places.v[i-1].entry==entry;i++) if (now.places.v[i-1].place==place) return &now.places.v[i-1].bits;
    return NULL;
}
static void spot_new(unsigned char *at,int e,uint32_t place,bool loose) {
    if (loose) place|=LOOSE;
    Place p={at,(uint32_t)e,place,0};
    if (clack_slice==SLICE_PART && !loose) { uint32_t *b=known_bits((uint32_t)e,place); if (b) p.had=*b; bool own=place==0 && checked[e] && now.entries.v[e].kind==E_FN; if (!own) *at|=(unsigned char)p.had; }
    PUSH(spots,p);
}
static void spot_type(TypeExpr *t,int e,uint32_t *n,bool loose,int deep) {
    if (!t || deep>8) return;
    spot_new(&t->texts,e,(*n)++,loose); spot_type(t->inner,e,n,loose,deep+1);
    for (int i=0;i<t->arg_count;i++) spot_type(t->args[i],e,n,loose,deep+1);
}
void clack_slice_places(const SemaProgram *p) {
    if (clack_slice==SLICE_OFF || broken) return;
    spots.n=0;
    if (clack_slice==SLICE_PART) { first_place=zeroed(sizeof(uint32_t)*(size_t)now.entries.n); for (int i=now.places.n-1;i>=0;i--) first_place[now.places.v[i].entry]=(uint32_t)i+1; }
    for (int i=0;i<p->fn_count;i++) {
        Item *f=p->all_fns[i]; int e=entry_of(f); bool loose=e<0; if (loose) e=entry_around(f);
        if (e<0) continue;
        if (!loose && clack_slice==SLICE_PART && !checked[e] && (now.entries.v[e].flags&STORES)) f->stores_texts=true;
        spot_new(&f->texts,e,0,loose); for (int k=0;k<f->param_count;k++) spot_new(&f->params[k].texts,e,1+(uint32_t)k,loose);
    }
    for (int i=0;i<p->struct_count+p->enum_count;i++) {
        Item *it=i<p->struct_count?p->all_structs[i]:p->all_enums[i-p->struct_count]; int e=entry_of(it); bool loose=e<0; uint32_t n=0; if (loose) e=entry_around(it);
        if (e<0) continue;
        for (int k=0;k<it->field_count;k++) spot_type(it->fields[k].type,e,&n,loose,0);
        for (int k=0;k<it->variant_count;k++) {
            for (int q=0;q<it->variants[k].tuple_count;q++) spot_type(it->variants[k].tuple_types[q],e,&n,loose,0);
            for (int q=0;q<it->variants[k].struct_field_count;q++) spot_type(it->variants[k].struct_fields[q].type,e,&n,loose,0);
        }
    }
    free(spot_slots); spot_cap=1024; while (spot_cap<(uint32_t)spots.n*2+2) spot_cap*=2;
    spot_slots=zeroed(sizeof(uint32_t)*spot_cap); for (int i=0;i<spots.n;i++) { uint32_t *at=spot(spots.v[i].at); if (!*at) *at=(uint32_t)i+1; }
}
typedef struct { uint32_t from; Mark m; } Given;
static LIST(Given) given_marks;
void clack_slice_comes(const Item *fn,const unsigned char *texts,int what) {
    if (clack_slice==SLICE_OFF || broken || !spot_cap) return;
    uint32_t s=*spot(texts); if (!s) return;
    int e=entry_around(fn); if (e<0 || (clack_slice==SLICE_PART && !checked[e])) return;
    const Place *p=&spots.v[s-1]; Given g={(uint32_t)e,{p->entry,p->place,(uint32_t)what}};
    for (int i=given_marks.n-1;i>=0 && i>=given_marks.n-16;i--) { Given *o=&given_marks.v[i]; if (o->from==g.from && o->m.entry==g.m.entry && o->m.place==g.m.place) { o->m.bits|=g.m.bits; return; } }
    PUSH(given_marks,g);
}
static int by_giver(const void *a,const void *b) {
    const Given *x=a,*y=b; if (x->from!=y->from) return x->from<y->from?-1:1;
    if (x->m.entry!=y->m.entry) return x->m.entry<y->m.entry?-1:1;
    return x->m.place<y->m.place?-1:x->m.place>y->m.place;
}

static LIST(Mark) lost;  /* what an edit took away: texts that came to a place, and may come there no longer */
static int by_entry(const void *a,const void *b) { const Place *x=a,*y=b; return x->entry!=y->entry?x->entry<y->entry?-1:1:x->place<y->place?-1:x->place>y->place; }
/* A place that only views come to holds views. So it matters to all who use it when the first other text comes there, and when the last one goes. */
void clack_slice_viewed(const SemaProgram *p) {
    if (clack_slice==SLICE_OFF || broken) return;
    (void)p; bool part=clack_slice==SLICE_PART;
    for (int i=0;i<spots.n && part;i++) {
        const Place *s=&spots.v[i]; if ((s->place&LOOSE) || before[s->entry]<0) continue;
        if (*s->at!=s->had) { broken_at(); broken=true; return; }
    }
    if (given_marks.n) qsort(given_marks.v,(size_t)given_marks.n,sizeof(Given),by_giver);
    for (int i=0;part && i<now.entries.n;i++) if (checked[i]) { const Entry *e=&now.entries.v[i]; for (uint32_t k=e->gives_to;k<e->gives_to+e->gives_count;k++) PUSH(lost,now.marks.v[k]); }
    for (int i=0;i<given_marks.n;) {
        uint32_t from=given_marks.v[i].from; Entry *e=&now.entries.v[from]; uint32_t at=(uint32_t)now.marks.n;
        for (;i<given_marks.n && given_marks.v[i].from==from;i++) {
            const Mark *m=&given_marks.v[i].m; Mark *last=now.marks.n>(int)at?&now.marks.v[now.marks.n-1]:NULL;
            if (last && last->entry==m->entry && last->place==m->place) last->bits|=m->bits; else PUSH(now.marks,*m);
        }
        for (uint32_t k=at;part && k<(uint32_t)now.marks.n;k++) {  /* the copies of a type are not told apart: something new for one of them may be new for all */
            Mark m=now.marks.v[k]; if (!(m.place&LOOSE) || before[m.entry]<0) continue;
            for (uint32_t q=0;q<at && m.bits;q++) if (now.marks.v[q].entry==m.entry && now.marks.v[q].place==m.place) m.bits&=~now.marks.v[q].bits;
            if (m.bits) { broken_at(); broken=true; return; }
        }
        e->gives_to=at; e->gives_count=(uint32_t)now.marks.n-at;
    }
    for (int i=0;part && i<now.entries.n;i++) if (checked[i] && now.entries.v[i].gives_count && (given_marks.n==0 || !bsearch(&(Given){.from=(uint32_t)i,.m=now.marks.v[now.entries.v[i].gives_to]},given_marks.v,(size_t)given_marks.n,sizeof(Given),by_giver))) now.entries.v[i].gives_count=0;
    if (lost.n) for (int i=0;i<now.entries.n;i++) {
        const Entry *e=&now.entries.v[i];
        for (uint32_t k=e->gives_to;k<e->gives_to+e->gives_count;k++) for (int q=0;q<lost.n;q++) if (lost.v[q].entry==now.marks.v[k].entry && lost.v[q].place==now.marks.v[k].place) lost.v[q].bits&=~now.marks.v[k].bits;
    }
    for (int q=0;q<lost.n;q++) if (lost.v[q].bits) { broken_at(); broken=true; return; }
    if (spots.n) qsort(spots.v,(size_t)spots.n,sizeof(Place),by_entry);
    for (int i=0;i<spots.n;i++) { const Place *s=&spots.v[i]; if (*s->at && !(s->place&LOOSE) && (!part || before[s->entry]<0)) PUSH(now.places,((PlaceBits){s->entry,s->place,*s->at})); }
    for (int i=0;i<(p?p->fn_count:0);i++) {
        const Item *f=p->all_fns[i]; int e=entry_of(f); if (e<0 || !f->stores_texts || (part && !checked[e])) continue;
        if (part && before[e]>=0 && !(now.entries.v[e].flags&STORES)) broken_at(),broken=true;
        now.entries.v[e].flags|=STORES;
    }
}

/* ---- the check ---- */
/* The index of the program as it is now: the files that are as they were are taken over, the others are read. */
static bool renewed(const bool *other,Arena *a) {
    DiagList d; diag_init(&d); bool ok=true;
    now.h=was.h; now.names=was.names; now.slot_cap=was.slot_cap;
#define COPY(l,T) do { now.l.n=now.l.cap=was.l.n; now.l.v=malloc(sizeof(T)*(size_t)was.l.n+1); if (!now.l.v) exit(1); if (was.l.n) memcpy(now.l.v,was.l.v,sizeof(T)*(size_t)was.l.n); } while (0)
    COPY(text,char); COPY(facts,unsigned char); COPY(outside,Outside);
    now.slots=malloc(sizeof(uint32_t)*(size_t)was.slot_cap+1); if (!now.slots) exit(1); memcpy(now.slots,was.slots,sizeof(uint32_t)*(size_t)was.slot_cap);
    int32_t *after=malloc(sizeof(int32_t)*(size_t)(was.entries.n+1)); if (!after) exit(1);
    for (int i=0;i<was.entries.n;i++) after[i]=NONE;
    for (int f=0;f<was.files.n && ok;f++) {
        const Filed *o=&was.files.v[f];
        if (!other[f]) {
            Filed n=*o; n.first=(uint32_t)now.entries.n; int32_t by=(int32_t)n.first-(int32_t)o->first; PUSH(now.files,n);
            for (uint32_t i=o->first;i<o->first+o->count;i++) {
                Entry e=was.entries.v[i]; uint32_t *lists_[]={&e.defines,&e.says,&e.does}; uint32_t counts[]={e.define_count,e.say_count,e.do_count};
                if (e.parent>=0) e.parent+=by;
                for (int k=0;k<3;k++) {
                    uint32_t at=(uint32_t)now.refs.n; while (now.refs.n+(int)counts[k]>now.refs.cap) { now.refs.cap=now.refs.cap?now.refs.cap*2:was.refs.n+4096; now.refs.v=realloc(now.refs.v,sizeof(uint32_t)*(size_t)now.refs.cap); if (!now.refs.v) exit(1); }
                    if (counts[k]) memcpy(now.refs.v+at,was.refs.v+*lists_[k],sizeof(uint32_t)*counts[k]);
                    now.refs.n+=(int)counts[k]; *lists_[k]=at;
                }
                after[i]=now.entries.n; PUSH(now.entries,e);
            }
            continue;
        }
        const char *path=str(&was,o->path); SourceFile sf={.path=(char *)path}; TokenList tokens={0};
        sf.data=clack_read_file_all(path,&sf.len); if (!sf.data) { ok=false; break; }
        size_t dot=strlen(path); sf.is_rust_dialect=dot>3 && eq(path+dot-3,".rs");
        ok=clack_lex(a,&sf,sf.is_rust_dialect,&tokens,&d); int id=ok?split(&now,&sf,&tokens):NONE; ok=ok && !broken;
        if (!ok) { clack_token_list_free(&tokens); free(sf.data); break; }
        now.files.v[id].mod=o->mod;
        int cap=64; while (cap<(int)o->count*2) cap*=2; int32_t *by_key=malloc(sizeof(int32_t)*(size_t)cap); if (!by_key) exit(1); for (int i=0;i<cap;i++) by_key[i]=NONE;
        for (uint32_t i=o->first;i<o->first+o->count;i++) { int at=(int)(was.entries.v[i].key&(uint64_t)(cap-1)); while (by_key[at]>=0) at=(at+1)&(cap-1); by_key[at]=(int32_t)i; }
        const Filed *n=&now.files.v[id]; bool unseen=false;  /* an edit in what is not built: only the parser looks at it */
        for (uint32_t i=n->first;i<n->first+n->count;i++) {
            Entry *e=&now.entries.v[i]; int at=(int)(e->key&(uint64_t)(cap-1)); while (by_key[at]>=0 && was.entries.v[by_key[at]].key!=e->key) at=(at+1)&(cap-1);
            if (by_key[at]<0) { unseen|=!built(&now,(int)i); continue; }
            const Entry *old=&was.entries.v[by_key[at]]; after[by_key[at]]=(int32_t)i;
            unseen|=(old->head!=e->head || old->body!=e->body) && !built(&now,(int)i);
            e->facts=old->facts; e->params=old->params; e->effects=old->effects; e->flags|=old->flags&(FACTS|STORES|STOPS); e->gives_to=old->gives_to; e->gives_count=old->gives_count; e->stays=old->stays;
        }
        free(by_key);
        if (unseen) { DiagList says; diag_init(&says); clack_parse(a,&tokens,0,"part",&says); if (says.count) { broken_at(); ok=false; } diag_free(&says); }
        clack_token_list_free(&tokens); free(sf.data);
    }
    diag_free(&d);
    if (ok) {
        before=malloc(sizeof(int32_t)*(size_t)(now.entries.n+1)); if (!before) exit(1);
        for (int i=0;i<now.entries.n;i++) before[i]=NONE;
        for (int i=0;i<was.entries.n;i++) if (after[i]>=0) before[after[i]]=i;
        for (int f=0;f<now.files.n;f++) if (now.files.v[f].mod>=0) now.files.v[f].mod=after[now.files.v[f].mod];
        for (int i=0;i<was.places.n;i++) { PlaceBits b=was.places.v[i]; int32_t to=after[b.entry]; if (to>=0) { b.entry=(uint32_t)to; PUSH(now.places,b); } }
        for (int i=0;i<was.entries.n;i++) {
            const Entry *o=&was.entries.v[i]; uint32_t at=(uint32_t)now.marks.n;
            for (uint32_t k=o->gives_to;k<o->gives_to+o->gives_count;k++) { Mark m=was.marks.v[k]; int32_t to=after[m.entry]; if (to<0) continue; m.entry=(uint32_t)to; if (after[i]>=0) PUSH(now.marks,m); else PUSH(lost,m); }
            if (after[i]>=0) { now.entries.v[after[i]].gives_to=at; now.entries.v[after[i]].gives_count=(uint32_t)now.marks.n-at; }
        }
    }
    free(after); return ok;
}
static uint32_t of_env(const char *name) { const char *v=getenv(name); return v?(uint32_t)mix(9,v,strlen(v))|1:0; }
void clack_slice_learn(const char *index_path,const char *question) {
    clack_slice_stop(); clack_slice=SLICE_LEARN; begun=clack_now_ns();
    snprintf(index_file,sizeof(index_file),"%s",index_path); snprintf(now.h.question,sizeof(now.h.question),"%s",question); PUSH(now.text,0);
}
SliceAnswer clack_slice_begin(const char *index_path,const char *question) {
    clack_slice_stop(); snprintf(index_file,sizeof(index_file),"%s",index_path); begun=clack_now_ns();
    Arena a; arena_init(&a); SliceAnswer answer=SLICE_ALL; bool *other=NULL; int others=0;
    if (!index_read(&was,index_path) || strcmp(was.h.question,question)) goto done;
    for (int i=0;i<was.outside.n;i++) {
        const Outside *o=&was.outside.v[i]; const char *n=str(&was,o->name);
        if (eq(str(&was,o->kind),"env")?of_env(n)!=o->there:clack_file_exists(n)!=(o->there!=0)) goto done;
    }
    other=zeroed((size_t)was.files.n);
    for (int i=0;i<was.files.n;i++) {
        Filed f=was.files.v[i]; if (f.memory) continue;  /* in the question */
        if (!look_at(str(&was,f.path),&f)) goto done;
        const Filed *o=&was.files.v[i]; bool same=f.size==o->size && f.mtime==o->mtime && f.inode==o->inode && (f.inode==NONE || f.mtime<was.h.written-20000000);
        if (!same) { other[i]=true; others++; }
    }
    if (!others && !clack_wish_count) { answer=SLICE_SAME; goto done; }
    if (!renewed(other,&a)) goto done;
    checked=zeroed(sizeof(bool)*(size_t)now.entries.n); want=zeroed((size_t)now.entries.n);
    defining=lists(&now,false); bool any,some=affected(&any);
    if (!any) { index_write(&now,index_path); answer=SLICE_SAME; goto done; }
    if (!some) goto done;
    naming=lists(&now,true); select_parts(); answer=SLICE_SOME;
done:
    free(other); arena_free(&a);
    if (answer==SLICE_ALL) clack_slice_learn(index_path,question);
    else if (answer==SLICE_SOME) clack_slice=SLICE_PART;
    else { uint32_t n=was.h.functions; clack_slice_stop(); was.h.functions=n; clack_cas_used(index_path); }
    return answer;
}
static bool in_checked(int file_id,uint32_t at) {
    Item it={.span={.file_id=file_id,.start=at}}; int e=entry_around(&it);
    for (;e>=0;e=now.entries.v[e].parent) if (checked[e]) return true;
    return false;
}
static bool in_edited(int file_id,uint32_t at) {
    Item it={.span={.file_id=file_id,.start=at}}; int e=entry_around(&it);
    for (;e>=0;e=now.entries.v[e].parent) { const Entry *x=&now.entries.v[e],*o=before[e]>=0?&was.entries.v[before[e]]:NULL; if (!o || o->head!=x->head || o->body!=x->body) return true; }
    return false;
}
/* A fault that is about a name the program has somewhere, but which was left out: true if it is to be looked at once more, with those. One
 * about types is said only after the whole program was in view. */
bool clack_slice_more(const DiagList *d) {
    if (clack_slice!=SLICE_PART || broken) return false;
    bool more=false;
    for (int i=0;i<d->count;i++) for (int k=0;k<2;k++) {
        const char *w=k?d->items[i].message:d->items[i].note; if (!w || (!k && strchr(w,' ')) || (k && !(w=strchr(w,'\'')))) continue;
        size_t len=strlen(w); if (k) { const char *e=strchr(++w,'\''); if (!e) continue; len=(size_t)(e-w); }
        for (size_t e;len;len=len>e?len-e:0,w+=e) {
            for (e=0;e<len && (start_of_name((unsigned char)w[e]) || (e && w[e]>='0' && w[e]<='9'));) e++;
            if (!e) { e=1; continue; }
            uint32_t n=name_find(&now,w,e); bool out=false; if (!n || usual(n)) continue;
            EACH(defining,n,c) if (!want[c]) out=true;
            for (int j=0;j<asked_for.n && out;j++) out=strlen(asked_for.v[j])!=e || memcmp(asked_for.v[j],w,e);
            if (out) { char *own=zeroed(e); memcpy(own,w,e); PUSH(asked_for,own); more=true; }
        }
    }
    for (int i=0;i<d->count && !more && !all_asked;i++) if (d->items[i].level==DIAG_ERROR && clack_about_types(d->items[i].code)) { all_asked=true; return true; }
    return more;
}
bool clack_slice_vouches(const DiagList *d,const SourceSet *ss) {
    (void)ss; if (clack_slice!=SLICE_PART || broken || !d->count) return false;
    for (int i=0;i<d->count;i++) {
        const Diag *one=&d->items[i];
        if (all_asked && was.h.functions<1000) return false;  /* to check everything takes a moment: then nothing is in doubt */
        if ((was.h.whole!=1 || !was.h.methods) && clack_about_types(one->code)) return false;  /* the program is checked in two ways, and passes if one finds no fault */
        if (one->span.file_id<0 || !one->span.line || !in_checked(one->span.file_id,one->span.start)) return false;
        /* In what was not edited itself, only a fault that follows from a head is sure: it may be about what was left out. */
        static const char *const sure[]={"wrong number of arguments","undefined ","type mismatch: expected ","unknown field","unknown method"};
        bool is=in_edited(one->span.file_id,one->span.start); for (size_t k=0;k<sizeof(sure)/sizeof(*sure) && !is;k++) is=!strncmp(one->message,sure[k],strlen(sure[k]));
        if (!is) { if (getenv("CLACK_SLICE_SHOW")) fprintf(stderr,"  not sure: %s\n",one->message); return false; }
    }
    return true;
}
bool clack_slice_end(const DiagList *d,const SourceSet *ss) {
    bool learn=clack_slice==SLICE_LEARN; if (clack_slice==SLICE_OFF) return true;
    if (d->count || !ss->count) return false;  /* nothing was read: there is nothing to remember */
    for (int i=0;i<ss->missing_count && learn;i++) clack_slice_outside("file",ss->missing[i],false);
    if (learn) for (int i=0;i<now.entries.n;i++) { now.h.functions+=now.entries.v[i].kind==E_FN && built(&now,i); if (now.entries.v[i].flags&PROMISES) now.h.aborts|=2; }
    if (!broken) index_write(&now,index_file); else remove(index_file);
    return !broken;
}
int clack_slice_checked(int *all) {
    int n=0; for (int i=0;checked && i<now.entries.n;i++) n+=checked[i] && now.entries.v[i].kind==E_FN;
    *all=(int)(checked?now.h.functions:was.h.functions?was.h.functions:now.h.functions); return n;
}
void clack_slice_stop(void) {
    index_free(&was); index_free(&now); clack_slice=SLICE_OFF; broken=false;
    if (!clack_slice_again) { for (int i=0;i<asked_for.n;i++) free(asked_for.v[i]); asked_for.n=0; all_asked=false; }
    free(want); free(checked); free(before); free(first_place); free(spot_slots); free(filed); free(defining.from); free(defining.to); free(naming.from); free(naming.to);
    want=NULL; checked=NULL; before=NULL; first_place=NULL; spot_slots=NULL; filed=NULL; filed_cap=0; spot_cap=0; defining=naming=(Lists){0};
    lost.n=given_marks.n=spots.n=mentioned.n=taken.n=0;
}
