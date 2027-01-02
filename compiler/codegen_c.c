/* Clack stage 0: portable C11 backend. Apache-2.0 */
#include "clack.h"
#include "slice.h"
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
/* `fixed` is text of the program itself: nobody has to own it. `seen` is a value that belongs to something else, which stays as it is
 * for as long as this name is known: it is read in place, and copied only for a new owner. */
/* `seen`: it belongs to somebody else and is looked at where it is. 2: a name that points into what is behind a `&`; what is made
 * of it is a copy, never another name for the same. */
typedef struct OwnName { Text name; bool changes; } OwnName;
typedef struct { Text type, code; bool movable, given, fixed; unsigned char seen; bool param, views, passing, looked, boxed, shifted; unsigned char one; } Value;  /* `looked`: a `&`, never a `&mut`; `views`: every text in it is a part of another (views.h); `passing`: the address of a list made for one call, which nothing may keep; `boxed`: a part of what is in a Box that is held here; `one`: the list of one of a Box or an Arc, 2 where it is a `dyn` in there (shared.h); `shifted`: a number that was moved down by many bits */
typedef struct Drop {
    Value value;
    struct Drop *next;
    Text label;  /* where a `return` goes on that has everything from here on to release */
    int depth;   /* the C block it is declared in */
    bool tmp;
    bool over;  /* a variable of a chain of closures that was written out: nobody can name it after its statement */
    Text kept;   /* its ClackKept, where a task that panics has to release it */
    StrBuf *in; size_t from, to;  /* and where that is made */
} Drop;
struct Jump { bool left; /* some `break` leaves it */ Expr *of, *bare; struct Jump *up; Drop *mark; Text out, on, want; Value result; struct Binding *vars; int born; };
#include "seen_names.h"
typedef struct Glue {
    Text type, name;
    int does;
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
    bool asked;  /* it was open when the body of a task was looked at for what it returns */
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
    Glue *glue, *ops;
    Drop *drops, *loop_mark, *return_mark;
    Drop *stop_mark; Text stop_label;  /* the operation of task::timeout around this, if any */
    struct Queued *queued;             /* task bodies to be written */
    struct Kept { const Item *of; Text type,name,make; struct Kept *next; } *all_kept; int kept; bool constant;  /* lasting.h; `constant`: the value of a constant is at hand */
    bool in_static;     /* the first value of a `static` is at hand */
    bool probing; Text probed;         /* only finding out what a task body returns */
    StrBuf *out;
    Def *defs;
    Binding *vars, *params, *old;
    Item *fn;
    const MirFunc *cur_mir;
    /* O(1) per-function proof index keyed by AST Expr* */
    struct ProofEntry { const Expr *expr; MirOp op; TokenKind bin; Text type; bool ok, u32_div; } *proof_tab, *proof_all;
    size_t proof_cap,proof_room;  /* what is used, and what there is */
    Text owner, ret;
    Text lasting;  /* the `static` made last */
    Text result_name, out_label, leaving;  /* where a `return` puts its value and goes: those of the function, or of a closure written out in it */
    struct Binding *return_vars; int return_born; bool in_here;  /* what there was before the closure or block that `return` leaves */
    int indent, serial, eq_depth, loops;
    bool header, needs_rt, failed, has_return;
    Open *open;
    bool learnt;
    Expr *expects;  /* the message of the `expect` at hand */
    struct Sides { Value l,r; } *sides;  /* what the two sides of the `assert_eq!` at hand were found to be, where an `==` of the program compares them */
    bool cast;  /* `as` cuts off, everything else keeps a number whole */
    struct Jump *jumps;  /* the loops around, the innermost first */
    int zeroed;     /* how often something was moved out of its place */
    bool twice;     /* what is dropped here is written a second time, for another way out */
    bool inside;     /* reform: what is made goes out of the C block at hand, so it cannot point to anything in there */
    bool form_lent;  /* reform: only lent, so the elements stay with whoever has them */
    Text made_ref; /* the last reference to a value without a name that was made because a reference was wanted */
    bool window; /* the pattern at hand is matched against what is behind a `&` */
    bool copies; /* its names are copies, also of what is behind a reference in there */
    bool lent;  /* the pattern at hand is matched against something lent with `&mut`: its names are references into that */
    bool whole; /* the postconditions still read the parameters: nothing is moved out of a variable */
    bool dead;  /* after a `return` or `break`: nothing from here to the end of this C block is reached */
    struct OwnName *owned; size_t owned_cap;  /* the names of all methods of the program's types */
    bool sim;       /* a test program with simulated tests: sim_glue.h */
    bool tries;     /* .. that calls try_lock or the like */
    bool own_glue;  /* some type has a `drop` or a `clone` of its own */
    bool tasks;     /* a panic may end a task and not the program */
    int keeps;      /* how many ClackKept this function has */
    bool parts;     /* what is made right now holds nothing but parts of other texts (views.h): a copy of one is that part again */
    bool lent_tmp;  /* something may point to a temporary of this statement */
    bool unwinds;
    StrBuf tops;    /* variables that last as long as the function: what a `&&` that somebody keeps refers to */
    bool calls;     /* the function calls another one of the program */
    bool ending;    /* `main` is over: nothing is released any more */
    Text cut;       /* set where the parts of a text that a loop goes over come one by one: what gives them */
    struct Slot { const char *of; Text at; struct Slot *up; } *slots;  /* where the key of an `entry` is: see Expr.slot */
    struct Fill { const Expr *push; Text out, at, type; Value to; const Expr *of; bool seen; struct Fill *next; } *fills;  /* `push` in a loop that knows how many there will be; `seen`: after a panic the list is still looked at, or its elements dropped */
    struct Sure { Text vec, index, data, base_code; Expr *base_expr; int64_t below, above; int counts; struct Sure *next; } *sure;  /* `vec[index]` or `vec[base + index]` was found to be inside before the loop; `data`: where the elements are; `counts`: 1 goes up by one, -1 goes down by one safely */
    struct Stay { Text vec, data, len; struct Stay *next; } *stays;  /* lists that a loop only looks into: where their elements are and how many, read once before it */
    Expr *stay_in;  /* the loop at hand, whose lists are looked up when what it goes over has been worked out */
    bool aliased;   /* the loop at hand may change a list by another name than its own */
    bool verify_opts; /* a rejected loop rewrite must leave the output alone */
    bool fn_unsafe; /* the function at hand has an unsafe block: skip restrict on hoisted pointers */
    Item *fast_self; Text fast_self_name; uint32_t fast_mask; /* hoisted immutable &Vec<T> recursive helper */
    Text zero_vec, zero_end, zero_slot, hist_vec; /* a Vec<usize/u64> just zeroed over 0..zero_end; zero_slot: pre-declared outside loop_of scope; hist_vec: safe `v[k] += 1` inside fast loop */
    struct Read { Text vec, index, value, idx; int64_t plus; bool bounded; struct Read *next; } *reads;  /* `vec[index + plus]` was read into `value` at checked `idx`, and nothing has written to either since; `bounded`: value was proved < Vec.len */
    bool simple;    /* the statement at hand does nothing but count, read and write elements: what `reads` says can be followed through it */
    struct Tally { const Expr *add; Text to, count, all; Value of; struct Tally *next; } *tallies;  /* `n += 1` in a loop that does nothing else with n */
    Expr *arm, *guard, *from;  /* what the names of the pattern at hand are for */
    const Expr *text_expr; int text_as;  /* e->text while expr_as clears it for as_part() */
    Text put_back;  /* what a list has to get back when the guard says no */
    Text at_file;
    struct MirOf { const Item *item; const MirFunc *f; uint32_t asked, reads; /* per parameter; see only_reads() */ } *mir_of; size_t mir_cap;
    Glue *shows, *writers, *readers;
    int json_fns;       /* how many there are so far; `serial` starts again with each function */
    Span serde_at;      /* the call that needs the reader or writer at hand */
    bool sized;         /* the length of an array is part of its type: see `sized` */
    bool minus;         /* the number at hand has a minus before it */
    Value *shown;       /* what the text being formatted shows, for a width that is one of them */
    int shown_count;
    Span shown_at;
    /* `root`, a variable that holds a copy where the checks before saw a reference, was lent without a word to `holder`; to the value at hand if that is NULL. */
    struct Lend { Text holder, root; int born; /* for a temporary */ struct Lend *next; } *lends, *lends_from;  /* the value at hand starts at the second one */
    int births;  /* how many temporaries so far */
    bool json_aside;  /* a `Json` shares what it holds, but never points to a variable */
    bool written;  /* .. with a `&` in the program */
    SeenNames def_of,glue_of;  /* where they are in the lists */
    SeenNames arg_of;  /* the parts of a type's name, which are asked for millions of times */
} CG;

static bool eq(Text a, Text b) { return a && b && !strcmp(a,b); }
static bool starts(Text a, Text b) { return a && !strncmp(a,b,strlen(b)); }
static Text last(Text name) {
    Text s = name ? strrchr(name, ':') : NULL;
    return s ? s+1 : (name ? name : "");
}
static Value val(Text t, Text x) { return (Value){.type=t,.code=x}; }
static Value unit(void) { return val("()", "0"); }
static bool empty(Text t) { return eq(t,"()") || eq(t,"void"); }
static bool floating(Text t) { return eq(t,"f32") || eq(t,"f64"); }
static bool string(Text t) { return eq(t,"String") || eq(t,"str") || eq(t,"&str"); }
static bool uns(Text t) { return t && (t[0]=='u' || eq(t,"char")); }
static bool integer(Text t) {
    return t && (((*t=='u' || *t=='i') && (isdigit((unsigned char)t[1]) || eq(t+1,"size"))) || eq(t,"char"));
}
static bool wide(Text t) { return eq(t,"i128") || eq(t,"u128"); }
static bool generic(Text t, Text base) { return starts(t,base) && t[strlen(base)]=='<'; }
static bool option(Text t) { return generic(t,"Option"); }
static bool result(Text t) { return generic(t,"Result"); }
static bool known(Text t) {
    return t && *t && !eq(t,"_") && !eq(t,"unknown") && !eq(t,"?") && !eq(t,"<unknown>") && !eq(t,"!");
}
/* The type of what could not be made sense of. Its error has been said: nothing that only follows from it is. */
static bool is_err_type(Text t) { return t && strstr(t,"<err>"); }
static Value err_val(void) { return val("<err>","0"); }
const char *clack_std_dir_hint(Text t) {
    if (!t || (!strstr(t,"ReadDir__std") && !strstr(t,"DirEntry__std"))) return NULL;
    return "Rust std mode is active in this file (e.g. importing std::path::Path or adding #![rust_std]). "
           "This switches std::fs::read_dir to Result<ReadDir, Error> yielding Result<DirEntry, Error>. "
           "Use std::fs::read_dir_names(...) for filenames or entry?.file_name().to_string_lossy() for each entry.";
}
static void error(CG *g, Span sp, Text msg) {
    g->failed = true;
    if (g->diags && !is_err_type(msg)) diag_add(g->diags,DIAG_ERROR,"CL6001",sp,msg,clack_std_dir_hint(msg));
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
    if (g->ss && s.file_id>=0 && s.file_id<g->ss->count && g->ss->files[s.file_id].shown) return g->ss->files[s.file_id].shown;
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
    if (!g->opt->emit_line_directives || !s.line) return;
    Text name=file(g,s);
    if (eq(name,g->at_file)) { sb_printf(g->out,"#line %u\n",(unsigned)s.line); return; }
    sb_printf(g->out,"#line %u %s\n",(unsigned)s.line,quote(g,name)); g->at_file=name;
}
static size_t proof_hash(const Expr *e, MirOp op) {
    uintptr_t h = (uintptr_t)e ^ ((uintptr_t)op * 2654435761u);
    h ^= h >> 16; h *= 0x45d9f3bu; h ^= h >> 16;
    return (size_t)h;
}
static struct MirOf *mir_entry(CG *g, const Item *fn) {
    if (!g->mir_of) {
        g->mir_cap = 16;
        while (g->mir_cap < (size_t)g->mir->func_count * 2) g->mir_cap *= 2;
        g->mir_of = arena_alloc(&g->mem, g->mir_cap * sizeof(*g->mir_of));
        memset(g->mir_of, 0, g->mir_cap * sizeof(*g->mir_of));
        for (int i = 0; i < g->mir->func_count; i++) {
            const Item *it = g->mir->funcs[i].ast_item;
            size_t at = proof_hash((const Expr *)it, 0) & (g->mir_cap - 1);
            while (g->mir_of[at].item && g->mir_of[at].item != it) at = (at + 1) & (g->mir_cap - 1);
            if (!g->mir_of[at].item) g->mir_of[at] = (struct MirOf){.item = it, .f = &g->mir->funcs[i]};
        }
    }
    size_t at = proof_hash((const Expr *)fn, 0) & (g->mir_cap - 1);
    while (g->mir_of[at].item && g->mir_of[at].item != fn) at = (at + 1) & (g->mir_cap - 1);
    return &g->mir_of[at];
}
static const MirFunc *mir_of(CG *g, const Item *fn) { return g->mir && fn ? mir_entry(g, fn)->f : NULL; }
static void index_proofs(CG *g, Item *fn) {
    g->cur_mir = NULL;
    struct ProofEntry *had = g->proof_all;
    g->proof_tab = NULL;
    g->proof_cap = 0;
    if (!g->mir || !fn) return;
    const MirFunc *mf = mir_of(g, fn);
    if (!mf) return;
    g->cur_mir = mf;
    size_t total = 0;
    for (int b = 0; b < mf->block_count; b++) total += (size_t)mf->blocks[b].inst_count;
    size_t cap = 32;
    while (cap < total * 2 + 16) cap <<= 1;
    struct ProofEntry *tab = cap <= g->proof_room ? had : arena_alloc(&g->mem, cap * sizeof(*tab));
    if (tab != had) { g->proof_all = tab; g->proof_room = cap; }
    memset(tab, 0, cap * sizeof(*tab));
    size_t mask = cap - 1;
    for (int b = 0; b < mf->block_count; b++) {
        MirBlock *block = &mf->blocks[b];
        for (int j = 0; j < block->inst_count; j++) {
            MirInst *mi = &block->insts[j];
            if (!mi->expr_ref) continue;
            /* Of the moves, those that take all of a variable where it is named: nobody reads it again before it gets a new value. */
            bool move = mi->op == MIR_MOVE;
            if (move && (mi->src1 < 0 || mi->expr_ref->kind != EXPR_IDENT || !mf->locals[mi->src1].name ||
                         strcmp(mf->locals[mi->src1].name, last(mi->expr_ref->path_len ? mi->expr_ref->path_segs[mi->expr_ref->path_len - 1] : mi->expr_ref->str_val)))) continue;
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
                    move || (valid_bin && mi->proved_safe), mi->proved_u32_div
                };
            } else {
                Text tname = mi->dst >= 0 ? mf->locals[mi->dst].type_name : NULL;
                if (mi->op == MIR_BINOP && (tab[pos].bin != mi->bin_op || !eq(tab[pos].type, tname)))
                    tab[pos].ok = false;
                tab[pos].ok &= move || mi->proved_safe;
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
static bool opt_on(CG *g) { return g->opt->release_mode && !g->opt->disable_opts; }
static bool speed_opt(CG *g) { return g->opt->release_mode && !g->opt->disable_opts && !g->opt->opt_size; }
static bool safe(CG *g, Expr *e, MirOp op) {
    bool ok = proved(g,e,op,TOK_EOF,NULL,NULL);
    if (g->opt && g->opt->facts && !g->header) clack_facts_add_check(g->opt->facts, ok);
    return ok;
}
static bool moved(CG *g, Expr *e) { return !g->whole && e->kind==EXPR_IDENT && proved(g,e,MIR_MOVE,TOK_EOF,NULL,NULL); }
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
    int i=clack_named(&g->p->types,t);
    return i<0?NULL:i<g->p->struct_count?g->p->all_structs[i]:g->p->all_enums[i-g->p->struct_count];
}
static Item *extern_fn(CG *g,Text n) { int i=clack_named(&g->p->externs,n); return i<0?NULL:g->p->all_extern_fns[i]; }
static EnumVariant *variant(Item *it,Text n,int *tag) {
    if (it) for (int i=0;i<it->variant_count;i++) if (eq(it->variants[i].name,n)) {
        if (tag) *tag=i;
        return &it->variants[i];
    }
    return NULL;
}
/* What `x as i64` is of an enum: its number, or its place where none is said. */
static Text number_of(CG *g,Item *it,Text code) {
    if (!it->numbered) return fmt(g,"((int64_t)%s.tag)",code);
    Text all=""; for (int i=0;i<it->variant_count;i++) all=fmt(g,"%s%s(int64_t)%lluull",all,i?", ":"",(unsigned long long)it->variants[i].number);
    return fmt(g,"((const int64_t[]){%s}[%s.tag])",all,code);
}
static StructField *field(StructField *fields,int n,Text s) {
    for (int i=0;i<n;i++) if (eq(fields[i].name,s)) return &fields[i];
    return NULL;
}
/* `&[T]` where it is written so is a part of a list: where that starts and how long it is, by value. So it can be returned, kept and set
 * again, wherever it was cut. `&Vec<T>` is a pointer to a list, and a parameter of either type takes one: a header of its own is made for it. */
static bool a_slice(Text t) { return t && t[0]=='&' && t[1]=='['; }
static Text all_behind(CG *g,Text t);
static Text list_name(CG *g,Text t) {  /* `[T]` or `[T; n]` */
    size_t n=strlen(t); int deep=0; if (*t!='[' || !n) return t;
    for (size_t i=1;i+1<n;i++) { deep+=(t[i]=='[' || t[i]=='<')-(t[i]==']' || t[i]=='>'); if (!deep && t[i]==';') { n=i+1; break; } }
    return fmt(g,"Vec<%.*s>",(int)n-2,t+1);
}
static Text behind_type(CG *g,Text t) { return a_slice(t)?list_name(g,t+1):t+1; }
static Text all_behind(CG *g,Text t) { while (t && *t=='&') t=behind_type(g,t); return t; }
static Text slice_of(CG *g,Text t) { return fmt(g,"&[%.*s]",(int)strlen(t)-6,t+5); }  /* of `&Vec<T>` */
static bool list_pointer(Text t) { return t && starts(t,"&Vec<"); }
static bool is_arr(Text t) { return t && generic(t,"Arr"); }
static Text arg(CG *g,Text t,int i);
static int64_t arr_len(CG *g,Text t) { Text n=arg(g,t,1); return n?strtoll(n,NULL,10):0; }
static size_t arr_elem_bytes(CG *g,Text t) {
    if (!t) return 0;
    if (eq(t,"i8") || eq(t,"u8") || eq(t,"bool")) return 1;
    if (eq(t,"i16") || eq(t,"u16")) return 2;
    if (eq(t,"i32") || eq(t,"u32") || eq(t,"f32") || eq(t,"char")) return 4;
    if (eq(t,"i64") || eq(t,"u64") || eq(t,"isize") || eq(t,"usize") || eq(t,"f64")) return 8;
    if (is_arr(t)) {
        int64_t n=arr_len(g,t); size_t one=arr_elem_bytes(g,arg(g,t,0));
        if (n<=0 || !one || (size_t)n>4096/one) return 0;
        return one*(size_t)n;
    }
    return 0;
}
static bool stack_array_ok(CG *g,Text inner,int64_t len) {
    if (len<=0 || len>1024 || !known(inner) || strchr(inner,'_') || strchr(inner,'$')) return false;
    size_t one=arr_elem_bytes(g,inner);
    return one>0 && (size_t)len<=4096/one;
}
static Text canon(CG *g, Text t);
static Text array_spell(CG *g,Text t) {  /* `[T;n]` -> `Arr<T,n>` if stack-eligible, else `Vec<T>` */
    size_t n=strlen(t); int deep=0; size_t semi=0;
    if (*t!='[' || n<4 || t[n-1]!=']') return list_name(g,t);
    for (size_t i=1;i+1<n;i++) { deep+=(t[i]=='[' || t[i]=='<')-(t[i]==']' || t[i]=='>'); if (!deep && t[i]==';') { semi=i; break; } }
    if (!semi) return list_name(g,t);
    Text inner=canon(g,arena_strndup(&g->mem,t+1,semi-1));
    char *endp=NULL; long long len=strtoll(t+semi+1,&endp,10);
    if (endp && *endp==']' && stack_array_ok(g,inner,(int64_t)len)) return fmt(g,"Arr<%s,%lld>",inner,len);
    return fmt(g,"Vec<%s>",inner?inner:"_");
}
static Text canon(CG *g, Text t) {
    if (!t) return NULL;
    if (strchr(t,' ')) {
        char *p=arena_strdup(&g->mem,t), *q=p;
        for (Text s=t;*s;s++) if (*s!=' ') *q++=*s;
        *q=0; t=p;
    }
    if (starts(t,"&mut")) t=fmt(g,"&%s",t+4);
    if (t[0]=='&' && t[1]=='[' && strchr(t,';')) t=fmt(g,"&%s",array_spell(g,t+1));
    if (t[0]=='[' && strchr(t,';')) { Text a=array_spell(g,t); if (is_arr(a)) t=a; }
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
        *o=(Open){at,part,g->open?g->open->id+1:1,NULL,otherwise,false,g->open}; g->open=o;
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
    static const struct { Text bare,full; } of[]={{"Vec","Vec<_>"},{"Map","Map<String,_>"},{"Option","Option<_>"},{"Result","Result<_,_>"},{"JoinHandle","JoinHandle<_>"},
        {"MpscSender","MpscSender<_>"},{"MpscReceiver","MpscReceiver<_>"},{"OneshotSender","OneshotSender<_>"},{"OneshotReceiver","OneshotReceiver<_>"},
        {"BroadcastSender","BroadcastSender<_>"},{"BroadcastReceiver","BroadcastReceiver<_>"},{"WatchSender","WatchSender<_>"},{"WatchReceiver","WatchReceiver<_>"}};
    if (!t || !strpbrk(t,"VMORJBW")) return t;
    StrBuf b={0};
    for (Text c=t;*c;) {
        size_t n=0; while (isalnum((unsigned char)c[n]) || c[n]=='_' || c[n]==':') n++;
        Text as=NULL;
        for (size_t i=0;i<sizeof(of)/sizeof(*of) && c[n]!='<';i++) if (n==strlen(of[i].bare) && !strncmp(c,of[i].bare,n)) as=of[i].full;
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
        if (t->inner && t->inner->kind==TY_SLICE) { Text one=type(g,t->inner->inner); return fmt(g,"&[%s]",one?one:"_"); }
        Text inner=type(g,t->inner);
        return fmt(g,"&%s",inner?inner:"_");
    }
    if (t->kind==TY_ARRAY) {
        Text inner=type(g,t->inner);
        if (stack_array_ok(g,inner,t->array_len)) return fmt(g,"Arr<%s,%lld>",inner,(long long)t->array_len);
        if (g->sized) return fmt(g,"Vec<%s,#%lld>",inner?inner:"_",(long long)t->array_len);
        return fmt(g,"Vec<%s>",inner?inner:"_");
    }
    if (t->kind==TY_SLICE) {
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
/* The type with the length of each array in it, `Vec<f64,#24>`: for what is read from outside, where the length has to be right. */
static Text sized(CG *g,TypeExpr *t) { bool was=g->sized; g->sized=true; Text r=type(g,t); g->sized=was; return r; }
static Text unsized(CG *g,Text t) {
    StrBuf b={0}; if (!strstr(t,",#")) return t;
    for (Text c=t;*c;) if (*c==',' && c[1]=='#') { c+=2; while (isdigit((unsigned char)*c)) c++; } else sb_push_char(&b,*c++);
    return save(g,&b);
}
/* Split nested specializations only at top-level commas. */
static Text arg(CG *g,Text t,int i) {
    if (a_slice(t)) t=behind_type(g,t);
    Text a=t?strchr(t,'<'):NULL;
    if (!a) return NULL;
    int depth=0,which=i; Text known=seen(&g->arg_of,t,which); if (known) return known;
    for (Text p=++a;*p;p++) {
        if (!depth && (*p==',' || *p=='>')) {
            if (!i--) {
                Text part=arena_strndup(&g->mem,a,(size_t)(p-a)); known=canon(g,part);
                if (!eq(part,"Self")) see(&g->mem,&g->arg_of,arena_strdup(&g->mem,t),which,(void *)known);
                return known;
            }
            if (*p=='>') return NULL;
            a=p+1;
        } else if (*p=='<') depth++;
        else if (*p=='>') depth--;
    }
    return NULL;
}
static Text elem(CG *g, Text t) {
    if (is_err_type(t)) return "<err>";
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
/* Preserve nesting in the spelling: Option<Vec<u8>> and Vec<Option<u8>>
 * must never share a typedef, even if their C representations agree. */
static Text mangled(CG *g,Text t) {
    StrBuf b={0};
    for (Text p=t;*p;p++) {
        if (*p=='(' && p[1]==')') { sb_push_str(&b,"unit"); p++; }
        else if (*p=='<') sb_push_char(&b,'_');
        else if (*p=='>') { if (p[1]) sb_push_str(&b,"_end"); }
        else if (*p==',') sb_push_char(&b,'_');
        else if (*p=='&') sb_push_str(&b,"ref_");
        else if (isalnum((unsigned char)*p)) sb_push_char(&b,*p);
        else sb_printf(&b,"_%02x",(unsigned char)*p);
    }
    return save(g,&b);
}
enum { NAMED_SO=64 };  /* in def_of and glue_of: a name that was given, not a type */
static Def *declare(CG *g,Text t) {
    Def *there=seen(&g->def_of,t,0); if (there) return there;
    Text name=ident(g,t);
    if (strchr(t,'<') || !g->header) {  /* the headers of C have types of their own, `struct rlimit` and more: those of a program are never named like them */
        name=fmt(g,"Clack_%s",strchr(t,'<')?mangled(g,t):name);
        while (seen(&g->def_of,name,NAMED_SO)) name=fmt(g,"%s_%d",name,++g->serial);
    }
    Def *d=arena_alloc(&g->mem,sizeof *d);
    *d=(Def){t,name,false,false,0,g->defs}; g->defs=d; see(&g->mem,&g->def_of,t,0,d); see(&g->mem,&g->def_of,name,NAMED_SO,d);
    sb_printf(&g->forwards,"typedef struct %s %s;\n",name,name);
    return d;
}
#include "shared.h"
/* Emit dependencies first. Pointer edges require only the forward declaration. */
static Text aggregate(CG *g,Text t,Item *it) {
    Def *d=declare(g,t);
    if (d->complete) return d->name;
    if (d->busy) { error(g,it?it->span:(Span){0},"recursive by-value C type"); return d->name; }
    d->busy=true;
    StrBuf b={0};
    sb_printf(&b,"struct %s {\n",d->name);
    if (text_option(g,t)) sb_push_str(&b,"    union { ClackString val; size_t is_some; };\n");
    else if (option(t)) sb_printf(&b,"    bool is_some;\n    %s val;\n",storage(g,arg(g,t,0)));
    else if (result(t)) {
        Text ok=storage(g,arg(g,t,0)),err=storage(g,arg(g,t,1));
        sb_printf(&b,"    bool is_ok;\n    %s ok;\n    %s err;\n",ok,err);
    } else if (is_arr(t)) {
        int64_t n=arr_len(g,t);
        sb_printf(&b,"    %s data[%lld];\n",storage(g,arg(g,t,0)),(long long)(n>0?n:1));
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
    } else if (one_kind(g,it)) one_fields(g,&b,it);
    else if (it) fields(g,&b,it->fields,it->field_count,"    ");
    if (it && it->on_drop && !one_kind(g,it)) sb_push_str(&b,"    bool cl_live;\n");  /* it was made, and not moved: `drop` has to run */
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
    t=unsized(g,canon(g,t));
    if (!known(t) || open_itself(t)) return "int64_t";
    if (wide(t)) { g->needs_rt=true; return *t=='u'?"clack_u128":"clack_i128"; }
    for (int i=0;prim[i].t;i++) if (eq(t,prim[i].t)) return prim[i].c;
    if (*t=='&') {
        if (a_slice(t)) { g->needs_rt=true; return "ClackVec"; }
        Text inner=t+1;
        Text base=user_type(g,inner)?declare(g,inner)->name:storage(g,inner);
        return fmt(g,"%s *",base);
    }
    if (generic(t,"JoinHandle") || eq(t,"JoinHandle")) { g->needs_rt=true; return "ClackTask"; }
    if (clack_is_sync_type(t)) { g->needs_rt=true; return "ClackEnd *"; }
    bool vec=eq(t,"Vec") || generic(t,"Vec"),map=eq(t,"Map") || generic(t,"Map");
    if (string(t) || eq(t,"Json") || eq(t,"ClackCmdOutput") || eq(t,"ClackHttpResponse") || vec || map) {
        g->needs_rt=true;
        if (string(t)) return "ClackString";
        if (eq(t,"Json")) return "ClackJson *";
        if (vec) return "ClackVec";
        if (map) return "ClackMap";
        return t;
    }
    if (is_arr(t)) return aggregate(g,t,NULL);
    Item *it=user_type(g,t);
    if (it || result(t) || option(t) || generic(t,"Tuple")) return aggregate(g,t,it);
    return ident(g,last(t));
}

static Item *method(CG *g,Text owner,Text name) {
    for (int i=clack_named(&g->p->impls,owner);i>=0;i=g->p->impls.next[i]) {
        Item *it=g->p->all_impls[i];
        for (int j=0;j<it->method_count;j++) {
            Item *m=it->methods[j];
            if (eq(last(m->name),name) || eq(m->name,fmt(g,"%s__%s",owner?owner:"",name))) return m;
        }
    }
    return NULL;
}
static Text owner_of(CG *g,Item *fn) {
    for (int i=clack_named(&g->p->methods,fn->name);i>=0;i=g->p->methods.next[i]) if (g->p->method[i].fn==fn) return g->p->method[i].impl->target_type;
    return NULL;
}
static Item *function(CG *g,Text n) {
    int at=clack_named(&g->p->fns,n);
    Item *it=at<0?extern_fn(g,n):g->p->all_fns[at];
    if (it && !owner_of(g,it)) return it;
    bool iter=!strncmp(n,"iter::",6) || !strncmp(n,"std::iter::",11);  /* `std::iter::once(x)` is never a function `once` that somebody else has */
    for (int i=clack_named(&g->p->fns,last(n));i>=0;i=g->p->fns.next[i]) if (!owner_of(g,g->p->all_fns[i]) && !(iter && !eq(last(g->p->all_fns[i]->module?g->p->all_fns[i]->module:""),"iter"))) return g->p->all_fns[i];
    return iter?NULL:extern_fn(g,last(n));
}
/* A function as its author would write it, for test and benchmark reports. */
static Text shown_name(CG *g,Item *fn) {
    if (!fn->source_name || eq(fn->name,fn->source_name)) return fn->name;
    return fn->module?fmt(g,"%s::%s",fn->module,fn->source_name):fn->source_name;
}
/* A C function that the program declares with an address, which is a number here: C's own headers say `void *`. It gets a name of its own for
 * the same function. */
static bool of_address(const Item *fn) {
    if (!fn->is_extern_c || fn->body || fn->link_name || fn->is_no_mangle || starts(last(fn->name),"clack_")) return false;
    bool raw=fn->ret_type && fn->ret_type->raw; for (int i=0;i<fn->param_count;i++) raw|=fn->params[i].type && fn->params[i].type->raw;
    return raw;
}
static Text symbol(CG *g,Item *fn,Text owner) {
    Text n=last(fn->name);
    if (fn->is_c_static) return fmt(g,"clack_read_%s",ident(g,n));
    if (of_address(fn)) return fmt(g,"clack_c_%s",ident(g,n));
    if (fn->link_name) return fmt(g,"clack_link_%s",ident(g,fn->name));
    if (fn->is_no_mangle && fn->c_name) return ident(g,fn->c_name);
    if (fn->is_no_mangle || (fn->is_extern_c && !fn->body) || extern_fn(g,fn->name)==fn) return ident(g,n);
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
    return a_slice(t)?fmt(g,"&%s",behind_type(g,t)):t;
}
static Text ret_type(CG *g,Item *fn,Text owner) {
    Text old=g->owner; g->owner=owner;
    Text t=type(g,fn->ret_type); g->owner=old;
    return t?t:"()";
}
static Expr *operand(Expr *e) { return e->lhs?e->lhs:(e->rhs?e->rhs:e->callee); }
static bool own_method(CG *g,Text name,bool changing);
/* `s.find(x)` of a text, which is an Option where it is used as one, and a position or -1 elsewhere. A type of the program may have a find too. */
static bool is_found(CG *g,Expr *e) {
    if (!e || e->kind!=EXPR_METHOD_CALL || e->arg_count!=1 || !(eq(e->method_name,"find") || eq(e->method_name,"rfind"))) return false;
    Text on=operand(e)->resolved_type; while (on && *on=='&') on+=!strncmp(on,"&mut ",5)?5:1;
    if (e->of_lists && (!on || eq(on,"_"))) return true;  /* generic.c knows */
    return on && strcmp(on,"_")?eq(on,"String") || eq(on,"str"):!own_method(g,e->method_name,false);
}
static Value expr(CG *g,Expr *e,Text expected);
static void sb_insert(StrBuf *b,size_t at,Text s);
static Value block(CG *g,Expr *e,Text expected);
static Text local_at(CG *g,Value x);
static Value macro_call(CG *g,Expr *e,Text expected);
static bool lent_mut(Expr *e,Value v);
static bool has_refs(CG *g,Text t,int deep);
static bool a_place(Expr *e);
static Value pointed(CG *g,Value v);
static void do_return(CG *g,Value x);
/* The type checker calls every tuple the same; in a list of them what they hold is still to be found. */
static Text no_tuple(CG *g,Text t) {
    Text at=t?strstr(t,"tuple"):NULL;
    if (!at || at==t || !strchr("<, [&",at[-1]) || !(at[5]=='>' || at[5]==',' || at[5]==']' || at[5]==';' || !at[5])) return t;
    return no_tuple(g,fmt(g,"%.*s_%s",(int)(at-t),t,at+5));
}
static Text hint(CG *g,Expr *e) {
    if (e && e->kind==EXPR_UNARY && e->op==TOK_AMP && !e->is_mut_ref && eq(e->resolved_type,"&String")) { Expr *in=operand(e); if (in && in->kind==EXPR_METHOD_CALL && in->of_range) return "String"; }  /* a part of a text is a text */
    return e && known(e->resolved_type) && !eq(e->resolved_type+strspn(e->resolved_type,"&"),"tuple")?whole(g,no_tuple(g,canon(g,e->resolved_type))):NULL;
}
static Text made(CG *g,Expr *e) { Text t=hint(g,e); if (e && e->empty_of && (!t || unsaid(t))) t=type(g,e->empty_of); return opened(g,t,e,true); }  /* what e makes: the type checker leaves inner parts open too */
static Text prefer(Text t,Text fallback) { return known(t) && !empty(t)?t:fallback; }
/* Generate type-specific glue only for types that own runtime storage.
 * Vec/Map erase their element type at the C boundary, and the runtime only
 * releases their backing storage (plus map keys), not their payloads. */
static bool managed(CG *g,Text t) {
    if (!known(t) || empty(t) || *t=='&') return false;
    if (string(t) || eq(t,"Json") || eq(t,"ClackCmdOutput") || eq(t,"ClackHttpResponse") ||
        generic(t,"Vec") || generic(t,"Map") || eq(t,"Vec") || eq(t,"Map") || generic(t,"JoinHandle") || clack_is_sync_type(t)) return true;
    if (option(t) || result(t) || generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) if (managed(g,arg(g,t,i))) return true;
        return false;
    }
    return user_type(g,t)!=NULL;
}
enum { RELEASE, CLONE, LOOK, OWN };  /* what glue() does with a value. LOOK: a copy that nobody but the compiler asked for. It has no `drop` to run, and no `clone` of the program is called for it */
static Text glue(CG *g,Text t,int does);
static void own(CG *g,Value v,Text mine);
/* What a type has of its own for `drop` (or `clone`), or one of the types in it. */
static bool part_has(CG *g,Text t,bool clone,int deep);
static bool fields_have(CG *g,StructField *f,int n,bool clone,int deep) { for (int i=0;i<n;i++) if (!f[i].is_ghost && part_has(g,type(g,f[i].type),clone,deep+1)) return true; return false; }
static bool part_has(CG *g,Text t,bool clone,int deep) {
    if (!g->own_glue || !t || deep>12 || *t=='&') return false;
    if (strchr(t,'<')) { for (int i=0;arg(g,t,i);i++) if (part_has(g,arg(g,t,i),clone,deep+1)) return true; return false; }
    Item *it=user_type(g,t); if (!it) return false;
    if ((clone?it->on_clone:it->on_drop) || fields_have(g,it->fields,it->field_count,clone,deep)) return true;
    for (int i=0;i<it->variant_count;i++) { EnumVariant *v=&it->variants[i];
        for (int j=0;j<v->tuple_count;j++) if (part_has(g,type(g,v->tuple_types[j]),clone,deep+1)) return true;
        if (fields_have(g,v->struct_fields,v->struct_field_count,clone,deep)) return true; }
    return false;
}
/* There is one of it, whoever has it: it is moved, and never copied for a new owner. */
static bool one_only(CG *g,Text t) { return part_has(g,t,false,0); }
static bool with_room(Text t) { return strstr(t,"Vec<") || strstr(t,"Map<"); }  /* there is a list in it, which has a buffer of its own */
/* An end of a channel or the like is in there: others notice when it goes. */
static bool part_ends(CG *g,Text t,int deep) {
    if (!t || deep>12 || *t=='&') return false;
    if (clack_is_sync_type(t)) return true;
    if (strchr(t,'<')) for (int i=0;arg(g,t,i);i++) if (part_ends(g,arg(g,t,i),deep+1)) return true;
    Item *it=user_type(g,t); if (!it) return false;
    for (int i=0;i<it->field_count;i++) if (!it->fields[i].is_ghost && part_ends(g,type(g,it->fields[i].type),deep+1)) return true;
    for (int i=0;i<it->variant_count;i++) { EnumVariant *v=&it->variants[i];
        for (int j=0;j<v->tuple_count;j++) if (part_ends(g,type(g,v->tuple_types[j]),deep+1)) return true;
        for (int j=0;j<v->struct_field_count;j++) if (part_ends(g,type(g,v->struct_fields[j].type),deep+1)) return true; }
    return false;
}
/* Nothing happens when a value of this type ends, and it has no memory of its own: numbers, and structs of them. */
static bool ends_unseen(CG *g,Text t,int deep) {
    if (!managed(g,t)) return true;
    Item *it=strchr(t,'<') || deep>4?NULL:user_type(g,t); if (!it || it->on_drop || it->variant_count) return false;
    for (int i=0;i<it->field_count;i++) if (!ends_unseen(g,type(g,it->fields[i].type),deep+1)) return false;
    return true;
}
static bool end_seen(CG *g,Text t) { return one_only(g,t) || part_ends(g,t,0); }
static Text duplicate_as(CG *g,Text t,Text code,int how) {
    if (!managed(g,t)) return code;
    if (g->parts) return with_room(t)?fmt(g,"clack_vec_clone_raw(%s)",code):code;
    if (how==LOOK && !one_only(g,t) && !part_has(g,t,true,0)) how=CLONE;
    Text fn=string(t)?"clack_str_clone":eq(t,"Json")?"clack_json_clone":generic(t,"JoinHandle")?"clack_task_clone":clack_is_sync_type(t)?"clack_sync_clone":glue(g,t,how);
    return fmt(g,"%s(%s)",fn,code);
}
static Text duplicate(CG *g,Text t,Text code) { return duplicate_as(g,t,code,LOOK); }
static void zero(CG *g,Value v) {
    g->zeroed++;
    if (eq(v.type,"Json") || clack_is_sync_type(v.type)) line(g,"%s = NULL;",v.code);
    else line(g,"%s = (%s){0};",v.code,ctype(g,v.type));
}
static Item *function(CG *g,Text n);
/* When `main` is over, the system takes back all memory at once. A release build does not go over it piece by piece first. (What is
 * not optimized does, so that a tool that looks for leaks finds none.) Nothing but memory is ever released here, unless a type has a
 * `drop` of its own. */
static bool ends_program(CG *g) {
    if (g->own_glue) return false;
    return g->opt->release_mode && !g->opt->emit_test_runner && g->fn==function(g,"main");
}
static void drop(CG *g,Value v) {
    if (eq(v.type,"ClackCStr")) { if (!g->ending) line(g,"clack_cstr_close(&%s);",v.code); return; }
    if (!managed(g,v.type) || g->ending) return;
    /* What was released is not looked at again: either its scope ends, or a new value takes its place. */
    if (string(v.type)) line(g,"clack_str_drop(&%s);",v.code);
    else if (v.views && generic(v.type,"Vec") && string(elem(g,v.type))) line(g,"clack_vec_drop(&%s);",v.code);  /* the texts in it are parts of another */
    else if (eq(v.type,"Json")) line(g,"clack_json_free(%s);",v.code);
    else if (generic(v.type,"JoinHandle")) line(g,"clack_task_drop(%s);",v.code);
    else if (clack_is_sync_type(v.type)) line(g,"clack_sync_drop(%s);",v.code);
    else line(g,"%s(&%s);",glue(g,v.type,RELEASE),v.code);
}
static void glue_member(CG *g,int does,Text t,Text member) {
    if (!managed(g,t)) return;
    if (does==CLONE || does==LOOK) line(g,"out.%s = %s;",member,duplicate_as(g,t,fmt(g,"src.%s",member),does));
    else if (does==OWN) own(g,val(t,fmt(g,"src->%s",member)),"mine");
    else drop(g,val(t,fmt(g,"src->%s",member)));
}
/* Every text that comes to this field is a part of another (views.h): it is copied as it is, and there is nothing to free. */
static void glue_place(CG *g,int does,const TypeExpr *t,Text member) {
    Text n=type(g,(TypeExpr *)t);
    if (!clack_only_views(t->texts)) { glue_member(g,does,n,member); return; }
    if (!with_room(n) || does==OWN) return;  /* a list of parts has a buffer of its own */
    if (does==CLONE || does==LOOK) line(g,"out.%s = clack_vec_clone_raw(src.%s);",member,member); else glue_member(g,does,n,member);
}
static void glue_fields(CG *g,int does,StructField *fields,int count,Text prefix) {
    for (int i=0;i<count;i++) if (!fields[i].is_ghost)
        glue_place(g,does,fields[i].type,fmt(g,"%s%s",prefix,ident(g,fields[i].name)));
}
static void one_glue(CG *g,Item *it,int does);
static Text glue(CG *g,Text t,int does) {
    bool clone=does==CLONE || does==LOOK;
    Glue *there=seen(&g->glue_of,t,does); if (there) return there->name;
    Text name=fmt(g,"cl_%s_%s",does==LOOK?"look":clone?"clone":does==OWN?"own":"drop",mangled(g,t)),ct=ctype(g,t);
    while (seen(&g->glue_of,name,NAMED_SO)) name=fmt(g,"%s_%d",name,++g->serial);
    Glue *p=arena_alloc(&g->mem,sizeof *p);
    *p=(Glue){t,name,does,g->glue}; g->glue=p; see(&g->mem,&g->glue_of,t,does,p); see(&g->mem,&g->glue_of,name,NAMED_SO,p);
    /* Publish a prototype first: e.g. a tree can own a Vec of trees. */
    Text sig=fmt(g,"static %s %s(%s %ssrc%s)",clone?ct:"void",name,ct,clone?"":"*",does==OWN?", bool mine":"");
    sb_printf(&g->protos,"%s;\n",sig);
    StrBuf body={0},*prev=g->out;
    int indent=g->indent; bool parts=g->parts; g->parts=false;
    g->out=&body; g->indent=0;
    line(g,"%s {",sig); g->indent++;
    Item *it=user_type(g,t);
    int one=one_kind(g,it);
    if (one) { one_glue(g,it,does); if (clone) line(g,"return out;"); goto done; }
    bool theirs=does==CLONE && it && it->on_clone;
    if (theirs) line(g,"%s out = %s(&src);",ct,symbol(g,it->on_clone,it->name));
    else if (clone) line(g,"%s out = src;",ct);
    if (does==LOOK && it && it->on_drop) line(g,"out.cl_live = false;");
    if (does==RELEASE && it && it->on_drop) {
        bool own=g->tasks && !starts(file(g,it->span),"clack/");
        line(g,"if (src->cl_live) { src->cl_live = false; %s%s(src);%s }",own?"++clack_half_done; ":"",symbol(g,it->on_drop,it->name),own?" --clack_half_done;":"");
    }
    Text access=clone?"src.":"src->";
    bool map=generic(t,"Map") || eq(t,"Map");
    if (theirs) {
    } else if (map || generic(t,"Vec") || eq(t,"Vec")) {
        Text et=elem(g,t),ec=storage(g,et);
        /* An inactive payload or a moved handle is all zeros, not a valid
         * runtime constructor argument (the element size would be zero). */
        if (clone && map) line(g,"if (src.val_size) { out = clack_map_new(src.val_size); out.sorted = src.sorted; }");
        if (clone && !map) line(g,"if (src.elem_size) out = clack_vec_clone_raw(src);");
        if (managed(g,et) || (clone && map)) {
            line(g,"for (size_t i = 0; i < %s%s; ++i) {",access,map?"used":"len"); g->indent++;
            if (map) line(g,"ClackMapEntry *at = clack_map_entry(%s, i); if (!at->key.data) continue;",clone?"&src":"src");
            Text item=map?fmt(g,"(*CLACK_MAP_VAL(at, %s))",ec):fmt(g,"((%s *)%sdata)[i]",ec,access);
            if (does==OWN) own(g,val(et,item),"mine");
            else if (!clone) drop(g,val(et,item));
            else if (map) {
                line(g,"%s value = %s;",ec,duplicate_as(g,et,item,does));
                line(g,"clack_map_set_raw(&out, at->key, &value);");
            } else line(g,"((%s *)out.data)[i] = %s;",ec,duplicate_as(g,et,item,does));
            g->indent--; line(g,"}");
        }
        if (does==RELEASE) line(g,"clack_%s_drop(src);",map?"map":"vec");
    } else if (eq(t,"ClackCmdOutput")) {
        glue_member(g,does,"String","stdout_str"); glue_member(g,does,"String","stderr_str");
    } else if (eq(t,"ClackHttpResponse")) {
        glue_member(g,does,"String","body"); glue_member(g,does,"String","headers_json");
        glue_member(g,does,"String","error"); glue_member(g,does,"String","error_kind");
    } else if (option(t) || result(t)) {
        /* Both payload slots are zero-initialized (not a C union). Even a
         * failed out-parameter call can leave an allocated success buffer. */
        for (int i=0;i<(option(t)?1:2);i++) {
            Text in=arg(g,t,i),at=option(t)?"val":i?"err":"ok"; bool one=clone && managed(g,in);  /* a `clone` of the program or of Rc must not see what is not there */
            if (one) { line(g,"if (%ssrc.%s) {",i?"!":"",option(t)?"is_some":"is_ok"); g->indent++; }
            glue_member(g,does,in,at);
            if (one) { g->indent--; line(g,"} else out.%s = (%s){0};",at,storage(g,in)); }
        }
    } else if (generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) glue_member(g,does,arg(g,t,i),fmt(g,"f%d",i));
    } else if (it && it->kind==ITEM_ENUM) {
        line(g,"switch (%stag) {",access); g->indent++;
        for (int i=0;i<it->variant_count;i++) {
            EnumVariant *v=&it->variants[i];
            Text prefix=fmt(g,"u.%s.",ident(g,v->name));
            line(g,"case %d:",i); g->indent++;
            for (int j=0;j<v->tuple_count;j++)
                glue_place(g,does,v->tuple_types[j],fmt(g,"%sf%d",prefix,j));
            glue_fields(g,does,v->struct_fields,v->struct_field_count,prefix);
            line(g,"break;"); g->indent--;
        }
        g->indent--; line(g,"}");
    } else if (it) glue_fields(g,does,it->fields,it->field_count,"");
    if (clone) line(g,"return out;");
done:
    g->indent--; line(g,"}\n");
    sb_push_str(&g->helpers,body.data); sb_free(&body);
    g->out=prev; g->indent=indent; g->parts=parts;
    return name;
}

/* The stack represents live C declarations on the current path. A jump
 * emits cleanup without popping: the fallthrough path still owns them. */
static Value track(CG *g,Value v) {
    if (managed(g,v.type)) {
        Drop *d=arena_alloc(&g->mem,sizeof *d);
        *d=(Drop){.value=v,.next=g->drops,.depth=g->indent}; g->drops=d;
        if (g->tasks && !string(v.type) && !eq(v.type,"Json") && !generic(v.type,"JoinHandle") && !clack_is_sync_type(v.type) && one_only(g,v.type)) {
            d->kept=fmt(g,"cl_panic%d",++g->serial);
            Text end=glue(g,v.type,RELEASE); d->in=g->out; d->from=g->out->len;
            line(g,"ClackKept %s; clack_keep(cl_panic_at, &%s, &%s, (void (*)(void *))%s);",d->kept,d->kept,v.code,end); d->to=g->out->len; g->keeps++;
        }
    }
    return v;
}
/* Whether nothing in this C can panic: no call but of a few functions, and none of `but`, which goes away. */
static bool calm(const char *s,const char *end,Text but) {
    static Text const calls[]={"sizeof","CLACK_STR","INT64_C","UINT64_C","clack_keep","clack_let_go","clack_str_clone","clack_str_part","clack_str_drop","clack_str_new",
        "clack_sync_clone","clack_vec_new","clack_vec_with_cap","clack_vec_drop","clack_vec_grow","CLACK_UNLIKELY",NULL};
    size_t n=strlen(but);
    for (const char *p=s;p<end;p++) {
        if ((size_t)(end-p)>=n && !strncmp(p,but,n) && !isdigit((unsigned char)p[n])) return false;
        if (*p!='(') continue;
        const char *from=p,*to=p;
        if (from>s && from[-1]==' ') continue;  /* `if (`, `a * (b)`: calls are written without a space */
        while (from>s && (isalnum((unsigned char)from[-1]) || from[-1]=='_')) from--;
        if (to==from) { if (from>s && (from[-1]==')' || from[-1]==']')) return false; continue; }  /* a cast; or a call of what is in a variable */
        bool known_=false; for (int i=0;calls[i] && !known_;i++) known_=strlen(calls[i])==(size_t)(to-from) && !strncmp(calls[i],from,(size_t)(to-from));
        if (!known_) return false;
    }
    return true;
}
/* `last`: its scope is over, or it has a new owner. If nothing could panic since it was made, it never had to be known. */
static void let_go(CG *g,Drop *d,bool last_) {
    if (!d->kept) return;
    char *made=d->in==g->out && d->to<=g->out->len?g->out->data+d->from:NULL;
    if (last_ && !d->label && made && !strncmp(made+strspn(made," "),"ClackKept ",10) && !strncmp(made+strspn(made," ")+10,d->kept,strlen(d->kept)) && calm(g->out->data+d->to,g->out->data+g->out->len,d->kept)) { memset(g->out->data+d->from,' ',d->to-d->from-1); d->kept=NULL; g->keeps--; return; }
    line(g,"clack_let_go(cl_panic_at, &%s);",d->kept);
}
static void drop_kept(CG *g,Drop *d) { let_go(g,d,false); drop(g,d->value); }
static void cleanup(CG *g,Drop *mark) {
    for (Drop *d=g->drops;d!=mark;d=d->next) drop_kept(g,d);
}
/* A `return` does not repeat the releases of every scope it leaves. It goes to where the innermost of them releases the same things at
 * its end, and from there to the next one out, until nothing is left. */
static Text next_out(CG *g,Drop *d) {
    if (d==g->return_mark) return g->out_label;
    if (!d->label) d->label=fmt(g,"cl_out%d",++g->serial);
    return d->label;
}
static void leave(CG *g,Drop *mark) {
    bool through=false;
    for (Drop *d=g->drops;d!=mark;d=d->next) {
        if (d->label) { line(g,"%s: ;",d->label); through=true; }
        if (!g->dead || through) { let_go(g,d,!g->twice); drop(g,d->value); }
    }
    g->drops=mark;
    if (through) line(g,g->dead?"goto %s;":fmt(g,"if (%s) goto %%s;",g->leaving),next_out(g,mark));
}
static Value local(CG *g,Text t,Text init) {
    if (empty(t)) { if (init) line(g,"%s;",init); return unit(); }
    Text n=fresh(g);
    line(g,"%s %s = %s;",ctype(g,t),n,init?init:"{0}");
    return val(t,n);
}
static Value tmp(CG *g,Text t,Text init) {
    Value v=track(g,local(g,t,init));
    v.movable=managed(g,t);
    if (v.movable) g->drops->tmp=true;
    return v;
}
static Value fixed(CG *g,Text s,size_t n) {
    Value v=val("String",fmt(g,"CLACK_STR(%s, %zu)",quote_n(g,s,n),n));
    if (n>40) v=local(g,"String",v.code);
    v.fixed=true;
    return v;
}
static Value copy_as(CG *g,Value x,int how) {
    if (empty(x.type)) return unit();
    if (x.fixed) return x;
    if (x.views) { Value v=tmp(g,x.type,with_room(x.type)?fmt(g,"clack_vec_clone_raw(%s)",x.code):x.code); v.given=x.given; v.views=true; return v; }
    Value v=tmp(g,x.type,duplicate_as(g,x.type,x.code,how)); v.given=x.given;
    return v;
}
static Value copy(CG *g,Value x) { return copy_as(g,x,LOOK); }
/* Save a borrowed value's descriptor at its evaluation position without allocating or dropping a copy. */
static Value snapshot(CG *g,Value x) { Value v=local(g,x.type,x.code); if (string(x.type)) line(g,"%s.cap = 0;",v.code); v.given=x.given; v.views=true; return v; }
/* Detach a value for a new owner. Clone lvalues before destroying the old
 * destination, including on self-assignment and assignments from a field. */
static bool in_reach(Value x) { return x.boxed || (!strchr(x.code,'*') && !strchr(x.code,'(') && !strchr(x.code,'[')); }  /* a variable, or a part of one: not something behind a reference */
static Value transfer(CG *g,Value x) {
    if (!managed(g,x.type) || x.fixed) return x;
    if (!x.movable && one_only(g,x.type)) {
        if (!in_reach(x)) error(g,g->fn?g->fn->span:(Span){0},fmt(g,"a `%s` cannot be moved out of what is only borrowed here: it has a `drop`, and there is one of it",x.type));
        x.movable=true;
    }
    Drop *top=g->drops;
    if (x.movable && top && top->tmp && !top->label && top->depth==g->indent && top->value.code==x.code) {  /* the newest temporary: it just is the new owner's */
        g->drops=top->next; x.movable=false; let_go(g,top,true);
        return x;
    }
    Value v=local(g,x.type,x.movable?x.code:duplicate(g,x.type,x.code)); v.given=x.given;
    if (x.movable) zero(g,x);
    return v;
}
/* What a reference refers to. */
static Text behind_code(CG *g,Text t,Text code) { return a_slice(t)?code:fmt(g,"(*(%s))",code); }
static Value behind(CG *g,Value x) { return val(behind_type(g,x.type),behind_code(g,x.type,x.code)); }
static Value deref(CG *g,Value x) {
    bool given=x.given,param=x.param,views=x.views; unsigned char seen=x.seen;
    while (x.type && *x.type=='&') x=behind(g,x);
    x.given=given; x.seen=seen; x.param=param; x.views=views;
    return x;
}
/* A part of something that stays as it is stays as it is, too. */
static Value owned_by(Value whole,Value part) { part.seen=part.type && *part.type=='&'?0:whole.seen; return part; }
static bool can_wait(CG *g,Expr *e);
static void mark_sides(Expr *e);
static Value argument(CG *g,Expr *e,Text t);
static Value format_args(CG *g,Expr *e,int start,Text onto);
static void refused(CG *g,Value x,Expr *e,bool err,Value *msg,Expr *late,Text fallback);
static Value unwrapped(CG *g,Value x,Expr *e,bool err);
/* `x.unwrap()`, `x.unwrap_err()` and `x.expect(..)`, as the program has them. */
static Value unwrap_call(CG *g,Value x,Expr *e,bool err) {
    g->expects=eq(e->method_name,"expect") && e->arg_count?e->args[0]:NULL;
    return unwrapped(g,x,e,err);
}
static Value unwrapped(CG *g,Value x,Expr *e,bool err) {
    Expr *said=g->expects; g->expects=NULL;
    bool opt=option(x.type);
    if (!opt && !result(x.type)) {
        if (eq(x.type,"Json")) line(g,"clack_assert_cond(%s != NULL, \"missing Json value\", %s);",x.code,loc(g,e));
        return x;
    }
    bool waits=!said || can_wait(g,said); Value msg=waits?unit():argument(g,said,NULL);
    refused(g,x,e,err,waits?NULL:&msg,waits?said:NULL,NULL);
    Text t=arg(g,x.type,err?1:0);
    Value payload=empty(t)?unit():owned_by(x,val(t,fmt(g,"%s.%s",x.code,opt?"val":(err?"err":"ok"))));
    payload.movable=x.movable && managed(g,t);
    if (!payload.movable && !x.given && in_reach(x) && one_only(g,t)) { Value out=tmp(g,t,payload.code); zero(g,payload); return out; }  /* it is taken out of a variable: what is done with it is done to the one there is, not to a copy */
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
    if (*want=='&' && *got=='&') return refers_to(g,canon(g,behind_type(g,want)),canon(g,behind_type(g,got)));
    if ((generic(want,"Vec") && is_arr(got)) || (is_arr(want) && generic(got,"Vec"))) return refers_to(g,arg(g,want,0),arg(g,got,0));
    size_t a=strcspn(want,"<"),b=strcspn(got,"<");
    if (a!=b || strncmp(want,got,a)) return false;
    if (!want[a] || !got[b]) return true;
    for (int i=0;;i++) {
        Text w=arg(g,want,i),h=arg(g,got,i);
        if (!w || !h) return !w && !h;
        if (string(w) && *h=='&' && string(h+1)) continue;  /* the key of a map where it is, as a part of a tuple: a text of its own there */
        if (!refers_to(g,w,h)) return false;
    }
}
/* An open type meets another: that is what it is. The first meeting counts; what it meets later is compared with that. */
static void settle(CG *g,Text want,Text got) {
    if (!want || !got || eq(want,got) || !(strchr(want,'$') || strchr(got,'$'))) return;
    if (*want=='&' && *got=='&') { settle(g,canon(g,behind_type(g,want)),canon(g,behind_type(g,got))); return; }
    /* A value lent where a reference is wanted, or read through one: what counts is what the reference refers to. */
    if (*want=='&' && !open_itself(got)) { settle(g,canon(g,all_behind(g,want)),got); return; }
    if (*got=='&' && !open_itself(want)) { settle(g,want,canon(g,all_behind(g,got))); return; }
    if (open_itself(want) || open_itself(got)) {
        bool first=open_itself(want);
        Open *o=open_number(g,(int)strtol((first?want:got)+4,NULL,10));
        Text is=settled(g,first?got:want);
        if (!known(is) || unsaid(is) || !o || o->type) return;
        for (Text c=is;(c=strchr(c,'$'));c++) if (strtol(c+1,NULL,10)==o->id) return;  /* a list cannot hold itself */
        o->type=is; g->learnt=true;
        return;
    }
    if ((generic(want,"Vec") && is_arr(got)) || (is_arr(want) && generic(got,"Vec"))) { settle(g,arg(g,want,0),arg(g,got,0)); return; }
    size_t a=strcspn(want,"<"),b=strcspn(got,"<");
    if (a!=b || strncmp(want,got,a)) return;
    for (int i=0;arg(g,want,i) && arg(g,got,i);i++) settle(g,arg(g,want,i),arg(g,got,i));
}
static int width(Text t) { int n=(int)strtol(t+1,NULL,10); return eq(t,"char")?32:n?n:64; }
static bool narrower(Text to,Text from) {
    if (open_itself(to) || open_itself(from) || !(integer(to) || floating(to)) || !(integer(from) || floating(from))) return false;
    return floating(from)?!floating(to) || width(from)>width(to):!floating(to) && width(from)>width(to);
}
static bool lent_already(CG *g,Text holder,Text root) {
    for (struct Lend *l=g->lends;l;l=l->next) if (l->root && l->holder && eq(l->holder,holder) && eq(l->root,root)) return true;
    return false;
}
static bool points(CG *g,Text t) { g->json_aside=true; bool yes=has_refs(g,t,0); g->json_aside=false; return yes; }
/* The value at hand goes to `holder`, or with NULL is done with. */
static void lent_to(CG *g,Text holder) {
    for (struct Lend *l=g->lends;l && l!=g->lends_from;l=l->next) if (l->root && !l->holder) { if (holder && !lent_already(g,holder,l->root)) l->holder=holder; else l->root=NULL; }
}
static void lend(CG *g,Text root,int born) { struct Lend *l=arena_alloc(&g->mem,sizeof(*l)); *l=(struct Lend){NULL,root,born,g->lends}; g->lends=l; }
/* What is read from `holder` rests on what that does. */
static void lent_by(CG *g,Text holder) { for (struct Lend *l=g->lends;l;l=l->next) if (l->root && l->holder && eq(l->holder,holder)) lend(g,l->root,l->born); }
/* A lock or a cell is never copied behind anybody's back: the one that has the name is the one of the program, and the borrow checker knows
 * how long what is taken out of it lasts. */
static bool shares_one(CG *g,Text t) {
    static const char *const those[]={"Cell__std","RefCell__std","OnceCell__std","Mutex__std","RwLock__std","OnceLock__std","MutexGuard__std","RwLockReadGuard__std","RwLockWriteGuard__std","TaskMutex__std","TaskRwLock__std","TaskGuard__std","TaskRwLockReadGuard__std","Ref__std","RefMut__std","Arc__std","Rc__std"};
    Item *it=user_type(g,t); const char *n=!it?NULL:it->target_ref && it->target_ref->name?it->target_ref->name:it->name;
    for (size_t i=0;n && i<sizeof(those)/sizeof(*those);i++) if (eq(n,those[i])) return true;
    return false;
}
/* The address of a part of the variable e starts at is taken. */
static void lends(CG *g,Expr *e,bool written) {
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX)) e=e->lhs?e->lhs:e->callee;
    if (!e || e->kind!=EXPR_IDENT || e->path_len>1) return;
    Value v=lookup(g->vars,path(g,e));
    if (!v.code || !v.type || *v.type=='&' || !starts(v.code,"v_") || shares_one(g,v.type)) return;
    if (!written || e->window || (e->resolved_type && *e->resolved_type=='&' && !eq(e->resolved_type,"&str"))) lend(g,v.code,0);
}
static void lends_done(CG *g,Text holder) { for (struct Lend *l=g->lends;l;l=l->next) if (l->holder && eq(l->holder,holder)) l->root=NULL; }
/* The names since `scope` are gone, and what was lent to them is free. */
static void names_end(CG *g,Binding *scope) {
    if (g->lends) for (Binding *h=g->vars;h && h!=scope;h=h->next) lends_done(g,h->val.code);
    g->vars=scope;
}
/* A name that went out of reach before, as those of a closure that is written out where it is called. */
static bool name_gone(CG *g,Text holder) {
    if (!holder || !starts(holder,"v_")) return false;
    for (Binding *b=g->vars;b;b=b->next) if (b->val.code && eq(b->val.code,holder)) return false;
    return true;
}
/* The names since `scope` end here: nothing that stays may rest on one of them. `all`: the value at hand, of type t, is all that stays. */
static void lends_end(CG *g,Binding *scope,int born,Text t,Span at,bool all) {
    if (g->lends && (!t || empty(t) || !points(g,t))) lent_to(g,NULL);
    bool own=true;  /* the value at hand, and not what is around a `?` or `return` in it: that is never done then */
    if (g->lends) for (Binding *b=g->vars;b && b!=scope;own=true,b=b->next) for (struct Lend *l=g->lends;l;l=l->next) {
        if (l==g->lends_from) own=false;
        if (all && !own && !l->holder) continue;
        if (!l->root || !eq(l->root,b->val.code)) continue;
        if (name_gone(g,l->holder)) { l->root=NULL; continue; }
        bool stays=!l->holder;
        if (!stays && !all) { stays=true; for (Binding *h=g->vars;h && h!=scope;h=h->next) if (eq(h->val.code,l->holder)) stays=false; }
        if (stays) error(g,at,fmt(g,"`%s` is a copy that ends here, and a reference to it would stay: write `&` and the place it comes from, or `.clone()`",b->name));
        if (!all) l->root=NULL;
    }
    own=true;
    for (struct Lend *l=g->lends;l;l=l->next) {
        if (l==g->lends_from) own=false;
        if (!l->root || l->born<=born || (all && !own && !l->holder)) continue;
        if (name_gone(g,l->holder)) { l->root=NULL; continue; }
        bool stays=!l->holder;
        if (!stays && !all) { stays=true; for (Binding *h=g->vars;h && h!=scope;h=h->next) if (eq(h->val.code,l->holder)) stays=false; }
        if (stays) error(g,at,"this is a copy that ends here, and a reference to it would stay: write `&` and the place it comes from, or `.clone()`");
        l->root=NULL;
    }
    if (!all && g->lends) for (Binding *h=g->vars;h && h!=scope;h=h->next) lends_done(g,h->val.code);
}
/* A number that is written out, or what a constant of the program has become. */
static bool number_text(Text c) { while (*c=='(' || *c=='-' || !strncmp(c,"clack_u128)",11) || !strncmp(c,"clack_i128)",11)) c+=*c=='c'?11:1; return isdigit((unsigned char)*c) || !strcmp(c,"true") || !strcmp(c,"false") || !strncmp(c,"INT64_MIN",9) || !strncmp(c,"INT64_C(",8) || !strncmp(c,"UINT64_C(",9); }
static bool number_type(Text t) { return t && (integer(t) || floating(t)); }
static bool stays(Value x) { return number_text(x.code) && !strstr(x.code,"cl_t") && (integer(x.type) || floating(x.type) || eq(x.type,"bool")); }
/* A `&` to one is to a place of its own, which is there as long as the program runs. */
static Value number_kept(CG *g,Value x) {
    if (!stays(x)) return x;
    Text at=fresh(g); line(g,"static %s %s = %s;",ctype(g,x.type),at,x.code); g->lasting=at; return val(x.type,at);
}
/* A `&[T]` for a `&Vec<T>` and the other way round, also inside an option, a result, a tuple or a list. */
static bool same_form(CG *g,Text a,Text b) {
    if (!a || !b || eq(a,b)) return true;
    if (*a=='&' && string(a+1) && string(b)) return false;  /* the key of a map, where it is */
    if (is_arr(a)!=is_arr(b)) return false;
    if (is_arr(a) && is_arr(b)) return arr_len(g,a)==arr_len(g,b) && same_form(g,arg(g,a,0),arg(g,b,0));
    bool key=strstr(a,"&String") && !strstr(b,"&String");
    bool arr=strstr(a,"Arr<") || strstr(b,"Arr<");
    if (!key && !arr && (!(strchr(a,'&') && strchr(b,'&')) || !(strstr(a,"&[") || strstr(b,"&[")))) return true;
    if (*a=='&' && *b=='&') return a_slice(a)==a_slice(b) && same_form(g,behind_type(g,a),behind_type(g,b));
    for (int i=0;arg(g,a,i) && arg(g,b,i);i++) if (!same_form(g,arg(g,a,i),arg(g,b,i))) return false;
    return true;
}
static Value adapt(CG *g,Value x,Text t,Expr *e);
static bool goes_nowhere(const Expr *e);
static bool gaps(Text t);
static Value reform(CG *g,Value x,Text t,Expr *e);
/* Whether a list has to be made anew for that. */
static bool list_formed(CG *g,Text a,Text b) {
    if (*a=='&' && string(a+1) && string(b)) return true;
    if (same_form(g,a,b) || *a=='&' || *b=='&') return false;
    if (generic(b,"Vec")) return true;
    for (int i=0;arg(g,a,i) && arg(g,b,i);i++) if (list_formed(g,arg(g,a,i),arg(g,b,i))) return true;
    return false;
}
/* x in the form of t, as a value of its own: whoever has x goes on having all of it. */
static Text owned_form(CG *g,Value x,Text t,Expr *e) {
    if (same_form(g,x.type,t)) return managed(g,t)?duplicate(g,t,x.code):x.code;
    if (*x.type=='&' && *t=='&') return reform(g,x,t,e).code;
    if (*x.type=='&' && string(t)) return duplicate(g,t,behind(g,x).code);
    Text out=local(g,t,NULL).code;
    if (option(t) || result(t)) {
        Text tag=option(t)?"is_some":"is_ok"; line(g,"%s.%s = %s.%s;",out,tag,x.code,tag);
        for (int i=0;i<(option(t)?1:2);i++) {
            Text part=option(t)?"val":i?"err":"ok"; if (empty(arg(g,t,i)) || empty(arg(g,x.type,i))) continue;
            bool inside=g->inside; g->inside=true;
            line(g,"if (%s%s.%s) {",i?"!":"",x.code,tag); g->indent++; Drop *mark=g->drops;
            line(g,"%s.%s = %s;",out,part,owned_form(g,val(arg(g,x.type,i),fmt(g,"%s.%s",x.code,part)),arg(g,t,i),e)); leave(g,mark);
            g->indent--; line(g,"}"); g->inside=inside;
        }
    } else if (generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) if (!empty(arg(g,t,i))) line(g,"%s.f%d = %s;",out,i,owned_form(g,val(arg(g,x.type,i),fmt(g,"%s.f%d",x.code,i)),arg(g,t,i),e));
    } else if (generic(t,"Vec")) {
        bool xa=is_arr(x.type);
        Text i=fresh(g),to=storage(g,elem(g,t)),from=storage(g,elem(g,x.type)),at=fresh(g);
        Text xlen=xa?fmt(g,"((size_t)%lld)",(long long)arr_len(g,x.type)):fmt(g,"%s.len",x.code);
        line(g,"%s = clack_vec_with_cap(sizeof(%s), %s);",out,to,xlen);
        line(g,"for (size_t %s = 0; %s < %s; ++%s) {",i,i,xlen,i); g->indent++; Drop *mark=g->drops;
        if (xa) line(g,"%s *%s = &((%s).data[%s]);",from,at,x.code,i);
        else line(g,"%s *%s = &((%s *)%s.data)[%s];",from,at,from,x.code,i);
        bool inside=g->inside; g->inside=true;
        line(g,"((%s *)%s.data)[%s] = %s; %s.len++;",to,out,i,owned_form(g,val(elem(g,x.type),fmt(g,"(*%s)",at)),elem(g,t),e),out); leave(g,mark); g->inside=inside;
        g->indent--; line(g,"}");
    } else error(g,e?e->span:(Span){0},fmt(g,"type mismatch: expected %s, found %s",t,x.type));
    return out;
}
static Value reform(CG *g,Value x,Text t,Expr *e) {
    if (same_form(g,x.type,t) || eq(t,"&_")) return x;
    if (unsaid(t) && a_slice(t) && list_pointer(x.type)) t=slice_of(g,x.type);
    else if (unsaid(t) && list_pointer(t) && a_slice(x.type)) t=fmt(g,"&%s",behind_type(g,x.type));
    bool given=x.given; Value out=x;
    if (*x.type=='&' && *t=='&') {
        if (is_arr(x.type+1) && (a_slice(t) || list_pointer(t))) {
            Text at=x.type+1,et=arg(g,at,0),ct=storage(g,et); int64_t n=arr_len(g,at);
            Text view=fmt(g,"(ClackVec){ (uint8_t *)(%s)->data, (size_t)%lld, 0, sizeof(%s) }",x.code,(long long)n,ct);
            if (a_slice(t)) out=local(g,t,view);
            else { Value lv=local(g,fmt(g,"Vec<%s>",et),view); out=val(t,fmt(g,"&(%s)",lv.code)); out.passing=true; }
        } else if (a_slice(t)) out=val(t,behind(g,x).code);
        else { bool part=a_slice(x.type); bool was=g->form_lent; g->form_lent=true; Value v=reform(g,behind(g,x),t+1,e); g->form_lent=was;
            if (g->inside) error(g,e?e->span:(Span){0},fmt(g,"type mismatch: a `%s` is kept here, and this is a part of a list, `%s`",t,x.type));
            v=local(g,v.type,v.code);
            out=val(t,fmt(g,"&(%s)",v.code)); out.passing=part; }
        out.seen=x.seen; out.given=given; out.param=x.param; return out;
    }
    x=local(g,x.type,x.code);
    if (list_formed(g,x.type,t) && !(g->form_lent && generic(t,"Vec") && !list_formed(g,elem(g,x.type),elem(g,t)))) {
        out=track(g,val(t,owned_form(g,x,t,e))); if (managed(g,t)) { out.movable=true; g->drops->tmp=true; }
        out.given=given; return out;
    }
    out=local(g,t,NULL);
    if (option(t) || result(t)) {
        Text tag=option(t)?"is_some":"is_ok";
        line(g,"%s.%s = %s.%s;",out.code,tag,x.code,tag);
        for (int i=0;i<(option(t)?1:2);i++) {
            Text part=option(t)?"val":i?"err":"ok"; if (empty(arg(g,t,i)) || empty(arg(g,x.type,i))) continue;
            bool inside=g->inside; g->inside=true;
            line(g,"if (%s%s.%s) {",i?"!":"",x.code,tag); g->indent++;
            line(g,"%s.%s = %s;",out.code,part,reform(g,val(arg(g,x.type,i),fmt(g,"%s.%s",x.code,part)),arg(g,t,i),e).code);
            g->indent--; line(g,"}"); g->inside=inside;
        }
    } else if (generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) if (!empty(arg(g,t,i))) line(g,"%s.f%d = %s;",out.code,i,reform(g,val(arg(g,x.type,i),fmt(g,"%s.f%d",x.code,i)),arg(g,t,i),e).code);
    } else if (generic(t,"Vec")) {
        bool xa=is_arr(x.type);
        Text i=fresh(g),to=storage(g,elem(g,t));
        Text xlen=xa?fmt(g,"((size_t)%lld)",(long long)arr_len(g,x.type)):fmt(g,"%s.len",x.code);
        line(g,"%s = clack_vec_with_cap(sizeof(%s), %s);",out.code,to,xlen);
        line(g,"for (size_t %s = 0; %s < %s; ++%s) {",i,i,xlen,i); g->indent++;
        bool inside=g->inside; g->inside=true;
        Text xel=xa?fmt(g,"(%s).data[%s]",x.code,i):fmt(g,"((%s *)%s.data)[%s]",storage(g,elem(g,x.type)),x.code,i);
        line(g,"((%s *)%s.data)[%s.len] = %s; ++%s.len;",to,out.code,out.code,reform(g,val(elem(g,x.type),xel),elem(g,t),e).code,out.code); g->inside=inside;
        g->indent--; line(g,"}");
        track(g,val("Vec<u8>",out.code)); g->drops->tmp=true;  /* what is in there belongs to the list it is made from */
    } else error(g,e?e->span:(Span){0},fmt(g,"type mismatch: expected %s, found %s",t,x.type));
    out.given=given; return out;
}
/* The type of a variable that may be set again, or of what the arms of a branch give: a `&` to a list is kept by value there. */
static bool mut_slice(const TypeExpr *t) { while (t && t->kind==TY_INFER && t->inner) t=t->inner; return t && t->kind==TY_REF && t->is_mut && t->inner && t->inner->kind==TY_SLICE; }
/* `&v[0]` of a list of lists or of arrays: the program said `&Vec`, which is a pointer to that place wherever the name goes. Only a `&[T]` is kept by value. */
static bool to_a_list(const TypeExpr *t) { while (t && t->kind==TY_INFER && t->inner) t=t->inner; if (!t || t->kind!=TY_REF) return false; t=t->inner; while (t && t->kind==TY_INFER && t->inner) t=t->inner; return t && (t->kind==TY_ARRAY || (t->kind==TY_NAMED && eq(t->name,"Vec"))); }
static Text as_kept(CG *g,Expr *e,Text t) {
    if (e && e->part_arms && t && *t=='&' && is_arr(t+1)) return fmt(g,"&[%s]",arg(g,t+1,0));
    return e && e->part_arms && list_pointer(t)?slice_of(g,t):e && list_pointer(t) && !to_a_list(e->known) && (clack_reach(e)==REACH_SHARED || mut_slice(e->full) || mut_slice(e->known))?slice_of(g,t):t;
}
/* Whether an expression is a `&` by its type, also where it is the thing itself here. */
static bool said_text(const Expr *e); static bool as_itself(Text want);
static bool said_ref(const Expr *e) { const TypeExpr *t=e?e->known:NULL; while (t && t->kind==TY_INFER) t=t->inner; return t && t->kind==TY_REF; }
/* The same for as long as the function runs: `a = &n;` in a block of an `n` from outside of it. */
static Text lasting_ref(CG *g,Text type,Text code) { Text n=fresh(g); sb_printf(&g->tops,"    %s %s = {0};\n",ctype(g,type),n); line(g,"%s = %s;",n,code); return n; }
static Text local_ref(CG *g,Text type,Text code) { Text n=fresh(g); line(g,"%s %s = %s;",ctype(g,type),n,code); return n; }
static Value adapt(CG *g,Value x,Text t,Expr *e) {
    if (empty(x.type) && t && *t=='&' && t[1]!='&' && empty(t+1)) return val(t,"((uint8_t *)(uintptr_t)\"\")");  /* there is nothing to read there */
    if (empty(x.type) && known(t) && !gaps(t) && !empty(t) && e && goes_nowhere(e)) return tmp(g,t,NULL);  /* never gets there, but the C around it wants one */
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
        bool made=false;
        if (*x.type=='&') {  /* `&&T` is a pointer to a pointer: match the depth, never pass one for the other */
            size_t have=strspn(x.type,"&"),need=strspn(t,"&");
            if (have==1 && need==2 && e && e->to_call && e->kind==EXPR_UNARY && said_ref(operand(e)) && e->op==TOK_AMP && !e->is_mut_ref && operand(e)->kind==EXPR_IDENT && refers_to(g,canon(g,all_behind(g,t)),canon(g,all_behind(g,x.type)))) {
                Text one=t+1; x=reform(g,x,one,e); return val(t,fmt(g,"&%s",local_ref(g,one,x.code)));  /* `f(&n)` of the n of a loop that is the number itself here, and a `&` to it in Rust */
            }
            if (have+1==need && e && e->kind==EXPR_IDENT) for (struct Jump *in=g->jumps;in;in=in->up) if (in->of && in->of->kind==EXPR_FOR && in->of->for_var && eq(in->of->for_var,path(g,e))) {
                if (!in->of->each_lent) in->of->each_lent=g->learnt=true;  /* the function is written again, with a name that refers to the place in the list */
                break;
            }
            if (have<need || !refers_to(g,canon(g,all_behind(g,t)),canon(g,all_behind(g,x.type)))) error(g,e?e->span:(Span){0},fmt(g,"type mismatch: expected %s, found %s",t,x.type));
            for (;have>need;have--) x=behind(g,x);
            return reform(g,x,t,e);
        }
        if (a_slice(t)) {
            if (is_arr(x.type) && refers_to(g,arg(g,t,0),arg(g,x.type,0))) {
                Text et=arg(g,x.type,0),ct=storage(g,et); int64_t n=arr_len(g,x.type);
                bool kept=stays(x);
                if (!kept && !x.movable && (!e || (e->kind!=EXPR_IDENT && e->kind!=EXPR_FIELD && e->kind!=EXPR_INDEX && !(e->kind==EXPR_UNARY && (e->op==TOK_STAR || e->op==TOK_AMP))))) x=copy(g,x);
                if (x.fixed || strstr(x.code,"cl_t")) g->lent_tmp=true;
                lends(g,e,g->written);
                return local(g,t,fmt(g,"(ClackVec){ (uint8_t *)(%s).data, (size_t)%lld, 0, sizeof(%s) }",x.code,(long long)n,ct));
            }
            return reform(g,adapt(g,x,fmt(g,"&%s",behind_type(g,t)),e),t,e);
        }
        if (list_pointer(t) && is_arr(x.type) && refers_to(g,arg(g,t+1,0),arg(g,x.type,0))) {
            Text et=arg(g,x.type,0),ct=storage(g,et); int64_t n=arr_len(g,x.type);
            bool kept=stays(x);
            if (!kept && !x.movable && (!e || (e->kind!=EXPR_IDENT && e->kind!=EXPR_FIELD && e->kind!=EXPR_INDEX && !(e->kind==EXPR_UNARY && (e->op==TOK_STAR || e->op==TOK_AMP))))) x=copy(g,x);
            if (x.fixed || strstr(x.code,"cl_t")) g->lent_tmp=true;
            lends(g,e,g->written);
            Value lv=local(g,fmt(g,"Vec<%s>",et),fmt(g,"(ClackVec){ (uint8_t *)(%s).data, (size_t)%lld, 0, sizeof(%s) }",x.code,(long long)n,ct));
            Value out=val(t,fmt(g,"&(%s)",lv.code)); out.passing=true; return out;
        }
        if (!refers_to(g,canon(g,all_behind(g,t)),canon(g,x.type))) error(g,e?e->span:(Span){0},fmt(g,"type mismatch: expected %s, found %s",t,x.type));
        bool kept=stays(x);
        x=number_kept(g,x);
        if (!kept && !x.movable && (!e || (e->kind!=EXPR_IDENT && e->kind!=EXPR_FIELD && e->kind!=EXPR_INDEX && !(e->kind==EXPR_UNARY && (e->op==TOK_STAR || e->op==TOK_AMP))))) { x=copy(g,x); if (starts(x.code,"cl_t")) { made=true; lend(g,x.code,++g->births); } }
        if (x.fixed || strstr(x.code,"cl_t")) g->lent_tmp=true;
        made|=x.movable;
        lends(g,e,g->written);
        x=val(eq(t,"&_")?fmt(g,"&%s",x.type):t,fmt(g,"&(%s)",x.code)); if (made) g->made_ref=x.code;
        return x;
    }
    x=deref(g,x);
    if ((result(x.type) || option(x.type)) && eq(arg(g,x.type,0),t)) {
        x=given(g,x,e,t);
    }
    if (eq(t,x.type)) return x;
    if (is_arr(t) && generic(x.type,"Vec") && refers_to(g,arg(g,t,0),arg(g,x.type,0))) {
        Text et=arg(g,t,0),ct=storage(g,et); int64_t n=arr_len(g,t);
        Value out=tmp(g,t,NULL);
        line(g,"clack_assert_cond(%s.len == (size_t)%lld, \"a list of another length than the array\", %s);",x.code,(long long)n,loc(g,e));
        line(g,"memcpy(%s.data, %s.data, (size_t)%lld * sizeof(%s));",out.code,x.code,(long long)n,ct);
        if (x.movable) { drop(g,x); zero(g,x); }
        return out;
    }
    if (generic(t,"Vec") && is_arr(x.type) && refers_to(g,arg(g,t,0),arg(g,x.type,0))) {
        Text et=arg(g,t,0),ct=storage(g,et); int64_t n=arr_len(g,x.type);
        Value out=tmp(g,t,fmt(g,"clack_vec_with_cap(sizeof(%s), (size_t)%lld)",ct,(long long)n));
        line(g,"memcpy(%s.data, %s.data, (size_t)%lld * sizeof(%s)); %s.len = (size_t)%lld;",out.code,x.code,(long long)n,ct,out.code,(long long)n);
        return out;
    }
    if ((integer(t) || floating(t) || eq(t,"bool")) && (integer(x.type) || floating(x.type) || eq(x.type,"bool"))) {
        /* The stages before refuse this where they know both types. Here both always are known: nothing is cut off without a cast. */
        if (!g->cast && (narrower(t,x.type) || eq(t,"bool")!=eq(x.type,"bool"))) error(g,e?e->span:(Span){0},fmt(g,"type mismatch: expected %s, found %s",t,x.type));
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
    return reform(g,x,t,e);
}
static Value eval(CG *g,Expr *e,Text t) {
    struct Lend *before=g->lends;
    Value x=adapt(g,expr(g,e,t),t,e);
    if (g->lends!=before && !empty(x.type) && !points(g,x.type)) for (struct Lend *l=g->lends;l && l!=before;l=l->next) if (!l->holder) l->root=NULL;
    return x;
}
static OwnName *own_name(CG *g,Text name) {
    size_t h=5381; for (Text c=name;*c;c++) h=h*33^(unsigned char)*c;
    for (h&=g->owned_cap-1;g->owned[h].name && strcmp(g->owned[h].name,name);h=(h+1)&(g->owned_cap-1)) {}
    return &g->owned[h];
}
/* Whether a type of the program has a method with this name (`changing`: one that can change or take what it is called on). */
static bool own_method(CG *g,Text name,bool changing) {
    if (!g->owned || !name) return false;
    const OwnName *of=own_name(g,name); return changing?of->changes:of->name!=NULL;
}
/* .. all of them, once: this is asked of nearly every call there is. `a__get` has the name `get`, too. */
static void find_own_methods(CG *g) {
    size_t n=0; g->owned=NULL;
    for (int i=0;i<g->p->impl_count;i++) for (int j=0;j<g->p->all_impls[i]->method_count;j++) { n++; for (Text at=last(g->p->all_impls[i]->methods[j]->name);*at;at++) n+=at[0]=='_' && at[1]=='_'; }
    if (!n) return;
    for (g->owned_cap=16;g->owned_cap<n*2;g->owned_cap*=2) {}
    g->owned=arena_alloc(&g->mem,sizeof(*g->owned)*g->owned_cap); memset(g->owned,0,sizeof(*g->owned)*g->owned_cap);
    for (int i=0;i<g->p->impl_count;i++) for (int j=0;j<g->p->all_impls[i]->method_count;j++) {
        const Item *m=g->p->all_impls[i]->methods[j]; bool changes=!m->param_count || !m->params[0].is_self || !m->params[0].self_ref || m->params[0].self_mut;
        Text all=last(m->name);
        for (Text at=all;at==all || *at;at++) if (at==all || (at-all>2 && at[-1]=='_' && at[-2]=='_')) { OwnName *of=own_name(g,at); of->name=at; of->changes|=changes; }
    }
}
/* A method of the library that only looks at what it is called on. */
static bool looks_only(CG *g,Expr *call) {
    static Text const names[]={"len","is_empty","contains","contains_key","has","starts_with","ends_with","eq","find","rfind","get","at","first","last",
        "is_some","is_none","is_ok","is_err","is_null","is_bool","is_int","is_float","is_str","is_array","is_object","as_str","as_i64","as_f64","as_bool","as_string",NULL};
    if (call->lends!=LENDS_NOTHING) return false;
    for (int i=0;names[i];i++) if (eq(call->method_name,names[i])) return !own_method(g,call->method_name,true);
    return false;
}
/* Whether working e out changes nothing and takes nothing: what was read before it is still the same after it. */
static bool still(CG *g,Expr *e) {
    if (!e) return true;
    switch (e->kind) {
    case EXPR_INT:case EXPR_FLOAT:case EXPR_BOOL:case EXPR_CHAR:case EXPR_STR:case EXPR_PATH:return true;
    case EXPR_IDENT:return !moved(g,e);
    case EXPR_UNARY:return !(e->op==TOK_AMP && e->is_mut_ref) && still(g,operand(e));
    case EXPR_BINARY:case EXPR_INDEX:return still(g,e->lhs) && still(g,e->rhs);
    case EXPR_CAST:return still(g,operand(e));
    case EXPR_MACRO_CALL:
        if (!eq(e->method_name,"format")) return false;
        for (int i=0;i<e->arg_count;i++) if (!still(g,e->args[i])) return false;
        return true;
    case EXPR_FIELD:return still(g,e->lhs?e->lhs:e->callee);
    case EXPR_METHOD_CALL:
        for (int i=0;i<e->arg_count;i++) if (!still(g,e->args[i])) return false;
        return looks_only(g,e) && still(g,e->lhs?e->lhs:e->callee?e->callee:e->rhs);
    default:return false;
    }
}
/* A value that is read soon. `quiet`: nothing that happens before that can change where it comes from, so it is read there. */
static void to_keep(CG *g,Value x,Expr *e) { if (x.passing) error(g,e?e->span:(Span){0},fmt(g,"type mismatch: a `%s` is kept here, and this is a part of a list, `&[%s]`",x.type,elem(g,behind_type(g,x.type)))); }
static Value read_as(CG *g,Expr *e,Text t,bool quiet,bool kept) {
    Value x=eval(g,e,t);
    if (!t || *t!='&') x=deref(g,x);
    /* What is taken is taken now: what comes after it may give the variable a new value. `kept`: it goes into a list, a tuple or a case. */
    if (!x.movable && (x.boxed || kept || (known(t) && *t!='&')) && in_reach(x) && one_only(g,x.type)) x.movable=true;
    if (x.movable && !quiet && !starts(x.code,"cl_t")) { Value v=tmp(g,x.type,x.code); v.given=x.given; zero(g,x); return v; }
    return x.movable || quiet?x:copy(g,x);
}
static Value reading(CG *g,Expr *e,Text t,bool quiet) { return read_as(g,e,t,quiet,false); }
static Value argument(CG *g,Expr *e,Text t) { return reading(g,e,t,false); }
/* The type that e is worked out as next to a t it is compared with: an `Option<String>` stays one next to an `Option<&String>`. */
static Text beside(CG *g,Text t,Expr *e) {
    Text is=option(t)?hint(g,e):NULL,in=is && option(is)?arg(g,t,0):NULL;
    if (!in || *in!='&') return t;
    return eq(arg(g,is,0),in+1)?is:!known(arg(g,is,0)) && (e->kind==EXPR_METHOD_CALL || e->kind==EXPR_CALL || e->kind==EXPR_IDENT) && !clack_some_or_none(e)?NULL:t;
}
static bool still_after(CG *g,Expr *e,int i) {
    while (++i<e->arg_count) if (!still(g,e->args[i])) return false;
    return true;
}
static bool in_a_box(CG *g,Expr *e);
/* The type of a value that is there once and goes into something whose type is not written, `vec![w.e]` or `(w.e, 2)`. */
static Text once_there(CG *g,Expr *e) {
    const TypeExpr *t=e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX)?e->known:NULL; while (t && t->kind==TY_INFER) t=t->inner;
    Text is=t && t->kind!=TY_REF && t->kind!=TY_DYN?type(g,(TypeExpr *)t):NULL;
    return known(is) && *is!='&' && one_only(g,is)?is:NULL;
}
/* A part of a vector, array or tuple whose type is not written: a reference stays one. Taking what it refers to would leave
 * the program changing a copy. Only a string behind a `&` is held as a string, which `join` and the like expect. */
static Value plain_part(CG *g,Expr *e,Text t) {  /* a value the library gives goes in as the plain one, as into a field or by `push` */
    if (!known(t)) { Text is=once_there(g,e); if (is) t=is; }
    Value x=read_as(g,e,t,false,!known(t)); to_keep(g,x,e);
    if (!x.given || known(t)) return x;
    x=unwrapped(g,x,e,false);
    return x.movable?x:copy(g,x);
}
static Value part(CG *g,Expr *e,Text t) {
    if (known(t) || !e) return plain_part(g,e,t);
    Text said=e->resolved_type;
    bool amp=e->kind==EXPR_UNARY && e->op==TOK_AMP,ref=amp || (said && *said=='&');
    bool shared=amp?!e->is_mut_ref:said && *said=='&' && strncmp(said,"&mut ",5);
    Value held={0}; if (e->kind==EXPR_IDENT && !e->names_item) held=lookup(g->vars,path(g,e));
    if (held.code && held.seen>1 && held.type && *held.type!='&' && managed(g,held.type) && !string(held.type)) return val(fmt(g,"&%s",held.type),fmt(g,"&%s",held.code));  /* `(items, 1)` of a name for what is behind a `&`: that reference, and not what it refers to */
    if (held.code) { ref=held.type && *held.type=='&'; shared|=held.looked; }
    else if (e->full) { ref=e->full->kind==TY_REF; shared=ref && !e->full->is_mut; }  /* the type checker may not have known */
    if (!ref || (shared && (eq(said,"&String") || eq(said,"&str")))) return plain_part(g,e,t);
    Value x=eval(g,e,"&_");
    if (shared && eq(x.type,"&String")) {
        bool views=x.views; x=deref(g,x);
        if (views && !x.fixed) { x=local(g,"String",x.code); x=tmp(g,"String",fmt(g,"clack_str_part(%s, 0, %s.len)",x.code,x.code)); x.views=true; return x; }  /* what is behind the pointer may be a text of its own */
    }
    return x.movable?x:copy(g,x);
}
static Text literal(CG *g,int64_t n,Text t) {
    if (wide(t)) return n<0 && g->minus?fmt(g,"((clack_i128)%s)",literal(g,n,"i64")):fmt(g,"((clack_%s)UINT64_C(%llu))",t,(unsigned long long)n);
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
static Text json_equal(CG *g,Value a,Value b);
static Value json_index(CG *g,Expr *e,Value x,Expr *store_rhs,TokenKind store_op);
/* Whether this is a type of serde_json. */
static bool serde_type(Item *it,Text name) { return it && eq(it->module,"serde_json") && eq(it->source_name,name); }
/* A map with nothing in it. One of JSON values keeps its keys in order, as serde_json::Map does. */
static Text empty_map(CG *g,Text of) {
    return fmt(g,serde_type(user_type(g,of),"Value")?"(ClackMap){.val_size = sizeof(%s), .sorted = true}":"clack_map_new(sizeof(%s))",storage(g,of));
}
/* Never compare padding or inactive union storage. */
static Text field_eq(CG *g,Expr *e,Text x,Text y,Text member,Text t) {
    if (empty(t)) return "true";
    Value a=val(t,fmt(g,"%s.%s",x,member)),b=val(t,fmt(g,"%s.%s",y,member));
    return binary(g,e,TOK_EQEQ,a,b,false).code;
}
static Text record_eq(CG *g,Expr *e,Text x,Text y,Item *it) {
    Text pred="true";
    if (it->on_eq) return fmt(g,"%s(&%s, &%s)",symbol(g,it->on_eq,it->name),x,y);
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
/* The first part that differs decides, as in Rust: r becomes -1, 0 or 1, and 2 where a NaN has no place. */
static void order(CG *g,Expr *e,Text t,Text x,Text y,Text r) {
    if (empty(t)) return;
    if (*t=='&' && !string(t)) { order(g,e,behind_type(g,t),behind_code(g,t,x),behind_code(g,t,y),r); return; }  /* what they refer to */
    if (string(t)) { line(g,"{ int c = clack_str_cmp(%s, %s); %s = c < 0 ? -1 : c > 0; }",x,y,r); return; }
    if (integer(t) || floating(t) || eq(t,"bool")) { line(g,"%s = %s < %s ? -1 : %s > %s ? 1 : %s == %s ? 0 : 2;",r,x,y,x,y,x,y); return; }
    if (option(t) || result(t)) {
        Text tag=option(t)?"is_some":"is_ok",f=option(t)?"val":"ok",v=arg(g,t,0);
        line(g,"%s = %s!!%s.%s - !!%s.%s%s;",r,option(t)?"":"-(",x,tag,y,tag,option(t)?"":")");
        line(g,"if (!%s && %s.%s) {",r,x,tag); g->indent++; order(g,e,v,fmt(g,"%s.%s",x,f),fmt(g,"%s.%s",y,f),r); g->indent--;
        if (result(t)) { line(g,"} else if (!%s) {",r); g->indent++; order(g,e,arg(g,t,1),fmt(g,"%s.err",x),fmt(g,"%s.err",y),r); g->indent--; }
        line(g,"}"); return;
    }
    if (generic(t,"Tuple")) {
        int n=0; line(g,"%s = 0;",r);
        for (;arg(g,t,n);n++) { line(g,"if (!%s) {",r); g->indent++; order(g,e,arg(g,t,n),fmt(g,"%s.f%d",x,n),fmt(g,"%s.f%d",y,n),r); g->indent--; line(g,"}"); }
        return;
    }
    if (is_arr(t)) {
        Text et=arg(g,t,0),i=fresh(g); int64_t n=arr_len(g,t); line(g,"%s = 0;",r);
        line(g,"for (size_t %s = 0; !%s && %s < (size_t)%lld; ++%s) {",i,r,i,(long long)n,i); g->indent++;
        order(g,e,et,fmt(g,"(%s).data[%s]",x,i),fmt(g,"(%s).data[%s]",y,i),r); g->indent--; line(g,"}"); return;
    }
    if (generic(t,"Vec")) {
        Text et=elem(g,t),ct=storage(g,et),i=fresh(g); line(g,"%s = 0;",r);
        line(g,"for (size_t %s = 0; !%s && %s < %s.len && %s < %s.len; ++%s) {",i,r,i,x,i,y,i); g->indent++;
        order(g,e,et,fmt(g,"((%s *)%s.data)[%s]",ct,x,i),fmt(g,"((%s *)%s.data)[%s]",ct,y,i),r); g->indent--; line(g,"}");
        line(g,"if (!%s) %s = %s.len < %s.len ? -1 : %s.len > %s.len;",r,r,x,y,x,y); return;
    }
    error(g,e->span,fmt(g,"%s has no order; does it lack #[derive(PartialOrd)]?",t));
}
static Value binary(CG *g,Expr *e,TokenKind op,Value a,Value b,bool wrap) {
    if (op>=TOK_EQEQ && op<=TOK_GE && a.type && b.type) {  /* two references in an option or a list: what they refer to is compared, not where it is */
        while (*a.type=='&' && !string(a.type)) a=behind(g,a);
        while (*b.type=='&' && !string(b.type)) b=behind(g,b);
    }
    Text t=a.type, x=a.code, y=b.code, sign=opstr(op);
    Text same=op==TOK_EQEQ || op==TOK_NEQ?json_equal(g,a,b):NULL;
    if (same) return val("bool",fmt(g,"%s%s",op==TOK_NEQ?"!":"",same));
    bool cmp=(op>=TOK_EQEQ && op<=TOK_GE);
    if (!sign) { error(g,e->span,"unsupported binary operator"); return unit(); }
    if (cmp && op!=TOK_EQEQ && op!=TOK_NEQ && (option(t) || result(t) || is_arr(t) || generic(t,"Vec") || generic(t,"Tuple") || user_type(g,t))) {
        Text r=fresh(g); line(g,"int %s = 0;",r); order(g,e,t,x,y,r);
        return val("bool",fmt(g,op==TOK_LT?"(%s == -1)":op==TOK_LE?"(%s <= 0)":op==TOK_GT?"(%s == 1)":"((unsigned)%s < 2)",r));
    }
    if (string(t)) {
        if (op==TOK_PLUS && a.movable) {  /* nobody else has the left one: the right one goes on its end */
            line(g,"clack_str_push_str(&%s, %s);",x,y);
            return a;
        }
        if (op==TOK_PLUS) return tmp(g,"String",fmt(g,"clack_str_concat(%s, %s)",x,y));
        if (op==TOK_EQEQ || op==TOK_NEQ) return val("bool",fmt(g,"%sclack_str_eq(%s, %s)",op==TOK_NEQ?"!":"",x,y));
        return val("bool",fmt(g,"(clack_str_cmp(%s, %s) %s 0)",x,y,sign));
    }
    if (eq(t,"Json")) return val("bool",fmt(g,"%sclack_json_eq(%s, %s)",op==TOK_NEQ?"!":"",x,y));
    if (cmp && (is_arr(t) || is_arr(b.type))) {
        bool la=is_arr(t),ra=is_arr(b.type);
        Text et=la?arg(g,t,0):arg(g,b.type,0),ct=storage(g,et),idx=fresh(g);
        Text ln=la?fmt(g,"((size_t)%lld)",(long long)arr_len(g,t)):fmt(g,"%s.len",x);
        Text rn=ra?fmt(g,"((size_t)%lld)",(long long)arr_len(g,b.type)):fmt(g,"%s.len",y);
        Value same=tmp(g,"bool",fmt(g,"%s == %s",ln,rn));
        line(g,"for (size_t %s = 0; %s && %s < %s; ++%s) {",idx,same.code,idx,ln,idx); g->indent++;
        Value lhs=val(et,la?fmt(g,"(%s).data[%s]",x,idx):fmt(g,"((%s *)%s.data)[%s]",ct,x,idx));
        Value rhs=val(et,ra?fmt(g,"(%s).data[%s]",y,idx):fmt(g,"((%s *)%s.data)[%s]",ct,y,idx));
        Value test=binary(g,e,TOK_EQEQ,lhs,rhs,false);
        line(g,"%s = %s;",same.code,test.code);
        g->indent--; line(g,"}");
        return val("bool",fmt(g,"%s%s",op==TOK_NEQ?"!":"",same.code));
    }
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
    if (cmp && generic(t,"Map")) {  /* the same keys, whatever their order, each with the same value */
        Text et=elem(g,t),ct=storage(g,et),i=fresh(g),l=fresh(g),r=fresh(g),v=fresh(g);
        line(g,"ClackMap *%s = &(ClackMap[]){%s}[0], *%s = &(ClackMap[]){%s}[0];",l,x,r,y);
        Value same=tmp(g,"bool",fmt(g,"%s->len == %s->len",l,r));
        line(g,"for (size_t %s = 0; %s && %s < %s->used; ++%s) if (clack_map_entry(%s, %s)->key.data) {",i,same.code,i,l,i,l,i); g->indent++;
        line(g,"%s *%s = clack_map_get_raw(%s, clack_map_entry(%s, %s)->key); %s = %s != NULL;",ct,v,r,l,i,same.code,v);
        line(g,"if (%s) {",same.code); g->indent++;
        Value one=binary(g,e,TOK_EQEQ,val(et,fmt(g,"(*CLACK_MAP_VAL(clack_map_entry(%s, %s), %s))",l,i,ct)),val(et,fmt(g,"(*%s)",v)),false);
        line(g,"%s = %s;",same.code,one.code);
        g->indent--; line(g,"}"); g->indent--; line(g,"}");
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
        Value same=tmp(g,"bool",fmt(g,"!%s.%s == !%s.%s",x,tag,y,tag));  /* only what is there is looked at */
        if (!empty(v)) {
            line(g,"if (%s && %s.%s) {",same.code,x,tag); g->indent++;
            Text w=opt && option(b.type)?arg(g,b.type,0):v;  /* the one may refer to what the other has */
            line(g,"%s = %s;",same.code,binary(g,e,TOK_EQEQ,val(v,fmt(g,"%s.%s",x,f)),val(empty(w)?v:w,fmt(g,"%s.%s",y,f)),false).code);
            g->indent--; line(g,"}");
        }
        Text et=opt?NULL:arg(g,t,1);
        if (et && !empty(et)) {
            line(g,"if (%s && !%s.%s) {",same.code,x,tag); g->indent++;
            line(g,"%s = %s;",same.code,binary(g,e,TOK_EQEQ,val(et,fmt(g,"%s.err",x)),val(et,fmt(g,"%s.err",y)),false).code);
            g->indent--; line(g,"}");
        }
        return val("bool",fmt(g,"%s%s",op==TOK_NEQ?"!":"",same.code));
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
        return val(t,fmt(g,"((%s)((%s)%s %s (%s)%s))",ct,wide(t)?"clack_u128":"uint64_t",x,sign,wide(t)?"clack_u128":"uint64_t",y));
    }
    if (shift) {
        bool sure=!wrap && proved(g,e,MIR_BINOP,op,t,NULL);
        if (!wrap && g->opt && g->opt->facts && !g->header) clack_facts_add_check(g->opt->facts, sure);
        if (bits==64 && !u && !wrap && !sure) return tmp(g,t,fmt(g,"clack_%s_i64(%s, %s, %s)",name,x,y,where));
        if (wrap) y=fmt(g,"((uint64_t)%s %% %d)",y,bits);
        else if (!sure) line(g,"clack_assert_cond((uint64_t)%s < %d, \"shift out of range\", %s);",y,bits,where);
        return val(t,fmt(g,"((%s)((%s)%s %s %s))",ct,u || op==TOK_SHL?wide(t)?"clack_u128":"uint64_t":wide(t)?"clack_i128":"int64_t",x,sign,y));
    }
    bool u32_div=false;
    bool bin_ok = proved(g,e,MIR_BINOP,op,t,&u32_div);
    if (g->opt && g->opt->facts && !g->header) clack_facts_add_check(g->opt->facts, bin_ok);
    if (bin_ok) {
        /* Small nonnegative division and remainder can vectorize even on
         * targets without a packed 64-bit multiply-high instruction. Widen
         * the result back to the Clack type before any further arithmetic. */
        Text as=wide(t)?ct:u32_div?"uint32_t":u?"uint64_t":"int64_t";
        return val(t,fmt(g,"((%s)((%s)(%s) %s (%s)(%s)))",ct,as,x,sign,as,y));
    }
    if (wide(t)) return tmp(g,t,fmt(g,"clack_%s_%s(%s, %s, %s)",name,t,x,y,where));
    Value r=tmp(g,u?"u64":"i64",fmt(g,"clack_%s_%s64(%s, %s, %s)",name,u?"u":"i",x,y,where));
    if (bits<64) {
        Text check=u?fmt(g,"%s <= UINT%d_MAX",r.code,bits):fmt(g,"%s >= INT%d_MIN && %s <= INT%d_MAX",r.code,bits,r.code,bits);
        line(g,"clack_assert_cond(%s, \"integer overflow in %s %s\", %s);",check,t,name,where);
    }
    return eq(t,r.type)?r:val(t,fmt(g,"((%s)(%s))",ct,r.code));  /* that it fits was checked just now */
}
/* Which of two values comes first: C code for an int below 0, 0 or above it, and 2 where one is a NaN. Parts are looked at in order until two differ. */
static Text three_way(CG *g,Expr *e,Value a,Value b);
static void next_part(CG *g,Expr *e,Text into,Text x,Text y,Text member,Text t) {
    if (empty(t)) return;
    line(g,"if (!%s) {",into); g->indent++; Drop *mark=g->drops;
    Text c=three_way(g,e,val(t,fmt(g,"%s.%s",x,member)),val(t,fmt(g,"%s.%s",y,member)));
    line(g,"%s = %s;",into,c); leave(g,mark); g->indent--; line(g,"}");
}
static Text three_way(CG *g,Expr *e,Value a,Value b) {
    a=deref(g,a); b=deref(g,b); Text t=a.type,x=a.code,y=b.code;
    if (!eq(t,b.type)) {
        settle(g,t,b.type);
        if ((integer(t) || floating(t)) && (open_itself(t) || open_itself(b.type) || eq(e->resolved_type,"_"))) {}
        else error(g,e->span,fmt(g,"type mismatch: expected %s, found %s",t,b.type));
    }
    if (empty(t)) return "0";
    if (string(t)) return fmt(g,"clack_str_cmp(%s, %s)",x,y);
    if (floating(t)) return fmt(g,"(%s < %s ? -1 : %s > %s ? 1 : %s == %s ? 0 : 2)",x,y,x,y,x,y);
    if (integer(t) || eq(t,"bool")) return fmt(g,"((%s > %s) - (%s < %s))",x,y,x,y);
    Item *it=user_type(g,t),*own=it && it->on_order?it->on_order:method(g,t,"cmp");
    if (own && own->body) { g->calls=true; bool ref=own->param_count>1 && own->params[1].type && own->params[1].type->kind==TY_REF; return fmt(g,"(%s(%s(%s), %s(%s)).tag - 1)",symbol(g,own,t),own->params[0].self_ref?"&":"",x,ref?"&":"",y); }
    if (++g->eq_depth>64) { error(g,e->span,"a type that holds itself needs a `cmp` of its own"); --g->eq_depth; return "0"; }
    Text c=local(g,"i32","0").code; line(g,"(void)%s;",c);
    if (is_arr(t)) {
        Text et=arg(g,t,0),i=fresh(g); int64_t n=arr_len(g,t);
        line(g,"for (size_t %s = 0; !%s && %s < (size_t)%lld; ++%s) {",i,c,i,(long long)n,i); g->indent++; Drop *mark=g->drops;
        Text one=three_way(g,e,val(et,fmt(g,"(%s).data[%s]",x,i)),val(et,fmt(g,"(%s).data[%s]",y,i)));
        line(g,"%s = %s;",c,one); leave(g,mark); g->indent--; line(g,"}");
    } else if (generic(t,"Vec")) {
        Text et=elem(g,t),ct=storage(g,et),i=fresh(g);
        line(g,"for (size_t %s = 0; !%s && %s < %s.len && %s < %s.len; ++%s) {",i,c,i,x,i,y,i); g->indent++; Drop *mark=g->drops;
        Text one=three_way(g,e,val(et,fmt(g,"((%s *)%s.data)[%s]",ct,x,i)),val(et,fmt(g,"((%s *)%s.data)[%s]",ct,y,i)));
        line(g,"%s = %s;",c,one); leave(g,mark); g->indent--; line(g,"}");
        line(g,"if (!%s) %s = (%s.len > %s.len) - (%s.len < %s.len);",c,c,x,y,x,y);
    } else if (generic(t,"Tuple")) { for (int i=0;arg(g,t,i);i++) next_part(g,e,c,x,y,fmt(g,"f%d",i),arg(g,t,i)); }
    else if (option(t)) {
        line(g,"%s = !!%s.is_some - !!%s.is_some;",c,x,y); line(g,"if (%s.is_some) {",x); g->indent++;
        next_part(g,e,c,x,y,"val",arg(g,t,0)); g->indent--; line(g,"}");
    } else if (it && it->kind==ITEM_STRUCT) { for (int i=0;i<it->field_count;i++) if (!it->fields[i].is_ghost) next_part(g,e,c,x,y,ident(g,it->fields[i].name),type(g,it->fields[i].type)); }
    else if (it && it->kind==ITEM_ENUM) {
        Text a=number_of(g,it,x),b=number_of(g,it,y);
        line(g,"%s = (%s > %s) - (%s < %s);",c,a,b,a,b); line(g,"if (!%s) switch (%s.tag) {",c,x); g->indent++;
        for (int i=0;i<it->variant_count;i++) {
            EnumVariant *v=&it->variants[i]; if (!v->tuple_count && !v->struct_field_count) continue;
            line(g,"case %d: {",i); g->indent++; Text prefix=fmt(g,"u.%s",ident(g,v->name));
            for (int j=0;j<v->tuple_count;j++) next_part(g,e,c,x,y,fmt(g,"%s.f%d",prefix,j),type(g,v->tuple_types[j]));
            for (int j=0;j<v->struct_field_count;j++) if (!v->struct_fields[j].is_ghost) next_part(g,e,c,x,y,fmt(g,"%s.%s",prefix,ident(g,v->struct_fields[j].name)),type(g,v->struct_fields[j].type));
            line(g,"break;"); g->indent--; line(g,"}");
        }
        line(g,"default: break;"); g->indent--; line(g,"}");
    } else error(g,e->span,fmt(g,"%s has no order",t));
    --g->eq_depth; return c;
}
/* The value that `Default` gives. */
/* The room a type takes: an array is its elements, though it is kept as a list. */
static bool in_c_form(CG *g,TypeExpr *of,Text b,Text code,bool back,size_t base,size_t *size,size_t *align,bool *arrays);
static bool with_array(CG *g,Item *it,int depth);
static Text c_size(CG *g,TypeExpr *t) {
    size_t size,align; bool arrays=false;
    if (t && t->kind==TY_NAMED && with_array(g,user_type(g,type(g,t)),0) && in_c_form(g,t,NULL,NULL,false,0,&size,&align,&arrays)) return fmt(g,"(size_t)%zu",size);
    if (t && t->kind==TY_NAMED && with_array(g,user_type(g,type(g,t)),0)) error(g,t->span,"the size of a type with an array of this kind in it is not worked out here");
    if (t && t->kind==TY_ARRAY) return fmt(g,"((size_t)%lld * %s)",(long long)t->array_len,c_size(g,t->inner));
    return fmt(g,"sizeof(%s)",storage(g,type(g,t)));
}
/* All zeros, as `mem::zeroed()` gives it: of numbers, `bool`, raw pointers, and structs and arrays of them. */
static Value zeros(CG *g,Expr *e,TypeExpr *of) {
    Text t=type(g,of);
    if (of && of->kind==TY_ARRAY) {
        if (is_arr(t)) return tmp(g,t,NULL);
        Value v=tmp(g,t,fmt(g,"clack_vec_with_cap(sizeof(%s), %lld)",storage(g,elem(g,t)),(long long)of->array_len)),one=zeros(g,e,of->inner);
        if (managed(g,one.type)) { error(g,e->span,"zeros of an array of arrays are not here yet"); return v; }
        Text i=fresh(g); line(g,"for (size_t %s = 0; %s < %s; ++%s) ((unsigned char *)%s.data)[%s] = 0;",i,i,c_size(g,of),i,v.code,i); line(g,"%s.len = %lld;",v.code,(long long)of->array_len);
        return v;
    }
    if (!t || !known(t) || empty(t)) { error(g,e->span,"the type that is to be all zeros is not known here"); return unit(); }
    if (integer(t) || floating(t) || eq(t,"bool") || eq(t,"char") || option(t)) return option(t)?tmp(g,t,NULL):val(t,eq(t,"bool")?"false":"0");
    Item *it=user_type(g,t);
    if (!it || it->kind!=ITEM_STRUCT || method(g,t,"drop") || (it->span.file_id>=0 && starts(file(g,it->span),"clack/"))) { error(g,e->span,fmt(g,"zeros are no value of %s",t)); return unit(); }
    Value x=tmp(g,t,NULL);
    for (int i=0;i<it->field_count;i++) if (!it->fields[i].is_ghost) {
        Value part=zeros(g,e,it->fields[i].type);
        if (!empty(part.type)) line(g,"%s.%s = %s;",x.code,ident(g,it->fields[i].name),transfer(g,part).code);
    }
    return x;
}
/* `&[]` and the default of a `&[T]`: a list with nothing in it that is there as long as the program runs. */
static Text no_list(CG *g,Text t) { Text n=fresh(g); line(g,"static const ClackVec %s = {NULL, 0, 0, sizeof(%s)};",n,storage(g,elem(g,t))); return fmt(g,"((ClackVec *)(uintptr_t)&%s)",n); }
static Value default_of(CG *g,Expr *e,Text t) {
    if (a_slice(t)) return val(t,fmt(g,"(*%s)",no_list(g,behind_type(g,t))));
    if (t && *t=='&' && t[1]!='&' && generic(t+1,"Vec")) return val(t,no_list(g,t+1));
    if (!t || !known(t) || empty(t)) return t && empty(t)?unit():val(open_type(g,e,60,"i64"),"0");
    if (open_itself(t)) return val(t,"0");
    if (string(t)) return tmp(g,"String","CLACK_STR(\"\", 0)");
    if (is_arr(t)) return tmp(g,t,NULL);
    if (integer(t) || floating(t) || eq(t,"bool") || option(t)) return option(t)?tmp(g,t,NULL):val(t,eq(t,"bool")?"false":"0");
    if (generic(t,"Vec") || generic(t,"Map")) return tmp(g,t,fmt(g,"clack_%s_new(sizeof(%s))",generic(t,"Map")?"map":"vec",storage(g,elem(g,t))));
    Item *own=method(g,t,"default"),*it=user_type(g,t);
    if (own && own->body && !own->param_count) { g->calls=true; return tmp(g,t,fmt(g,"%s()",symbol(g,own,t))); }
    if (generic(t,"Tuple") || (it && it->kind==ITEM_STRUCT)) {
        Value x=tmp(g,t,NULL);
        for (int i=0;it?i<it->field_count:arg(g,t,i)!=NULL;i++) if (!it || !it->fields[i].is_ghost) {
            Value part=default_of(g,e,it?type(g,it->fields[i].type):arg(g,t,i));
            if (!empty(part.type)) line(g,"%s.%s = %s;",x.code,it?ident(g,it->fields[i].name):fmt(g,"f%d",i),transfer(g,part).code);
        }
        return x;
    }
    error(g,e->span,fmt(g,"%s has no default value",t)); return unit();
}
static Value order_method(CG *g,Value a,Text n,Expr *other) {
    static const struct { Text name,test; } is[]={{"%is_lt","< 1"},{"%is_le","<= 1"},{"%is_gt","> 1"},{"%is_ge",">= 1"},{"%is_eq","== 1"},{"%is_ne","!= 1"}};
    Text ct=ctype(g,"Ordering");
    for (int i=0;i<6;i++) if (eq(n,is[i].name)) return val("bool",fmt(g,"(%s.tag %s)",a.code,is[i].test));
    if (eq(n,"%reverse")) return val("Ordering",fmt(g,"((%s){.tag = 2 - %s.tag})",ct,a.code));
    a=copy(g,a); Value b=deref(g,expr(g,other,"Ordering"));
    return local(g,"Ordering",fmt(g,"%s.tag == 1 ? %s : %s",a.code,b.code,a.code));
}
/* What closures.c writes that no program can: `%cmp(&a, &b)` and the like. */
static Value own_call(CG *g,Expr *e,Text n,Text want) {
    if (eq(n,"%default")) return default_of(g,e,want);
    Value a=deref(g,expr(g,e->args[0],NULL));
    if (starts(n,"%is_") || eq(n,"%reverse") || eq(n,"%then")) return order_method(g,a,n,e->arg_count>1?e->args[1]:NULL);
    if (!still(g,e->args[1]) && !a.movable) a=copy(g,a);
    Value b=deref(g,expr(g,e->args[1],a.type)); bool some=eq(n,"%partial_cmp");
    if (eq(n,"%total_cmp")) return local(g,"Ordering",fmt(g,"{.tag = clack_total_cmp(%s, %s) + 1}",a.code,b.code));
    Text c=local(g,"i32",three_way(g,e,a,b)).code;
    if (some) return local(g,"Option<Ordering>",fmt(g,"{.is_some = %s != 2, .val = {.tag = (%s > 0) - (%s < 0) + 1}}",c,c,c));
    return local(g,"Ordering",fmt(g,"{.tag = (%s > 0) - (%s < 0) + 1}",c,c));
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
    struct Lend *lent=g->lends,*from=g->lends_from; g->lends_from=lent; struct Read *reads=g->reads;
    g->out=&unused; g->diags=NULL;
    Text t=expr(g,e,NULL).type;
    g->reads=reads; g->out=out; g->drops=drops; g->diags=diags; g->failed=failed;
    sb_free(&unused);
    g->lends=lent; g->lends_from=from;
    return t;
}
static Text held_by(CG *g,Expr *e) {
    while (e && (e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || e->kind==EXPR_UNARY)) e=e->kind==EXPR_UNARY?operand(e):e->lhs?e->lhs:e->callee;
    Text code=e && e->kind==EXPR_IDENT?lookup(g->vars,path(g,e)).code:NULL;
    return code?code:"?";
}
static Value assign(CG *g,Expr *e) {
    TokenKind op=TOK_EQ;
    switch (e->op) {
    case TOK_PLUSEQ:op=TOK_PLUS;break; case TOK_MINUSEQ:op=TOK_MINUS;break;
    case TOK_STAREQ:op=TOK_STAR;break; case TOK_SLASHEQ:op=TOK_SLASH;break;
    case TOK_PERCENTEQ:op=TOK_PERCENT;break; case TOK_AMPEQ:op=TOK_AMP;break;
    case TOK_PIPEEQ:op=TOK_PIPE;break; case TOK_CARETEQ:op=TOK_CARET;break;
    case TOK_SHLEQ:op=TOK_SHL;break; case TOK_SHREQ:op=TOK_SHR;break;
    default:break;
    }
    /* Direct single-level x[i] = rhs evaluates index before RHS and re-checks bounds after RHS.
     * Any deeper projected store through an index (v[i].f = rhs, v[i][j] = rhs, m[k].f = rhs)
     * evaluates RHS first so all container bounds checks & Map lookups see post-RHS storage. */
    for (struct Tally *t=g->tallies;t;t=t->next) if (t->add==e) { line(g,"%s++;",t->count); return unit(); }
    if (e->lhs->kind==EXPR_INDEX && !has_index_in_place(e->lhs->lhs))
        return index_expr(g,e->lhs,e->rhs,op);
    if (has_index_in_place(e->lhs)) {
        Text into=type_of(g,e->lhs);  /* a number is written as what it goes into */
        Value rhs_pre=reading(g,e->rhs,integer(into) || floating(into)?into:NULL,floating(into) && still(g,e->rhs));  /* in one step with what is done to the place */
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
            b=val(a.type,option(a.type)?fmt(g,"((%s)%s)",ctype(g,a.type),some_form(g,a.type,b.code)):fmt(g,"((%s){.is_ok = true, .ok = %s})",ctype(g,a.type),b.code));
        } else b=transfer(g,b);
        drop(g,a);
        line(g,"%s = %s;",a.code,b.code);
        return unit();
    }
    if ((op==TOK_PLUS || op==TOK_MINUS) && g->sure && e->lhs->kind==EXPR_IDENT && e->rhs->kind==EXPR_INT && e->rhs->int_val==1 && (eq(a.type,"usize") || eq(a.type,"u64") || eq(a.type,"i64")))
        for (struct Sure *s=g->sure;s;s=s->next) {
            if (op==TOK_PLUS && s->counts>0 && eq(s->index,path(g,e->lhs))) { line(g,"++%s;",a.code); return unit(); }
            if (op==TOK_MINUS && s->counts<0 && uns(a.type) && eq(s->index,path(g,e->lhs))) { line(g,"--%s;",a.code); return unit(); }
        }
    lent_to(g,NULL);
    Value b=eval(g,e->rhs,a.type); to_keep(g,b,e->rhs);
    lent_to(g,a.type && points(g,a.type)?held_by(g,e->lhs):NULL);
    if (op!=TOK_EQ && floating(a.type) && g->loops && e->rhs->kind==EXPR_BINARY) b=local(g,b.type,b.code);  /* a sum over a loop waits for its last step only, not for a product as well */
    if (a.given && !b.given && op==TOK_EQ) error(g,e->span,fmt(g,"type mismatch: expected &%s, found %s",arg(g,a.type+strspn(a.type,"&"),0),b.type));
    if (op!=TOK_EQ) b=binary(g,e,op,a,b,false);
    b=transfer(g,b);
    drop(g,a);
    line(g,"%s = %s;",a.code,b.code);
    return unit();
}

/* The table records the Clack signature and the calling convention for APIs
 * whose C ABI uses out-parameters. Adapter code stays at the call site. */
typedef enum { DIRECT, READ_OUT, WRITE_OUT, ENV_OUT, PAIR_OUT, PARSE_OUT, FLAG_OUT, BYTES, RUN, RUN_TIMEOUT, SPAWN, MATH, MATH_BOOL, EXIT_PROC, SERDE, TASK } Abi;
typedef struct { Text name, symbol, ret; Abi abi; } Builtin;
static Value task_library(CG *g,Expr *e,const Builtin *b,Text expected);
static void emit_once(CG *g,Item *fn,Text owner);
#define RT(mod,fn,t) {#mod "::" #fn,"clack_" #mod "_" #fn,t,DIRECT}
#define MATH_FN(fn) {"math::" #fn,#fn,"f64",MATH}
#define MATH_PRED(fn) {"math::" #fn,#fn,"bool",MATH_BOOL}
#define FS_WRITE(fn,rt) {"fs::" #fn,"clack_fs_" #rt,"Result<(),String>",WRITE_OUT}
static const Builtin builtins[]={
    RT(io,read_stdin,"String"),RT(io,print,"()"),RT(io,println,"()"),RT(io,eprintln,"()"),
    RT(io,eprint,"()"),RT(io,flush,"()"),RT(io,is_tty,"bool"),RT(io,stdout_is_tty,"bool"),RT(io,stderr_is_tty,"bool"),
    {"io::read_line","clack_io_read_line","Option<String>",ENV_OUT},
    {"fs::read_to_string","clack_fs_read_to_string","Result<String,String>",READ_OUT},
    {"fs::read_bytes","clack_fs_read_bytes","Result<Vec<u8>,String>",READ_OUT},
    {"fs::read_range","clack_fs_read_range","Result<Vec<u8>,String>",READ_OUT},
    FS_WRITE(write,write_str),FS_WRITE(write_str,write_str),FS_WRITE(write_atomic,write_atomic),FS_WRITE(replace_once,replace_once),FS_WRITE(append,append_str),FS_WRITE(append_str,append_str),
    FS_WRITE(create_dir_all,create_dir_all),FS_WRITE(remove_file,remove_file),FS_WRITE(remove_dir_all,remove_dir_all),
    FS_WRITE(copy,copy_file),FS_WRITE(rename,rename),
    RT(fs,exists,"bool"),RT(fs,is_file,"bool"),RT(fs,is_dir,"bool"),RT(fs,is_symlink,"bool"),RT(fs,file_size,"i64"),RT(fs,canonicalize,"String"),
    RT(fs,mmap_open,"i64"),RT(fs,mmap_len,"i64"),RT(fs,mmap_read_bytes,"Vec<u8>"),
    RT(fs,mmap_read_f32,"Vec<f32>"),RT(fs,mmap_read_f16_as_f32,"Vec<f32>"),RT(fs,mmap_read_bf16_as_f32,"Vec<f32>"),
    RT(fs,mmap_advise,"bool"),RT(fs,mmap_lock,"bool"),RT(fs,mmap_close,"()"),
    {"fs::read_dir","clack_fs_read_dir","Result<Vec<String>,String>",FLAG_OUT},
    {"fs::read_dir_names","clack_fs_read_dir","Result<Vec<String>,String>",FLAG_OUT},
    {"fs::walk","clack_fs_walk","Result<Vec<String>,String>",READ_OUT},
    RT(path,join,"String"),RT(path,parent,"String"),RT(path,file_name,"String"),RT(path,extension,"String"),RT(path,stem,"String"),
    RT(env,args,"Vec<String>"),RT(env,set_var,"()"),RT(env,current_dir,"String"),RT(env,home_dir,"String"),
    RT(env,temp_dir,"String"),RT(env,os,"String"),RT(env,arch,"String"),
    {"env::var","clack_env_var","Option<String>",ENV_OUT},
    {"process::run","clack_proc_run","ClackCmdOutput",RUN}, {"process::shell","clack_proc_shell","i64",DIRECT},
    {"process::sh","clack_proc_sh","ClackCmdOutput",DIRECT},
    {"process::exit","exit","()",EXIT_PROC},
    {"process::run_timeout","clack_proc_run_timeout","ClackCmdOutput",RUN_TIMEOUT},
    {"process::run_timeout_stdin","clack_proc_run_timeout_stdin","ClackCmdOutput",RUN_TIMEOUT},
    {"process::run_batch","clack_proc_run_batch","String",DIRECT},
    {"process::pipe_spawn","clack_proc_pipe_spawn","i64",RUN},
    {"process::pipe_write","clack_proc_pipe_write","bool",DIRECT},
    {"process::pipe_read_line","clack_proc_pipe_read_line","Option<String>",ENV_OUT},
    {"process::pipe_close_stdin","clack_proc_pipe_close_stdin","()",DIRECT},
    {"process::pipe_wait","clack_proc_pipe_wait","i64",DIRECT},
    {"process::pipe_kill","clack_proc_pipe_kill","()",DIRECT},
    RT(term,raw_enter,"bool"),RT(term,raw_exit,"()"),RT(term,cols,"i64"),RT(term,rows,"i64"),RT(term,read_key,"String"),
    {"task::spawn","clack_task_spawn","_",TASK},{"task::spawn_blocking","clack_task_spawn","_",TASK},
    {"task::join","clack_task_join","_",TASK},{"task::__await","clack_task_join","_",TASK},{"task::__output","clack_task_output","_",TASK},{"task::__part","clack_task_output","_",TASK},
    {"task::abort","clack_task_abort","()",TASK},{"task::is_finished","clack_task_is_finished","bool",TASK},
    {"task::timeout","clack_task_deadline_push","_",TASK},
    {"task::mpsc::channel","clack_sync_open","_",TASK},{"task::mpsc::unbounded_channel","clack_sync_open","_",TASK},
    {"task::oneshot::channel","clack_sync_open","_",TASK},{"task::broadcast::channel","clack_sync_open","_",TASK},
    {"task::watch::channel","clack_sync_open","_",TASK},{"task::Semaphore::new","clack_sync_open","Semaphore",TASK},
    {"task::Semaphore::const_new","clack_sync_static","Semaphore",TASK},
    {"task::__deadline_push","clack_task_deadline_push","()",DIRECT},{"task::__deadline_pop","clack_task_deadline_pop","bool",DIRECT},
    {"task::__select_begin","clack_task_select_begin","()",DIRECT},{"task::__select_wait","clack_task_select_wait","i64",DIRECT},
    RT(http,send,"ClackHttpResponse"),
    RT(http,request,"ClackHttpResponse"),RT(http,get,"ClackHttpResponse"),RT(http,post_json,"ClackHttpResponse"),
    RT(http,sse_open,"i64"),RT(http,sse_status,"i64"),RT(http,sse_headers,"String"),RT(http,sse_error,"String"),RT(http,sse_close,"()"),
    {"http::sse_next","clack_http_sse_next","Option<String>",ENV_OUT},
    {"http::sse_next_event","clack_http_sse_next_event","Option<Tuple<String,String>>",PAIR_OUT},
    {"http::sse_next_data","clack_http_sse_next_data","Option<String>",ENV_OUT},
    RT(net,tcp_connect,"i64"),RT(net,tcp_listen,"i64"),RT(net,tcp_accept,"i64"),RT(net,unix_connect,"i64"),
    RT(net,unix_listen,"i64"),RT(net,read,"String"),RT(net,write,"i64"),RT(net,close,"()"),
    {"thread::spawn","clack_thread_spawn","i64",SPAWN},RT(thread,join,"i64"),
    RT(thread,available_parallelism,"i64"),RT(thread,set_affinity,"bool"),
    {"sync::mutex_new","clack_mutex_new","i64",DIRECT},{"sync::mutex_lock","clack_mutex_lock","()",DIRECT},
    {"sync::mutex_unlock","clack_mutex_unlock","()",DIRECT},{"sync::mutex_drop","clack_mutex_drop","()",DIRECT},
    {"sync::channel_new","clack_chan_new","i64",DIRECT},{"sync::channel_send","clack_chan_send","bool",DIRECT},
    {"sync::channel_recv","clack_chan_recv","Option<String>",ENV_OUT},
    {"sync::channel_try_recv","clack_chan_try_recv","Option<String>",ENV_OUT},
    {"sync::channel_recv_timeout","clack_chan_recv_timeout","Option<String>",ENV_OUT},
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
    RT(gpu,available,"bool"),RT(gpu,device_name,"String"),RT(gpu,why_not,"String"),
    RT(gpu,last_device,"String"),RT(gpu,last_error,"String"),
    RT(gpu,matmul_f32,"Vec<f32>"),
    {"gpu::matmul_f32_on","clack_gpu_matmul_f32_on","Result<Vec<f32>,String>",READ_OUT},
    RT(gpu,buf_new,"i64"),RT(gpu,buf_from_f32,"i64"),RT(gpu,buf_from_bytes,"i64"),RT(gpu,buf_len,"i64"),
    RT(gpu,buf_read_f32,"Vec<f32>"),RT(gpu,buf_write_f32,"bool"),
    RT(gpu,buf_read_bytes,"Vec<u8>"),RT(gpu,buf_write_bytes,"bool"),RT(gpu,buf_free,"()"),
    RT(gpu,matmul_buf_f32,"bool"),
    RT(gpu,kernel_compile,"i64"),RT(gpu,kernel_dispatch,"bool"),RT(gpu,kernel_dispatch_2d,"bool"),RT(gpu,kernel_free,"()"),
    {"json::parse","clack_json_parse","Result<Json,String>",PARSE_OUT},
    RT(json,stringify,"String"),RT(json,stringify_pretty,"String"),RT(json,stringify_canonical,"String"),
    {"serde_json::from_str","","Result<_,_>",SERDE},{"serde_json::from_slice","","Result<_,_>",SERDE},{"serde_json::from_value","","Result<_,_>",SERDE},
    {"serde_json::to_string","","Result<String,_>",SERDE},{"serde_json::to_string_pretty","","Result<String,_>",SERDE},
    {"serde_json::to_vec","","Result<Vec<u8>,_>",SERDE},{"serde_json::to_vec_pretty","","Result<Vec<u8>,_>",SERDE},{"serde_json::to_value","","Result<_,_>",SERDE},
    {"serde_json::object__","","_",SERDE},{"serde_json::put__","","_",SERDE},{"serde_json::part__","","_",SERDE},{"serde_json::begin__","","_",SERDE},{"serde_json::end__","","_",SERDE},{"serde_json::read__","","_",SERDE},{"serde_json::array__","","_",SERDE},{"serde_json::value__","","_",SERDE},{"serde_json::null__","","_",SERDE},{"serde_json::taken__","","_",SERDE},{"serde_json::pointer","","_",SERDE},{"serde_json::pointer_mut","","_",SERDE},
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
    RT(regex,is_match,"bool"),RT(regex,replace_all,"String"),RT(regex,find_all,"Vec<String>"),
    {"regex::find","clack_regex_find","Option<String>",ENV_OUT},{"regex::captures","clack_regex_captures","Option<Vec<String>>",ENV_OUT},
    {"unicode::nfc","clack_str_nfc","String",DIRECT},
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
/* By its whole name, and by what comes after the first `::` where that has another one in it; the first of a name in the list counts. */
static const Builtin *builtin(Text n) {
    enum { SLOTS=4096 };
    static struct { Text name; const Builtin *b; } slot[SLOTS]; static bool filled;
#define AT(at,s) uint32_t h_=2166136261u; for (Text c_=(s);*c_;c_++) h_=(h_^(uint8_t)*c_)*16777619u; int at=(int)((h_^h_>>15)&(SLOTS-1)); while (slot[at].name && !eq(slot[at].name,(s))) at=(at+1)&(SLOTS-1)
    if (!filled) {
        _Static_assert(4*(sizeof(builtins)/sizeof(*builtins))<SLOTS,"more room for the names of the library");
        filled=true;
        for (const Builtin *b=builtins;b->name;b++) for (int k=0;k<2;k++) {
            Text of=b->name; if (k) { of=strstr(of,"::"); if (!of || !strstr(of+=2,"::")) continue; }
            AT(at,of); if (!slot[at].name) { slot[at].name=of; slot[at].b=b; }
        }
    }
    if (!n) return NULL;
    if (starts(n,"std::")) n+=5;
    AT(at,n); return slot[at].b;
#undef AT
}
/* How many arguments every method and every function of the library takes, by the type or the module it belongs to: `name:n`, or `name:least-most`.
 * The checks before code generation ask here, too, and tests/trust/test_library_args.sh goes through all of it. */
static const struct { Text of,take; } library_takes[]={
    {"String","len:0 is_empty:0 as_str:0 as_bytes:0 bytes:0 parse_i64:0 parse_f64:0 parse_f32:0 to_string:0 clone:0 trim:0 trim_start:0 trim_end:0 to_lower:0 to_upper:0 "
        "to_lowercase:0 to_uppercase:0 lines:0 nfc:0 find:1 rfind:1 contains:1 starts_with:1 ends_with:1 eq:1 split:1 concat:1 push:1 "
        "push_str:1 write_fmt:1 replace:2 slice:1-2 chars:0 clear:0 to_owned:0"},
    {"Vec","len:0 is_empty:0 iter:0 iter_mut:0 into_iter:0 clone:0 clear:0 pop:0 first:0 last:0 get:1 push:1 join:1 insert:2 set:2 "
        "capacity:0 sort:0 sort_unstable:0 reverse:0 contains:1 truncate:1 reserve:1 remove:1 swap_remove:1 extend:1 append:1 swap:2 resize:2 concat:0 slice:1-2 alias__:0 forget__:0"},
    {"Map","len:0 is_empty:0 iter:0 iter_mut:0 into_iter:0 clone:0 clear:0 keys:0 get:1 contains:1 contains_key:1 has:1 remove:1 insert:2 "
        "set:2"},
    {"Option","is_some:0 is_none:0 is_ok:0 is_err:0 unwrap:0 unwrap_err:0 clone:0 to_string:0 expect:1 unwrap_or:1"},
    {"Result","is_some:0 is_none:0 is_ok:0 is_err:0 unwrap:0 unwrap_err:0 clone:0 to_string:0 expect:1 unwrap_or:1"},
    {"Json","len:0 clone:0 to_string:0 is_null:0 is_bool:0 is_int:0 is_float:0 is_str:0 is_array:0 is_object:0 as_bool:0 as_i64:0 as_f64:0 "
        "as_str:0 as_string:0 stringify:0 stringify_pretty:0 stringify_canonical:0 is_some:0 is_none:0 is_ok:0 is_err:0 unwrap:0 "
        "unwrap_err:0 expect:1 unwrap_or:1 keys:0 get:1 at:1 array_get:1 object_get:1 has:1 remove:1 push:1 eq:1 set:2"},
    {"number","clone:0 to_string:0 wrapping_neg:0 wrapping_add:1 wrapping_sub:1 wrapping_mul:1 wrapping_div:1 wrapping_rem:1 wrapping_shl:1 "
        "wrapping_shr:1 abs:0 min:1 max:1 clamp:2 pow:1"},
    {"float","clone:0 to_string:0 abs:0 sqrt:0 cbrt:0 floor:0 ceil:0 round:0 trunc:0 sin:0 cos:0 tan:0 asin:0 acos:0 atan:0 sinh:0 cosh:0 "
        "tanh:0 exp:0 exp2:0 ln:0 log2:0 log10:0 is_nan:0 is_finite:0 is_infinite:0 min:1 max:1 powi:1 powf:1 atan2:1 hypot:1 copysign:1 "
        "clamp:2 mul_add:2"},
    {"io::","read_stdin:0 print:1 println:1 eprintln:1 eprint:1 flush:0 is_tty:0 read_line:0 stdout_is_tty:0 stderr_is_tty:0"},
    {"fs::","read_to_string:1 read_bytes:1 read_range:3 write:2 write_str:2 write_atomic:2 replace_once:3 append:2 append_str:2 create_dir_all:1 remove_file:1 "
        "remove_dir_all:1 copy:2 rename:2 exists:1 is_file:1 is_dir:1 is_symlink:1 file_size:1 canonicalize:1 mmap_open:1 mmap_len:1 "
        "mmap_read_bytes:3 mmap_read_f32:3 mmap_read_f16_as_f32:3 mmap_read_bf16_as_f32:3 mmap_advise:2 mmap_lock:1 mmap_close:1 "
        "read_dir:1 read_dir_names:1 walk:1"},
    {"path::","join:2 parent:1 file_name:1 extension:1 stem:1"},
    {"env::","args:0 set_var:2 current_dir:0 home_dir:0 temp_dir:0 os:0 arch:0 var:1"},
    {"process::","run:1-3 shell:1 sh:1 exit:1 run_timeout:4 run_timeout_stdin:5 run_batch:2 pipe_spawn:1-3 pipe_write:2 pipe_read_line:2 pipe_close_stdin:1 pipe_wait:1 "
        "pipe_kill:1"},
    {"term::","raw_enter:0 raw_exit:0 cols:0 rows:0 read_key:1"},
    {"http::","send:5 request:5 get:1 post_json:3 sse_open:5 sse_status:1 sse_headers:1 sse_error:1 sse_close:1 sse_next:1 sse_next_event:1 sse_next_data:1"},
    {"task::","spawn:1 spawn_blocking:1 join:1 abort:1 is_finished:1 timeout:2 __deadline_push:1 __deadline_pop:0 __await:1 __output:1 __part:1 __select_begin:1 __select_wait:0"},
    {"task::mpsc::","channel:1 unbounded_channel:0"},{"task::oneshot::","channel:0"},{"task::broadcast::","channel:1"},{"task::watch::","channel:1"},
    {"task::Semaphore::","new:1 const_new:1"},
    {"net::","tcp_connect:3 tcp_listen:2 tcp_accept:1 unix_connect:1 unix_listen:1 read:2 write:2 close:1"},
    {"thread::","spawn:2 join:1 available_parallelism:0 set_affinity:1"},
    {"sync::","mutex_new:0 mutex_lock:1 mutex_unlock:1 mutex_drop:1 channel_new:0 channel_send:2 channel_recv:1 channel_try_recv:1 channel_recv_timeout:2 "
        "channel_close:1 channel_drop:1 atomic_new:1 atomic_load:2 atomic_store:3 atomic_fetch_add:3 atomic_cas:4 atomic_drop:1"},
    {"ipc::","shm_create:2 shm_open:1 shm_write:3 shm_read:3 shm_close:1 shm_unlink:1"},
    {"float::","set_flush_denormals:1 get_flush_denormals:0"},
    {"ml::","f16_to_f32:1 f32_to_f16:1 bf16_to_f32:1 f32_to_bf16:1 fp8_e4m3_to_f32:1 f32_to_fp8_e4m3:1 fp8_e5m2_to_f32:1 f32_to_fp8_e5m2:1 "
        "dot_f32:2 dot_f64:2 dot_i8:2 dot_q8_f32:3 dequant_i8_f32:3 dequant_q4_f32:2 matmul_f32:5 softmax_f32:1 rmsnorm_f32:3 "
        "gelu_f32:1 silu_f32:1 bytes_to_f32:1 f32_to_bytes:1"},
    {"gpu::","available:0 device_name:0 why_not:0 last_device:0 last_error:0 matmul_f32:5 matmul_f32_on:6 "
        "buf_new:1 buf_from_f32:1 buf_from_bytes:1 buf_len:1 buf_read_f32:2 buf_write_f32:2 "
        "buf_read_bytes:2 buf_write_bytes:2 buf_free:1 matmul_buf_f32:6 "
        "kernel_compile:2 kernel_dispatch:4 kernel_dispatch_2d:5 kernel_free:1"},
    {"serde_json::","from_str:1 from_slice:1 from_value:1 to_string:1 to_string_pretty:1 to_vec:1 to_vec_pretty:1 to_value:1 pointer:2 pointer_mut:2 "
        ""},
    {"json::","parse:1 stringify:1 stringify_pretty:1 stringify_canonical:1"},
    {"crypto::sha256::","hex:1 str:1 file:1"},
    {"encoding::hex::","encode:1 decode:1"},
    {"encoding::base64::","encode:1 decode:1"},
    {"time::","unix_secs:0 unix_ms:0 monotonic_ns:0 sleep_ms:1"},
    {"math::","sin:1 cos:1 tan:1 asin:1 acos:1 atan:1 atan2:2 sinh:1 cosh:1 tanh:1 exp:1 exp2:1 expm1:1 log:1 log2:1 log10:1 log1p:1 erf:1 "
        "erfc:1 sqrt:1 cbrt:1 pow:2 hypot:2 fma:3 copysign:2 floor:1 ceil:1 round:1 trunc:1 abs:1 min:2 max:2 clamp:3 isfinite:1 "
        "isnan:1 isinf:1 signbit:1"},
    {"regex::","is_match:2 find:2 find_all:2 captures:2 replace_all:3"},
    {"unicode::","nfc:1"},
    {"Json::","null:0 bool:1 int:1 float:1 str:1 array:0 object:0"},
    {"String::","new:0 from:1 with_capacity:1"},
    {"Vec::","new:0 with_capacity:1"},
    {"Map::","new:0 with_capacity:1"}
};
/* Finds what `of.name(..)` or, with `::` at the end of `of`, `of::name(..)` takes. False when there is none of that name. */
bool clack_constant(const Expr *e) {
    if (e && e->kind==EXPR_UNARY && e->op==TOK_MINUS) { const Expr *of=e->rhs?e->rhs:e->lhs?e->lhs:e->callee; return of && (of->kind==EXPR_INT || of->kind==EXPR_FLOAT); }
    return e && (e->kind==EXPR_INT || e->kind==EXPR_FLOAT || e->kind==EXPR_BOOL || e->kind==EXPR_CHAR);
}
/* `[]`: `&[]` is there as long as the program runs, as in Rust. */
bool clack_trims(const char *n) { return eq(n,"trim") || eq(n,"trim_start") || eq(n,"trim_end"); }
bool clack_empty_list(const Expr *e) { return e && e->kind==EXPR_ARRAY_LIT && !e->arg_count; }
bool clack_library_args(Text of,Text name,int *least,int *most) {
    size_t n=name?strlen(name):0;
    of=string(of)?"String":of && *of=='['?"Vec":integer(of)?"number":of && (eq(of,"f32") || eq(of,"f64"))?"float":of;
    for (size_t i=0;n && i<sizeof(library_takes)/sizeof(library_takes[0]);i++) if (eq(of,library_takes[i].of))
        for (Text at=library_takes[i].take;at;at=strchr(at,' ')) {
            at+=*at==' ';
            if (strncmp(at,name,n) || at[n]!=':') continue;
            char *end; *least=(int)strtol(at+n+1,&end,10); *most=*end=='-'?(int)strtol(end+1,NULL,10):*least;
            return true;
        }
    return false;
}
#include "no_method.h"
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
static Value serde_call(CG *g,Expr *e,Text n,Text expected);
static void ensure_arr_serde(CG *g,Text t,int deep);
static Text join_arg(CG *g,Text args,Text next) { return *args?fmt(g,"%s, %s",args,next):next; }
static Value library_call(CG *g,Expr *e,const Builtin *b,Text expected) {
    if (b->abi==TASK) return task_library(g,e,b,expected);
    Text name=b->symbol,t=b->ret,args="";
    if (g->opt && g->opt->gpu && eq(b->name,"ml::matmul_f32")) name="clack_gpu_matmul_f32";
    Value x=unit(),y=unit(),z=unit();
    if (b->abi==SERDE) {
        if (e->made) ensure_arr_serde(g,type(g,e->made),0);
        if (expected) ensure_arr_serde(g,expected,0);
        for (int i=0;i<e->arg_count;i++) if (e->args[i]->known) ensure_arr_serde(g,type(g,e->args[i]->known),0);
        return serde_call(g,e,last(b->name),expected);
    }
    int rt_need=eq(b->name,"process::run_timeout_stdin")?5:4;
    if ((b->abi==RUN_TIMEOUT && e->arg_count!=rt_need) || (b->abi==SPAWN && e->arg_count!=2)) {
        error(g,e->span,b->abi==SPAWN?"std::thread::spawn expects (fn, arg)":
              rt_need==5?"std::process::run_timeout_stdin expects (program, args, cwd, timeout_ms, stdin)":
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
        Value a=reading(g,e->args[i],want,still_after(g,e,i));
        if (a.given) a=unwrapped(g,a,e->args[i],false);
        if (b->abi==WRITE_OUT && i==1 && (!strncmp(b->name,"fs::write",9) || !strncmp(b->name,"fs::append",10))) {  /* what is written: a text, or bytes as they are */
            Value w=deref(g,a);
            if (is_arr(w.type) && eq(arg(g,w.type,0),"u8")) a=val("String",fmt(g,"clack_bytes_text((ClackVec){ (uint8_t *)(%s).data, (size_t)%lld, 0, 1 })",w.code,(long long)arr_len(g,w.type)));
            else if (generic(w.type,"Vec") && eq(elem(g,w.type),"u8")) a=val("String",fmt(g,"clack_bytes_text(%s)",w.code));
            else if (known(w.type) && !string(w.type)) { error(g,e->args[i]->span,fmt(g,"type mismatch: expected String or Vec<u8>, found %s",w.type)); return val(t,"0"); }
        }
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
                if (wide(x.type)) return tmp(g,x.type,fmt(g,"%s < 0 ? clack_sub_i128(0, %s, %s) : %s",x.code,x.code,loc(g,e),x.code));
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
    case BYTES: {
        Value bw=deref(g,x);
        if (is_arr(bw.type)) {
            if (!eq(arg(g,bw.type,0),"u8")) { error(g,e->args[0]->span,fmt(g,"type mismatch: expected bytes ([u8; N] or &[u8]), found %s",bw.type)); return val(t,"0"); }
            args=fmt(g,"(const uint8_t *)(%s).data, (size_t)%lld",bw.code,(long long)arr_len(g,bw.type));
        } else args=fmt(g,"(const uint8_t *)%s.data, %s.len",bw.code,bw.code);
        break;
    }
    case EXIT_PROC: args=fmt(g,"(int)%s",x.code); break;
    case DIRECT: case RUN_TIMEOUT: case SPAWN: break;
    default: {
        Text h=hint(g,e),ok=arg(g,t,0);
        bool as_option=option(h) || option(expected);
        if (as_option) t=fmt(g,"Option<%s>",ok);
        if (b->abi==ENV_OUT && (result(h) || result(expected))) t=fmt(g,"Result<%s,String>",ok);
        if (b->abi==PAIR_OUT && (result(h) || result(expected))) t="Result<Tuple<String,String>,String>";
        bool opt=option(t);
        Value r=tmp(g,t,NULL);
        Text tag=fmt(g,"%s.%s",r.code,opt?"is_some":"is_ok"),v=fmt(g,"%s.%s",r.code,opt?"val":"ok");
        Text err=opt?"NULL":fmt(g,"&%s.err",r.code);
        if (opt && b->abi!=PARSE_OUT && b->abi!=FLAG_OUT) set_some(g,t,r.code,b->abi==READ_OUT?fmt(g,"%s(%s, &%s, %s)",name,args,v,err):b->abi==WRITE_OUT?fmt(g,"%s(%s, %s)",name,args,err):b->abi==PAIR_OUT?fmt(g,"%s(%s)",name,join_arg(g,args,fmt(g,"&%s.f0, &%s.f1",v,v))):fmt(g,"%s(%s)",name,join_arg(g,args,fmt(g,"&%s",v))));
        else if (text_option(g,t) && b->abi==FLAG_OUT) { Text ok=fresh(g); line(g,"bool %s;",ok); line(g,"%s = %s(%s, &%s);",v,name,args,ok); set_some(g,t,r.code,ok); }
        else {
        if (b->abi==READ_OUT) line(g,"%s = %s(%s, &%s, %s);",tag,name,args,v,err);
        if (b->abi==WRITE_OUT) line(g,"%s = %s(%s, %s);",tag,name,args,err);
        if (b->abi==ENV_OUT) line(g,"%s = %s(%s);",tag,name,join_arg(g,args,fmt(g,"&%s",v)));
        if (b->abi==PAIR_OUT) line(g,"%s = %s(%s);",tag,name,join_arg(g,args,fmt(g,"&%s.f0, &%s.f1",v,v)));
        if (b->abi==FLAG_OUT) line(g,"%s = %s(%s, &%s);",v,name,args,tag);
        }
        if (b->abi==PARSE_OUT) {
            line(g,"%s = %s(%s, %s);",v,name,args,err);
            line(g,"%s = (%s != NULL);",tag,v);
        }
        if (!opt && eq(name,"clack_fs_read_dir")) line(g,"if (!%s) %s.err = clack_fs_failed(\"read directory\", %s);",tag,r.code,x.code);
        else if (!opt && (b->abi==FLAG_OUT || b->abi==ENV_OUT || b->abi==PAIR_OUT))
            line(g,"if (!%s) %s.err = CLACK_STR(\"%s failed\", %zu);",tag,r.code,b->name,strlen(b->name)+7);
        if (eq(expected,"bool") || (eq(h,"bool") && !result(expected) && !option(expected))) return val("bool",tag);
        if (!result(expected) && !option(expected) && !empty(ok) &&
            (eq(h,ok) || eq(expected,ok) || (eq(h,"Vec") && generic(ok,"Vec")))) return unwrapped(g,r,e,false);
        r.given=!option(h) && !result(h);
        return r;
    }
    }
    return tmp(g,t,fmt(g,"%s(%s)",name,args));
}
static void stop_point(CG *g);
/* A call of the library that waits is a waiting point with or without `.await`: a task that was stopped leaves there,
 * and does not go round a loop whose waits no longer wait. */
static Value library(CG *g,Expr *e,const Builtin *b,Text expected) {
    static Text const waits[]={"time::sleep_ms","sync::channel_recv","sync::channel_recv_timeout","net::read","net::write","net::tcp_accept","net::tcp_connect",
        "process::run","process::run_timeout","process::run_timeout_stdin","process::sh","process::pipe_read_line","process::pipe_wait","http::send","http::request","http::get",
        "http::post_json","http::sse_next","http::sse_next_event","http::sse_next_data",NULL};
    Value v=library_call(g,e,b,expected);
    if (e->awaited) return v;  /* the check follows as for every `.await` */
    for (int i=0;waits[i];i++) if (eq(b->name,waits[i])) {
        if (v.type && !empty(v.type) && !managed(g,v.type)) v=local(g,v.type,v.code);
        stop_point(g);
        break;
    }
    return v;
}
/* A `&str`, or a `&String`. It is the caller's, whatever the function does: what it gives back may be a part of it, which would end with
 * a copy made for the call. A `mut s: &str` is a view of its own of that text. */
static bool given_text(const Param *p) {
    const TypeExpr *t=p->type; if (!t || t->kind!=TY_REF || t->is_mut || !t->inner) return false;
    return t->inner->kind==TY_NAMED && (eq(t->inner->name,"str") || eq(t->inner->name,"String"));
}
/* Whether a parameter that is given by value is only looked at in the function, so the caller can keep it: it is not copied for the
 * call, and the function does not release it. */
static bool reads_param(Item *fn,const MirFunc *f,int i) {
    if (!f || i>=f->local_count || !f->locals[i].is_param) return false;
    if (!fn->is_extern_c && given_text(&fn->params[i])) return true;
    if (fn->params[i].is_mut) return false;
    for (int b=0;b<f->block_count;b++) {
        const MirBlock *k=&f->blocks[b];
        if (k->term==TERM_RETURN && k->ret_local==i) return false;
        for (int j=0;j<k->inst_count;j++) {
            const MirInst *in=&k->insts[j];
            if (in->dst==i) return false;
            if (in->src1==i && (in->op==MIR_MOVE || in->op==MIR_BORROW_MUT || in->bin_op==TOK_MUT || (in->op==MIR_NOP && (eq(in->str_val,"store") || eq(in->str_val,"take"))) ||
                                (in->op==MIR_DROP && !eq(in->str_val,"scope_end")))) return false;
            if (in->src2==i && in->op==MIR_NOP && (eq(in->str_val,"store") || eq(in->str_val,"take"))) return false;
        }
    }
    return true;
}
static bool holds_ends(CG *g,Text t);
static bool only_reads(CG *g,Item *fn,int i) {
    if (!g->mir || !fn->body || fn->swaps || (fn->is_no_mangle && !fn->is_extern_c) || fn->generic_count || fn->ensures_count || i>=fn->param_count || i>31) return false;
    TypeExpr *is=fn->params[i].type?fn->params[i].type:fn->params[i].is_self && !fn->params[i].self_ref?fn->target_ref:NULL;
    if (g->own_glue && is && is->kind!=TY_REF && one_only(g,type(g,is))) return false;  /* its `drop` runs in there */
    if (is && is->kind!=TY_REF && holds_ends(g,type(g,is))) return false;  /* others see when the end of a channel goes */
    struct MirOf *m=mir_entry(g,fn); uint32_t bit=(uint32_t)1<<i;
    if (!(m->asked&bit)) { m->asked|=bit; if (reads_param(fn,m->f,i)) m->reads|=bit; }
    return m->reads&bit;
}
/* How something of this type lets a function change what the caller has: through a `&mut` in it, or as a Json, where a `&` is enough. */
enum { BY_MUT=1, BY_JSON=2 };
typedef struct { const Item *of[64]; int n, by; } Changes;
static void changes_by(CG *g,Changes *c,TypeExpr *t) {
    if (!t || c->by==(BY_MUT|BY_JSON)) return;
    if (t->kind==TY_REF && t->is_mut) c->by|=BY_MUT;
    changes_by(g,c,t->inner);
    for (int i=0;i<t->arg_count;i++) changes_by(g,c,t->args[i]);
    if (t->kind!=TY_NAMED) return;
    Text n=canon(g,t->name); if (eq(n,"Json")) { c->by|=BY_JSON; return; }
    Item *it=user_type(g,n); if (!it) return;
    for (int i=0;i<c->n;i++) if (c->of[i]==it) return;
    if (c->n==64) { c->by=BY_MUT|BY_JSON; return; }
    c->of[c->n++]=it;
    for (int i=0;i<it->field_count;i++) changes_by(g,c,it->fields[i].type);
    for (int i=0;i<it->variant_count;i++) {
        for (int j=0;j<it->variants[i].tuple_count;j++) changes_by(g,c,it->variants[i].tuple_types[j]);
        for (int j=0;j<it->variants[i].struct_field_count;j++) changes_by(g,c,it->variants[i].struct_fields[j].type);
    }
}
/* What a function gets lets it change something of the caller's. */
static int lets_change(CG *g,Item *fn) {
    Changes c={0};
    for (int i=0;i<fn->param_count;i++) {
        Param *p=&fn->params[i];
        if (p->is_self && p->self_ref && p->self_mut) c.by|=BY_MUT;
        changes_by(g,&c,p->is_self && !p->type?fn->target_ref:p->type);
    }
    return c.by;
}
/* A text that has a name here, or is a field of what has one (`items`: or an item of it): it is no part of a Json, whose texts
 * are copied into a name, and the borrow checker refuses a call that is given it together with a `&mut` to it. */
static bool named_here(Expr *e,bool items) {
    while (e && ((e->kind==EXPR_UNARY && ((e->op==TOK_AMP && !e->is_mut_ref) || e->op==TOK_STAR)) || e->kind==EXPR_FIELD || (items && e->kind==EXPR_INDEX)))
        e=e->kind==EXPR_UNARY?operand(e):e->lhs?e->lhs:e->callee;
    return e && e->kind==EXPR_IDENT;
}
/* Same as named_here, stepping through statement-free blocks and String/str .as_str() (not Json .as_str()) just like views.h cut_from(). */
static bool named_view_source(CG *g,Expr *e) {
    for (;;) {
        if (!e) return false;
        if (e->kind==EXPR_UNARY && ((e->op==TOK_AMP && !e->is_mut_ref) || e->op==TOK_STAR)) { e=operand(e); continue; }
        if (e->kind==EXPR_BLOCK && !e->stmt_count && !e->here && e->tail_expr) { e=e->tail_expr; continue; }
        if (e->kind==EXPR_METHOD_CALL && !e->arg_count && eq(e->method_name,"as_str")) {
            Expr *on=e->lhs?e->lhs:e->callee; Text ot=type_of(g,on);
            while (ot && *ot=='&') ot++;
            if (ot && string(ot)) { e=on; continue; }
            return false;
        }
        break;
    }
    return named_here(e,true);
}
static Text symbol(CG *g,Item *fn,Text owner);
static Item *function(CG *g,Text n);
/* How a function with a `#[link_name]` takes a text, bytes or a callback: as C does. NULL where it takes what every function does. */
/* A struct with an array in it is not laid out here as C has it: an array is a list of its own. For a call it is written out as in C, and
 * read back afterwards. With `b` NULL only the size and the alignment are worked out; false where a part has no form in C. */
static bool in_c_form(CG *g,TypeExpr *of,Text b,Text code,bool back,size_t base,size_t *size,size_t *align,bool *arrays) {
    Text t=type(g,of);
    if (of && of->kind==TY_ARRAY) {
        Text et=type(g,of->inner); size_t one,by; *arrays=true;
        if (!(integer(et) || floating(et) || eq(et,"bool")) || !in_c_form(g,of->inner,NULL,NULL,back,0,&one,&by,arrays)) return false;
        *size=one*(size_t)of->array_len; *align=by;
        if (b) line(g,back?"memcpy(%s.data, %s + %zu, %zu);":"memcpy(%2$s + %3$zu, %1$s.data, %4$zu);",code,b,base,*size);
        return true;
    }
    static const struct { Text n; size_t size; } known[]={{"i8",1},{"u8",1},{"bool",1},{"i16",2},{"u16",2},{"i32",4},{"u32",4},{"f32",4},{"i64",8},{"u64",8},{"isize",8},{"usize",8},{"f64",8}};
    for (size_t i=0;i<sizeof known/sizeof *known;i++) if (eq(t,known[i].n)) {
        *size=*align=known[i].size;
        if (b && back) line(g,"memcpy(&%s, %s + %zu, %zu);",code,b,base,*size); else if (b) line(g,"memcpy(%s + %zu, &%s, %zu);",b,base,code,*size);
        return true;
    }
    Item *it=user_type(g,t); if (!it || it->kind!=ITEM_STRUCT) return false;
    size_t at=0,most=1;
    for (int i=0;i<it->field_count;i++) if (!it->fields[i].is_ghost) {
        size_t one,by; if (!in_c_form(g,it->fields[i].type,NULL,NULL,back,0,&one,&by,arrays)) return false;
        at=(at+by-1)/by*by; if (by>most) most=by;
        if (b) in_c_form(g,it->fields[i].type,b,fmt(g,"%s.%s",code,ident(g,it->fields[i].name)),back,base+at,&one,&by,arrays);
        at+=one;
    }
    *size=(at+most-1)/most*most; *align=most; return true;
}
static bool with_array(CG *g,Item *it,int depth) { for (int i=0;it && depth<20 && it->kind==ITEM_STRUCT && i<it->field_count;i++) { TypeExpr *t=it->fields[i].type; if (t && (t->kind==TY_ARRAY || with_array(g,user_type(g,type(g,t)),depth+1))) return true; } return false; }
static Text c_param(CG *g,Item *fn,int i) {
    TypeExpr *t=fn->link_name && i<fn->param_count?fn->params[i].type:NULL;
    if (t && t->kind==TY_REF && t->inner) {
        TypeExpr *of=t->inner;
        if (eq(of->name,"str") || eq(of->name,"String")) return "const char *";
        TypeExpr *each=of->kind==TY_SLICE || of->kind==TY_ARRAY?of->inner:eq(of->name,"Vec") && of->arg_count==1?of->args[0]:NULL;
        Text n=each?type(g,each):NULL;
        if (n && (integer(n) || floating(n))) return fmt(g,"%s *",ctype(g,n));  /* where its numbers are */
    }
    if (t && t->kind==TY_FN) {
        Text args="";
        for (int k=0;k<t->arg_count;k++) args=join_arg(g,args,ctype(g,type(g,t->args[k])));
        Text ret=t->inner?type(g,t->inner):"()";
        return fmt(g,"__typeof__(%s (*)(%s))",empty(ret)?"void":ctype(g,ret),*args?args:"void");
    }
    return NULL;
}
/* A callback is a function of the program, named where it is passed, that takes and returns exactly numbers of these types. */
static Value callback(CG *g,Expr *a,TypeExpr *want) {
    while (a->kind==EXPR_CAST && a->cast_type && (a->cast_type->raw || a->cast_type->kind==TY_FN || eq(type(g,a->cast_type),"usize")) && operand(a)) a=operand(a);  /* `f as *const () as sighandler_t`, as the libc crate wants it */
    Item *cb=a->kind==EXPR_IDENT || a->kind==EXPR_PATH?function(g,path(g,a)):NULL;
    bool fits=cb && cb->body && !cb->generic_count && cb->param_count==want->arg_count;
    for (int k=0;fits && k<want->arg_count;k++) {
        Text t=type(g,want->args[k]);
        fits=(integer(t) || floating(t) || eq(t,"bool")) && eq(t,type(g,cb->params[k].type));
    }
    if (fits) {
        Text r=want->inner?type(g,want->inner):"()",is=ret_type(g,cb,NULL);
        fits=eq(r,is) && (empty(r) || integer(r) || floating(r) || eq(r,"bool"));
    }
    if (!fits) { error(g,a->span,"a callback is the name of a function whose numbers are exactly those of this `fn(..)` type"); return val("fn","0"); }
    return val("fn",symbol(g,cb,NULL));
}
/* Whether a `&&T` can be kept in there: what is made for the argument `&n` is gone after the call. */
static bool room_for_two(CG *g,const TypeExpr *t,int deep) {
    while (t && t->kind==TY_INFER) t=t->inner;
    if (!t) return false;
    if (deep>8 || t->kind==TY_DYN || t->kind==TY_FN) return true;
    if (t->kind==TY_REF) { const TypeExpr *in=t->inner; while (in && in->kind==TY_INFER) in=in->inner; return (in && in->kind==TY_REF) || room_for_two(g,in,deep+1); }
    if (room_for_two(g,t->inner,deep+1)) return true;
    for (int i=0;i<t->arg_count;i++) if (room_for_two(g,t->args[i],deep+1)) return true;
    Item *it=t->kind==TY_NAMED && t->name?user_type(g,type(g,(TypeExpr *)t)):NULL; if (!it) return false;
    for (int i=0;i<it->field_count;i++) if (room_for_two(g,it->fields[i].type,deep+1)) return true;
    for (int i=0;i<it->variant_count;i++) {
        for (int j=0;j<it->variants[i].tuple_count;j++) if (room_for_two(g,it->variants[i].tuple_types[j],deep+1)) return true;
        for (int j=0;j<it->variants[i].struct_field_count;j++) if (room_for_two(g,it->variants[i].struct_fields[j].type,deep+1)) return true;
    }
    return false;
}
/* Whether what the function is given in argument `at` may still be somewhere when it is done. */
static bool may_keep_two(CG *g,const Item *fn,Text owner,int at) {
    if (room_for_two(g,fn->ret_type,0)) return true;
    for (int i=0;i<fn->param_count;i++) {
        const TypeExpr *t=fn->params[i].type; if (i==at) continue;
        if (fn->params[i].is_self) { Item *it=owner?user_type(g,owner):NULL; for (int k=0;it && k<it->field_count;k++) if (room_for_two(g,it->fields[k].type,1)) return true; if (it && it->variant_count) return true; continue; }
        while (t && t->kind==TY_INFER) t=t->inner;
        if (t && t->kind==TY_REF && room_for_two(g,t->inner,0)) return true;
        if (t && t->kind!=TY_REF && room_for_two(g,t,0)) return true;
    }
    return false;
}
static Value user_call(CG *g,Expr *e,Item *fn,Text owner,Value recv) {
    Text rot_n=fn->name?last(fn->name):NULL;
    if (rot_n && (starts(rot_n,"rotate_right__") || starts(rot_n,"rotate_left__")) && fn->param_count==2 && ((recv.code && e->arg_count==1) || (!recv.code && e->arg_count==2))) {
        bool rr=starts(rot_n,"rotate_right__");
        Text t=rot_n+(rr?14:13);
        if (integer(t) && !wide(t) && !eq(t,"char") && eq(param_type(g,&fn->params[0],owner),t) && eq(param_type(g,&fn->params[1],owner),"u32") && eq(ret_type(g,fn,owner),t)) {
            Value xv=recv.code?copy(g,deref(g,recv)):reading(g,e->args[0],t,still_after(g,e,0));
            Value rv=reading(g,e->args[recv.code?0:1],"u32",true);
            int bits=(int)strtol(t+1,NULL,10);
            Text ut=bits?fmt(g,"uint%d_t",bits):"size_t";
            Text nb=bits?fmt(g,"%du",bits):"(uint32_t)(sizeof(size_t) * 8u)";
            Text mk=bits?fmt(g,"%du",bits-1):"(uint32_t)(sizeof(size_t) * 8u - 1u)";
            Text sv=local(g,"u32",fmt(g,"((uint32_t)(%s) & %s)",rv.code,mk)).code;
            Text uv=fresh(g); line(g,"%s %s = (%s)(%s);",ut,uv,ut,xv.code);
            return tmp(g,t,fmt(g,"((%s)(%s ? ((%s)(%s %s %s) | (%s)(%s %s (%s - %s))) : %s))",
                ctype(g,t),sv,ut,uv,rr?">>":"<<",sv,ut,uv,rr?"<<":">>",nb,sv,uv));
        }
    }
    Text args="";
    int skip=recv.code && fn->param_count?1:0;
    int count=skip+e->arg_count;
    Value *values=count?arena_alloc(&g->mem,sizeof(Value)*(size_t)count):NULL;
    int may_change=lets_change(g,fn);  /* this call can change something it is not given to keep, while it reads what it was given only to look at */
    int call_text=g->text_expr==e?g->text_as:(int)e->text;
    bool views_out=fn->body && clack_only_views(fn->texts) && call_text!=TEXT_COPY;  /* what it gives back may point into what it only reads, so those must not be temporary copies */
    if (skip) {
        Text t=param_type(g,&fn->params[0],owner);
        bool was=g->written; g->written=fn->gives_own;  /* `it.next()` gives what `it` refers to, and nothing of `it` */
        Value x=adapt(g,recv,t,e->lhs?e->lhs:e->callee); g->written=was;
        bool one=!x.movable && known(t) && *t!='&' && one_only(g,x.type); if (one && (in_reach(x) || in_a_box(g,e->lhs?e->lhs:e->callee))) x.boxed=x.movable=true;  /* `w.e.run()` takes the e of w, as `run(w.e)` does; what is not in reach is refused in transfer() */
        if (x.movable && !starts(x.code,"cl_t") && !still_after(g,e,-1)) { Value v=tmp(g,x.type,x.code); zero(g,x); x=v; }
        Expr *recv_e=e->lhs?e->lhs:e->callee;
        bool recv_lent=(t && *t=='&') || given_text(&fn->params[0]) || (fn->params[0].is_self && fn->params[0].self_ref && !fn->params[0].self_mut);
        bool keep_recv=views_out && only_reads(g,fn,0) && recv_lent && managed(g,x.type) && named_view_source(g,recv_e);
        if (x.movable || one) values[0]=x;
        else if (keep_recv) values[0]=!x.fixed && !still_after(g,e,-1)?snapshot(g,x):x;
        else values[0]=(still_after(g,e,-1) && (*t=='&' || only_reads(g,fn,0)) && !(may_change && *t!='&'))?x:copy(g,x);
    }
    bool fast_rec_call=g->fast_self && fn==g->fast_self && !owner && count==fn->param_count;
    for (int i=0;i<e->arg_count;i++) {
        if (fast_rec_call && i+skip<32 && (g->fast_mask & (1u<<(i+skip)))) { values[i+skip]=unit(); continue; }
        Text t=i+skip<fn->param_count?param_type(g,&fn->params[i+skip],owner):NULL;
        TypeExpr *pt=i+skip<fn->param_count?fn->params[i+skip].type:NULL;
        if (pt && pt->kind==TY_REF && pt->inner && pt->inner->kind==TY_INFER) t="&_";  /* a C pointer to whatever it is */
        Expr *a=e->args[i];
        if (fn->link_name && pt && pt->kind==TY_FN) { values[i+skip]=callback(g,a,pt); continue; }
        if (pt && pt->kind==TY_REF && pt->is_mut && known(t) && !eq(t,"&_") && a->kind==EXPR_UNARY && a->op==TOK_AMP && a->is_mut_ref) {
            /* `&mut place`: the place itself is lent, so it must be exactly of the type written to. */
            Value x=expr(g,a,t);
            if (*x.type=='&' && strspn(x.type,"&")!=strspn(t,"&")) error(g,a->span,fmt(g,"type mismatch: expected &mut %s, found &mut %s",t+1,x.type+1));
            x=adapt(g,x,t,a);
            values[i+skip]=x.movable?x:copy(g,x);
            continue;
        }
        bool looked=i+skip<fn->param_count && only_reads(g,fn,i+skip);
        a->to_call=t && !strncmp(t,"&&",2) && a->kind==EXPR_UNARY && !may_keep_two(g,fn,owner,i+skip); 
        /* A text is copied for a call that may change it on the way, and for no other: a copy each time makes a loop over a long one slow. */
        bool lent=looked && given_text(&fn->params[i+skip]),safe=looked && may_change && eq(t,"String") && (lent || !(may_change&BY_MUT)) && named_here(a,!(may_change&BY_JSON));
        bool keep_arg=views_out && looked && (lent || (t && *t=='&')) && managed(g,t) && named_view_source(g,a);
        if (keep_arg) {
            Value v=reading(g,a,t,true);
            if (!v.movable && !v.fixed && !still_after(g,e,i)) v=snapshot(g,v);
            values[i+skip]=v;
        } else {
            values[i+skip]=reading(g,a,t,still_after(g,e,i) && (!(looked && may_change) || safe));
            if (safe && may_change&BY_JSON && values[i+skip].seen && !values[i+skip].param && !values[i+skip].movable) values[i+skip]=copy(g,values[i+skip]);
        }
    }
    Text *back=arena_alloc(&g->mem,sizeof(*back)*(size_t)(count+1)),*into=arena_alloc(&g->mem,sizeof(*into)*(size_t)(count+1)); TypeExpr **whose=arena_alloc(&g->mem,sizeof(*whose)*(size_t)(count+1)); int backs=0;  /* what C wrote, see in_c_form */
    /* Delay transfer until all arguments have succeeded (a later ? may exit). */
    for (int i=0;i<count;i++) {
        if (fast_rec_call && i<32 && (g->fast_mask & (1u<<i))) continue;
        Value v=values[i];
        if (fn->body && !fn->is_extern_c && !only_reads(g,fn,i)) { v=transfer(g,v); values[i]=v; }
        Text as=i<fn->param_count?c_param(g,fn,i):NULL;
        if (i>=fn->param_count && (managed(g,v.type) || *v.type=='&')) error(g,e->span,"C takes numbers and addresses after the parameters it names; use `as_ptr()`");
        if (eq(as,"const char *")) {
            Text cs=fresh(g); line(g,"ClackCStr %s; const char *%s_p = clack_c_str(&%s, %s, %s);",cs,cs,cs,deref(g,v).code,loc(g,e));
            Drop *d=arena_alloc(&g->mem,sizeof *d); *d=(Drop){.value=val("ClackCStr",cs),.next=g->drops,.depth=g->indent,.tmp=true}; g->drops=d;
            if (g->tasks) { d->kept=fmt(g,"cl_panic%d",++g->serial); d->in=g->out; d->from=g->out->len; line(g,"ClackKept %s; clack_keep(cl_panic_at, &%s, &%s, clack_cstr_close_ptr);",d->kept,d->kept,cs); d->to=g->out->len; g->keeps++; }
            v.code=fmt(g,"%s_p",cs);
        }
        else if (as && fn->params[i].type->kind==TY_REF) v.code=fmt(g,"(%s)%s.data",as,deref(g,v).code);
        else if (fn->is_extern_c && !fn->body && i<fn->param_count && *v.type=='&' && fn->params[i].type && fn->params[i].type->kind==TY_REF && with_array(g,user_type(g,deref(g,v).type),0)) {
            TypeExpr *of=fn->params[i].type->inner; size_t size,align; bool arrays=false; Value in=deref(g,v);
            if (!in_c_form(g,of,NULL,NULL,false,0,&size,&align,&arrays)) error(g,e->span,fmt(g,"%s has a field that has no form in C",in.type));
            else {
                Text b=fresh(g); line(g,"_Alignas(16) unsigned char %s[%zu] = {0};",b,size); in_c_form(g,of,b,in.code,false,0,&size,&align,&arrays);
                if (fn->params[i].type->is_mut) { back[backs]=b; into[backs]=in.code; whose[backs++]=of; }
                v.code=fmt(g,"(void *)%s",b);
            }
        }
        args=join_arg(g,args,v.code);
    }
    g->calls=true;
    if (g->sim && fn->name && starts(last(fn->name),"try_") && g->fn->span.file_id!=g->p->library_file) g->tries|=eq(last(fn->name),"try_lock") || eq(last(fn->name),"try_read") || eq(last(fn->name),"try_write");
    if (g->sim && fn->is_extern_c && !fn->body && !starts(last(fn->name),"clack_")) line(g,"clack_sim_c_call(%s);",quote(g,fn->link_name?fn->link_name:last(fn->name)));
    if (g->fast_self && fn==g->fast_self && !owner && !backs && count==fn->param_count) {
        Text fargs="";
        for (int i=0;i<count;i++) {
            if (i<32 && (g->fast_mask & (1u<<i))) {
                fargs=join_arg(g,fargs,fmt(g,"cl_fd_%d",i));
                fargs=join_arg(g,fargs,fmt(g,"cl_fl_%d",i));
            } else fargs=join_arg(g,fargs,values[i].code);
        }
        Text rt=ret_type(g,fn,owner);
        if (eq(rt,"!")) { line(g,"%s(%s);",g->fast_self_name,fargs); return unit(); }
        return tmp(g,rt,fmt(g,"%s(%s)",g->fast_self_name,fargs));
    }
    if (eq(ret_type(g,fn,owner),"!")) { line(g,"%s(%s);",symbol(g,fn,owner),args); return unit(); }  /* it does not come back: there is no value of any type */
    if (backs) {
        Value r=tmp(g,ret_type(g,fn,owner),empty(ret_type(g,fn,owner))?NULL:fmt(g,"%s(%s)",symbol(g,fn,owner),args));
        if (empty(r.type)) line(g,"%s(%s);",symbol(g,fn,owner),args);
        for (int i=0;i<backs;i++) { size_t size,align; bool arrays; in_c_form(g,whose[i],back[i],into[i],true,0,&size,&align,&arrays); }
        return r;
    }
    Value r=tmp(g,ret_type(g,fn,owner),fmt(g,"%s(%s)",symbol(g,fn,owner),args));
    if (!e->awaited && g->p && fn->span.file_id==g->p->library_file && owner) {
        Text n=last(fn->source_name?fn->source_name:fn->name);
        if ((starts(owner,"TaskMutex") && eq(n,"lock")) || (starts(owner,"TaskRwLock") && (eq(n,"read") || eq(n,"write")))) stop_point(g);
    }
    return r;
}
static Value construct(CG *g,Expr *e,Text n,Text expected) {
    bool opt=eq(n,"Some") || eq(n,"None"),err=eq(n,"Err"),none=eq(n,"None");
    Text t=expected;
    if (none && e->targ_count==1) t=fmt(g,"Option<%s>",type(g,e->targs[0]));  /* `None::<String>` */
    if (!(opt?option(t):result(t))) t=made(g,e);
    if (!(opt?option(t):result(t)) || !known(arg(g,t,0)) || (!opt && !known(arg(g,t,1)))) t=NULL;
    Text want=arg(g,t,err?1:0);
    Value v=unit();
    if (e->arg_count) v=eval(g,e->args[0],want);
    if (e->arg_count && v.type && empty(v.type)) settle(g,want,"()");
    if (!t) {
        if (opt) t=fmt(g,"Option<%s>",none?open_type(g,e,0,"i64"):v.type);
        else t=err?fmt(g,"Result<%s,%s>",open_type(g,e,0,"i64"),v.type):fmt(g,"Result<%s,%s>",v.type,open_type(g,e,1,"String"));
    }
    if (none) return tmp(g,t,NULL);
    v=transfer(g,v);
    if (opt) return tmp(g,t,some_form(g,t,text_option(g,t)?fmt(g,"clack_str_some(%s)",v.code):v.code));
    return tmp(g,t,fmt(g,"{ .is_ok = %s, .%s = %s }",err?"false":"true",err?"err":"ok",v.code));
}
static Value record(CG *g,Expr *e,Item *it,EnumVariant *v,int tag) {
    Value x=tmp(g,it->name,NULL);
    Text dest=x.code;
    if (v && e->lends_dyn) {  /* it refers to what the other one does; both kinds of reference have the same parts in the same order */
        Value a=eval(g,e->args[0],type(g,v->tuple_types[0]));
        line(g,"_Static_assert(sizeof(%s) == sizeof(*%s), \"\"); memcpy(&%s, %s, sizeof(%s));",dest,a.code,dest,a.code,dest); return x;
    }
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
        to_keep(g,a,f->value);
        if (a.code) line(g,"%s.%s = %s;",dest,ident(g,f->name),transfer(g,a).code);
    }
    if (e->rhs && !v) {  /* `..other`: the fields that are not named here */
        Value from=deref(g,eval(g,e->rhs,it->name));
        for (int i=0;i<it->field_count;i++) {
            StructField *f=&it->fields[i];
            int j=0; while (j<e->field_count && !eq(e->fields[j].name,f->name)) j++;
            if (j<e->field_count || f->is_ghost) continue;
            Value part=val(type(g,f->type),fmt(g,"%s.%s",from.code,ident(g,f->name))); if (!one_only(g,part.type)) part=copy(g,part);
            line(g,"%s.%s = %s;",dest,ident(g,f->name),transfer(g,part).code);
        }
    }
    if (it->on_drop && !one_kind(g,it)) line(g,"%s.cl_live = true;",x.code);
    return x;
}
static bool gaps(Text t);
static Text both(CG *g,Text a,Text b);
static Text ops_of(CG *g,Text t);
static Value given_up(CG *g,Value x);
static void discard(CG *g,Value a);
static Value own_call(CG *g,Expr *e,Text n,Text want);
#include "channels_c.h"
#include "lasting.h"
static Text arr_const_init(CG *g,Expr *e,Text t) {
    if (!e || !is_arr(t)) return NULL;
    Text et=arg(g,t,0); int64_t n=arr_len(g,t);
    if (e->kind==EXPR_ARRAY_LIT && e->arg_count==n) {
        StrBuf b={0}; sb_push_str(&b,"{{ ");
        for (int i=0;i<e->arg_count;i++) {
            Text one=is_arr(et)?arr_const_init(g,e->args[i],et):number_form(g,e->args[i],et);
            if (!one) { sb_free(&b); return NULL; }
            if (i) sb_push_str(&b,", ");
            sb_push_str(&b,one);
        }
        sb_push_str(&b," }}"); return save(g,&b);
    }
    if (e->kind==EXPR_ARRAY_REPEAT) {
        Expr *first=e->arg_count?e->args[0]:e->lhs;
        Text one=is_arr(et)?arr_const_init(g,first,et):number_form(g,first,et);
        if (!one) return NULL;
        if (eq(one,"0") || eq(one,"false") || eq(one,"0.0") || eq(one,"0x0p+0") || eq(one,"{0}")) return "{0}";
        StrBuf b={0}; sb_push_str(&b,"{{ ");
        for (int64_t i=0;i<n;i++) { if (i) sb_push_str(&b,", "); sb_push_str(&b,one); }
        sb_push_str(&b," }}"); return save(g,&b);
    }
    return NULL;
}
static Text const_arr_lasting(CG *g,Expr *e,Text t,const Item *of) {
    for (struct Kept *k=g->all_kept;k && of;k=k->next) if (k->of==of && eq(k->type,t)) return k->name;
    Binding *here=g->vars; g->vars=NULL;
    Text init=arr_const_init(g,e,t);
    g->vars=here;
    if (!init) return NULL;
    Text n=fmt(g,"cl_kept%d",++g->kept);
    sb_printf(&g->helpers,"static const %s %s = %s;\n",storage(g,t),n,init);
    if (of) { struct Kept *k=arena_alloc(&g->mem,sizeof(*k)); *k=(struct Kept){of,t,n,NULL,g->all_kept}; g->all_kept=k; }
    return n;
}
/* `drop(x)`: what x holds is released here, not at the end of its scope. */
static Value drop_now(CG *g,Expr *e) {
    Value x=expr(g,e->args[0],NULL);
    if (e->args[0]->kind==EXPR_IDENT) x=given_up(g,x);
    if (e->args[0]->kind==EXPR_FIELD && !x.fixed && !x.seen && managed(g,x.type) && end_seen(g,x.type) && in_reach(x) && !strstr(x.code,"->")) x.movable=true;  /* a part goes like the whole: what is left goes at the end of the scope */
    if (x.boxed && !x.movable) x.movable=true;
    if (x.movable) x=track(g,transfer(g,x)),x.movable=true;
    if (x.movable) { drop(g,x); zero(g,x); } else discard(g,x);
    return unit();
}
static Value named(CG *g,Expr *e,Text want) {
    if (e->intrinsic_drop) return drop_now(g,e);
    bool call=e->kind==EXPR_CALL;
    Text full=path(g,call && e->callee?e->callee:e),owner=NULL;
    if (!*full && call) full=path(g,e->lhs);
    if (!*full && e->kind==EXPR_STRUCT_LIT) full=path(g,operand(e));
    if (!*full && e->method_name) full=e->method_name;
    Text n=last(full);
    if (*full=='%') return own_call(g,e,full,want);
    if (n-full>=2) owner=canon(g,last(arena_strndup(&g->mem,full,(size_t)(n-full-2))));
    if (!call && e->kind!=EXPR_STRUCT_LIT) {
        Value x=n==full && !e->names_item?lookup(g->vars,n):(Value){0};  /* a path names an item, whatever variables there are */
        if (x.code) return x;
        Item *c=e->names_item || n==full?find(g->p->all_consts,g->p->const_count,n):NULL;
        if (c && c->is_extern_c && !c->init_expr) {
            Text t=type(g,c->value_type); if (!integer(t) && !floating(t) && !eq(t,"bool")) { error(g,e->span,"a variable of C is a number or an address here"); return unit(); }
            line(g,"extern %s cl_c_%s __asm__(\"%s%s\");",ctype(g,t),c->name,eq(clack_cfg_os(),"macos")?"_":"",c->c_name); return val(t,fmt(g,"cl_c_%s",c->name));
        }
        if (c && c->init_expr) {  /* a constant is worked out where it was written: no variable here can stand in for its names */
            Text ct=c->value_type?type(g,c->value_type):NULL;
            if (!c->is_mut_static && is_arr(ct)) {
                Text kname=const_arr_lasting(g,c->init_expr,ct,c);
                if (kname) { Value cv=val(ct,kname); cv.fixed=true; return cv; }
            }
            return constant_value(g,c,want);
        }
        if (integer(owner) && eq(n,"BITS")) return val("u32",fmt(g,"%d",strtol(owner+1,NULL,10)?(int)strtol(owner+1,NULL,10):64));
        if (floating(owner)) {
            static Text const whole[][3]={{"MAX","0x1.fffffffffffffp+1023","0x1.fffffep+127f"},{"MIN","(-0x1.fffffffffffffp+1023)","(-0x1.fffffep+127f)"},{"NAN","((double)NAN)","NAN"},{"INFINITY","((double)INFINITY)","INFINITY"},
                {"NEG_INFINITY","(-(double)INFINITY)","(-INFINITY)"},{"EPSILON","0x1p-52","0x1p-23f"},{"MIN_POSITIVE","0x1p-1022","0x1p-126f"}};
            for (size_t i=0;i<sizeof(whole)/sizeof(*whole);i++) if (eq(n,whole[i][0])) return val(owner,whole[i][eq(owner,"f32")?2:1]);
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
    if (call && eq(owner,"String") && eq(n,"with_capacity") && e->arg_count==1) {
        Value many=expr(g,e->args[0],"usize"); return tmp(g,"String",fmt(g,"clack_str_with_capacity((size_t)%s)",many.code));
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
        return tmp(g,t,map?empty_map(g,elem(g,t)):fmt(g,"clack_vec_new(sizeof(%s))",ct));
    }
    if (call && (eq(n,"raw_slice__") || eq(n,"raw_list__")) && e->targ_count==1 && e->arg_count==2) {
        Text of=type(g,e->targs[0]); Value p=reading(g,e->args[0],"usize",true),many=reading(g,e->args[1],"usize",true);
        if (!known(of) || (managed(g,of) && e->span.file_id!=g->p->traits_file)) { error(g,e->span,fmt(g,"C has no list of %s",of?of:"this")); return unit(); }
        Value v=local(g,fmt(g,eq(n,"raw_slice__")?"&[%s]":"Vec<%s>",of),fmt(g,"{ (uint8_t *)(uintptr_t)%s, %s, 0, sizeof(%s) }",p.code,many.code,storage(g,of)));
        v.seen=1; return v;
    }
    if (call && eq(n,"one_slice__") && e->arg_count==1) {
        Expr *lent=e->args[0],*place=lent->kind==EXPR_UNARY && lent->op==TOK_AMP?operand(lent):NULL; Value x=expr(g,place?place:lent,NULL); Text of=x.type,at=x.code;
        if (!of || empty(of)) { error(g,e->span,"a list of one needs something to refer to"); return unit(); }
        if (place && !a_place(place) && !starts(x.code,"cl_t")) { x=tmp(g,x.type,x.code); at=x.code; }
        if (!place && *of=='&') of=behind_type(g,of); else {
            if (!place && g->ret && strstr(g->ret,"&[")) error(g,e->span,"a list of one text that is lent cannot leave the function here; lend the variable itself, `slice::from_ref(&name)`");
            at=fmt(g,"&(%s)",at);
        }
        g->lent_tmp=true; Value v=local(g,fmt(g,"&[%s]",of),fmt(g,"{ (uint8_t *)(%s), 1, 0, sizeof(%s) }",at,storage(g,of))); v.seen=1; return v;
    }
    if (call && eq(n,"to_change__") && e->arg_count==1) return expr(g,e->args[0],NULL);
    if (call && eq(n,"for_good__") && e->arg_count==1) {
        Value x=expr(g,e->args[0],NULL),kept=local(g,x.type,transfer(g,x).code); Text of=elem(g,x.type); return val(fmt(g,"&%s",of),fmt(g,"((%s *)%s.data)",storage(g,of),kept.code));
    }
    if (call && eq(n,"size_of__") && e->targ_count) return val("usize",c_size(g,e->targs[0]));
    if (call && eq(n,"zeroed__") && e->targ_count) return zeros(g,e,e->targs[0]);
    if (call && (eq(n,"load__") || eq(n,"store__")) && e->targ_count) {  /* what C has there, wherever that is */
        Text t=type(g,e->targs[0]); Value at=eval(g,e->args[0],"usize"),x=tmp(g,t,eq(n,"load__")?NULL:eval(g,e->args[1],t).code);
        if (eq(n,"load__")) { line(g,"memcpy(&%s, (const void *)(uintptr_t)%s, sizeof(%s));",x.code,at.code,x.code); return x; }
        line(g,"memcpy((void *)(uintptr_t)%s, &%s, sizeof(%s));",at.code,x.code,x.code); return unit();
    }
    if (call && eq(n,"address__") && e->arg_count==1) {  /* only compared: ptr::eq */
        Value x=eval(g,e->args[0],NULL); bool text=string(all_behind(g,x.type));
        return val("usize",text?fmt(g,"((size_t)%s.data)",deref(g,x).code):*x.type=='&'?fmt(g,"((size_t)%s)",x.code):fmt(g,"((size_t)&%s)",x.code));
    }
    if (call && eq(n,"size_of_val__") && e->arg_count==1) {  /* a list or an array: what is in it, as C is given it */
        Text said=e->args[0]->resolved_type; Value v=deref(g,reading(g,e->args[0],NULL,true)); while (said && *said=='&') said+=!strncmp(said,"&mut ",5)?5:1;
        if (is_arr(v.type)) return val("usize",fmt(g,"sizeof(%s)",storage(g,v.type)));
        if (generic(v.type,"Vec") && !(said && !strncmp(said,"Vec",3))) return val("usize",fmt(g,"(%s.len * sizeof(%s))",v.code,storage(g,elem(g,v.type))));
        if (string(v.type) && eq(said,"str")) return val("usize",fmt(g,"%s.len",v.code));
        { TypeExpr of={.kind=TY_NAMED,.name=(char *)v.type}; if (with_array(g,user_type(g,v.type),0)) return val("usize",c_size(g,&of)); }
        return val("usize",fmt(g,"sizeof(%s)",storage(g,v.type)));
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
    cannot_lower(g,e,full);
    return err_val();
}

/* `*>+#08.2x` in `{:*>+#08.2x}` */
typedef struct { Text fill; char how; bool plus,prefix,zeros; Text width,digits; char as; bool hex; } Spec;
static Text spec_number(CG *g,Text *at) {
    size_t n=strspn(*at,"0123456789");
    if (!n || n>9) return NULL;
    Text number=arena_strndup(&g->mem,*at,n); *at+=n;
    if (**at!='$') return number;
    ++*at;
    long i=strtol(number,NULL,10);
    if (i>=g->shown_count || !integer(deref(g,g->shown[i]).type)) return NULL;
    return fmt(g,"(size_t)%s",deref(g,g->shown[i]).code);
}
static bool read_spec(CG *g,Text at,Spec *s) {
    *s=(Spec){.fill=" ",.width="0",.digits="-1",.as='d'};
    size_t first=(unsigned char)*at<0x80?1:(unsigned char)*at<0xe0?2:(unsigned char)*at<0xf0?3:4;
    if (strlen(at)>first && strchr("<^>",at[first])) { s->fill=arena_strndup(&g->mem,at,first); s->how=at[first]; at+=first+1; }
    else if (*at && strchr("<^>",*at)) s->how=*at++;
    if (*at=='+') { s->plus=true; at++; }
    if (*at=='#') { s->prefix=true; at++; }
    if (*at=='0' && at[1]!='$') { s->zeros=true; at++; }
    if (isdigit((unsigned char)*at) && !(s->width=spec_number(g,&at))) return false;
    if (*at=='.') { at++; if (!(s->digits=spec_number(g,&at))) return false; }
    if ((*at=='x' || *at=='X') && at[1]=='?') { s->as=*at; s->hex=true; at+=2; }  /* the whole numbers in there, that way */
    if (*at && strchr("xXobeE?",*at)) s->as=*at++;
    return !*at;
}
static Value as_string(CG *g,Value x,Text spec);
static Value laid_out(CG *g,Value x,Text spec) {
    Spec f; Text t=x.type;
    if (!read_spec(g,spec,&f)) { error(g,g->shown_at,fmt(g,"the format `{:%s}` is not known; it is `{:[[fill]< ^ or >][+][#][0][width][.decimals][x X o b e E or ?]}`",spec)); return x; }
    Text fill=quote(g,f.fill),how=f.how?fmt(g,"'%c'",f.how):"0";
    bool debug=f.as=='?' || f.hex;
    if (f.as=='?' || (f.hex && (!integer(t) || eq(t,"char")))) f.as='d';
    if ((f.as=='e' || f.as=='E') && (floating(t) || (integer(t) && !eq(t,"char"))))
        return tmp(g,"String",fmt(g,"clack_str_exp_as((double)%s, %s, '%c', %s, %d, %d, %s, %s, %s)",x.code,eq(t,"f32")?"true":"false",f.as,f.digits,f.plus,f.zeros,fill,how,f.width));
    if (integer(t) && !eq(t,"char")) {
        Text n=local(g,t,x.code).code;
        bool sign=!uns(t) && f.as=='d';
        int bits=(int)strtol(t+1,NULL,10);
        if (wide(t)) return tmp(g,"String",fmt(g,"clack_str_int_as_wide((clack_u128)%s, %s, '%c', %d, %d, %d, %s, %s, %s)",n,sign?fmt(g,"%s < 0",n):"false",f.as,f.plus,f.prefix,f.zeros,fill,how,f.width));
        Text v=sign?fmt(g,"(uint64_t)(int64_t)%s",n):fmt(g,"(uint64_t)(uint%d_t)%s",bits?bits:64,n);
        return tmp(g,"String",fmt(g,"clack_str_int_as(%s, %s, '%c', %d, %d, %d, %s, %s, %s)",v,sign?fmt(g,"%s < 0",n):"false",f.as,f.plus,f.prefix,f.zeros,fill,how,f.width));
    }
    if (floating(t) && f.as=='d' && !(debug && eq(f.digits,"-1"))) return tmp(g,"String",fmt(g,"clack_str_f64_as(%s, %s, %d, %d, %s, %s, %s)",eq(t,"f32") && eq(f.digits,"-1")?fmt(g,"clack_f32_wide(%s)",x.code):x.code,f.digits,f.plus,f.zeros,fill,how,f.width));
    if (f.as!='d') { error(g,g->shown_at,fmt(g,"`{:%s}` is for whole numbers, and this is %s",spec,t)); return x; }
    Value text=as_string(g,x,debug?"?":NULL);
    if (debug && (string(t) || eq(t,"char"))) return text;  /* `{:8?}` of a text is not as wide as that in Rust either */
    if (floating(t) && !f.how) how="'>'";
    return tmp(g,"String",fmt(g,"clack_str_laid_out(%s, %s, %s, %s, %s)",text.code,fill,how,f.width,f.digits));
}
/* The name as the program has it, also of something that stands in a function. */
static Text written(Item *it) {
    Text n=it->source_name?it->source_name:it->name; size_t len=strlen(n),at=len;
    while (at && isdigit((unsigned char)n[at-1])) at--;
    if (at==len || !at || n[at-1]!='_') return n;
    size_t end=--at; while (at && isdigit((unsigned char)n[at-1])) at--;
    static char cut[256]; return at==end || at<3 || strncmp(n+at-2,"__",2) || at-2>=sizeof cut?n:(snprintf(cut,sizeof cut,"%.*s",(int)(at-2),n),cut);
}
static void show_text(CG *g,Text s) { line(g,"clack_str_push_str(out, CLACK_STR(%s, %zu));",quote_n(g,s,strlen(s)),strlen(s)); }
/* `{:#?}`: each part on a line of its own, and what it holds further in. */
static bool on_lines(CG *g,Text way) { Spec f; return way && strchr(way,'#') && read_spec(g,way,&f) && f.prefix; }
static void show_part(CG *g,Text t,Text code,Text way) {
    Drop *mark=g->drops; bool lines=on_lines(g,way);
    line(g,"%s(out, %s);",lines?"clack_str_push_further_in":"clack_str_push_str",as_string(g,val(t,code),way).code);
    if (lines) show_text(g,",\n");
    leave(g,mark);
}
/* What a Box holds is shown as if there were no Box. */
static void show_part_as(CG *g,Text t,Text code,Text way) { Drop *mark=g->drops; line(g,"clack_str_push_str(out, %s);",as_string(g,val(t,code),way).code); leave(g,mark); }
static Text between(CG *g,int i,Text way) { return on_lines(g,way)?i?"    ":"\n    ":i?", ":""; }
static void show_fields(CG *g,StructField *f,int count,Text from,Text way) {
    if (!count) return;
    bool plain=isdigit((unsigned char)*f->name); int n=0;  /* `struct P(i64)` */
    bool lines=on_lines(g,way); show_text(g,plain?"(":lines?" {":" { ");
    for (int i=0;i<count;i++) if (!f[i].is_ghost) {
        show_text(g,between(g,n++,way));
        if (!plain) show_text(g,fmt(g,"%s: ",f[i].name));
        show_part(g,type(g,f[i].type),fmt(g,"%s.%s",from,ident(g,f[i].name)),way);
    }
    show_text(g,plain?")":lines?"}":" }");
}
/* A number that stands for a key: the same in every function, whichever of them needs it first. */
static Text key_number(CG *g,Text key) { uint64_t h=1469598103934665603ull; for (Text c=key;*c;c++) h=(h^(unsigned char)*c)*1099511628211ull; return fmt(g,"%llx",(unsigned long long)h); }
/* Writes a struct, an enum, a tuple or a map as `{:?}` has it. One function for each type, as a type can hold itself in a list. */
static Text shows_type(CG *g,Text t,Text way) {
    Text key=fmt(g,"%s:%s",t,way);
    for (Glue *p=g->shows;p;p=p->next) if (eq(p->type,key)) return p->name;
    Text name=fmt(g,"cl_show_%s_%s",mangled(g,t),key_number(g,key));
    Glue *p=arena_alloc(&g->mem,sizeof *p);
    *p=(Glue){key,name,0,g->shows}; g->shows=p;
    Text sig=fmt(g,"static void %s(ClackString *out, %s src)",name,ctype(g,t));
    sb_printf(&g->protos,"%s;\n",sig);
    StrBuf body={0},*prev=g->out; int indent=g->indent; Drop *drops=g->drops;
    g->out=&body; g->indent=0; g->drops=NULL;
    line(g,"%s {",sig); g->indent++;
    line(g,"(void)src;");
    Item *it=user_type(g,t);
    if (it && it->on_debug) {
        size_t n=strlen(way)-1; line(g,"ClackString own = %s(&src, CLACK_STR(%s, %zu));",symbol(g,it->on_debug,it->name),quote_n(g,way,n),n);
        line(g,"clack_str_push_str(out, own); clack_str_drop(&own);");
    } else if (one_kind(g,it)==ONE_WEAK) show_text(g,"(Weak)");
    else if (one_kind(g,it)) show_part_as(g,one_of_it(g,it),one_dyn(g,it)?"src.v":one_value(g,one_of_it(g,it),"src.v"),way);
    else if (generic(t,"Map")) {
        Text et=elem(g,t); bool lines=on_lines(g,way);
        show_text(g,"{");
        line(g,"ClackMapEntry **cl_ord = src.sorted && src.dirty ? clack_jw_sorted(&src) : NULL;");
        line(g,"for (size_t i = 0, n = 0, cl_end = cl_ord ? src.len : src.used; i < cl_end; ++i) {"); g->indent++;
        line(g,"ClackMapEntry *cl_e = cl_ord ? cl_ord[i] : clack_map_entry(&src, i);");
        line(g,"if (!cl_e->key.data) continue;");
        if (lines) line(g,"clack_str_push_str(out, n++ ? CLACK_STR(\"    \", 4) : CLACK_STR(\"\\n    \", 5));");
        else line(g,"if (n++) clack_str_push_str(out, CLACK_STR(\", \", 2));");
        line(g,"{ ClackString key = clack_str_quoted(cl_e->key); clack_str_push_str(out, key); clack_str_drop(&key); }"); show_text(g,": ");
        show_part(g,et,fmt(g,"(*CLACK_MAP_VAL(cl_e, %s))",storage(g,et)),way);
        g->indent--; line(g,"}");
        line(g,"clack_free(cl_ord);");
        show_text(g,"}");
    } else if (generic(t,"Tuple")) {
        show_text(g,"(");
        int i=0; for (;arg(g,t,i);i++) { show_text(g,between(g,i,way)); show_part(g,arg(g,t,i),fmt(g,"src.f%d",i),way); }
        show_text(g,i==1 && !on_lines(g,way)?",)":")");
    } else if (it->kind==ITEM_ENUM) {
        line(g,"switch (src.tag) {"); g->indent++;
        for (int i=0;i<it->variant_count;i++) {
            EnumVariant *v=&it->variants[i]; Text from=fmt(g,"src.u.%s",ident(g,v->name));
            line(g,"case %d:",i); g->indent++;
            Text own=strstr(v->name,"__std"); show_text(g,own?arena_strndup(&g->mem,v->name,(size_t)(own-v->name)):v->name);  /* a type of the library may be called as one of its cases */
            for (int j=0;j<v->tuple_count;j++) { if (!j) show_text(g,"("); show_text(g,between(g,j,way)); show_part(g,type(g,v->tuple_types[j]),fmt(g,"%s.f%d",from,j),way); }
            if (v->tuple_count) show_text(g,")");
            show_fields(g,v->struct_fields,v->struct_field_count,from,way);
            line(g,"break;"); g->indent--;
        }
        g->indent--; line(g,"}");
    } else {
        show_text(g,written(it));
        show_fields(g,it->fields,it->field_count,"src",way);
    }
    g->indent--; line(g,"}\n");
    sb_push_str(&g->helpers,body.data); sb_free(&body);
    g->out=prev; g->indent=indent; g->drops=drops;
    return name;
}
#include "json_glue.h"
static void ensure_arr_serde(CG *g,Text t,int deep) {
    if (!t || deep>12) return;
    while (*t=='&') t=behind_type(g,t);
    if (is_arr(t)) {
        Text et=arg(g,t,0); int64_t n=arr_len(g,t);
        ensure_arr_serde(g,et,deep+1);
        Aside a; Text name;
        if (aside(g,&a,&g->writers,t,"write",WRITE_SIG,&name)) {
            aside_begin(g,&a,WRITE_SIG,name,t);
            line(g,"(void)v;");
            line(g,"clack_jw_open(o, '[');");
            line(g,"for (size_t i = 0; i < (size_t)%lld; ++i) {",(long long)n); g->indent++;
            line(g,"clack_jw_item(o);"); writes(g,et,"v->data[i]");
            g->indent--; line(g,"}"); line(g,"clack_jw_close(o, ']');");
            aside_end(g,&a);
        }
        if (aside(g,&a,&g->readers,t,"read",READ_SIG,&name)) {
            aside_begin(g,&a,READ_SIG,name,t);
            line(g,"if (!clack_jr_open(in, '[', \"a sequence\")) return false;");
            line(g,"size_t k = 0;");
            line(g,"while (clack_jr_next(in)) {"); g->indent++;
            line(g,"if (k >= (size_t)%lld) return clack_jr_long(in);",(long long)n);
            line(g,"if (!%s) return false;",reads(g,et,"out->data[k]"));
            line(g,"++k;");
            g->indent--; line(g,"}");
            line(g,"return !in->kind && (k == (size_t)%lld || clack_jr_length(in, k, \"an array of length %lld\"));",(long long)n,(long long)n);
            aside_end(g,&a);
        }
        return;
    }
    if (option(t) || result(t) || generic(t,"Vec") || generic(t,"Map") || generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) ensure_arr_serde(g,arg(g,t,i),deep+1);
        return;
    }
    Item *it=user_type(g,t); if (!it) return;
    if (it->kind==ITEM_STRUCT) {
        for (int i=0;i<it->field_count;i++) if (!it->fields[i].is_ghost) ensure_arr_serde(g,type(g,it->fields[i].type),deep+1);
    } else if (it->kind==ITEM_ENUM) {
        for (int i=0;i<it->variant_count;i++) {
            EnumVariant *v=&it->variants[i];
            for (int j=0;j<v->tuple_count;j++) ensure_arr_serde(g,type(g,v->tuple_types[j]),deep+1);
            for (int j=0;j<v->struct_field_count;j++) if (!v->struct_fields[j].is_ghost) ensure_arr_serde(g,type(g,v->struct_fields[j].type),deep+1);
        }
    }
}
static Value as_string(CG *g,Value x,Text spec) {
    x=deref(g,x);
    Value json;
    if (json_shown(g,x,spec,&json)) return json;
    if (spec && *spec && !eq(spec,"?") && !eq(spec,"#?")) {
        size_t n=strspn(spec,"0123456789");
        if (spec[n]=='.') { n++; n+=strspn(spec+n,"0123456789"); }
        bool plain=integer(x.type) && !eq(x.type,"char") && !wide(x.type) && n && n<=5 && !spec[n];  /* printf does it */
        bool parts=(is_arr(x.type) || generic(x.type,"Vec") || generic(x.type,"Map") || generic(x.type,"Tuple") || user_type(g,x.type) || option(x.type) || result(x.type)) && strchr(spec,'?');  /* it goes for each part */
        if (!plain && !parts) return laid_out(g,x,spec);
    }
    Text t=x.type,s=x.code;
    bool debug=spec && strchr(spec,'?');  /* as it would be written in a program */
    bool lines=debug && on_lines(g,spec); Text one_to=lines?"clack_str_push_further_in":"clack_str_push_str";
    if (string(t)) return debug?tmp(g,"String",fmt(g,"clack_str_quoted(%s)",s)):x;
    if (is_arr(t)) {
        Text et=arg(g,t,0),i=fresh(g); int64_t n=arr_len(g,t);
        Value out=tmp(g,"String","CLACK_STR(\"[\", 1)");
        line(g,"for (size_t %s = 0; %s < (size_t)%lld; ++%s) {",i,i,(long long)n,i); g->indent++;
        Drop *mark=g->drops;
        if (lines) line(g,"clack_str_push_str(&%s, %s ? CLACK_STR(\"    \", 4) : CLACK_STR(\"\\n    \", 5));",out.code,i);
        else line(g,"if (%s) clack_str_push_str(&%s, CLACK_STR(\", \", 2));",i,out.code);
        Value one=as_string(g,val(et,fmt(g,"(%s).data[%s]",s,i)),debug?spec:"?");
        line(g,"%s(&%s, %s);",one_to,out.code,one.code); if (lines) line(g,"clack_str_push_str(&%s, CLACK_STR(\",\\n\", 2));",out.code); leave(g,mark);
        g->indent--; line(g,"}");
        line(g,"clack_str_push_str(&%s, CLACK_STR(\"]\", 1));",out.code);
        return out;
    }
    if (generic(t,"Vec")) {
        Text et=arg(g,t,0),i=fresh(g);
        Value out=tmp(g,"String","CLACK_STR(\"[\", 1)");
        line(g,"for (size_t %s = 0; %s < %s.len; ++%s) {",i,i,s,i); g->indent++;
        Drop *mark=g->drops;
        if (lines) line(g,"clack_str_push_str(&%s, %s ? CLACK_STR(\"    \", 4) : CLACK_STR(\"\\n    \", 5));",out.code,i);
        else line(g,"if (%s) clack_str_push_str(&%s, CLACK_STR(\", \", 2));",i,out.code);
        Value one=as_string(g,val(et,fmt(g,"((%s *)%s.data)[%s]",storage(g,et),s,i)),debug?spec:"?");
        line(g,"%s(&%s, %s);",one_to,out.code,one.code); if (lines) line(g,"clack_str_push_str(&%s, CLACK_STR(\",\\n\", 2));",out.code); leave(g,mark);
        g->indent--; line(g,"}");
        line(g,"clack_str_push_str(&%s, CLACK_STR(\"]\", 1));",out.code);
        return out;
    }
    if (eq(t,"Json")) return tmp(g,"String",fmt(g,"clack_json_stringify(%s)",s));
    if (eq(t,"bool")) return tmp(g,"String",fmt(g,"%s ? CLACK_STR(\"true\", 4) : CLACK_STR(\"false\", 5)",s));
    if (empty(t)) return fixed(g,"()",2);
    if (eq(t,"char")) {
        return tmp(g,"String",fmt(g,"clack_str_%s_char(%s)",debug?"quoted":"from",s));
    }
    if (spec && integer(t) && strchr("0123456789.",*spec) && !wide(t)) {
        Text width=arena_strndup(&g->mem,spec,strcspn(spec,"."));  /* a whole number has no decimals, whatever is asked for */
        return tmp(g,"String",fmt(g,"clack_str_fmt(\"%%%s%s\", (%s)%s)",width,uns(t)?"llu":"lld",uns(t)?"unsigned long long":"long long",s));
    }
    if (floating(t)) {
        return tmp(g,"String",debug?fmt(g,eq(t,"f32")?"clack_str_debug_f64(clack_f32_wide(%s))":"clack_str_debug_f64(%s)",s):fmt(g,"clack_str_from_%s(%s)",t,s));
    }
    if (integer(t)) return tmp(g,"String",fmt(g,"clack_str_from_%s(%s)",wide(t)?t:uns(t)?"u64":"i64",s));
    if (option(t) || result(t)) {
        bool opt=option(t);
        Value out=tmp(g,"String",NULL);
        line(g,"if (%s.%s) {",s,opt?"is_some":"is_ok"); g->indent++;
        Drop *mark=g->drops;
        Value a=as_string(g,val(arg(g,t,0),fmt(g,"%s.%s",s,opt?"val":"ok")),debug?spec:NULL);
        Text in=lines?"(\\n    ":"(",end=lines?",\\n)":")"; int more=lines?5:0;
        line(g,"%s = CLACK_STR(\"%s%s\", %d); %s(&%s, %s); clack_str_push_str(&%s, CLACK_STR(\"%s\", %d));",out.code,opt?"Some":"Ok",in,(opt?5:3)+more,one_to,out.code,a.code,out.code,end,lines?3:1);
        leave(g,mark);
        g->indent--; line(g,"} else {"); g->indent++;
        if (opt) line(g,"%s = CLACK_STR(\"None\", 4);",out.code);
        else {
            Value b=as_string(g,val(arg(g,t,1),fmt(g,"%s.err",s)),debug?spec:NULL);
            line(g,"%s = CLACK_STR(\"Err%s\", %d); %s(&%s, %s); clack_str_push_str(&%s, CLACK_STR(\"%s\", %d));",out.code,in,4+more,one_to,out.code,b.code,out.code,end,lines?3:1);
        }
        leave(g,mark);
        g->indent--; line(g,"}");
        return out;
    }
    if (user_type(g,t) || (generic(t,"Tuple") && known(t)) || (generic(t,"Map") && known(elem(g,t)))) {
        Value out=tmp(g,"String",NULL);
        line(g,"%s(&%s, %s);",shows_type(g,t,debug?spec:"?"),out.code,s);
        return out;
    }
    return fixed(g,t,strlen(t));
}
#include "messages.h"
static bool text_twice(const TypeExpr *t) {
    for (int i=0;i<2;i++) { while (t && t->kind==TY_INFER) t=t->inner; if (!t || t->kind!=TY_REF || t->is_mut) return false; t=t->inner; }
    while (t && t->kind==TY_INFER) t=t->inner;
    return t && t->kind==TY_NAMED && (eq(t->name,"String") || eq(t->name,"str"));
}
static int64_t array_lit_len(CG *g,Expr *e,Text want,Text mt) {
    if (is_arr(want)) return arr_len(g,want);
    if (is_arr(mt)) return arr_len(g,mt);
    if (e->kind==EXPR_ARRAY_LIT) return e->arg_count;
    if (e->kind==EXPR_ARRAY_REPEAT) {
        if (e->known && e->known->kind==TY_ARRAY && e->known->array_len>0) return e->known->array_len;
        Expr *count=e->arg_count>1?e->args[1]:e->rhs;
        if (!count && e->int_val>0) return e->int_val;
        if (count && count->kind==EXPR_INT && count->int_val>0) return count->int_val;
        if (count && (count->kind==EXPR_IDENT || count->kind==EXPR_PATH)) {
            Item *c=find(g->p->all_consts,g->p->const_count,last(path(g,count)));
            if (c && c->init_expr && c->init_expr->kind==EXPR_INT && c->init_expr->int_val>0) return c->init_expr->int_val;
        }
    }
    return -1;
}
static bool is_zero_code(Text c) {
    return c && (eq(c,"0") || eq(c,"false") || eq(c,"0.0") || eq(c,"0x0p+0") || eq(c,"INT64_C(0)") || eq(c,"UINT64_C(0)") || eq(c,"((uint8_t)0)") || eq(c,"((uint32_t)0)") || eq(c,"((int32_t)0)") || eq(c,"((size_t)0)"));
}
static Value vector_literal(CG *g,Expr *e,Text want) {
    bool is_lit=(e->kind==EXPR_ARRAY_LIT || e->kind==EXPR_ARRAY_REPEAT);
    Text mt=made(g,e);
    Text t=is_arr(want)?want:generic(want,"Vec")?want:mt;
    Text et=(is_arr(t) || generic(t,"Vec"))?arg(g,t,0):NULL;  /* the `<` of a `[Map<String, i64>; 1]` is that of the Map: its first element says what is in it */
    bool repeat=e->kind==EXPR_ARRAY_REPEAT || (e->kind==EXPR_MACRO_CALL && e->op==TOK_SEMI);
    Expr *first=e->arg_count?e->args[0]:e->lhs;
    if (!known(et) && first && text_twice(first->known)) et="&String";  /* `vec![&o]` of a `&String`: a list of places, not of copies */
    Value a=unit();
    if (first) a=part(g,first,known(et)?et:NULL);
    if (!known(et)) et=first?a.type:open_type(g,e,0,"i64");
    bool cut=false;
    for (int i=0;i<e->arg_count;i++) {
        Expr *sub=e->args[i]->kind==EXPR_UNARY?operand(e->args[i]):NULL;
        cut|=sub && (sub->lent_cut || clack_empty_list(sub) || (e->args[i]->kind==EXPR_UNARY && *et=='&' && is_arr(et+1) && i>0 && (!sub->known || sub->known->kind!=TY_ARRAY || sub->known->array_len!=arr_len(g,et+1))));
    }
    if (cut && list_pointer(et)) { et=slice_of(g,et); a=adapt(g,a,et,first); }  /* `&v` beside `&v[1..]` */
    else if (cut && *et=='&' && is_arr(et+1)) { et=fmt(g,"&[%s]",arg(g,et+1,0)); a=adapt(g,a,et,first); }
    if (first && !eq(et,a.type) && !(empty(et) && empty(a.type))) { error(g,e->span,"invalid vector element type"); return unit(); }
    int64_t alen=is_lit?array_lit_len(g,e,want,mt):-1;
    if (is_lit && !(want && generic(want,"Vec")) && stack_array_ok(g,et,alen)) {
        Text at=fmt(g,"Arr<%s,%lld>",et,(long long)alen);
        if (repeat) {
            bool all_zero=is_zero_code(a.code) || (first && first->kind==EXPR_INT && first->int_val==0) || (first && first->kind==EXPR_BOOL && !first->bool_val) || (first && first->kind==EXPR_ARRAY_REPEAT && is_arr(et) && first->lhs && first->lhs->kind==EXPR_INT && first->lhs->int_val==0);
            Value v=tmp(g,at,NULL);
            if (!all_zero) {
                Text iv=fresh(g),val_c=local(g,et,a.code).code;
                line(g,"for (size_t %s = 0; %s < (size_t)%lld; ++%s) %s.data[%s] = %s;",iv,iv,(long long)alen,iv,v.code,iv,val_c);
            }
            return v;
        }
        Text *items=arena_alloc(&g->mem,sizeof(Text)*(size_t)e->arg_count);
        items[0]=transfer(g,a).code;
        for (int i=1;i<e->arg_count;i++) {
            a=reading(g,e->args[i],et,true);
            if (!eq(a.type,et)) { error(g,e->span,"vector element type mismatch"); return unit(); }
            items[i]=transfer(g,a).code;
        }
        StrBuf init={0}; sb_push_str(&init,"{{ ");
        for (int i=0;i<e->arg_count;i++) { if (i) sb_push_str(&init,", "); sb_push_str(&init,items[i]); }
        sb_push_str(&init," }}");
        Value v=tmp(g,at,save(g,&init));
        return v;
    }
    t=fmt(g,"Vec<%s>",et);
    Value v=unit();
    if (repeat) {
        Expr *count=e->arg_count>1?e->args[1]:e->rhs;
        Value n=count?argument(g,count,"usize"):val("usize",literal(g,e->int_val,"usize"));
        v=tmp(g,t,fmt(g,"clack_vec_with_cap(sizeof(%s), %s)",storage(g,et),n.code));
        Text i=fresh(g);
        line(g,"for (size_t %s = 0; %s < %s; ++%s) {",i,i,n.code,i); g->indent++;
        Value item=local(g,et,duplicate(g,et,a.code));
        line(g,"((%s *)%s.data)[%s.len] = %s; ++%s.len;",storage(g,et),v.code,v.code,item.code,v.code);
        g->indent--; line(g,"}");
    } else {
        v=tmp(g,t,e->arg_count?fmt(g,"clack_vec_with_cap(sizeof(%s), %d)",storage(g,et),e->arg_count):
                  fmt(g,"clack_vec_new(sizeof(%s))",storage(g,et)));
        for (int i=0;i<e->arg_count;i++) {
        if (i) a=reading(g,e->args[i],et,true);
        if (!eq(a.type,et)) { error(g,e->span,"vector element type mismatch"); break; }
        line(g,"((%s *)%s.data)[%s.len] = %s; ++%s.len;",storage(g,et),v.code,v.code,transfer(g,a).code,v.code);
        }
    }
    return v;
}
/* Where in the map the key was found or put, for the parts of one `entry(k).or_insert(v)`. */
static Text slot_at(CG *g,const Expr *e) { for (struct Slot *s=e->slot?g->slots:NULL;s;s=s->up) if (eq(s->of,e->slot)) return s->at; return NULL; }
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
static struct Stay *stay_of(CG *g,Expr *e);
/* Stack-format a temporary integer `format!("{}", x)` key directly for Map operations (insert/get/contains/remove),
 * avoiding a heap allocation and immediate free on every map call! Preserves all overflow checks in `x`. */
static bool runs_through(CG *g,Expr *e); static bool has_loop(Expr *e);
static bool stack_map_key(CG *g,Expr *arg,Value *out) {
    if (!opt_on(g) || g->whole || !arg) return false;
    while (arg->kind==EXPR_UNARY && arg->op==TOK_AMP && !arg->is_mut_ref) arg=operand(arg);
    Expr *fmt_e=NULL; Item *inlined=NULL; Text pt=NULL;
    if (arg->kind==EXPR_MACRO_CALL && eq(arg->str_val,"format") && arg->arg_count==2 &&
        arg->args[0]->kind==EXPR_STR && eq(arg->args[0]->str_val,"{}")) {
        fmt_e=arg->args[1];
    } else if (arg->kind==EXPR_CALL && arg->arg_count==1 && arg->callee && (arg->callee->kind==EXPR_IDENT || arg->callee->kind==EXPR_PATH)) {
        Item *fn=function(g,path(g,arg->callee));
        if (fn && fn!=g->fn && !fn->is_extern_c && !fn->is_cell && !fn->generic_count && !fn->requires_count && !fn->ensures_count && eq(ret_type(g,fn,NULL),"String") &&
            fn->param_count==1 && fn->body && fn->body->kind==EXPR_BLOCK && !fn->body->stmt_count && fn->body->tail_expr &&
            fn->body->tail_expr->kind==EXPR_MACRO_CALL && eq(fn->body->tail_expr->str_val,"format") &&
            fn->body->tail_expr->arg_count==2 && fn->body->tail_expr->args[0]->kind==EXPR_STR && eq(fn->body->tail_expr->args[0]->str_val,"{}")) {
            pt=type(g,fn->params[0].type);
            if (integer(pt) && !strstr(pt,"128") && !eq(pt,"char")) {
                inlined=fn; fmt_e=fn->body->tail_expr->args[1];
            }
        }
    }
    if (!fmt_e || !runs_through(g,fmt_e) || has_loop(fmt_e)) return false;
    /* Emit into a scratch buffer first so non-integer expressions fall back cleanly without double-evaluation! */
    StrBuf tmp_out={0},*saved_out=g->out;
    Binding *saved_vars=g->vars; Drop *saved_drops=g->drops; Text saved_at=g->at_file; bool saved_dead=g->dead;
    int saved_err=g->diags->count;
    g->out=&tmp_out;
    bool ok=true;
    if (inlined) {
        Value av=eval(g,arg->args[0],pt);
        if (!av.code || !eq(av.type,pt) || g->drops!=saved_drops) ok=false;
        else {
            Value pval=local(g,pt,av.code);
            g->vars=NULL;
            bind(g,inlined->params[0].name,pval);
        }
    }
    Value v=ok?eval(g,fmt_e,NULL):unit();
    g->vars=saved_vars; g->out=saved_out;
    if (!ok || !v.code || !integer(v.type) || strstr(v.type,"128") || eq(v.type,"char") || g->drops!=saved_drops || g->diags->count!=saved_err) {
        g->drops=saved_drops; g->at_file=saved_at; g->dead=saved_dead; g->diags->count=saved_err;
        sb_free(&tmp_out);
        return false;
    }
    if (tmp_out.data) sb_push_str(g->out,tmp_out.data);
    sb_free(&tmp_out);
    Text buf=fresh(g),endp=fresh(g),ks=fresh(g);
    line(g,"char %s[24]; char *%s = %s(%s, (%s)(%s)); *%s = 0;",
        buf,endp,uns(v.type)?"clack_put_u64":"clack_put_i64",buf,uns(v.type)?"uint64_t":"int64_t",v.code,endp);
    line(g,"ClackString %s = {%s, (size_t)(%s - %s), 0};",ks,buf,endp,buf);
    *out=val("String",ks);
    return true;
}
static Value container_method(CG *g,Expr *e,Value x,Text n) {
    bool map=generic(x.type,"Map");
    Text et=elem(g,x.type),ct=storage(g,et),s=x.code;
    if (eq(n,"len")) { struct Stay *stay=e->kind==EXPR_METHOD_CALL && !x.one && generic(x.type,"Vec")?stay_of(g,operand(e)):NULL; return val("usize",stay?stay->len:fmt(g,"%s.len",s)); }
    if (eq(n,"is_empty")) return val("bool",fmt(g,"(%s.len == 0)",s));
    if (eq(n,"iter") || eq(n,"iter_mut") || eq(n,"into_iter")) return x;
    if (eq(n,"clone")) return copy_as(g,x,CLONE);
    if (map && eq(n,"keys")) return tmp(g,"Vec<String>",fmt(g,"clack_map_keys(&%s)",s));
    if (eq(n,"clear")) {
        if (map) { drop(g,x); line(g,"%s = %s;",s,empty_map(g,et)); }
        else {  /* the list keeps its room */
            if (managed(g,et)) {
                Text i=fresh(g);
                line(g,"for (size_t %s = 0; %s < %s.len; ++%s) {",i,i,s,i); g->indent++;
                drop(g,val(et,fmt(g,"((%s *)%s.data)[%s]",ct,s,i)));
                g->indent--; line(g,"}");
            }
            line(g,"clack_vec_clear(&%s);",s);
        }
        return unit();
    }
    if (!map) {
        if (eq(n,"capacity")) return val("usize",fmt(g,"%s.cap",s));
        if (eq(n,"sort") || eq(n,"sort_unstable")) {
            if (string(et)) line(g,"clack_vec_sort_str(&%s);",s);
            else if (wide(et)) line(g,"clack_vec_sort_wide(&%s, %s);",s,uns(et)?"false":"true");
            else if (integer(et) || floating(et) || eq(et,"bool"))
                line(g,"clack_vec_sort_num(&%s, %d);",s,floating(et)?2:integer(et) && !uns(et)?1:0);
            else error(g,e->span,fmt(g,"sort() puts numbers and text in order, not %s",et));
            return unit();
        }
        if (eq(n,"reverse")) { line(g,"clack_vec_reverse(&%s);",s); return unit(); }
        if (eq(n,"extend") && e->args[0]->kind==EXPR_METHOD_CALL && e->args[0]->of_range && e->args[0]->arg_count==1 && e->args[0]->args[0]->kind==EXPR_INT && !e->args[0]->args[0]->int_val && !managed(g,et)) {  /* copied from where it is */
            Expr *of=e->args[0]->callee?e->args[0]->callee:e->args[0]->lhs; Value from=deref(g,expr(g,of,x.type));
            if (eq(from.type,x.type)) { Text part=fresh(g); line(g,"ClackVec %s = %s;",part,from.code); line(g,"clack_vec_append(&%s, &%s);",s,part); return unit(); }
        }
        if (eq(n,"extend") || eq(n,"append")) {
            Value from=expr(g,e->args[0],x.type);
            bool lent=from.type && *from.type=='&';
            from=deref(g,from); settle(g,x.type,from.type);
            if (!eq(from.type,x.type)) { error(g,e->span,fmt(g,"%s() takes %s, found %s",n,x.type,from.type)); return unit(); }
            if (!lent || eq(n,"extend")) from=transfer(g,from);
            line(g,"clack_vec_append(&%s, &%s);",s,from.code);
            if (!lent || eq(n,"extend")) line(g,"clack_vec_drop(&%s);",from.code);
            return unit();
        }
    }
    int least,most; if (!clack_library_args(map?"Map":"Vec",n,&least,&most)) { no_method(g,e,x.type,n); return err_val(); }
    Value a=unit();
    if (open_itself(et) && e->arg_count && (eq(n,"push") || eq(n,"insert") || eq(n,"set") || eq(n,"resize"))) {  /* a `&x` that goes in stays a reference */
        Expr *in=e->args[e->arg_count-1];
        if (in->kind!=EXPR_INT) settle(g,et,hint(g,in));
    }
    if (e->arg_count) {
        bool map_key_op=map && (eq(n,"get") || eq(n,"contains") || eq(n,"contains_key") || eq(n,"has") || eq(n,"insert") || eq(n,"set") || eq(n,"remove"));
        if (!(map_key_op && stack_map_key(g,e->args[0],&a))) a=reading(g,e->args[0],map || eq(n,"join")?"String":(eq(n,"push") || eq(n,"contains")?et:"usize"),still_after(g,e,0));
    }
    if (!map && eq(n,"contains")) {
        settle(g,et,a.type);
        if (!eq(et,a.type)) { error(g,e->span,fmt(g,"contains() takes %s, found %s",et,a.type)); return val("bool","false"); }
        Value found=tmp(g,"bool","false"); Text i=fresh(g);
        line(g,"for (size_t %s = 0; !%s && %s < %s.len; ++%s) {",i,found.code,i,s,i); g->indent++;
        Drop *mark=g->drops;
        Value same=binary(g,e,TOK_EQEQ,val(et,fmt(g,"((%s *)%s.data)[%s]",ct,s,i)),val(et,a.code),false);
        line(g,"%s = %s;",found.code,same.code); leave(g,mark);
        g->indent--; line(g,"}");
        return found;
    }
    if (!map && eq(n,"slice")) {
        Text from=local(g,"usize",a.code).code,to=local(g,"usize",e->arg_count>1?reading(g,e->args[1],"usize",true).code:fmt(g,"%s.len",s)).code;
        line(g,"clack_assert_cond(%s <= %s && %s <= %s.len, \"slice out of bounds\", %s);",from,to,to,s,loc(g,e));
        Value out=tmp(g,fmt(g,"Vec<%s>",et),fmt(g,"clack_vec_new(sizeof(%s))",ct)); Text o=out.code;
        line(g,"clack_vec_reserve(&%s, %s - %s);",o,to,from);
        if (managed(g,et)) {
            Text i=fresh(g);
            line(g,"for (size_t %s = %s; %s < %s; ++%s) {",i,from,i,to,i); g->indent++;
            Drop *mark=g->drops; Text c=duplicate(g,et,fmt(g,"((%s *)%s.data)[%s]",ct,s,i));
            line(g,"((%s *)%s.data)[%s.len] = %s;",ct,o,o,c); line(g,"++%s.len;",o); leave(g,mark);
            g->indent--; line(g,"}");
        } else line(g,"if (%s < %s) { memcpy(%s.data, (%s *)%s.data + %s, (%s - %s) * sizeof(%s)); %s.len = %s - %s; }",from,to,o,ct,s,from,to,from,ct,o,to,from);
        return out;
    }
    if (eq(n,"reserve")) { line(g,"clack_vec_reserve(&%s, %s);",s,a.code); return unit(); }
    /* Only for the library itself (Arc, MutexGuard): a second name for the same elements, and one name less for them. */
    if (!map && eq(n,"alias__")) return tmp(g,fmt(g,"Vec<%s>",et),s);
    if (!map && eq(n,"forget__")) { line(g,"%s = clack_vec_new(sizeof(%s));",s,ct); return unit(); }
    if (eq(n,"truncate") || eq(n,"resize")) {
        Text to=local(g,"usize",a.code).code;
        Value v=unit();
        if (eq(n,"resize")) {  /* it may be an element that goes */
            v=argument(g,e->args[1],et);
            settle(g,et,v.type);
            if (!eq(et,v.type)) { error(g,e->span,fmt(g,"type mismatch: this holds %s, and %s goes into it",et,v.type)); return unit(); }
        }
        if (managed(g,et)) {
            line(g,"while (%s.len > %s) {",s,to); g->indent++;
            line(g,"--%s.len;",s); drop(g,val(et,fmt(g,"((%s *)%s.data)[%s.len]",ct,s,s)));
            g->indent--; line(g,"}");
        } else line(g,"if (%s.len > %s) %s.len = %s;",s,to,s,to);
        if (eq(n,"truncate")) return unit();
        Text one=local(g,et,v.code).code;
        line(g,"if (%s.len < %s) clack_vec_reserve(&%s, %s - %s.len);",s,to,s,to,s);
        line(g,"while (%s.len < %s) {",s,to); g->indent++;
        Drop *mark=g->drops; Text c=duplicate(g,et,one);
        line(g,"((%s *)%s.data)[%s.len] = %s;",ct,s,s,c); line(g,"++%s.len;",s); leave(g,mark);
        g->indent--; line(g,"}");
        return unit();
    }
    if (eq(n,"swap")) {
        Value b=reading(g,e->args[1],"usize",true);
        Text i=local(g,"usize",a.code).code,j=local(g,"usize",b.code).code,k=fresh(g);
        line(g,"clack_bounds_check(%s, %s.len, %s);",i,s,loc(g,e)); line(g,"clack_bounds_check(%s, %s.len, %s);",j,s,loc(g,e));
        line(g,"%s %s = ((%s *)%s.data)[%s];",ct,k,ct,s,i);
        line(g,"((%s *)%s.data)[%s] = ((%s *)%s.data)[%s];",ct,s,i,ct,s,j);
        line(g,"((%s *)%s.data)[%s] = %s;",ct,s,j,k);
        return unit();
    }
    if (!map && (eq(n,"remove") || eq(n,"swap_remove"))) {
        Text i=local(g,"usize",a.code).code;
        line(g,"clack_bounds_check(%s, %s.len, %s);",i,s,loc(g,e));
        Value out=tmp(g,et,fmt(g,"((%s *)%s.data)[%s]",ct,s,i));
        line(g,"--%s.len;",s);
        if (eq(n,"remove")) line(g,"memmove((%s *)%s.data + %s, (%s *)%s.data + %s + 1, (%s.len - %s) * sizeof(%s));",ct,s,i,ct,s,i,s,i,ct);
        else line(g,"((%s *)%s.data)[%s] = ((%s *)%s.data)[%s.len];",ct,s,i,ct,s,s);
        return out;
    }
    if (!map && eq(n,"concat")) {
        if (string(et)) return tmp(g,"String",fmt(g,"clack_str_join(%s, CLACK_STR(\"\", 0))",s));
        Text lt=et && *et=='&'?fmt(g,"%s",behind_type(g,et)):et;
        if (!generic(lt,"Vec") && lt && *lt!='[') { error(g,e->span,"concat requires a list of strings or of lists"); return unit(); }
        Text of=elem(g,lt),kt=storage(g,of),i=fresh(g),k=fresh(g),in=lt==et?fmt(g,"((ClackVec *)%s.data)[%s]",s,i):behind(g,val(et,fmt(g,"((%s *)%s.data)[%s]",storage(g,et),s,i))).code;
        Value out=tmp(g,fmt(g,"Vec<%s>",of),fmt(g,"clack_vec_new(sizeof(%s))",kt)); Text o=out.code;
        line(g,"for (size_t %s = 0; %s < %s.len; ++%s) {",i,i,s,i); g->indent++;
        line(g,"clack_vec_reserve(&%s, %s.len);",o,in);
        line(g,"for (size_t %s = 0; %s < %s.len; ++%s) {",k,k,in,k); g->indent++;
        Drop *mark=g->drops; Text part=fmt(g,"((%s *)%s.data)[%s]",kt,in,k);
        if (managed(g,of)) part=duplicate(g,of,part);
        line(g,"((%s *)%s.data)[%s.len] = %s; ++%s.len;",kt,o,o,part,o); leave(g,mark);
        g->indent--; line(g,"}"); g->indent--; line(g,"}");
        return out;
    }
    if (eq(n,"join")) {
        if (et && *et=='&' && string(et+1)) {  /* a list of `&String` */
            Value out=tmp(g,"String","clack_str_new()"); Text i=fresh(g);
            line(g,"for (size_t %s = 0; %s < %s.len; ++%s) {",i,i,s,i); g->indent++;
            line(g,"if (%s) clack_str_push_str(&%s, %s);",i,out.code,a.code);
            line(g,"clack_str_push_str(&%s, *((%s *)%s.data)[%s]);",out.code,ctype(g,et),s,i); g->indent--; line(g,"}");
            return out;
        }
        if (!string(et)) { error(g,e->span,"join requires a vector of strings"); return unit(); }
        return tmp(g,"String",fmt(g,"clack_str_join(%s, %s)",s,a.code));
    }
    if (map && e->slot && eq(n,"contains_key")) {
        struct Slot *one=arena_alloc(&g->mem,sizeof(*one)); *one=(struct Slot){e->slot,fresh(g),g->slots}; g->slots=one;
        line(g,"%s *%s = clack_map_get_raw(&%s, %s);",ct,one->at,s,a.code);
        return val("bool",fmt(g,"(%s != NULL)",one->at));
    }
    if (map && eq(n,"remove")) drop_element(g,e,x,a);
    if (map && (eq(n,"contains") || eq(n,"contains_key") || eq(n,"has") || eq(n,"remove")))
        return tmp(g,"bool",fmt(g,"clack_map_%s(&%s, %s)",eq(n,"remove")?"remove":"contains",s,a.code));
    if (eq(n,"push") || eq(n,"insert") || eq(n,"set")) {
        Text there=map?slot_at(g,e):NULL; struct Slot *slots=g->slots;
        Value v=e->arg_count>1?reading(g,e->args[1],et,true):a; to_keep(g,v,e); g->slots=slots;  /* the value may have the same `entry` in it, by way of a closure */
        settle(g,et,v.type);
        if (!eq(et,v.type)) { error(g,e->span,fmt(g,"type mismatch: this holds %s, and %s goes into it",et,v.type)); return unit(); }
        v=transfer(g,v);
        if ((map && !there) || eq(n,"set")) drop_element(g,e,x,a);
        if (map) {
            if (!managed(g,v.type)) v=local(g,v.type,v.code);  /* a place to read it from */
            else if (v.fixed) v=local(g,v.type,v.code);
            if (there) line(g,"%s = clack_map_add_raw(&%s, %s, &%s);",there,s,a.code,v.code);
            else line(g,"clack_map_set_raw(&%s, %s, &%s);",s,a.code,v.code);
        }
        else if (eq(n,"push")) {
            struct Fill *f=g->fills; while (f && f->push!=e) f=f->next;
            if (f) {
                line(g,"%s[%s++] = %s;",f->out,f->at,v.code); if (f->seen) line(g,"%s.len = %s;",s,f->at);
                return unit();
            }
            line(g,"if (CLACK_UNLIKELY(%s.len >= %s.cap)) clack_vec_grow(&%s, sizeof(%s));",s,s,s,ct);
            line(g,"((%s *)%s.data)[%s.len] = %s; ++%s.len;",ct,s,s,v.code,s);  /* the value may read the length: C does not say which comes first in one statement */
        }
        else if (eq(n,"insert")) {
            Text at=local(g,"usize",a.code).code;
            if (!managed(g,v.type)) v=local(g,v.type,v.code);  /* it may be an element that moves */
            line(g,"clack_assert_cond(%s <= %s.len, \"insert index out of bounds\", %s);",at,s,loc(g,e));
            line(g,"if (%s.len >= %s.cap) clack_vec_grow(&%s, sizeof(%s));",s,s,s,ct);
            line(g,"memmove((%s *)%s.data + %s + 1, (%s *)%s.data + %s, (%s.len - %s) * sizeof(%s)); ++%s.len;",ct,s,at,ct,s,at,s,at,ct,s);
            line(g,"((%s *)%s.data)[%s] = %s;",ct,s,at,v.code);
        }
        else line(g,"((%s *)%s.data)[clack_bounds_check(%s, %s.len, %s)] = %s;",ct,s,a.code,s,loc(g,e),v.code);
        return unit();
    }
    if (eq(n,"get") || eq(n,"pop") || eq(n,"first") || eq(n,"last")) {
        /* What it holds is read where it is, and copied for who keeps it. What `pop` gives is nobody else's any more. */
        Text ot=fmt(g,e->lends==LENDS_PLACE?"Option<&%s>":"Option<%s>",et);
        Value opt=eq(n,"pop")?tmp(g,ot,NULL):local(g,ot,NULL);
        if (e->lends==LENDS_PLACE && strstr(s,"cl_t")) g->lent_tmp=true;
        if (e->lends==LENDS_PLACE) {  /* where the element is, not a second one */
            Text at=eq(n,"last")?fmt(g,"(%s.len - 1)",s):a.code;
            if (map) line(g,"%s.val = clack_map_get_raw(&%s, %s);",opt.code,s,a.code);
            else line(g,"%s.val = %s < %s.len ? &((%s *)%s.data)[%s] : NULL;",opt.code,at,s,ct,s,at);
            line(g,"%s.is_some = %s.val != NULL;",opt.code,opt.code);
        } else if (map) {
            Text p=fresh(g);
            line(g,"%s *%s = clack_map_get_raw(&%s, %s);",ct,p,s,a.code);
            line(g,"%s.is_some = (%s != NULL);",opt.code,p);
            line(g,"if (%s) %s.val = *%s;",p,opt.code,p);
        } else if (eq(n,"pop")) line(g,"if ((%s.is_some = %s.len != 0)) %s.val = ((%s *)%s.data)[--%s.len];",opt.code,s,opt.code,ct,s,s);
        else {
            Text idx=eq(n,"last")?fmt(g,"(%s.len - 1)",s):a.code;
            line(g,"%s.is_some = (%s < %s.len);",opt.code,idx,s);
            line(g,"if (%s.is_some) %s.val = ((%s *)%s.data)[%s];",opt.code,opt.code,ct,s,idx);
        }
        return opt;
    }
    no_method(g,e,x.type,n);
    return err_val();
}
static Value format_args(CG *g,Expr *e,int start,Text onto);
static int mentions(Expr *e,Text name);
static bool rebound(Expr *e,Text name,bool value);
static Expr *start_of(CG *g,Expr *e);
/* `s.push_str(&format!(..))`: written where it goes, when nothing in it reads s. */
static bool format_onto(CG *g,Expr *e,Value x) {
    Expr *m=e->args[0]; while (m && m->kind==EXPR_UNARY && m->op==TOK_AMP) m=operand(m);
    if (!m || m->kind!=EXPR_MACRO_CALL || !m->arg_count || m->args[0]->kind!=EXPR_STR || x.fixed) return false;
    Text n=last(m->method_name?m->method_name:path(g,m)); if (!*n && m->callee) n=last(path(g,m->callee)); if (!*n && m->lhs) n=last(path(g,m->lhs));
    if (!eq(n,"format") && !eq(n,"format!")) return false;
    Expr *root=start_of(g,e->lhs?e->lhs:e->callee?e->callee:e->rhs); Text name=root?last(path(g,root)):NULL;
    if (!name || !*name || strstr(m->args[0]->str_val?m->args[0]->str_val:"",name)) return false;
    for (int i=1;i<m->arg_count;i++) if (!still(g,m->args[i]) || mentions(m->args[i],name)) return false;
    format_args(g,m,0,x.code);
    return true;
}
static Value string_method(CG *g,Expr *e,Value x,Text n,Text expected) {
    Text s=x.code;
    int takes,most;  /* the type checker has said so already, where it knew that this is a String */
    if (eq(n,"to_owned")) n="to_string";
    if (!clack_library_args("String",n,&takes,&most)) {
        g->failed=true;
        if (g->diags) diag_add(g->diags,DIAG_ERROR,"CL6001",e->span,fmt(g,"String has no method '%s'",n),clack_std_dir_note(n));
        return err_val();
    }
    if (e->arg_count<takes || e->arg_count>most) { error(g,e->span,fmt(g,"String method '%s' takes %d argument%s",n,takes,takes==1?"":"s")); return unit(); }
    if (eq(n,"len")) return val("usize",fmt(g,"%s.len",s));
    if (eq(n,"is_empty")) return val("bool",fmt(g,"(%s.len == 0)",s));
    if (eq(n,"as_str")) return x;
    if (eq(n,"as_bytes") || eq(n,"bytes")) {
        /* The bytes of the string itself: whoever keeps them or changes them gets a copy. */
        if (x.fixed && e->callee && literal_bytes(e)) { Value v=val("Vec<u8>",fmt(g,"(*&%s)",lasting(g,e,"Vec<u8>",NULL))); v.seen=1; return v; }
        Value v=local(g,"Vec<u8>",fmt(g,"{(uint8_t *)%s.data, %s.len, %s.len, 1}",s,s,s)); v.seen=x.seen;
        if (strstr(s,"cl_t")) g->lent_tmp=true;
        return v;
    }
    if (eq(n,"parse_i64") || eq(n,"parse_f64") || eq(n,"parse_f32")) {
        Text t=n+6;
        bool res=result(expected) || result(hint(g,e));
        Value r=tmp(g,res?fmt(g,"Result<%s,String>",t):fmt(g,"Option<%s>",t),NULL);
        line(g,"%s.%s = clack_str_%s(%s, &%s.%s);",r.code,res?"is_ok":"is_some",n,s,r.code,res?"ok":"val");
        if (res) line(g,"if (!%s.is_ok) %s.err = CLACK_STR(\"invalid %s\", %zu);",r.code,r.code,t,strlen(t)+8);
        if ((!option(expected) && !result(expected) && eq(hint(g,e),t)) || eq(expected,t)) return unwrapped(g,r,e,false);
        r.given=!option(hint(g,e)) && !result(hint(g,e));
        return r;
    }
    if (eq(n,"push_str") && format_onto(g,e,x)) return unit();
    if (eq(n,"clear")) return tmp(g,"()",fmt(g,"clack_str_clear(&%s)",s));
    if (eq(n,"write_fmt")) {  /* what write! is: a text cannot fail to grow */
        if (!format_onto(g,e,x)) line(g,"clack_str_push_str(&%s, %s);",s,reading(g,e->args[0],NULL,false).code);
        return tmp(g,"Result<(),String>","{ .is_ok = true }");
    }
    bool parts=e->packed && (eq(n,"lines") || eq(n,"split"));  /* whoever has the list keeps it whole */
    Text args=s,part_codes[2]={"0","0"};
    for (int i=0;i<e->arg_count;i++) {
        Value a=reading(g,e->args[i],NULL,still_after(g,e,i));
        if (eq(a.type,"char")) {
            if (eq(n,"push")) { line(g,"clack_str_push_rune(&%s, %s);",s,a.code); return unit(); }
            Expr *c=e->args[i];
            if (c->kind==EXPR_CHAR && c->int_val>0 && c->int_val<128) { char one[2]={(char)c->int_val,0}; a=fixed(g,arena_strdup(&g->mem,one),1); }
            else a=as_string(g,a,NULL);
        }
        else {
            Value l=deref(g,a); Text one=(is_arr(l.type) || generic(l.type,"Vec") || (l.type && *l.type=='['))?elem(g,l.type):NULL;
            if (eq(one,"char") && !i) {  /* any of these characters */
                Text lv=is_arr(l.type)?fmt(g,"(ClackVec){ (uint8_t *)(%s).data, (size_t)%lld, 0, sizeof(uint32_t) }",l.code,(long long)arr_len(g,l.type)):l.code;
                bool split=eq(n,"split"),there=eq(n,"contains"),starts_=eq(n,"starts_with"),ends_=eq(n,"ends_with"),last_=eq(n,"rfind");
                if (split) { line(g,"ClackVec clack_std_pure_split_set(ClackString, ClackVec, bool);"); return tmp(g,"Vec<String>",fmt(g,"clack_std_pure_split_set(%s, %s, %s)",s,lv,e->text==TEXT_VIEW?"true":"false")); }
                if (there || starts_ || ends_ || last_ || eq(n,"find")) {
                    line(g,"int64_t clack_std_pure_find_set(ClackString, ClackVec, int);");
                    Text at=local(g,"i64",fmt(g,"clack_std_pure_find_set(%s, %s, %d)",s,lv,starts_?1:ends_?2:last_?3:0)).code;
                    if (there || starts_ || ends_) return val("bool",fmt(g,"(%s >= 0)",at));
                    Text t=option(expected)?expected:hint(g,e);
                    return option(t)?tmp(g,t,fmt(g,"{ .is_some = %s >= 0, .val = (%s)%s }",at,storage(g,arg(g,t,0)),at)):val("i64",at);
                }
            }
        }
        args=join_arg(g,args,a.code);
        if (i<2) part_codes[i]=a.code;
    }
    bool view=e->text==TEXT_VIEW;
    if (e->streamed && (view || parts) && (eq(n,"lines") || eq(n,"split"))) {
        g->cut=fresh(g); line(g,"ClackCut %s = clack_cut%s(%s);",g->cut,eq(n,"lines")?"_lines":"",args);
        return fixed(g,"",0);
    }
    if (view && clack_trims(n)) return tmp(g,"String",fmt(g,"clack_str_trimmed%s(%s)",n+4,args));
    if (eq(n,"slice")) {
        Text from=local(g,"usize",part_codes[0]).code,to=local(g,"usize",e->arg_count>1?part_codes[1]:fmt(g,"%s.len",s)).code;
        line(g,"clack_assert_cond(%s <= %s && %s <= %s.len, \"slice out of bounds\", %s);",from,to,to,s,loc(g,e));
        if (e->of_range) line(g,"clack_assert_cond(clack_str_edge(%s, %s) && clack_str_edge(%s, %s), \"a text is cut in the middle of a character\", %s);",s,from,s,to,loc(g,e));
        args=fmt(g,"%s, %s, %s",s,from,to);
        if (view) return tmp(g,"String",fmt(g,"clack_str_part(%s)",args));
    }
    if (eq(n,"find") || eq(n,"rfind")) {
        Value i=tmp(g,"i64",fmt(g,"clack_str_%s(%s)",n,args));
        Text t=option(expected)?expected:hint(g,e);
        if (option(t)) return tmp(g,t,fmt(g,"{ .is_some = %s >= 0, .val = (%s)%s }",i.code,storage(g,arg(g,t,0)),i.code));
        return i;
    }
    if (eq(n,"to_lowercase") || eq(n,"to_uppercase")) {
        line(g,"ClackString clack_std_pure_case(ClackString, bool);");
        return tmp(g,"String",fmt(g,"clack_std_pure_case(%s, %s)",s,eq(n,"to_uppercase")?"true":"false"));
    }
    if (eq(n,"to_string")) n="clone";
    if (eq(n,"push") || eq(n,"push_str")) return tmp(g,"()",fmt(g,"clack_str_%s(&%s)",eq(n,"push")?"push_char":"push_str",args));
    Text ret="String";
    if (eq(n,"contains") || eq(n,"starts_with") || eq(n,"ends_with") || eq(n,"eq")) ret="bool";
    if (eq(n,"split") || eq(n,"lines")) ret="Vec<String>";
    if (eq(n,"chars")) ret="Vec<char>";
    return tmp(g,ret,fmt(g,"clack_str_%s%s(%s)",ident(g,n),view && *ret=='V'?"_parts":parts?"_packed":"",args));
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
        Text data=i==4?fmt(g,"clack_json_text(%s)",s):fmt(g,"%s->u.%c",s," bif"[i]);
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
    int takes,most;
    if (eq(n,"array_get")) n="at"; else if (eq(n,"object_get")) n="get";  /* their names in std::json */
    fn=n;
    if (!clack_library_args("Json",n,&takes,&most)) { error(g,e->span,fmt(g,"Json has no method '%s'",n)); return err_val(); }
    if (e->arg_count<takes || e->arg_count>most) { error(g,e->span,fmt(g,"Json method '%s' takes %d argument%s",n,takes,takes==1?"":"s")); return unit(); }
    for (int i=0;i<e->arg_count;i++) {
        Value a=reading(g,e->args[i],NULL,still_after(g,e,i));
        if (!i && (eq(n,"at") || eq(n,"get") || eq(n,"has") || eq(n,"remove") || eq(n,"set"))) {
            Text t=deref(g,a).type; bool place=eq(n,"at");
            if (known(t) && (place?!integer(t):!string(t) && !a.given)) { error(g,e->args[i]->span,fmt(g,"Json method '%s' takes %s, found %s",n,place?"a number, the place in the list":"the name of a key",t)); return unit(); }
        }
        if ((eq(n,"push") || eq(n,"set")) && i==e->arg_count-1) {
            a=deref(g,a);
            if (option(a.type) && a.given) a=unwrapped(g,a,e,false);
            if (!eq(a.type,"Json")) { error(g,e->args[i]->span,fmt(g,"a Json takes a Json here, found %s: make one with std::Json::str, int, float or bool",a.type)); return unit(); }
            a=transfer(g,a);
        }
        args=join_arg(g,args,a.code);
    }
    if (eq(n,"push")) { fn="array_push"; ret="()"; }
    if (eq(n,"set")) { fn="object_set"; ret="()"; }
    if (eq(n,"get")) fn="object_get";
    if (eq(n,"has")) { fn="object_has"; ret="bool"; }
    if (eq(n,"remove")) { fn="object_remove"; ret="bool"; }
    if (eq(n,"at")) fn="array_get";
    if (eq(n,"keys")) ret="Vec<String>";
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
/* What a number can do: `x.sqrt()` is `std::math::sqrt(x)`. */
static bool number_method(CG *g,Expr *e,Value x,Text n,Value *out) {
    static const struct { Text name,c; } fns[]={{"ln","log"},{"powf","pow"},{"powi","clack_powi"},{"abs","fabs"},{"min","fmin"},{"max","fmax"},{"mul_add","fma"}};
    int least,most; Text t=x.type;
    if (eq(t,"char") && !e->arg_count && (eq(n,"to_uppercase") || eq(n,"to_lowercase"))) {
        line(g,"ClackString clack_std_pure_char_case(uint32_t, bool);");
        *out=tmp(g,"String",fmt(g,"clack_std_pure_char_case(%s, %s)",x.code,eq(n,"to_uppercase")?"true":"false")); return true;
    }
    if (!clack_library_args(t,n,&least,&most) || most!=e->arg_count || eq(n,"clone") || eq(n,"to_string") || starts(n,"wrapping_")) return false;
    x=e->arg_count?copy(g,x):x;
    Value a=e->arg_count?reading(g,e->args[0],eq(n,"powi")?"i64":eq(n,"pow")?"u32":t,e->arg_count<2 || still_after(g,e,0)):unit();
    Value b=e->arg_count>1?reading(g,e->args[1],t,true):unit();
    if (e->arg_count && !eq(n,"powi") && !eq(n,"pow") && (!eq(a.type,t) || (e->arg_count>1 && !eq(b.type,t)))) {
        error(g,e->span,fmt(g,"%s.%s() takes %s, found %s",t,n,t,eq(a.type,t)?b.type:a.type)); *out=x; return true;
    }
    if (integer(t) || eq(n,"clamp")) {
        if (eq(n,"abs")) {
            if (uns(t)) { *out=x; return true; }
            *out=tmp(g,t,x.code); line(g,"if (%s < 0) {",out->code); g->indent++;
            line(g,"%s = %s;",out->code,binary(g,e,TOK_MINUS,val(t,"0"),*out,false).code); g->indent--; line(g,"}");
        } else if (eq(n,"clamp")) {
            line(g,"clack_assert_cond(%s <= %s, \"clamp: the lower limit is above the upper one\", %s);",a.code,b.code,loc(g,e));
            *out=tmp(g,t,fmt(g,"%s < %s ? %s : (%s > %s ? %s : %s)",x.code,a.code,a.code,x.code,b.code,b.code,x.code));
        } else if (eq(n,"pow")) {
            bool u=uns(t); int bits=(int)strtol(t+1,NULL,10); if (!bits) bits=64;
            if (wide(t)) { *out=tmp(g,t,fmt(g,"clack_pow_%s(%s, (uint64_t)%s, %s)",t,x.code,a.code,loc(g,e))); return true; }
            Value r=tmp(g,u?"u64":"i64",fmt(g,"clack_pow_%s64(%s, (uint64_t)%s, %s)",u?"u":"i",x.code,a.code,loc(g,e)));
            if (bits<64) {
                Text fits=u?fmt(g,"%s <= UINT%d_MAX",r.code,bits):fmt(g,"%s >= INT%d_MIN && %s <= INT%d_MAX",r.code,bits,r.code,bits);
                line(g,"clack_assert_cond(%s, \"integer overflow in %s pow\", %s);",fits,t,loc(g,e));
            }
            *out=val(t,fmt(g,"((%s)(%s))",ctype(g,t),r.code));
        } else *out=tmp(g,t,fmt(g,"%s %s %s ? %s : %s",x.code,eq(n,"min")?"<":">",a.code,x.code,a.code));
        return true;
    }
    if (starts(n,"is_")) { *out=val("bool",fmt(g,"(is%s(%s) != 0)",eq(n,"is_infinite")?"inf":n+3,x.code)); return true; }
    Text c=n;
    for (size_t i=0;i<sizeof(fns)/sizeof(fns[0]);i++) if (eq(n,fns[i].name)) c=fns[i].c;
    Text args=x.code;
    if (e->arg_count) args=join_arg(g,args,a.code);
    if (e->arg_count>1) args=join_arg(g,args,b.code);
    *out=val(t,fmt(g,"%s%s(%s)",c,eq(t,"f32")?"f":"",args));
    if (e->arg_count) *out=tmp(g,t,out->code);
    return true;
}
static bool bytes_of(Expr *e) { return e && e->kind==EXPR_METHOD_CALL && (eq(e->method_name,"as_bytes") || eq(e->method_name,"bytes")); }
static bool args_change(CG *g,Expr *e,Expr *on,Text t);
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
            if (is_found(g,recv)) context="Option<usize>";
            if (eq(inner,"get") || eq(inner,"at")) context="Option<Json>";
            if (eq(inner,"parse_i64") || eq(inner,"parse_f64") || eq(inner,"parse_f32") || starts(inner,"as_"))
                context=eq(n,"is_ok") || eq(n,"is_err")?"Result<_,String>":"Option<_>";
        }
    }
    Value on=expr(g,recv,context),x=deref(g,on);
    if (is_err_type(x.type)) return err_val();
    if (bytes_of(recv) && !x.movable && clack_mutates_receiver(n)) x=on=copy(g,x);
    Text t=x.type,s=x.code;
    if (generic(t,"JoinHandle") && !e->arg_count && (eq(n,"abort") || eq(n,"is_finished") || eq(n,"raw__"))) {
        if (eq(n,"raw__")) return local(g,"i64",fmt(g,"(int64_t)(intptr_t)%s.p",s));
        if (eq(n,"abort")) { line(g,"clack_task_abort(%s);",s); return unit(); }
        return local(g,"bool",fmt(g,"clack_task_is_finished(%s)",s));
    }
    if (sync_fn(t,n)) return sync_method(g,e,e->args,e->arg_count,x,sync_fn(t,n));
    if (e->arg_count==1 && (eq(n,"get") || eq(n,"get_mut")) && serde_type(user_type(g,t),"Value") && integer(type_of(g,e->args[0]))) n=eq(n,"get")?"item__":"item_mut__";
    if (integer(t) && !wide(t) && !eq(t,"char") && e->arg_count==1 && (eq(n,"rotate_right") || eq(n,"rotate_left"))) {
        bool rr=eq(n,"rotate_right");
        Value xv=copy(g,x), rv=reading(g,e->args[0],"u32",true);
        int bits=(int)strtol(t+1,NULL,10);
        Text ut=bits?fmt(g,"uint%d_t",bits):"size_t";
        Text nb=bits?fmt(g,"%du",bits):"(uint32_t)(sizeof(size_t) * 8u)";
        Text mk=bits?fmt(g,"%du",bits-1):"(uint32_t)(sizeof(size_t) * 8u - 1u)";
        Text sv=local(g,"u32",fmt(g,"((uint32_t)(%s) & %s)",rv.code,mk)).code;
        Text uv=fresh(g); line(g,"%s %s = (%s)(%s);",ut,uv,ut,xv.code);
        return tmp(g,t,fmt(g,"((%s)(%s ? ((%s)(%s %s %s) | (%s)(%s %s (%s - %s))) : %s))",
            ctype(g,t),sv,ut,uv,rr?">>":"<<",sv,ut,uv,rr?"<<":">>",nb,sv,uv));
    }
    Item *fn=method(g,t,n);
    if (fn) return user_call(g,e,fn,t,on.type && *on.type=='&'?on:x);  /* a reference stays one: what it refers to is not copied */
    if (eq(t,"Ordering")) {  /* its type was not known earlier */
        static Text const ours[]={"is_lt","is_le","is_gt","is_ge","is_eq","is_ne","reverse","then",NULL};
        for (int i=0;ours[i];i++) if (eq(n,ours[i]) && e->arg_count==(i==7)) return order_method(g,x,fmt(g,"%%%s",n),e->arg_count?e->args[0]:NULL);
    }
    if (eq(n,"unwrap") || eq(n,"expect") || eq(n,"unwrap_err")) return unwrap_call(g,x,e,eq(n,"unwrap_err"));
    if (eq(n,"is_some") || eq(n,"is_none") || eq(n,"is_ok") || eq(n,"is_err")) {
        if (!option(t) && !result(t) && !eq(t,"Json")) {
            error(g,e->span,"predicate requires an Option or Result value");
            return val("bool","false");
        }
        Text pred=option(t)?fmt(g,text_option(g,t)?"(%s.is_some != 0)":"%s.is_some",s):result(t)?fmt(g,"%s.is_ok",s):eq(t,"Json")?fmt(g,"(%s != NULL)",s):"true";
        return val("bool",fmt(g,"%s%s",eq(n,"is_none") || eq(n,"is_err")?"!":"",pred));
    }
    if (eq(n,"unwrap_or") && e->arg_count) {
        if (!option(t) && !result(t)) {
            if (eq(t,"Json")) {
                if (!still(g,e->args[0])) { x=copy(g,x); s=x.code; }
                Value a=argument(g,e->args[0],"Json");
                return local(g,t,fmt(g,"%s ? %s : %s",s,s,a.code));
            }
            return x;
        }
        Text v=arg(g,t,0);
        if (!still(g,e->args[0])) { x=copy(g,x); s=x.code; }
        Value a=argument(g,e->args[0],v);
        return local(g,v,fmt(g,"%s.%s ? %s.%s : %s",s,option(t)?"is_some":"is_ok",s,option(t)?"val":"ok",a.code));
    }
    if ((option(t) || result(t)) && !eq(n,"clone")) {
        Nearest near=nearest_method(g,t,n); if (!x.given && near.best && !eq(near.best,n) && !clack_is_library_method(n)) { no_method(g,e,t,n); return err_val(); }
        x=eq(n,"to_string")?unwrapped(g,x,e,false):given(g,x,e,NULL); t=x.type; s=x.code;  /* their one method that is the value's own */
    }
    if (eq(n,"to_string") && !string(t)) return as_string(g,x,NULL);
    if (!x.movable && !x.fixed && e->arg_count && !clack_mutates_receiver(n) && args_change(g,e,recv,t)) { x=copy(g,x); s=x.code; }
    if (string(t)) return string_method(g,e,x,n,want);
    if (eq(t,"Json")) return json_method(g,e,x,n,want);
    /* the list itself, not a copy that ends here */
    if (is_arr(t)) {
        Text et=arg(g,t,0),ct=storage(g,et); int64_t alen=arr_len(g,t);
        if (eq(n,"len") && !e->arg_count) return val("usize",fmt(g,"((size_t)%lld)",(long long)alen));
        if (eq(n,"is_empty") && !e->arg_count) return val("bool",alen?"false":"true");
        if (eq(n,"clone") && !e->arg_count) return copy_as(g,x,CLONE);
        if (eq(n,"into_iter") && !e->arg_count) return x;
        if (eq(n,"iter") || eq(n,"iter_mut") || eq(n,"as_slice") || eq(n,"as_mut_slice")) {
            Value lv=local(g,fmt(g,"Vec<%s>",et),fmt(g,"(ClackVec){ (uint8_t *)(%s).data, (size_t)%lld, 0, sizeof(%s) }",s,(long long)alen,ct));
            lv.seen=x.seen;
            if (want && a_slice(want)) return val(fmt(g,"&[%s]",et),lv.code);
            if (want && *want=='&') return val(fmt(g,"&Vec<%s>",et),fmt(g,"&(%s)",lv.code));
            return val(fmt(g,"&[%s]",et),lv.code);
        }
        Value lv=local(g,fmt(g,"Vec<%s>",et),fmt(g,"(ClackVec){ (uint8_t *)(%s).data, (size_t)%lld, 0, sizeof(%s) }",s,(long long)alen,ct));
        lv.seen=x.seen;
        return container_method(g,e,lv,n);
    }
    if ((generic(t,"Vec") || generic(t,"Map")) && want && *want=='&' && (eq(n,"iter") || eq(n,"iter_mut") || eq(n,"as_slice"))) {
        if (on.type && *on.type=='&') return on;
        if (!x.movable && !x.fixed) return val(fmt(g,"&%s",t),fmt(g,"(&%s)",s));
    }
    if (generic(t,"Vec") || generic(t,"Map")) return container_method(g,e,x,n);
    if (eq(n,"clone")) return copy_as(g,x,CLONE);
    Value done;
    if ((integer(t) || floating(t)) && number_method(g,e,x,n,&done)) return done;
    if (eq(t,"usize") && eq(n,"is_null") && !e->arg_count) return val("bool",fmt(g,"(%s == 0)",x.code));  /* a raw pointer */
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
    no_method(g,e,t,n);
    return open_itself(t)?val(open_type(g,e,90,"i64"),"0"):err_val();  /* what it gives is known once its value is, in another turn */
}

/* Texts and whole numbers that go one after the other onto a String: room for all of them is made once. */
typedef struct { StrBuf text, code, need; size_t room; int numbers; } Pieces;  /* `need`: what the numbers take up, a sum in C */
static void piece_text_done(CG *g,Pieces *p) {
    if (!p->text.len) return;
    sb_printf(&p->code," memcpy(cl_to, %s, %zu); cl_to += %zu;",quote_n(g,p->text.data,p->text.len),p->text.len,p->text.len);
    p->room+=p->text.len; p->text.len=0;
}
static void piece_number(CG *g,Pieces *p,Value v) {
    piece_text_done(g,p);
    sb_printf(&p->code," cl_to = clack_put_%s(cl_to, %s);",uns(v.type)?"u64":"i64",v.code);
    sb_printf(&p->need," + clack_need_%s(%s)",uns(v.type)?"u64":"i64",v.code);
    p->room+=21; ++p->numbers;
}
static void pieces_done(CG *g,Pieces *p,Text onto) {
    if (!p->numbers) { if (p->text.len) line(g,"clack_str_push_len(&%s, %s, %zu);",onto,quote_n(g,p->text.data,p->text.len),p->text.len); }
    else {
        piece_text_done(g,p);
        line(g,"{ char *cl_to = clack_str_more(&%s, %zu);%s clack_str_ends(&%s, cl_to); }",onto,p->room,p->code.data,onto);
    }
    p->text.len=p->code.len=p->need.len=p->room=0; p->numbers=0;
}
/* The whole text, where that is all there is to it: it gets just the room it needs. */
static Value pieces_text(CG *g,Pieces *p) {
    piece_text_done(g,p);
    Value v=tmp(g,"String",fmt(g,"clack_str_with_cap(%zu%s)",p->room-21*(size_t)p->numbers,p->need.data));
    line(g,"{ char *cl_to = %s.data;%s clack_str_ends(&%s, cl_to); }",v.code,p->code.data,v.code);
    return v;
}
/* Format strings are not C format strings. Emit literal chunks as data, and
 * build a bounded printf conversion only from a validated numeric specifier. */
static Value format_args(CG *g,Expr *e,int start,Text onto) {
    if (start>=e->arg_count) return fixed(g,"",0);
    Expr *first=e->args[start];
    if (first->kind!=EXPR_STR) return as_string(g,expr(g,first,NULL),NULL);
    Text f=first->str_val?first->str_val:"";
    int count=e->arg_count-start-1;
    Value *args=count?arena_alloc(&g->mem,sizeof(Value)*(size_t)count):NULL;
    Text over=f+(first->str_len?first->str_len:strlen(f));  /* a text may have a zero in it */
    if (!memchr(f,'{',(size_t)(over-f)) && !memchr(f,'}',(size_t)(over-f))) {
        Value whole=fixed(g,f,first->str_len?first->str_len:strlen(f));
        if (onto) line(g,"clack_str_push_str(&%s, %s);",onto,whole.code);
        return whole;
    }
    bool *range=count?arena_alloc(&g->mem,sizeof(bool)*(size_t)count):NULL;
    for (int i=0;i<count;i++) {
        Expr *one=e->args[start+1+i]; range[i]=one->kind==EXPR_RANGE;
        if (!range[i]) { args[i]=reading(g,one,NULL,still_after(g,e,start+1+i)); continue; }
        args[i]=tmp(g,"String",fmt(g,"clack_str_with_cap(8)"));  /* `{:?}` of `1..3` */
        if (one->lhs) line(g,"clack_str_push_str(&%s, %s);",args[i].code,as_string(g,eval(g,one->lhs,NULL),"?").code);
        line(g,"clack_str_push_str(&%s, CLACK_STR(\"%s\", %d));",args[i].code,one->range_inclusive?"..=":"..",one->range_inclusive?3:2);
        if (one->rhs) line(g,"clack_str_push_str(&%s, %s);",args[i].code,as_string(g,eval(g,one->rhs,NULL),"?").code);
    }
    g->shown=args; g->shown_count=count; g->shown_at=e->span;
    if (!onto && *f=='{' && memchr(f,'}',(size_t)(over-f))==over-1 && !memchr(f,':',(size_t)(over-f)) && f[1]!='{') {  /* only one number: its own text */
        Text key=arena_strndup(&g->mem,f+1,(size_t)(over-f)-2);
        long index=*key && isdigit((unsigned char)*key)?strtol(key,NULL,10):0;
        Value a=*key && !isdigit((unsigned char)*key)?lookup(g->vars,key):index>=0 && index<count && !range[index]?args[index]:val(NULL,NULL);
        if (a.code) { Value v=deref(g,a); if (integer(v.type) && !eq(v.type,"char") && !wide(v.type)) return as_string(g,v,NULL); }
    }
    Text cap=fmt(g,"clack_str_with_cap(%zu)",(size_t)(over-f)+19*(size_t)count);
    Value buf=onto?val("String",onto):val("String",NULL);
    int next=0; Pieces row={0};
    while (f<over) {
        if ((*f=='{' || *f=='}') && f[1]==*f) {
            sb_push_char(&row.text,*f); f+=2;
        } else if (*f=='{' && memchr(f,'}',(size_t)(over-f))) {
            Text end=memchr(f,'}',(size_t)(over-f));
            Text colon=memchr(f,':',(size_t)(end-f));
            Text key=arena_strndup(&g->mem,f+1,(size_t)((colon?colon:end)-(f+1)));
            Text spec=colon?arena_strndup(&g->mem,colon+1,(size_t)(end-colon-1)):NULL;
            Value a=val(NULL,NULL); bool whole=false;
            if (*key && !isdigit((unsigned char)*key)) a=lookup(g->vars,key);
            else {
                long index=*key?strtol(key,NULL,10):next++;
                if (index>=0 && index<count) { a=args[index]; whole=range[index]; }
            }
            if (!a.code) error(g,e->span,"missing format argument");
            else if (whole) { if (!buf.code) buf=tmp(g,"String",cap); pieces_done(g,&row,buf.code); line(g,"clack_str_push_str(&%s, %s);",buf.code,a.code); }
            else {
                Value v=deref(g,a); Text t=v.type;
                bool plain=!spec || !*spec;
                if (plain && integer(t) && !eq(t,"char") && !wide(t)) piece_number(g,&row,v);
                else {
                    if (!buf.code) buf=tmp(g,"String",cap);
                    pieces_done(g,&row,buf.code);
                    if (plain && eq(t,"f64")) line(g,"clack_str_push_f64(&%s, %s);",buf.code,v.code);
                    else line(g,"clack_str_push_str(&%s, %s);",buf.code,as_string(g,a,spec).code);
                }
            }
            f=end+1;
        } else {
            Text begin=f++;
            while (f<over && *f!='{' && *f!='}') f++;
            sb_push_len(&row.text,begin,(size_t)(f-begin));
        }
    }
    if (!buf.code && row.numbers && row.numbers<=8) buf=pieces_text(g,&row);
    else { if (!buf.code) buf=tmp(g,"String",cap); pieces_done(g,&row,buf.code); }
    sb_free(&row.text); sb_free(&row.code); sb_free(&row.need);
    return buf;
}
static Value macro_call(CG *g,Expr *e,Text expected) {
    Text n=e->method_name?e->method_name:path(g,e);
    if (!*n && e->callee) n=path(g,e->callee);
    if (!*n && e->lhs) n=path(g,e->lhs);
    n=last(n);
    if (*n && n[strlen(n)-1]=='!') n=arena_strndup(&g->mem,n,strlen(n)-1);
    if (eq(n,"vec")) {
        if (e->arg_count==1 && e->args[0]->kind==EXPR_ARRAY_REPEAT) return vector_literal(g,e->args[0],(expected && generic(expected,"Vec"))?expected:"Vec<_>");
        return vector_literal(g,e,expected);
    }
    if (eq(n,"include_str")) {
        Text p=e->arg_count==1 && e->args[0] && e->args[0]->kind==EXPR_STR ? e->args[0]->str_val : NULL;
        if (!p) { error(g,e->span,"include_str! requires a literal path"); return err_val(); }
        char dir[4096], joined[8192];
        const SourceFile *from=&g->ss->files[e->span.file_id];
        if (from->in_memory) {  /* a package can only name its own files */
            size_t size=0;
            clack_dirname(from->path,dir,sizeof dir); clack_path_join_buf(dir,p,joined,sizeof joined);
            Text data=sourceset_find(g->ss,joined,&size);
            if (!data) { error(g,e->span,fmt(g,"this package has no file %s",p)); return err_val(); }
            Value whole_file=local(g,"String",fmt(g,"CLACK_STR(%s, %zu)",quote_n(g,data,size),size)); whole_file.fixed=true;
            return whole_file;
        }
        if (*p!='/' && *p!='\\' && !(p[0] && p[1]==':')) {
            clack_dirname(from->path,dir,sizeof dir);  /* where it is now: a release build names it from the project's folder */
            clack_path_join_buf(dir,p,joined,sizeof joined); p=joined;
        }
        clack_slice_outside("file",p,clack_file_exists(p));
        size_t size=0;
        char *data=clack_read_file_all(p,&size);
        if (!data) { error(g,e->span,fmt(g,"cannot include %s",p)); return err_val(); }
        Text lit=quote_n(g,data,size);
        free(data);
        Value whole_file=local(g,"String",fmt(g,"CLACK_STR(%s, %zu)",lit,size)); whole_file.fixed=true;
        return whole_file;
    }
    if (eq(n,"file")) {
        Text shown=file(g,e->span);
        Value name=local(g,"String",fmt(g,"CLACK_STR(%s, %zu)",quote(g,shown),strlen(shown))); name.fixed=true;
        return name;
    }
    if (eq(n,"assert") || eq(n,"assert_eq") || eq(n,"assert_ne") || eq(n,"prove") || eq(n,"debug_assert")) {
        if ((eq(n,"debug_assert") || e->debug_only) && g->opt->release_mode) return unit();
        int arity=eq(n,"assert_eq") || eq(n,"assert_ne")?2:1;
        if (e->arg_count<arity) { error(g,e->span,"not enough assertion arguments"); return unit(); }
        struct Sides both={0},*around=g->sides; g->sides=e->compares?&both:NULL; if (e->compares) mark_sides(e->args[0]);
        Value a=argument(g,e->args[0],arity==1?"bool":NULL); g->sides=around;
        if (arity==2) {
            Value b=argument(g,e->args[1],serde_type(user_type(g,a.type),"Value")?NULL:beside(g,a.type,e->args[1]));
            both=(struct Sides){a,b};
            a=binary(g,e,eq(n,"assert_eq")?TOK_EQEQ:TOK_NEQ,a,b,false);
        }
        if (arity==2 || e->compares) { sides_differ(g,e,a,eq(n,"assert_ne") || e->compares==2,both.l,both.r,arity); return unit(); }
        if (e->arg_count>arity) {
            line(g,"if (!(%s)) {",a.code); g->indent++;
            Drop *mark=g->drops;
            Value msg=format_args(g,e,arity,NULL);
            line(g,"clack_panic(%s.data, %s);",msg.code,loc(g,e));
            g->drops=mark;
            g->indent--; line(g,"}");
        } else {
            Text said=fmt(g,"assertion failed: %s",e->label?e->label:n);
            line(g,"if (CLACK_UNLIKELY(!(%s))) clack_panic_len(%s, %zu, %s);",a.code,quote_n(g,said,strlen(said)),strlen(said),loc(g,e));
        }
        return unit();
    }
    Value s=format_args(g,e,0,NULL);
    if (eq(n,"format")) return s;
    Text stops=eq(n,"todo")?"not yet implemented":eq(n,"unimplemented")?"not implemented":eq(n,"unreachable")?"internal error: entered unreachable code":eq(n,"panic") && !e->arg_count?"explicit panic":NULL;
    if (stops && !e->arg_count) line(g,"clack_panic(\"%s\", %s);",stops,loc(g,e));
    else if (stops) line(g,"clack_panic(clack_str_concat(CLACK_STR(\"%s: \", %zu), %s).data, %s);",stops,strlen(stops)+2,s.code,loc(g,e));
    else if (eq(n,"panic")) line(g,"clack_panic(%s.data, %s);",s.code,loc(g,e));
    else if (eq(n,"eprint")) line(g,"clack_io_eprint(%s);",s.code);
    else if (eq(n,"print") || eq(n,"println") || eq(n,"eprintln")) line(g,"clack_io_%s(%s);",n,s.code);
    else error(g,e->span,fmt(g,"unsupported macro '%s!'",n));
    return unit();
}

/* The type of a place, from the variable it starts with. */
static Text held_type(CG *g,Expr *e) {
    if (!e) return NULL;
    if (e->kind==EXPR_IDENT && !e->names_item) return lookup(g->vars,path(g,e)).type;
    if (e->kind==EXPR_INDEX) { Text t=held_type(g,e->lhs); return (generic(t,"Vec") || is_arr(t))?arg(g,t,0):NULL; }
    if (e->kind!=EXPR_FIELD) return NULL;
    Text t=held_type(g,operand(e)); Item *it=t && *t!='&'?user_type(g,t):NULL; StructField *f=it?field(it->fields,it->field_count,e->method_name?e->method_name:last(path(g,e))):NULL;
    return f?type(g,f->type):NULL;
}
/* `b.v[0].a.b` of a variable b that is a Box: it can be taken out of there, as Rust allows for a Box alone. */
static bool in_a_box(CG *g,Expr *e) {
    bool box=false;
    for (;;) {
        while (e && e->kind==EXPR_FIELD) e=operand(e);
        if (!e || e->kind!=EXPR_INDEX) break;
        Expr *list=e->lhs,*b=list && list->kind==EXPR_FIELD?operand(list):NULL; if (!b) return false;
        Text t=held_type(g,b); Item *it=t?user_type(g,t):NULL;
        if (!it || !eq(it->source_name,"Box") || !g->p || it->span.file_id==0) return false;
        box=true; e=b;
    }
    if (!box || !e || e->kind!=EXPR_IDENT || e->names_item) return false;
    Value v=lookup(g->vars,path(g,e)); return v.code && v.type && *v.type!='&' && !v.seen;
}
static Value field_expr(CG *g,Expr *e) {
    Value x=deref(g,expr(g,operand(e),NULL));
    if (is_err_type(x.type)) return err_val();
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
        if (!eq(cn,"status") && !eq(cn,"ok") && !eq(cn,"body") && !eq(cn,"headers_json") && !eq(cn,"error") && !eq(cn,"error_kind")) {
            error(g,e->span,fmt(g,"HttpResponse has no field '%s'",n)); return unit();
        }
        ft=eq(cn,"ok")?"bool":eq(cn,"status")?"i64":"String";
    } else if (eq(n,"len")) ft="usize";
    Value out=owned_by(x,val(prefer(ft,"i64"),fmt(g,"%s.%s",x.code,cn)));
    if (strchr(x.code,'[') && one_only(g,out.type)) out.boxed=in_a_box(g,e);
    if (f && one_kind(g,it)) out.one=!one_dyn(g,it)?1:one_dyn(g,it)->variants[0].tuple_count?2:3;
    return out;
}
/* `i`, `i + 2`, `i - 1`, `i as usize`: a variable and what is added to it. */
static Expr *index_var(Expr *e,int64_t *plus) {
    *plus=0;
    if (e && e->kind==EXPR_BINARY && (e->op==TOK_PLUS || e->op==TOK_MINUS) && e->rhs && e->rhs->kind==EXPR_INT && e->rhs->int_val>=0 && e->rhs->int_val<=1024) {
        *plus=e->op==TOK_PLUS?e->rhs->int_val:-e->rhs->int_val; e=e->lhs;
    }
    if (e && e->kind==EXPR_CAST && e->cast_type && eq(e->cast_type->name,"usize")) e=operand(e);
    return e && e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item?e:NULL;
}
/* Simple structural match for affine base expressions like `i * n` or `off`. */
static bool affine_base_ok(Expr *e) {
    if (!e) return false;
    if (e->kind==EXPR_IDENT) return e->path_len<2 && !e->names_item;
    if (e->kind==EXPR_INT) return e->int_val>=0;
    if (e->kind==EXPR_BINARY && e->op==TOK_STAR) {
        bool lok=(e->lhs && ((e->lhs->kind==EXPR_IDENT && e->lhs->path_len<2 && !e->lhs->names_item) || (e->lhs->kind==EXPR_INT && e->lhs->int_val>=0)));
        bool rok=(e->rhs && ((e->rhs->kind==EXPR_IDENT && e->rhs->path_len<2 && !e->rhs->names_item) || (e->rhs->kind==EXPR_INT && e->rhs->int_val>=0)));
        return lok && rok;
    }
    return false;
}
static bool same_affine(CG *g,Expr *a,Expr *b) {
    if (a==b) return true;
    if (!a || !b || a->kind!=b->kind) return false;
    if (a->kind==EXPR_IDENT) return eq(path(g,a),path(g,b));
    if (a->kind==EXPR_INT) return a->int_val==b->int_val;
    if (a->kind==EXPR_BINARY) return a->op==b->op && same_affine(g,a->lhs,b->lhs) && same_affine(g,a->rhs,b->rhs);
    return false;
}
/* `base + j` or `j + base`, where `base` is `a * b` or a variable and `j` is an index variable. */
static Expr *affine_var(Expr *e,Expr **base,int64_t *plus) {
    *base=NULL; *plus=0;
    if (!e || e->kind!=EXPR_BINARY || e->op!=TOK_PLUS) return NULL;
    int64_t p=0; Expr *k=index_var(e->rhs,&p);
    if (k && p==0 && affine_base_ok(e->lhs)) { *base=e->lhs; return k; }
    k=index_var(e->lhs,&p);
    if (k && p==0 && affine_base_ok(e->rhs)) { *base=e->rhs; return k; }
    return NULL;
}
/* The element that `vec[index]` or `vec[base + index]` is, if that needs no check. Its list stays where it is for the whole loop. */
static Text sure_place(CG *g,Expr *e) {
    if (!g->sure || !e->lhs || e->lhs->kind!=EXPR_IDENT) return NULL;
    int64_t plus=0; Expr *base=NULL,*k=index_var(e->rhs,&plus);
    if (!k) k=affine_var(e->rhs,&base,&plus);
    if (!k) return NULL;
    Text v=path(g,e->lhs),i=path(g,k);
    for (struct Sure *s=g->sure;s;s=s->next) if (eq(s->vec,v) && eq(s->index,i) && same_affine(g,s->base_expr,base)) {
        Text code=fmt(g,"(size_t)%s",deref(g,lookup(g->vars,i)).code);
        if (s->base_code) return fmt(g,"%s[%s + %s]",s->data,s->base_code,code);
        return plus?fmt(g,"%s[%s %s %lld]",s->data,code,plus<0?"-":"+",(long long)(plus<0?-plus:plus)):fmt(g,"%s[%s]",s->data,code);
    }
    return NULL;
}
/* A list that the loop at hand only looks into. */
static struct Stay *stay_of(CG *g,Expr *e) {
    if (!g->stays || !e || e->kind!=EXPR_IDENT || e->path_len>1 || e->names_item) return NULL;
    Text v=path(g,e); struct Stay *s=g->stays; while (s && !eq(s->vec,v)) s=s->next;
    return s;
}
/* `v[i]` or `v[i - 1]` of such a list and a plain variable, whose value can be remembered. */
static Text read_index(CG *g,Expr *e,Text *vec,int64_t *plus) {
    if (!g->simple || !e || e->kind!=EXPR_INDEX || !stay_of(g,e->lhs)) return NULL;
    Expr *k=index_var(e->rhs,plus); if (!k) return NULL;
    Text t=elem(g,deref(g,lookup(g->vars,path(g,e->lhs))).type);
    *vec=path(g,e->lhs); return integer(t) || floating(t) || eq(t,"bool")?path(g,k):NULL;
}
static struct Read *read_before(CG *g,Expr *e) {
    Text v; int64_t plus; Text i=g->reads?read_index(g,e,&v,&plus):NULL; struct Read *r=i?g->reads:NULL;
    while (r && !(eq(r->vec,v) && eq(r->index,i) && r->plus==plus)) r=r->next;
    return r;
}
static void remember_idx(CG *g,Expr *e,Text value,Text idx) {
    Text v; int64_t plus; Text i=read_index(g,e,&v,&plus); if (!i) return;
    struct Read *r=arena_alloc(&g->mem,sizeof(*r)); *r=(struct Read){v,i,value,idx,plus,false,g->reads}; g->reads=r;
}
static void remember(CG *g,Expr *e,Text value) { remember_idx(g,e,value,NULL); }
/* Extract checked index variable from `data[cl_tNN]` when generated by index_expr. */
static Text checked_idx_of(CG *g,Text code) {
    Text lb=code?strchr(code,'['):NULL,rb=lb?strchr(lb,']'):NULL;
    if (!lb || !rb || rb<=lb+1) return NULL;
    Text inner=arena_strndup(&g->mem,lb+1,(size_t)(rb-lb-1));
    return !strpbrk(inner," (+-*[")?inner:NULL;
}
/* x, the value of e: what was read before, if e is an element that was. `keep`: otherwise it is remembered from here on. */
static Value element(CG *g,Expr *e,Value x,bool keep) {
    if (!g->simple || !e || e->kind!=EXPR_INDEX || !eq(x.type,elem(g,deref(g,lookup(g->vars,path(g,e->lhs))).type))) return x;
    struct Read *r=read_before(g,e); if (r) return val(x.type,fmt(g,"((%s)%s)",ctype(g,x.type),r->value));
    Text v; int64_t plus; if (keep && read_index(g,e,&v,&plus)) { Text cidx=checked_idx_of(g,x.code); x=local(g,x.type,x.code); remember_idx(g,e,x.code,cidx); }
    return x;
}
/* What was read of `name`, or found by it, may be something else now. */
static void forget(CG *g,Text name) {
    for (struct Read **r=&g->reads;*r;) if (eq((*r)->vec,name) || eq((*r)->index,name)) *r=(*r)->next; else r=&(*r)->next;
}
/* Whether e does nothing but count, compare and read elements: no call, no block, nothing that is lent. */
static bool counts_only(const Expr *e) {
    if (!e) return true;
    switch (e->kind) {
    case EXPR_INT:case EXPR_FLOAT:case EXPR_BOOL:case EXPR_CHAR:case EXPR_IDENT:return true;
    case EXPR_BINARY:if (e->op==TOK_ANDAND || e->op==TOK_OROR) return false; return counts_only(e->lhs) && counts_only(e->rhs);
    case EXPR_INDEX:return counts_only(e->lhs) && counts_only(e->rhs);
    case EXPR_CAST:return counts_only(operand((Expr *)(uintptr_t)e));
    default:return false;
    }
}
static bool simple_statement(const Stmt *st) {
    if (st->kind==STMT_LET) return st->let_pat && st->let_pat->kind==PAT_IDENT && st->let_init && counts_only(st->let_init);
    if (st->kind!=STMT_EXPR || !st->expr || st->expr->kind!=EXPR_ASSIGN) return false;
    return counts_only(st->expr->lhs) && counts_only(st->expr->rhs);
}
/* After such a statement: what it wrote to is not known any more, and what it read into a name is. */
static void statement_read(CG *g,const Stmt *st) {
    if (st->kind==STMT_LET) {
        forget(g,st->let_pat->name);
        if (st->let_mut || st->let_pat->is_mut || st->let_init->kind!=EXPR_INDEX) return;
        Text i=path(g,st->let_init->rhs); Value v=lookup(g->vars,st->let_pat->name);
        if (v.code && !eq(i,st->let_pat->name) && !strpbrk(v.code,"(*.[ ")) remember(g,st->let_init,v.code);
        return;
    }
    Expr *to=st->expr->lhs; bool deep=false;
    while (to && to->kind==EXPR_INDEX) { deep=to->lhs && to->lhs->kind==EXPR_INDEX; to=to->lhs; }
    if (deep || !to || to->kind!=EXPR_IDENT) g->reads=NULL; else forget(g,path(g,to));
}
/* `x >> 34` and a variable with that in it. Compared with the length of a list, clang would shift x once more to compare that. */
static bool shifted_down(CG *g,Expr *e,Text t) {
    if (e && e->kind==EXPR_CAST) e=operand(e);
    if (e && e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item) return lookup(g->vars,path(g,e)).shifted;
    if (!e || e->kind!=EXPR_BINARY || e->op!=TOK_SHR || !e->rhs || e->rhs->kind!=EXPR_INT || !uns(t)) return false;
    int bits=(int)strtol(t+1,NULL,10); if (!bits) bits=eq(t,"usize")?64:0;
    return bits==64 && e->rhs->int_val>0 && e->rhs->int_val<=bits-20;  /* with fewer bits left it may be known to be inside, and that is worth more */
}
static void bounded_from_here(CG *g,const struct Read *r) { struct Read *n=arena_alloc(&g->mem,sizeof(*n)); *n=*r; n->bounded=true; n->next=g->reads; g->reads=n; }
static Value index_expr(CG *g,Expr *e,Expr *store_rhs,TokenKind store_op) {
    struct Stay *stay=stay_of(g,e->lhs);
    Value x=deref(g,expr(g,e->lhs,NULL));
    if (result(x.type) || option(x.type)) x=given(g,x,e->lhs,NULL);
    if (serde_type(user_type(g,x.type),"Value")) return json_index(g,e,x,store_rhs,store_op);
    Text s=x.code,t=x.type,et=string(t)?"u8":elem(g,t);
    if (eq(t,"Json")) {
        Value k=argument(g,e->rhs,NULL);
        if (store_rhs) {
            Value rhs=argument(g,store_rhs,"Json");
            Value item=transfer(g,adapt(g,rhs,"Json",e));
            if (string(k.type)) line(g,"clack_json_object_set(%s, %s, %s);",s,k.code,item.code);
            else {
                line(g,"clack_assert_cond(%s && %s->kind == CLACK_JSON_ARRAY, \"expected Json array\", %s);",s,s,loc(g,e));
                Value idx=local(g,"usize",fmt(g,"clack_bounds_check(%s, clack_json_len(%s), %s)",k.code,s,loc(g,e)));
                line(g,"clack_json_array_set(%s, %s, %s);",s,idx.code,item.code);
            }
            return unit();
        }
        return local(g,"Json",fmt(g,"clack_json_%s_get(%s, %s)",string(k.type)?"object":"array",s,k.code));
    }
    if (generic(t,"Map")) {
        Text there=slot_at(g,e); if (there && !store_rhs) return owned_by(x,val(et,fmt(g,"(*%s)",there)));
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
        return owned_by(x,val(et,fmt(g,"(*%s)",p)));
    }
    Text sure=string(t)?NULL:sure_place(g,e);
    if (x.one || !generic(t,"Vec")) stay=NULL;
    Text len=stay?stay->len:x.one?NULL:is_arr(t)?fmt(g,"((size_t)%lld)",(long long)arr_len(g,t)):fmt(g,"%s.len",s);
    Text data=stay?stay->data:is_arr(t)?fmt(g,"(%s).data",s):fmt(g,"((%s *)%s.data)",storage(g,et),s);
    struct Read *known_index=read_before(g,e->rhs);
    Text check=shifted_down(g,e->rhs,"usize")?"clack_bounds_shifted":"clack_bounds_check";
    if (store_rhs) {
        struct Read *was=read_before(g,e);
        bool reuse_idx=!sure && stay && was && was->idx && counts_only(store_rhs);
        /* The index goes first, as in the program that is proved (Rust works out what goes in first). */
        Value i=sure?unit():reuse_idx?val("usize",was->idx):known_index?val("usize",fmt(g,"((size_t)%s)",known_index->value)):reading(g,e->rhs,"usize",still(g,store_rhs));
        if (!sure && !reuse_idx && !known_index) i=element(g,e->rhs,i,true);
        if (!sure && !reuse_idx && !known_index) known_index=read_before(g,e->rhs);
        Value b=element(g,store_rhs,eval(g,store_rhs,et),false);
        /* Always check bounds AFTER RHS against current container length so RHS resizing cannot OOB! */
        if (!sure && !reuse_idx) {
            i=local(g,"usize",fmt(g,"%s(%s, %s, %s)",check,i.code,x.one?one_there(g,x):len,loc(g,e)));
            if (known_index && !x.one && generic(t,"Vec") && !empty(et)) bounded_from_here(g,known_index);  /* proved < Vec.len <= PTRDIFF_MAX < SIZE_MAX */
        }
        if (string(t)) line(g,"clack_str_own(&%s);",s);
        Value slot=val(et,sure?sure:x.one?one_place(g,x,et,i.code):fmt(g,"%s[%s]",data,i.code));
        if (store_op!=TOK_EQ) {
            if (store_op==TOK_PLUS && store_rhs->kind==EXPR_INT && store_rhs->int_val==1 && (eq(et,"usize") || eq(et,"u64")) &&
                ((was && was->bounded) || (g->hist_vec && e->lhs && e->lhs->kind==EXPR_IDENT && eq(path(g,e->lhs),g->hist_vec))))
                b=val(et,fmt(g,"((%s)((%s) + 1))",ctype(g,et),was?was->value:slot.code));
            else b=binary(g,e,store_op,was?val(et,was->value):slot,b,false);
        }
        b=transfer(g,b);
        drop(g,slot);
        line(g,"%s = %s;",slot.code,b.code);
        return unit();
    }
    if (sure) return owned_by(x,val(et,sure));
    Value i=known_index?val("usize",fmt(g,"((size_t)%s)",known_index->value)):reading(g,e->rhs,"usize",true);
    if (!known_index) i=element(g,e->rhs,i,true);
    if (x.one) {  /* a Box or an Arc: the one that it has, and none where it was moved */
        i=local(g,"usize",safe(g,e,MIR_INDEX)?i.code:fmt(g,"clack_bounds_check(%s, %s, %s)",i.code,one_there(g,x),loc(g,e)));
        return owned_by(x,val(et,one_place(g,x,et,i.code)));
    }
    if (!known_index) known_index=read_before(g,e->rhs);
    i=local(g,"usize",safe(g,e,MIR_INDEX)?i.code:fmt(g,"%s(%s, %s, %s)",check,i.code,len,loc(g,e)));
    if (known_index && !x.one && generic(t,"Vec") && !empty(et)) bounded_from_here(g,known_index);
    return owned_by(x,val(et,fmt(g,"%s[%s]",data,i.code)));
}
/* What a place starts from: `v` for `v[i].name`, `&v.name`, and what a method of the library only looks up in it. */
static Expr *start_of(CG *g,Expr *e) {
    static Text const inside[]={"get","at","first","last","unwrap","expect","as_str","as_string","as_bytes","bytes","iter","iter_mut","into_iter",NULL};
    while (e) switch (e->kind) {
    case EXPR_IDENT:return e;
    case EXPR_FIELD:e=e->lhs?e->lhs:e->callee; break;
    case EXPR_INDEX:e=e->lhs; break;
    case EXPR_TRY:e=operand(e); break;
    case EXPR_UNARY:if (e->op!=TOK_STAR && e->op!=TOK_AMP) return NULL; e=operand(e); break;
    case EXPR_METHOD_CALL: {
        bool found=false;
        for (int i=0;inside[i];i++) found|=eq(e->method_name,inside[i]);
        if (!found || (!e->of_lists && own_method(g,e->method_name,false))) return NULL;
        e=e->lhs?e->lhs:e->callee?e->callee:e->rhs; break;
    }
    default:return NULL;
    }
    return NULL;
}
static bool starts_at(CG *g,Expr *e,Text name) { e=start_of(g,e); return e && eq(last(path(g,e)),name); }
/* Whether something in e may change the variable `name` or what is in it, or take it (`taken`: that counts, too). `ref`: it is a `&mut`,
 * and whoever gets it can. `value`: e itself goes to somebody. What is not known counts as a change. */
typedef struct { Text name; bool ref,taken; } Watch;
static bool changes(CG *g,Expr *e,const Watch *w,bool value) {
    if (!e) return false;
    if (e->kind==EXPR_IDENT) return value && eq(last(path(g,e)),w->name) && (w->ref || (w->taken && moved(g,e)));
    switch (e->kind) {
    case EXPR_INT:case EXPR_FLOAT:case EXPR_BOOL:case EXPR_CHAR:case EXPR_STR:case EXPR_PATH:case EXPR_CONTINUE:return false;
    case EXPR_BREAK:return changes(g,operand(e),w,true);
    case EXPR_CLOSURE:  /* a task takes or copies what it uses */
        for (int i=0;e->task && i<e->arg_count;i++) if (changes(g,e->args[i],w,true)) return true;
        return false;  /* its calls are written out; what is around it is lent to it by a `let` of its own */
    case EXPR_ASSIGN:if (starts_at(g,e->lhs,w->name)) return true; return changes(g,e->lhs,w,false) || changes(g,e->rhs,w,true);
    case EXPR_UNARY:if (e->op==TOK_AMP && e->is_mut_ref && starts_at(g,operand(e),w->name)) return true; return changes(g,operand(e),w,false);
    case EXPR_FIELD:
        if (value && e->resolved_type && starts(e->resolved_type,"&mut") && starts_at(g,e,w->name)) return true;
        return changes(g,e->lhs?e->lhs:e->callee,w,false);
    case EXPR_METHOD_CALL: {
        Expr *on=e->lhs?e->lhs:e->callee?e->callee:e->rhs;
        if (starts_at(g,on,w->name) && (clack_mutates_receiver(e->method_name) || own_method(g,e->method_name,true) || e->lends!=LENDS_NOTHING)) return true;
        if (changes(g,on,w,false)) return true;
        for (int i=0;i<e->arg_count;i++) if (changes(g,e->args[i],w,true)) return true;
        return false;
    }
    default:break;
    }
    if (e->kind==EXPR_FOR && w->ref && starts_at(g,e->for_iter?e->for_iter:e->lhs,w->name)) return true;
    if (e->kind==EXPR_STRUCT_LIT) for (int i=0;i<e->field_count;i++)
        if (e->fields[i].value?changes(g,e->fields[i].value,w,true):eq(e->fields[i].name,w->name)) return true;
    bool gives=e->kind!=EXPR_BINARY && e->kind!=EXPR_INDEX && e->kind!=EXPR_CAST && e->kind!=EXPR_RANGE;
    if (changes(g,e->lhs,w,gives) || changes(g,e->rhs,w,gives) || (e->kind!=EXPR_CALL && changes(g,e->callee,w,gives)) || changes(g,e->cond,w,e->kind==EXPR_MATCH) ||
        changes(g,e->for_iter,w,false) || changes(g,e->then_branch,w,true) || changes(g,e->else_branch,w,true) || changes(g,e->tail_expr,w,true)) return true;
    for (int i=0;i<e->arg_count;i++) if (changes(g,e->args[i],w,true)) return true;
    for (int i=0;i<e->arm_count;i++) if (changes(g,e->arms[i].guard,w,false) || changes(g,e->arms[i].body,w,true)) return true;
    for (int i=0;i<e->stmt_count;i++) if (changes(g,e->stmts[i]->let_init,w,true) || changes(g,e->stmts[i]->expr,w,true)) return true;
    return false;
}
static bool has_refs(CG *g,Text t,int deep);
/* The same of a type as it is written: `&'static T` refers to what lasts. */
static bool written_refs(CG *g,TypeExpr *t,int deep) {
    if (t && t->kind==TY_REF && t->lasts && !t->is_mut) return false;
    if (t && (t->kind==TY_TUPLE || t->kind==TY_ARRAY || t->kind==TY_SLICE || (t->kind==TY_NAMED && t->arg_count)) && deep<32) {
        if (t->inner && written_refs(g,t->inner,deep+1)) return true;
        for (int i=0;i<t->arg_count;i++) if (t->args[i]->kind!=TY_INFER && written_refs(g,t->args[i],deep+1)) return true;
        return false;
    }
    return has_refs(g,type(g,t),deep);
}
static bool field_refs(CG *g,StructField *f,int n,int deep) { for (int i=0;i<n;i++) if (written_refs(g,f[i].type,deep+1)) return true; return false; }
static bool parts_have_refs(CG *g,Text t,int deep);
static bool has_refs(CG *g,Text t,int deep) {
    static _Thread_local Text in[34];  /* what is being looked into: a type that holds itself adds nothing by that */
    if (!t || deep>32) return true;
    if (strchr(t,'&')) return true;
    if (eq(t,"Json")) return !g->json_aside;
    for (int i=0;i<deep;i++) if (in[i] && eq(in[i],t)) return false;
    in[deep]=t; bool r=parts_have_refs(g,t,deep); in[deep]=NULL;  /* a level may be left out: what an earlier question put there must not answer this one */
    return r;
}
static bool parts_have_refs(CG *g,Text t,int deep) {
    if (strchr(t,'<')) { for (int i=0;arg(g,t,i);i++) if (has_refs(g,arg(g,t,i),deep+1)) return true; return false; }
    Item *it=user_type(g,t); if (!it) return false;
    if (field_refs(g,it->fields,it->field_count,deep)) return true;
    for (int i=0;i<it->variant_count;i++) { EnumVariant *v=&it->variants[i];
        for (int j=0;j<v->tuple_count;j++) if (written_refs(g,v->tuple_types[j],deep+1)) return true;
        if (field_refs(g,v->struct_fields,v->struct_field_count,deep)) return true; }
    return false;
}
/* Whether working out the arguments of `on.m(..)` may free what `on` is: a part of something they can change. */
static bool args_change(CG *g,Expr *e,Expr *on,Text t) {
    if (!managed(g,t) || still_after(g,e,-1)) return false;
    while (on && (on->kind==EXPR_FIELD || (on->kind==EXPR_UNARY && on->op==TOK_STAR))) on=on->kind==EXPR_UNARY?operand(on):on->lhs?on->lhs:on->callee;
    if (!on || on->kind==EXPR_IDENT) return false;  /* it stays where it is, whatever is put there */
    Expr *root=start_of(g,on);
    if (!root) return true;
    Watch w={last(path(g,root)),true,true};
    Value v=lookup(g->vars,w.name);
    if (!v.code || (!eq(t,"Json") && has_refs(g,v.param && *v.type=='&'?v.type+1:v.type,0))) return true;
    for (int i=0;i<e->arg_count;i++) if (changes(g,e->args[i],&w,true)) return true;
    return false;
}
/* Whether a name for a part of what `from` starts at can stand for that part itself, instead of a copy of it: nothing in `body`, or in the
 * statements of `rest` after number i, may change the one or the other. (The borrow checker lets a copy live on when its source changes.) */
static bool stands_for(CG *g,Value a,Expr *from,Text name,Expr *body,Expr *rest,int i) {
    if ((in_reach(a) && one_only(g,a.type)) || g->whole || a.seen>1 || a.movable || a.fixed || !managed(g,a.type) || g->fn->generic_count || has_refs(g,a.type,0)) return false;
    Watch part={name,false,false},whole={NULL,false,true};
    if (!a.seen) {
        Expr *root=start_of(g,from);
        if (!root) return false;
        whole.name=last(path(g,root));
        Value v=lookup(g->vars,whole.name);
        if (!v.code || v.fixed) return false;
        whole.ref=v.type && *v.type=='&';
        if (v.type && has_refs(g,v.param && *v.type=='&'?v.type+1:v.type,0)) return false;  /* it is only one way to there, and may be done with before the other is used */
        if (eq(whole.name,name)) return false;
    }
    if (body && (changes(g,body,&part,false) || (whole.name && changes(g,body,&whole,false)))) return false;
    for (int k=i+1;rest && k<=rest->stmt_count;k++) {
        Expr *parts[2]={k<rest->stmt_count?rest->stmts[k]->let_init:rest->tail_expr,k<rest->stmt_count?rest->stmts[k]->expr:NULL};
        for (int j=0;j<2;j++) if (parts[j] && (changes(g,parts[j],&part,true) || (whole.name && changes(g,parts[j],&whole,true)))) return false;
    }
    return true;
}
static void name_it(CG *g,Text name,Value a,bool stands) {
    if (!name || eq(name,"_") || empty(a.type)) {
        if (!a.type || !empty(a.type)) line(g,"(void)(%s);",a.code); else discard(g,a);
        if (name && a.type && empty(a.type)) bind(g,name,unit());  /* `()` is a value too */
        return;
    }
    Text n=fmt(g,"v_%s_%d",ident(g,name),++g->serial);
    line(g,"%s %s = %s;",ctype(g,a.type),n,stands?a.code:transfer(g,a).code);
    bool given=a.given,looked=a.looked;
    a=val(a.type,n); a.given=given; a.seen=stands; a.looked=looked;
    lent_to(g,points(g,a.type)?n:NULL);
    if (!stands) track(g,a);
    bind(g,name,a);
}
static void let_var(CG *g,Text name,Value a) { name_it(g,name,a,false); }
/* A name for a part of what is matched. */
static void let_part(CG *g,Text name,Value a) {
    if (g->window && name && !eq(name,"_") && a.type && !empty(a.type)) {  /* a reference in Rust: the place itself, under a name */
        Value in=val(a.type,fmt(g,"(*%s)",local_at(g,a))); in.seen=2;
        lent_to(g,in.code);
        bind(g,name,in); return;
    }
    if (g->lent && a.type && !empty(a.type)) a=number_kept(g,a);
    if (g->lent && a.type && !empty(a.type)) a=val(fmt(g,"&%s",a.type),fmt(g,"&(%s)",a.code));
    bool stands=false;
    if (name && g->arm && managed(g,a.type)) {
        Watch taken={name,false,true};
        /* Out of a value that is nobody else's it can be taken; otherwise the name stands for it there, or gets a copy. */
        if (a.movable && (one_only(g,a.type) || (!g->guard && changes(g,g->arm,&taken,true)))) { name_it(g,name,a,false); return; }
        if (a.movable && starts(a.code,"cl_t")) a.seen=true;  /* a temporary: the program has no other way to it */
        a.movable=false;
        stands=stands_for(g,a,g->from,name,g->arm,NULL,0) && !(g->guard && !still(g,g->guard));
    }
    name_it(g,name,a,stands);
}
/* Pattern tests short circuit on the discriminant before accessing a union.
 * Emit bindings in a second walk, only after all tests have succeeded. */
static Text pattern(CG *g,Pattern *p,Value a,bool bindings);
static Text local_at(CG *g,Value x);
/* A function that compares two values of this type: one call, that looks at nothing before it is reached. */
static Text same_fn(CG *g,Expr *e,Text t) {
    Text n=fmt(g,"cl_same%d",++g->kept),ct=ctype(g,t); StrBuf body={0},*out=g->out; Drop *drops=g->drops; int indent=g->indent; bool dead=g->dead;
    g->out=&body; g->indent=1; g->dead=false; g->drops=NULL;
    Value same=binary(g,e,TOK_EQEQ,val(t,"(*x)"),val(t,"(*y)"),false); same=local(g,"bool",same.code); leave(g,NULL); line(g,"return %s;",same.code);
    g->out=out; g->indent=indent; g->dead=dead; g->drops=drops;
    sb_printf(&g->helpers,"static bool %s(%s *x, %s *y) {\n%s}\n",n,ct,ct,body.data?body.data:""); sb_free(&body);
    return n;
}
static bool names_part(Pattern *p);
/* `[a, rest @ .., z]` of a list, a slice or an array. */
static Text slice_pattern(CG *g,Pattern *p,Value a,bool bindings) {
    a=deref(g,a);
    bool arr=is_arr(a.type);
    if (!arr && !generic(a.type,"Vec") && *a.type!='[') { if (!bindings) error(g,p->span,fmt(g,"a `[..]` pattern is of a list, not of %s",a.type)); return "false"; }
    int rest=-1;
    for (int i=0;i<p->sub_count;i++) {
        Pattern *part=p->subpats[i];
        if (part->kind==PAT_REST || (part->kind==PAT_AT && part->subpats[0]->kind==PAT_REST)) rest=i;
    }
    int fixed=rest<0?p->sub_count:p->sub_count-1,after=rest<0?0:p->sub_count-rest-1;
    Text et=elem(g,a.type),s=a.code;
    Text alen=arr?fmt(g,"((size_t)%lld)",(long long)arr_len(g,a.type)):fmt(g,"%s.len",s);
    Text check=fmt(g,"(%s %s %d)",alen,rest<0?"==":">=",fixed);
    for (int i=0;i<p->sub_count;i++) {
        Pattern *part=p->subpats[i];
        if (i==rest) {
            if (bindings && part->kind==PAT_AT && (part->has_rest || arr)) {
                Text ct=storage(g,et); if (a.movable) g->lent_tmp=true;
                Text dptr=arr?fmt(g,"((%s).data + %d)",s,i):fmt(g,"((%s *)%s.data + %d)",ct,s,i);
                Value of=val(fmt(g,"&[%s]",et),fmt(g,"(%s){ (uint8_t *)%s, %s - %d, 0, sizeof(%s) }",ctype(g,fmt(g,"&[%s]",et)),dptr,alen,fixed,ct));
                of.seen=a.seen; name_it(g,part->name,of,true);
            } else if (bindings && part->kind==PAT_AT) {
                Value of=local(g,a.type,s);
                if (a.movable && one_only(g,et)) {  /* the rest of an array goes into the name, too: a buffer of its own, and nothing is left in the places */
                    Text ct=storage(g,et),at=fmt(g,"((%s *)%s.data + %d)",ct,s,i),n=fmt(g,"%s.len - %d",s,fixed);
                    line(g,"%s = (ClackVec){ .data = (uint8_t *)%s, .len = %s, .elem_size = sizeof(%s) };",of.code,at,n,ct); line(g,"%s = clack_vec_clone_raw(%s);",of.code,of.code);
                    if (g->guard) { Text kept=local(g,a.type,of.code).code; g->put_back=fmt(g,"%s for (size_t i = 0; i < %s.len; ++i) %s[i] = ((%s *)%s.data)[i];",g->put_back?g->put_back:"",kept,at,ct,kept); }
                    line(g,"for (size_t i = 0; i < %s.len; ++i) %s[i] = (%s){0};",of.code,at,ct); g->zeroed++;
                    of=track(g,of); of.movable=true; g->drops->tmp=true; name_it(g,part->name,of,false); continue;
                }
                line(g,"%s.data = (void *)((char *)%s.data + %d * sizeof(%s)); %s.len -= %d;",of.code,of.code,i,storage(g,et),of.code,fixed);
                of.seen=a.seen; let_part(g,part->name,of);
            }
            continue;
        }
        Text at=rest>=0 && i>rest?fmt(g,"%s - %d",alen,after-(i-rest-1)):fmt(g,"%d",i);
        Value x=val(et,arr?fmt(g,"(%s).data[%s]",s,at):fmt(g,"((%s *)%s.data)[%s]",storage(g,et),s,at));
        x.movable=a.movable && managed(g,et); x.seen=a.seen;
        if (bindings && g->guard && x.movable && names_part(part)) { Text kept=local(g,et,x.code).code; g->put_back=fmt(g,"%s %s = %s;",g->put_back?g->put_back:"",x.code,kept); }  /* the guard may say no */
        Text one=pattern(g,part,x,bindings);
        if (!eq(one,"true")) check=fmt(g,"(%s && %s)",check,one);
    }
    return check;
}
static Text pattern(CG *g,Pattern *p,Value a,bool bindings) {
    if (!p || p->kind==PAT_WILDCARD || p->kind==PAT_REST) return "true";
    if (is_err_type(a.type) && p->kind!=PAT_IDENT) {  /* no complaint about its shape, and its names are there */
        if (bindings && p->kind!=PAT_OR) {
            if (p->kind==PAT_AT) let_part(g,p->name,err_val());
            for (int i=0;i<p->sub_count;i++)
                if (p->subpats && p->subpats[i]) pattern(g,p->subpats[i],err_val(),true);
                else if (p->field_names) let_part(g,p->field_names[i],err_val());
        }
        return "true";
    }
    if (p->kind==PAT_OR) {  /* without names: a `|` that gives some has been written out as arms of their own */
        if (bindings) return "true";
        Text any="false";
        for (int i=0;i<p->sub_count;i++) any=fmt(g,"%s || %s",any,pattern(g,p->subpats[i],a,false));
        return fmt(g,"(%s)",any);
    }
    if (p->kind==PAT_REF) {  /* `&x` copies out of the reference */
        bool was=g->lent; g->lent=false;
        Text check=pattern(g,p->subpats[0],deref(g,a),bindings);
        g->lent=was; return check;
    }
    if (p->kind==PAT_AT) {
        Value all=a; all.movable=false;
        Text check=pattern(g,p->subpats[0],all,bindings);
        if (bindings) let_part(g,p->name,all);
        return check;
    }
    if (p->kind!=PAT_IDENT && a.type && *a.type=='&') {
        a=deref(g,a);
        if (bindings && !g->copies && !g->window && !g->lent) {  /* a reference in what is matched, as in `match (&a, &mut b)`: the names are references into that */
            g->lent=true; Text check=pattern(g,p,a,true); g->lent=false;
            return check;
        }
    }
    if (p->kind==PAT_SLICE) return slice_pattern(g,p,a,bindings);
    Text n=last(p->variant?p->variant:p->name),s=a.code,t=a.type;
    if (p->kind==PAT_INT) return fmt(g,"(%s == %s)",s,literal(g,p->int_val,t));
    if (p->kind==PAT_BOOL) return fmt(g,"(%s == %s)",s,p->bool_val?"true":"false");
    if (p->kind==PAT_STR) {  /* also `b".."` next to a list of bytes */
        size_t n=p->str_len>strlen(p->str_val)?p->str_len:strlen(p->str_val); if (is_arr(t)) s=fmt(g,"CLACK_STR((%s).data, (size_t)%lld)",s,(long long)arr_len(g,t)); else if (generic(t,"Vec")) s=fmt(g,"CLACK_STR(%s.data, %s.len)",s,s);
        return fmt(g,"clack_str_eq(%s, (ClackString){.data=%s, .len=%zu})",s,quote_n(g,p->str_val,n),n);
    }
    if (p->kind==PAT_VALUE) {
        if (bindings) return "true";
        Value x=deref(g,adapt(g,eval(g,p->value,t),t,p->value));
        if (integer(t) || floating(t) || eq(t,"bool") || eq(t,"char") || string(t)) return binary(g,p->value,TOK_EQEQ,a,x,false).code;
        if (!in_reach(x)) x=val(t,fmt(g,"(*%s)",local_at(g,strchr(x.code,'(')==x.code && x.code[1]=='*'?x:val(t,local(g,t,x.code).code))));
        return fmt(g,"%s(&(%s), &(%s))",same_fn(g,p->value,t),s,x.code);
    }
    if (p->kind==PAT_RANGE && (p->from_open || p->to_open || p->value || p->value_end)) {
        if (bindings) return "true";
        Text from=p->value?eval(g,p->value,t).code:literal(g,p->int_val,t),to=p->value_end?eval(g,p->value_end,t).code:literal(g,p->range_end,t);
        return p->to_open?fmt(g,"(%s >= %s)",s,from):p->from_open?fmt(g,"(%s %s %s)",s,p->range_inclusive?"<=":"<",to):fmt(g,"(%s >= %s && %s %s %s)",s,from,s,p->range_inclusive?"<=":"<",to);
    }
    if (p->kind==PAT_RANGE) return fmt(g,"(%s >= %s && %s %s %s)",s,literal(g,p->int_val,t),s,p->range_inclusive?"<=":"<",literal(g,p->range_end,t));
    if (p->kind==PAT_STRUCT) {
        Item *it=user_type(g,t);
        Text check="true";
        for (int i=0;i<p->sub_count;i++) {
            StructField *sf=it && p->field_names?field(it->fields,it->field_count,p->field_names[i]):NULL;
            if (!sf) { if (!bindings) error(g,p->span,fmt(g,"%s has no field %s",t,p->field_names?p->field_names[i]:"?")); return "false"; }
            if (sf->is_ghost) continue;
            Value x=val(type(g,sf->type),fmt(g,"%s.%s",s,ident(g,p->field_names[i])));
            x.movable=a.movable && managed(g,x.type); x.seen=a.seen;
            Text part=pattern(g,p->subpats[i],x,bindings);
            if (!eq(part,"true")) check=fmt(g,"(%s && %s)",check,part);
        }
        return check;
    }
    int tag=0;
    if (string(t) && p->kind!=PAT_IDENT) {  /* what tokio's channels say when there is nothing to take: texts here */
        static Text const said[][2]={{"Empty","channel empty"},{"Closed","channel closed"},{"Disconnected","channel closed"},{"Lagged","channel lagged by "},{"Full","no available capacity"}};
        for (int i=0;i<5;i++) if (eq(n,said[i][0])) {
            if (i!=3) for (int k=0;k<p->sub_count;k++) if (p->subpats[k]->kind!=PAT_WILDCARD && p->subpats[k]->kind!=PAT_REST) {
                error(g,p->span,fmt(g,"a channel of tokio does not give the value back that it did not take: write `%s(_)`, and send a clone where it is needed afterwards",n)); break;
            }
            if (bindings && p->sub_count==1 && i==3) let_part(g,p->subpats[0]->name,val("u64",fmt(g,"clack_str_number_after(%s, %zu)",s,strlen(said[i][1]))));
            return i==3?fmt(g,"clack_str_starts_with(%s, CLACK_STR(\"%s\", %zu))",s,said[i][1],strlen(said[i][1])):fmt(g,"clack_str_eq(%s, CLACK_STR(\"%s\", %zu))",s,said[i][1],strlen(said[i][1]));
        }
    }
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
        if (bindings && p->text && !(p->text==TEXT_VIEW && with_room(a.type)) && !g->window && !g->lent && managed(g,a.type)) {
            a.movable=false; a=p->text==TEXT_VIEW?string(a.type)?tmp(g,a.type,fmt(g,"clack_str_part(%s, 0, %s.len)",a.code,a.code)):tmp(g,a.type,a.code):tmp(g,a.type,duplicate(g,a.type,a.code));
            name_it(g,p->name,a,false); return "true";
        }
        if (bindings) let_part(g,p->name,a);
        return "true";
    } else if (p->kind!=PAT_TUPLE) {
        if (bindings) pattern(g,p,err_val(),true);
        else {
            Text note=eq(t,"ClackHttpResponse") && (eq(n,"Ok") || eq(n,"Err")) ? "Use `.status`, `.body` and `.error` directly on the response." : NULL;
            g->failed=true;
            if (g->diags) diag_add(g->diags,DIAG_ERROR,"CL6001",p->span,fmt(g,"invalid variant pattern '%s' for %s",n,t),note);
        }
        return "false";
    }
    if (p->sub_count && !member && !v && (!generic(t,"Tuple") || !arg(g,t,p->sub_count-1) || arg(g,t,p->sub_count))) {
        if (!bindings || !g->failed) error(g,p->span,fmt(g,"%d names for the parts of %s",p->sub_count,t));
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
        x.movable=a.movable && managed(g,x.type); x.seen=a.seen;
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
/* A variable, or a part of one: a reference to it is a pointer to it. */
static bool a_place(Expr *e) {
    while (e && ((e->kind==EXPR_FIELD) || (e->kind==EXPR_INDEX && e->rhs && e->rhs->kind!=EXPR_RANGE) || (e->kind==EXPR_UNARY && e->op==TOK_STAR))) e=e->kind==EXPR_UNARY?operand(e):e->lhs?e->lhs:e->callee;
    return e && e->kind==EXPR_IDENT;
}
static Value given_up(CG *g,Value x) {  /* a variable whose scope ends here: what it has goes along. What a temporary holds without owning it, like a part of a Json, does not. */
    if (!g->whole && !starts(x.code,"cl_t") && !x.seen && !x.fixed && managed(g,x.type) && !strpbrk(x.code,".[(* ")) x.movable=true;
    return x;
}
static void discard(CG *g,Value a) { if (!empty(a.type) && !managed(g,a.type) && strchr(a.code,'(')) line(g,"(void)(%s);",a.code); }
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
        if (known(et) && !empty(et)) return opened(g,fmt(g,map?"Map<String,%s>":"Vec<%s>",whole(g,et)),init,true);
        break;
    }
    return NULL;
}
/* `s.lines()` and `s.split(..)`: all strings of the list can lie in one block of memory, together with the list, as long as the list is only
 * read: none of them is taken out, and it is not given away. */
static bool list_of_parts(CG *g,Expr *e) {
    if (!e || e->kind!=EXPR_METHOD_CALL || !(eq(e->method_name,"lines")?!e->arg_count:eq(e->method_name,"split") && e->arg_count==1)) return false;
    return !own_method(g,e->method_name,false) && !g->whole && !g->fn->generic_count;
}
/* Whether `{:?}` shows argument k of a macro that prints. */
static bool shown_debug(Expr *m,int k) {
    int at=0; while (at<m->arg_count && (!m->args[at] || m->args[at]->kind!=EXPR_STR || !strchr(m->args[at]->str_val?m->args[at]->str_val:"",'{'))) at++;
    if (at>=k || at>=m->arg_count) return false;
    int next=at+1;
    for (Text c=m->args[at]->str_val;*c;c++) if (*c=='{') {
        if (c[1]=='{') { c++; continue; }
        size_t n=strcspn(c,"}"); int of=isdigit((unsigned char)c[1])?at+1+atoi(c+1):next++;
        if (of==k && n && c[n-1]=='?') return true;
        c+=n; if (!*c) break;
    }
    return false;
}
static Expr *last_of(Expr *e) { while (e && ((e->kind==EXPR_BLOCK && e->tail_expr) || (e->kind==EXPR_UNARY && e->op==TOK_AMP))) e=e->kind==EXPR_BLOCK?e->tail_expr:operand(e); return e; }
static bool some_or_none(Expr *e) {
    e=last_of(e); Expr *f=e && e->kind==EXPR_CALL?operand(e):e;
    return f && (f->kind==EXPR_IDENT || f->kind==EXPR_PATH) && (eq(f->str_val,"Some") || eq(f->str_val,"None"));
}
static void found_beside(CG *g,Expr *a,Expr *b) {
    a=last_of(a); b=last_of(b);
    if (is_found(g,a) && some_or_none(b)) a->resolved_type="Option<usize>";
    if (is_found(g,b) && some_or_none(a)) b->resolved_type="Option<usize>";
}
static void mark_found(CG *g,Expr *e) {
    if (!e) return;
    if (e->kind==EXPR_BINARY) found_beside(g,e->lhs,e->rhs);
    if (e->kind==EXPR_CALL && e->arg_count==2) found_beside(g,e->args[0],e->args[1]);  /* `a < b` where an impl compares */
    if (e->kind==EXPR_IF) found_beside(g,e->then_branch,e->else_branch);
    if (e->kind==EXPR_MATCH) for (int i=0;i<e->arm_count;i++) for (int k=0;k<e->arm_count;k++) if (i!=k) found_beside(g,e->arms[i].body,e->arms[k].body);
    if (e->kind==EXPR_MACRO_CALL) {
        if (e->arg_count>1) found_beside(g,e->args[0],e->args[1]);
        for (int k=1;k<e->arg_count;k++) if (is_found(g,e->args[k]) && shown_debug(e,k)) e->args[k]->resolved_type="Option<usize>";
    }
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) mark_found(g,parts[i]);
    for (int i=0;i<e->arg_count;i++) mark_found(g,e->args[i]);
    for (int i=0;i<e->field_count;i++) mark_found(g,e->fields[i].value);
    for (int i=0;i<e->arm_count;i++) { mark_found(g,e->arms[i].guard); mark_found(g,e->arms[i].body); }
    for (int i=0;i<e->stmt_count;i++) { mark_found(g,e->stmts[i]->let_init); mark_found(g,e->stmts[i]->expr); }
}
/* `let i = s.find(x)` is a number, -1 for nothing, and an option where the program goes on to use it as one. */
static bool asked_as_option(Expr *e,Text name) {
    if (!e) return false;
    Expr *of=e->kind==EXPR_METHOD_CALL || e->kind==EXPR_TRY?operand(e):e->kind==EXPR_MATCH?e->cond?e->cond:e->lhs:NULL;
    while (of && of->kind==EXPR_UNARY) of=operand(of);
    if (of && of->kind==EXPR_IDENT && eq(of->str_val,name)) {
        if (e->kind==EXPR_TRY) return true;
        static Text const asks[]={"is_some","is_none","unwrap","unwrap_or","unwrap_or_default","unwrap_or_else","expect","map","map_or","and_then","or","or_else","ok_or","filter","is_some_and","is_none_or","as_ref","iter","zip","xor","and",NULL};
        for (int i=0;e->kind==EXPR_METHOD_CALL && asks[i];i++) if (eq(e->method_name,asks[i])) return true;
        for (int i=0;e->kind==EXPR_MATCH && i<e->arm_count;i++) if (e->arms[i].pat && (eq(e->arms[i].pat->name,"Some") || eq(e->arms[i].pat->name,"None"))) return true;
    }
    if (e->kind==EXPR_BINARY && ((some_or_none(e->lhs) && e->rhs->kind==EXPR_IDENT && eq(e->rhs->str_val,name)) || (some_or_none(e->rhs) && e->lhs->kind==EXPR_IDENT && eq(e->lhs->str_val,name)))) return true;
    if (e->kind==EXPR_MACRO_CALL) for (int k=0;k<e->arg_count;k++) {
        Expr *a=e->args[k]; while (a && a->kind==EXPR_UNARY) a=operand(a);
        if (a && a->kind==EXPR_IDENT && eq(a->str_val,name) && (shown_debug(e,k) || (k<2 && e->arg_count>1 && some_or_none(e->args[1-k])))) return true;
    }
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (asked_as_option(parts[i],name)) return true;
    for (int i=0;i<e->arg_count;i++) if (asked_as_option(e->args[i],name)) return true;
    for (int i=0;i<e->field_count;i++) if (asked_as_option(e->fields[i].value,name)) return true;
    for (int i=0;i<e->arm_count;i++) if (asked_as_option(e->arms[i].guard,name) || asked_as_option(e->arms[i].body,name)) return true;
    for (int i=0;i<e->stmt_count;i++) if (asked_as_option(e->stmts[i]->let_init,name) || asked_as_option(e->stmts[i]->expr,name)) return true;
    return false;
}
static Text found_hint(CG *g,Expr *block,int i,Stmt *st) {
    Expr *f=st->let_init;
    if (!is_found(g,f) || !st->let_pat || st->let_pat->kind!=PAT_IDENT) return NULL;
    for (int k=i+1;k<=block->stmt_count;k++) {
        Stmt *next=k<block->stmt_count?block->stmts[k]:NULL;
        if (next?asked_as_option(next->let_init,st->let_pat->name) || asked_as_option(next->expr,st->let_pat->name):asked_as_option(block->tail_expr,st->let_pat->name)) return "Option<usize>";
        if (next && next->let_pat && next->let_pat->kind==PAT_IDENT && eq(next->let_pat->name,st->let_pat->name)) break;
    }
    return NULL;
}
static bool stays_whole(CG *g,Text name,Expr *block,int i) {
    Watch w={name,false,true};
    for (int k=i+1;k<=block->stmt_count;k++) {
        Expr *parts[2]={k<block->stmt_count?block->stmts[k]->let_init:block->tail_expr,k<block->stmt_count?block->stmts[k]->expr:NULL};
        for (int j=0;j<2;j++) if (changes(g,parts[j],&w,true)) return false;
    }
    return true;
}
static void end_temporaries(CG *g,Drop *before,Binding *vars,Binding *own,Expr *e,bool guards_end,bool alone);
/* Whether every value of e is written `&place`, or e does not come back: a name for it is a pointer to that place. */
static bool lends_places(const Expr *e) {
    if (!e) return false;
    if (eq(e->resolved_type,"!")) return true;
    if (e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) return lends_places(e->tail_expr);
    if (e->kind==EXPR_IF) return e->else_branch && lends_places(e->then_branch) && lends_places(e->else_branch);
    if (e->kind==EXPR_MATCH) { for (int i=0;i<e->arm_count;i++) if (!lends_places(e->arms[i].body)) return false; return e->arm_count>0; }
    if (e->kind!=EXPR_UNARY || e->op!=TOK_AMP || e->is_mut_ref) return false;
    const Expr *on=operand((Expr *)e);
    return on && (on->kind==EXPR_IDENT || on->kind==EXPR_FIELD || on->kind==EXPR_INDEX || (on->kind==EXPR_UNARY && on->op==TOK_STAR));
}
/* Whether the end of this block is not reached: `.. panic!()`. */
/* A pointer to a text that was made here, after `first`: the text itself, as it ends before who gets the pointer does. It is moved and not
 * copied: it may be a part of something, and what is cut from it as well. */
static Value made_text(CG *g,Value x,Drop *first) {
    if (eq(x.type,"&String") && x.code && !strncmp(x.code,"&(",2)) for (Drop *d=g->drops;d && d!=first;d=d->next)
        if (d->tmp && eq(d->value.type,"String") && eq(x.code,fmt(g,"&(%s)",d->value.code))) { x=d->value; x.movable=true; break; }
    return x;
}
static bool goes_nowhere(const Expr *e) {
    if (e && (e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE)) { if (e->tail_expr) return goes_nowhere(e->tail_expr); const Stmt *st=e->stmt_count?e->stmts[e->stmt_count-1]:NULL; return st && st->kind!=STMT_LET && goes_nowhere(st->expr); }
    return e && eq(e->resolved_type,"!");
}
/* What was declared since these were the last ones is thrown away. */
static void forget_since(CG *g,Def *defs,Glue *glue) {
    for (Def *d=g->defs;d && d!=defs;d=d->next) { unsee(&g->def_of,d->type,0); unsee(&g->def_of,d->name,NAMED_SO); }
    for (Glue *p=g->glue;p && p!=glue;p=p->next) { unsee(&g->glue_of,p->type,p->does); unsee(&g->glue_of,p->name,NAMED_SO); }
}
/* `tried` was a copy of g, whose buffers are thrown away: what it looked up stays known, but not what it declared. */
static void after_trying(CG *g,CG *tried) { forget_since(tried,g->defs,g->glue); g->def_of=tried->def_of; g->glue_of=tried->glue_of; g->arg_of=tried->arg_of; }
/* What a `here` block gives. Where nothing around it tells, its exits and its end do: it is written into buffers that are thrown away. */
static Text here_type(CG *g,Expr *e,Text want) {
    Text t=e->closure_ret?opened(g,type(g,e->closure_ret),e->closure_ret,false):NULL;
    if (known(t)) return t;
    if (!g->probing && !gaps(want)) return want;
    if (e->here_type) return e->here_type;
    CG p=*g;
    p.forwards=p.types=p.protos=p.helpers=p.body=(StrBuf){0}; p.out=&p.body; p.diags=NULL; p.queued=NULL; p.probing=true; p.probed=NULL; p.lends=p.lends_from=NULL;
    p.return_mark=p.drops; p.ret="()"; p.out_label=p.leaving=p.result_name="cl_none"; p.dead=false;
    e->here=false; Value tail=block(&p,e,NULL); e->here=true;
    if (!p.dead && !goes_nowhere(e)) p.probed=both(&p,tail.type,p.probed);  /* `.. panic!()` at its end gives nothing: its exits do */
    after_trying(g,&p); g->mem=p.mem; g->mir_of=p.mir_of; g->mir_cap=p.mir_cap; g->open=p.open; g->learnt|=p.learnt; g->serial=p.serial;
    sb_free(&p.forwards); sb_free(&p.types); sb_free(&p.protos); sb_free(&p.helpers); sb_free(&p.body);
    t=p.probed?settled(g,p.probed):"()";
    if (strstr(t,"i64$")) return t;
    if (!gaps(t)) return e->here_type=t;
    if (!e->async_block) return known(want)?want:open_type(g,e,50,"()");
    error(g,e->span,"what this `async` block gives is not known here; write its type: `let x: Result<T, E> = async { .. }.await`");
    return NULL;
}
/* The body of a closure, or an `async` block, with a `return` or a `?` in it: they put its value into `out` and go to its end. */
static Value here_block(CG *g,Expr *e,Text want) {
    Text t=here_type(g,e,want); bool probing=g->probing;
    if (!t) return unit();
    g->probing=false;
    Text ret=g->ret,result_was=g->result_name,label=g->out_label,leaving=g->leaving; Drop *mark=g->return_mark,*loop=g->loop_mark;
    bool has=g->has_return,unwinds=g->unwinds,dead=g->dead;
    Value out=local(g,t,NULL); Text n=fresh(g);
    g->ret=t; g->result_name=out.code; g->out_label=fmt(g,"%s_end",n); g->leaving=fmt(g,"%s_leaving",n); g->return_mark=g->drops; g->has_return=g->unwinds=false;
    Binding *vars_was=g->return_vars; int born_was=g->return_born; bool in_was=g->in_here;
    g->return_vars=g->vars; g->return_born=g->births; g->in_here=true;
    StrBuf body={0},*prev=g->out; g->out=&body;
    e->here=false; Value tail=block(g,e,t); e->here=true;
    lent_to(g,g->dead?NULL:out.code);
    if (!g->dead) { if (!empty(t) && !empty(tail.type)) line(g,"%s = %s;",out.code,transfer(g,adapt(g,tail,t,e)).code); else discard(g,tail); }
    leave(g,g->return_mark);
    g->out=prev;
    if (g->unwinds) line(g,"bool %s = false;",g->leaving);
    line(g,"{"); if (body.data) sb_push_str(prev,body.data); line(g,"}"); sb_free(&body);
    if (g->has_return) line(g,"%s: ;",g->out_label);
    g->ret=ret; g->result_name=result_was; g->out_label=label; g->leaving=leaving; g->return_mark=mark; g->loop_mark=loop;
    g->has_return=has; g->unwinds=unwinds; g->dead=dead; g->probing=probing;
    g->return_vars=vars_was; g->return_born=born_was; g->in_here=in_was; lent_by(g,out.code); lends_done(g,out.code);
    t=settled(g,t); out.type=t;  /* told by the body, if by nothing before it */
    if (empty(t)) return unit();
    out=track(g,out); out.movable=managed(g,t); if (out.movable) g->drops->tmp=true;
    return out;
}
static bool gives_view(Expr *e);
static Text place_type(CG *g,Expr *e);
/* What a block gives. Where that is a part of a text it is the text itself: a pointer to it would be to what ends with the block. */
static Value text_out(CG *g,Expr *e,Expr *end,Text *expected) {
    bool open=!e->loose && e!=g->fn->body && (!*expected || eq(*expected,"&_") || eq(*expected,"&String"));
    if (open) {
        Expr *of=end->kind==EXPR_UNARY && end->op==TOK_AMP && !end->is_mut_ref?operand(end):NULL; bool part=of && of->kind==EXPR_METHOD_CALL && eq(of->method_name,"slice");
        Text t=part?place_type(g,operand(of)):NULL; while (t && *t=='&') t++;
        if (end->kind==EXPR_IDENT && !end->names_item && said_ref(end)) { t=lookup(g->vars,path(g,end)).type; if (t && !eq(t,"String")) t=NULL; }  /* a name that has the text itself */
        if (end->kind==EXPR_UNARY && end->op==TOK_STAR && said_ref(end) && operand(end)->kind==EXPR_IDENT && !operand(end)->names_item && eq(lookup(g->vars,path(g,operand(end))).type,"&String")) t="String";  /* `let u = &t; *u` of a t that is a text */
        if (gives_view(end) || string(t)) *expected="String";
    }
    Value tail=eval(g,end,*expected);
    if (open && eq(tail.type,"&String")) for (Drop *d=g->drops;d;d=d->next) if (d->tmp && eq(tail.code,fmt(g,"&(%s)",d->value.code))) { *expected="String"; return d->value; }  /* a block in it gave one */
    return tail;
}
/* `let n = match &p { k => k };`: the type checker calls that a reference, so it has to be one, and not a copy of what it refers to. */
bool clack_gives_ref(const Expr *e) {
    Text t=e && (e->kind==EXPR_MATCH || e->kind==EXPR_IF || e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE)?e->resolved_type:NULL;
    if ((eq(t,"_") || eq(t,"&_")) && said_text(e)) return false;  /* a text: each arm gives a view of it or a pointer to it, and tells which */
    if (t && *t!='&' && said_ref(e)) {  /* it lost that; what is copied like a number is as good as a copy */
        const TypeExpr *of=e->known; while (of->kind==TY_INFER) of=of->inner;
        if (of->is_mut) return false;
        of=of->inner; while (of && of->kind==TY_INFER && of->inner) of=of->inner;
        return of && ((of->kind==TY_NAMED && !eq(of->name,"str") && !number_type(of->name) && !eq(of->name,"bool") && !eq(of->name,"char")) || of->kind==TY_TUPLE);
    }
    return t && *t=='&' && !starts(t,"&mut ") && !eq(t,"&str") && t[1]!='[';
}
/* `let it = v.iter()`, or a part that `chunks` gives: a list that nobody here frees, so its elements are where another list has them. */
static bool views_another(CG *g,Value x) {
    if (x.movable || !in_reach(x) || !generic(x.type,"Vec")) return false;
    if (!x.seen) for (Drop *d=g->drops;d;d=d->next) if (eq(d->value.code,x.code)) return false;
    return true;
}
/* The borrow checker took the names of this pattern for places that the value refers to. */
static void claimed(CG *g,Expr *e,Value x) {
    if (x.type && *x.type!='&' && x.seen<2 && !starts(x.code,"(*") && !empty(x.type)) error(g,e->span,"this is a copy and not a reference, so nothing can be lent out of it; give it a name with its type first");
}
/* `let r = &made();` keeps what was made until the block ends. */
static bool lasts_on(CG *g,Expr *init,Value rhs,Drop *before) {
    if (init->kind!=EXPR_UNARY || init->op!=TOK_AMP || !rhs.code) return false;
    for (Drop *d=g->drops;d && d!=before;d=d->next) {
        Text at=d->tmp && d->value.code?strstr(rhs.code,d->value.code):NULL; char after=at?at[strlen(d->value.code)]:'a';
        if (!isalnum((unsigned char)after) && after!='_') { d->tmp=false; return true; }
    }
    return false;
}
/* What a function gives is never the address of a variable of its own. The borrow checker refuses the programs that ask for it; this
 * is for a copy that was made here of what the program only refers to. */
static void simulated_line(CG *g,Span s);
static void stays_here(CG *g,Value x,Expr *e) {
    if (!x.code || !x.type || *x.type!='&' || strncmp(x.code,"&(",2)) return;
    size_t n=strlen(x.code); if (strncmp(x.code+2,"cl_t",4) && strncmp(x.code+2,"v_",2)) return;
    for (size_t i=2;i+1<n;i++) if (!isalnum((unsigned char)x.code[i]) && x.code[i]!='_' && x.code[i]!='.') return;  /* or of a part of one */
    if (g->lasting && eq(x.code,fmt(g,"&(%s)",g->lasting))) return;  /* `&41` */
    error(g,e->span,fmt(g,"this reference, `%s`, is to a copy that ends here; give the name it comes from its type first",x.type));
}
/* Sequence the snapshot before the call, including when a pass itself emits nested loops. */
static bool rejected_pass(CG *g,Text name,size_t before) {
    if (g->verify_opts && before!=g->out->len) {
        fprintf(stderr,"CLACK_VERIFY_OPTS: %s rejected after changing output length from %zu to %zu\n",name,before,g->out->len);
        abort();
    }
    if (g->opt && g->opt->facts && !g->header) clack_facts_add_refusal(g->opt->facts, name, "guard_or_shape");
    return false;
}
static bool accepted_pass(CG *g,Text name) {
    if (g->opt && g->opt->facts && !g->header) clack_facts_add_pass(g->opt->facts, name);
    return true;
}
#define TRY_PASS(pass, ...) (speed_opt(g) && (before_pass=g->out->len, (pass(g,__VA_ARGS__) ? accepted_pass(g,#pass) : rejected_pass(g,#pass,before_pass))))
static Expr *loop_body(Expr *e);
static bool part_is(CG *g,Expr *e,int (*test)(CG *,Expr *,Text),Text name);
static int is_asserted(CG *g,Expr *e,Text name) { (void)g; (void)name; return e->invariant_expr?1:0; }
static bool is_ident_of(CG *g,Expr *e,Text name);
static bool is_vec_len_call(CG *g,Expr *e,Text vec);
static Text plain_name(CG *g,Expr *e) {
    return e && e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item?path(g,e):NULL;
}
static Text let_name(Stmt *s) {
    return s && s->kind==STMT_LET && s->let_pat && s->let_pat->kind==PAT_IDENT && s->let_init &&
           !s->let_pat->by_ref && !s->let_pat->sub_count && !eq(s->let_pat->name,"_")?s->let_pat->name:NULL;
}
static Expr *statement_at(Expr *b,int i) {
    if (i==b->stmt_count) return b->tail_expr;
    return i<b->stmt_count && b->stmts[i]->kind==STMT_EXPR?b->stmts[i]->expr:NULL;
}
static bool statements(Expr *b,int n) {
    return b && b->kind==EXPR_BLOCK && !b->here && b->stmt_count+(b->tail_expr!=NULL)==n;
}
static bool assigning(Expr *e,TokenKind op) { return e && e->kind==EXPR_ASSIGN && e->op==op; }
static bool small_int(Expr *e,int n) { return e && e->kind==EXPR_INT && e->int_val==n; }
static Text indexed_by(CG *g,Expr *e,Text i) {
    return e && e->kind==EXPR_INDEX && is_ident_of(g,e->rhs,i)?plain_name(g,e->lhs):NULL;
}
static Value loop_vec(CG *g,Text name) {
    Value v=name?lookup(g->vars,name):unit();
    if (v.given || !v.code) return unit();
    v=deref(g,v);
    return generic(v.type,"Vec")?v:unit();
}
/* Compare byte distances, without adding lengths to addresses or multiplying lengths. */
static Text apart_vec(CG *g,Value a,Value b) {
    Text x=fmt(g,"(uintptr_t)%s.data",a.code),y=fmt(g,"(uintptr_t)%s.data",b.code);
    return fmt(g,"(%s <= %s ? (%s - %s) / sizeof(%s) >= %s.len : (%s - %s) / sizeof(%s) >= %s.len)",
        x,y,y,x,storage(g,elem(g,a.type)),a.code,x,y,storage(g,elem(g,b.type)),b.code);
}
static Text size_bound(CG *g,Expr *e) {
    if (e && e->kind==EXPR_INT && e->int_val>=0 && e->int_val<=INT32_MAX && (!e->num_suffix || eq(e->num_suffix,"usize")))
        return fmt(g,"((size_t)%d)",(int)e->int_val);
    Text n=plain_name(g,e);
    Value v=n?lookup(g->vars,n):unit();
    return !v.given && eq(v.type,"usize")?v.code:NULL;
}
/* Match `dst[k] = src[idx]` inside a merge loop. */
static bool is_copy_elem(CG *g,Expr *e,Text *dst,Text *k,Text *src,Text *idx) {
    if (!e || e->kind!=EXPR_ASSIGN || e->op!=TOK_EQ) return false;
    if (!e->lhs || e->lhs->kind!=EXPR_INDEX || !e->rhs || e->rhs->kind!=EXPR_INDEX) return false;
    Expr *dl=e->lhs->lhs,*dk=e->lhs->rhs,*sl=e->rhs->lhs,*si=e->rhs->rhs;
    if (!dl || dl->kind!=EXPR_IDENT || dl->path_len>1 || dl->names_item) return false;
    if (!dk || dk->kind!=EXPR_IDENT || dk->path_len>1 || dk->names_item) return false;
    if (!sl || sl->kind!=EXPR_IDENT || sl->path_len>1 || sl->names_item) return false;
    if (!si || si->kind!=EXPR_IDENT || si->path_len>1 || si->names_item) return false;
    *dst=path(g,dl); *k=path(g,dk); *src=path(g,sl); *idx=path(g,si);
    return true;
}
/* Match `var += 1`. */
static bool is_inc1(CG *g,Expr *e,Text var) {
    return e && e->kind==EXPR_ASSIGN && e->op==TOK_PLUSEQ && e->lhs && e->lhs->kind==EXPR_IDENT &&
           e->lhs->path_len<2 && !e->lhs->names_item && eq(path(g,e->lhs),var) &&
           e->rhs && e->rhs->kind==EXPR_INT && e->rhs->int_val==1;
}
/* Match a tail copy loop: `while v < end { dst[k] = src[v]; v += 1; k += 1; }` (inc order flexible). */
static bool is_merge_tail(CG *g,Expr *e,Text v,Text end,Text dst,Text k,Text src) {
    if (!e || e->kind!=EXPR_WHILE) return false;
    Expr *c=e->cond?e->cond:e->lhs,*b=loop_body(e);
    if (!c || c->kind!=EXPR_BINARY || c->op!=TOK_LT) return false;
    if (!c->lhs || c->lhs->kind!=EXPR_IDENT || !eq(path(g,c->lhs),v)) return false;
    if (!c->rhs || c->rhs->kind!=EXPR_IDENT || c->rhs->path_len>1 || c->rhs->names_item || !eq(path(g,c->rhs),end)) return false;
    if (!b || b->kind!=EXPR_BLOCK || b->tail_expr || b->stmt_count!=3) return false;
    if (b->stmts[0]->kind!=STMT_EXPR || b->stmts[1]->kind!=STMT_EXPR || b->stmts[2]->kind!=STMT_EXPR) return false;
    Text d0,k0,s0,i0;
    if (!is_copy_elem(g,b->stmts[0]->expr,&d0,&k0,&s0,&i0)) return false;
    if (!eq(d0,dst) || !eq(k0,k) || !eq(s0,src) || !eq(i0,v)) return false;
    Expr *a1=b->stmts[1]->expr,*a2=b->stmts[2]->expr;
    return (is_inc1(g,a1,v) && is_inc1(g,a2,k)) || (is_inc1(g,a1,k) && is_inc1(g,a2,v));
}
/* Sound bi-directional (both-ends) merge for primitive integer Vecs when all 3 merge loops appear consecutively:
 *   while i < end1 && j < end2 { if src[j] < src[i] { dst[k]=src[j]; j+=1; } else { dst[k]=src[i]; i+=1; } k+=1; }
 *   while i < end1 { dst[k]=src[i]; i+=1; k+=1; }
 *   while j < end2 { dst[k]=src[j]; j+=1; k+=1; }
 * Verifies non-aliasing, overflow-safe bounds, and sortedness of both halves at runtime; falls back to the exact
 * original 3 loops whenever either half is unsorted or tiny (< 16 elements). Runs two independent branchless
 * merge chains from both ends in parallel, cutting Apple Silicon load-cmp-cinc latency nearly in half! */
static bool try_both_ends_merge(CG *g,Expr *w0,Expr *w1,Expr *w2) {
    if (!g->opt->release_mode || g->whole || g->fn_unsafe || g->sure || g->fills) return false;
    if (!w0 || !w1 || !w2 || w0->kind!=EXPR_WHILE || w1->kind!=EXPR_WHILE || w2->kind!=EXPR_WHILE) return false;
    if (part_is(g,w0,is_asserted,NULL) || part_is(g,w1,is_asserted,NULL) || part_is(g,w2,is_asserted,NULL)) return false;
    Expr *c=w0->cond?w0->cond:w0->lhs,*b=loop_body(w0);
    if (!c || c->kind!=EXPR_BINARY || c->op!=TOK_ANDAND) return false;
    Expr *c1=c->lhs,*c2=c->rhs;
    if (!c1 || c1->kind!=EXPR_BINARY || c1->op!=TOK_LT || !c2 || c2->kind!=EXPR_BINARY || c2->op!=TOK_LT) return false;
    if (!c1->lhs || c1->lhs->kind!=EXPR_IDENT || c1->lhs->path_len>1 || c1->lhs->names_item) return false;
    if (!c1->rhs || c1->rhs->kind!=EXPR_IDENT || c1->rhs->path_len>1 || c1->rhs->names_item) return false;
    if (!c2->lhs || c2->lhs->kind!=EXPR_IDENT || c2->lhs->path_len>1 || c2->lhs->names_item) return false;
    if (!c2->rhs || c2->rhs->kind!=EXPR_IDENT || c2->rhs->path_len>1 || c2->rhs->names_item) return false;
    Text vi=path(g,c1->lhs),e1=path(g,c1->rhs),vj=path(g,c2->lhs),e2=path(g,c2->rhs);
    if (!b || b->kind!=EXPR_BLOCK || b->tail_expr || b->stmt_count!=2) return false;
    if (b->stmts[0]->kind!=STMT_EXPR || b->stmts[1]->kind!=STMT_EXPR) return false;
    Expr *ife=b->stmts[0]->expr,*kinc=b->stmts[1]->expr;
    if (!ife || ife->kind!=EXPR_IF || !ife->then_branch || !ife->else_branch) return false;
    if (!kinc || kinc->kind!=EXPR_ASSIGN || kinc->op!=TOK_PLUSEQ || !kinc->lhs || kinc->lhs->kind!=EXPR_IDENT ||
        kinc->lhs->path_len>1 || kinc->lhs->names_item || !kinc->rhs || kinc->rhs->kind!=EXPR_INT || kinc->rhs->int_val!=1) return false;
    Text vk=path(g,kinc->lhs);
    if (eq(vi,vj) || eq(vi,vk) || eq(vj,vk) || eq(vi,e1) || eq(vi,e2) || eq(vj,e1) || eq(vj,e2) || eq(vk,e1) || eq(vk,e2)) return false;
    Expr *tb=ife->then_branch,*eb=ife->else_branch;
    if (tb->kind!=EXPR_BLOCK || eb->kind!=EXPR_BLOCK || tb->tail_expr || eb->tail_expr || tb->stmt_count!=2 || eb->stmt_count!=2) return false;
    if (tb->stmts[0]->kind!=STMT_EXPR || tb->stmts[1]->kind!=STMT_EXPR || eb->stmts[0]->kind!=STMT_EXPR || eb->stmts[1]->kind!=STMT_EXPR) return false;
    Text td,tk,ts,ti,ed,ek,es,ei;
    if (!is_copy_elem(g,tb->stmts[0]->expr,&td,&tk,&ts,&ti) || !is_copy_elem(g,eb->stmts[0]->expr,&ed,&ek,&es,&ei)) return false;
    if (!eq(td,ed) || !eq(ts,es) || eq(td,ts) || !eq(tk,vk) || !eq(ek,vk)) return false;
    /* Match either `if src[j] < src[i] { take j } else { take i }` or `if src[i] <= src[j] { take i } else { take j }`. */
    Expr *ic=ife->cond;
    if (!ic || ic->kind!=EXPR_BINARY || !ic->lhs || ic->lhs->kind!=EXPR_INDEX || !ic->rhs || ic->rhs->kind!=EXPR_INDEX) return false;
    if (!ic->lhs->lhs || ic->lhs->lhs->kind!=EXPR_IDENT || !eq(path(g,ic->lhs->lhs),ts)) return false;
    if (!ic->rhs->lhs || ic->rhs->lhs->kind!=EXPR_IDENT || !eq(path(g,ic->rhs->lhs),ts)) return false;
    if (!ic->lhs->rhs || ic->lhs->rhs->kind!=EXPR_IDENT || !ic->rhs->rhs || ic->rhs->rhs->kind!=EXPR_IDENT) return false;
    Text cl=path(g,ic->lhs->rhs),cr=path(g,ic->rhs->rhs);
    bool match_cmp=false;
    if (ic->op==TOK_LT && eq(cl,vj) && eq(cr,vi) && eq(ti,vj) && eq(ei,vi) && is_inc1(g,tb->stmts[1]->expr,vj) && is_inc1(g,eb->stmts[1]->expr,vi)) match_cmp=true;
    if (ic->op==TOK_LE && eq(cl,vi) && eq(cr,vj) && eq(ti,vi) && eq(ei,vj) && is_inc1(g,tb->stmts[1]->expr,vi) && is_inc1(g,eb->stmts[1]->expr,vj)) match_cmp=true;
    if (!match_cmp) return false;
    /* Match the two tail loops in either order. */
    bool tails=(is_merge_tail(g,w1,vi,e1,td,vk,ts) && is_merge_tail(g,w2,vj,e2,td,vk,ts)) ||
               (is_merge_tail(g,w1,vj,e2,td,vk,ts) && is_merge_tail(g,w2,vi,e1,td,vk,ts));
    if (!tails) return false;
    /* Verify types: usize cursors/bounds, distinct Vec<int> containers. */
    Value iv=lookup(g->vars,vi),jv=lookup(g->vars,vj),kv=lookup(g->vars,vk),e1v=lookup(g->vars,e1),e2v=lookup(g->vars,e2);
    Value sv=lookup(g->vars,ts),dv=lookup(g->vars,td);
    if (!iv.code || !jv.code || !kv.code || !e1v.code || !e2v.code || !sv.code || !dv.code) return false;
    if (iv.given || jv.given || kv.given || e1v.given || e2v.given || sv.given || dv.given) return false;
    if (!eq(iv.type,"usize") || !eq(jv.type,"usize") || !eq(kv.type,"usize") || !eq(e1v.type,"usize") || !eq(e2v.type,"usize")) return false;
    sv=deref(g,sv); dv=deref(g,dv);
    if (!generic(sv.type,"Vec") || !generic(dv.type,"Vec") || !eq(sv.type,dv.type)) return false;
    Text et=elem(g,sv.type);
    if (!integer(et) || strstr(et,"128") || eq(et,"char")) return false;
    Text ct=ctype(g,et);
    /* Emit runtime guard + sortedness check + both-ends fast path with exact 3-loop fallback. */
    line(g,"{"); g->indent++;
    line(g,"bool cl_bm_ok = ((const void *)%s.data != (const void *)%s.data && %s < %s && %s < %s && %s <= %s.len && %s <= %s.len);",
        sv.code,dv.code,iv.code,e1v.code,jv.code,e2v.code,e1v.code,sv.code,e2v.code,sv.code);
    line(g,"size_t cl_bm_n1 = cl_bm_ok ? (%s - %s) : 0, cl_bm_n2 = cl_bm_ok ? (%s - %s) : 0;",e1v.code,iv.code,e2v.code,jv.code);
    line(g,"if (cl_bm_ok) cl_bm_ok = (cl_bm_n1 >= 16 && cl_bm_n2 >= 16 && %s <= %s.len && cl_bm_n1 <= %s.len - %s && cl_bm_n2 <= %s.len - %s - cl_bm_n1);",
        kv.code,dv.code,dv.code,kv.code,dv.code,kv.code);
    line(g,"if (cl_bm_ok) {"); g->indent++;
    line(g,"const %s *CLACK_RESTRICT cl_ms = (const %s *)%s.data;",ct,ct,sv.code);
    line(g,"uint64_t cl_uns = 0;");
    line(g,"for (size_t cl_p = %s, cl_pe = %s - 1; cl_p < cl_pe; ++cl_p) cl_uns |= (uint64_t)(cl_ms[cl_p] > cl_ms[cl_p + 1]);",iv.code,e1v.code);
    line(g,"for (size_t cl_p = %s, cl_pe = %s - 1; cl_p < cl_pe; ++cl_p) cl_uns |= (uint64_t)(cl_ms[cl_p] > cl_ms[cl_p + 1]);",jv.code,e2v.code);
    line(g,"cl_bm_ok = (cl_uns == 0);");
    g->indent--; line(g,"}");
    line(g,"if (cl_bm_ok) {"); g->indent++;
    line(g,"const %s *CLACK_RESTRICT cl_ms = (const %s *)%s.data;",ct,ct,sv.code);
    line(g,"%s *CLACK_RESTRICT cl_md = (%s *)%s.data;",ct,ct,dv.code);
    line(g,"size_t cl_i1 = %s, cl_i2 = %s, cl_j1 = %s, cl_j2 = %s;",iv.code,e1v.code,jv.code,e2v.code);
    line(g,"size_t cl_k1 = %s, cl_kend = %s + cl_bm_n1 + cl_bm_n2, cl_k2 = cl_kend - 1;",kv.code,kv.code);
    line(g,"while (cl_i1 < cl_i2 && cl_j1 < cl_j2) {"); g->indent++;
    line(g,"%s cl_vi = cl_ms[cl_i1], cl_vj = cl_ms[cl_j1];",ct);
    line(g,"bool cl_c1 = (cl_vj < cl_vi);");
    line(g,"cl_md[cl_k1++] = cl_c1 ? cl_vj : cl_vi;");
    line(g,"cl_j1 += cl_c1; cl_i1 += !cl_c1;");
    line(g,"%s cl_vi2 = cl_ms[cl_i2 - 1], cl_vj2 = cl_ms[cl_j2 - 1];",ct);
    line(g,"bool cl_c2 = (cl_vi2 > cl_vj2);");
    line(g,"cl_md[cl_k2--] = cl_c2 ? cl_vi2 : cl_vj2;");
    line(g,"cl_i2 -= cl_c2; cl_j2 -= !cl_c2;");
    g->indent--; line(g,"}");
    line(g,"if (cl_i1 < cl_i2) memcpy(cl_md + cl_k1, cl_ms + cl_i1, (cl_i2 - cl_i1) * sizeof(%s));",ct);
    line(g,"if (cl_j1 < cl_j2) memcpy(cl_md + cl_k1, cl_ms + cl_j1, (cl_j2 - cl_j1) * sizeof(%s));",ct);
    line(g,"%s = %s; %s = %s; %s = cl_kend;",iv.code,e1v.code,jv.code,e2v.code,kv.code);
    g->indent--; line(g,"} else {"); g->indent++;
    discard(g,eval(g,w0,"()"));
    discard(g,eval(g,w1,"()"));
    discard(g,eval(g,w2,"()"));
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    return true;
}
/* Normalize the two ways of reading the element (src[i], or its local
 * copy) together. Only total unsigned operations with literal operands
 * are admitted, so rereading the same element gives the same key. */
static Text scatter_key(CG *g,Expr *a,Expr *b,Text src,Text i,Text x,Text et,int depth) {
    if (!a || !b || depth>12) return NULL;
    if (eq(indexed_by(g,a,i),src) && is_ident_of(g,b,x)) return "cl_px";
    if (a->kind!=b->kind) return NULL;
    if (!depth && a->kind==EXPR_CAST && eq(type(g,a->cast_type),"usize") && eq(type(g,b->cast_type),"usize"))
        return scatter_key(g,operand(a),operand(b),src,i,x,et,depth+1);
    if (a->kind!=EXPR_BINARY || a->op!=b->op || !a->rhs || !b->rhs ||
        a->rhs->kind!=EXPR_INT || b->rhs->kind!=EXPR_INT || a->rhs->int_val!=b->rhs->int_val) return NULL;
    int64_t k=a->rhs->int_val;
    if (k<0 || k>INT32_MAX || a->rhs->num_suffix || b->rhs->num_suffix) return NULL;
    Text op=a->op==TOK_SHR?">>":a->op==TOK_AMP?"&":a->op==TOK_PIPE?"|":a->op==TOK_CARET?"^":
            a->op==TOK_PERCENT && k?"%":a->op==TOK_SLASH && k?"/":NULL;
    if (!op || (a->op==TOK_SHR && k>=(eq(et,"u64")?64:32))) return NULL;
    Text left=scatter_key(g,a->lhs,b->lhs,src,i,x,et,depth+1);
    return left?fmt(g,"(%s %s %d)",left,op,(int)k):NULL;
}
static bool bucket_inc(CG *g,Expr *a,Text pos,Text key) {
    return assigning(a,TOK_PLUSEQ) && eq(indexed_by(g,a->lhs,key),pos) && small_int(a->rhs,1);
}
static Text scatter_bound(CG *g,Expr *e,Text vec,Value v) {
    return is_vec_len_call(g,e,vec)?fmt(g,"%s.len",v.code):size_bound(g,e);
}
/* Zero, histogram, exclusive scan, scatter. The zero loop must cover
 * exactly the bucket vector. Its final cursor is overwritten before use. */
static bool try_counting_scatter(CG *g,Expr *block_,int at) {
    if (!g->opt->release_mode || g->whole || g->fn_unsafe || g->aliased || g->sure || g->fills || g->tallies ||
        !g->fn || g->fn->generic_count || g->sim || at+7>block_->stmt_count) return false;
    Expr *s[8],*end[4],*body[4];
    for (int q=0;q<8;q++) s[q]=statement_at(block_,at+q);
    Text i=NULL;
    for (int q=0;q<4;q++) {
        Expr *w=s[q<2?2*q:2*q+1];
        if (!w || w->kind!=EXPR_WHILE || w->label || w->invariant_expr) return false;
        Expr *c=w->cond?w->cond:w->lhs,*b=loop_body(w);
        if (!c || c->kind!=EXPR_BINARY || c->op!=TOK_LT || !statements(b,q+2) || b->tail_expr) return false;
        if (!q) i=plain_name(g,c->lhs);
        if (!i || !is_ident_of(g,c->lhs,i) || !is_inc1(g,statement_at(b,q+1),i)) return false;
        end[q]=c->rhs; body[q]=b;
    }
    Value iv=lookup(g->vars,i);
    if (iv.given || !eq(iv.type,"usize") || !iv.code) return false;
    for (int q=1;q<=6;q++) if (q==1 || q==4 || q==6)
        if (!assigning(s[q],TOK_EQ) || !is_ident_of(g,s[q]->lhs,i)) return false;
    Expr *zero=statement_at(body[0],0);
    if (!assigning(zero,TOK_EQ) || !small_int(zero->rhs,0) || !small_int(s[4]->rhs,0)) return false;
    Text pos=indexed_by(g,zero->lhs,i);
    Stmt *h=body[1]->stmts[0],*sz=body[2]->stmts[0],*px=body[3]->stmts[0],*k=body[3]->stmts[1];
    if (!pos || !let_name(h) || !let_name(sz) || !let_name(px) || !let_name(k)) return false;
    Expr *hist=statement_at(body[1],1),*scan=statement_at(body[2],1),*add=statement_at(body[2],2),*put=statement_at(body[3],2);
    if (!bucket_inc(g,hist,pos,let_name(h)) || !bucket_inc(g,statement_at(body[3],3),pos,let_name(k)) ||
        !eq(indexed_by(g,sz->let_init,i),pos) || !assigning(scan,TOK_EQ) || !eq(indexed_by(g,scan->lhs,i),pos) ||
        !assigning(add,TOK_PLUSEQ) || !is_ident_of(g,add->rhs,let_name(sz)) ||
        !assigning(put,TOK_EQ) || !is_ident_of(g,put->rhs,let_name(px)) || !put->lhs || put->lhs->kind!=EXPR_INDEX ||
        !eq(indexed_by(g,put->lhs->rhs,let_name(k)),pos)) return false;
    Text src=indexed_by(g,px->let_init,i),dst=plain_name(g,put->lhs->lhs),acc=plain_name(g,scan->rhs);
    if (!src || !dst || !acc || !is_ident_of(g,add->lhs,acc)) return false;
    Stmt *init=block_->stmts[at+3];
    bool declared=eq(let_name(init),acc);
    Value av=lookup(g->vars,acc);
    if (declared) {
        if (av.code || (init->let_type && !eq(type(g,init->let_type),"usize"))) return false;
    } else if (!assigning(s[3],TOK_EQ) || !is_ident_of(g,s[3]->lhs,acc) || !av.code || av.given || !eq(av.type,"usize")) return false;
    Text names[]={i,acc,pos,src,dst,let_name(px),let_name(k)};
    for (int a=0;a<7;a++) {
        for (int b=0;b<a;b++) if (eq(names[a],names[b])) return false;
        if (a<5 && (eq(names[a],let_name(sz)) || eq(names[a],let_name(h)))) return false;
    }
    Value p=loop_vec(g,pos),v=loop_vec(g,src),d=loop_vec(g,dst);
    if (!eq(p.type,"Vec<usize>") || !eq(v.type,d.type) || (!eq(v.type,"Vec<u64>") && !eq(v.type,"Vec<usize>"))) return false;
    Text et=elem(g,v.type),ct=ctype(g,et);
    Stmt *lets[]={h,sz,px,k};
    for (int q=0;q<4;q++) if (lets[q]->let_type && !eq(type(g,lets[q]->let_type),q==2?et:"usize")) return false;
    Text key=scatter_key(g,h->let_init,k->let_init,src,i,let_name(px),et,0);
    if (!key || (eq(et,"u64") && h->let_init->kind!=EXPR_CAST)) return false;
    Expr *start=declared?init->let_init:s[3]->rhs;
    Expr *bounds[]={start,s[1]->rhs,s[6]->rhs,end[0],end[1],end[2],end[3]};
    for (int q=0;q<7;q++) if (mentions(bounds[q],i) || mentions(bounds[q],acc)) return false;
    Text base=size_bound(g,start),first=size_bound(g,s[1]->rhs),buckets=scatter_bound(g,end[0],pos,p);
    if (!base || !eq(first,size_bound(g,s[6]->rhs)) || !eq(buckets,scatter_bound(g,end[2],pos,p))) return false;
    Text limit=scatter_bound(g,end[1],src,v),safe_end="true";
    if (limit) {
        if (!eq(limit,scatter_bound(g,end[3],src,v))) return false;
    } else {
        Expr *a=end[1],*b=end[3];
        if (!a || !b || a->kind!=EXPR_BINARY || b->kind!=EXPR_BINARY || a->op!=TOK_PLUS || b->op!=TOK_PLUS ||
            !eq(first,size_bound(g,a->lhs)) || !eq(first,size_bound(g,b->lhs))) return false;
        Text count=size_bound(g,a->rhs);
        if (!eq(count,size_bound(g,b->rhs))) return false;
        safe_end=fmt(g,"%s <= SIZE_MAX - cl_first",count);
        limit=fmt(g,"(cl_first + %s)",count);
    }

    g->reads=NULL; g->simple=false; g->zero_vec=g->zero_end=NULL;
    if (declared) { let_var(g,acc,val("usize","0")); av=lookup(g->vars,acc); }
    line(g,"{"); g->indent++;
    line(g,"size_t cl_first = %s, cl_base = %s, cl_buckets = %s;",first,base,buckets);
    line(g,"bool cl_fits = %s;",safe_end);
    line(g,"size_t cl_last = cl_fits ? %s : 0;",limit);
    line(g,"if (cl_fits && %s == 0 && cl_buckets == %s.len && cl_last >= cl_first && cl_last <= %s.len &&",
        iv.code,p.code,v.code);
    line(g,"    cl_base <= %s.len && cl_last - cl_first <= %s.len - cl_base && %s && %s && %s) {",
        d.code,d.code,apart_vec(g,p,v),apart_vec(g,p,d),apart_vec(g,v,d)); g->indent++;
    line(g,"size_t *CLACK_RESTRICT cl_pos = (size_t *)%s.data;",p.code);
    line(g,"const %s *CLACK_RESTRICT cl_src = (const %s *)%s.data;",ct,ct,v.code);
    line(g,"%s *CLACK_RESTRICT cl_dst = (%s *)%s.data;",ct,ct,d.code);
    line(g,"for (size_t cl_k = 0; cl_k < cl_buckets; ++cl_k) cl_pos[cl_k] = 0;");
    line(g,"size_t cl_duplicates = 0;");
    line(g,"for (size_t cl_i = cl_first; cl_i < cl_last; ++cl_i) {"); g->indent++;
    line(g,"%s cl_px = cl_src[cl_i];",ct);
    line(g,"size_t cl_key = clack_bounds_shifted((size_t)%s, cl_buckets, %s);",key,loc(g,hist->lhs));
    line(g,"cl_duplicates |= cl_pos[cl_key]++;");
    g->indent--; line(g,"}");
    /* Every cursor is base plus a partial sum of the histogram. Its total is
     * last-first, so neither scan nor scatter can overflow or leave dst. */
    line(g,"if (cl_last - cl_first == cl_buckets && !cl_duplicates) {"); g->indent++;
    line(g,"for (size_t cl_i = cl_first; cl_i < cl_last; ++cl_i) {"); g->indent++;
    line(g,"%s cl_px = cl_src[cl_i]; cl_dst[cl_base + (size_t)%s] = cl_px;",ct,key);
    g->indent--; line(g,"}");
    line(g,"for (size_t cl_k = 0; cl_k < cl_buckets; ++cl_k) cl_pos[cl_k] = cl_base + cl_k + 1;");
    g->indent--; line(g,"} else {"); g->indent++;
    line(g,"size_t cl_at = cl_base;");
    line(g,"for (size_t cl_k = 0; cl_k < cl_buckets; ++cl_k) {"); g->indent++;
    line(g,"size_t cl_n = cl_pos[cl_k]; cl_pos[cl_k] = cl_at; cl_at += cl_n;");
    g->indent--; line(g,"}");
    line(g,"for (size_t cl_i = cl_first; cl_i < cl_last; ++cl_i) {"); g->indent++;
    line(g,"%s cl_px = cl_src[cl_i]; cl_dst[cl_pos[(size_t)%s]++] = cl_px;",ct,key);
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    line(g,"%s = cl_last; %s = cl_base + (cl_last - cl_first);",iv.code,av.code);
    g->indent--; line(g,"} else {"); g->indent++;
    for (int q=0;q<8;q++) {
        if (q==3 && declared) line(g,"%s = %s;",av.code,base);
        else discard(g,eval(g,s[q],"()"));
    }
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    return true;
}
static Value block(CG *g,Expr *e,Text expected) {
    if (!e) return unit();
    if (e->here) return here_block(g,e,expected);
    if (e->kind!=EXPR_BLOCK && e->kind!=EXPR_UNSAFE) return eval(g,e,expected);
    Binding *scope=g->vars; int born=g->births;
    Drop *mark=g->drops;
    Text saved_zv=g->zero_vec,saved_ze=g->zero_end; g->zero_vec=g->zero_end=NULL;
    Value tail=unit(); size_t before_pass;
    for (int i=0;i<e->stmt_count;i++) {
        if (g->zero_vec) {
            /* Keep zero_vec only across a simple scalar init (`i = 0;` / `i = start;`) or into the immediately following `while` loop. */
            Stmt *st0=e->stmts[i];
            bool keep=st0->kind==STMT_EXPR && st0->expr && (st0->expr->kind==EXPR_WHILE ||
                (st0->expr->kind==EXPR_ASSIGN && st0->expr->op==TOK_EQ && st0->expr->lhs->kind==EXPR_IDENT &&
                 !eq(path(g,st0->expr->lhs),g->zero_vec) && counts_only(st0->expr->rhs)));
            if (!keep) g->zero_vec=g->zero_end=NULL;
        }
        if (e->stmts[i]->kind==STMT_EXPR && e->stmts[i]->expr && e->stmts[i]->expr->kind==EXPR_WHILE) {
            if (TRY_PASS(try_counting_scatter,e,i)) {
                g->zero_vec=g->zero_end=NULL;
                if (i+7==e->stmt_count) goto block_done;
                i+=7; continue;
            }
            Expr *w0=e->stmts[i]->expr;
            Expr *w1=(i+1<e->stmt_count && e->stmts[i+1]->kind==STMT_EXPR)?e->stmts[i+1]->expr:NULL;
            Expr *w2=(i+2<e->stmt_count && e->stmts[i+2]->kind==STMT_EXPR)?e->stmts[i+2]->expr:(i+2==e->stmt_count && e->tail_expr?e->tail_expr:NULL);
            if (w1 && w2 && TRY_PASS(try_both_ends_merge,w0,w1,w2)) {
                g->zero_vec=g->zero_end=NULL;
                if (i+2==e->stmt_count && e->tail_expr) { i=e->stmt_count; tail=unit(); goto block_done; }
                i+=2; continue;
            }
        }
        Stmt *st=e->stmts[i];
        directive(g,st->span); simulated_line(g,st->span);
        if (st->kind==STMT_LET && st->let_init && st->let_init->kind==EXPR_CLOSURE) continue;
        Drop *first=g->drops; Binding *known_before=g->vars,*made=NULL; bool alone=false;
        bool simple=g->stays && simple_statement(st);
        if (!simple && !(st->kind==STMT_EXPR && st->expr && st->expr->kind==EXPR_IF && counts_only(st->expr->cond))) g->reads=NULL;
        g->simple=simple;
        if (st->kind==STMT_LET) {
            Text t=st->let_type?opened(g,type(g,st->let_type),st->let_type,false):NULL;
            if (!known(t)) t=container_hint(g,e,i,st);
            if (!known(t) || !st->let_type) { Text f=found_hint(g,e,i,st); if (f && !option(t)) t=f; }
            bool twice=st->let_init && st->let_init->kind==EXPR_UNARY && st->let_init->op==TOK_AMP && operand(st->let_init) && operand(st->let_init)->kind==EXPR_IDENT && lookup(g->vars,path(g,operand(st->let_init))).code && starts(lookup(g->vars,path(g,operand(st->let_init))).type,"&");  /* `let k = &g;` of a `&T` is a `&&T` */
            if (!known(t) && !twice && st->let_pat && st->let_pat->kind==PAT_IDENT && lends_places(st->let_init)) t="&_";
            bool parts=list_of_parts(g,st->let_init) && st->let_pat && st->let_pat->kind==PAT_IDENT && !st->let_pat->is_mut && !st->let_mut && !st->let_type && stays_whole(g,st->let_pat->name,e,i);
            if (parts) st->let_init->packed=true;
            if (!t && !g->fn->generic_count && clack_gives_ref(st->let_init)) t="&_";
            if (st->let_pat && st->let_pat->kind==PAT_IDENT && (st->let_pat->text==TEXT_VIEW || ((st->let_mut || st->let_pat->is_mut) && !g->fn->generic_count)) && as_itself(t) && said_text(st->let_init)) t="String";  /* a name that is given others later: what those are in may end before it */
            Value rhs=st->let_init?eval(g,st->let_init,t):tmp(g,prefer(t,"i64"),NULL);
            if (st->let_init) rhs=made_text(g,rhs,first);
            alone=st->let_init && lasts_on(g,st->let_init,rhs,first) && !has_refs(g,behind_type(g,rhs.type),0);
            if (st->let_type && st->let_init && known(t) && !empty(t) && empty(rhs.type)) rhs=tmp(g,t,NULL);  /* `let x: T = panic!(..)` does not get here */
            if (!st->let_type && st->let_init && (st->let_mut || (st->let_pat && st->let_pat->is_mut))) rhs=adapt(g,rhs,as_kept(g,st->let_init,rhs.type),st->let_init);
            made=g->vars;
            if (parts) {
                name_it(g,st->let_pat->name,rhs,false);
                g->vars->val.seen=true;  /* what is taken out of it is copied */
                if (g->drops && g->drops->value.code && eq(g->drops->value.code,g->vars->val.code)) g->drops->value.views=true;
                continue;
            }
            if (clack_names_list(st) && generic(rhs.type,"Vec") && !rhs.movable && !g->fn->generic_count) { rhs=val(fmt(g,"&%s",rhs.type),fmt(g,"&(%s)",rhs.code)); rhs.looked=true; }  /* it refers to the list, as in Rust, and nothing is copied */
            if (st->let_type) rhs.given=false;  /* the program calls it an option itself */
            if (st->let_pat && st->let_pat->kind!=PAT_IDENT && st->let_pat->kind!=PAT_WILDCARD) {
                bool through=g->window,was=g->lent,copies=g->copies; g->copies=st->let_init && st->let_init->copies;
                if (st->let_init && st->let_init->claimed) claimed(g,st->let_init,rhs);
                g->window=st->let_init && st->let_init->window; g->lent=!g->window && st->let_init && lent_mut(st->let_init,rhs);
                if (g->lent) rhs=pointed(g,rhs);  /* `let (a, b) = &mut t;`: the names are references into t */
                if (!g->window && !g->lent && !rhs.movable && *rhs.type!='&' && in_reach(rhs) && one_only(g,rhs.type)) rhs.movable=true;  /* the names take their parts out of it */
                pattern(g,st->let_pat,rhs,true); g->window=through; g->lent=was; g->copies=copies;
            }
            else {
                Text name=st->let_pat?st->let_pat->name:NULL;
                if (rhs.seen>1 && !st->let_type && name && !st->let_mut && !st->let_pat->is_mut) {  /* another name for what a name of a pattern refers to */
                    bool through=g->window; g->window=true; let_part(g,name,rhs); g->window=through;
                    continue;
                }
                bool high=name && st->let_init && shifted_down(g,st->let_init,rhs.type);
                name_it(g,name,rhs,name && st->let_init && !(st->let_pat && st->let_pat->is_mut) && !st->let_mut && stands_for(g,rhs,st->let_init,name,NULL,e,i));
                if (high && g->vars && eq(g->vars->name,name)) g->vars->val.shifted=true;
            }
        } else if (st->kind==STMT_PROVE) assertion(g,st->expr,MIR_PROVE,"prove!");
        else if (st->kind==STMT_EXPR) {
            if (!st->has_semi && !e->tail_expr && i==e->stmt_count-1) tail=text_out(g,e,st->expr,&expected);
            else {
                Drop *before=g->drops; bool lent=g->lent_tmp; g->lent_tmp=false;
                discard(g,expr(g,st->expr,"()")); lent_to(g,NULL);
                if (!g->lent_tmp) leave(g,before);  /* its temporaries are done with */
                else { g->vars=known_before; end_temporaries(g,before,known_before,known_before,st->expr,false,false); }
                g->lent_tmp|=lent;
            }
        }
        if (st->kind==STMT_LET && !st->whole) end_temporaries(g,first,known_before,made?made:known_before,st->let_init,st->guards_end,alone);
        if (simple) statement_read(g,st); else g->reads=NULL;
        g->simple=false;
    }
    g->reads=NULL;
    Expr *end=e->tail_expr?e->tail_expr:e->kind==EXPR_UNSAFE?operand(e):NULL;
    if (end && end->kind!=EXPR_WHILE) g->zero_vec=g->zero_end=NULL;  /* a part of it (`match { pos[0] = 9; i } { .. }`) may write to the list before a loop in it */
    if (end) {
        directive(g,end->span); simulated_line(g,end->span); tail=text_out(g,e,end,&expected);
        /* A name that stands for a part of something ends here, and with it the promise that the something does not change. */
        if (tail.seen && managed(g,tail.type) && g->vars!=scope && e!=g->fn->body && !(tail.seen>1 && expected && *expected=='&')) tail=copy(g,tail);
        if (end->kind==EXPR_IDENT) for (Binding *b=g->vars;b && b!=scope;b=b->next) {
            if (b->val.code==tail.code) { tail=given_up(g,tail); break; }
            if (b->name && eq(b->name,end->str_val)) {
                if (tail.type && *tail.type=='&' && b->val.type && *b->val.type!='&' && in_reach(b->val)) error(g,end->span,fmt(g,"type mismatch: expected a reference, `%s`, found a value that ends here",tail.type));
                break;
            }
        }
    }
    if (e->loose) { for (Drop *d=g->drops;d && d!=mark;d=d->next) d->over=true; return tail; }
    lends_end(g,scope,born,tail.type,end?end->span:e->span,false);
    names_end(g,scope);
    if (g->drops!=mark) {
        /* Materialize even a scalar projection (e.g. s.len) before dropping
         * its backing storage. Only the tail escapes this lexical block. */
        if (empty(expected)) { discard(g,tail); tail=unit(); }
        if (!empty(tail.type)) {
            if (e==g->fn->body && !g->probing && !g->in_here && !g->dead) stays_here(g,tail,end?end:e);
            bool given=tail.given;
            tail=managed(g,tail.type)?transfer(g,tail):local(g,tail.type,tail.code);
            tail.movable=managed(g,tail.type); tail.given=given;
        }
        g->ending=e==g->fn->body && ends_program(g);
        leave(g,mark);
        g->ending=false;
        track(g,tail);
        if (tail.movable) g->drops->tmp=true;
    }
    if (false) { block_done: leave(g,mark); names_end(g,scope); }
    g->zero_vec=saved_zv; g->zero_end=saved_ze;
    return tail;
}

/* The type of a place, also where the type checker did not find it out: of a variable, of a field, of an element. */
static Text place_type(CG *g,Expr *e) {
    if (!e) return NULL;
    if (e->kind==EXPR_IDENT && !e->names_item) return lookup(g->vars,e->str_val).type;
    Text t=hint(g,e); if (t && !unsaid(t)) return t;
    if (e->kind==EXPR_METHOD_CALL) {  /* of a type of the program or the library: what its method gives */
        t=place_type(g,operand(e)); while (t && *t=='&') t+=starts(t,"&mut ")?5:1;
        if (t && (option(t) || result(t)) && (starts(e->method_name,"unwrap") || eq(e->method_name,"expect"))) return arg(g,t,0);
        for (int i=0;t && i<g->p->impl_count;i++) for (int j=0;j<g->p->all_impls[i]->method_count;j++) {
            Item *im=g->p->all_impls[i],*m=im->methods[j];
            if (eq(m->name,e->method_name) && eq(im->target_type,t)) return m->ret_type?type(g,m->ret_type):"()";
        }
        return NULL;
    }
    if (e->kind!=EXPR_FIELD && e->kind!=EXPR_INDEX && !(e->kind==EXPR_UNARY && e->op==TOK_STAR)) return NULL;
    t=place_type(g,e->kind==EXPR_UNARY?operand(e):e->lhs?e->lhs:e->callee); while (t && *t=='&') t+=starts(t,"&mut ")?5:1;
    if (!t || e->kind==EXPR_UNARY) return t;
    if (e->kind==EXPR_INDEX) return (generic(t,"Vec") || is_arr(t))?elem(g,t):NULL;
    Item *it=user_type(g,t); Text n=e->method_name?e->method_name:e->str_val;
    for (int i=0;it && i<it->field_count;i++) if (eq(it->fields[i].name,n)) return type(g,it->fields[i].type);
    return NULL;
}
static bool room_for_refs(CG *g,Expr *on) {
    Text t=place_type(g,on); while (t && *t=='&') t+=starts(t,"&mut ")?5:1;
    return has_refs(g,t,0);
}
/* Whether the value of e, which is in the statement `all`, may refer to a temporary of that statement. */
static Expr *let_in(Expr *e,Text n) {
    if (!e) return NULL;
    Expr *in[]={e->lhs,e->rhs,e->callee,e->cond,e->then_branch,e->else_branch,e->tail_expr,e->for_iter},*r;
    for (int i=0;i<e->stmt_count;i++) {
        if (e->stmts[i]->let_pat && eq(e->stmts[i]->let_pat->name,n)) return e->stmts[i]->let_init;
        if ((r=let_in(e->stmts[i]->let_init,n)) || (r=let_in(e->stmts[i]->expr,n))) return r;
    }
    for (int i=0;i<8;i++) if ((r=let_in(in[i],n))) return r;
    for (int i=0;i<e->arg_count;i++) if ((r=let_in(e->args[i],n))) return r;
    for (int i=0;i<e->arm_count;i++) if ((r=let_in(e->arms[i].guard,n)) || (r=let_in(e->arms[i].body,n))) return r;
    return NULL;
}
static bool of_temporary(CG *g,Expr *all,Expr *e,int deep) {
    if (!e || deep>20) return e!=NULL;
    Expr *on=e->callee?e->callee:e->lhs; Text t=e->resolved_type;
    switch (e->kind) {
    case EXPR_INT:case EXPR_FLOAT:case EXPR_BOOL:case EXPR_CHAR:case EXPR_STR:case EXPR_BINARY:case EXPR_CAST:case EXPR_PATH:return false;
    case EXPR_IDENT: { if (lookup(g->vars,path(g,e)).code) return false; Expr *of=let_in(all,e->str_val); return !of || of_temporary(g,all,of,deep+1); }
    case EXPR_FIELD:case EXPR_INDEX:return of_temporary(g,all,on,deep+1);
    case EXPR_UNARY:return of_temporary(g,all,operand(e),deep+1);
    case EXPR_BLOCK:return of_temporary(g,all,e->tail_expr,deep+1);
    case EXPR_TUPLE:case EXPR_CALL:case EXPR_MACRO_CALL:
        if (e->kind==EXPR_MACRO_CALL && eq(e->method_name,"format")) return false;
        for (int i=0;i<e->arg_count;i++) if (of_temporary(g,all,e->args[i],deep+1)) return true;
        return false;
    case EXPR_METHOD_CALL:return !(t && *t!='_' && !strstr(t,"_") && !has_refs(g,t,0));
    default:return true;
    }
}
/* Whether something that outlives the statement may point to a temporary of it now: this stores into what has room for a reference. */
static bool may_store(CG *g,Expr *all,Expr *e) {
    if (e->kind==EXPR_ASSIGN) return of_temporary(g,all,e->rhs,0);
    if (e->kind!=EXPR_METHOD_CALL) return true;
    for (int i=0;i<e->arg_count;i++) if (of_temporary(g,all,e->args[i],0)) return true;
    return false;
}
static bool may_keep_in(CG *g,Expr *all,Expr *e) {
    if (!e) return false;
    if (e->kind==EXPR_UNARY && e->op==TOK_AMP && e->is_mut_ref && (operand(e)->kind==EXPR_CALL || operand(e)->kind==EXPR_STRUCT_LIT || operand(e)->kind==EXPR_TUPLE)) return may_keep_in(g,all,operand(e));  /* a temporary itself */
    Expr *on=e->kind==EXPR_ASSIGN?e->lhs:e->kind==EXPR_UNARY && e->op==TOK_AMP && e->is_mut_ref?operand(e):
        e->kind==EXPR_METHOD_CALL && (clack_mutates_receiver(e->method_name) || own_method(g,e->method_name,true))?(e->callee?e->callee:e->lhs):NULL;
    Expr *own=on && on->kind==EXPR_IDENT && on->path_len<2 && !lookup(g->vars,path(g,on)).code?let_in(all,path(g,on)):NULL;  /* a list that the statement itself makes, as a chain of closures does, ends with it */
    bool ends=own && own->kind==EXPR_CALL && own->resolved_type && *own->resolved_type!='&' && *own->resolved_type!='_';
    if (on && !ends && room_for_refs(g,on) && may_store(g,all,e)) return true;
    Expr *in[]={e->lhs,e->rhs,e->callee,e->cond,e->then_branch,e->else_branch,e->tail_expr,e->for_iter};
    for (int i=0;i<8;i++) if (may_keep_in(g,all,in[i])) return true;
    for (int i=0;i<e->arg_count;i++) if (may_keep_in(g,all,e->args[i])) return true;
    for (int i=0;i<e->field_count;i++) if (may_keep_in(g,all,e->fields[i].value)) return true;
    for (int i=0;i<e->arm_count;i++) if (may_keep_in(g,all,e->arms[i].guard) || may_keep_in(g,all,e->arms[i].body)) return true;
    for (int i=0;i<e->stmt_count;i++) if (may_keep_in(g,all,e->stmts[i]->let_init) || may_keep_in(g,all,e->stmts[i]->expr)) return true;
    return false;
}
static bool may_keep(CG *g,Expr *e) { return may_keep_in(g,e,e); }
/* The `drop` of a temporary runs when its statement is over. `own`: what comes after it in the list of names is what the statement itself
 * names, `alone`: which refers to nothing but one of them that stays; from there to `vars` are those of closures that were written out in it, which nobody can use later. */
static void end_temporaries(CG *g,Drop *before,Binding *vars,Binding *own,Expr *e,bool guards_end,bool alone) {
    if (g->dead) return;
    bool asked=false;
    for (Drop *d=g->drops;d && d!=before;d=d->next) {
        if (!(d->tmp || d->over) || !(one_only(g,d->value.type) || holds_ends(g,d->value.type))) continue;  /* others see when the end of a channel goes */
        bool named=false,refs=false;
        for (Binding *b=g->vars;b && b!=own;b=b->next) {
            named|=strstr(b->val.code,d->value.code)!=NULL; refs|=!alone && has_refs(g,b->val.type,0);
            for (Binding *in=own;in && in!=vars && !named;in=in->next) named|=in->val.code && *in->val.code && strstr(b->val.code,in->val.code);
        }
        /* What a lock guards stays where it is when the guard goes: only the lock is given back. */
        Text of=d->value.type; while (result(of) || option(of)) of=arg(g,of,0);
        Item *it=user_type(g,of); bool guard=it && (starts(it->name,"MutexGuard_") || starts(it->name,"RwLockReadGuard_") || starts(it->name,"TaskGuard_") || starts(it->name,"TaskRwLockReadGuard_") || starts(it->name,"Ref_") || starts(it->name,"RefMut_")) && it->span.file_id>=0 && starts(file(g,it->span),"clack/");
        named|=refs && !(guard && guards_end);
        if (named || (!asked && !guard && may_keep(g,e))) { if (named && !guards_end) return; continue; }
        asked|=!guard; if (d->kept) line(g,"%s.at = NULL;",d->kept); drop(g,d->value); zero(g,d->value);
    }
}

/* Buffer branch bodies so the join variable can be declared before the
 * branches even when its specialization is inferred from a binding in an arm. */
/* Whether a loop or a match over this works on the thing itself: it was lent with `&mut`. (What is not known the borrow checker has
 * refused by now, except where the program never gets.) */
static bool lent_mut(Expr *e,Value v) { return v.type && *v.type=='&' && clack_reach(e)!=REACH_SHARED; }
/* What a reference points to, as a place. The reference itself is worked out once. */
static Value pointed(CG *g,Value v) {
    while (v.type[0]=='&' && v.type[1]=='&') v=behind(g,v);
    v=local(g,v.type,v.code);
    return behind(g,v);
}
static Text local_at(CG *g,Value x) { Text n=fresh(g); line(g,"%s *%s = &(%s);",ctype(g,x.type),n,x.code); return n; }
/* `if c { a[k] = x; .. } else { a[k] = y; .. }`: which of the two is stored is chosen first, and the place is looked at once. Without
 * a check in either arm the C compiler can choose without a jump, which is what makes merging and the like fast. */
static Expr *first_store(Expr *b) {
    Stmt *st=b && b->kind==EXPR_BLOCK && b->stmt_count?b->stmts[0]:NULL; Expr *a=st && st->kind==STMT_EXPR?st->expr:NULL;
    if (!a || a->kind!=EXPR_ASSIGN || a->op!=TOK_EQ || !a->lhs || a->lhs->kind!=EXPR_INDEX) return NULL;
    Expr *v=a->lhs->lhs,*i=a->lhs->rhs;
    return v && i && v->kind==EXPR_IDENT && i->kind==EXPR_IDENT && v->path_len<2 && i->path_len<2?a:NULL;
}
/* A condition that costs next to nothing. After any other, a jump that is guessed right is better than waiting for it. */
static bool cheap(Expr *e) {
    int64_t plus;
    if (!e) return false;
    switch (e->kind) {
    case EXPR_IDENT:case EXPR_INT:case EXPR_BOOL:case EXPR_CHAR:return true;
    case EXPR_FIELD:return e->lhs && e->lhs->kind==EXPR_IDENT;
    case EXPR_INDEX:return e->lhs && e->lhs->kind==EXPR_IDENT && index_var(e->rhs,&plus);
    case EXPR_UNARY:case EXPR_CAST:return cheap(operand(e));
    case EXPR_BINARY:return cheap(e->lhs) && cheap(e->rhs);
    default:return false;
    }
}
static bool store_once(CG *g,Expr *e,Value *cond) {
    Expr *a=first_store(e->then_branch),*b=e->else_branch?first_store(e->else_branch):NULL;
    if (!opt_on(g) || g->whole || g->fn->generic_count || !cheap(e->cond) || strstr(cond->code,"clack_str") || !a || !b || !eq(path(g,a->lhs->lhs),path(g,b->lhs->lhs)) || !eq(path(g,a->lhs->rhs),path(g,b->lhs->rhs)) ||
        !still(g,a->rhs) || !still(g,b->rhs)) return false;
    Value v=lookup(g->vars,path(g,a->lhs->lhs)); if (!v.code || v.given) return false;
    v=deref(g,v); Text et=generic(v.type,"Vec")?elem(g,v.type):NULL;
    if (!et || !(integer(et) || floating(et) || eq(et,"bool"))) return false;
    *cond=local(g,"bool",cond->code);
    Value x=local(g,et,NULL);
    for (int k=0;k<2;k++) {
        if (k) line(g,"} else {"); else line(g,"if (%s) {",cond->code);
        g->indent++;
        Drop *mark=g->drops; Expr *from=k?b:a;
        struct Read *reads=g->reads; g->simple=g->stays && counts_only(from->rhs);
        Value one=element(g,from->rhs,reading(g,from->rhs,et,true),false); g->simple=false; g->reads=reads;
        line(g,"%s = %s;",x.code,one.code);
        leave(g,mark); g->indent--;
    }
    line(g,"}");
    Text at=loc(g,a->lhs);
    if (a->lhs->span.line!=b->lhs->span.line) at=fmt(g,"%s, %s ? %u : %u",quote(g,file(g,a->lhs->span)),cond->code,(unsigned)a->lhs->span.line,(unsigned)b->lhs->span.line);
    Text place=sure_place(g,a->lhs);
    struct Stay *stay=v.one?NULL:stay_of(g,a->lhs->lhs);
    if (!place) place=fmt(g,"%s[clack_bounds_check(%s, %s, %s)]",stay?stay->data:fmt(g,"((%s *)%s.data)",storage(g,et),v.code),reading(g,a->lhs->rhs,"usize",true).code,stay?stay->len:fmt(g,"%s.len",v.code),at);
    line(g,"%s = %s;",place,x.code);
    return true;
}
/* `if c { i += 1; } else { j += 1; }`: both are done, one of them with 0. Nothing depends on a guess of the processor then. */
static bool count_once(CG *g,Expr *e,Value *cond,int skip) {
    Expr *arms[2]={e->then_branch,e->else_branch}; int total=0;
    if (!opt_on(g) || g->whole || !cheap(e->cond) || strstr(cond->code,"clack_str")) return false;
    for (int k=0;k<2;k++) if (arms[k]) {
        Expr *b=arms[k]; if (b->kind!=EXPR_BLOCK || b->tail_expr || b->stmt_count-skip>2) return false;
        for (int i=skip;i<b->stmt_count;i++,total++) {
            Expr *a=b->stmts[i]->kind==STMT_EXPR?b->stmts[i]->expr:NULL;
            if (!a || a->kind!=EXPR_ASSIGN || (a->op!=TOK_PLUSEQ && a->op!=TOK_MINUSEQ) || a->lhs->kind!=EXPR_IDENT || a->rhs->kind!=EXPR_INT ||
                a->rhs->int_val<0 || a->rhs->int_val>127) return false;
            Value v=lookup(g->vars,path(g,a->lhs));
            if (!v.code || v.given || !integer(v.type) || strpbrk(v.code,"(*.[ ")) return false;
            for (struct Tally *t=g->tallies;t;t=t->next) if (t->add==a) return false;
        }
    }
    if (!total) return false;
    *cond=local(g,"bool",cond->code);
    for (int k=0;k<2;k++) for (int i=skip;arms[k] && i<arms[k]->stmt_count;i++) {
        Expr *a=arms[k]->stmts[i]->expr; Value v=lookup(g->vars,path(g,a->lhs));
        bool fast=false;
        if (a->op==TOK_PLUSEQ && a->rhs->int_val==1 && g->sure && (eq(v.type,"usize") || eq(v.type,"u64") || eq(v.type,"i64")))
            for (struct Sure *s=g->sure;s;s=s->next) if (s->counts>0 && eq(s->index,path(g,a->lhs))) { fast=true; break; }
        if (fast) line(g,"%s += (%s%s ? 1 : 0);",v.code,k?"!":"",cond->code);
        else {
            Value by=val(v.type,fmt(g,"((%s)(%s%s ? %d : 0))",ctype(g,v.type),k?"!":"",cond->code,(int)a->rhs->int_val));
            line(g,"%s = %s;",v.code,binary(g,a,a->op==TOK_PLUSEQ?TOK_PLUS:TOK_MINUS,v,by,false).code);
        }
    }
    return true;
}
/* The names of a pattern rest on what the value they are taken from does. */
static void lent_names(CG *g,Pattern *p,Value x,Text over,Binding *scope) {
    pattern(g,p,x,true);
    if (g->lends) for (Binding *b=g->vars;b && b!=scope;b=b->next) if (b->val.type && (*b->val.code=='(' || points(g,b->val.type))) { lent_by(g,over); lent_to(g,b->val.code); }
}
static bool names_part(Pattern *p) {
    if (!p) return false;
    if (p->kind==PAT_IDENT) return true;
    for (int i=0;i<p->sub_count;i++) if (names_part(p->subpats[i])) return true;
    return false;
}
static bool takes_part(Expr *e) { for (int i=0;i<e->arm_count;i++) if (names_part(e->arms[i].pat)) return true; return false; }
/* `match s.parse_i64() { Ok(n) => .., Err(_) => .. }`: the arms say which of its two answers is meant. */
static Text parsed(Expr *e,Expr *cond) {
    bool whole_=cond && cond->kind==EXPR_METHOD_CALL && eq(cond->method_name,"parse_i64");
    if (!whole_ && !(cond && cond->kind==EXPR_METHOD_CALL && (eq(cond->method_name,"parse_f64") || eq(cond->method_name,"parse_f32")))) return NULL;
    for (int i=0;i<e->arm_count;i++) if (e->arms[i].pat && (eq(e->arms[i].pat->name,"Ok") || eq(e->arms[i].pat->name,"Err"))) return whole_?"Result<i64,String>":"Result<f64,String>";
    return NULL;
}
/* What a condition, or a side of `&&` and `||`, needed is over once it is known: a lock is given back before anything else runs. */
static Value condition_over(CG *g,Drop *before,Binding *names,Expr *cond,Value x) {
    if (!g->own_glue || g->dead) return x;
    bool some=false; for (Drop *d=g->drops;d && d!=before;d=d->next) some|=(d->tmp || d->over) && one_only(g,d->value.type);
    if (some) { x=local(g,"bool",x.code); g->vars=names; end_temporaries(g,before,names,names,cond,false,false); }
    return x;
}
/* A `&str` that is no reference to a String: a part of one, or a text that is written out. */
static bool of_text(const Expr *e) {
    Text t=e->resolved_type; while (t && *t=='&') t++;
    const TypeExpr *k=e->known; while (k && k->inner && (k->kind==TY_INFER || k->kind==TY_REF)) k=k->inner;
    return string(t) || (!known(t) && k && k->kind==TY_NAMED && string(k->name));
}
static bool gives_view(Expr *e) {
    static Text const views[]={"as_str","trim","trim_start","trim_end","trim_matches","trim_start_matches","trim_end_matches",NULL};
    while (e && (e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) && e->tail_expr) e=e->tail_expr;
    if (!e) return false;
    if (e->kind==EXPR_STR) return true;
    if (e->kind==EXPR_IF) return e->else_branch && (gives_view(e->then_branch) || gives_view(e->else_branch));
    if (e->kind==EXPR_MATCH) { for (int i=0;i<e->arm_count;i++) if (gives_view(e->arms[i].body)) return true; return false; }
    Expr *of=e->kind==EXPR_UNARY && e->op==TOK_AMP?operand(e):e;
    if (!of || of->kind!=EXPR_METHOD_CALL) return false;
    if (eq(of->method_name,"slice") && (of->text==TEXT_VIEW || of->text==TEXT_COPY)) return true;  /* views.h looks only at texts */
    if (!of_text(of)) return false;
    if (eq(of->method_name,"slice")) return true;
    for (int i=0;of==e && views[i];i++) if (eq(e->method_name,views[i])) return true;
    return false;
}
/* `match w { v => &v[1..] }` where it is not told yet what w is: a part of a text or of a list, and no pointer to it, is what the arm gives. */
static bool gives_part(Expr *e) {
    for (int i=0;i<e->arm_count;i++) {
        Expr *of=e->arms[i].body; while (of && of->kind==EXPR_BLOCK && of->tail_expr) of=of->tail_expr;
        if (of && of->kind==EXPR_UNARY && of->op==TOK_AMP && !of->is_mut_ref) of=operand(of); else continue;
        if (of && of->kind==EXPR_METHOD_CALL && of->of_range && eq(of->method_name,"slice")) return true;
    }
    return false;
}
/* Whether an arm gives a text of its own, `format!(..)` or `p.name`: then all of them do, also one that found a text in a list. A name may be
 * that of a reference, so it tells nothing. */
static bool gives_own_text(const Expr *e) {
    while (e && (e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) && e->tail_expr) e=e->tail_expr;
    if (!e) return false;
    if (e->kind==EXPR_IF) return e->else_branch && (gives_own_text(e->then_branch) || gives_own_text(e->else_branch));
    if (e->kind==EXPR_MATCH) { for (int i=0;i<e->arm_count;i++) if (gives_own_text(e->arms[i].body)) return true; return false; }
    return (e->kind==EXPR_MACRO_CALL || e->kind==EXPR_METHOD_CALL || e->kind==EXPR_CALL || e->kind==EXPR_FIELD) && eq(e->resolved_type,"String") && !e->window;
}
static Value branch(CG *g,Expr *e,Text want) {
    bool match=e->kind==EXPR_MATCH; MatchArm *arms=e->arms;
    Text asked=want;
    if ((!want || eq(want,"&_") || eq(want,"&String")) && (e->own_arms || gives_view(e) || (want!=g->ret && gives_own_text(e)))) want="String";  /* each arm gives the text itself: a pointer to a part would be to what ends with its arm */
    else if (match && eq(want,"&_") && gives_part(e)) want=NULL;
    if (!match && !e->else_branch) want="()";
    Value out=unit(),matched=unit();
    Expr *cond=e->cond?e->cond:operand(e);
    Drop *before=g->drops; Binding *known_before=g->vars;
    g->simple=!match && g->stays && counts_only(cond); if (!g->simple) g->reads=NULL;
    Value x=match?eval(g,cond,parsed(e,cond)):reading(g,cond,"bool",true);
    g->simple=false; struct Read *known_there=g->reads;  /* in both arms, too */
    if (!match) x=condition_over(g,before,known_before,cond,x);
    if (match && e->flattens && generic(deref(g,x).type,"Vec")) {
        Text of=deref(g,x).type; g->failed=true;
        if (g->diags) diag_add(g->diags,DIAG_ERROR,"CL3003",e->span,fmt(g,"`flatten` has nothing to take apart in a `%s`",of),
            eq(of,"Vec<String>")?"Clack's built-in std::fs::read_dir returns Result<Vec<String>, String>: after `unwrap()` these are the names, so go over them without `.flatten()`; add #![rust_std] for Rust DirEntry":
            "It is for lists in a list, or for an `Option` or a `Result` of another one. If this is one, write its type out: `let v: Vec<..> = ..`.");
        return err_val();
    }
    if (match && e->as_result && result(deref(g,x).type)) arms=e->as_result;
    bool lent=false,was=g->lent,stands=false,guards=false,part=false;
    if (match && eq(x.type,"i64") && is_found(g,cond)) {
        Text at=x.code; x=tmp(g,"Option<i64>",fmt(g,"{ .is_some = %s >= 0, .val = %s }",at,at));  /* where it is, or nowhere */
    }
    if (match) {
        for (int i=0;i<e->arm_count;i++) guards|=arms[i].guard && !still(g,arms[i].guard);
        lent=lent_mut(cond,x);
        if (lent) x=pointed(g,x);
        else {
            bool ours=*x.type!='&' && in_reach(x);
            x=deref(g,x);
            if (starts(x.code,"clack_json_text(")) x=copy(g,x);  /* the text of a Json has no place of its own to be looked at, and an arm may change the Json */
            if (!x.movable && ours && one_only(g,x.type) && takes_part(e)) x.movable=true;  /* a part that gets a name is taken out where it is; the rest stays there, and ends when the variable does */
            if (e->window && cond->claimed && !eq(x.type,"String") && !views_another(g,x)) claimed(g,cond,x);  /* a text is itself what a `&str` is here (views.h) */
            if (e->window && !x.fixed && !x.movable) { unsigned char seen=x.seen; x=val(x.type,fmt(g,"(*%s)",local_at(g,x))); x.seen=seen; }
            else if (!x.movable) {
                if (guards || !managed(g,x.type) || x.fixed) x=copy(g,x);
                else { unsigned char seen=x.seen; x=val(x.type,fmt(g,"(*%s)",local_at(g,x))); x.seen=seen; }  /* looked at where it is: that is done before an arm can change it */
            }
        }
    }
    Text over=NULL;
    if (match) {
        lends(g,cond,!(e->window || lent)); over=fmt(g,"#%p",(void *)cond); lent_to(g,over);
    } else lent_to(g,NULL);
    bool stored=!match && store_once(g,e,&x);
    if (!match && count_once(g,e,&x,stored)) return unit();
    guards=false;
    if (match) for (int i=0;i<e->arm_count;i++) guards|=arms[i].guard!=NULL;
    if (guards) matched=tmp(g,"bool","false");
    StrBuf body={0},*prev=g->out;
    g->out=&body; Text kept=fmt(g,"#%p",(void *)e);
    int count=match?e->arm_count:e->else_branch?2:1; bool sure=false,dead=g->dead;
    for (int i=0;i<count && !sure;i++) {
        Binding *scope=g->vars; g->dead=dead; int born=g->births;
        Drop *arm_mark=g->drops; g->reads=stored?NULL:known_there;
        MatchArm *arm=match?&arms[i]:NULL;
        if (match) {
            g->out=prev; Text check=pattern(g,arm->pat,x,false); g->out=&body; arm_mark=g->drops;  /* what a constant needs is made before the first arm */
            if (guards) line(g,"if (!%s && (%s)) {",matched.code,check);
            else if (eq(check,"true")) { line(g,i?"else {":"{"); sure=true; }
            else line(g,"%sif (%s) {",i?"else ":"",check);
        } else if (!i) line(g,"if (%s) {",x.code);
        else line(g,"else {");
        g->indent++;
        Text taken=NULL,put_back=NULL; int moves=g->zeroed; Drop *names_mark=g->drops;
        if (match) {
            if (arm->guard && !lent && !e->window && names_part(arm->pat) && one_only(g,x.type)) { taken=fresh(g); line(g,"%s %s = %s;",ctype(g,x.type),taken,x.code); }
            Expr *arm_was=g->arm,*guard_was=g->guard,*from_was=g->from; Text back_was=g->put_back; g->put_back=NULL;
            g->arm=arm->body; g->guard=arm->guard; g->from=cond;
            g->lent=lent; bool through=g->window,copies=g->copies; g->window=e->window; g->copies=cond->copies; lent_names(g,arm->pat,x,over,scope); g->window=through; g->copies=copies; g->lent=was;
            g->arm=arm_was; g->guard=guard_was; g->from=from_was; put_back=g->put_back; g->put_back=back_was;
            if (g->zeroed==moves) taken=NULL;
            names_mark=g->drops;
            if (arm->guard) {
                Value guard=eval(g,arm->guard,"bool");
                line(g,"if (%s) {",guard.code); g->indent++;
            }
            if (guards) line(g,"%s = true;",matched.code);
        }
        Drop *body_mark=g->drops;
        Expr *sub=match?arm->body:i?e->else_branch:e->then_branch;
        if (stored) { sub->stmts++; sub->stmt_count--; }
        bool open=!known(asked) || eq(asked,"&_") || e->arm_of_free; Expr *tail=last_of(sub);
        if (tail && (tail->kind==EXPR_IF || tail->kind==EXPR_MATCH)) tail->arm_of_free=open;
        Value a=block(g,sub,want);
        if (i && eq(out.type,"&String") && eq(a.type,"String") && !e->own_arms && (!asked || eq(asked,"&_"))) { e->own_arms=true; g->learnt=true; }  /* `{ let b = v[0]; b }`: the name ends with the arm, so all of them give a text of their own, and the function is written again */
        if (a.code && a.code==g->made_ref) { error(g,last_of(sub)->span,fmt(g,"type mismatch: another arm gives a reference, `%s`, and this one a value",a.type)); g->made_ref=NULL; }
        if (stored) { sub->stmts--; sub->stmt_count++; }
        if (!empty(a.type) && !empty(want)) {
            if (empty(out.type)) a=adapt(g,a,as_kept(g,e,a.type),e);
            if (empty(out.type)) {
                g->out=prev; int depth=g->indent;
                g->indent-=1+(match && arm->guard?1:0);
                out=local(g,a.type,NULL); want=a.type;
                stands=a.given && !option(hint(g,e)) && !result(hint(g,e));
                g->indent=depth; g->out=&body;
            }
            if (!a.given) stands=false;  /* one arm with an option of the program, and the whole is one */
            if (a.passing && open) { if (e->arm_of_free) part=true; else if (!e->part_arms) { e->part_arms=g->learnt=true; } }  /* the function is written again, with all arms as parts */
            else to_keep(g,a,last_of(sub));
            line(g,"%s = %s;",out.code,transfer(g,a).code);
        } else { discard(g,a); lent_to(g,NULL); }
        lends_end(g,scope,born,a.type,sub->span,false); lent_to(g,kept);
        leave(g,body_mark);
        if (taken) {  /* the guard only looked: when it says no, what it looked at is where it was */
            g->twice=true; leave(g,arm_mark); g->twice=false; g->dead=dead;
            g->indent--; line(g,"} else {"); g->indent++;
            for (Drop *d=body_mark;d!=arm_mark;d=d->next) {
                bool name=false; for (Drop *k=names_mark;k!=arm_mark;k=k->next) name|=k==d;
                let_go(g,d,false); if (!name) drop(g,d->value);
            }
            line(g,"%s = %s;%s",x.code,taken,put_back?put_back:""); g->indent--; line(g,"}");
        } else if (match && arm->guard) { g->indent--; line(g,"}"); g->dead=dead; }  /* a guard that says no goes on to the next arm */
        leave(g,arm_mark);
        g->indent--; line(g,"}");
        names_end(g,scope);
    }
    g->dead=dead;
    g->out=prev;
    if (body.data) sb_push_str(prev,body.data);
    sb_free(&body);
    if (guards) line(g,"if (!%s) clack_panic(\"non-exhaustive match\", %s);",matched.code,loc(g,e));
    else if (match && !sure) line(g,count?"else clack_panic(\"non-exhaustive match\", %s);":"clack_panic(\"non-exhaustive match\", %s);",loc(g,e));
    lent_by(g,kept); lends_done(g,kept); if (over) lends_done(g,over);
    out.movable=managed(g,out.type);
    out=track(g,out); out.given=stands; out.passing=part;
    if (out.movable) g->drops->tmp=true;
    return out;
}
/* Whether a text to format has `{name}`, or the name in what follows a colon. */
static bool shows(Text s,Text name) {
    size_t n=strlen(name);
    for (;s && (s=strchr(s,'{'));s++) for (Text end=strchr(s,'}'),at=s+1;end && at<end;) {
        size_t k=0; while (isalnum((unsigned char)at[k]) || at[k]=='_' || at[k]=='\'' || (unsigned char)at[k]>127) k++;
        if (k==n && !memcmp(at,name,n)) return true;
        at+=k?k:1;
    }
    return false;
}
/* How often the variable `name` is mentioned in e. A large number where that cannot be told. */
static int mentions(Expr *e,Text name) {
    if (!e) return 0;
    if (e->kind==EXPR_IDENT) return e->path_len<2 && eq(e->path_len?e->path_segs[0]:e->str_val,name);
    if (e->kind==EXPR_CLOSURE && !e->task) return 0;
    int n=0;
    if (e->kind==EXPR_CLOSURE) { for (int i=0;i<e->arg_count;i++) n+=mentions(e->args[i],name); return n; }  /* what it uses of the names around it */
    if (e->kind==EXPR_MACRO_CALL) for (int i=0;i<e->arg_count;i++) if (e->args[i]->kind==EXPR_STR && shows(e->args[i]->str_val,name)) return 99;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr,e->invariant_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) n+=mentions(parts[i],name);
    for (int i=0;i<e->arg_count;i++) n+=mentions(e->args[i],name);
    for (int i=0;i<e->field_count;i++) n+=e->fields[i].value?mentions(e->fields[i].value,name):eq(e->fields[i].name,name);
    for (int i=0;i<e->arm_count;i++) n+=mentions(e->arms[i].guard,name)+mentions(e->arms[i].body,name);
    for (int i=0;i<e->stmt_count;i++) {
        n+=mentions(e->stmts[i]->let_init,name)+mentions(e->stmts[i]->expr,name);
        if (e->stmts[i]->kind==STMT_ITEM) n+=99;
    }
    return n;
}
/* Whether every round of a loop over e gets to its end, and the program is not told to end in it: only what is known to be so counts. */
static bool runs_through(CG *g,Expr *e) {
    if (!e) return true;
    switch (e->kind) {
    case EXPR_INT:case EXPR_FLOAT:case EXPR_BOOL:case EXPR_CHAR:case EXPR_STR:case EXPR_IDENT:case EXPR_PATH:return true;
    case EXPR_BINARY:case EXPR_INDEX:case EXPR_FIELD:case EXPR_CAST:case EXPR_UNARY:case EXPR_ASSIGN:case EXPR_IF:case EXPR_BLOCK:
    case EXPR_STRUCT_LIT:case EXPR_TUPLE:case EXPR_ARRAY_LIT:case EXPR_ARRAY_REPEAT:break;
    case EXPR_METHOD_CALL:if (own_method(g,e->method_name,false)) return false; break;
    case EXPR_MACRO_CALL:if (!starts(e->method_name,"format") && !starts(path(g,e),"format") && !starts(path(g,e->callee?e->callee:e->lhs),"format")) return false; break;
    case EXPR_CALL: {
        Text n=path(g,e->callee?e->callee:e->lhs); if (starts(n,"std::")) n+=5;
        if (!starts(n,"math::") && !eq(n,"String::new") && !eq(n,"Vec::new") && !eq(n,"Map::new") && !eq(n,"String::from") && !eq(n,"Some")) return false;
        for (int i=0;i<e->arg_count;i++) if (!runs_through(g,e->args[i])) return false;
        return true;
    }
    default:return false;
    }
    Expr *parts[]={e->lhs,e->rhs,e->kind==EXPR_MACRO_CALL?NULL:e->callee,e->cond,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (!runs_through(g,parts[i])) return false;
    for (int i=0;i<e->arg_count;i++) if (!runs_through(g,e->args[i])) return false;
    for (int i=0;i<e->field_count;i++) if (!runs_through(g,e->fields[i].value)) return false;
    for (int i=0;i<e->stmt_count;i++) if (e->stmts[i]->kind==STMT_ITEM || !runs_through(g,e->stmts[i]->let_init) || !runs_through(g,e->stmts[i]->expr)) return false;
    return true;
}
/* `for _ in a..b { v.push(..); }`: how long v gets is known before the loop. The room is made at once and the elements are written one after
 * another, without looking at the size each time, which the C compiler can do several at a time. The loop may be meant to end in a panic, however
 * far it would go: room is made for at most ENOUGH elements ahead. */
enum { ENOUGH=1<<26 };
static void fill_begin(CG *g,Expr *of,Expr *body,Text type) {
    if (!opt_on(g) || strstr(type,"128") || !body || body->kind!=EXPR_BLOCK || g->whole || g->fn->generic_count || !runs_through(g,body)) return;
    for (int i=0;i<body->stmt_count;i++) {
        Expr *p=body->stmts[i]->kind==STMT_EXPR?body->stmts[i]->expr:NULL,*on=p && p->kind==EXPR_METHOD_CALL?operand(p):NULL;
        if (!on || !eq(p->method_name,"push") || p->arg_count!=1 || on->kind!=EXPR_IDENT || on->path_len>1) continue;
        Text name=path(g,on); Value v=lookup(g->vars,name);
        if (!v.code) continue;
        bool given=v.given,seen=*v.type=='&'; v=deref(g,v);
        if (given || !generic(v.type,"Vec") || mentions(body,name)!=1 || rebound(body,name,false)) continue;
        struct Fill *f=arena_alloc(&g->mem,sizeof(*f));
        Text ct=storage(g,elem(g,v.type)); f->push=p; f->out=fresh(g); f->at=fresh(g); f->type=ct; f->to=v; f->of=of; f->seen=seen || !ends_unseen(g,elem(g,v.type),0); f->next=g->fills;
        line(g,"%s *%s = NULL; size_t %s = %s.len;",ct,f->out,f->at,v.code);
        g->fills=f;
    }
}
static void fill_end(CG *g,struct Fill *was) {
    for (;g->fills!=was;g->fills=g->fills->next)
        line(g,"%s.len = %s;",deref(g,lookup(g->vars,path(g,operand((Expr *)(uintptr_t)g->fills->push)))).code,g->fills->at);
}
/* Whether `name` gets another meaning or, with `value`, another value somewhere in e. */
static bool rebound(Expr *e,Text name,bool value) {
    if (!e) return false;
    if (e->kind==EXPR_CLOSURE) return false;
    if (e->kind==EXPR_SORT) return true;
    if (value && e->kind==EXPR_ASSIGN && mentions(e->lhs->kind==EXPR_IDENT?e->lhs:NULL,name)) return true;
    if (value && e->kind==EXPR_UNARY && e->op==TOK_AMP && e->is_mut_ref && mentions(operand(e),name)) return true;
    if (value && e->kind==EXPR_METHOD_CALL && clack_mutates_receiver(e->method_name) && mentions(operand(e),name)) return true;
    if (e->kind==EXPR_FOR && eq(e->for_var,name)) return true;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (rebound(parts[i],name,value)) return true;
    for (int i=0;i<e->arg_count;i++) if (rebound(e->args[i],name,value)) return true;
    for (int i=0;i<e->field_count;i++) if (rebound(e->fields[i].value,name,value)) return true;
    if (e->arm_count) return true;  /* patterns are not looked into */
    for (int i=0;i<e->stmt_count;i++) {
        Stmt *st=e->stmts[i];
        if (st->kind==STMT_ITEM || (st->let_pat && (st->let_pat->kind!=PAT_IDENT || eq(st->let_pat->name,name)))) return true;
        if (rebound(st->let_init,name,value) || rebound(st->expr,name,value)) return true;
    }
    return false;
}
static bool has_loop(Expr *e) {
    if (!e) return false;
    if (e->kind==EXPR_FOR || e->kind==EXPR_WHILE || e->kind==EXPR_LOOP || e->kind==EXPR_CLOSURE) return true;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (has_loop(parts[i])) return true;
    for (int i=0;i<e->arg_count;i++) if (has_loop(e->args[i])) return true;
    for (int i=0;i<e->field_count;i++) if (has_loop(e->fields[i].value)) return true;
    for (int i=0;i<e->arm_count;i++) if (has_loop(e->arms[i].guard) || has_loop(e->arms[i].body)) return true;
    for (int i=0;i<e->stmt_count;i++) if (has_loop(e->stmts[i]->let_init) || has_loop(e->stmts[i]->expr)) return true;
    return false;
}
/* Whether a list, or a `&mut` to one, can be in a value of this type. */
static bool reaches(Text t) {
    while (t && *t=='&') { t++; if (!strncmp(t,"mut ",4)) t+=4; }
    return t && !integer(t) && !floating(t) && !string(t) && !eq(t,"bool") && !eq(t,"char") && !eq(t,"()");
}
/* Whether e is a `&mut`: also one to a number, which may be what a list is looked into with. */
static bool by_mut_ref(CG *g,Expr *e) {
    if (e->resolved_type) return !strncmp(e->resolved_type,"&mut ",5);
    Text is=e->kind==EXPR_IDENT?lookup(g->vars,path(g,e)).type:NULL; return is && *is=='&';  /* not known: it may be one */
}
/* Whether test says so (1) of a part of e; -1: not of this one nor what is in it. */
static bool part_is(CG *g,Expr *e,int (*test)(CG *,Expr *,Text),Text name) {
    if (!e) return false;
    int is=test(g,e,name); if (is) return is>0;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr,e->invariant_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (part_is(g,parts[i],test,name)) return true;
    for (int i=0;i<e->arg_count;i++) if (part_is(g,e->args[i],test,name)) return true;
    for (int i=0;i<e->field_count;i++) if (part_is(g,e->fields[i].value,test,name)) return true;
    for (int i=0;i<e->arm_count;i++) if (part_is(g,e->arms[i].guard,test,name) || part_is(g,e->arms[i].body,test,name)) return true;
    for (int i=0;i<e->stmt_count;i++) if (part_is(g,e->stmts[i]->let_init,test,name) || part_is(g,e->stmts[i]->expr,test,name)) return true;
    return false;
}
/* A way out before the end of a round, also one that ends the program, or a name that gets to stand for something else: after it, nothing needs a borrow any more that the round used. */
static int is_unsafe_node(CG *g,Expr *e,Text name) { (void)g; (void)name; return e->kind==EXPR_UNSAFE?1:0; }
static int lets_go(CG *g,Expr *e,Text name) {
    (void)name;
    if (eq(e->resolved_type,"!") || e->kind==EXPR_BREAK || e->kind==EXPR_RETURN || e->kind==EXPR_TRY || (e->kind==EXPR_CONTINUE && e->label)) return 1;
    if (e->kind!=EXPR_ASSIGN) return 0;
    Expr *to=e->lhs; while (to && (to->kind==EXPR_FIELD || to->kind==EXPR_INDEX)) to=to->lhs?to->lhs:to->callee;
    if (!to || (to->kind!=EXPR_IDENT && !(to->kind==EXPR_UNARY && to->op==TOK_STAR))) return 1;
    if (to->kind!=EXPR_IDENT || e->lhs->kind==EXPR_INDEX) return 0;
    return to->names_item || by_mut_ref(g,to) || reaches(lookup(g->vars,path(g,to)).type);
}
/* Something is done with a value that a list can be reached by, other than to look into one or to ask how long it is. */
static int uses_reach(CG *g,Expr *e,Text name) {
    if (e->kind==EXPR_CLOSURE || e->kind==EXPR_SORT || e->kind==EXPR_UNSAFE) return 1;
    if (e->kind==EXPR_INDEX && e->lhs && e->lhs->kind==EXPR_IDENT && generic(deref(g,lookup(g->vars,path(g,e->lhs))).type,"Vec")) {
        Text of=elem(g,deref(g,lookup(g->vars,path(g,e->lhs))).type);
        return !known(of) || has_refs(g,of,0) || part_is(g,e->rhs,uses_reach,name)?1:-1;
    }
    if (e->kind==EXPR_METHOD_CALL && !e->arg_count && (eq(e->method_name,"len") || eq(e->method_name,"is_empty"))) {
        Expr *on=operand(e); if (on && on->kind==EXPR_IDENT && generic(deref(g,lookup(g->vars,path(g,on))).type,"Vec")) return -1;
    }
    if (e->kind==EXPR_FIELD && e->resolved_type && *e->resolved_type!='&' && !reaches(e->resolved_type)) {
        const Expr *on=e; while (on && on->kind==EXPR_FIELD) on=on->lhs?on->lhs:on->callee;
        if (on && on->kind==EXPR_IDENT) return -1;
    }
    if (e->kind!=EXPR_IDENT) return 0;
    if (by_mut_ref(g,e)) return 1;
    if (e->path_len<2 && eq(path(g,e),name)) return !e->resolved_type || reaches(e->resolved_type);
    Value v=lookup(g->vars,path(g,e));
    return v.code && reaches(v.type);
}
/* Whether a loop can change a list by another name than its own, and the borrow checker lets it use the list after that: `r.push(1); s += v[3]; break;`
 * with an r that was `&mut v` before the loop. In a loop that comes back to r with every round, v is not to be used. */
static bool by_other_names(CG *g,Expr *in,Text name) { return part_is(g,in,lets_go,NULL) && part_is(g,in,uses_reach,name); }
/* The `v[i]` of a loop: how often each `v` is only looked into, and with which indices. */
static void find_indices(CG *g,Expr *e,struct Sure **list,struct Sure **seen) {
    if (!e || e->kind==EXPR_CLOSURE) return;  /* a task has its own */
    if (e->kind==EXPR_INDEX && e->lhs && e->lhs->kind==EXPR_IDENT && e->lhs->path_len<2 && !e->lhs->names_item) {
        int64_t plus=0; Expr *base=NULL,*k=index_var(e->rhs,&plus); Text v=path(g,e->lhs);
        if (!k) k=affine_var(e->rhs,&base,&plus);
        struct Sure *c=*seen; while (c && !eq(c->vec,v)) c=c->next;
        if (!c) { c=arena_alloc(&g->mem,sizeof(*c)); *c=(struct Sure){.vec=v,.next=*seen}; *seen=c; }
        c->above++;
        if (k) {
            Text i=path(g,k); struct Sure *s=*list; while (s && !(eq(s->vec,v) && eq(s->index,i) && same_affine(g,s->base_expr,base))) s=s->next;
            if (!s) { s=arena_alloc(&g->mem,sizeof(*s)); *s=(struct Sure){.vec=v,.index=i,.base_expr=base,.next=*list}; *list=s; }
            if (plus>s->above) s->above=plus;
            if (-plus>s->below) s->below=-plus;
        }
    }
    if (e->kind==EXPR_METHOD_CALL && eq(e->method_name,"len") && operand(e) && operand(e)->kind==EXPR_IDENT) {  /* asking for the length is fine */
        Text v=path(g,operand(e)); struct Sure *c=*seen; while (c && !eq(c->vec,v)) c=c->next;
        if (!c) { c=arena_alloc(&g->mem,sizeof(*c)); *c=(struct Sure){.vec=v,.next=*seen}; *seen=c; }
        c->above++; return;
    }
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) find_indices(g,parts[i],list,seen);
    for (int i=0;i<e->arg_count;i++) find_indices(g,e->args[i],list,seen);
    for (int i=0;i<e->field_count;i++) find_indices(g,e->fields[i].value,list,seen);
    for (int i=0;i<e->arm_count;i++) { find_indices(g,e->arms[i].guard,list,seen); find_indices(g,e->arms[i].body,list,seen); }
    for (int i=0;i<e->stmt_count;i++) { find_indices(g,e->stmts[i]->let_init,list,seen); find_indices(g,e->stmts[i]->expr,list,seen); }
}
static Expr *loop_body(Expr *e) {
    Expr *body=e->then_branch?e->then_branch:e->rhs?e->rhs:e->tail_expr;
    if (!body && (e->kind==EXPR_LOOP || e->for_iter || e->cond)) body=e->lhs;
    return body;
}
/* Whether a loop may be written in another way than it is, and whether all its rounds get to their end, too. */
static bool fits(CG *g,Expr *e) { Expr *body=loop_body(e); return opt_on(g) && !g->whole && !g->fn->generic_count && !e->invariant_expr && body && body->kind==EXPR_BLOCK; }
static bool plain_loop(CG *g,Expr *e) { return fits(g,e) && runs_through(g,loop_body(e)); }
/* `while i < end { ..; i += 1; }`: the loop over a range that it is. In every round i is below `end` until it is made larger, and it is not looked at after
 * that, so what is found by i is inside when `end` is. The same the other way round: `while j > lo && v[j - 1] > x { ..; j -= 1; }`.
 * `more`: the rest of a condition with `&&`; `step`: where i changes; `by_one`: by 1; `beside`: the body, when all its rounds get to their end and i
 * changes by one in each, so that others may count along. */
typedef struct { Expr *end,*end2,*more,*step,*beside; bool inclusive,down,by_one,dual; Text name,name2; Value of,of2; } Counted;
/* The one statement of the body that changes `name`, which the body does not look at after that. */
static Expr *one_step(CG *g,Expr *body,Text name) {
    Expr *step=NULL;
    for (int i=0;i<body->stmt_count;i++) {
        const Stmt *st=body->stmts[i]; Expr *x=st->kind==STMT_EXPR?st->expr:NULL;
        if (step && (st->kind==STMT_ITEM || mentions(st->let_init,name) || mentions(st->expr,name))) return NULL;
        if (x && x->kind==EXPR_ASSIGN && (x->op==TOK_PLUSEQ || x->op==TOK_MINUSEQ) && x->lhs->kind==EXPR_IDENT && x->lhs->path_len<2 && !x->lhs->names_item && eq(path(g,x->lhs),name)) {
            if (!counts_only(x->rhs) || mentions(x->rhs,name)) return NULL;
            step=x; continue;
        }
        if (st->kind==STMT_ITEM || (st->let_pat && (st->let_pat->kind!=PAT_IDENT || eq(st->let_pat->name,name)))) return NULL;
        if (rebound(st->let_init,name,true) || rebound(st->expr,name,true)) return NULL;
    }
    return body->tail_expr && (rebound(body->tail_expr,name,true) || (step && mentions(body->tail_expr,name)))?NULL:step;
}
static bool counts_along(CG *g,Expr *body,Text name) {
    Expr *step=one_step(g,body,name);
    return step && step->op==TOK_PLUSEQ && step->rhs->kind==EXPR_INT && step->rhs->int_val==1;
}
/* Whether e is a number that is the same in every round of a loop over `in`, worked out from others without anything that shows. */
static bool steady(CG *g,Expr *e,Expr *in) {
    if (!e) return false;
    switch (e->kind) {
    case EXPR_INT:return true;
    case EXPR_IDENT: {
        if (e->path_len>1) return false;
        if (e->names_item) { Item *n=find(g->p->all_consts,g->p->const_count,path(g,e)); return n && n->kind==ITEM_CONST; }
        Value v=lookup(g->vars,path(g,e)); return v.code && !v.given && integer(v.type) && !rebound(in,path(g,e),true);
    }
    case EXPR_BINARY:return (e->op==TOK_PLUS || e->op==TOK_MINUS || e->op==TOK_STAR) && steady(g,e->lhs,in) && steady(g,e->rhs,in);
    case EXPR_CAST:return e->cast_type && (eq(e->cast_type->name,"usize") || eq(e->cast_type->name,"i64")) && steady(g,operand(e),in);
    case EXPR_METHOD_CALL:return eq(e->method_name,"len") && !e->arg_count && stay_of(g,operand(e));
    default:return false;
    }
}
/* Check whether `body` has one `if` whose arms partition `n1 += 1` and `n2 += 1`, and neither `n1` nor `n2` is modified elsewhere or read after the `if`. */
static bool dual_step(CG *g,Expr *body,Text n1,Text n2) {
    bool found=false;
    for (int i=0;i<body->stmt_count;i++) {
        const Stmt *st=body->stmts[i]; Expr *x=st->kind==STMT_EXPR?st->expr:NULL;
        if (found) {
            if (st->kind==STMT_ITEM || mentions(st->let_init,n1) || mentions(st->expr,n1) || mentions(st->let_init,n2) || mentions(st->expr,n2)) return false;
            continue;
        }
        if (x && x->kind==EXPR_IF && x->then_branch && x->else_branch && x->then_branch->kind==EXPR_BLOCK && x->else_branch->kind==EXPR_BLOCK) {
            if (rebound(x->cond,n1,true) || rebound(x->cond,n2,true)) return false;
            bool t1=counts_along(g,x->then_branch,n1) && !rebound(x->then_branch,n2,true);
            bool e2=counts_along(g,x->else_branch,n2) && !rebound(x->else_branch,n1,true);
            bool t2=counts_along(g,x->then_branch,n2) && !rebound(x->then_branch,n1,true);
            bool e1=counts_along(g,x->else_branch,n1) && !rebound(x->else_branch,n2,true);
            if ((t1 && e2) || (t2 && e1)) { found=true; continue; }
            return false;
        }
        if (st->kind==STMT_ITEM || (st->let_pat && (st->let_pat->kind!=PAT_IDENT || eq(st->let_pat->name,n1) || eq(st->let_pat->name,n2)))) return false;
        if (rebound(st->let_init,n1,true) || rebound(st->expr,n1,true) || rebound(st->let_init,n2,true) || rebound(st->expr,n2,true)) return false;
    }
    if (body->tail_expr && (mentions(body->tail_expr,n1) || mentions(body->tail_expr,n2))) return false;
    return found;
}
static bool counted(CG *g,Expr *e,Counted *c) {
    Expr *body=loop_body(e),*cond=e->cond?e->cond:e->lhs; *c=(Counted){0};
    if (e->kind!=EXPR_WHILE || !cond || !fits(g,e)) return false;
    if (cond->kind==EXPR_BINARY && cond->op==TOK_ANDAND) {
        /* Try dual-cursor merge loop: `while i < end1 && j < end2 { if ... { j += 1 } else { i += 1 } k += 1; }` */
        Expr *l=cond->lhs,*r=cond->rhs;
        if (plain_loop(g,e) && l && r && l->kind==EXPR_BINARY && r->kind==EXPR_BINARY && l->op==TOK_LT && r->op==TOK_LT &&
            l->lhs->kind==EXPR_IDENT && l->lhs->path_len<2 && !l->lhs->names_item &&
            r->lhs->kind==EXPR_IDENT && r->lhs->path_len<2 && !r->lhs->names_item) {
            Text n1=path(g,l->lhs),n2=path(g,r->lhs);
            Value v1=lookup(g->vars,n1),v2=lookup(g->vars,n2);
            Expr *rr=r->rhs;
            bool r2_pure=rr && ((rr->kind==EXPR_IDENT && rr->path_len<2 && !rr->names_item) ||
                (rr->kind==EXPR_INT && rr->int_val>=0) ||
                (rr->kind==EXPR_METHOD_CALL && !rr->arg_count && eq(rr->method_name,"len") &&
                 operand(rr) && operand(rr)->kind==EXPR_IDENT && operand(rr)->path_len<2 && !operand(rr)->names_item));
            if (r2_pure && !eq(n1,n2) && v1.code && v2.code && !v1.given && !v2.given && integer(v1.type) && integer(v2.type) &&
                !strstr(v1.type,"128") && !strstr(v2.type,"128") && !eq(v1.type,"char") && !eq(v2.type,"char") &&
                steady(g,l->rhs,body) && steady(g,r->rhs,body) && dual_step(g,body,n1,n2)) {
                c->dual=true; c->by_one=true; c->name=n1; c->of=v1; c->end=l->rhs;
                c->name2=n2; c->of2=v2; c->end2=r->rhs; c->beside=body;
                return true;
            }
        }
        c->more=cond->rhs; cond=cond->lhs;
    }
    if (!cond || cond->kind!=EXPR_BINARY) return false;
    c->down=cond->op==TOK_GT || cond->op==TOK_GE; c->inclusive=cond->op==TOK_LE || cond->op==TOK_GE;
    if (!c->down && cond->op!=TOK_LT && cond->op!=TOK_LE) return false;
    Expr *i=cond->lhs; c->end=cond->rhs;
    if (!i || i->kind!=EXPR_IDENT || i->path_len>1 || i->names_item) return false;
    c->name=path(g,i); c->of=lookup(g->vars,c->name);
    if (!c->of.code || c->of.given || !integer(c->of.type) || strstr(c->of.type,"128") || eq(c->of.type,"char")) return false;
    Expr *step=c->step=one_step(g,body,c->name);
    if (!step || step->op!=(c->down?TOK_MINUSEQ:TOK_PLUSEQ)) return false;
    if (!uns(c->of.type) && step->rhs->kind!=EXPR_INT) return false;  /* what is added is not below 0, and the sum is checked */
    c->by_one=step->rhs->kind==EXPR_INT && step->rhs->int_val==1;
    c->beside=!c->down && c->by_one && !c->more && runs_through(g,body)?body:NULL;
    return !has_loop(c->more) && !rebound(c->more,c->name,true) && steady(g,c->end,body) && (!c->more || steady(g,c->end,c->more));
}
/* Build an overflow-safe C guard + hoisted base variable for an affine base expression (steady `a * b` or `off`). */
static Text affine_guard(CG *g,Expr *base,Expr *body,Text *out_var) {
    if (base->kind==EXPR_IDENT) {
        Value v=deref(g,lookup(g->vars,path(g,base)));
        if (!v.code || !uns(v.type) || strstr(v.type,"128") || rebound(body,path(g,base),true)) return NULL;
        *out_var=fmt(g,"(size_t)%s",v.code);
        return "1";
    }
    if (base->kind==EXPR_BINARY && base->op==TOK_STAR) {
        Text lc=NULL,rc=NULL;
        if (base->lhs->kind==EXPR_INT) lc=fmt(g,"((size_t)UINT64_C(%llu))",(unsigned long long)base->lhs->int_val);
        else { Value lv=deref(g,lookup(g->vars,path(g,base->lhs))); if (!lv.code || !uns(lv.type) || strstr(lv.type,"128") || rebound(body,path(g,base->lhs),true)) return NULL; lc=fmt(g,"(size_t)%s",lv.code); }
        if (base->rhs->kind==EXPR_INT) rc=fmt(g,"((size_t)UINT64_C(%llu))",(unsigned long long)base->rhs->int_val);
        else { Value rv=deref(g,lookup(g->vars,path(g,base->rhs))); if (!rv.code || !uns(rv.type) || strstr(rv.type,"128") || rebound(body,path(g,base->rhs),true)) return NULL; rc=fmt(g,"(size_t)%s",rv.code); }
        Text bv=fresh(g); line(g,"size_t %s = 0;",bv);
        *out_var=bv;
        return fmt(g,"((%s == 0 || %s <= SIZE_MAX / %s) && ((%s = %s * %s), 1))",rc,lc,rc,bv,lc,rc);
    }
    return NULL;
}
/* What has to hold before the loop for all of those to be inside the whole time, where that can be said; the rest is left out of `sure`. */
static Text always_inside(CG *g,const Counted *c,Expr *body,Value lo,Value hi,Value hi2,struct Sure **sure) {
    struct Sure *list=NULL,*seen=NULL,*kept=NULL; Text all=NULL;
    find_indices(g,body,&list,&seen);
    for (struct Sure *s=list,*next;s;s=next) {
        next=s->next;
        Value v=lookup(g->vars,s->vec);
        if (!v.code || v.given || !generic(deref(g,v).type,"Vec")) continue;
        v=deref(g,v);
        struct Sure *all_of=seen; while (!eq(all_of->vec,s->vec)) all_of=all_of->next;
        if (mentions(body,s->vec)!=all_of->above || rebound(body,s->vec,false)) continue;  /* its length stays */
        Text test; long long above=(long long)s->above,below=(long long)s->below;
        if (s->base_expr) {
            if (c->step || c->dual || c->down || c->inclusive || !eq(s->index,c->name) || mentions(s->base_expr,c->name) || !uns(lo.type) || strstr(lo.type,"128") || below || rebound(body,s->index,true)) continue;
            Text bvar=NULL,bg=affine_guard(g,s->base_expr,body,&bvar);
            if (!bg) continue;
            s->base_code=bvar;
            test=fmt(g,"%s && %s <= %s.len && %s.len - %s >= %lld && (size_t)%s <= %s.len - %s - %lld",bg,bvar,v.code,v.code,bvar,above,hi.code,v.code,bvar,above);
        } else if (eq(s->index,c->name)) {
            if (!integer(lo.type) || strstr(lo.type,"128") || (!c->step && !c->dual && rebound(body,s->index,true))) continue;
            if (c->down) {  /* it is highest at the start, and above `hi` in every round */
                if (below>(c->inclusive?0:1)) continue;
                test=fmt(g,"(size_t)%s < %s.len && %s.len - (size_t)%s > %lld",lo.code,v.code,v.code,lo.code,above);
                if (!uns(lo.type)) test=fmt(g,"%s && %s >= 0 && %s >= 0",test,lo.code,hi.code);
                if (c->step && !c->inclusive && c->by_one && uns(lo.type)) s->counts=-1;
            } else {
                test=fmt(g,"%s.len >= %lld && (size_t)%s %s %s.len - %lld",v.code,above,hi.code,c->inclusive?"<":"<=",v.code,above);
                if (c->inclusive) test=fmt(g,"%s && %s.len > %lld",test,v.code,above);
                if (!uns(lo.type) || below) test=fmt(g,"%s && %s >= %lld",test,lo.code,below);
                if (!uns(lo.type)) test=fmt(g,"%s && %s >= 0",test,hi.code);
                if ((c->step || c->dual) && !c->inclusive && c->by_one) s->counts=1;
            }
        } else if (c->dual && eq(s->index,c->name2)) {
            if (!integer(c->of2.type) || strstr(c->of2.type,"128")) continue;
            test=fmt(g,"%s.len >= %lld && (size_t)%s <= %s.len - %lld",v.code,above,hi2.code,v.code,above);
            if (!uns(c->of2.type) || below) test=fmt(g,"%s && %s >= %lld",test,c->of2.code,below);
            if (!uns(c->of2.type)) test=fmt(g,"%s && %s >= 0",test,hi2.code);
            s->counts=1;
        } else {
            Value k=deref(g,lookup(g->vars,s->index));
            if (!k.code || !integer(k.type) || strstr(k.type,"128")) continue;
            if (!rebound(body,s->index,true)) test=fmt(g,"(size_t)%s < %s.len && %s.len - (size_t)%s > %lld",k.code,v.code,v.code,k.code,above);
            else if (c->beside && c->dual && !strstr(lo.type,"128") && !strstr(c->of2.type,"128") && counts_along(g,c->beside,s->index)) {
                test=fmt(g,"%s < %s && %s < %s && (size_t)%s <= %s.len && %s.len - (size_t)%s >= %lld && (size_t)%s - (size_t)%s <= %s.len - (size_t)%s - %lld && (size_t)%s - (size_t)%s <= %s.len - (size_t)%s - %lld - ((size_t)%s - (size_t)%s)",
                    lo.code,hi.code,c->of2.code,hi2.code,k.code,v.code,v.code,k.code,above,
                    hi.code,lo.code,v.code,k.code,above,
                    hi2.code,c->of2.code,v.code,k.code,above,hi.code,lo.code);
                if (!uns(lo.type)) test=fmt(g,"%s && %s >= 0 && %s >= 0",test,lo.code,hi.code);
                if (!uns(c->of2.type)) test=fmt(g,"%s && %s >= 0 && %s >= 0",test,c->of2.code,hi2.code);
                s->counts=1;
            } else if (c->beside && !c->down && !strstr(lo.type,"128") && counts_along(g,c->beside,s->index)) {  /* as many more as there are rounds */
                test=fmt(g,"%s < %s && (size_t)%s <= %s.len && %s.len - (size_t)%s >= %lld && (size_t)%s - (size_t)%s %s %s.len - (size_t)%s - %lld",
                    lo.code,hi.code,k.code,v.code,v.code,k.code,above,hi.code,lo.code,c->inclusive?"<":"<=",v.code,k.code,above);
                s->counts=1;
            } else continue;
            if (!uns(k.type) || below) test=fmt(g,"%s && %s >= %lld",test,k.code,below);
        }
        all=all?fmt(g,"%s && %s",all,test):test;
        s->next=kept; kept=s;
    }
    *sure=kept;
    return all;
}
/* Whether nothing that e does is seen by others: when the program panics after it, nobody can tell whether it was done. */
static bool quiet(CG *g,Expr *e) {
    static Text const changing[]={"eq","partial_cmp","add","sub","mul","div","rem","bitand","bitor","bitxor","shl","shr","index","deref"};
    if (!e) return true;
    switch (e->kind) {
    case EXPR_INT:case EXPR_FLOAT:case EXPR_BOOL:case EXPR_CHAR:case EXPR_STR:case EXPR_IDENT:case EXPR_PATH:return true;
    case EXPR_BINARY:case EXPR_INDEX:
        for (size_t i=0;i<sizeof(changing)/sizeof(changing[0]);i++) if (own_method(g,changing[i],false)) return false;
        break;
    case EXPR_FIELD:case EXPR_CAST:case EXPR_IF:case EXPR_BLOCK:break;
    case EXPR_UNARY:if (e->op==TOK_AMP && e->is_mut_ref) return false; break;
    case EXPR_ASSIGN: {
        if (e->lhs->kind!=EXPR_IDENT || e->lhs->path_len>1 || e->lhs->names_item) return false;
        Value v=lookup(g->vars,path(g,e->lhs));
        return !v.given && (!v.type || integer(v.type) || floating(v.type) || eq(v.type,"bool") || eq(v.type,"char")) && quiet(g,e->rhs);
    }
    case EXPR_METHOD_CALL: {
        static Text const known[]={"len","is_empty","abs","min","max","count_ones","leading_zeros","trailing_zeros",NULL};
        bool is=starts(e->method_name,"wrapping_") || starts(e->method_name,"is_ascii"); for (int i=0;known[i];i++) is|=eq(e->method_name,known[i]);
        if (!is || own_method(g,e->method_name,false)) return false;
        break;
    }
    default:return false;
    }
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (!quiet(g,parts[i])) return false;
    for (int i=0;i<e->arg_count;i++) if (!quiet(g,e->args[i])) return false;
    for (int i=0;i<e->stmt_count;i++) if (e->stmts[i]->kind==STMT_ITEM || !quiet(g,e->stmts[i]->let_init) || !quiet(g,e->stmts[i]->expr)) return false;
    return true;
}
/* `n += 1` in the rounds of a loop that does nothing else with n: they are counted apart and added at the end. */
static void find_tallies(CG *g,Expr *body,Expr *e) {
    if (!e) return;
    if (e->kind==EXPR_ASSIGN && e->op==TOK_PLUSEQ && e->lhs->kind==EXPR_IDENT && e->lhs->path_len<2 && e->rhs->kind==EXPR_INT && e->rhs->int_val==1) {
        Text n=path(g,e->lhs); Value v=lookup(g->vars,n);
        if (v.code && !v.given && (eq(v.type,"i64") || eq(v.type,"u64") || eq(v.type,"usize")) && mentions(body,n)==1 && !rebound(body,n,false)) {
            struct Tally *t=arena_alloc(&g->mem,sizeof(*t)); *t=(struct Tally){.add=e,.to=n,.count=fresh(g),.of=v,.next=g->tallies}; g->tallies=t;
            line(g,"uint64_t %s = 0;",t->count);
        }
        return;
    }
    if (e->kind!=EXPR_IF && e->kind!=EXPR_BLOCK) return;
    find_tallies(g,body,e->then_branch); find_tallies(g,body,e->else_branch); find_tallies(g,body,e->tail_expr);
    for (int i=0;i<e->stmt_count;i++) if (e->stmts[i]->kind==STMT_EXPR) find_tallies(g,body,e->stmts[i]->expr);
}
/* Counts in a loop over bytes: a byte for each, as wide as what they are found by, so that the processor counts as many at once as it
 * compares. They are added up every ROUNDS_OF_BYTES rounds, before one is full. */
enum { ROUNDS_OF_BYTES=192 };
static bool narrow_begin(CG *g,struct Tally *until,Text type,Text i,Text from,Text end) {
    if (g->tallies==until) return false;
    Text stop=fresh(g);
    line(g,"for (%s %s = %s; %s < %s;) {",type,i,from,i,end); g->indent++;
    Text wide=strstr(type,"128")?"unsigned __int128":"uint64_t";  /* from the lowest number to the highest is more than the type itself holds */
    line(g,"%s %s = (%s)%s - (%s)%s > %d ? %s + %d : %s;",type,stop,wide,end,wide,i,ROUNDS_OF_BYTES,i,ROUNDS_OF_BYTES,end);
    for (struct Tally *t=g->tallies;t!=until;t=t->next) { t->all=t->count; t->count=fresh(g); line(g,"uint8_t %s = 0;",t->count); }
    line(g,"for (; %s < %s; ++%s) {",i,stop,i);
    return true;
}
static void narrow_end(CG *g,struct Tally *until) {
    for (struct Tally *t=g->tallies;t!=until;t=t->next) { line(g,"%s += %s;",t->all,t->count); t->count=t->all; }
    g->indent--; line(g,"}");
}
static void tallies_end(CG *g,struct Tally *until) {
    for (;g->tallies!=until;g->tallies=g->tallies->next) {
        struct Tally *t=g->tallies;
        line(g,"%s = %s;",t->of.code,binary(g,(Expr *)(uintptr_t)t->add,TOK_PLUS,t->of,val(t->of.type,fmt(g,"((%s)%s)",ctype(g,t->of.type),t->count)),false).code);
    }
}
static bool byte_wide(Text t) { return eq(t,"u8") || eq(t,"i8"); }
/* One round, from after its first line to its closing brace. */
static void rounds(CG *g,Expr *e,Binding *scope,bool dead) {
    if (e->kind==EXPR_FOR) assertion(g,e->invariant_expr,MIR_INVARIANT,"invariant");
    struct Jump *in=g->jumps; if (in) in->mark=g->loop_mark;
    g->loops++; discard(g,block(g,loop_body(e),"()")); g->loops--;
    leave(g,g->loop_mark); g->dead=dead;
    if (in && in->on) line(g,"%s: ;",in->on);
    g->indent--; line(g,"}"); names_end(g,scope);
}
/* Whether C that was written may panic: it calls something, other than what is known not to. */
static bool may_panic(Text c) {
    static Text const calm[]={"if","for","while","switch","return","sizeof","CLACK_LIKELY","CLACK_UNLIKELY","INT64_C","UINT64_C","sqrt","fabs","floor","ceil","trunc"};
    while (*c) {
        if (*c=='"' || *c=='\'') { char end=*c++; while (*c && *c!=end) c+=*c=='\\' && c[1]?2:1; if (*c) c++; continue; }
        if (!isalpha((unsigned char)*c) && *c!='_') { c++; continue; }
        Text word=c; while (isalnum((unsigned char)*c) || *c=='_') c++;
        size_t n=(size_t)(c-word); while (*c==' ') c++;
        if (*c!='(') continue;
        bool known=false;
        for (size_t i=0;i<sizeof(calm)/sizeof(calm[0]);i++) known|=strlen(calm[i])==n && !strncmp(calm[i],word,n);
        if (!known) return true;
    }
    return false;
}
/* The line of `text` that has `part`, taken out. */
static bool line_out(char *text,Text part) {
    char *at=strstr(text,part); if (!at) return false;
    char *start=at,*rest=strchr(at,'\n'); while (start>text && start[-1]!='\n') start--;
    rest=rest?rest+1:at+strlen(at); memmove(start,rest,strlen(rest)+1);
    return true;
}
/* Where nothing can panic, how long the lists are is written once, after the loop. */
static void fills_settled(CG *g,const Expr *of,size_t from) {
    if (!g->fills || g->fills->of!=of || g->out->len==from) return;
    char *text=arena_strdup(&g->mem,g->out->data+from); bool less=false;
    for (struct Fill *f=g->fills;f && f->of==of;f=f->next) if (f->seen) less|=line_out(text,fmt(g,".len = %s;",f->at));
    if (!less || may_panic(text)) return;
    g->out->data[g->out->len=from]=0; sb_push_str(g->out,text);
}
/* The rounds from i to `end`, no more than ENOUGH at a time, with room for what they push. */
static bool fill_rounds(CG *g,const Expr *of,Text type,Text i,Text from,Text end,bool down,size_t *start) {
    if (!g->fills || g->fills->of!=of) return false;
    Text stop=fresh(g),rest=down?fmt(g,"(size_t)%s - (size_t)%s",i,end):fmt(g,"(size_t)%s - (size_t)%s",end,i),on=down?">":"<";
    line(g,"for (%s %s = %s; %s %s %s;) {",type,i,from,i,on,end); g->indent++;
    line(g,"%s %s = %s > %d ? %s %c %d : %s;",type,stop,rest,ENOUGH,i,down?'-':'+',ENOUGH,end);
    for (struct Fill *f=g->fills;f && f->of==of;f=f->next) {
        Text v=f->to.code;
        line(g,"%s.len = %s; clack_vec_reserve(&%s, %s > %d ? %d : %s); %s = (%s *)%s.data;",v,f->at,v,rest,ENOUGH,ENOUGH,rest,f->out,f->type,v);
    }
    *start=g->out->len;
    if (down) line(g,"for (; %s > %s && (--%s, true);) {",i,stop,i); else line(g,"for (; %s < %s; ++%s) {",i,stop,i);
    return true;
}
static void range_rounds(CG *g,Expr *e,Value lo,Value hi,struct Tally *narrow) {
    size_t from=g->out->len; bool filled=false;
    Expr *it=e->for_iter?e->for_iter:e->lhs; Binding *scope=g->vars; bool dead=g->dead;
    Text i=fresh(g);
    if (it->range_inclusive || it->op==TOK_DOTDOTEQ) {
        Text more=fresh(g);
        line(g,"bool %s = (%s <= %s);",more,lo.code,hi.code);
        if (it->reversed) line(g,"for (%s %s = %s; %s; %s = (%s != %s), %s -= %s) {",ctype(g,lo.type),i,hi.code,more,more,i,lo.code,i,more);
        else line(g,"for (%s %s = %s; %s; %s = (%s != %s), %s += %s) {",ctype(g,lo.type),i,lo.code,more,more,i,hi.code,i,more);
        narrow=g->tallies;
    } else if (fill_rounds(g,e,ctype(g,lo.type),i,it->reversed?hi.code:lo.code,it->reversed?lo.code:hi.code,it->reversed,&from)) { filled=true; narrow=g->tallies; }
    else if (it->reversed) { line(g,"for (%s %s = %s; %s > %s && (--%s, true);) {",ctype(g,lo.type),i,hi.code,i,lo.code,i); narrow=g->tallies; }
    else if (!narrow_begin(g,narrow,ctype(g,lo.type),i,lo.code,hi.code)) line(g,"for (%s %s = %s; %s < %s; ++%s) {",ctype(g,lo.type),i,lo.code,i,hi.code,i);
    g->loop_mark=g->drops;
    g->indent++; let_var(g,e->for_var,val(lo.type,i));
    rounds(g,e,scope,dead);
    if (g->tallies!=narrow) narrow_end(g,narrow);
    if (filled) { fills_settled(g,e,from); g->indent--; line(g,"}"); }
}
/* The lists that `in` does nothing with but look at their elements, write to them, and ask how many there are: they stay where they are, and as long.
 * Where that is and how long goes into names of its own, which a write to an element cannot change as far as the C compiler can tell. */
static bool gaps(Text t);
static void stays_begin(CG *g,Expr *in,Text name) {  /* `name`: a `for`'s own */
    if (!in || g->aliased) return;
    struct Sure *list=NULL,*seen=NULL;
    find_indices(g,in,&list,&seen);
    Text rq=g->fn_unsafe?"":"CLACK_RESTRICT ";
    for (struct Sure *c=seen;c;c=c->next) {
        Value v=lookup(g->vars,c->vec);
        if (eq(c->vec,name)) continue;
        bool already=false; for (struct Stay *k=g->stays;k;k=k->next) if (eq(k->vec,c->vec)) { already=true; break; }
        if (already) continue;
        if (!v.code || v.given || mentions(in,c->vec)!=c->above || rebound(in,c->vec,false)) continue;
        v=deref(g,v);
        if (!generic(v.type,"Vec") || v.one || !known(elem(g,v.type)) || gaps(v.type)) continue;
        struct Stay *s=arena_alloc(&g->mem,sizeof(*s)); Text ct=storage(g,elem(g,v.type));
        *s=(struct Stay){.vec=c->vec,.data=fresh(g),.len=fresh(g),.next=g->stays}; g->stays=s;
        line(g,"%s *%s%s = (%s *)%s.data; size_t %s = %s.len; (void)%s; (void)%s;",ct,rq,s->data,ct,v.code,s->len,v.code,s->data,s->len);
    }
}
/* Detect exclusive prefix-sum loop: `while i < end { let s = v[i]; v[i] = acc; acc += s; i += 1; }`
 * On fast path (`g->sure` proves `v[i]` in-bounds and `i` increments by 1), emit 8-wide tree scan with ONE bitwise overflow check
 * `((s0|...|s7|acc) >> 60) != 0` and exact scalar tail (preserving exact overflow panic behavior on 32- and 64-bit targets). */
static bool exclusive_scan_while(CG *g,Expr *e,const Counted *c,Value end) {
    if (!speed_opt(g) || !g->sure || c->dual || c->down || c->inclusive || !c->by_one || c->more) return false;
    if (!uns(c->of.type) || strstr(c->of.type,"128")) return false;
    Expr *b=loop_body(e);
    if (!b || b->kind!=EXPR_BLOCK || b->tail_expr || b->stmt_count!=4) return false;
    Stmt *s0=b->stmts[0],*s1=b->stmts[1],*s2=b->stmts[2],*s3=b->stmts[3];
    if (s0->kind!=STMT_LET || !s0->let_pat || s0->let_pat->kind!=PAT_IDENT || !s0->let_init || s0->let_init->kind!=EXPR_INDEX) return false;
    Expr *vi0=s0->let_init;
    if (!vi0->lhs || vi0->lhs->kind!=EXPR_IDENT || !vi0->rhs || vi0->rhs->kind!=EXPR_IDENT || !eq(path(g,vi0->rhs),c->name)) return false;
    Text vname=path(g,vi0->lhs),sname=s0->let_pat->name;
    struct Sure *su=NULL;
    for (struct Sure *k=g->sure;k;k=k->next) if (eq(k->vec,vname) && eq(k->index,c->name) && !k->base_code && k->counts>0) { su=k; break; }
    if (!su) return false;
    Text et=elem(g,deref(g,lookup(g->vars,vname)).type);
    if (!eq(et,"usize") && !eq(et,"u64")) return false;
    if (s1->kind!=STMT_EXPR || !s1->expr || s1->expr->kind!=EXPR_ASSIGN || s1->expr->op!=TOK_EQ) return false;
    Expr *vi1=s1->expr->lhs,*acc_e=s1->expr->rhs;
    if (!vi1 || vi1->kind!=EXPR_INDEX || !vi1->lhs || vi1->lhs->kind!=EXPR_IDENT || !eq(path(g,vi1->lhs),vname) ||
        !vi1->rhs || vi1->rhs->kind!=EXPR_IDENT || !eq(path(g,vi1->rhs),c->name)) return false;
    if (!acc_e || acc_e->kind!=EXPR_IDENT || acc_e->path_len>1 || acc_e->names_item) return false;
    Text aname=path(g,acc_e); Value acc=lookup(g->vars,aname);
    if (!acc.code || acc.given || !eq(acc.type,et) || eq(aname,c->name) || eq(aname,sname)) return false;
    if (s2->kind!=STMT_EXPR || !s2->expr || s2->expr->kind!=EXPR_ASSIGN || s2->expr->op!=TOK_PLUSEQ) return false;
    if (!s2->expr->lhs || s2->expr->lhs->kind!=EXPR_IDENT || !eq(path(g,s2->expr->lhs),aname) ||
        !s2->expr->rhs || s2->expr->rhs->kind!=EXPR_IDENT || !eq(path(g,s2->expr->rhs),sname)) return false;
    if (s3->kind!=STMT_EXPR || s3->expr!=c->step) return false;
    Text ct=ctype(g,et),i=c->of.code,d=su->data,ac=acc.code,en=end.code;
    line(g,"if (sizeof(%s) == 8) {",ct); g->indent++;
    line(g,"while (%s < %s && (size_t)%s - (size_t)%s >= 8) {",i,en,en,i); g->indent++;
    line(g,"%s cl_s0 = %s[%s], cl_s1 = %s[%s + 1], cl_s2 = %s[%s + 2], cl_s3 = %s[%s + 3];",ct,d,i,d,i,d,i,d,i);
    line(g,"%s cl_s4 = %s[%s + 4], cl_s5 = %s[%s + 5], cl_s6 = %s[%s + 6], cl_s7 = %s[%s + 7];",ct,d,i,d,i,d,i,d,i);
    line(g,"if (CLACK_UNLIKELY(((((uint64_t)cl_s0 | (uint64_t)cl_s1 | (uint64_t)cl_s2 | (uint64_t)cl_s3) | ((uint64_t)cl_s4 | (uint64_t)cl_s5 | (uint64_t)cl_s6 | (uint64_t)cl_s7) | (uint64_t)%s) >> 60) != 0)) break;",ac);
    line(g,"%s cl_t01 = cl_s0 + cl_s1, cl_t23 = cl_s2 + cl_s3, cl_t45 = cl_s4 + cl_s5, cl_t67 = cl_s6 + cl_s7;",ct);
    line(g,"%s cl_t03 = cl_t01 + cl_t23, cl_t47 = cl_t45 + cl_t67;",ct);
    line(g,"%s cl_t07 = cl_t03 + cl_t47;",ct);
    line(g,"%s cl_a0 = %s, cl_a4 = cl_a0 + cl_t03;",ct,ac);
    line(g,"%s cl_a2 = cl_a0 + cl_t01, cl_a6 = cl_a4 + cl_t45;",ct);
    line(g,"%s[%s] = cl_a0; %s[%s + 1] = cl_a0 + cl_s0; %s[%s + 2] = cl_a2; %s[%s + 3] = cl_a2 + cl_s2;",d,i,d,i,d,i,d,i);
    line(g,"%s[%s + 4] = cl_a4; %s[%s + 5] = cl_a4 + cl_s4; %s[%s + 6] = cl_a6; %s[%s + 7] = cl_a6 + cl_s6;",d,i,d,i,d,i,d,i);
    line(g,"%s = cl_a0 + cl_t07; %s += 8;",ac,i);
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    /* Scalar tail handles remaining 0..7 elements or any value >= 2^60 with exact overflow checking. */
    line(g,"while (%s < %s) {",i,en); g->indent++;
    line(g,"%s cl_sz = %s[(size_t)%s];",ct,d,i);
    line(g,"%s[(size_t)%s] = %s;",d,i,ac);
    line(g,"%s = %s;",ac,binary(g,s2->expr,TOK_PLUS,acc,val(et,"cl_sz"),false).code);
    line(g,"++%s;",i);
    g->indent--; line(g,"}");
    return true;
}
/* Check if `body` is a pure zeroing loop `{ v[i] = 0; i += 1; }`, returning `v` name. */
static Text is_zeroing_while(CG *g,const Counted *c,Expr *body) {
    if (c->dual || c->down || c->inclusive || !c->by_one || c->more || !uns(c->of.type)) return NULL;
    if (!body || body->kind!=EXPR_BLOCK || body->tail_expr || body->stmt_count!=2) return NULL;
    Stmt *s0=body->stmts[0],*s1=body->stmts[1];
    if (s1->kind!=STMT_EXPR || s1->expr!=c->step) return NULL;
    if (s0->kind!=STMT_EXPR || !s0->expr || s0->expr->kind!=EXPR_ASSIGN || s0->expr->op!=TOK_EQ) return NULL;
    Expr *lhs=s0->expr->lhs,*rhs=s0->expr->rhs;
    if (!rhs || rhs->kind!=EXPR_INT || rhs->int_val!=0) return NULL;
    if (!lhs || lhs->kind!=EXPR_INDEX || !lhs->lhs || lhs->lhs->kind!=EXPR_IDENT || !lhs->rhs || lhs->rhs->kind!=EXPR_IDENT || !eq(path(g,lhs->rhs),c->name)) return NULL;
    Text v=path(g,lhs->lhs); Value vv=lookup(g->vars,v);
    if (!vv.code || !generic(deref(g,vv).type,"Vec")) return NULL;
    Text et=elem(g,deref(g,vv).type);
    return (eq(et,"usize") || eq(et,"u64"))?v:NULL;
}
/* Check if `body` only mutates `vec` via `vec[expr] += 1` (histogram increment). */
static bool only_hist_inc(CG *g,Expr *e,Text vec,int *hits) {
    if (!e) return true;
    if (e->kind==EXPR_ASSIGN) {
        if (e->lhs && e->lhs->kind==EXPR_INDEX && e->lhs->lhs && e->lhs->lhs->kind==EXPR_IDENT && eq(path(g,e->lhs->lhs),vec)) {
            if (e->op!=TOK_PLUSEQ || !e->rhs || e->rhs->kind!=EXPR_INT || e->rhs->int_val!=1) return false;
            (*hits)++;
            return only_hist_inc(g,e->lhs->rhs,vec,hits);
        }
        return only_hist_inc(g,e->lhs,vec,hits) && only_hist_inc(g,e->rhs,vec,hits);
    }
    if (e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item && eq(path(g,e),vec)) return false;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (!only_hist_inc(g,parts[i],vec,hits)) return false;
    for (int i=0;i<e->arg_count;i++) if (!only_hist_inc(g,e->args[i],vec,hits)) return false;
    for (int i=0;i<e->field_count;i++) if (!only_hist_inc(g,e->fields[i].value,vec,hits)) return false;
    for (int i=0;i<e->arm_count;i++) if (!only_hist_inc(g,e->arms[i].guard,vec,hits) || !only_hist_inc(g,e->arms[i].body,vec,hits)) return false;
    for (int i=0;i<e->stmt_count;i++) if (!only_hist_inc(g,e->stmts[i]->let_init,vec,hits) || !only_hist_inc(g,e->stmts[i]->expr,vec,hits)) return false;
    return true;
}
static void while_rounds(CG *g,Expr *e,const Counted *c,Value end,Value end2) {
    if (exclusive_scan_while(g,e,c,end)) return;
    Binding *scope=g->vars; bool dead=g->dead;
    if (c->dual) line(g,"while (%s < %s && %s < %s) {",c->of.code,end.code,c->of2.code,end2.code);
    else line(g,"while (%s %s %s) {",c->of.code,c->down?c->inclusive?">=":">":c->inclusive?"<=":"<",end.code);
    g->indent++;
    g->loop_mark=g->drops;
    if (c->more) {
        g->simple=g->stays && counts_only(c->more); g->reads=NULL;
        Value more=reading(g,c->more,"bool",true); g->simple=false;
        if (g->drops!=g->loop_mark) { more=local(g,"bool",more.code); leave(g,g->loop_mark); }
        line(g,"if (!(%s)) break;",more.code);
    }
    rounds(g,e,scope,dead);
}
/* A loop twice: without the checks when none can fail, as written otherwise. A long one is not worth that. `c`: it is a `while`. */
static void both_ways(CG *g,Expr *e,Text inside,struct Sure *sure,const Counted *c,Value lo,Value hi,Value hi2,struct Tally *outer) {
    struct Sure *was=g->sure; StrBuf plain={0},*out=g->out; Text at=g->at_file;
    #define ROUNDS(narrow) (c?while_rounds(g,e,c,hi,hi2):range_rounds(g,e,lo,hi,narrow))
    if (!speed_opt(g)) { ROUNDS(g->tallies); return; }
    FnFact *ff = (g->opt && g->opt->facts && !g->header && g->opt->facts->current_fn >= 0) ? &g->opt->facts->fns[g->opt->facts->current_fn] : NULL;
    int fk = ff ? ff->checks_kept : 0, fe = ff ? ff->checks_elided : 0, fp = ff ? ff->pass_count : 0, fr = ff ? ff->refusal_count : 0;
    g->indent++; g->out=&plain; ROUNDS(g->tallies); g->out=out; g->indent--;
    if (plain.len>9000) {
        if (ff) {
            ff->checks_kept = fk; ff->checks_elided = fe;
            while (ff->pass_count > fp) free(ff->passes[--ff->pass_count]);
            while (ff->refusal_count > fr) { --ff->refusal_count; free(ff->refusals[ff->refusal_count].pass); free(ff->refusals[ff->refusal_count].reason); }
        }
        g->at_file=at; ROUNDS(g->tallies);
    }
    else {
        line(g,"if (!(%s)) {",inside); if (plain.data) sb_push_str(g->out,plain.data); line(g,"} else {");
        g->indent++;
        bool bytes=true; Text rq=g->fn_unsafe?"":"CLACK_RESTRICT ";
        for (struct Sure *s=sure;s;s=s->next) {
            bytes=bytes && byte_wide(elem(g,deref(g,lookup(g->vars,s->vec)).type));
            for (struct Sure *k=sure;k!=s && !s->data;k=k->next) if (eq(k->vec,s->vec)) s->data=k->data;
            for (struct Stay *k=g->stays;k && !s->data;k=k->next) if (eq(k->vec,s->vec)) s->data=k->data;
            if (s->data) continue;
            Value v=deref(g,lookup(g->vars,s->vec)); Text of=storage(g,elem(g,v.type));
            s->data=fresh(g); line(g,"%s *%s%s = (%s *)%s.data;",of,rq,s->data,of,v.code);
        }
        g->sure=sure; ROUNDS(bytes?outer:g->tallies); g->sure=was; g->indent--; line(g,"}");
    }
    #undef ROUNDS
    sb_free(&plain);
}
/* Cache-blocked segmented execution for `while i * i <= n { if v[i] { let mut j = i * i; while j <= n { v[j] = false; j += i; } } i += 1; }`
 * on Vec<bool>. Tiles writes over [root+1..=n] into 256 KiB L2-resident blocks; 100% bit-identical to the unsegmented loop
 * for every initial Vec<bool> (since writes to j >= i*i > i never affect earlier reads v[i] and all marks write constant false). */
static bool is_ident_of(CG *g,Expr *e,Text name) {
    return e && e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item && eq(path(g,e),name);
}
static bool is_sq_expr(CG *g,Expr *e,Text name) {
    return e && e->kind==EXPR_BINARY && e->op==TOK_STAR && is_ident_of(g,e->lhs,name) && is_ident_of(g,e->rhs,name);
}
static bool segmented_sieve_while(CG *g,Expr *e) {
    if (!g->opt->release_mode || g->whole || g->fn_unsafe || g->sure || g->fills || g->aliased || e->label || part_is(g,e,is_asserted,NULL)) return false;
    Expr *oc=e->cond?e->cond:e->lhs,*ob=loop_body(e);
    if (!oc || oc->kind!=EXPR_BINARY || oc->op!=TOK_LE || !oc->lhs || !oc->rhs) return false;
    if (oc->lhs->kind!=EXPR_BINARY || oc->lhs->op!=TOK_STAR || !oc->lhs->lhs || oc->lhs->lhs->kind!=EXPR_IDENT || oc->lhs->lhs->path_len>1 || oc->lhs->lhs->names_item) return false;
    Text iname=path(g,oc->lhs->lhs);
    if (!is_ident_of(g,oc->lhs->rhs,iname)) return false;
    if (oc->rhs->kind!=EXPR_IDENT || oc->rhs->path_len>1 || oc->rhs->names_item) return false;
    Text nname=path(g,oc->rhs);
    if (eq(iname,nname)) return false;
    if (!ob || ob->kind!=EXPR_BLOCK || ob->tail_expr || ob->stmt_count!=2) return false;
    if (ob->stmts[0]->kind!=STMT_EXPR || ob->stmts[1]->kind!=STMT_EXPR) return false;
    if (!is_inc1(g,ob->stmts[1]->expr,iname)) return false;
    Expr *ife=ob->stmts[0]->expr;
    if (!ife || ife->kind!=EXPR_IF || ife->else_branch || !ife->cond || ife->cond->kind!=EXPR_INDEX) return false;
    if (!ife->cond->lhs || ife->cond->lhs->kind!=EXPR_IDENT || ife->cond->lhs->path_len>1 || ife->cond->lhs->names_item) return false;
    if (!is_ident_of(g,ife->cond->rhs,iname)) return false;
    Text vname=path(g,ife->cond->lhs);
    if (eq(vname,iname) || eq(vname,nname)) return false;
    Expr *tb=ife->then_branch;
    if (!tb || tb->kind!=EXPR_BLOCK) return false;
    Stmt *js=NULL; Expr *iw=NULL;
    if (tb->stmt_count==2 && !tb->tail_expr && tb->stmts[1]->kind==STMT_EXPR) { js=tb->stmts[0]; iw=tb->stmts[1]->expr; }
    else if (tb->stmt_count==1 && tb->tail_expr) { js=tb->stmts[0]; iw=tb->tail_expr; }
    if (!js || js->kind!=STMT_LET || !js->let_pat || js->let_pat->kind!=PAT_IDENT || !is_sq_expr(g,js->let_init,iname)) return false;
    Text jname=js->let_pat->name;
    if (eq(jname,iname) || eq(jname,nname) || eq(jname,vname)) return false;
    if (js->let_type && !eq(opened(g,type(g,js->let_type),js->let_type,false),"usize")) return false;
    if (!iw || iw->kind!=EXPR_WHILE) return false;
    Expr *ic=iw->cond?iw->cond:iw->lhs,*ib=loop_body(iw);
    if (!ic || ic->kind!=EXPR_BINARY || ic->op!=TOK_LE || !is_ident_of(g,ic->lhs,jname) || !is_ident_of(g,ic->rhs,nname)) return false;
    if (!ib || ib->kind!=EXPR_BLOCK || ib->tail_expr || ib->stmt_count!=2) return false;
    if (ib->stmts[0]->kind!=STMT_EXPR || ib->stmts[1]->kind!=STMT_EXPR) return false;
    Expr *mk=ib->stmts[0]->expr,*step=ib->stmts[1]->expr;
    if (!mk || mk->kind!=EXPR_ASSIGN || mk->op!=TOK_EQ || !mk->lhs || mk->lhs->kind!=EXPR_INDEX ||
        !is_ident_of(g,mk->lhs->lhs,vname) || !is_ident_of(g,mk->lhs->rhs,jname) ||
        !mk->rhs || mk->rhs->kind!=EXPR_BOOL || mk->rhs->bool_val) return false;
    if (!step || step->kind!=EXPR_ASSIGN || step->op!=TOK_PLUSEQ || !is_ident_of(g,step->lhs,jname) || !is_ident_of(g,step->rhs,iname)) return false;
    for (struct Stay *k=g->stays;k;k=k->next) if (eq(k->vec,vname)) return false;
    Value iv=lookup(g->vars,iname),nv=lookup(g->vars,nname),vv=lookup(g->vars,vname);
    if (!iv.code || !nv.code || !vv.code || iv.given || nv.given || vv.given) return false;
    if (!eq(iv.type,"usize") || !eq(nv.type,"usize")) return false;
    vv=deref(g,vv);
    if (!generic(vv.type,"Vec") || !eq(elem(g,vv.type),"bool")) return false;
    /* Emit runtime guard: i >= 2 && n >= 262144 && n < v.len && i <= isqrt(n). Falls back to exact original loop otherwise! */
    line(g,"{"); g->indent++;
    line(g,"size_t cl_sn = %s, cl_sr = 0;",nv.code);
    line(g,"bool cl_sok = (%s >= 2 && cl_sn >= 262144 && cl_sn < %s.len);",iv.code,vv.code);
    line(g,"if (cl_sok) {"); g->indent++;
    line(g,"size_t cl_rlo = 1, cl_rhi = ((size_t)1 << (sizeof(size_t) * 4)) - 1;");
    line(g,"while (cl_rlo < cl_rhi) { size_t cl_rm = cl_rlo + (cl_rhi - cl_rlo + 1) / 2; if (cl_rm <= cl_sn / cl_rm) cl_rlo = cl_rm; else cl_rhi = cl_rm - 1; }");
    line(g,"cl_sr = cl_rlo;");
    line(g,"cl_sok = (%s <= cl_sr);",iv.code);
    g->indent--; line(g,"}");
    line(g,"if (cl_sok) {"); g->indent++;
    line(g,"bool *CLACK_RESTRICT cl_sv = (bool *)%s.data;",vv.code);
    line(g,"size_t cl_scap = cl_sr - %s + 1;",iv.code);
    line(g,"size_t *cl_st = (size_t *)clack_alloc(cl_scap * sizeof(size_t));");
    line(g,"size_t *cl_nj = (size_t *)clack_alloc(cl_scap * sizeof(size_t));");
    line(g,"size_t cl_np = 0;");
    line(g,"for (size_t cl_i = %s; cl_i <= cl_sr; ++cl_i) {",iv.code); g->indent++;
    line(g,"if (cl_sv[cl_i]) {"); g->indent++;
    line(g,"size_t cl_j = cl_i * cl_i;");
    line(g,"for (; cl_j <= cl_sr; cl_j += cl_i) cl_sv[cl_j] = false;");
    line(g,"if (cl_j <= cl_sn) { cl_st[cl_np] = cl_i; cl_nj[cl_np] = cl_j; ++cl_np; }");
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    line(g,"for (size_t cl_lo = cl_sr + 1; cl_lo <= cl_sn; cl_lo += 262144) {"); g->indent++;
    line(g,"size_t cl_hi = (cl_sn - cl_lo >= 262143) ? (cl_lo + 262143) : cl_sn;");
    line(g,"for (size_t cl_p = 0; cl_p < cl_np; ++cl_p) {"); g->indent++;
    line(g,"size_t cl_step = cl_st[cl_p], cl_j = cl_nj[cl_p];");
    line(g,"for (; cl_j <= cl_hi; cl_j += cl_step) cl_sv[cl_j] = false;");
    line(g,"cl_nj[cl_p] = cl_j;");
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    line(g,"clack_free(cl_st); clack_free(cl_nj);");
    line(g,"%s = cl_sr + 1;",iv.code);
    g->indent--; line(g,"} else {"); g->indent++;
    /* Emit the exact original while loop as fallback. */
    Binding *scope=g->vars; bool dead=g->dead;
    line(g,"for (;;) {"); g->indent++;
    g->loop_mark=g->drops;
    Value cv=eval(g,oc,"bool");
    line(g,"if (!(%s)) break;",cv.code);
    rounds(g,e,scope,dead);
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    return true;
}
static bool while_loop(CG *g,Expr *e) {
    Text prev_zv=g->zero_vec,prev_ze=g->zero_end,zslot=g->zero_slot;
    g->zero_vec=g->zero_end=g->zero_slot=NULL;
    size_t before_pass;
    if (TRY_PASS(segmented_sieve_while,e)) return true;
    Counted c; struct Sure *sure=NULL;
    if (g->aliased || !counted(g,e,&c)) return false;
    if (g->sure && !c.dual) {
        Value end=argument(g,c.end,c.of.type);
        if (eq(end.type,c.of.type)) { end=local(g,end.type,end.code); while_rounds(g,e,&c,end,unit()); return true; }
    }
    Expr all={.kind=EXPR_BINARY,.lhs=c.more,.rhs=loop_body(e)};
    if (has_loop(&all)) {
        /* Hoist bounds & overflow checks out of nested insertion-style loop:
         * `while i < hi { let x = v[i]; let mut j = i; while j > lo && ... { ... j -= 1; } v[j] = x; i += 1; }` */
        Expr *b=loop_body(e);
        if (!c.dual && !c.down && !c.inclusive && c.by_one && !c.more && !part_is(g,e,is_asserted,NULL) && uns(c.of.type) && !strstr(c.of.type,"128") &&
            b && b->kind==EXPR_BLOCK && !b->tail_expr && b->stmt_count>=4 && b->stmt_count<=8) {
            int in_idx=-1;
            for (int k=0;k<b->stmt_count;k++) if (has_loop(b->stmts[k]->let_init) || has_loop(b->stmts[k]->expr)) {
                if (in_idx>=0 || b->stmts[k]->kind!=STMT_EXPR || !b->stmts[k]->expr || b->stmts[k]->expr->kind!=EXPR_WHILE) { in_idx=-2; break; }
                in_idx=k;
            }
            if (in_idx>=1) {
                Expr *iw=b->stmts[in_idx]->expr;
                Stmt *jinit=b->stmts[in_idx-1];
                if (jinit->kind==STMT_LET && jinit->let_pat && jinit->let_pat->kind==PAT_IDENT && jinit->let_init &&
                    jinit->let_init->kind==EXPR_IDENT && eq(path(g,jinit->let_init),c.name)) {
                    Text jname=jinit->let_pat->name;
                    Expr *ic=iw->cond?iw->cond:iw->lhs,*ib=loop_body(iw),*imore=NULL;
                    if (ic && ic->kind==EXPR_BINARY && ic->op==TOK_ANDAND) { imore=ic->rhs; ic=ic->lhs; }
                    bool ok_rt=ib && ib->kind==EXPR_BLOCK && !has_loop(ib) && !has_loop(imore) && runs_through(g,ib) && runs_through(g,imore);
                    for (int k=0;k<b->stmt_count && ok_rt;k++) if (k!=in_idx && (!runs_through(g,b->stmts[k]->let_init) || !runs_through(g,b->stmts[k]->expr))) ok_rt=false;
                    bool lo_pure=ic && ic->rhs && ((ic->rhs->kind==EXPR_IDENT && ic->rhs->path_len<2 && !ic->rhs->names_item) || (ic->rhs->kind==EXPR_INT && ic->rhs->int_val>=0));
                    if (ok_rt && !eq(jname,c.name) && lo_pure && ic->kind==EXPR_BINARY && ic->op==TOK_GT && ic->lhs && ic->lhs->kind==EXPR_IDENT && eq(path(g,ic->lhs),jname) &&
                        steady(g,ic->rhs,b)) {
                        Expr *jstep=one_step(g,ib,jname);
                        if (jstep && jstep->op==TOK_MINUSEQ && jstep->rhs->kind==EXPR_INT && jstep->rhs->int_val==1 && !rebound(imore,jname,true)) {
                            /* Check that `j` is never modified outside `iw` (after `jinit`), never indexed with `-1` outside `iw`, and all Vecs use `i` or `j`. */
                            bool jok=true;
                            for (int k=0;k<b->stmt_count && jok;k++) {
                                if (k==in_idx) continue;
                                if (k<in_idx-1 && (mentions(b->stmts[k]->let_init,jname) || mentions(b->stmts[k]->expr,jname))) { jok=false; break; }
                                if (k>in_idx && ((b->stmts[k]->let_pat && (b->stmts[k]->let_pat->kind!=PAT_IDENT || eq(b->stmts[k]->let_pat->name,jname))) || rebound(b->stmts[k]->let_init,jname,true) || rebound(b->stmts[k]->expr,jname,true))) { jok=false; break; }
                                struct Sure *ol=NULL,*os=NULL;
                                find_indices(g,b->stmts[k]->let_init,&ol,&os); find_indices(g,b->stmts[k]->expr,&ol,&os);
                                for (struct Sure *su=ol;su;su=su->next) if (eq(su->index,jname) && su->below>0) { jok=false; break; }
                            }
                            struct Sure *list=NULL,*seen=NULL;
                            find_indices(g,b,&list,&seen);
                            Text vname=NULL; bool vok=jok && list!=NULL;
                            for (struct Sure *su=list;su && vok;su=su->next) {
                                if (su->base_expr || su->above>0) { vok=false; break; }
                                if (eq(su->index,c.name)) { if (su->below>0) { vok=false; break; } }
                                else if (eq(su->index,jname)) { if (su->below>1) { vok=false; break; } }
                                else { vok=false; break; }
                                if (!vname) vname=su->vec; else if (!eq(vname,su->vec)) { vok=false; break; }
                            }
                            if (vok && vname) {
                                Value vv=lookup(g->vars,vname);
                                struct Sure *sc=seen; while (sc && !eq(sc->vec,vname)) sc=sc->next;
                                if (vv.code && !vv.given && generic(deref(g,vv).type,"Vec") && sc && mentions(b,vname)==sc->above && !rebound(b,vname,false)) {
                                    vv=deref(g,vv);
                                    Value hi_v=argument(g,c.end,c.of.type);
                                    Value lo_v=argument(g,ic->rhs,c.of.type);
                                    if (speed_opt(g) && eq(hi_v.type,c.of.type) && eq(lo_v.type,c.of.type)) {
                                        hi_v=local(g,hi_v.type,hi_v.code);
                                        lo_v=local(g,lo_v.type,lo_v.code);
                                        Text guard=fmt(g,"(size_t)%s <= (size_t)%s && (size_t)%s <= %s.len",lo_v.code,c.of.code,hi_v.code,vv.code);
                                        Text ct=storage(g,elem(g,vv.type)),rq=g->fn_unsafe?"":"CLACK_RESTRICT ",dp=fresh(g);
                                        struct Sure *su_i=arena_alloc(&g->mem,sizeof(*su_i));
                                        struct Sure *su_j=arena_alloc(&g->mem,sizeof(*su_j));
                                        *su_i=(struct Sure){.vec=vname,.index=c.name,.data=dp,.counts=1};
                                        *su_j=(struct Sure){.vec=vname,.index=jname,.data=dp,.below=1,.counts=-1,.next=su_i};
                                        line(g,"if (!(%s)) {",guard); g->indent++;
                                        while_rounds(g,e,&c,hi_v,unit());
                                        g->indent--; line(g,"} else {"); g->indent++;
                                        line(g,"%s *%s%s = (%s *)%s.data;",ct,rq,dp,ct,vv.code);
                                        struct Sure *was_s=g->sure; struct Stay *was_st=g->stays;
                                        struct Stay st_v={.vec=vname,.data=dp,.len=fmt(g,"%s.len",vv.code),.next=g->stays};
                                        g->sure=su_j; g->stays=&st_v;
                                        while_rounds(g,e,&c,hi_v,unit());
                                        g->sure=was_s; g->stays=was_st;
                                        g->indent--; line(g,"}");
                                        return true;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        return false;
    }
    Value end=argument(g,c.end,c.of.type);
    if (!eq(end.type,c.of.type)) return false;
    end=local(g,end.type,end.code);
    Value end2=unit();
    if (c.dual) {
        end2=argument(g,c.end2,c.of2.type);
        if (!eq(end2.type,c.of2.type)) return false;
        end2=local(g,end2.type,end2.code);
    }
    Text inside=always_inside(g,&c,&all,c.of,end,end2,&sure);
    Text hist=NULL;
    if (inside && prev_zv && prev_ze && !c.dual && !c.down && !c.inclusive && c.by_one && !c.more && uns(c.of.type) && !strstr(c.of.type,"128") && !rebound(loop_body(e),prev_zv,false)) {
        int hits=0;
        if (only_hist_inc(g,loop_body(e),prev_zv,&hits) && hits==1) {
            Value hv=deref(g,lookup(g->vars,prev_zv));
            if (hv.code && generic(hv.type,"Vec")) {
                hist=prev_zv;
                inside=fmt(g,"%s && (size_t)%s >= %s.len && (size_t)%s >= (size_t)%s && (size_t)%s - (size_t)%s <= (SIZE_MAX >> 1)",
                    inside,prev_ze,hv.code,end.code,c.of.code,end.code,c.of.code);
            }
        }
    }
    Text zvec=is_zeroing_while(g,&c,loop_body(e));
    Text zguard=NULL;
    if (zvec) {
        if (zslot) { zguard=zslot; line(g,"%s = ((%s == 0) ? (size_t)%s : (size_t)0);",zguard,c.of.code,end.code); }
        else { zguard=fresh(g); line(g,"size_t %s = ((%s == 0) ? (size_t)%s : (size_t)0);",zguard,c.of.code,end.code); }
    }
    if (!inside) { while_rounds(g,e,&c,end,end2); }
    else {
        Text was_h=g->hist_vec;
        if (hist) {
            struct Sure *was_s=g->sure; StrBuf plain={0},*out=g->out; Text at=g->at_file;
            g->indent++; g->out=&plain; while_rounds(g,e,&c,end,end2); g->out=out; g->indent--;
            if (plain.len>9000) { g->at_file=at; while_rounds(g,e,&c,end,end2); }
            else {
                line(g,"if (!(%s)) {",inside); if (plain.data) sb_push_str(g->out,plain.data); line(g,"} else {");
                g->indent++;
                Text rq=g->fn_unsafe?"":"CLACK_RESTRICT ";
                for (struct Sure *su=sure;su;su=su->next) {
                    for (struct Sure *k=sure;k!=su && !su->data;k=k->next) if (eq(k->vec,su->vec)) su->data=k->data;
                    for (struct Stay *k=g->stays;k && !su->data;k=k->next) if (eq(k->vec,su->vec)) su->data=k->data;
                    if (su->data) continue;
                    Value v=deref(g,lookup(g->vars,su->vec)); Text of=storage(g,elem(g,v.type));
                    su->data=fresh(g); line(g,"%s *%s%s = (%s *)%s.data;",of,rq,su->data,of,v.code);
                }
                g->sure=sure; g->hist_vec=hist; while_rounds(g,e,&c,end,end2); g->hist_vec=was_h; g->sure=was_s; g->indent--; line(g,"}");
            }
            sb_free(&plain);
        } else both_ways(g,e,inside,sure,&c,end,end,end2,g->tallies);
    }
    if (zvec) { g->zero_vec=zvec; g->zero_end=zguard; }
    return true;
}
/* Check that `e` contains only pure local scalar ops (no calls, indexing, deref, unsafe, closures, macros). */
static bool pure_scalar_ast(Expr *e) {
    if (!e) return true;
    if (e->kind==EXPR_CALL || e->kind==EXPR_METHOD_CALL || e->kind==EXPR_INDEX || (e->kind==EXPR_UNARY && e->op==TOK_STAR) ||
        e->kind==EXPR_UNSAFE || e->kind==EXPR_CLOSURE || e->kind==EXPR_MACRO_CALL || e->kind==EXPR_SORT) return false;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (!pure_scalar_ast(parts[i])) return false;
    for (int i=0;i<e->arg_count;i++) if (!pure_scalar_ast(e->args[i])) return false;
    for (int i=0;i<e->field_count;i++) if (!pure_scalar_ast(e->fields[i].value)) return false;
    for (int i=0;i<e->arm_count;i++) if (!pure_scalar_ast(e->arms[i].guard) || !pure_scalar_ast(e->arms[i].body)) return false;
    for (int i=0;i<e->stmt_count;i++) if (!pure_scalar_ast(e->stmts[i]->let_init) || !pure_scalar_ast(e->stmts[i]->expr)) return false;
    return true;
}
/* Check whether `suf` mutates any outer variable mentioned in `pre_stmts[0..w_idx-1]`, `wcond`, or `wbody`. */
static bool suf_touches_pre(CG *g,Expr *suf,Stmt **pre_stmts,int w_idx,Expr *wcond,Expr *wbody,Text *lnames,int ln,Text ivar) {
    if (!suf) return false;
    Text mutated=NULL;
    if (suf->kind==EXPR_ASSIGN) { Expr *r=start_of(g,suf->lhs); if (r) mutated=path(g,r); else return true; }
    else if (suf->kind==EXPR_UNARY && suf->op==TOK_AMP && suf->is_mut_ref) { Expr *r=start_of(g,operand(suf)); if (r) mutated=path(g,r); else return true; }
    else if (suf->kind==EXPR_METHOD_CALL && clack_mutates_receiver(suf->method_name)) { Expr *r=start_of(g,operand(suf)); if (r) mutated=path(g,r); else return true; }
    if (mutated) {
        bool is_loc=eq(mutated,ivar);
        for (int i=0;i<ln && !is_loc;i++) if (eq(mutated,lnames[i])) is_loc=true;
        if (!is_loc) {
            if (mentions(wcond,mutated) || mentions(wbody,mutated)) return true;
            for (int i=0;i<w_idx;i++) if (mentions(pre_stmts[i]->let_init,mutated)) return true;
        }
    }
    Expr *parts[]={suf->lhs,suf->rhs,suf->callee==suf->lhs?NULL:suf->callee,suf->cond,suf->for_iter,suf->then_branch,suf->else_branch,suf->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (suf_touches_pre(g,parts[i],pre_stmts,w_idx,wcond,wbody,lnames,ln,ivar)) return true;
    for (int i=0;i<suf->arg_count;i++) if (suf_touches_pre(g,suf->args[i],pre_stmts,w_idx,wcond,wbody,lnames,ln,ivar)) return true;
    for (int i=0;i<suf->field_count;i++) if (suf_touches_pre(g,suf->fields[i].value,pre_stmts,w_idx,wcond,wbody,lnames,ln,ivar)) return true;
    for (int i=0;i<suf->arm_count;i++) if (suf_touches_pre(g,suf->arms[i].guard,pre_stmts,w_idx,wcond,wbody,lnames,ln,ivar) ||
                                           suf_touches_pre(g,suf->arms[i].body,pre_stmts,w_idx,wcond,wbody,lnames,ln,ivar)) return true;
    for (int i=0;i<suf->stmt_count;i++) if (suf_touches_pre(g,suf->stmts[i]->let_init,pre_stmts,w_idx,wcond,wbody,lnames,ln,ivar) ||
                                             suf_touches_pre(g,suf->stmts[i]->expr,pre_stmts,w_idx,wcond,wbody,lnames,ln,ivar)) return true;
    return false;
}
/* Check that every assignment target inside `e` is one of `names[0..n-1]`. */
static bool mutates_only(CG *g,Expr *e,Text *names,int n) {
    if (!e) return true;
    if (e->kind==EXPR_ASSIGN) {
        if (!e->lhs || e->lhs->kind!=EXPR_IDENT || e->lhs->path_len>1 || e->lhs->names_item) return false;
        Text t=path(g,e->lhs); bool ok=false;
        for (int i=0;i<n;i++) if (eq(names[i],t)) { ok=true; break; }
        if (!ok) return false;
    }
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (!mutates_only(g,parts[i],names,n)) return false;
    for (int i=0;i<e->arg_count;i++) if (!mutates_only(g,e->args[i],names,n)) return false;
    for (int i=0;i<e->field_count;i++) if (!mutates_only(g,e->fields[i].value,names,n)) return false;
    for (int i=0;i<e->arm_count;i++) if (!mutates_only(g,e->arms[i].guard,names,n) || !mutates_only(g,e->arms[i].body,names,n)) return false;
    for (int i=0;i<e->stmt_count;i++) if (!mutates_only(g,e->stmts[i]->let_init,names,n) || !mutates_only(g,e->stmts[i]->expr,names,n)) return false;
    return true;
}
/* 4-lane lockstep execution (unroll-and-jam) for `for x in lo..hi` containing a pure, bounded scalar `while` loop.
 * Preserves exact IEEE-754 rounding, exact overflow checks, and exact lane order for post-while statements. */
/* Emit a pure side-effect-free boolean expression (including `&&`/`||`) as a single C expression without statements. */
static Text pure_cond(CG *g,Expr *e,Drop *saved_drops,bool *ok) {
    if (!*ok || !e) { *ok=false; return NULL; }
    if (e->kind==EXPR_BINARY && (e->op==TOK_ANDAND || e->op==TOK_OROR)) {
        Text l=pure_cond(g,e->lhs,saved_drops,ok);
        Text r=pure_cond(g,e->rhs,saved_drops,ok);
        if (!*ok) return NULL;
        return fmt(g,"((%s) %s (%s))",l,e->op==TOK_ANDAND?"&&":"||",r);
    }
    StrBuf ctmp={0},*was=g->out; g->out=&ctmp;
    Value cv=expr(g,e,"bool");
    g->out=was;
    if (ctmp.len || g->drops!=saved_drops || !cv.code || may_panic(cv.code)) { sb_free(&ctmp); *ok=false; return NULL; }
    sb_free(&ctmp);
    return cv.code;
}
static bool lockstep_for(CG *g,Expr *e,Value lo,Value hi) {
    if (part_is(g,e,is_asserted,NULL)) return false;
    Expr *body=loop_body(e);
    if (!body || body->kind!=EXPR_BLOCK || body->stmt_count<2 || body->stmt_count>16) return false;
    if (body->tail_expr && (has_loop(body->tail_expr) || !quiet(g,body->tail_expr))) return false;
    if (!integer(lo.type) || strstr(lo.type,"128") || eq(lo.type,"char") || g->fills || g->sure) return false;
    int w_idx=-1;
    for (int i=0;i<body->stmt_count;i++) {
        Stmt *st=body->stmts[i];
        if (st->kind==STMT_EXPR && st->expr && st->expr->kind==EXPR_WHILE) {
            if (w_idx>=0) return false;
            w_idx=i;
        }
    }
    if (w_idx<1) return false;
    Expr *w=body->stmts[w_idx]->expr,*wcond_e=w->cond?w->cond:w->lhs,*wbody_e=loop_body(w);
    if (!wcond_e || !wbody_e || wbody_e->kind!=EXPR_BLOCK || has_loop(wcond_e) || has_loop(wbody_e)) return false;
    if (!quiet(g,wcond_e) || !quiet(g,wbody_e) || !runs_through(g,wcond_e) || !runs_through(g,wbody_e) || !pure_scalar_ast(wcond_e) || !pure_scalar_ast(wbody_e)) return false;
    /* Must be a bounded counted while-loop so every lane terminates in finite steps. */
    Text lnames[16]; int ln=0;
    for (int i=0;i<w_idx;i++) {
        Stmt *st=body->stmts[i];
        if (st->kind!=STMT_LET || !st->let_pat || st->let_pat->kind!=PAT_IDENT || !st->let_init || has_loop(st->let_init) || !quiet(g,st->let_init) || !runs_through(g,st->let_init) || !pure_scalar_ast(st->let_init)) return false;
        if (eq(st->let_pat->name,e->for_var)) return false;
        lnames[ln++]=st->let_pat->name;
    }
    for (int i=w_idx+1;i<body->stmt_count;i++) {
        Stmt *st=body->stmts[i];
        if (st->kind==STMT_ITEM || has_loop(st->let_init) || has_loop(st->expr)) return false;
        if (!quiet(g,st->let_init) || !quiet(g,st->expr) || !runs_through(g,st->let_init) || !runs_through(g,st->expr)) return false;
    }
    if (body->tail_expr && !runs_through(g,body->tail_expr)) return false;
    if (!mutates_only(g,wbody_e,lnames,ln)) return false;
    Expr suf_chk={.kind=EXPR_BLOCK,.stmts=body->stmts+w_idx+1,.stmt_count=body->stmt_count-w_idx-1,.tail_expr=body->tail_expr};
    if (suf_touches_pre(g,&suf_chk,body->stmts,w_idx,wcond_e,wbody_e,lnames,ln,e->for_var)) return false;
    /* Verify the while loop has a bounded counter (`i < end` with `i += 1`, or `i > end` with `i -= 1`). */
    Expr *c0=wcond_e; if (c0->kind==EXPR_BINARY && c0->op==TOK_ANDAND) c0=c0->lhs;
    if (!c0 || c0->kind!=EXPR_BINARY || (c0->op!=TOK_LT && c0->op!=TOK_LE && c0->op!=TOK_GT && c0->op!=TOK_GE)) return false;
    if (!c0->lhs || c0->lhs->kind!=EXPR_IDENT || c0->lhs->path_len>1 || c0->lhs->names_item) return false;
    Text cname=path(g,c0->lhs); bool down=c0->op==TOK_GT || c0->op==TOK_GE;
    bool c_local=false; for (int i=0;i<ln;i++) if (eq(lnames[i],cname)) { c_local=true; break; }
    if (!c_local) return false;
    Expr *cstep=one_step(g,wbody_e,cname);
    if (!cstep || cstep->op!=(down?TOK_MINUSEQ:TOK_PLUSEQ) || cstep->rhs->kind!=EXPR_INT || cstep->rhs->int_val!=1) return false;
    if (!steady(g,c0->rhs,wbody_e)) return false;
    /* Emit 4 lanes into scratch buffers using fresh C variable names per lane. */
    Text idx=fresh(g),ct=ctype(g,lo.type);
    StrBuf pre[4]={0},wb[4]={0},suf[4]={0},*saved_out=g->out;
    Text wc[4]={0};
    Binding *saved_vars=g->vars; Drop *saved_drops=g->drops; Text saved_at=g->at_file; bool saved_dead=g->dead;
    int saved_indent=g->indent;
    bool ok=true;
    Expr suf_blk={.kind=EXPR_BLOCK,.stmts=body->stmts+w_idx+1,.stmt_count=body->stmt_count-w_idx-1,.tail_expr=body->tail_expr};
    for (int lane=0;lane<4 && ok;lane++) {
        g->vars=saved_vars; g->drops=saved_drops; g->dead=saved_dead;
        bind(g,e->for_var,val(lo.type,lane?fmt(g,"((%s)(%s + %d))",ct,idx,lane):idx));
        g->out=&pre[lane]; g->indent=saved_indent+1;
        for (int i=0;i<w_idx && ok;i++) {
            Stmt *st=body->stmts[i];
            Text t=st->let_type?opened(g,type(g,st->let_type),st->let_type,false):NULL;
            Value rhs=eval(g,st->let_init,t);
            if (!rhs.type || (!integer(rhs.type) && !floating(rhs.type) && !eq(rhs.type,"bool"))) { ok=false; break; }
            Text vn=fresh(g); line(g,"%s %s = %s;",ctype(g,rhs.type),vn,rhs.code);
            bind(g,st->let_pat->name,val(rhs.type,vn));
        }
        if (!ok || g->drops!=saved_drops || (pre[lane].data && may_panic(pre[lane].data))) { ok=false; break; }
        if (!integer(lookup(g->vars,cname).type)) { ok=false; break; }
        wc[lane]=pure_cond(g,wcond_e,saved_drops,&ok);
        if (!ok) break;
        g->out=&wb[lane]; g->indent=saved_indent+2;
        g->loops++; discard(g,block(g,wbody_e,"()")); g->loops--;
        if (g->drops!=saved_drops || (wb[lane].data && may_panic(wb[lane].data))) { ok=false; break; }
        g->out=&suf[lane]; g->indent=saved_indent+1;
        if (suf_blk.stmt_count || suf_blk.tail_expr) discard(g,block(g,&suf_blk,"()"));
        if (g->drops!=saved_drops) { ok=false; break; }
    }
    g->vars=saved_vars; g->drops=saved_drops; g->out=saved_out; g->indent=saved_indent; g->at_file=saved_at; g->dead=saved_dead;
    if (ok) {
        size_t total=0; for (int k=0;k<4;k++) total+=pre[k].len+wb[k].len+suf[k].len;
        if (total>12000) ok=false;
    }
    if (ok) {
        Text lo_v=local(g,lo.type,lo.code).code,hi_v=local(g,hi.type,hi.code).code;
        line(g,"%s %s = %s;",ct,idx,lo_v);
        line(g,"for (; %s < %s && (uint64_t)%s - (uint64_t)%s >= 4; %s += 4) {",idx,hi_v,hi_v,idx,idx); g->indent++;
        for (int k=0;k<4;k++) if (pre[k].data) sb_push_str(g->out,pre[k].data);
        line(g,"while ((%s) && (%s) && (%s) && (%s)) {",wc[0],wc[1],wc[2],wc[3]);
        for (int k=0;k<4;k++) if (wb[k].data) sb_push_str(g->out,wb[k].data);
        line(g,"}");
        for (int k=0;k<4;k++) {
            line(g,"while (%s) {",wc[k]);
            if (wb[k].data) sb_push_str(g->out,wb[k].data);
            line(g,"}");
        }
        for (int k=0;k<4;k++) if (suf[k].data) sb_push_str(g->out,suf[k].data);
        g->indent--; line(g,"}");
        /* Scalar tail for remaining 0..3 iterations. */
        Binding *scope=g->vars; bool dead=g->dead;
        line(g,"for (; %s < %s; ++%s) {",idx,hi_v,idx); g->indent++;
        g->loop_mark=g->drops;
        let_var(g,e->for_var,val(lo.type,idx));
        rounds(g,e,scope,dead);
    }
    for (int k=0;k<4;k++) { sb_free(&pre[k]); sb_free(&wb[k]); sb_free(&suf[k]); }
    return ok;
}
/* Match `v[a * stride + b]` (returning vec name, `a`, `stride`, `b` exprs). */
static bool is_2d_index(CG *g,Expr *e,Text *vec,Expr **row,Expr **stride,Expr **col) {
    if (!e || e->kind!=EXPR_INDEX || !e->lhs || e->lhs->kind!=EXPR_IDENT || e->lhs->path_len>1 || e->lhs->names_item) return false;
    Expr *idx=e->rhs;
    if (!idx || idx->kind!=EXPR_BINARY || idx->op!=TOK_PLUS) return false;
    Expr *mul=idx->lhs,*c=idx->rhs;
    if (!mul || mul->kind!=EXPR_BINARY || mul->op!=TOK_STAR) return false;
    *vec=path(g,e->lhs); *row=mul->lhs; *stride=mul->rhs; *col=c;
    return true;
}
/* 4-row unroll-and-jam for `for i in 0..ni { for k in 0..nk { let s = a[i*sa + k]; for j in 0..nj { c[i*sc + j] += s * b[k*sb + j]; } } }`.
 * Loads `b[k*sb + j]` once per 4 rows of `c`, cutting memory traffic 4x while preserving exact k=0..nk IEEE-754 rounding order! */
/* Check that every read of `src` in `e` is strictly `src[jvar - 1]` and `src` is never mutated except `src[jvar] = ...`. */
static bool src_only_prev_j(CG *g,Expr *e,Text src,Text jvar,bool *wrote_j) {
    if (!e) return true;
    if (e->kind==EXPR_ASSIGN) {
        if (e->lhs && e->lhs->kind==EXPR_INDEX && e->lhs->lhs && e->lhs->lhs->kind==EXPR_IDENT && eq(path(g,e->lhs->lhs),src)) {
            if (e->op!=TOK_EQ || !e->lhs->rhs || e->lhs->rhs->kind!=EXPR_IDENT || !eq(path(g,e->lhs->rhs),jvar)) return false;
            *wrote_j=true;
            return src_only_prev_j(g,e->rhs,src,jvar,wrote_j);
        }
        return src_only_prev_j(g,e->lhs,src,jvar,wrote_j) && src_only_prev_j(g,e->rhs,src,jvar,wrote_j);
    }
    if (e->kind==EXPR_INDEX && e->lhs && e->lhs->kind==EXPR_IDENT && eq(path(g,e->lhs),src)) {
        int64_t plus=0; Expr *k=index_var(e->rhs,&plus);
        return k && eq(path(g,k),jvar) && plus==-1;
    }
    if (e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item && eq(path(g,e),src)) return false;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (!src_only_prev_j(g,parts[i],src,jvar,wrote_j)) return false;
    for (int i=0;i<e->arg_count;i++) if (!src_only_prev_j(g,e->args[i],src,jvar,wrote_j)) return false;
    for (int i=0;i<e->field_count;i++) if (!src_only_prev_j(g,e->fields[i].value,src,jvar,wrote_j)) return false;
    for (int i=0;i<e->arm_count;i++) if (!src_only_prev_j(g,e->arms[i].guard,src,jvar,wrote_j) || !src_only_prev_j(g,e->arms[i].body,src,jvar,wrote_j)) return false;
    for (int i=0;i<e->stmt_count;i++) if (!src_only_prev_j(g,e->stmts[i]->let_init,src,jvar,wrote_j) || !src_only_prev_j(g,e->stmts[i]->expr,src,jvar,wrote_j)) return false;
    return true;
}
/* Check that `dst` is ONLY ever read via `dst[idx]` or `dst.len()` inside `e` (never mutated, pushed, cleared, or passed by ref). */
static bool dst_only_read_index_or_len(CG *g,Expr *e,Text dst) {
    if (!e) return true;
    if (e->kind==EXPR_ASSIGN) {
        if (mentions(e->lhs,dst)) return false;
        return dst_only_read_index_or_len(g,e->rhs,dst);
    }
    if (e->kind==EXPR_INDEX && e->lhs && e->lhs->kind==EXPR_IDENT && e->lhs->path_len<2 && !e->lhs->names_item && eq(path(g,e->lhs),dst)) {
        return dst_only_read_index_or_len(g,e->rhs,dst);
    }
    if (e->kind==EXPR_METHOD_CALL && !e->arg_count && eq(e->method_name,"len") &&
        operand(e) && operand(e)->kind==EXPR_IDENT && operand(e)->path_len<2 && !operand(e)->names_item && eq(path(g,operand(e)),dst)) {
        return true;
    }
    if (e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item && eq(path(g,e),dst)) return false;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (!dst_only_read_index_or_len(g,parts[i],dst)) return false;
    for (int i=0;i<e->arg_count;i++) if (!dst_only_read_index_or_len(g,e->args[i],dst)) return false;
    for (int i=0;i<e->field_count;i++) if (!dst_only_read_index_or_len(g,e->fields[i].value,dst)) return false;
    for (int i=0;i<e->arm_count;i++) if (!dst_only_read_index_or_len(g,e->arms[i].guard,dst) || !dst_only_read_index_or_len(g,e->arms[i].body,dst)) return false;
    for (int i=0;i<e->stmt_count;i++) if (!dst_only_read_index_or_len(g,e->stmts[i]->let_init,dst) || !dst_only_read_index_or_len(g,e->stmts[i]->expr,dst)) return false;
    return true;
}
/* Parse a panic-free `usize` bound expression: `ident`, `int`, `v.len()`, or `(ident|v.len()) + k` (0 <= k <= 16).
 * Returns C expression for base (`*base_c`) and small additive constant (`*add_k`), so caller can guard `*base_c <= SIZE_MAX - k` without panicking! */
static bool pure_dp_bound(CG *g,Expr *e,Text *base_c,int64_t *add_k) {
    *add_k=0;
    if (!e) return false;
    if (e->kind==EXPR_BINARY && e->op==TOK_PLUS && e->rhs && e->rhs->kind==EXPR_INT && e->rhs->int_val>=0 && e->rhs->int_val<=16) {
        *add_k=e->rhs->int_val;
        e=e->lhs;
    }
    if (e->kind==EXPR_INT && e->int_val>=0) { *base_c=fmt(g,"(size_t)UINT64_C(%lld)",(long long)e->int_val); return true; }
    if (e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item) {
        Value v=lookup(g->vars,path(g,e));
        if (v.code && !v.given && eq(v.type,"usize")) { *base_c=v.code; return true; }
        return false;
    }
    if (e->kind==EXPR_METHOD_CALL && !e->arg_count && eq(e->method_name,"len") &&
        operand(e) && operand(e)->kind==EXPR_IDENT && operand(e)->path_len<2 && !operand(e)->names_item) {
        Value v=lookup(g->vars,path(g,operand(e)));
        if (v.code && !v.given) {
            Value d=deref(g,v);
            if (generic(d.type,"Vec") || string(d.type)) { *base_c=fmt(g,"%s.len",d.code); return true; }
        }
    }
    return false;
}
/* Detect 2-row DP loop: `for i in lo..hi { src[0] = ...; for j in 1..m { ... src[j] = ...; } for j in 0..m { dst[j] = src[j]; } }`
 * Replaces the O(m) trailing copy per outer iteration with an O(1) ClackVec header swap, plus ONE final memcpy(src, dst) after the loop
 * so both `dst` and `src` end with bit-exact contents even if `src` is read after the loop! */
static bool copy_swap_loop(CG *g,Expr *e,Value lo,Value hi) {
    if (part_is(g,e,is_asserted,NULL)) return false;
    if (g->fn_unsafe || g->fills || g->sure || !integer(lo.type) || strstr(lo.type,"128") || eq(lo.type,"char")) return false;
    Expr *b=loop_body(e);
    if (!b || b->kind!=EXPR_BLOCK) return false;
    Expr *items[6]; int ni=0;
    for (int k=0;k<b->stmt_count && ni<6;k++) {
        if (b->stmts[k]->kind!=STMT_EXPR || !b->stmts[k]->expr) return false;
        items[ni++]=b->stmts[k]->expr;
    }
    if (b->tail_expr && ni<6) items[ni++]=b->tail_expr;
    if (ni!=3) return false;
    /* items[0]: `src[0] = expr` (not mentioning `src`) */
    Expr *init0=items[0],*dp=items[1],*cp=items[2];
    if (init0->kind!=EXPR_ASSIGN || init0->op!=TOK_EQ || !init0->lhs || init0->lhs->kind!=EXPR_INDEX ||
        !init0->lhs->lhs || init0->lhs->lhs->kind!=EXPR_IDENT || !init0->lhs->rhs || init0->lhs->rhs->kind!=EXPR_INT || init0->lhs->rhs->int_val!=0) return false;
    Text src=path(g,init0->lhs->lhs);
    if (mentions(init0->rhs,src) || has_loop(init0->rhs) || !runs_through(g,init0->rhs)) return false;
    /* items[2]: `for j in 0..m { dst[j] = src[j]; }` */
    if (cp->kind!=EXPR_FOR) return false;
    Expr *cp_it=cp->for_iter?cp->for_iter:cp->lhs,*cp_b=loop_body(cp);
    if (!cp_it || cp_it->kind!=EXPR_RANGE || cp_it->range_inclusive || cp_it->op==TOK_DOTDOTEQ || cp_it->reversed) return false;
    if (!cp_it->lhs || cp_it->lhs->kind!=EXPR_INT || cp_it->lhs->int_val!=0 || !steady(g,cp_it->rhs,b)) return false;
    if (!cp_b || cp_b->kind!=EXPR_BLOCK) return false;
    Expr *cp_st=NULL;
    if (cp_b->stmt_count==1 && !cp_b->tail_expr && cp_b->stmts[0]->kind==STMT_EXPR) cp_st=cp_b->stmts[0]->expr;
    else if (cp_b->stmt_count==0 && cp_b->tail_expr) cp_st=cp_b->tail_expr;
    if (!cp_st || cp_st->kind!=EXPR_ASSIGN || cp_st->op!=TOK_EQ) return false;
    if (!cp_st->lhs || cp_st->lhs->kind!=EXPR_INDEX || !cp_st->rhs || cp_st->rhs->kind!=EXPR_INDEX) return false;
    if (!cp_st->lhs->lhs || cp_st->lhs->lhs->kind!=EXPR_IDENT || !cp_st->rhs->lhs || cp_st->rhs->lhs->kind!=EXPR_IDENT) return false;
    if (!eq(path(g,cp_st->rhs->lhs),src)) return false;
    Text dst=path(g,cp_st->lhs->lhs);
    if (eq(dst,src)) return false;
    if (!cp_st->lhs->rhs || cp_st->lhs->rhs->kind!=EXPR_IDENT || !eq(path(g,cp_st->lhs->rhs),cp->for_var)) return false;
    if (!cp_st->rhs->rhs || cp_st->rhs->rhs->kind!=EXPR_IDENT || !eq(path(g,cp_st->rhs->rhs),cp->for_var)) return false;
    /* Both `src` and `dst` must be owned local Vecs of the same plain scalar type! */
    Value sv=lookup(g->vars,src),dv=lookup(g->vars,dst);
    if (!sv.code || !dv.code || sv.given || dv.given || *sv.type=='&' || *dv.type=='&') return false;
    if (!generic(sv.type,"Vec") || !generic(dv.type,"Vec") || !eq(sv.type,dv.type)) return false;
    Text et=elem(g,sv.type);
    if (!integer(et) && !floating(et) && !eq(et,"bool")) return false;
    /* items[1]: `for j in 1..m { ... src[j] = ...; }` with same upper bound `m`! */
    if (dp->kind!=EXPR_FOR) return false;
    Expr *dp_it=dp->for_iter?dp->for_iter:dp->lhs,*dp_b=loop_body(dp);
    if (!dp_it || dp_it->kind!=EXPR_RANGE || dp_it->range_inclusive || dp_it->op==TOK_DOTDOTEQ || dp_it->reversed) return false;
    if (!dp_it->lhs || dp_it->lhs->kind!=EXPR_INT || dp_it->lhs->int_val!=1 || !steady(g,dp_it->rhs,b)) return false;
    if (!dp_b || dp_b->kind!=EXPR_BLOCK || has_loop(dp_b) || !runs_through(g,dp_b)) return false;
    /* Verify last stmt of dp_b writes `src[j]` unconditionally, and `src` is only ever read as `src[j - 1]`. */
    Expr *last_dp=dp_b->tail_expr?dp_b->tail_expr:(dp_b->stmt_count && dp_b->stmts[dp_b->stmt_count-1]->kind==STMT_EXPR?dp_b->stmts[dp_b->stmt_count-1]->expr:NULL);
    if (!last_dp || last_dp->kind!=EXPR_ASSIGN || last_dp->op!=TOK_EQ || !last_dp->lhs || last_dp->lhs->kind!=EXPR_INDEX ||
        !last_dp->lhs->lhs || last_dp->lhs->lhs->kind!=EXPR_IDENT || !eq(path(g,last_dp->lhs->lhs),src) ||
        !last_dp->lhs->rhs || last_dp->lhs->rhs->kind!=EXPR_IDENT || !eq(path(g,last_dp->lhs->rhs),dp->for_var)) return false;
    if (rebound(dp_b,dp->for_var,true) || rebound(dp_b,e->for_var,true)) return false;
    bool wrote_j=false;
    if (!src_only_prev_j(g,dp_b,src,dp->for_var,&wrote_j) || !wrote_j) return false;
    if (!dst_only_read_index_or_len(g,dp_b,dst)) return false;
    /* Neither `src` nor `dst` may be resized, rebound, or hoisted in an enclosing `g->stays`; bounds cannot mention loop var `i`! */
    for (struct Stay *k=g->stays;k;k=k->next) if (eq(k->vec,src) || eq(k->vec,dst)) return false;
    if (rebound(b,src,false) || rebound(b,dst,false)) return false;
    if (mentions(init0->rhs,dst) || mentions(cp_it->rhs,src) || mentions(cp_it->rhs,dst) || mentions(dp_it->rhs,src) || mentions(dp_it->rhs,dst)) return false;
    if (mentions(cp_it->rhs,e->for_var) || mentions(dp_it->rhs,e->for_var)) return false;
    Text b_cp=NULL,b_dp=NULL; int64_t k_cp=0,k_dp=0;
    if (!pure_dp_bound(g,cp_it->rhs,&b_cp,&k_cp) || !pure_dp_bound(g,dp_it->rhs,&b_dp,&k_dp)) return false;
    Value lo_v=local(g,lo.type,lo.code),hi_v=local(g,hi.type,hi.code);
    line(g,"if (%s < %s) {",lo_v.code,hi_v.code); g->indent++;
    Text m_cp_s=fresh(g),m_dp_s=fresh(g),cs_ok=fresh(g);
    line(g,"bool %s = (%s <= SIZE_MAX - %lld && %s <= SIZE_MAX - %lld);",cs_ok,b_cp,(long long)k_cp,b_dp,(long long)k_dp);
    line(g,"size_t %s = %s ? (%s + %lld) : 0, %s = %s ? (%s + %lld) : 0;",m_cp_s,cs_ok,b_cp,(long long)k_cp,m_dp_s,cs_ok,b_dp,(long long)k_dp);
    Value m_cp=val("usize",m_cp_s),m_dp=val("usize",m_dp_s);
    line(g,"if (!(%s && %s >= 1 && %s == %s && %s.len == %s && %s.len == %s)) {",cs_ok,m_cp.code,m_dp.code,m_cp.code,dv.code,m_cp.code,sv.code,m_cp.code); g->indent++;
    range_rounds(g,e,lo_v,hi_v,g->tallies);
    g->indent--; line(g,"} else {"); g->indent++;
    Binding *scope=g->vars; bool dead=g->dead;
    Text iv=fresh(g);
    line(g,"for (%s %s = %s; %s < %s; ++%s) {",ctype(g,lo.type),iv,lo_v.code,iv,hi_v.code,iv); g->indent++;
    g->loop_mark=g->drops;
    let_var(g,e->for_var,val(lo.type,iv));
    g->loops++;
    discard(g,eval(g,init0,"()"));
    discard(g,eval(g,dp,"()"));
    line(g,"{ ClackVec cl_sw = %s; %s = %s; %s = cl_sw; }",dv.code,dv.code,sv.code,sv.code);
    g->loops--;
    leave(g,g->loop_mark); g->dead=dead;
    g->indent--; line(g,"}"); names_end(g,scope);
    line(g,"memcpy(%s.data, %s.data, %s * sizeof(%s));",sv.code,dv.code,m_cp.code,storage(g,et));
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    return true;
}
static bool matmul_unroll_jam(CG *g,Expr *e,Value lo,Value hi) {
    if (part_is(g,e,is_asserted,NULL)) return false;
    if (g->fn_unsafe || !uns(lo.type) || strstr(lo.type,"128") || g->fills || g->sure) return false;
    Expr *it_i=e->for_iter?e->for_iter:e->lhs;
    if (!it_i->lhs || it_i->lhs->kind!=EXPR_INT || it_i->lhs->int_val!=0) return false;
    Expr *bi=loop_body(e);
    if (!bi || bi->kind!=EXPR_BLOCK) return false;
    Expr *fk=NULL;
    if (bi->stmt_count==1 && !bi->tail_expr && bi->stmts[0]->kind==STMT_EXPR) fk=bi->stmts[0]->expr;
    else if (bi->stmt_count==0 && bi->tail_expr) fk=bi->tail_expr;
    if (!fk || fk->kind!=EXPR_FOR) return false;
    Expr *it_k=fk->for_iter?fk->for_iter:fk->lhs,*bk=loop_body(fk);
    if (!it_k || it_k->kind!=EXPR_RANGE || it_k->range_inclusive || it_k->op==TOK_DOTDOTEQ || it_k->reversed) return false;
    if (!it_k->lhs || it_k->lhs->kind!=EXPR_INT || it_k->lhs->int_val!=0 || !steady(g,it_k->rhs,bi)) return false;
    if (!bk || bk->kind!=EXPR_BLOCK) return false;
    Stmt *st_a=NULL; Expr *fj=NULL;
    if (bk->stmt_count==2 && !bk->tail_expr && bk->stmts[0]->kind==STMT_LET && bk->stmts[1]->kind==STMT_EXPR) { st_a=bk->stmts[0]; fj=bk->stmts[1]->expr; }
    else if (bk->stmt_count==1 && bk->tail_expr && bk->stmts[0]->kind==STMT_LET) { st_a=bk->stmts[0]; fj=bk->tail_expr; }
    if (!st_a || !st_a->let_pat || st_a->let_pat->kind!=PAT_IDENT || !st_a->let_init || !fj || fj->kind!=EXPR_FOR) return false;
    Expr *it_j=fj->for_iter?fj->for_iter:fj->lhs,*bj=loop_body(fj);
    if (!it_j || it_j->kind!=EXPR_RANGE || it_j->range_inclusive || it_j->op==TOK_DOTDOTEQ || it_j->reversed) return false;
    if (!it_j->lhs || it_j->lhs->kind!=EXPR_INT || it_j->lhs->int_val!=0 || !steady(g,it_j->rhs,bi)) return false;
    if (!bj || bj->kind!=EXPR_BLOCK) return false;
    Expr *acc_st=NULL;
    if (bj->stmt_count==1 && !bj->tail_expr && bj->stmts[0]->kind==STMT_EXPR) acc_st=bj->stmts[0]->expr;
    else if (bj->stmt_count==0 && bj->tail_expr) acc_st=bj->tail_expr;
    if (!acc_st || acc_st->kind!=EXPR_ASSIGN || acc_st->op!=TOK_PLUSEQ) return false;
    Expr *rhs=acc_st->rhs;
    if (!rhs || rhs->kind!=EXPR_BINARY || rhs->op!=TOK_STAR) return false;
    Text iv=e->for_var,kv=fk->for_var,jv=fj->for_var,sv=st_a->let_pat->name;
    if (eq(iv,kv) || eq(iv,jv) || eq(kv,jv)) return false;
    /* Verify `let s = a[i * sa + k]` */
    Text va,vb,vc; Expr *ra,*sa,*ca,*rb,*sb,*cb,*rc,*sc,*cc;
    if (!is_2d_index(g,st_a->let_init,&va,&ra,&sa,&ca)) return false;
    if (ra->kind!=EXPR_IDENT || !eq(path(g,ra),iv) || ca->kind!=EXPR_IDENT || !eq(path(g,ca),kv) || !steady(g,sa,bi)) return false;
    /* Verify `c[i * sc + j] += s * b[k * sb + j]` (or `b[...] * s`) */
    if (!is_2d_index(g,acc_st->lhs,&vc,&rc,&sc,&cc)) return false;
    if (rc->kind!=EXPR_IDENT || !eq(path(g,rc),iv) || cc->kind!=EXPR_IDENT || !eq(path(g,cc),jv) || !steady(g,sc,bi)) return false;
    Expr *s_op=rhs->lhs,*b_op=rhs->rhs;
    if (!(s_op->kind==EXPR_IDENT && eq(path(g,s_op),sv))) { s_op=rhs->rhs; b_op=rhs->lhs; }
    if (!(s_op->kind==EXPR_IDENT && eq(path(g,s_op),sv))) return false;
    if (!is_2d_index(g,b_op,&vb,&rb,&sb,&cb)) return false;
    if (rb->kind!=EXPR_IDENT || !eq(path(g,rb),kv) || cb->kind!=EXPR_IDENT || !eq(path(g,cb),jv) || !steady(g,sb,bi)) return false;
    /* All 3 Vecs must be distinct, non-given, holding the same f64 or f32 type! */
    if (eq(va,vb) || eq(va,vc) || eq(vb,vc)) return false;
    Value a_v=lookup(g->vars,va),b_v=lookup(g->vars,vb),c_v=lookup(g->vars,vc);
    if (!a_v.code || !b_v.code || !c_v.code || a_v.given || b_v.given || c_v.given) return false;
    a_v=deref(g,a_v); b_v=deref(g,b_v); c_v=deref(g,c_v);
    if (!generic(a_v.type,"Vec") || !generic(b_v.type,"Vec") || !generic(c_v.type,"Vec")) return false;
    Text et=elem(g,c_v.type);
    if ((!eq(et,"f64") && !eq(et,"f32")) || !eq(elem(g,a_v.type),et) || !eq(elem(g,b_v.type),et)) return false;
    if (st_a->let_type && !eq(opened(g,type(g,st_a->let_type),st_a->let_type,false),et)) return false;
    /* Require pure ident/int bounds & strides of type `usize` (never mentioning loop vars) so evaluating them before the guard is pure. */
    Expr *dims[]={it_k->rhs,it_j->rhs,sa,sb,sc};
    for (int d=0;d<5;d++) {
        Expr *de=dims[d];
        if (mentions(de,iv) || mentions(de,kv) || mentions(de,jv)) return false;
        bool ok_d=(de->kind==EXPR_INT && de->int_val>=0) || (de->kind==EXPR_IDENT && de->path_len<2 && !de->names_item && eq(lookup(g->vars,path(g,de)).type,"usize"));
        if (!ok_d) return false;
    }
    if (!eq(hi.type,"usize")) return false;
    /* Evaluate steady bounds/strides once! */
    Value ni_v=local(g,"usize",hi.code);
    Value nk_v=local(g,"usize",argument(g,it_k->rhs,"usize").code);
    Value nj_v=local(g,"usize",argument(g,it_j->rhs,"usize").code);
    Value sa_v=local(g,"usize",argument(g,sa,"usize").code);
    Value sb_v=local(g,"usize",argument(g,sb,"usize").code);
    Value sc_v=local(g,"usize",argument(g,sc,"usize").code);
    Text ct=ctype(g,et);
    Text ni=ni_v.code,nk=nk_v.code,nj=nj_v.code,sac=sa_v.code,sbc=sb_v.code,scc=sc_v.code;
    /* Require nonzero dimensions, non-aliasing, and overflow-safe bounds for all 3 matrices before entering the fast path! */
    Text ga=fmt(g,"((%s == 0 || (%s - 1) <= SIZE_MAX / %s) && ((%s - 1) * %s <= %s.len) && (%s <= %s.len - (%s - 1) * %s))",
        sac,ni,sac,ni,sac,a_v.code,nk,a_v.code,ni,sac);
    Text gb=fmt(g,"((%s == 0 || (%s - 1) <= SIZE_MAX / %s) && ((%s - 1) * %s <= %s.len) && (%s <= %s.len - (%s - 1) * %s))",
        sbc,nk,sbc,nk,sbc,b_v.code,nj,b_v.code,nk,sbc);
    Text gc=fmt(g,"((%s >= %s) && ((%s - 1) <= SIZE_MAX / %s) && ((%s - 1) * %s <= %s.len) && (%s <= %s.len - (%s - 1) * %s))",
        scc,nj,ni,scc,ni,scc,c_v.code,nj,c_v.code,ni,scc);
    Text gn=fmt(g,"(%s > 0 && %s > 0 && %s > 0 && (const void *)%s.data != (const void *)%s.data && (const void *)%s.data != (const void *)%s.data)",ni,nk,nj,a_v.code,c_v.code,b_v.code,c_v.code);
    line(g,"if (!(%s && %s && %s && %s)) {",gn,ga,gb,gc); g->indent++;
    range_rounds(g,e,lo,ni_v,g->tallies);
    g->indent--; line(g,"} else {"); g->indent++;
    line(g,"const %s *CLACK_RESTRICT cl_ma = (const %s *)%s.data;",ct,ct,a_v.code);
    line(g,"const %s *CLACK_RESTRICT cl_mb = (const %s *)%s.data;",ct,ct,b_v.code);
    line(g,"%s *CLACK_RESTRICT cl_mc = (%s *)%s.data;",ct,ct,c_v.code);
    /* 64x64 L1 cache tiling (i -> j -> k) with exact k=0..nk-1 accumulation order + 4x8 SIMD register blocking! */
    line(g,"for (size_t cl_mi0 = 0; cl_mi0 < %s; cl_mi0 += 64) {",ni); g->indent++;
    line(g,"size_t cl_mi1 = (%s - cl_mi0 > 64) ? (cl_mi0 + 64) : %s;",ni,ni);
    line(g,"for (size_t cl_mj0 = 0; cl_mj0 < %s; cl_mj0 += 64) {",nj); g->indent++;
    line(g,"size_t cl_mj1 = (%s - cl_mj0 > 64) ? (cl_mj0 + 64) : %s;",nj,nj);
    line(g,"for (size_t cl_mk0 = 0; cl_mk0 < %s; cl_mk0 += 64) {",nk); g->indent++;
    line(g,"size_t cl_mk1 = (%s - cl_mk0 > 64) ? (cl_mk0 + 64) : %s;",nk,nk);
    line(g,"size_t cl_mi = cl_mi0;");
    line(g,"for (; cl_mi < cl_mi1 && cl_mi1 - cl_mi >= 4; cl_mi += 4) {"); g->indent++;
    line(g,"%s *CLACK_RESTRICT cl_c0 = cl_mc + (cl_mi + 0) * %s;",ct,scc);
    line(g,"%s *CLACK_RESTRICT cl_c1 = cl_mc + (cl_mi + 1) * %s;",ct,scc);
    line(g,"%s *CLACK_RESTRICT cl_c2 = cl_mc + (cl_mi + 2) * %s;",ct,scc);
    line(g,"%s *CLACK_RESTRICT cl_c3 = cl_mc + (cl_mi + 3) * %s;",ct,scc);
    line(g,"const %s *CLACK_RESTRICT cl_a0p = cl_ma + (cl_mi + 0) * %s;",ct,sac);
    line(g,"const %s *CLACK_RESTRICT cl_a1p = cl_ma + (cl_mi + 1) * %s;",ct,sac);
    line(g,"const %s *CLACK_RESTRICT cl_a2p = cl_ma + (cl_mi + 2) * %s;",ct,sac);
    line(g,"const %s *CLACK_RESTRICT cl_a3p = cl_ma + (cl_mi + 3) * %s;",ct,sac);
    line(g,"size_t cl_mj = cl_mj0;");
    if (eq(et,"f64")) {
        line(g,"#if defined(__clang__) || defined(__GNUC__)");
        line(g,"typedef double cl_mv2 __attribute__((vector_size(16)));");
        line(g,"for (; cl_mj < cl_mj1 && cl_mj1 - cl_mj >= 8; cl_mj += 8) {"); g->indent++;
        line(g,"cl_mv2 cl_r00, cl_r01, cl_r02, cl_r03, cl_r10, cl_r11, cl_r12, cl_r13;");
        line(g,"cl_mv2 cl_r20, cl_r21, cl_r22, cl_r23, cl_r30, cl_r31, cl_r32, cl_r33;");
        line(g,"memcpy(&cl_r00, cl_c0 + cl_mj + 0, 16); memcpy(&cl_r01, cl_c0 + cl_mj + 2, 16); memcpy(&cl_r02, cl_c0 + cl_mj + 4, 16); memcpy(&cl_r03, cl_c0 + cl_mj + 6, 16);");
        line(g,"memcpy(&cl_r10, cl_c1 + cl_mj + 0, 16); memcpy(&cl_r11, cl_c1 + cl_mj + 2, 16); memcpy(&cl_r12, cl_c1 + cl_mj + 4, 16); memcpy(&cl_r13, cl_c1 + cl_mj + 6, 16);");
        line(g,"memcpy(&cl_r20, cl_c2 + cl_mj + 0, 16); memcpy(&cl_r21, cl_c2 + cl_mj + 2, 16); memcpy(&cl_r22, cl_c2 + cl_mj + 4, 16); memcpy(&cl_r23, cl_c2 + cl_mj + 6, 16);");
        line(g,"memcpy(&cl_r30, cl_c3 + cl_mj + 0, 16); memcpy(&cl_r31, cl_c3 + cl_mj + 2, 16); memcpy(&cl_r32, cl_c3 + cl_mj + 4, 16); memcpy(&cl_r33, cl_c3 + cl_mj + 6, 16);");
        line(g,"for (size_t cl_mk = cl_mk0; cl_mk < cl_mk1; ++cl_mk) {"); g->indent++;
        line(g,"const double *CLACK_RESTRICT cl_bk = cl_mb + cl_mk * %s + cl_mj;",sbc);
        line(g,"cl_mv2 cl_b0, cl_b1, cl_b2, cl_b3;");
        line(g,"memcpy(&cl_b0, cl_bk + 0, 16); memcpy(&cl_b1, cl_bk + 2, 16); memcpy(&cl_b2, cl_bk + 4, 16); memcpy(&cl_b3, cl_bk + 6, 16);");
        line(g,"double cl_s0 = cl_a0p[cl_mk], cl_s1 = cl_a1p[cl_mk], cl_s2 = cl_a2p[cl_mk], cl_s3 = cl_a3p[cl_mk];");
        line(g,"cl_mv2 cl_va0 = {cl_s0, cl_s0}, cl_va1 = {cl_s1, cl_s1}, cl_va2 = {cl_s2, cl_s2}, cl_va3 = {cl_s3, cl_s3};");
        line(g,"cl_r00 += cl_va0 * cl_b0; cl_r01 += cl_va0 * cl_b1; cl_r02 += cl_va0 * cl_b2; cl_r03 += cl_va0 * cl_b3;");
        line(g,"cl_r10 += cl_va1 * cl_b0; cl_r11 += cl_va1 * cl_b1; cl_r12 += cl_va1 * cl_b2; cl_r13 += cl_va1 * cl_b3;");
        line(g,"cl_r20 += cl_va2 * cl_b0; cl_r21 += cl_va2 * cl_b1; cl_r22 += cl_va2 * cl_b2; cl_r23 += cl_va2 * cl_b3;");
        line(g,"cl_r30 += cl_va3 * cl_b0; cl_r31 += cl_va3 * cl_b1; cl_r32 += cl_va3 * cl_b2; cl_r33 += cl_va3 * cl_b3;");
        g->indent--; line(g,"}");
        line(g,"memcpy(cl_c0 + cl_mj + 0, &cl_r00, 16); memcpy(cl_c0 + cl_mj + 2, &cl_r01, 16); memcpy(cl_c0 + cl_mj + 4, &cl_r02, 16); memcpy(cl_c0 + cl_mj + 6, &cl_r03, 16);");
        line(g,"memcpy(cl_c1 + cl_mj + 0, &cl_r10, 16); memcpy(cl_c1 + cl_mj + 2, &cl_r11, 16); memcpy(cl_c1 + cl_mj + 4, &cl_r12, 16); memcpy(cl_c1 + cl_mj + 6, &cl_r13, 16);");
        line(g,"memcpy(cl_c2 + cl_mj + 0, &cl_r20, 16); memcpy(cl_c2 + cl_mj + 2, &cl_r21, 16); memcpy(cl_c2 + cl_mj + 4, &cl_r22, 16); memcpy(cl_c2 + cl_mj + 6, &cl_r23, 16);");
        line(g,"memcpy(cl_c3 + cl_mj + 0, &cl_r30, 16); memcpy(cl_c3 + cl_mj + 2, &cl_r31, 16); memcpy(cl_c3 + cl_mj + 4, &cl_r32, 16); memcpy(cl_c3 + cl_mj + 6, &cl_r33, 16);");
        g->indent--; line(g,"}");
        line(g,"#endif");
    }
    line(g,"for (size_t cl_mk = cl_mk0; cl_mk < cl_mk1; ++cl_mk) {"); g->indent++;
    line(g,"%s cl_a0 = cl_a0p[cl_mk], cl_a1 = cl_a1p[cl_mk], cl_a2 = cl_a2p[cl_mk], cl_a3 = cl_a3p[cl_mk];",ct);
    line(g,"const %s *CLACK_RESTRICT cl_bk = cl_mb + cl_mk * %s;",ct,sbc);
    line(g,"for (size_t cl_mj2 = cl_mj; cl_mj2 < cl_mj1; ++cl_mj2) {"); g->indent++;
    line(g,"%s cl_bv = cl_bk[cl_mj2];",ct);
    line(g,"cl_c0[cl_mj2] = cl_c0[cl_mj2] + (cl_a0 * cl_bv); cl_c1[cl_mj2] = cl_c1[cl_mj2] + (cl_a1 * cl_bv);");
    line(g,"cl_c2[cl_mj2] = cl_c2[cl_mj2] + (cl_a2 * cl_bv); cl_c3[cl_mj2] = cl_c3[cl_mj2] + (cl_a3 * cl_bv);");
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    line(g,"for (; cl_mi < cl_mi1; ++cl_mi) {"); g->indent++;
    line(g,"%s *CLACK_RESTRICT cl_c0 = cl_mc + cl_mi * %s;",ct,scc);
    line(g,"const %s *CLACK_RESTRICT cl_a0p = cl_ma + cl_mi * %s;",ct,sac);
    line(g,"for (size_t cl_mk = cl_mk0; cl_mk < cl_mk1; ++cl_mk) {"); g->indent++;
    line(g,"%s cl_a0 = cl_a0p[cl_mk];",ct);
    line(g,"const %s *CLACK_RESTRICT cl_bk = cl_mb + cl_mk * %s;",ct,sbc);
    line(g,"for (size_t cl_mj = cl_mj0; cl_mj < cl_mj1; ++cl_mj) cl_c0[cl_mj] = cl_c0[cl_mj] + (cl_a0 * cl_bk[cl_mj]);");
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    return true;
}
/* Four scalar expressions, and the same expression on two pairs. An integer
 * has a maximum instead of pairs. Only monotone usize arithmetic is admitted:
 * test each operation on the maxima before moving it across another row. */
typedef struct { Text lane[4],pair[2],max; } Rows;
typedef struct {
    Text i,j,sum,out,input,guard;
    int budget;
} Reduction;
typedef struct RowName { Text name; Rows value; struct RowName *next; } RowName;

static Rows pair_rows(CG *g,Rows x) {
    for (int k=0;k<2;k++) x.pair[k]=fmt(g,"((cl_pair){%s, %s})",x.lane[2*k],x.lane[2*k+1]);
    x.max=NULL;
    return x;
}
static Rows row_value(CG *g,Reduction *r,Expr *e,RowName *names) {
    Rows x={0},no={0};
    if (!e || --r->budget<0) return no;
    Text n=plain_name(g,e);
    if (n && names) {
        for (RowName *p=names;p;p=p->next) if (eq(n,p->name)) return p->value;
        return no;
    }
    if (n && eq(n,r->sum)) return no;
    if (eq(n,r->i) || eq(n,r->j)) {
        bool row=eq(n,r->i);
        for (int k=0;k<4;k++) x.lane[k]=row?fmt(g,"(cl_ri + %d)",k):"cl_rj";
        x.max=row?"(cl_rend - 1)":"(cl_rstop - 1)";
        return x;
    }
    if (e->kind==EXPR_INDEX && !names) {
        Text v=indexed_by(g,e,r->j);
        if (!v || eq(v,r->out) || eq(v,r->i) || eq(v,r->j) || eq(v,r->sum) || (r->input && !eq(r->input,v))) return no;
        r->input=v;
        n="cl_rx";
    } else if (e->kind==EXPR_FLOAT && !eq(e->num_suffix,"f32") && !eq(hint(g,e),"f32") && isfinite(e->float_val)) {
        n=fmt(g,"%a",e->float_val);
    } else if (e->kind==EXPR_INT || n) {
        Text a=size_bound(g,e);
        if (a) n=x.max=a;
        else {
            Value v=n?lookup(g->vars,n):unit();
            if (v.given || !eq(v.type,"f64")) return no;
            n=v.code;
        }
    }
    if (n) {
        for (int k=0;k<4;k++) x.lane[k]=n;
        return x.max?x:pair_rows(g,x);
    }
    if (e->kind==EXPR_CAST && e->cast_type && eq(type(g,e->cast_type),"f64")) {
        x=row_value(g,r,operand(e),names);
        if (!x.max) return no;
        for (int k=0;k<4;k++) x.lane[k]=fmt(g,"((double)%s)",x.lane[k]);
        return pair_rows(g,x);
    }
    if (e->kind==EXPR_UNARY && e->op==TOK_MINUS) {
        x=row_value(g,r,operand(e),names);
        if (!x.pair[0]) return no;
        for (int k=0;k<4;k++) x.lane[k]=fmt(g,"(-%s)",x.lane[k]);
        for (int k=0;k<2;k++) x.pair[k]=fmt(g,"(-%s)",x.pair[k]);
        return x;
    }
    /* Inline only a closed, straight-line arithmetic function. Check even
     * unused initializers: their overflow would be observable. */
    if (e->kind==EXPR_CALL && !names && e->arg_count==2) {
        Expr *f=e->callee?e->callee:e->lhs;
        if (!f || f->kind!=EXPR_IDENT || f->path_len>1 || !f->names_item || builtin(path(g,f))) return no;
        Item *fn=function(g,path(g,f));
        if (!fn || fn->is_unsafe || fn->is_async || fn->is_cell || fn->generic_count || fn->is_extern_c || fn->requires_count ||
            fn->ensures_count || fn->param_count!=2 || !eq(ret_type(g,fn,NULL),"f64")) return no;
        Expr *b=fn->body;
        if (!b || b->kind!=EXPR_BLOCK || !b->tail_expr || b->stmt_count>6) return no;
        RowName locals[8],*env=NULL;
        for (int k=0;k<2+b->stmt_count;k++) {
            Stmt *s=k<2?NULL:b->stmts[k-2];
            Text name=s?let_name(s):fn->params[k].name;
            if (!name || (!s && !eq(param_type(g,&fn->params[k],NULL),"usize"))) return no;
            Rows v=row_value(g,r,s?s->let_init:e->args[k],s?env:NULL);
            if (!v.lane[0] || (!s && !v.max) || (s && s->let_type && !eq(type(g,s->let_type),v.max?"usize":"f64"))) return no;
            locals[k]=(RowName){name,v,env}; env=&locals[k];
        }
        x=row_value(g,r,b->tail_expr,env);
        return x.max?no:x;
    }
    if (e->kind!=EXPR_BINARY) return no;
    Text op=e->op==TOK_PLUS?"+":e->op==TOK_MINUS?"-":e->op==TOK_STAR?"*":e->op==TOK_SLASH?"/":NULL;
    if (!op) return no;
    Rows a=row_value(g,r,e->lhs,names),b=row_value(g,r,e->rhs,names);
    if (!a.lane[0] || !b.lane[0] || !!a.max!=!!b.max || strlen(a.lane[0])+strlen(b.lane[0])>2048) return no;
    if (a.max) {
        if (!eq(hint(g,e),"usize")) return no;
        Text check;
        if (e->op==TOK_PLUS) check=fmt(g,"%s <= SIZE_MAX - %s",a.max,b.max);
        else if (e->op==TOK_STAR) check=fmt(g,"(%s == 0 || %s <= SIZE_MAX / %s)",b.max,a.max,b.max);
        else if (e->op==TOK_SLASH && e->rhs->kind==EXPR_INT && e->rhs->int_val>0) check="true";
        else return no;
        r->guard=fmt(g,"%s && %s",r->guard,check);
        x.max=fmt(g,"(%s %s %s)",a.max,op,b.max);
    } else for (int k=0;k<2;k++) x.pair[k]=fmt(g,"(%s %s %s)",a.pair[k],op,b.pair[k]);
    for (int k=0;k<4;k++) x.lane[k]=fmt(g,"(%s %s %s)",a.lane[k],op,b.lane[k]);
    return x;
}
static bool reduction_unroll_jam(CG *g,Expr *e,Value lo,Value hi) {
    Expr *b=loop_body(e);
    if (g->fn_unsafe || g->sure || g->fills || g->sim || !eq(lo.type,"usize") || !eq(hi.type,"usize") ||
        !statements(b,3) || part_is(g,e,is_asserted,NULL)) return false;
    Stmt *s=b->stmts[0];
    Expr *inner=statement_at(b,1),*put=statement_at(b,2);
    if (!let_name(s) || !inner || inner->kind!=EXPR_FOR || !assigning(put,TOK_EQ) ||
        (s->let_type && !eq(type(g,s->let_type),"f64"))) return false;
    Expr *it=inner->for_iter?inner->for_iter:inner->lhs,*body=loop_body(inner);
    if (!it || it->kind!=EXPR_RANGE || it->range_inclusive || it->op==TOK_DOTDOTEQ || it->reversed || !statements(body,1)) return false;
    Reduction r={e->for_var,inner->for_var,let_name(s),indexed_by(g,put->lhs,e->for_var),NULL,"true",64};
    Expr *add=statement_at(body,0);
    if (!r.i || !r.j || !r.out || eq(r.i,r.j) || eq(r.i,r.sum) || eq(r.j,r.sum) || eq(r.out,r.i) || eq(r.out,r.sum) ||
        !is_ident_of(g,put->rhs,r.sum) || !assigning(add,TOK_PLUSEQ) || !is_ident_of(g,add->lhs,r.sum)) return false;
    Text from=size_bound(g,it->lhs),to=size_bound(g,it->rhs);
    if (!from || !to || mentions(it,r.sum) || mentions(it,r.i) ||
        (!eq(hint(g,it->lhs),"usize") && !eq(hint(g,it->rhs),"usize"))) return false;
    Expr *seed=s->let_init;
    if (seed->kind==EXPR_UNARY && seed->op==TOK_MINUS) seed=operand(seed);
    if (!seed || seed->kind!=EXPR_FLOAT) return false;
    Rows init=row_value(g,&r,s->let_init,NULL),term=row_value(g,&r,add->rhs,NULL);
    Value src=loop_vec(g,r.input),dst=loop_vec(g,r.out);
    if (!init.pair[0] || !term.pair[0] || !eq(src.type,"Vec<f64>") || !eq(dst.type,src.type)) return false;
    /* The original checked loop handles both guard failures and the last 0..3 rows. */
    line(g,"{"); g->indent++;
    line(g,"size_t cl_ri = %s, cl_rend = %s, cl_rstart = %s, cl_rstop = %s;",lo.code,hi.code,from,to);
    line(g,"if (cl_ri < cl_rend && cl_rstart < cl_rstop && cl_rend <= %s.len && cl_rstop <= %s.len && %s && %s) {",
        dst.code,src.code,apart_vec(g,src,dst),r.guard); g->indent++;
    line(g,"const double *CLACK_RESTRICT cl_rv = (const double *)%s.data;",src.code);
    line(g,"double *CLACK_RESTRICT cl_ro = (double *)%s.data;",dst.code);
    line(g,"for (; cl_rend - cl_ri >= 4; cl_ri += 4) {"); g->indent++;
    for (int packed=1;packed>=0;packed--) {
        line(g,packed?"#if defined(__clang__) || defined(__GNUC__)":"#else");
        if (packed) line(g,"typedef double cl_pair __attribute__((vector_size(16)));");
        int count=packed?2:4;
        for (int k=0;k<count;k++) line(g,"%s cl_rs%d = %s;",packed?"cl_pair":"double",k,packed?init.pair[k]:init.lane[k]);
        line(g,"for (size_t cl_rj = cl_rstart; cl_rj < cl_rstop; ++cl_rj) {"); g->indent++;
        line(g,"double cl_rx = cl_rv[cl_rj];");
        for (int k=0;k<count;k++) line(g,"cl_rs%d += %s;",k,packed?term.pair[k]:term.lane[k]);
        g->indent--; line(g,"}");
        for (int k=0;k<4;k++) line(g,"cl_ro[cl_ri + %d] = cl_rs%d%s;",k,packed?k/2:k,packed?(k%2?"[1]":"[0]"):"");
    }
    line(g,"#endif");
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    range_rounds(g,e,val("usize","cl_ri"),val("usize","cl_rend"),g->tallies);
    g->indent--; line(g,"}");
    return true;
}
static void range_loop(CG *g,Expr *e,Expr *it) {
    struct Fill *fills=g->fills; struct Tally *tallies=g->tallies; struct Sure *sure=NULL;
    bool inclusive=it->range_inclusive || it->op==TOK_DOTDOTEQ;
    Expr *in=g->stay_in; g->stay_in=NULL;
    Value lo=it->lhs?argument(g,it->lhs,NULL):val("i64","0");
    Value hi=argument(g,it->rhs,lo.type);
    Expr *body=loop_body(e);
    bool fit=fits(g,e) && !g->aliased;
    stays_begin(g,in,e->for_var);
    Counted over={.name=e->for_var,.inclusive=inclusive,.beside=!it->reversed && plain_loop(g,e)?body:NULL};
    if (fit && !inclusive) fill_begin(g,e,body,lo.type);
    if (plain_loop(g,e) && quiet(g,body)) find_tallies(g,body,body);
    Text inside=fit && !has_loop(body)?always_inside(g,&over,body,lo,hi,unit(),&sure):NULL;
    size_t before_pass;
    if (!inside && fit && !inclusive && !it->reversed &&
        (TRY_PASS(matmul_unroll_jam,e,lo,hi) || TRY_PASS(reduction_unroll_jam,e,lo,hi) ||
         TRY_PASS(copy_swap_loop,e,lo,hi) || TRY_PASS(lockstep_for,e,lo,hi))) {
        fill_end(g,fills); tallies_end(g,tallies); return;
    }
    if (!inside) range_rounds(g,e,lo,hi,g->tallies);
    else both_ways(g,e,inside,sure,NULL,lo,hi,unit(),tallies);
    fill_end(g,fills);
    tallies_end(g,tallies);
}
/* What a loop over a map goes over: a list with a copy of each key and value, in the order in which they were put in. */
static Value entries(CG *g,Expr *it,Value m) {
    bool changed=lent_mut(it,m);
    m=deref(g,m);
    Text et=elem(g,m.type),s=m.code,i=fresh(g);
    if (changed || starts(et,"&mut ")) { error(g,it->span,"a loop over a map gives copies of its values; to change them go over m.keys() and use m.insert(..) or m[&key] = .."); return tmp(g,"Vec<i64>","clack_vec_new(8)"); }
    Text one=canon(g,fmt(g,"Tuple<String,%s>",et));
    Value out=tmp(g,fmt(g,"Vec<%s>",one),fmt(g,"clack_vec_with_cap(sizeof(%s), %s.len)",storage(g,one),s));
    Text ord=fresh(g),end=fresh(g),ep=fresh(g);
    line(g,"ClackMapEntry **%s = %s.sorted && %s.dirty ? clack_jw_sorted(&%s) : NULL;",ord,s,s,s);
    line(g,"for (size_t %s = 0, %s = %s ? %s.len : %s.used; %s < %s; ++%s) {",i,end,ord,s,s,i,end,i); g->indent++;
    line(g,"ClackMapEntry *%s = %s ? %s[%s] : clack_map_entry(&%s, %s); if (!%s->key.data) continue;",ep,ord,ord,i,s,i,ep);
    Drop *mark=g->drops;
    Text key=duplicate(g,"String",fmt(g,"%s->key",ep)),held=duplicate(g,et,fmt(g,"(*CLACK_MAP_VAL(%s, %s))",ep,storage(g,et)));
    line(g,"((%s *)%s.data)[%s.len] = (%s){ %s, %s }; ++%s.len;",storage(g,one),out.code,out.code,storage(g,one),key,held,out.code);
    leave(g,mark); g->indent--; line(g,"}");
    line(g,"clack_free(%s);",ord);
    return out;
}
/* Whether the text stays as it is while a loop goes over its parts: they are views of it, or nothing in the loop changes it. */
static bool streams(CG *g,Expr *it,Expr *body) {
    if (it->kind!=EXPR_METHOD_CALL || own_method(g,it->method_name,false)) return false;
    if (it->text==TEXT_VIEW) return true;
    Expr *root=start_of(g,it->lhs?it->lhs:it->callee?it->callee:it->rhs); Text name=root?last(path(g,root)):NULL; Value r=name?lookup(g->vars,name):val(NULL,NULL);
    Watch w={name,r.type && *r.type=='&',true};
    return r.code && string(deref(g,r).type) && !changes(g,body,&w,false);
}
/* A loop over the entries of a map, where they are. */
static Text map_round(CG *g,Value v,Text i) {
    Value ord=tmp(g,"Vec<usize>",fmt(g,"clack_map_order(&%s)",v.code));
    Text end=fresh(g),ep=fresh(g);
    line(g,"for (size_t %s = 0, %s = %s.data ? %s.len : %s.used; %s < %s; ++%s) {",i,end,ord.code,ord.code,v.code,i,end,i); g->indent++;
    line(g,"ClackMapEntry *%s = %s.data ? ((ClackMapEntry **)%s.data)[%s] : clack_map_entry(&%s, %s); if (!%s->key.data) continue;",ep,ord.code,ord.code,i,v.code,i,ep);
    return ep;
}
static bool binds_mut(const Pattern *p) {
    if (!p) return false;
    if (p->is_mut) return true;
    for (int i=0;i<p->sub_count;i++) if (binds_mut(p->subpats[i])) return true;
    return false;
}
/* Whether something in the body may change what a name of the pattern stands for. */
static bool changes_bound(CG *g,const Pattern *p,Expr *body) {
    if (!p) return false;
    if (p->name && changes(g,body,&(Watch){p->name,false,false},false)) return true;
    for (int i=0;i<p->sub_count;i++) if (changes_bound(g,p->subpats[i],body)) return true;
    return false;
}
/* The same for every name in it that takes something apart or goes over it: `match v { P { a, .. } => a.push_str(..) }`. What it takes apart is not
 * asked: at worst something is copied that need not be. */
static bool changes_parts(CG *g,Expr *e,Expr *body) {
    if (!e) return false;
    if (e->kind==EXPR_FOR && e->for_var && changes(g,body,&(Watch){e->for_var,false,false},false)) return true;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (changes_parts(g,parts[i],body)) return true;
    for (int i=0;i<e->arg_count;i++) if (changes_parts(g,e->args[i],body)) return true;
    for (int i=0;i<e->field_count;i++) if (changes_parts(g,e->fields[i].value,body)) return true;
    for (int i=0;i<e->arm_count;i++) if (changes_bound(g,e->arms[i].pat,body) || changes_parts(g,e->arms[i].guard,body) || changes_parts(g,e->arms[i].body,body)) return true;
    for (int i=0;i<e->stmt_count;i++) {
        const Stmt *st=e->stmts[i];
        if ((st->let_pat && st->let_pat->kind!=PAT_IDENT && changes_bound(g,st->let_pat,body)) || changes_parts(g,st->let_init,body) || changes_parts(g,st->expr,body)) return true;
    }
    return false;
}
/* Whether the entries of the map can be seen where they are: the loop changes neither the map nor what it is given of it, nor takes that. */
static bool entries_stand(CG *g,Expr *e,Expr *it,Value v) {
    if (!e->for_var || g->whole || g->fn->generic_count || lent_mut(it,v)) return false;
    Expr *body=loop_body(e),*root=start_of(g,it); Value r=root?lookup(g->vars,last(path(g,root))):val(NULL,NULL);
    Watch map={root?last(path(g,root)):NULL,r.type && *r.type=='&',true},one={e->for_var,true,true};
    Text et=elem(g,deref(g,v).type);
    if (!body || has_refs(g,et,0) || one_only(g,et) || changes_parts(g,body,body)) return false;
    if (!v.movable && (!r.code || changes(g,body,&map,false))) return false;
    int from=0;
    Stmt *first=body->stmt_count?body->stmts[0]:NULL;
    if (first && first->let_pat && first->let_init && first->let_init->kind==EXPR_IDENT && eq(last(path(g,first->let_init)),e->for_var)) {  /* `for (k, v) in &m` */
        if (binds_mut(first->let_pat)) return false;
        from=1;
    }
    for (int i=from;i<body->stmt_count;i++) if (changes(g,body->stmts[i]->let_init,&one,true) || changes(g,body->stmts[i]->expr,&one,true)) return false;
    return !changes(g,body->tail_expr,&one,true);
}
/* A chain of inclusive prefix reversals, each indexed by the new head.
 * A small vector whose elements are all valid indices stays that way after
 * any number of reversals. Pack it once, and write back every element before
 * resuming the ordinary loop (including before a possible counter panic). */
static bool packed_reversals(CG *g,Expr *e) {
    if (e->kind!=EXPR_WHILE || !fits(g,e) || g->fn_unsafe || g->aliased || g->sure || g->fills ||
        g->tallies || g->sim || e->label || part_is(g,e,is_asserted,NULL)) return false;
    Expr *c=e->cond?e->cond:e->lhs,*b=loop_body(e);
    if (!c || c->kind!=EXPR_BINARY || c->op!=TOK_NEQ || !small_int(c->rhs,0) || !statements(b,6)) return false;
    Text k=plain_name(g,c->lhs),index=let_name(b->stmts[0]),lo=let_name(b->stmts[1]),hi=let_name(b->stmts[2]);
    Expr *cast=b->stmts[0]->let_init,*w=statement_at(b,3),*inc=statement_at(b,4),*next=statement_at(b,5);
    if (!k || !index || !lo || !hi || cast->kind!=EXPR_CAST || !eq(type(g,cast->cast_type),"usize") ||
        !is_ident_of(g,operand(cast),k) || !small_int(b->stmts[1]->let_init,0) ||
        !is_ident_of(g,b->stmts[2]->let_init,index) || !w || w->kind!=EXPR_WHILE || !inc ||
        !assigning(next,TOK_EQ) || !is_ident_of(g,next->lhs,k) || !next->rhs || next->rhs->kind!=EXPR_INDEX ||
        !small_int(next->rhs->rhs,0)) return false;
    Text count=plain_name(g,inc->lhs),vec=plain_name(g,next->rhs->lhs);
    if (!count || !vec || !is_inc1(g,inc,count)) return false;
    Expr *test=w->cond?w->cond:w->lhs,*swap=loop_body(w);
    if (!test || test->kind!=EXPR_BINARY || test->op!=TOK_LT || !is_ident_of(g,test->lhs,lo) ||
        !is_ident_of(g,test->rhs,hi) || !statements(swap,5)) return false;
    Text tmp=let_name(swap->stmts[0]);
    Text names[]={k,index,lo,hi,count,vec,tmp};
    for (int a=0;a<7;a++) for (int j=0;j<a;j++) if (eq(names[a],names[j])) return false;
    Expr *left=statement_at(swap,1),*right=statement_at(swap,2),*dec=statement_at(swap,4);
    if (!tmp || !eq(indexed_by(g,swap->stmts[0]->let_init,lo),vec) ||
        !assigning(left,TOK_EQ) || !eq(indexed_by(g,left->lhs,lo),vec) || !eq(indexed_by(g,left->rhs,hi),vec) ||
        !assigning(right,TOK_EQ) || !eq(indexed_by(g,right->lhs,hi),vec) || !is_ident_of(g,right->rhs,tmp) ||
        !is_inc1(g,statement_at(swap,3),lo) || !assigning(dec,TOK_MINUSEQ) ||
        !is_ident_of(g,dec->lhs,hi) || !small_int(dec->rhs,1)) return false;
    Value v=loop_vec(g,vec),head=lookup(g->vars,k),n=lookup(g->vars,count);
    if (!eq(v.type,"Vec<i64>") || !eq(head.type,"i64") || !eq(n.type,"i64") || head.given || n.given) return false;
    for (int j=0;j<3;j++) if (b->stmts[j]->let_type && !eq(type(g,b->stmts[j]->let_type),"usize")) return false;
    if (swap->stmts[0]->let_type && !eq(type(g,swap->stmts[0]->let_type),"i64")) return false;
    line(g,"#if defined(__aarch64__) && defined(__ARM_NEON) && !defined(__AARCH64EB__) && (defined(__clang__) || defined(__GNUC__))");
    line(g,"if (%s != 0 && %s.len <= 16 && (uint64_t)%s < %s.len && %s == ((int64_t *)%s.data)[0]) {",
        head.code,v.code,head.code,v.code,head.code,v.code); g->indent++;
    line(g,"typedef uint8_t cl_bytes __attribute__((vector_size(16)));");
    line(g,"const cl_bytes cl_lanes = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};");
    line(g,"int64_t *cl_vec = (int64_t *)%s.data;",v.code);
    line(g,"uint8_t cl_buf[16] = {0}; bool cl_valid = true;");
    line(g,"for (size_t cl_i = 0; cl_i < %s.len; ++cl_i) {",v.code); g->indent++;
    line(g,"cl_valid &= (uint64_t)cl_vec[cl_i] < %s.len;",v.code);
    line(g,"cl_buf[cl_i] = (uint8_t)cl_vec[cl_i];");
    g->indent--; line(g,"}");
    line(g,"if (cl_valid) {"); g->indent++;
    line(g,"cl_bytes cl_perm; memcpy(&cl_perm, cl_buf, 16);");
    line(g,"while (%s && %s < INT64_MAX) {",head.code,n.code); g->indent++;
    /* For j > head the byte subtraction wraps to 241..255. TBX leaves
     * these lanes alone, and takes all others from lane head-j. */
    line(g,"cl_bytes cl_flip = cl_perm[0] - cl_lanes;");
    line(g,"__asm__(\"tbx %%0.16b, {%%0.16b}, %%1.16b\" : \"+w\"(cl_perm) : \"w\"(cl_flip));");
    line(g,"++%s; %s = cl_perm[0];",n.code,head.code);
    g->indent--; line(g,"}");
    line(g,"memcpy(cl_buf, &cl_perm, 16);");
    line(g,"for (size_t cl_i = 0; cl_i < %s.len; ++cl_i) cl_vec[cl_i] = cl_buf[cl_i];",v.code);
    g->indent--; line(g,"}");
    g->indent--; line(g,"}");
    line(g,"#endif");
    return true;
}
static Value any_loop(CG *g,Expr *e) {
    Binding *scope=g->vars; bool dead=g->dead;
    Drop *outer=g->loop_mark,*mark=g->drops; Value rest=unit();
    Expr *it=e->for_iter?e->for_iter:e->kind==EXPR_FOR?e->lhs:NULL;
    struct Tally *tallies=g->tallies; bool narrow=false;
    if (e->kind==EXPR_FOR && it && it->kind==EXPR_RANGE) range_loop(g,e,it);
    else if (!while_loop(g,e)) {
        if (e->kind==EXPR_FOR && it) {
            Watch kept={e->for_var,false,true},set={e->for_var,false,false};
            bool parts=list_of_parts(g,it) && e->for_var && !changes(g,loop_body(e),&kept,false) && !changes(g,loop_body(e),&set,false);
            if (parts) it->packed=true;
            it->streamed=streams(g,it,loop_body(e)); g->cut=NULL;
            Expr *in=g->stay_in; g->stay_in=NULL;
            Value v=eval(g,it,NULL); Text cut=g->cut; g->cut=NULL;
            if (still(g,it) || !strstr(v.code?v.code:"(","clack_user")) stays_begin(g,in,e->for_var);  /* now that it has been worked out: it may have changed them */
            if (cut) {
                Text at=fresh(g); Watch changed={e->for_var,false,false};
                line(g,"for (ClackString %s; clack_cut_next(&%s, &%s);) {",at,cut,at); g->indent++;
                g->loop_mark=g->drops;
                Value one=val("String",at);
                bool stands=e->for_var && !g->whole && !g->fn->generic_count && !changes(g,loop_body(e),&changed,false);
                if (e->window) { bool through=g->window; g->window=true; let_part(g,e->for_var,one); g->window=through; }
                else name_it(g,e->for_var,one,stands);
                rounds(g,e,scope,dead); g->loop_mark=outer; leave(g,mark); return unit();
            }
            bool lends=e->by_ref && it->full && it->full->kind==TY_REF && !it->full->is_mut && !v.given;
            if (lends && generic(deref(g,v).type,"Map")) {  /* `&` to each key and its value, where they are */
                if (*v.type=='&') v=pointed(g,v); else if (v.movable || !strpbrk(v.code,"(")) v=deref(g,v); else v=val(v.type,fmt(g,"(*%s)",local_at(g,v)));
                Text et=elem(g,v.type),i=fresh(g),one=canon(g,fmt(g,"Tuple<&String,&%s>",et)),ep=map_round(g,v,i);
                g->loop_mark=g->drops;
                let_var(g,e->for_var,val(one,fmt(g,"((%s){ &%s->key, CLACK_MAP_VAL(%s, %s) })",storage(g,one),ep,ep,storage(g,et))));
                rounds(g,e,scope,dead); g->loop_mark=outer; leave(g,mark); return unit();
            }
            if ((lends || (e->each_lent && !v.movable && *elem(g,deref(g,v).type)=='&')) && is_arr(deref(g,v).type)) {
                if (*v.type=='&') v=pointed(g,v); else if (strpbrk(v.code,"(*[")) v=val(v.type,fmt(g,"(*%s)",local_at(g,v)));
                Text et=arg(g,v.type,0),i=fresh(g); int64_t alen=arr_len(g,v.type);
                line(g,"for (size_t %s = 0; %s < (size_t)%lld; ++%s) {",i,i,(long long)alen,i); g->indent++;
                g->loop_mark=g->drops;
                Value one=val(fmt(g,"&%s",et),fmt(g,"&((%s).data[%s])",v.code,i)); one.looked=true;
                let_var(g,e->for_var,one);
                rounds(g,e,scope,dead); g->loop_mark=outer; leave(g,mark); return unit();
            }
            if ((lends || (e->each_lent && !v.movable && *elem(g,deref(g,v).type)=='&')) && generic(deref(g,v).type,"Vec")) {  /* `&` to each element */
                if (*v.type=='&') v=pointed(g,v); else if (strpbrk(v.code,"(*[")) v=val(v.type,fmt(g,"(*%s)",local_at(g,v)));
                Text et=elem(g,v.type),i=fresh(g);
                line(g,"for (size_t %s = 0; %s < %s.len; ++%s) {",i,i,v.code,i); g->indent++;
                g->loop_mark=g->drops;
                Value one=val(fmt(g,"&%s",et),fmt(g,"&((%s *)%s.data)[%s]",storage(g,et),v.code,i)); one.looked=true;
                let_var(g,e->for_var,one);
                rounds(g,e,scope,dead); g->loop_mark=outer; leave(g,mark); return unit();
            }
            if (generic(deref(g,v).type,"Map") && entries_stand(g,e,it,v)) {  /* the same, and nothing in the loop needs a copy of its own */
                Value dm=deref(g,v);
                if (v.movable && !in_reach(dm)) dm=tmp(g,dm.type,dm.code);
                v=val(dm.type,fmt(g,"(*%s)",local_at(g,dm)));
                Text et=elem(g,v.type),i=fresh(g),one=canon(g,fmt(g,"Tuple<String,%s>",et));
                Text ep=map_round(g,v,i);
                g->loop_mark=g->drops;
                name_it(g,e->for_var,val(one,fmt(g,"((%s){ %s->key, *CLACK_MAP_VAL(%s, %s) })",storage(g,one),ep,ep,storage(g,et))),true);
                rounds(g,e,scope,dead); g->loop_mark=outer; leave(g,mark); return unit();
            }
            if (generic(deref(g,v).type,"Map")) v=entries(g,it,v);
            if (is_arr(deref(g,v).type) && lent_mut(it,v)) {
                v=pointed(g,v);
                Text et=arg(g,v.type,0),i=fresh(g); int64_t alen=arr_len(g,v.type);
                line(g,"for (size_t %s = 0; %s < (size_t)%lld; ++%s) {",i,i,(long long)alen,i); g->indent++;
                g->loop_mark=g->drops;
                let_var(g,e->for_var,val(fmt(g,"&%s",et),fmt(g,"&((%s).data[%s])",v.code,i)));
            } else if (generic(deref(g,v).type,"Vec") && lent_mut(it,v)) {   /* the elements themselves, not copies of them */
                v=pointed(g,v);
                Text et=elem(g,v.type),i=fresh(g);
                line(g,"for (size_t %s = 0; %s < %s.len; ++%s) {",i,i,v.code,i); g->indent++;
                g->loop_mark=g->drops;
                let_var(g,e->for_var,val(fmt(g,"&%s",et),fmt(g,"&((%s *)%s.data)[%s]",storage(g,et),v.code,i)));
            } else {
                bool lent=*v.type=='&';
                if (e->window && it->claimed && !views_another(g,v)) claimed(g,it,v);
                v=deref(g,v);
                if (result(v.type) || option(v.type)) v=given(g,v,it,NULL);
                Expr *over=e->then_branch?e->then_branch:e->rhs?e->rhs:e->tail_expr,*root=start_of(g,it);
                bool taken_=v.movable || it->kind!=EXPR_METHOD_CALL || eq(it->method_name,"into_iter");
                if (taken_ && !lent && !v.fixed && !v.seen && in_reach(v) && end_seen(g,v.type)) {
                    bool passing=false; for (Drop *d=g->drops;d && !passing;d=d->next) passing=d->tmp && !d->label && eq(d->value.code,v.code);
                    v.movable=true; if (!passing) rest=v;
                }
                bool own=v.movable,in_place=false;
                if (e->window && !own && !v.fixed) { unsigned char seen=v.seen; v=val(v.type,fmt(g,"(*%s)",local_at(g,v))); v.seen=seen; }
                else if (!own && !v.fixed && managed(g,v.type)) {  /* gone through where it is, if nothing in the loop changes it; the borrow checker sees to that, too */
                    Value r=root?lookup(g->vars,last(path(g,root))):val(NULL,NULL);
                    Watch w={root?last(path(g,root)):NULL,r.type && *r.type=='&',true};
                    in_place=v.seen || (r.code && !changes(g,over,&w,false)) || one_only(g,v.type);  /* `for k in cell.borrow().iter()`: a copy of an Rc or the like would be another one */
                    if (in_place) { unsigned char seen=v.seen; v=val(v.type,fmt(g,"(*%s)",local_at(g,v))); v.seen=seen; }
                    else v=copy(g,v);
                }
                bool arr=is_arr(v.type);
                Text et=string(v.type)?"u8":elem(g,v.type),i=fresh(g);
                Text vlen=arr?fmt(g,"((size_t)%lld)",(long long)arr_len(g,v.type)):fmt(g,"%s.len",v.code);
                if (byte_wide(et) && plain_loop(g,e) && quiet(g,loop_body(e))) find_tallies(g,loop_body(e),loop_body(e));
                narrow=narrow_begin(g,tallies,"size_t",i,"0",vlen);
                if (!narrow) line(g,"for (size_t %s = 0; %s < %s; ++%s) {",i,i,vlen,i);
                g->indent++;
                g->loop_mark=g->drops;
                Value one=val(et,arr?fmt(g,"(%s).data[%s]",v.code,i):fmt(g,"((%s *)%s.data)[%s]",storage(g,et),v.code,i));
                Watch changed={e->for_var,false,false},taken={e->for_var,false,true};
                bool stands=e->for_var && !g->whole && managed(g,et) && !g->fn->generic_count && !has_refs(g,et,0) && !changes(g,over,&changed,false);
                if (own && managed(g,et) && !g->whole && (!stands || end_seen(g,et) || changes(g,over,&taken,false))) { one.movable=true; stands=false; }
                if (e->window && !own && !v.fixed) { bool through=g->window; g->window=true; let_part(g,e->for_var,one); g->window=through; }
                else name_it(g,e->for_var,one,stands);
            }
        } else {
            size_t before_pass;
            (void)TRY_PASS(packed_reversals,e);
            line(g,"for (;;) {"); g->indent++;
            g->loop_mark=g->drops;
            assertion(g,e->invariant_expr,MIR_INVARIANT,"invariant");
            if (e->kind==EXPR_WHILE) {
                g->simple=g->stays && counts_only(e->cond?e->cond:e->lhs);
                Value c=reading(g,e->cond?e->cond:e->lhs,"bool",true); g->simple=false;
                if (g->drops!=g->loop_mark) { c=local(g,"bool",c.code); leave(g,g->loop_mark); }
                line(g,"if (!%s) break;",*c.code=='('?c.code:fmt(g,"(%s)",c.code));
            }
        }
        rounds(g,e,scope,dead);
        if (narrow) narrow_end(g,tallies);
        tallies_end(g,tallies);
    }
    g->loop_mark=outer;
    leave(g,mark);
    if (!empty(rest.type) && !g->dead) { drop(g,rest); zero(g,rest); }  /* the loop took the list: what it did not come to ends with it */
    return unit();
}
static Value loop_of(CG *g,Expr *e) {
    struct Stay *was=g->stays; struct Read *reads=g->reads; bool simple=g->simple,aliased=g->aliased; Expr *around=g->stay_in;
    Expr in={.kind=EXPR_BINARY,.lhs=e->kind==EXPR_WHILE?(e->cond?e->cond:e->lhs):NULL,.rhs=loop_body(e)};
    g->reads=NULL; g->simple=false;
    g->aliased=fits(g,e) && by_other_names(g,&in,e->kind==EXPR_FOR?e->for_var:NULL);
    g->stay_in=fits(g,e) && !has_loop(&in)?&in:NULL;
    bool scoped=g->stay_in && !g->aliased;
    Text saved_zslot=g->zero_slot; g->zero_slot=NULL;
    if (scoped && e->kind==EXPR_WHILE) {
        Text zvar=fresh(g); line(g,"size_t %s = 0; (void)%s;",zvar,zvar);
        g->zero_slot=zvar;
    }
    if (scoped) { line(g,"{"); g->indent++; }
    if (e->kind!=EXPR_FOR) { stays_begin(g,g->stay_in,NULL); g->stay_in=NULL; }
    Value x=any_loop(g,e);
    if (scoped) { g->indent--; line(g,"}"); }
    g->zero_slot=saved_zslot;
    g->stays=was; g->reads=reads; g->simple=simple; g->aliased=aliased; g->stay_in=around;
    return x;
}
/* Whether a part of the type is not known. */
static bool gaps(Text t) {
    if (t && strstr(t,"i64$")) return true;
    for (Text at=t;at && (at=strchr(at,'_'));at++)
        if ((at==t || !(isalnum((unsigned char)at[-1]) || at[-1]=='_')) && !(isalnum((unsigned char)at[1]) || at[1]=='_')) return true;
    return !known(t);
}
/* What two places say of one type: `Result<i64,_>` and `Result<_,String>`. */
static Text both(CG *g,Text a,Text b) {
    if (!gaps(a) || !known(b)) return a;
    if (!known(a) || (open_itself(a) && !open_itself(b))) return b;
    size_t n=strcspn(a,"<");
    if (a[n]!='<' || n!=strcspn(b,"<") || strncmp(a,b,n)) return a;
    Text args="";
    for (int i=0;arg(g,a,i);i++) { if (!arg(g,b,i)) return a; args=join_arg(g,args,both(g,arg(g,a,i),arg(g,b,i))); }
    return canon(g,fmt(g,"%.*s<%s>",(int)n,a,args));
}
/* A loop is written into a text of its own: what `break` gives it needs a variable before it, whose type the first `break` tells. */
static Value loop(CG *g,Expr *e,Text want) {
    Text said=hint(g,e);  /* the type checker leaves out what it does not know, as in `&_` and `tuple` */
    if (eq(want,"&_")) want=NULL;  /* what `break` gives tells */
    if (e->gives) want=e->gives;
    else if (!known(want) || empty(want)) want=known(said) && !e->refs && !strpbrk(said,"&_[") && !eq(said,"tuple")?opened(g,said,e,false):NULL;
    struct Jump here={.of=e,.up=g->jumps,.vars=g->vars,.born=g->births,.want=e->exit_count?want:NULL};
    StrBuf body={0},*prev=g->out;
    g->jumps=&here; g->out=&body;
    loop_of(g,e);
    g->jumps=here.up; g->out=prev;
    if (here.result.type) here.result.type=settled(g,here.result.type);
    if (here.result.type) line(g,"%s %s = {0};",ctype(g,here.result.type),here.result.code);
    if (body.data) sb_push_str(prev,body.data);
    sb_free(&body);
    if (here.out) line(g,"%s: ;",here.out);
    if (e->kind==EXPR_LOOP && !here.left) g->dead=true;  /* nothing comes after it */
    if (!here.result.type) return unit();
    if (here.bare) error(g,here.bare->span,"this `break` gives no value, and another one of the loop does");
    Value out=here.result; lent_by(g,out.code); lends_done(g,out.code);
    out.movable=managed(g,out.type); out=track(g,out);
    if (out.movable) g->drops->tmp=true;
    return out;
}
static void do_return(CG *g,Value x) {
    if (g->probing) g->probed=both(g,g->probed,x.type);
    lends_end(g,g->return_vars,g->return_born,x.type,g->fn->span,true); lent_to(g,g->in_here?g->result_name:NULL);
    if (!g->in_here && !g->probing) stays_here(g,x,g->fn->body);
    if (!empty(g->ret) && !eq(g->ret,"!") && !empty(x.type)) line(g,"%s = %s;",g->result_name,transfer(g,x).code);
    else discard(g,x);
    if (g->drops!=g->return_mark) { line(g,"%s = true;",g->leaving); g->unwinds=true; }
    line(g,"goto %s;",next_out(g,g->drops));
    g->has_return=true; g->dead=true;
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
    if (is_found(g,sub)) context="Option<usize>";  /* not the position, or -1 */
    struct Lend *from=g->lends_from; g->lends_from=g->lends;
    Value x=expr(g,sub,context);
    if (!result(x.type) && !option(x.type)) { g->lends_from=from; return x; }
    bool opt=option(x.type);
    line(g,"if (!%s.%s) {",x.code,opt?"is_some":"is_ok"); g->indent++;
    Drop *mark=g->drops; bool dead=g->dead;
    if (g->probing && !opt) g->probed=both(g,g->probed,fmt(g,"Result<_,%s>",arg(g,x.type,1)));
    if (result(g->ret) || option(g->ret)) {
        Value fail=tmp(g,g->ret,NULL);
        if (result(g->ret)) {
            if (!opt) {
                Value why=val(arg(g,x.type,1),fmt(g,"%s.err",x.code)); Text as=arg(g,g->ret,1);
                if (!open_itself(why.type) && !holds_all(as,why.type)) error(g,e->span,fmt(g,"type mismatch: expected %s, found %s",as,why.type));
                why=adapt(g,why,as,e);
                why.movable=x.movable && managed(g,why.type);
                line(g,"%s.err = %s;",fail.code,transfer(g,why).code);
            }
            else if (string(arg(g,g->ret,1))) line(g,"%s.err = CLACK_STR(\"expected Some\", 13);",fail.code);
        }
        do_return(g,fail);
    } else if (!opt) refused(g,x,e,false,NULL,NULL,"CLACK_ON_TRY");  /* says what the error is */
    else line(g,"clack_panic(\"propagation outside Option or Result\", %s);",loc(g,e));
    leave(g,mark); g->dead=dead; g->lends_from=from;
    g->indent--; line(g,"}");
    Text t=arg(g,x.type,0);
    Value payload=empty(t)?unit():owned_by(x,val(t,fmt(g,"%s.%s",x.code,opt?"val":"ok")));
    payload.movable=x.movable && managed(g,t);
    if (!payload.movable && !x.given && in_reach(x) && one_only(g,t)) { Value out=tmp(g,t,payload.code); zero(g,payload); return out; }  /* as in unwrapped() */
    return payload;
}
/* `&v[a..b]`: a header of its own for what stays where it is. */
static Value cut_out(CG *g,Expr *e) {
    Expr *on=e->callee?e->callee:e->lhs;
    Value l=expr(g,on,NULL); if (l.movable) g->lent_tmp=true;
    bool ref=l.type && *l.type=='&'; l=deref(g,l);
    bool arr=is_arr(l.type);
    if (!arr && !generic(l.type,"Vec")) { error(g,e->span,fmt(g,"`[a..b]` is a part of a list or a text, not of %s",l.type)); return l; }
    if (!ref && strstr(l.code,"cl_t")) g->lent_tmp=true;
    Text et=elem(g,l.type),ct=storage(g,et),s=l.code;
    Text llen=arr?fmt(g,"((size_t)%lld)",(long long)arr_len(g,l.type)):fmt(g,"%s.len",s);
    Text from=local(g,"usize",e->arg_count?reading(g,e->args[0],"usize",true).code:"0").code,to=local(g,"usize",e->arg_count>1?reading(g,e->args[1],"usize",true).code:llen).code;
    line(g,"clack_assert_cond(%s <= %s && %s <= %s, \"slice out of bounds\", %s);",from,to,to,llen,loc(g,e));
    lends(g,on,true);
    Text dptr=arr?fmt(g,"((%s).data + %s)",s,from):fmt(g,"((%s *)%s.data + %s)",ct,s,from);
    Value v=local(g,fmt(g,"&[%s]",et),fmt(g,"{ (uint8_t *)%s, %s - %s, 0, sizeof(%s) }",dptr,to,from,ct));
    v.seen=l.seen; return v;
}
static Value unary(CG *g,Expr *e,Text want) {
    Expr *sub=operand(e);
    if (e->op==TOK_MINUS && sub && sub->kind==EXPR_INT && sub->int_val==INT64_MIN) return val("i64","INT64_MIN");
    if (e->op==TOK_OLD) {
        Binding *save_vars=g->vars; g->vars=g->old;
        Value a=expr(g,sub,want); g->vars=save_vars;
        return a;
    }
    if (e->op==TOK_AMP && (!e->is_mut_ref || a_slice(want)) && clack_empty_list(sub)) {
        if (a_slice(want) && known(arg(g,want,0)) && !unsaid(want)) return default_of(g,e,want);
        Text t=want && *want=='&' && generic(want+1,"Vec") && known(arg(g,want+1,0))?want:NULL;
        if (!t) { Value a=expr(g,sub,NULL); t=fmt(g,"&%s",a.type); }
        return val(t,no_list(g,t+1));
    }
    if (e->op==TOK_AMP && !e->is_mut_ref && sub && (sub->kind!=EXPR_STR || (want && *want=='&')) && lent_for_good(g,sub)) {
        Text t=want && *want=='&' && known(want+1) && !unsaid(want+1) && !strchr(want,'$')?behind_type(g,want):type_of(g,sub);
        if (is_arr(t)) {
            Text kname=NULL;
            if (sub->kind==EXPR_IDENT || sub->kind==EXPR_PATH) {
                Item *c=find(g->p->all_consts,g->p->const_count,last(path(g,sub)));
                if (c && !c->is_mut_static && c->init_expr) kname=const_arr_lasting(g,c->init_expr,t,c);
            } else kname=const_arr_lasting(g,sub,t,NULL);
            if (kname) return val(fmt(g,"&%s",t),fmt(g,"((%s *)(uintptr_t)&%s)",storage(g,t),kname));
        }
        if (known(t) && !empty(t)) return val(fmt(g,"&%s",t),fmt(g,"(&%s)",lasting(g,sub,t,NULL)));
    }
    if (e->op==TOK_AMP && (!e->is_mut_ref || e->in_place) && sub && sub->lent_cut) return cut_out(g,sub);
    if (e->op==TOK_AMP && sub && sub->kind==EXPR_CALL && eq(last(path(g,sub->callee?sub->callee:sub->lhs)),"raw_list__")) {  /* what C has, and no copy of it */
        Value a=expr(g,sub,NULL); g->lent_tmp=true; return val(fmt(g,"&%s",a.type),fmt(g,"&(%s)",a.code));
    }
    if (e->in_place) { error(g,e->span,"`&mut x[a..b]` is a part of a list; of a text there is none that can be changed"); return unit(); }
    bool plain=e->op==TOK_AMP && !e->is_mut_ref && clack_constant(sub);  /* `&5` where a `&u8` is wanted is a u8 */
    if (a_slice(want) && e->op==TOK_AMP) want=fmt(g,"&%s",behind_type(g,want));
    Text sub_want=plain && want && *want=='&' && want[1]!='&' && !open_itself(want+1) && known(want+1)?want+1:e->op==TOK_AMP?plain && number_type(sub->resolved_type)?sub->resolved_type:NULL:want;
    if (e->op==TOK_AMP && sub && (sub->kind==EXPR_ARRAY_LIT || sub->kind==EXPR_ARRAY_REPEAT) && want && list_pointer(want)) {
        Text et=arg(g,want+1,0); int64_t alen=array_lit_len(g,sub,NULL,made(g,sub));
        if (stack_array_ok(g,et,alen)) sub_want=fmt(g,"Arr<%s,%lld>",et,(long long)alen);
    }
    Value a=expr(g,sub,sub_want);
    if (e->op==TOK_AMP && a.one) error(g,e->span,"the pointer in a Box or an Arc is no list that can be lent");  /* a fault of the compiler: what is lent is the one, or the value in it */
    if (e->op==TOK_AMP) {
        if (e->is_mut_ref && bytes_of(sub) && !a.movable) a=copy(g,a);
        if (string(a.type) && !e->is_mut_ref && !(want && *want=='&') && !a_place(sub)) return a;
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
        } else {
            a.given=false;
            if (e->is_mut_ref && number_text(a.code)) a=copy(g,a);  /* a new one each time */
            else if (clack_constant(sub) && !stays(a)) error(g,e->span,"a reference to this constant is not supported; give it a name with `let` first");  /* the borrow checker takes it to be there for good */
            if (strstr(a.code,"cl_t")) g->lent_tmp=true; g->written=true; a=adapt(g,a,fmt(g,"&%s",a.type),sub); g->written=false; }
        if (!e->is_mut_ref && want && want[0]=='&' && want[1]=='&' && a.type && *a.type=='&' && a.type[1]!='&' && said_ref(sub) && eq(canon(g,want+1),canon(g,a.type))) {  /* `&name` of a name that is a `&` in Rust and the thing itself here */
            a=val(fmt(g,"&%s",a.type),fmt(g,"&(%s)",lasting_ref(g,a.type,a.code)));
        }
        a.given=given; a.looked=e->op==TOK_AMP && !e->is_mut_ref;
        return a;
    }
    if (e->op==TOK_STAR) {  /* one level: `*q` of a `&mut &mut T` is the `&mut T` */
        if (!a.type || *a.type!='&') return a;
        Value x=behind(g,a); x.given=a.given; x.seen=a.seen; x.param=a.param;
        return x;
    }
    if (e->op==TOK_MINUS || e->op==TOK_BANG || e->op==TOK_TILDE) a=deref(g,a);
    if (e->op==TOK_MINUS) {
        if (floating(a.type)) return val(a.type,fmt(g,"(-%s)",a.code));
        if (eq(a.type,"i64")) {
            if (safe(g,e,MIR_UNOP)) return val(a.type,fmt(g,"(-(%s))",a.code));
            return tmp(g,a.type,fmt(g,"clack_neg_i64(%s, %s)",a.code,loc(g,e)));
        }
        long bits=integer(a.type) && !uns(a.type)?strtol(a.type+1,NULL,10):-1;
        if (sub && sub->kind==EXPR_INT && bits>=0 && bits<=64 && sub->int_val>=0 && (!bits || bits==64 || sub->int_val<=INT64_C(1)<<(bits-1)))
            return val(a.type,fmt(g,"(-%lld)",(long long)sub->int_val));
        return binary(g,e,TOK_MINUS,val(a.type,"0"),a,false);
    }
    if (e->op==TOK_BANG && eq(a.type,"bool")) return val("bool",fmt(g,"(!%s)",a.code));
    if ((e->op==TOK_TILDE || e->op==TOK_BANG) && !integer(a.type)) { error(g,e->span,fmt(g,"`%s` is for whole numbers%s, and this is %s",e->op==TOK_BANG?"!":"~",e->op==TOK_BANG?" and bool":"",a.type)); return a; }
    if (e->op==TOK_TILDE || e->op==TOK_BANG) return val(a.type,fmt(g,"((%s)~(%s))",ctype(g,a.type),a.code));
    return a;
}
/* In order, equal ones as they stood: runs of 1, 2, 4 .. are merged. The left run steps aside, and two that are in order already stay as they are. */
static Value sorted(CG *g,Expr *e) {
    Value v=pointed(g,expr(g,e->lhs,NULL)); Text et=elem(g,v.type),ct=storage(g,et),l=v.code;
    bool arr=is_arr(v.type);
    if (!arr && !generic(v.type,"Vec")) { error(g,e->span,fmt(g,"%s cannot be sorted",v.type)); return unit(); }
    Text d=fresh(g),n=fresh(g),t=fresh(g),w=fresh(g),lo=fresh(g),m=fresh(g),hi=fresh(g),i=fresh(g),j=fresh(g),k=fresh(g),in=fresh(g);
    if (arr) line(g,"%s *%s = (%s).data; size_t %s = (size_t)%lld;",ct,d,l,n,(long long)arr_len(g,v.type));
    else line(g,"%s *%s = (%s *)%s.data; size_t %s = %s.len;",ct,d,ct,l,n,l);
    line(g,"%s *%s = %s > 1 ? clack_alloc((%s / 2 + 1) * 2 * sizeof(%s)) : NULL;",ct,t,n,n,ct);
    if (g->tasks) line(g,"++clack_half_done;");
    line(g,"for (size_t %s = 1; %s < %s; %s *= 2) for (size_t %s = 0; %s + %s < %s; %s += 2 * %s) {",w,w,n,w,lo,lo,w,n,lo,w); g->indent++;
    line(g,"size_t %s = %s + %s, %s = %s - %s > %s ? %s + %s : %s, %s = 0, %s = %s, %s = %s; bool %s = false;",m,lo,w,hi,n,m,w,m,w,n,i,j,m,k,lo,in);
    line(g,"while (%s < %s && %s < %s) {",i,w,j,hi); g->indent++;
    Binding *scope=g->vars; Drop *mark=g->drops,*loop=g->loop_mark; g->loop_mark=mark; bool dead=g->dead;
    let_var(g,e->arms[0].pat->name,val(fmt(g,"&%s",et),fmt(g,"%s ? &%s[%s] : &%s[%s - 1]",in,t,i,d,m)));
    let_var(g,e->arms[1].pat->name,val(fmt(g,"&%s",et),fmt(g,"&%s[%s]",d,j)));
    g->loops++; Text behind=local(g,"bool",eval(g,e->rhs,"bool").code).code; g->loops--;
    leave(g,mark); g->loop_mark=loop; names_end(g,scope); g->dead=dead;
    line(g,"if (!%s) {",in); g->indent++;
    line(g,"if (!%s) break;",behind); line(g,"memcpy(%s, %s + %s, %s * sizeof(%s)); %s = true;",t,d,lo,w,ct,in); g->indent--;
    line(g,"} else if (%s) %s[%s++] = %s[%s++];",behind,d,k,d,j); line(g,"else %s[%s++] = %s[%s++];",d,k,t,i);
    g->indent--; line(g,"}");
    line(g,"if (%s && %s < %s) memcpy(%s + %s, %s + %s, (%s - %s) * sizeof(%s));",in,i,w,d,k,t,i,w,i,ct);
    g->indent--; line(g,"}");
    if (g->tasks) line(g,"--clack_half_done;");
    line(g,"clack_free(%s);",t);
    return unit();
}
static Value expr_here(CG *g,Expr *e,Text want) {
    if (!e) return unit();
    Text h=hint(g,e);
    if (open_itself(want) && (e->kind==EXPR_BINARY || e->kind==EXPR_UNARY)) want=NULL;  /* it was checked as what the type checker took it for */
    switch (e->kind) {
    case EXPR_INT: case EXPR_CHAR: {
        if (open_itself(want) && e->int_val>127) want=NULL;  /* a small number fits every type it may turn out to be, this one is an i64 */
        Text t=e->kind==EXPR_CHAR?"char":(e->num_suffix && integer(e->num_suffix))?e->num_suffix:integer(want)?want:integer(h)?h:"i64";
        if (t==want && open_itself(t)) { Open *o=open_number(g,(int)strtol(t+4,NULL,10)); if (o) o->otherwise=e->kind==EXPR_CHAR?"char":"i64"; }  /* where nothing else tells, it is what a number is */
        if (e->int_val<0 && !uns(t) && !wide(t) && !g->minus) error(g,e->span,fmt(g,"this number does not fit into %s; write `: u64` or end it with `u64`",t));
        return val(t,literal(g,e->int_val,t));
    }
    case EXPR_FLOAT: {
        Text t=(e->num_suffix && eq(e->num_suffix,"f32")) || eq(want,"f32") || eq(h,"f32")?"f32":"f64";
        double v=e->float_val;
        return val(t,isnan(v)?"NAN":isinf(v)?(v<0?"(-INFINITY)":"INFINITY"):fmt(g,"%a%s",v,eq(t,"f32")?"f":""));
    }
    case EXPR_BOOL:return val("bool",e->bool_val?"true":"false");
    case EXPR_STR:
        return fixed(g,e->str_val?e->str_val:"",e->str_len?e->str_len:e->str_val?strlen(e->str_val):0);
    case EXPR_IDENT: {
        Value x=named(g,e,want);
        if (g->lends && x.code) lent_by(g,x.code);
        if (!x.movable && !x.seen && managed(g,x.type) && moved(g,e)) x.movable=true;
        return x;
    }
    case EXPR_PATH:case EXPR_CALL:case EXPR_STRUCT_LIT:return named(g,e,want);
    case EXPR_MACRO_CALL:return macro_call(g,e,want);
    case EXPR_METHOD_CALL:return method_call(g,e,want);
    case EXPR_UNARY:return unary(g,e,want);
    case EXPR_BINARY: {
        if (e->op==TOK_ANDAND || e->op==TOK_OROR) {
            /* C's own operator, where the right side is one expression: nothing to do before it, nothing to release after it. */
            StrBuf ahead={0},*out=g->out; Drop *before; bool quiet=still(g,e->rhs);
            Drop *first=g->drops; Binding *names=g->vars;
            Value v=quiet?reading(g,e->lhs,"bool",true):argument(g,e->lhs,"bool");
            v=condition_over(g,first,names,e->lhs,v);
            before=g->drops;
            if (quiet) {
                g->out=&ahead; g->indent++; Value b=eval(g,e->rhs,"bool"); g->indent--; g->out=out;
                bool plain=!ahead.len && g->drops==before;
                g->drops=before; sb_free(&ahead);
                if (plain) return val("bool",fmt(g,"(%s %s %s)",v.code,e->op==TOK_OROR?"||":"&&",b.code));
                v=copy(g,v);
            }
            line(g,"if (%s%s) {",e->op==TOK_OROR?"!":"",v.code); g->indent++;
            Drop *mark=g->drops; bool dead=g->dead;
            Value b=eval(g,e->rhs,"bool");
            line(g,"%s = %s;",v.code,b.code);
            leave(g,mark); g->dead=dead;
            g->indent--; line(g,"}");
            return v;
        }
        bool cmp=(e->op>=TOK_EQEQ && e->op<=TOK_GE);
        Text left=cmp?NULL:integer(want) || floating(want)?want:integer(h) || floating(h)?h:NULL;
        if (e->op!=TOK_SHL && e->op!=TOK_SHR && e->lhs && e->lhs->kind==EXPR_INT && !e->lhs->num_suffix && e->rhs && e->rhs->kind!=EXPR_INT) {  /* the amount of a shift has a type of its own */
            Text rhs=hint(g,e->rhs);
            if (integer(rhs)) left=rhs;
        }
        if (cmp && clack_is_find(e->lhs) && !own_method(g,e->lhs->method_name,true) && (clack_some_or_none(e->rhs) || option(hint(g,e->rhs)))) left="Option<usize>";
        Value a=element(g,e->lhs,reading(g,e->lhs,left,still(g,e->rhs)),true);
        Text right=e->op==TOK_SHL || e->op==TOK_SHR || serde_type(user_type(g,a.type),"Value")?NULL:cmp?beside(g,a.type,e->rhs):a.type;
        Value b=element(g,e->rhs,reading(g,e->rhs,right,true),true);
        if (e->any_order && !integer(a.type) && !string(a.type) && !floating(a.type)) return val("bool",fmt(g,"(%s %s 0)",three_way(g,e,a,b),opstr(e->op)));
        return binary(g,e,e->op,a,b,false);
    }
    case EXPR_ASSIGN:return assign(g,e);
    case EXPR_CAST: {
        if (e->cast_type && (e->cast_type->raw || integer(type(g,e->cast_type)))) {  /* `f as *const () as usize`: where the function is */
            Expr *of=operand(e); while (of && of->kind==EXPR_CAST && of->cast_type && (of->cast_type->raw || of->cast_type->kind==TY_FN)) of=operand(of);
            Item *fn=of && (of->kind==EXPR_IDENT || of->kind==EXPR_PATH) && (of->names_item || of->path_len>1 || !lookup(g->vars,path(g,of)).code)?function(g,path(g,of)):NULL;
            if (fn && !fn->is_c_static && !fn->generic_count && !fn->is_method) return val("usize",fmt(g,"((size_t)%s)",symbol(g,fn,NULL)));
        }
        Expr *of_=operand(e); Item *fn=(of_->kind==EXPR_IDENT || of_->kind==EXPR_PATH) && eq(of_->resolved_type,"fn")?function(g,path(g,of_)):NULL;
        Value x=fn && fn->body?val("usize",fmt(g,"((size_t)&%s)",symbol(g,fn,NULL))):expr(g,of_,NULL);
        if (e->cast_type && e->cast_type->raw && (*x.type=='&' || string(x.type))) {  /* where C finds the value, the elements of a list or a text */
            if (!e->handed) error(g,e->span,"the address of a value can only be handed to a C function, right where it is called");
            Value of=deref(g,x);
            if (string(of.type)) {
                Text cs=fresh(g); line(g,"ClackCStr %s; const char *%s_p = clack_c_str(&%s, %s, %s);",cs,cs,cs,of.code,loc(g,e));
                Drop *d=arena_alloc(&g->mem,sizeof *d); *d=(Drop){.value=val("ClackCStr",cs),.next=g->drops,.depth=g->indent,.tmp=true}; g->drops=d;
                if (g->tasks) { d->kept=fmt(g,"cl_panic%d",++g->serial); d->in=g->out; d->from=g->out->len; line(g,"ClackKept %s; clack_keep(cl_panic_at, &%s, &%s, clack_cstr_close_ptr);",d->kept,d->kept,cs); d->to=g->out->len; g->keeps++; }
                return val("usize",fmt(g,"((size_t)%s_p)",cs));
            }
            if (with_array(g,user_type(g,of.type),0)) error(g,e->span,fmt(g,"%s has an array in it, which C has in another place: declare the C function with `&mut %s`",of.type,of.type));
            return val("usize",is_arr(of.type) || eq(of.type,"Vec") || generic(of.type,"Vec") || *of.type=='['?fmt(g,"((size_t)(%s).data)",of.code):fmt(g,"((size_t)%s)",x.code));
        }
        Item *en=user_type(g,x.type);
        if (en && en->kind==ITEM_ENUM && *x.type!='&' && integer(type(g,e->cast_type)) && !eq(type(g,e->cast_type),"char")) {
            for (int i=0;i<en->variant_count;i++) if (en->variants[i].tuple_count || en->variants[i].struct_field_count) { error(g,e->span,"an enum with something in it is not a number: use `match`"); return unit(); }
            Expr *of=operand(e); int at=0; bool named_=of->kind==EXPR_PATH && variant(en,last(path(g,of)),&at);
            x=val("i64",named_?fmt(g,"((int64_t)%lluull)",(unsigned long long)(en->numbered?en->variants[at].number:at)):number_of(g,en,x.code));
        }
        g->cast=true; x=adapt(g,x,type(g,e->cast_type),operand(e)); g->cast=false;
        return x;
    }
    case EXPR_FIELD:return field_expr(g,e);
    case EXPR_INDEX:return index_expr(g,e,NULL,TOK_EQ);
    case EXPR_ARRAY_LIT:case EXPR_ARRAY_REPEAT:return vector_literal(g,e,want);
    case EXPR_TUPLE: {
        if (!e->arg_count) return unit();
        Text args="",types="";
        Value *parts=arena_alloc(&g->mem,sizeof(*parts)*(size_t)e->arg_count);
        for (int i=0;i<e->arg_count;i++) { Text to=arg(g,want,i); parts[i]=part(g,e->args[i],to?to:clack_is_find(e->args[i]) && !own_method(g,e->args[i]->method_name,true)?"Option<usize>":NULL); }
        for (int i=e->arg_count;i-->0;) if (parts[i].movable || one_only(g,parts[i].type)) parts[i]=transfer(g,parts[i]); else parts[i].code=duplicate(g,parts[i].type,parts[i].code);
        for (int i=0;i<e->arg_count;i++) { args=join_arg(g,args,parts[i].code); types=join_arg(g,types,parts[i].type); }
        return tmp(g,canon(g,fmt(g,"Tuple<%s>",types)),fmt(g,"{ %s }",args));
    }
    case EXPR_BLOCK:case EXPR_UNSAFE:case EXPR_IF:case EXPR_MATCH:case EXPR_WHILE:case EXPR_LOOP:case EXPR_FOR: {
        struct Lend *from=g->lends_from; g->lends_from=g->lends;
        Value x=e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE?block(g,e,want):e->kind==EXPR_IF || e->kind==EXPR_MATCH?branch(g,e,want):loop(g,e,want);
        g->lends_from=from; return x;
    }
    case EXPR_RETURN: {
        Expr *sub=operand(e); if (!sub) sub=e->tail_expr;
        struct Lend *from=g->lends_from; g->lends_from=g->lends;
        Value x=eval(g,sub,g->ret);
        if (sub && sub->kind==EXPR_IDENT) x=given_up(g,x);
        do_return(g,x); g->lends_from=from; return unit();
    }
    case EXPR_BREAK:case EXPR_CONTINUE: {
        struct Jump *to=g->jumps; bool inner=true;  /* C's own `break` leaves only the innermost loop */
        while (to && (e->label?!eq(to->of->label,e->label):to->of->labelled_block)) { to=to->up; inner=false; }
        Expr *sub=operand(e);
        if (to && e->kind==EXPR_BREAK) to->left=true;
        if (to && e->kind==EXPR_BREAK && sub) {
            Value x=eval(g,sub,to->want);
            if (sub->kind==EXPR_IDENT) x=given_up(g,x);
            if (!to->want || eq(to->want,"&_") || string(to->want)) x=made_text(g,x,to->mark);
            if (!empty(x.type)) {
                if (to->of->refs && !to->want && *x.type!='&' && !string(x.type)) { to->of->gives=fmt(g,"&%s",x.type); g->learnt=true; }  /* another one is a reference: all are, and the function is written again */
                if (!to->result.type) { to->want=to->want?to->want:x.type; to->result=val(to->want,fresh(g)); }
                else if (*to->result.type=='&' && *x.type!='&' && to->of->refs && !to->of->gives) { to->of->gives=string(x.type) && eq(to->result.type,"&String")?"String":to->result.type; g->learnt=true; }  /* a text that is made in there ends with it: it goes out itself */
                else if (*x.type!='&' && *to->result.type=='&') error(g,e->span,fmt(g,"type mismatch: expected %s, found %s",to->result.type,x.type));
                else x=adapt(g,x,to->result.type,sub);  /* a `break` inside sub told the type only now */
                line(g,"%s = %s;",to->result.code,transfer(g,x).code);
                lends_end(g,to->vars,to->born,x.type,sub->span,true); lent_to(g,to->result.code);
            }
        }
        else if (to && e->kind==EXPR_BREAK) to->bare=e;
        cleanup(g,to?to->mark:g->loop_mark); g->dead=true;
        if (inner) line(g,e->kind==EXPR_BREAK?"break;":"continue;");
        else if (to) {
            Text *label=e->kind==EXPR_BREAK?&to->out:&to->on;
            if (!*label) *label=fmt(g,"cl_jump%d",++g->serial);
            line(g,"goto %s;",*label);
        }
        return unit();
    }
    case EXPR_TRY:return try_expr(g,e);
    case EXPR_CLOSURE:return unit();
    case EXPR_SORT:return sorted(g,e);
    default:error(g,e->span,"expression is not supported by the stage-0 C backend");return unit();
    }
}
/* ---- std::task and .await ---- */
typedef struct Queued { struct Queued *next; Item *task; Text owner; } Queued;
/* What the runtime has to know of the values of a type it keeps; NULL for `()`. */
static Text ops_of(CG *g,Text t) {
    if (!t || empty(t)) return "NULL";
    for (Glue *p=g->ops;p;p=p->next) if (eq(p->type,t)) return fmt(g,"&%s",p->name);
    Glue *p=arena_alloc(&g->mem,sizeof *p);
    Text name=fmt(g,"cl_ops_%s",mangled(g,t));
    for (Glue *o=g->ops;o;o=o->next) if (eq(o->name,name)) name=fmt(g,"%s_%d",name,++g->serial);
    *p=(Glue){t,name,0,g->ops}; g->ops=p;
    Text ct=ctype(g,t);
    StrBuf body={0},*prev=g->out; int indent=g->indent; g->out=&body; g->indent=0;
    bool ending=g->ending; g->ending=false;
    if (managed(g,t)) {
        line(g,"static void %s_drop(void *value) {",p->name); g->indent++;
        drop(g,val(t,fmt(g,"(*(%s *)value)",ct)));
        g->indent--; line(g,"}");
        line(g,"static void %s_clone(void *to, const void *from) { *(%s *)to = %s; }",p->name,ct,duplicate_as(g,t,fmt(g,"(*(const %s *)from)",ct),CLONE));
        bool ends=has_inside(g,t,ENDS);
        if (ends) {
            line(g,"static void %s_own(void *value, bool mine) {",p->name); g->indent++;
            own(g,val(t,fmt(g,"(*(%s *)value)",ct)),"mine");
            g->indent--; line(g,"}");
        }
        line(g,"static const ClackOps %s = {sizeof(%s), %s_drop, %s%s, %s_clone};",p->name,ct,p->name,ends?p->name:"NULL",ends?"_own":"",p->name);
    } else line(g,"static const ClackOps %s = {sizeof(%s), NULL, NULL, NULL};",p->name,ct);
    sb_push_len(&g->helpers,body.data,body.len); sb_free(&body);
    g->out=prev; g->indent=indent; g->ending=ending;
    return fmt(g,"&%s",p->name);
}
typedef enum { ALL, PART, VALUE } Wait;
/* The result of waiting for a task: all of it, or only the value (join!, select!), where a panic goes on in the caller after the last. */
static Value waited(CG *g,Value h,Wait how) {
    Text t=arg(g,h.type,0);
    bool nothing=!t || empty(t);
    if (how!=ALL) {
        Value v=nothing?unit():tmp(g,t,NULL);
        line(g,"clack_task_output(%s, %s%s, %s%s, %s);",h.code,nothing?"":"&",nothing?"NULL":v.code,nothing?"0":"sizeof ",nothing?"":v.code,how==VALUE?"true":"false");
        return v;
    }
    Value r=tmp(g,fmt(g,"Result<%s,String>",nothing?"()":t),NULL);
    Text why=fresh(g);
    line(g,"int %s = clack_task_join(%s, %s%s%s, %s%s%s);",why,h.code,nothing?"NULL":"&",nothing?"":r.code,nothing?"":".ok",
         nothing?"0":"sizeof ",nothing?"":r.code,nothing?"":".ok");
    line(g,"%s.is_ok = %s == 0;",r.code,why);
    line(g,"if (%s) %s.err = clack_task_error(%s, %s);",why,r.code,h.code,why);
    return r;
}
/* What a task body returns, where no one has written it down: it is written into buffers that are thrown away. */
static Text body_type(CG *g,Item *task) {
    for (Open *o=g->open;o;o=o->next) o->asked=!o->type;
    CG t=*g;
    t.forwards=t.types=t.protos=t.helpers=t.body=(StrBuf){0}; t.out=&t.body; t.diags=NULL; t.queued=NULL; t.indent=0; t.probing=true; t.probed=NULL;
    t.jumps=NULL; t.fills=NULL; t.sure=NULL; t.stays=NULL; t.reads=NULL; t.simple=false; t.tallies=NULL; t.loop_mark=NULL; t.loops=0; t.arm=t.guard=t.from=NULL; t.window=t.lent=false;  /* nothing of the loops and matches around it */
    emit_once(&t,task,g->owner);
    after_trying(g,&t); g->mem=t.mem; g->mir_of=t.mir_of; g->mir_cap=t.mir_cap;  /* what was made stays */
    sb_free(&t.forwards); sb_free(&t.types); sb_free(&t.protos); sb_free(&t.helpers); sb_free(&t.body);
    Text found=settled(&t,t.probed);
    g->mem=t.mem;
    /* A channel that was made outside may carry what is only told in here. */
    for (Open *o=g->open;o;o=o->next) if (o->asked && o->type) {
        if (strchr(o->type,'$')) o->type=NULL; else g->learnt=true;
    }
    return found?settled(g,found):NULL;
}
/* `f` of an `f: F` with `F: 'static`: whoever calls has shown that what it refers to lasts (mir.c). */
static bool static_param(CG *g,const Expr *e) {
    if (e->kind!=EXPR_IDENT || !g->fn) return false;
    for (int i=0;i<g->fn->param_count;i++) if (g->fn->params[i].lasts && eq(g->fn->params[i].name,e->str_val)) return true;
    return false;
}
/* A spawn: what the body uses goes into a block of memory, and the thread calls the body with it. */
static Value spawn_task(CG *g,Expr *e,Expr *closure,Text expected) {
    Item *task=closure->task;
    Value *given=arena_alloc(&g->mem,sizeof(*given)*(size_t)(task->param_count+1));
    for (int i=0;i<task->param_count && i<closure->arg_count;i++) {
        Value x=expr(g,closure->args[i],NULL);
        bool lent=task->params[i].lent;
        if (task->params[i].passed && x.type && *x.type=='&' && x.type[1]) {
            given[i]=x;
            TypeExpr *type=NULL,**at=&type; Text t=x.type;
            for (;*t=='&';t++,at=&(*at)->inner) { *at=arena_alloc(&g->mem,sizeof(**at)); memset(*at,0,sizeof(**at)); (*at)->kind=TY_REF; (*at)->is_mut=task->params[i].type && task->params[i].type->is_mut; }
            *at=arena_alloc(&g->mem,sizeof(**at)); memset(*at,0,sizeof(**at)); (*at)->kind=TY_NAMED; (*at)->name=(char *)t;
            task->params[i].type=type;
            continue;
        }
        if (lent) {
            while (x.type && *x.type=='&') x=deref(g,x);
            if (known(x.type) && !empty(x.type) && !x.fixed) {
                given[i]=val(x.type,fmt(g,"&(%s)",x.code));
                TypeExpr *type=arena_alloc(&g->mem,sizeof(*type)); memset(type,0,sizeof(*type));
                type->kind=TY_NAMED; type->name=(char *)x.type;
                task->params[i].type=type;
                continue;
            }
            task->params[i].lent=0;  /* a text of the program itself, or nothing at all */
        }
        bool taken=closure->task_moves || task->params[i].taken;
        if (!taken && clack_is_sync_type(deref(g,x).type)) {  /* the arms are over before the caller goes on: they take from its own end */
            x=deref(g,x); x=val(fmt(g,"&%s",x.type),fmt(g,"&(%s)",x.code)); given[i]=x;
            TypeExpr *type=arena_alloc(&g->mem,sizeof(*type)),*to=arena_alloc(&g->mem,sizeof(*to)); memset(type,0,sizeof(*type)); memset(to,0,sizeof(*to));
            to->kind=TY_NAMED; to->name=(char *)(x.type+1); type->kind=TY_REF; type->inner=to;
            task->params[i].type=type;
            continue;
        }
        x=x.type && *x.type=='&'?copy(g,deref(g,x)):x;
        bool waited=g->fn->target_ref && eq(g->fn->target_ref->name,"Scope__std") && starts(file(g,g->fn->span),"clack/");  /* `thread::scope` waits for its threads, and mir.c saw what they borrow */
        if (!waited && has_inside(g,x.type,REFERENCES) && !static_param(g,closure->args[i])) {
            error(g,closure->args[i]->span,fmt(g,"a task cannot use this: %s holds a reference, and what it refers to may be gone or change while the task runs",x.type));
            return unit();
        }
        if (!taken && has_inside(g,x.type,READERS)) {
            error(g,closure->args[i]->span,"join! and select! work with copies: take the receiver out of this value first, and use it by its own name");
            return unit();
        }
        if (!x.type || empty(x.type) || strchr(x.type,'&')) {
            error(g,closure->args[i]->span,"a task cannot use a variable that is a reference to something that holds references, or whose type is not known here");
            return unit();
        }
        given[i]=val(x.type,transfer(g,x).code);
        TypeExpr *type=arena_alloc(&g->mem,sizeof(*type)); memset(type,0,sizeof(*type));
        type->kind=TY_NAMED; type->name=(char *)x.type;
        task->params[i].type=type;
    }
    for (int i=0;i<task->param_count;i++) if (strchr(given[i].type,'$')) { body_type(g,task); break; }
    if (!task->ret_type && generic(expected,"JoinHandle")) {
        TypeExpr *type=arena_alloc(&g->mem,sizeof(*type)); memset(type,0,sizeof(*type));
        type->kind=TY_NAMED; type->name=(char *)arg(g,expected,0);
        task->ret_type=type;
    }
    if (!task->ret_type && task->body->tail_expr) {
        Text found=body_type(g,task);
        if (gaps(found)) {
            error(g,e->span,"what this task returns is not known here; write it: `let h: JoinHandle<T> = task::spawn(..)`");
            return unit();
        }
        TypeExpr *type=arena_alloc(&g->mem,sizeof(*type)); memset(type,0,sizeof(*type));
        type->kind=TY_NAMED; type->name=(char *)found;
        task->ret_type=type;
    }
    Text ret=ret_type(g,task,g->owner),sym=symbol(g,task,g->owner);
    bool nothing=empty(ret);
    Queued **at=&g->queued;
    while (*at && (*at)->task!=task) at=&(*at)->next;
    if (!*at) { *at=arena_alloc(&g->mem,sizeof(**at)); **at=(Queued){NULL,task,g->owner}; }
    Text *types=arena_alloc(&g->mem,sizeof(*types)*(size_t)(task->param_count+1));
    for (int i=0;i<task->param_count;i++) types[i]=task->params[i].lent?fmt(g,"%s *",ctype(g,given[i].type)):ctype(g,given[i].type);
    Text ops=ops_of(g,ret);
    StrBuf body={0},*prev=g->out; int indent=g->indent; g->out=&body; g->indent=0;
    if (task->param_count) {
        line(g,"#ifndef cl_env_%s",sym); line(g,"#define cl_env_%s cl_env_%s",sym,sym);
        line(g,"typedef struct {");
        for (int i=0;i<task->param_count;i++) line(g,"    %s a%d;",types[i],i);
        line(g,"} cl_env_%s;",sym); line(g,"#endif");
    }
    sb_push_len(&g->helpers,body.data,body.len); sb_free(&body);
    g->out=prev; g->indent=indent;
    sb_printf(&g->protos,"CLACK_OWN void cl_run_%s(void *env, void *result);\n",sym);
    Text env="NULL";
    if (task->param_count) {
        env=fresh(g);
        line(g,"cl_env_%s *%s = clack_alloc(sizeof *%s);",sym,env,env);
        for (int i=0;i<task->param_count;i++) {
            line(g,"%s->a%d = %s;",env,i,given[i].code);
            if (!task->params[i].lent) own(g,val(given[i].type,fmt(g,"%s->a%d",env,i)),"false");  /* they go to the task */
        }
    }
    return tmp(g,fmt(g,"JoinHandle<%s>",nothing?"()":ret),fmt(g,"clack_task_spawn(cl_run_%s, %s, %s)",sym,ops,env));
}
/* The function a thread starts in: it calls the body and keeps what it returns. */
static void task_start(CG *g,Item *task,Text owner) {
    Text ret=ret_type(g,task,owner),sym=symbol(g,task,owner),args="";
    bool nothing=empty(ret);
    g->out=&g->body; g->indent=0; g->fn=task; g->owner=owner;
    line(g,"CLACK_OWN void cl_run_%s(void *env, void *result) {",sym); g->indent++;
    line(g,"(void)env; (void)result;");
    if (task->param_count) line(g,"cl_env_%s *e = env;",sym);
    for (int i=0;i<task->param_count;i++) args=join_arg(g,args,fmt(g,"e->a%d",i));
    line(g,"if (!result) {"); g->indent++;  /* it was stopped before it began */
    for (int i=0;i<task->param_count;i++) if (!task->params[i].lent) drop(g,val(param_type(g,&task->params[i],owner),fmt(g,"e->a%d",i)));
    line(g,"return;"); g->indent--; line(g,"}");
    for (int i=0;i<task->param_count;i++) if (!task->params[i].lent) own(g,val(param_type(g,&task->params[i],owner),fmt(g,"e->a%d",i)),"true");
    if (nothing) line(g,"%s(%s);",sym,args);
    else {
        line(g,"*(%s *)result = %s(%s);",ctype(g,ret),sym,args);
        own(g,val(ret,fmt(g,"(*(%s *)result)",ctype(g,ret))),"false");
    }
    for (int i=0;i<task->param_count;i++) if (!task->params[i].lent && only_reads(g,task,i)) drop(g,val(param_type(g,&task->params[i],owner),fmt(g,"e->a%d",i)));
    g->indent--; line(g,"}\n");
}
static Value task_library(CG *g,Expr *e,const Builtin *b,Text expected) {
    Text n=b->name+6;
    if (strstr(n,"::")) return open_channel(g,e,b,expected);
    if (!e->arg_count) { error(g,e->span,"std::task function without an argument"); return unit(); }
    Expr *a=e->args[0];
    if (eq(n,"spawn") || eq(n,"spawn_blocking")) {
        if (a->kind!=EXPR_CLOSURE || !a->task) { error(g,e->span,"task::spawn expects a call, an `async` block or a closure without parameters"); return unit(); }
        return spawn_task(g,e,a,expected);
    }
    if (eq(n,"timeout")) { error(g,e->span,"task::timeout expects (milliseconds, operation)"); return unit(); }
    Value on=expr(g,a,eq(n,"__await") && a->kind!=EXPR_IDENT && a->kind!=EXPR_FIELD && !gaps(expected)?expected:NULL),h; on.type=settled(g,on.type); h=deref(g,on); h.type=settled(g,h.type);
    if (eq(n,"__await") && sync_fn(h.type,n)) return sync_method(g,e,NULL,0,h,sync_fn(h.type,n));
    if (!generic(h.type,"JoinHandle")) {
        if (eq(n,"__await")) return on;  /* what has been waited for already */
        error(g,e->span,"expected a JoinHandle");
        return unit();
    }
    if (eq(n,"abort")) { line(g,"clack_task_abort(%s);",h.code); return unit(); }
    if (eq(n,"is_finished")) return local(g,"bool",fmt(g,"clack_task_is_finished(%s)",h.code));
    return waited(g,h,eq(n,"__output")?VALUE:eq(n,"__part")?PART:ALL);
}
/* Where a task that is stopped, or an operation whose time is up, goes: it releases what it holds and leaves. Nothing
 * after an `.await` runs then, as when a future is dropped. */
static void stop_point(CG *g) {
    if (g->dead) return;
    line(g,"if (clack_stopped()) {"); g->indent++;
    for (Drop *d=g->drops;d!=g->stop_mark;d=d->next) drop_kept(g,d);
    if (g->stop_label) line(g,"goto %s;",g->stop_label);
    else {
        Text ret=ret_type(g,g->fn,g->owner);  /* not that of an `async` block around this */
        if (empty(ret)) line(g,"return;");
        else line(g,"return (%s){0};",ctype(g,ret));
    }
    g->indent--; line(g,"}");
}
/* The operation of task::timeout: leaving it early goes to its end, with a zero value that is never looked at. */
static Value scoped(CG *g,Expr *e,Text want) {
    Drop *mark=g->stop_mark,*held=g->drops; Text label=g->stop_label,result=fresh(g),type=NULL;
    g->stop_mark=g->drops; g->stop_label=fresh(g);
    size_t at=g->out->len;
    line(g,"{"); g->indent++;
    bool awaited=e->awaited; e->awaited=false; e->stop_scope=false;
    Value v=expr(g,e,want);
    e->awaited=awaited; e->stop_scope=true;
    if (v.type && !empty(v.type)) { type=v.type; line(g,"%s = %s;",result,transfer(g,v).code); }
    else discard(g,v);
    leave(g,held);
    g->indent--; line(g,"}");
    line(g,"%s: ;",g->stop_label);
    g->stop_mark=mark; g->stop_label=label;
    if (!type) return unit();
    sb_insert(g->out,at,fmt(g,"    %s %s = {0};\n",ctype(g,type),result));
    Value r=track(g,val(type,result));
    r.movable=managed(g,type);
    return r;
}
/* `s.trim()` and `s.slice(a, b)` make a part of a text themselves. */
static bool cut_here(const Expr *e) { return e->kind==EXPR_METHOD_CALL && e->text==TEXT_VIEW && (eq(e->method_name,"slice") || clack_trims(e->method_name) || eq(e->method_name,"lines") || eq(e->method_name,"split")); }
/* A call that may give a part of something, and not a text of its own. */
static bool clack_calls(const Expr *e) { while (e && e->kind==EXPR_UNARY) e=e->rhs?e->rhs:e->lhs; return e && (e->kind==EXPR_CALL || e->kind==EXPR_METHOD_CALL); }
/* A text as views.h says it goes on, or an option or a tuple of some. */
static Value made_part(CG *g,Expr *e,Value v,int as,Text want) {
    if (want && *want=='&' && v.type && *v.type=='&' && as!=TEXT_ZERO) return v;  /* a pointer to a text is asked for, and that is one */
    if (as==TEXT_VIEW && v.type && v.fixed && string(v.type)) return tmp(g,v.type,v.code);  /* a text of the program: there is nothing to free */
    if (!v.type || empty(v.type) || v.fixed || (as==TEXT_ZERO && !string(deref(g,v).type))) return v;
    if (as==TEXT_VIEW && with_room(v.type)) return v;  /* the list goes on, with the views in it */
    bool made=v.movable && starts(v.code,"cl_t");
    if (as==TEXT_VIEW && made) return v;
    if (as==TEXT_COPY && made && !clack_calls(e)) return v;
    v=deref(g,v); v.movable=false;
    if (!managed(g,v.type)) return v;
    bool given=v.given;
    if (as==TEXT_ZERO) v=tmp(g,v.type,fmt(g,"clack_str_zero(%s)",v.code));
    else if (as==TEXT_COPY) v=tmp(g,v.type,duplicate(g,v.type,v.code));
    else { Text t=v.type; if (string(t)) { v=local(g,t,v.code); v=tmp(g,t,fmt(g,"clack_str_part(%s, 0, %s.len)",v.code,v.code)); } else v=tmp(g,t,v.code); }
    /* What `get(i)` found is the text in the list, whole: from here on it is a part of that. */
    if (as==TEXT_VIEW && e->kind==EXPR_METHOD_CALL && !e->means && option(v.type) && eq(arg(g,v.type,0),"String") && (eq(e->method_name,"get") || eq(e->method_name,"first") || eq(e->method_name,"last")))
        line(g,"if (%s.is_some) %s.val = clack_str_part(%s.val, 0, %s.val.len);",v.code,v.code,v.code,v.code);
    v.given=given; return v;
}
static Value as_part(CG *g,Expr *e,Value v,int as,Text want) { v=made_part(g,e,v,as,want); v.views=as==TEXT_VIEW; return v; }
/* A value that is put together, or taken out of something, right here, and not by a function or by statements of its own. */
static bool put_together(const Expr *e) {
    static const char *const out[]={"unwrap","expect","unwrap_or","unwrap_or_default","or",NULL};
    const Expr *f=e->callee?e->callee:e->lhs;
    if (e->kind==EXPR_METHOD_CALL) { for (int i=0;out[i];i++) if (eq(e->method_name,out[i])) return true; return false; }
    if (e->kind==EXPR_CALL) return f && f->str_val && (eq(f->str_val,"Some") || eq(f->str_val,"Ok") || eq(f->str_val,"Err"));
    if (e->kind==EXPR_MACRO_CALL) return eq(e->method_name,"vec") || eq(e->str_val,"vec");
    return e->kind==EXPR_TUPLE || e->kind==EXPR_IDENT || e->kind==EXPR_PATH || e->kind==EXPR_FIELD || e->kind==EXPR_INDEX || e->kind==EXPR_UNARY || e->kind==EXPR_TRY;
}
static Value expr_as(CG *g,Expr *e,Text want);
static Value expr(CG *g,Expr *e,Text want) {
    bool outer=g->parts; g->parts=e && e->text==TEXT_VIEW && put_together(e);
    Value v=expr_as(g,e,want); g->parts=outer;
    if (e && e->side && g->sides) *(e->side==1?&g->sides->l:&g->sides->r)=v;
    v.type=settled(g,v.type);  /* what an open type was found to be in the meantime counts from here on */
    return v;
}
/* Whether this is a `&String` or a `&str` by its type. */
static bool said_text(const Expr *e) {
    const TypeExpr *t=e?e->known:NULL; while (t && t->kind==TY_INFER) t=t->inner;
    if (t) { if (t->kind!=TY_REF || t->is_mut) return false; t=t->inner; while (t && t->kind==TY_INFER) t=t->inner; return t && t->kind==TY_NAMED && (eq(t->name,"String") || eq(t->name,"str")); }
    return e && e->resolved_type && (eq(e->resolved_type,"&String") || eq(e->resolved_type,"&str"));
}
static bool all_places(const Expr *e);
/* The same for the last value of a block, of which `end` statements come before: a name of the block is what it was given there. */
static bool all_places_of(const Expr *e,int end,const Expr *last) {
    const Expr *named=last; while (named && named->kind==EXPR_UNARY && (named->op==TOK_AMP || named->op==TOK_STAR)) named=named->rhs?named->rhs:named->lhs;
    if (named && named->kind==EXPR_IDENT) for (int i=end-1;i>=0;i--) {
        const Stmt *st=e->stmts[i]; const Pattern *p=st && st->kind==STMT_LET?st->let_pat:NULL;
        if (!p || p->kind!=PAT_IDENT || !eq(p->name,named->str_val)) continue;
        if (st->let_mut || p->is_mut) return false;  /* it holds the text itself, see block() */
        return st->let_init && all_places_of(e,i,st->let_init);
    }
    return all_places(last);
}
/* Whether each branch gives a reference to a place that has a name, or a part of one, and none to a value that ends with the branch. */
static bool all_places(const Expr *e) {
    if (!e || eq(e->resolved_type,"!")) return true;
    switch (e->kind) {
    case EXPR_IDENT: case EXPR_PATH: case EXPR_FIELD: case EXPR_INDEX: case EXPR_STR: case EXPR_RETURN: case EXPR_BREAK: case EXPR_CONTINUE: return true;
    case EXPR_UNARY: { const Expr *of=e->rhs?e->rhs:e->lhs; return of && (e->op==TOK_AMP || e->op==TOK_STAR) && all_places(of); }
    case EXPR_BLOCK: case EXPR_UNSAFE: { const Expr *last=e->tail_expr; if (!last && e->stmt_count) { const Stmt *st=e->stmts[e->stmt_count-1]; last=st && st->kind==STMT_EXPR && !st->has_semi?st->expr:NULL; }
        return all_places_of(e,e->stmt_count,last); }
    case EXPR_IF: return all_places(e->then_branch) && all_places(e->else_branch);
    case EXPR_MATCH: for (int i=0;i<e->arm_count;i++) if (!all_places(e->arms[i].body)) return false; return true;
    default: return false;
    }
}
/* A part of a text goes from a branch or a loop to a name as what it is, and not as a pointer to it: that would be to what ends with the arm. */
static bool as_itself(Text want) { return !want || eq(want,"&_") || eq(want,"&String"); }
static Value expr_as(CG *g,Expr *e,Text want) {
    if (e && e->text==TEXT_SAME) return expr(g,e->callee?e->callee:e->lhs,want);
    if (e && cut_here(e)) { Value v=expr_here(g,e,want); v.views=true; return v; }
    if (e && (e->text==TEXT_VIEW || (e->text==TEXT_AS_IT_IS && !g->fn->generic_count && !all_places(e))) && (e->kind==EXPR_IF || e->kind==EXPR_MATCH || e->kind==EXPR_LOOP || e->kind==EXPR_BLOCK || e->kind==EXPR_UNSAFE) && want!=g->ret /* the result of a function outlives it: a pointer it is */ && as_itself(want) && said_text(e)) want="String";
    if (e && e->text) { int as=e->text; const Expr *pe=g->text_expr; int pa=g->text_as; g->text_expr=e; g->text_as=as; e->text=TEXT_AS_IT_IS; Value v=expr_as(g,e,want); g->text_expr=pe; g->text_as=pa; e->text=as; return as_part(g,e,v,as,want); }
    if (!e || (!e->awaited && !e->stop_scope)) return expr_here(g,e,want);
    if (e->stop_scope) return scoped(g,e,want);
    Value v=expr_here(g,e,want);
    if (generic(v.type,"JoinHandle")) v=waited(g,v,ALL);
    else if (!v.type || empty(v.type)) { discard(g,v); v=unit(); }
    else if (!managed(g,v.type)) v=local(g,v.type,v.code);
    stop_point(g);
    return v;
}

/* All returns (including ? propagation) converge at the postcondition checks. */
static void sb_insert(StrBuf *b,size_t at,Text s) {
    size_t n=strlen(s);
    sb_push_str(b,s);
    memmove(b->data+at+n,b->data+at,b->len-n-at);
    memcpy(b->data+at,s,n);
}
/* Nothing but plain values all the way down: no reference, lock, cell or count that is shared. */
static bool restrict_ok(CG *g,Text t,int deep) {
    if (!known(t) || deep>8 || *t=='&' || eq(t,"Json") || generic(t,"JoinHandle") || generic(t,"Map") || clack_is_sync_type(t)) return false;
    if (integer(t) || floating(t) || eq(t,"bool") || empty(t)) return true;
    if (is_arr(t) || generic(t,"Vec")) return restrict_ok(g,arg(g,t,0),deep+1);
    if (option(t) || result(t) || generic(t,"Tuple")) {
        for (int i=0;arg(g,t,i);i++) if (!restrict_ok(g,arg(g,t,i),deep+1)) return false;
        return true;
    }
    static const char *const shared_t[]={"Cell__","RefCell__","OnceCell__","Mutex__","RwLock__","OnceLock__","MutexGuard__","RwLockReadGuard__","RwLockWriteGuard__","TaskMutex__","TaskRwLock__","TaskGuard__","TaskRwLockReadGuard__","Ref__","RefMut__","Arc__","Rc__",NULL};
    for (int i=0;shared_t[i];i++) if (starts(t,shared_t[i])) return false;
    Item *it=user_type(g,t); if (!it) return false;
    if (it->span.file_id==g->p->library_file || it->span.file_id==g->p->traits_file) return false;
    if (it->kind==ITEM_STRUCT) {
        for (int i=0;i<it->field_count;i++) if (!it->fields[i].is_ghost && !restrict_ok(g,type(g,it->fields[i].type),deep+1)) return false;
        return true;
    }
    if (it->kind==ITEM_ENUM) {
        for (int i=0;i<it->variant_count;i++) {
            EnumVariant *v=&it->variants[i];
            for (int j=0;j<v->tuple_count;j++) if (!restrict_ok(g,type(g,v->tuple_types[j]),deep+1)) return false;
            for (int j=0;j<v->struct_field_count;j++) if (!v->struct_fields[j].is_ghost && !restrict_ok(g,type(g,v->struct_fields[j].type),deep+1)) return false;
        }
        return true;
    }
    return false;
}
static Text signature(CG *g,Item *fn,Text owner) {
    Text args="";
    for (int i=0;i<fn->param_count;i++) {
        Param *p=&fn->params[i];
        Text t=param_type(g,p,owner),name=p->is_self?"self":p->name;
        if (!t) { error(g,p->type?p->type->span:fn->span,fmt(g,"the type of `%s` has no form in C: a closure cannot be handed on here; pass the name of a function",name)); t="i64"; }
        Text n=g->header?ident(g,name):fmt(g,"p_%s_%d",ident(g,name),i);
        Text as=c_param(g,fn,i);
        Text ct=as?as:storage(g,t);
        /* Never `restrict`, not even for a `&mut`: a panic leaves by longjmp, and the caller then reads what it refers to. Clang may put off a
         * store through a restrict pointer past the call that panics, and the caller would find what was freed. */
        args=join_arg(g,args,fmt(g,"%s %s%s",ct,p->lent?"*":"",n));
        if (!g->header) {
            if (p->lent) { Value at=val(t,fmt(g,"(*%s)",n)); at.seen=p->lent==1; bind(g,name,at); continue; }  /* it stays where it is */
            Value v=val(t,n); v.param=true;
            v.seen=*t=='&'?(p->is_self?!p->self_mut:p->type && p->type->kind==TY_REF && !p->type->is_mut):!fn->is_extern_c && only_reads(g,fn,i);
            bind(g,name,v);
        }
    }
    return fmt(g,"%s %s(%s%s)",ctype(g,ret_type(g,fn,owner)),symbol(g,fn,owner),*args?args:"void",fn->is_variadic?", ...":"");
}
/* C only lends what it calls a function with, and releases it itself. A parameter that is changed, kept or given away in there is a copy. */
static void own_params(CG *g,Item *fn) {
    int i=fn->param_count;
    for (Binding *p=g->params;p;p=p->next) {
        if (--i<0 || !managed(g,p->val.type) || only_reads(g,fn,i)) continue;
        if (one_only(g,p->val.type)) { error(g,fn->params[i].span,fmt(g,"C only lends a `%s`, and there is one of it: it has a `drop`. Take a `&` to it",p->val.type)); continue; }
        Text n=fresh(g);
        line(g,"%s %s = %s;",ctype(g,p->val.type),n,duplicate(g,p->val.type,p->val.code));
        p->val.code=n; p->val.param=false; track(g,p->val);
    }
}
#include "shared_does.h"
static Text wasm_symbol(CG *g,Item *fn,Text c_name);
/* Helpers for small-N pairwise triangular loop fission (`for i in 0..n { for j in (i+1)..n { ... sqrt ... } }`). */
static bool is_vec_len_call(CG *g,Expr *e,Text vec) {
    return e && e->kind==EXPR_METHOD_CALL && !e->arg_count && eq(e->method_name,"len") &&
           operand(e) && operand(e)->kind==EXPR_IDENT && operand(e)->path_len<2 && !operand(e)->names_item && eq(path(g,operand(e)),vec);
}
static bool is_bound_n(CG *g,Expr *e,Text vec,Text n_name) {
    if (is_vec_len_call(g,e,vec)) return true;
    return n_name && e && e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item && eq(path(g,e),n_name);
}
static bool is_sqrt_call(CG *g,Expr *e) {
    if (!e) return false;
    Expr *cf=e->callee?e->callee:e->lhs;
    if (e->kind==EXPR_CALL && cf && (cf->kind==EXPR_IDENT || cf->kind==EXPR_PATH) && (eq(path(g,cf),"std::math::sqrt") || eq(path(g,cf),"math::sqrt"))) return true;
    if (e->kind==EXPR_METHOD_CALL && eq(e->method_name,"sqrt") && !e->arg_count) return true;
    return false;
}
static bool has_any_call(CG *g,Expr *e,bool *saw_sqrt) {
    if (!e) return false;
    if (e->kind==EXPR_CALL || e->kind==EXPR_METHOD_CALL) {
        if (is_sqrt_call(g,e)) { *saw_sqrt=true; }
        else return true;
    }
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (has_any_call(g,parts[i],saw_sqrt)) return true;
    for (int i=0;i<e->arg_count;i++) if (has_any_call(g,e->args[i],saw_sqrt)) return true;
    for (int i=0;i<e->field_count;i++) if (has_any_call(g,e->fields[i].value,saw_sqrt)) return true;
    for (int i=0;i<e->arm_count;i++) if (has_any_call(g,e->arms[i].guard,saw_sqrt) || has_any_call(g,e->arms[i].body,saw_sqrt)) return true;
    for (int i=0;i<e->stmt_count;i++) if (has_any_call(g,e->stmts[i]->let_init,saw_sqrt) || has_any_call(g,e->stmts[i]->expr,saw_sqrt)) return true;
    return false;
}
/* Collect field names read/written on `vec[idx].field`; returns false if `vec` is used in any other way or indexed by anything outside {idx1, idx2}. */
static bool collect_vec_fields(CG *g,Expr *e,Text vec,Text idx1,Text idx2,bool is_write,Text *fields,int *nf,int cap,bool *used_vec) {
    if (!e) return true;
    if (e->kind==EXPR_ASSIGN) {
        if (!collect_vec_fields(g,e->rhs,vec,idx1,idx2,false,fields,nf,cap,used_vec)) return false;
        if (e->lhs && e->lhs->kind==EXPR_FIELD && operand(e->lhs) && operand(e->lhs)->kind==EXPR_INDEX &&
            operand(e->lhs)->lhs && operand(e->lhs)->lhs->kind==EXPR_IDENT && eq(path(g,operand(e->lhs)->lhs),vec)) {
            if (!is_write) return false;
            Expr *ix=operand(e->lhs)->rhs;
            if (!ix || ix->kind!=EXPR_IDENT || ix->path_len>1 || ix->names_item) return false;
            Text in=path(g,ix);
            if (!eq(in,idx1) && (!idx2 || !eq(in,idx2))) return false;
            *used_vec=true;
            Text f=e->lhs->method_name?e->lhs->method_name:last(path(g,e->lhs));
            bool seen=false; for (int k=0;k<*nf;k++) if (eq(fields[k],f)) { seen=true; break; }
            if (!seen) { if (*nf>=cap) return false; fields[(*nf)++]=f; }
            return true;
        }
        return false;
    }
    if (e->kind==EXPR_FIELD && operand(e) && operand(e)->kind==EXPR_INDEX &&
        operand(e)->lhs && operand(e)->lhs->kind==EXPR_IDENT && eq(path(g,operand(e)->lhs),vec)) {
        Expr *ix=operand(e)->rhs;
        if (!ix || ix->kind!=EXPR_IDENT || ix->path_len>1 || ix->names_item) return false;
        Text in=path(g,ix);
        if (!eq(in,idx1) && (!idx2 || !eq(in,idx2))) return false;
        *used_vec=true;
        if (!is_write) {
            Text f=e->method_name?e->method_name:last(path(g,e));
            bool seen=false; for (int k=0;k<*nf;k++) if (eq(fields[k],f)) { seen=true; break; }
            if (!seen) { if (*nf>=cap) return false; fields[(*nf)++]=f; }
        }
        return true;
    }
    if (e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item && eq(path(g,e),vec)) return false;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (!collect_vec_fields(g,parts[i],vec,idx1,idx2,is_write,fields,nf,cap,used_vec)) return false;
    for (int i=0;i<e->arg_count;i++) if (!collect_vec_fields(g,e->args[i],vec,idx1,idx2,is_write,fields,nf,cap,used_vec)) return false;
    for (int i=0;i<e->field_count;i++) if (!collect_vec_fields(g,e->fields[i].value,vec,idx1,idx2,is_write,fields,nf,cap,used_vec)) return false;
    for (int i=0;i<e->arm_count;i++) if (!collect_vec_fields(g,e->arms[i].guard,vec,idx1,idx2,is_write,fields,nf,cap,used_vec) ||
                                         !collect_vec_fields(g,e->arms[i].body,vec,idx1,idx2,is_write,fields,nf,cap,used_vec)) return false;
    for (int i=0;i<e->stmt_count;i++) if (!collect_vec_fields(g,e->stmts[i]->let_init,vec,idx1,idx2,is_write,fields,nf,cap,used_vec) ||
                                           !collect_vec_fields(g,e->stmts[i]->expr,vec,idx1,idx2,is_write,fields,nf,cap,used_vec)) return false;
    return true;
}
/* Lower a pure f64 Phase-2 expression (with sqrt) to 2-wide aarch64 NEON cl_f64x2 without taking stack array addresses (preserves LLVM SROA!). */
static Text neon_f64x2_expr(CG *g,Expr *e,const Text *p1_names,const Text *arr_names,const Text *arr_types,Text *loaded,int n_p1,bool *ok) {
    if (!e || !*ok) { *ok=false; return NULL; }
    if (e->kind==EXPR_FLOAT) {
        Text f=fmt(g,"%.17g",e->float_val);
        return fmt(g,"((cl_f64x2){%s, %s})",f,f);
    }
    if (e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item) {
        Text nm=path(g,e);
        for (int i=0;i<n_p1;i++) if (eq(p1_names[i],nm) && eq(arr_types[i],"f64")) {
            if (!loaded[i]) {
                loaded[i]=fresh(g);
                line(g,"cl_f64x2 %s = { %s[cl_p], %s[cl_p + 1] };",loaded[i],arr_names[i],arr_names[i]);
            }
            return loaded[i];
        }
        Value pv=lookup(g->vars,nm);
        if (pv.code && eq(pv.type,"f64")) return fmt(g,"((cl_f64x2){%s, %s})",pv.code,pv.code);
        *ok=false; return NULL;
    }
    if (e->kind==EXPR_UNARY && e->op==TOK_MINUS) {
        Text a=neon_f64x2_expr(g,operand(e),p1_names,arr_names,arr_types,loaded,n_p1,ok);
        return *ok?fmt(g,"(-%s)",a):NULL;
    }
    if (e->kind==EXPR_BINARY && (e->op==TOK_PLUS || e->op==TOK_MINUS || e->op==TOK_STAR || e->op==TOK_SLASH)) {
        Text l=neon_f64x2_expr(g,e->lhs,p1_names,arr_names,arr_types,loaded,n_p1,ok);
        Text r=neon_f64x2_expr(g,e->rhs,p1_names,arr_names,arr_types,loaded,n_p1,ok);
        if (!*ok) return NULL;
        Text op=e->op==TOK_PLUS?"+":e->op==TOK_MINUS?"-":e->op==TOK_STAR?"*":"/";
        return fmt(g,"(%s %s %s)",l,op,r);
    }
    if (is_sqrt_call(g,e)) {
        Expr *arg_e=e->kind==EXPR_METHOD_CALL?operand(e):(e->arg_count==1?e->args[0]:NULL);
        Text a=neon_f64x2_expr(g,arg_e,p1_names,arr_names,arr_types,loaded,n_p1,ok);
        if (!*ok) return NULL;
        return fmt(g,"__builtin_elementwise_sqrt(%s)",a);
    }
    *ok=false; return NULL;
}
/* Small-N (2..8) loop fission for functions that perform a triangular pairwise pass (with sqrt) over `&mut Vec<PlainStruct>`
 * where fields read before `sqrt` are disjoint from fields updated after it, optionally followed by a 0..n update pass.
 * Copies the small array into a stack-local buffer so the C compiler keeps all elements in registers and vectorizes the flat sqrt/div pass.
 * Preserves exact IEEE-754 rounding and exact (i, j) update order. */
static bool pairwise_fission(CG *g,Item *fn,Text owner,Text *out_switch) {
    (void)owner;
    if (!speed_opt(g) || g->whole || fn->generic_count || g->fn_unsafe || fn->is_extern_c || !empty(g->ret) || fn->requires_count || fn->ensures_count) return false;
    Expr *body=fn->body;
    if (!body || body->kind!=EXPR_BLOCK || body->stmt_count+(body->tail_expr?1:0)<1 || body->stmt_count+(body->tail_expr?1:0)>6) return false;
    /* Find the single `&mut Vec<PlainStruct>` parameter; all other parameters must be plain scalars. */
    int vparam=-1; Text vec_name=NULL,elem_t=NULL;
    for (int i=0;i<fn->param_count;i++) {
        Value pv=lookup(g->vars,fn->params[i].name);
        if (!pv.code) return false;
        if (starts(pv.type,"&") && fn->params[i].type && fn->params[i].type->kind==TY_REF && fn->params[i].type->is_mut && generic(deref(g,pv).type,"Vec")) {
            if (vparam>=0) return false;
            Text et=elem(g,deref(g,pv).type);
            Item *ut=known(et)?user_type(g,et):NULL;
            if (!ut || ut->kind!=ITEM_STRUCT || ut->field_count<1 || ut->field_count>16 || has_refs(g,et,0)) return false;
            for (int f=0;f<ut->field_count;f++) {
                Text ft=type(g,ut->fields[f].type);
                if (!integer(ft) && !floating(ft) && !eq(ft,"bool")) return false;
            }
            vparam=i; vec_name=fn->params[i].name; elem_t=et;
        } else if (!integer(pv.type) && !floating(pv.type) && !eq(pv.type,"bool")) return false;
    }
    if (vparam<0) return false;
    int pos=0; Text n_name=NULL;
    if (pos<body->stmt_count && body->stmts[pos]->kind==STMT_LET && body->stmts[pos]->let_pat && body->stmts[pos]->let_pat->kind==PAT_IDENT &&
        !body->stmts[pos]->let_mut && !body->stmts[pos]->let_pat->is_mut && is_vec_len_call(g,body->stmts[pos]->let_init,vec_name)) {
        n_name=body->stmts[pos]->let_pat->name; pos++;
    }
    if (pos>=body->stmt_count) return false;
    /* Build unified list of remaining top-level expressions (stmts[pos..] plus optional tail_expr). */
    Expr *top_exprs[8]; int n_top=0;
    for (int t=pos;t<body->stmt_count;t++) {
        if (body->stmts[t]->kind!=STMT_EXPR || !body->stmts[t]->expr) return false;
        top_exprs[n_top++]=body->stmts[t]->expr;
    }
    if (body->tail_expr) top_exprs[n_top++]=body->tail_expr;
    if (n_top<1 || top_exprs[0]->kind!=EXPR_FOR) return false;
    Expr *fo=top_exprs[0],*fo_it=fo->for_iter?fo->for_iter:fo->lhs,*fo_body=loop_body(fo);
    if (!fo_it || fo_it->kind!=EXPR_RANGE || fo_it->range_inclusive || fo_it->op==TOK_DOTDOTEQ || fo_it->reversed) return false;
    if (!fo_it->lhs || fo_it->lhs->kind!=EXPR_INT || fo_it->lhs->int_val!=0 || !is_bound_n(g,fo_it->rhs,vec_name,n_name)) return false;
    if (!fo_body || fo_body->kind!=EXPR_BLOCK) return false;
    Expr *fi=NULL;
    if (fo_body->stmt_count==1 && !fo_body->tail_expr && fo_body->stmts[0]->kind==STMT_EXPR) fi=fo_body->stmts[0]->expr;
    else if (fo_body->stmt_count==0 && fo_body->tail_expr) fi=fo_body->tail_expr;
    if (!fi || fi->kind!=EXPR_FOR) return false;
    Expr *fi_it=fi->for_iter?fi->for_iter:fi->lhs,*ib=loop_body(fi);
    if (!fi_it || fi_it->kind!=EXPR_RANGE || fi_it->range_inclusive || fi_it->op==TOK_DOTDOTEQ || fi_it->reversed) return false;
    if (!fi_it->lhs || fi_it->lhs->kind!=EXPR_BINARY || fi_it->lhs->op!=TOK_PLUS || !fi_it->lhs->lhs || fi_it->lhs->lhs->kind!=EXPR_IDENT ||
        !eq(path(g,fi_it->lhs->lhs),fo->for_var) || !fi_it->lhs->rhs || fi_it->lhs->rhs->kind!=EXPR_INT || fi_it->lhs->rhs->int_val!=1) return false;
    if (!is_bound_n(g,fi_it->rhs,vec_name,n_name)) return false;
    if (!ib || ib->kind!=EXPR_BLOCK || ib->tail_expr || ib->stmt_count<2 || ib->stmt_count>24 || !runs_through(g,ib) || has_loop(ib)) return false;
    Text ivar=fo->for_var,jvar=fi->for_var;
    /* Find split point: `let ... = ... sqrt(...) ...;` preceded by pure lets reading `vec`, followed by writes to disjoint fields. */
    int split=-1;
    for (int i=0;i<ib->stmt_count;i++) {
        Stmt *st=ib->stmts[i]; bool saw_sqrt=false;
        if (st->kind==STMT_ITEM) return false;
        if (has_any_call(g,st->let_init,&saw_sqrt) || has_any_call(g,st->expr,&saw_sqrt)) return false;
        if (saw_sqrt) { if (split>=0 || st->kind!=STMT_LET || !st->let_pat || st->let_pat->kind!=PAT_IDENT || st->let_mut || st->let_pat->is_mut) return false; split=i; }
    }
    if (split<1) return false;
    Text rfields[16],wfields[16]; int nr=0,nw=0; bool used_v=false;
    for (int i=0;i<split;i++) {
        Stmt *st=ib->stmts[i];
        if (st->kind!=STMT_LET || !st->let_pat || st->let_pat->kind!=PAT_IDENT || st->let_mut || st->let_pat->is_mut || !st->let_init) return false;
        if (!collect_vec_fields(g,st->let_init,vec_name,ivar,jvar,false,rfields,&nr,16,&used_v)) return false;
    }
    /* Verify loop vars and phase-1 lets don't shadow parameters or each other, and split statement doesn't touch `vec`, `ivar`, or `jvar`. */
    if (eq(ivar,jvar) || (n_name && (eq(ivar,n_name) || eq(jvar,n_name)))) return false;
    for (int p=0;p<fn->param_count;p++) if (eq(ivar,fn->params[p].name) || eq(jvar,fn->params[p].name) || (n_name && eq(n_name,fn->params[p].name))) return false;
    for (int i=0;i<=split;i++) {
        Text nm=ib->stmts[i]->let_pat->name;
        if (eq(nm,ivar) || eq(nm,jvar) || (n_name && eq(nm,n_name))) return false;
        for (int p=0;p<fn->param_count;p++) if (eq(nm,fn->params[p].name)) return false;
        for (int k=0;k<i;k++) if (eq(nm,ib->stmts[k]->let_pat->name)) return false;
    }
    bool split_uses_v=false;
    if (!collect_vec_fields(g,ib->stmts[split]->let_init,vec_name,ivar,jvar,false,rfields,&nr,16,&split_uses_v) || split_uses_v) return false;
    if (mentions(ib->stmts[split]->let_init,ivar) || mentions(ib->stmts[split]->let_init,jvar)) return false;
    for (int i=split+1;i<ib->stmt_count;i++) {
        Stmt *st=ib->stmts[i];
        if (st->kind==STMT_LET) {
            if (!st->let_pat || st->let_pat->kind!=PAT_IDENT || !st->let_init) return false;
            Text nm=st->let_pat->name;
            if (eq(nm,ivar) || eq(nm,jvar) || eq(nm,vec_name) || (n_name && eq(nm,n_name))) return false;
            for (int p=0;p<fn->param_count;p++) if (eq(nm,fn->params[p].name)) return false;
            if (!collect_vec_fields(g,st->let_init,vec_name,ivar,jvar,false,rfields,&nr,16,&used_v)) return false;
        } else if (st->kind==STMT_EXPR && st->expr && st->expr->kind==EXPR_ASSIGN) {
            if (!collect_vec_fields(g,st->expr,vec_name,ivar,jvar,true,wfields,&nw,16,&used_v)) return false;
        } else return false;
    }
    if (!nr || !nw || part_is(g,body,is_asserted,NULL)) return false;
    for (int i=0;i<ib->stmt_count;i++) if (rebound(ib->stmts[i]->let_init,ivar,true) || rebound(ib->stmts[i]->let_init,jvar,true) || rebound(ib->stmts[i]->let_init,vec_name,false) || rebound(ib->stmts[i]->expr,ivar,true) || rebound(ib->stmts[i]->expr,jvar,true) || rebound(ib->stmts[i]->expr,vec_name,false)) return false;
    /* Verify read fields in 0..split-1 are strictly disjoint from write fields in split+1..end! */
    for (int r=0;r<nr;r++) for (int w=0;w<nw;w++) if (eq(rfields[r],wfields[w])) return false;
    /* Verify any trailing statements are plain `for i in 0..n` loops over `vec[i]` with no calls or inner loops. */
    for (int t=1;t<n_top;t++) {
        if (top_exprs[t]->kind!=EXPR_FOR) return false;
        Expr *tf=top_exprs[t],*ti=tf->for_iter?tf->for_iter:tf->lhs,*tb=loop_body(tf);
        if (!ti || ti->kind!=EXPR_RANGE || ti->range_inclusive || ti->op==TOK_DOTDOTEQ || ti->reversed) return false;
        if (!ti->lhs || ti->lhs->kind!=EXPR_INT || ti->lhs->int_val!=0 || !is_bound_n(g,ti->rhs,vec_name,n_name)) return false;
        if (!tb || tb->kind!=EXPR_BLOCK || tb->tail_expr || has_loop(tb) || !runs_through(g,tb)) return false;
        bool sw=false; if (has_any_call(g,tb,&sw) || sw || rebound(tb,tf->for_var,true) || rebound(tb,vec_name,false)) return false;
        Text tf_w[16]; int tnw=0; bool tuv=false;
        for (int k=0;k<tb->stmt_count;k++) {
            Stmt *ts2=tb->stmts[k];
            if (ts2->kind!=STMT_EXPR || !ts2->expr || ts2->expr->kind!=EXPR_ASSIGN) return false;
            if (!collect_vec_fields(g,ts2->expr,vec_name,tf->for_var,NULL,true,tf_w,&tnw,16,&tuv)) return false;
        }
    }
    /* Emit the small-N helper function into a scratch buffer and verify zero panics/drops. */
    Text ect=storage(g,elem_t),hname=fresh(g);
    StrBuf hbuf={0},*saved_out=g->out;
    Binding *saved_vars=g->vars; Drop *saved_drops=g->drops; Text saved_at=g->at_file; bool saved_dead=g->dead;
    struct Sure *saved_sure=g->sure; struct Stay *saved_stays=g->stays; int saved_indent=g->indent;
    g->out=&hbuf; g->indent=0; g->sure=NULL; g->stays=NULL; g->dead=false;
    StrBuf sig={0},call_args={0};
    sb_printf(&sig,"CLACK_INTO void %s(%s *CLACK_RESTRICT cl_b, const size_t cl_N",hname,ect);
    for (int i=0;i<fn->param_count;i++) {
        if (i==vparam) continue;
        Value pv=lookup(g->vars,fn->params[i].name);
        sb_printf(&sig,", %s %s",ctype(g,pv.type),pv.code);
        sb_printf(&call_args,", %s",pv.code);
    }
    sb_push_str(&sig,")");
    line(g,"%s {",sig.data); g->indent++;
    line(g,"%s cl_loc[8];",ect);
    line(g,"for (size_t cl_i = 0; cl_i < cl_N; ++cl_i) cl_loc[cl_i] = cl_b[cl_i];");
    line(g,"const size_t cl_NP = cl_N * (cl_N - 1) / 2;");
    if (n_name) bind(g,n_name,val("usize","cl_N"));
    /* Phase 1: emit 0..split-1 into per-pair stack arrays! */
    Text arr_names[24],arr_types[24]; int n_arr=0;
    StrBuf p1={0}; g->out=&p1; g->indent=3;
    Binding *v_base=g->vars;
    bind(g,ivar,val("usize","cl_i")); bind(g,jvar,val("usize","cl_j"));
    struct Sure su_i={.vec=vec_name,.index=ivar,.data="cl_loc"};
    struct Sure su_j={.vec=vec_name,.index=jvar,.data="cl_loc",.next=&su_i};
    g->sure=&su_j;
    bool ok=true;
    for (int i=0;i<split && ok;i++) {
        Stmt *st=ib->stmts[i];
        Text t=st->let_type?opened(g,type(g,st->let_type),st->let_type,false):NULL;
        Value rhs=eval(g,st->let_init,t);
        if (!rhs.type || (!floating(rhs.type) && !integer(rhs.type))) { ok=false; break; }
        Text an=fresh(g); arr_names[n_arr]=an; arr_types[n_arr]=rhs.type; n_arr++;
        line(g,"%s[cl_k] = %s;",an,rhs.code);
        bind(g,st->let_pat->name,val(rhs.type,fmt(g,"%s[cl_k]",an)));
    }
    /* Phase 2: flat 0..NP loop for the split statement (contains sqrt)! */
    StrBuf p2={0},p2_neon={0}; g->out=&p2; g->indent=2;
    g->vars=v_base; g->sure=NULL;
    for (int i=0;i<split && ok;i++) bind(g,ib->stmts[i]->let_pat->name,val(arr_types[i],fmt(g,"%s[cl_p]",arr_names[i])));
    Text split_arr=NULL,split_type=NULL;
    bool has_neon_p2=false;
    if (ok) {
        Stmt *st=ib->stmts[split];
        Text t=st->let_type?opened(g,type(g,st->let_type),st->let_type,false):NULL;
        Value rhs=eval(g,st->let_init,t);
        if (!rhs.type || !floating(rhs.type)) ok=false;
        else {
            split_arr=fresh(g); split_type=rhs.type; line(g,"%s[cl_p] = %s;",split_arr,rhs.code);
            if (eq(split_type,"f64")) {
                g->out=&p2_neon; g->indent=3;
                Text p1_names[24],loaded[24]={0}; for (int i=0;i<split;i++) p1_names[i]=ib->stmts[i]->let_pat->name;
                bool nok=true;
                Text nv=neon_f64x2_expr(g,st->let_init,p1_names,arr_names,arr_types,loaded,split,&nok);
                if (nok && nv) {
                    line(g,"cl_f64x2 cl_vres = %s;",nv);
                    line(g,"%s[cl_p] = cl_vres[0]; %s[cl_p + 1] = cl_vres[1];",split_arr,split_arr);
                    has_neon_p2=true;
                }
            }
        }
    }
    /* Phase 3: remaining statements split+1..end using cl_loc[cl_i], cl_loc[cl_j], and saved pair arrays! */
    StrBuf p3={0}; g->out=&p3; g->indent=3;
    g->vars=v_base; bind(g,ivar,val("usize","cl_i")); bind(g,jvar,val("usize","cl_j")); g->sure=&su_j;
    for (int i=0;i<split && ok;i++) bind(g,ib->stmts[i]->let_pat->name,val(arr_types[i],fmt(g,"%s[cl_k]",arr_names[i])));
    if (ok) bind(g,ib->stmts[split]->let_pat->name,val(split_type,fmt(g,"%s[cl_k]",split_arr)));
    for (int i=split+1;i<ib->stmt_count && ok;i++) {
        Stmt *st=ib->stmts[i];
        if (st->kind==STMT_LET) {
            Text t=st->let_type?opened(g,type(g,st->let_type),st->let_type,false):NULL;
            Value rhs=eval(g,st->let_init,t);
            if (!rhs.type || (!floating(rhs.type) && !integer(rhs.type))) { ok=false; break; }
            Text vn=fresh(g); line(g,"%s %s = %s;",ctype(g,rhs.type),vn,rhs.code);
            bind(g,st->let_pat->name,val(rhs.type,vn));
        } else discard(g,eval(g,st->expr,"()"));
    }
    /* Trailing loops over 0..cl_N */
    StrBuf pt={0}; g->out=&pt; g->indent=1;
    for (int t=1;t<n_top && ok;t++) {
        Expr *tf=top_exprs[t],*tb=loop_body(tf);
        g->vars=v_base; bind(g,tf->for_var,val("usize","cl_i"));
        struct Sure su_t={.vec=vec_name,.index=tf->for_var,.data="cl_loc"};
        g->sure=&su_t;
        line(g,"for (size_t cl_i = 0; cl_i < cl_N; ++cl_i) {"); g->indent++;
        for (int k=0;k<tb->stmt_count;k++) discard(g,eval(g,tb->stmts[k]->expr,"()"));
        g->indent--; line(g,"}");
    }
    /* Assemble helper body */
    g->out=&hbuf; g->indent=1;
    if (ok) {
        for (int i=0;i<n_arr;i++) line(g,"%s %s[28];",ctype(g,arr_types[i]),arr_names[i]);
        line(g,"%s %s[28];",ctype(g,split_type),split_arr);
        line(g,"for (size_t cl_i = 0; cl_i < cl_N; ++cl_i) {"); g->indent++;
        line(g,"for (size_t cl_j = cl_i + 1; cl_j < cl_N; ++cl_j) {"); g->indent++;
        line(g,"size_t cl_k = cl_i * (2 * cl_N - cl_i - 1) / 2 + (cl_j - cl_i - 1);");
        if (p1.data) sb_push_str(g->out,p1.data);
        g->indent--; line(g,"}"); g->indent--; line(g,"}");
        if (has_neon_p2) {
            line(g,"#if defined(__aarch64__) && defined(__ARM_NEON) && defined(__clang__) && __has_builtin(__builtin_elementwise_sqrt)");
            line(g,"{"); g->indent++;
            line(g,"typedef double cl_f64x2 __attribute__((vector_size(16)));");
            line(g,"size_t cl_p = 0;");
            line(g,"for (; cl_p + 1 < cl_NP; cl_p += 2) {");
            if (p2_neon.data) sb_push_str(g->out,p2_neon.data);
            line(g,"}");
            line(g,"for (; cl_p < cl_NP; ++cl_p) {");
            if (p2.data) sb_push_str(g->out,p2.data);
            line(g,"}");
            g->indent--; line(g,"}");
            line(g,"#else");
            line(g,"for (size_t cl_p = 0; cl_p < cl_NP; ++cl_p) {");
            if (p2.data) sb_push_str(g->out,p2.data);
            line(g,"}");
            line(g,"#endif");
        } else {
            line(g,"for (size_t cl_p = 0; cl_p < cl_NP; ++cl_p) {");
            if (p2.data) sb_push_str(g->out,p2.data);
            line(g,"}");
        }
        line(g,"for (size_t cl_i = 0; cl_i < cl_N; ++cl_i) {"); g->indent++;
        line(g,"for (size_t cl_j = cl_i + 1; cl_j < cl_N; ++cl_j) {"); g->indent++;
        line(g,"size_t cl_k = cl_i * (2 * cl_N - cl_i - 1) / 2 + (cl_j - cl_i - 1);");
        if (p3.data) sb_push_str(g->out,p3.data);
        g->indent--; line(g,"}"); g->indent--; line(g,"}");
        if (pt.data) sb_push_str(g->out,pt.data);
        line(g,"for (size_t cl_i = 0; cl_i < cl_N; ++cl_i) cl_b[cl_i] = cl_loc[cl_i];");
        g->indent--; line(g,"}\n");
    }
    if (ok && (g->drops!=saved_drops || (p1.data && may_panic(p1.data)) || (p2.data && may_panic(p2.data)) || (p3.data && may_panic(p3.data)) || (pt.data && may_panic(pt.data)))) ok=false;
    g->vars=saved_vars; g->drops=saved_drops; g->out=saved_out; g->indent=saved_indent;
    g->at_file=saved_at; g->dead=saved_dead; g->sure=saved_sure; g->stays=saved_stays;
    if (ok) {
        sb_push_str(&g->helpers,hbuf.data);
        Value vp=lookup(g->vars,vec_name);
        Text vd=deref(g,vp).code;
        StrBuf sw={0};
        sb_printf(&sw,"    switch (%s.len) {\n",vd);
        for (int k=2;k<=8;k++) sb_printf(&sw,"    case %d: %s((%s *)%s.data, %d%s); return;\n",k,hname,ect,vd,k,call_args.data?call_args.data:"");
        sb_push_str(&sw,"    default: break;\n    }\n");
        *out_switch=arena_strdup(&g->mem,sw.data);
        sb_free(&sw);
    }
    sb_free(&sig); sb_free(&call_args); sb_free(&p1); sb_free(&p2); sb_free(&p2_neon); sb_free(&p3); sb_free(&pt); sb_free(&hbuf);
    return ok;
}
/* Whether a pattern gives the name `n` to something, however deep in it. */
static bool pattern_names(const Pattern *p,Text n) {
    if (!p) return false;
    if (p->name && eq(p->name,n)) return true;
    for (int i=0;i<p->sub_count;i++) if ((p->subpats && pattern_names(p->subpats[i],n)) || (p->field_names && p->field_names[i] && eq(p->field_names[i],n))) return true;
    return false;
}
/* Check that every use of immutable `&Vec<T>` parameter `pidx` (`pname`) in `e` is only indexing `p[..]`, `.len()`, `.is_empty()`,
 * or passing `p` unchanged in slot `pidx` of a direct recursive call to `fn_name`. Sets `*saw_rec` when a self-call is seen.
 * The hoisted helper finds `p` by its name, so nothing else in the body may have that name: not a loop, a pattern, a closure or an item. */
static bool fast_vec_uses_ok(CG *g,Expr *e,Text fn_name,Text pname,int pidx,bool *saw_rec) {
    if (!e) return true;
    if (e->for_var && eq(e->for_var,pname)) return false;
    for (int i=0;i<e->closure_param_count;i++) if ((e->closure_params[i].name && eq(e->closure_params[i].name,pname)) || pattern_names(e->closure_params[i].pat,pname)) return false;
    for (int i=0;i<e->arm_count;i++) if (pattern_names(e->arms[i].pat,pname)) return false;
    if (e->kind==EXPR_INDEX && e->lhs && e->lhs->kind==EXPR_IDENT && e->lhs->path_len<2 && !e->lhs->names_item && eq(path(g,e->lhs),pname)) {
        return fast_vec_uses_ok(g,e->rhs,fn_name,pname,pidx,saw_rec);
    }
    if (e->kind==EXPR_METHOD_CALL && !e->arg_count && (eq(e->method_name,"len") || eq(e->method_name,"is_empty")) &&
        operand(e) && operand(e)->kind==EXPR_IDENT && operand(e)->path_len<2 && !operand(e)->names_item && eq(path(g,operand(e)),pname)) {
        return true;
    }
    if (e->kind==EXPR_CALL) {
        Expr *cf=e->callee?e->callee:e->lhs;
        bool is_self=cf && (cf->kind==EXPR_IDENT || cf->kind==EXPR_PATH) && eq(last(path(g,cf)),fn_name);
        if (is_self) {
            *saw_rec=true;
            for (int i=0;i<e->arg_count;i++) {
                if (i==pidx) {
                    Expr *a=e->args[i];
                    if (!a || a->kind!=EXPR_IDENT || a->path_len>=2 || a->names_item || !eq(path(g,a),pname)) return false;
                } else if (!fast_vec_uses_ok(g,e->args[i],fn_name,pname,pidx,saw_rec)) return false;
            }
            return true;
        }
    }
    if (e->kind==EXPR_IDENT && e->path_len<2 && !e->names_item && eq(path(g,e),pname)) return false;
    Expr *parts[]={e->lhs,e->rhs,e->callee==e->lhs?NULL:e->callee,e->cond,e->for_iter,e->then_branch,e->else_branch,e->tail_expr,e->invariant_expr};
    for (size_t i=0;i<sizeof(parts)/sizeof(parts[0]);i++) if (!fast_vec_uses_ok(g,parts[i],fn_name,pname,pidx,saw_rec)) return false;
    for (int i=0;i<e->arg_count;i++) if (!fast_vec_uses_ok(g,e->args[i],fn_name,pname,pidx,saw_rec)) return false;
    for (int i=0;i<e->field_count;i++) if (!fast_vec_uses_ok(g,e->fields[i].value,fn_name,pname,pidx,saw_rec)) return false;
    for (int i=0;i<e->arm_count;i++) if (!fast_vec_uses_ok(g,e->arms[i].guard,fn_name,pname,pidx,saw_rec) || !fast_vec_uses_ok(g,e->arms[i].body,fn_name,pname,pidx,saw_rec)) return false;
    for (int i=0;i<e->stmt_count;i++) {
        Stmt *st=e->stmts[i];
        if (st->kind==STMT_ITEM || pattern_names(st->let_pat,pname)) return false;
        if (!fast_vec_uses_ok(g,st->let_init,fn_name,pname,pidx,saw_rec) || !fast_vec_uses_ok(g,st->expr,fn_name,pname,pidx,saw_rec)) return false;
    }
    return true;
}
static size_t calls_of(Text body,Text name,StrBuf *out,Text instead);
static bool for_panics(Text at);
/* Hoist immutable `&Vec<Plain>` `.data` and `.len` into scalar register params for self-recursive functions (e.g. binarytrees::check),
 * and recursively unroll the hoisted helper so `.data`/`.len` stay in registers and duplicate bounds checks CSE cleanly! */
static bool fast_vec_recurse(CG *g,Item *fn,Text owner) {
    if (!speed_opt(g) || g->header || owner || g->whole || g->probing || g->fn_unsafe || fn->is_extern_c || fn->generic_count ||
        fn->is_cell || fn->is_async || fn->requires_count || fn->ensures_count || fn->swaps || fn->param_count<1 || fn->param_count>16 || g->drops) return false;
    uint32_t mask=0; Text elem_cts[16]={0};
    Text short_name=last(fn->name);
    for (int i=0;i<fn->param_count;i++) {
        Param *p=&fn->params[i];
        if (p->is_self || p->is_mut || p->lent || !p->type || p->type->kind!=TY_REF || p->type->is_mut) continue;
        Text pt=param_type(g,p,NULL);
        if (!list_pointer(pt)) continue;
        Text et=elem(g,pt+1);
        if (!restrict_ok(g,et,0)) continue;
        bool saw_rec=false;
        if (!fast_vec_uses_ok(g,fn->body,short_name,p->name,i,&saw_rec) || !saw_rec) continue;
        mask|=(1u<<i); elem_cts[i]=storage(g,et);
    }
    if (!mask) return false;
    /* Emit the hoisted helper into a scratch buffer, unroll it 3 levels deep, and place it in g->protos! */
    Text fname=fmt(g,"clack_fast_%s",symbol(g,fn,NULL));
    StrBuf hbuf={0},*saved_out=g->out;
    int saved_indent=g->indent; Drop *saved_drops=g->drops,*saved_rm=g->return_mark;
    struct Stay *saved_stays=g->stays; bool saved_dead=g->dead,saved_hr=g->has_return,saved_unwinds=g->unwinds;
    int saved_keeps=g->keeps; StrBuf saved_tops=g->tops;
    Text saved_at=g->at_file;
    StrBuf fsig={0},call_a={0};
    Text rt=ctype(g,g->ret);
    sb_printf(&fsig,"%s %s(",rt,fname);
    for (int i=0;i<fn->param_count;i++) {
        Param *p=&fn->params[i]; Value pv=lookup(g->vars,p->name);
        if (i) { sb_push_str(&fsig,", "); sb_push_str(&call_a,", "); }
        if (mask & (1u<<i)) {
            sb_printf(&fsig,"const %s *CLACK_RESTRICT cl_fd_%d, size_t cl_fl_%d",elem_cts[i],i,i);
            sb_printf(&call_a,"(const %s *)(*%s).data, (*%s).len",elem_cts[i],pv.code,pv.code);
            struct Stay *st=arena_alloc(&g->mem,sizeof(*st));
            *st=(struct Stay){.vec=p->name,.data=fmt(g,"cl_fd_%d",i),.len=fmt(g,"cl_fl_%d",i),.next=g->stays};
            g->stays=st;
        } else {
            sb_printf(&fsig,"%s %s",storage(g,pv.type),pv.code);
            sb_printf(&call_a,"%s",pv.code);
        }
    }
    sb_push_str(&fsig,")");
    g->out=&hbuf; g->indent=0; g->dead=false; g->has_return=false; g->unwinds=false; g->keeps=0; g->tops=(StrBuf){0};
    g->fast_self=fn; g->fast_self_name=fname; g->fast_mask=mask;
    line(g,"static %s;",fsig.data);
    size_t body_start=hbuf.len;
    line(g,"static %s {",fsig.data); g->indent++;
    size_t fast_top=hbuf.len;
    if (!empty(g->ret)) line(g,"%s cl_result = {0};",rt);
    g->return_mark=g->drops;
    Value tail=block(g,fn->body,g->ret);
    if (!g->dead) tail=given_up(g,tail);
    if (!empty(g->ret) && !eq(g->ret,"!") && !empty(tail.type)) line(g,"cl_result = %s;",transfer(g,tail).code);
    else discard(g,tail);
    leave(g,g->return_mark);
    if (g->has_return) line(g,"cl_return: ;");
    if (g->tops.len) sb_insert(&hbuf,fast_top,g->tops.data);
    if (g->unwinds) sb_insert(&hbuf,fast_top,"    bool cl_leaving = false;\n");
    if (g->keeps) sb_insert(&hbuf,fast_top,"    ClackKept **const cl_panic_at = &clack_kept;\n");
    sb_free(&g->tops);
    if (!empty(g->ret)) line(g,"return cl_result;");
    g->indent--; line(g,"}\n");
    g->fast_self=NULL; g->fast_self_name=NULL; g->fast_mask=0;
    /* Unroll the hoisted helper itself (same heuristic as unroll())! */
    if (!g->failed && hbuf.data) {
        Text sigp=strstr(hbuf.data+body_start,fmt(g,"%s(",fname)),bp=sigp?strchr(sigp,'{'):NULL;
        size_t sz=0;
        for (Text at=bp;at && *at;) { size_t ln=strcspn(at,"\n"); if (*at!='#' && !for_panics(at)) sz+=ln; at+=ln; if (*at) at++; }
        size_t ncalls=bp && sz<=2400?calls_of(bp,fname,NULL,NULL):0;
        int levels=0; for (size_t copies=ncalls,all=0;ncalls && levels<4 && (all+=copies*sz)<=48000;copies*=ncalls) levels++;
        if (levels>0) {
            Text params=arena_strndup(&g->mem,sigp+strlen(fname),(size_t)(bp-sigp)-strlen(fname));
            Text btext=arena_strdup(&g->mem,bp);
            Text ahead=arena_strndup(&g->mem,hbuf.data+body_start,(size_t)(bp-(hbuf.data+body_start)));
            Text inner=fname;
            hbuf.len=body_start; hbuf.data[body_start]=0;
            for (int lv=1;lv<=levels;lv++) {
                Text cn=fmt(g,"clack_level%d_%s",lv,fname);
                sb_printf(&hbuf,"CLACK_INTO %s %s%s",rt,cn,params);
                calls_of(btext,fname,&hbuf,inner); inner=cn;
            }
            sb_push_str(&hbuf,ahead); calls_of(btext,fname,&hbuf,inner);
        }
    }
    g->out=saved_out; g->indent=saved_indent; g->drops=saved_drops; g->return_mark=saved_rm;
    g->stays=saved_stays; g->dead=saved_dead; g->has_return=saved_hr; g->unwinds=saved_unwinds; g->keeps=saved_keeps; g->tops=saved_tops; g->at_file=saved_at;
    if (!g->failed && hbuf.data) {
        sb_push_str(&g->helpers,hbuf.data);
        if (empty(g->ret)) line(g,"%s(%s);",fname,call_a.data?call_a.data:"");
        else line(g,"return %s(%s);",fname,call_a.data?call_a.data:"");
        sb_free(&hbuf); sb_free(&fsig); sb_free(&call_a);
        return true;
    }
    sb_free(&hbuf); sb_free(&fsig); sb_free(&call_a);
    return false;
}
static void emit_once(CG *g,Item *fn,Text owner) {
    if (g->header && (!fn->is_pub || !fn->is_extern_c || !fn->is_no_mangle)) return;
    g->fn=fn; g->owner=owner; g->fn_unsafe=false; g->zero_vec=g->zero_end=g->zero_slot=g->hist_vec=NULL; g->vars=NULL; g->old=NULL; g->stop_mark=NULL; g->stop_label=NULL; g->keeps=0; if (g->tops.data) g->tops.data[g->tops.len=0]=0; g->lends=g->lends_from=NULL; g->births=0; g->written=false; g->return_vars=NULL; g->return_born=0; g->in_here=false; g->has_return=g->unwinds=g->dead=g->whole=g->calls=g->ending=false; g->at_file=NULL;
    if (!g->header) index_proofs(g, fn);
    g->fn_unsafe=fn->is_unsafe || (!g->header && fn->body && part_is(g,fn->body,is_unsafe_node,NULL));
    g->fast_self=NULL; g->fast_self_name=NULL; g->fast_mask=0;
    g->ret=ret_type(g,fn,owner); g->result_name="cl_result"; g->out_label="cl_return"; g->leaving="cl_leaving";
    Text sig=signature(g,fn,owner);
    bool exported = fn->is_pub && fn->is_extern_c && fn->is_no_mangle && fn->body && !g->header;
    Text seen=exported?"CLACK_EXPORT ":fn->is_extern_c || g->header || !fn->body?"":"CLACK_OWN ";  /* what stays in this file can be fitted to its callers */
    /* The C name is the declaration's own, so that one symbol may be declared with several signatures, as `objc_msgSend` is. */
    if (fn->is_c_static) {
        Text t=g->ret; if (!integer(t) && !floating(t) && !eq(t,"bool")) { error(g,fn->span,"a variable of C is a number or an address here"); return; }
        sb_printf(&g->protos,"extern %s clack_there_%s __asm__(\"%s%s\");\nstatic inline %s { return clack_there_%s; }\n",ctype(g,t),ident(g,last(fn->name)),eq(clack_cfg_os(),"macos")?"_":"",
            fn->link_name?fn->link_name:last(fn->source_name),sig,ident(g,last(fn->name)));
        return;
    }
    Text c_name=fn->link_name?fn->link_name:of_address(fn)?last(fn->name):NULL;
    if (c_name) c_name=wasm_symbol(g,fn,c_name);
    Text symbol_of=c_name?fmt(g," __asm__(\"%s%s\")",eq(clack_cfg_os(),"macos")?"_":"",c_name):"";
    sb_printf(&g->protos,"%s%s%s;\n",seen,sig,symbol_of);
    if (g->header || !fn->body) return;
    g->params=g->vars;
    directive(g,fn->span);
    line(g,"%s%s {",seen,sig); g->indent++;
    size_t start=g->out->len;
    if (one_body(g,fn,owner)) { g->indent--; line(g,"}\n"); return; }
    if (g->out->len>start) g->out->data[g->out->len=start]=0;  /* the copies it made ready are nobody's */
    size_t top=g->out->len;
    if (!fn->is_extern_c) for (int n=fn->param_count;n-->0;) {  /* the last one is dropped first */
        Binding *p=g->params; for (int i=0;p && i<n;i++) p=p->next;
        Param *of=&fn->params[fn->param_count-1-n];
        if (p && of->is_mut && !of->lent && given_text(of) && string(p->val.type) && only_reads(g,fn,fn->param_count-1-n)) {
            line(g,"%s = clack_str_part(%s, 0, %s.len);",p->val.code,p->val.code,p->val.code); p->val.seen=false; p->val.param=false;
        }
        if (p && !p->val.seen && !starts(p->val.code,"(*")) track(g,p->val);
    }
    if (fn->is_extern_c) own_params(g,fn);
    { int i=fn->param_count;
      for (Binding *p=g->params;p;p=p->next) if (--i>=0 && fn->params[i].is_mut && fn->params[i].type && fn->params[i].type->kind==TY_REF && (!fn->params[i].type->is_mut || mut_slice(fn->params[i].type)) && list_pointer(p->val.type)) {
          Text n=fresh(g); line(g,"ClackVec %s = *%s;",n,p->val.code);
          p->val.type=slice_of(g,p->val.type); p->val.code=n; p->val.param=false;
      } }
    if (!empty(g->ret)) line(g,"%s cl_result = {0};",ctype(g,g->ret));
    for (int i=0;i<fn->requires_count;i++) assertion(g,fn->requires_clauses[i],MIR_REQUIRE,"requires");
    bool needs_old=false;
    for (int i=0;i<fn->ensures_count;i++) if (!proved(g,fn->ensures_clauses[i],MIR_ENSURE,TOK_EOF,NULL,NULL)) needs_old=true;
    g->whole=needs_old;
    if (needs_old) {
        for (Binding *p=g->params;p;p=p->next) {
            Value x=copy(g,deref(g,p->val));
            discard(g,x); bind(g,p->name,x);
        }
        g->old=g->vars; g->vars=g->params;
    }
    if (fn->swaps && fn->param_count==2) {
        Text a=param_type(g,&fn->params[0],owner)+1; Value x=lookup(g->vars,fn->params[0].name),y=lookup(g->vars,fn->params[1].name);
        if (!empty(a)) line(g,"%s cl_kept = *%s; *%s = *%s; *%s = cl_kept;",storage(g,a),x.code,x.code,y.code,y.code);
    }
    if (starts(fn->source_name,"hint__black_box") && fn->param_count==1 && !empty(g->ret)) line(g,"CLACK_BLACK_BOX(&%s);",lookup(g->vars,fn->params[0].name).code);
    Text pw_sw=NULL;
    if (pairwise_fission(g,fn,owner,&pw_sw)) { if (g->opt && g->opt->facts && !g->header) clack_facts_add_pass(g->opt->facts, "pairwise_fission"); sb_push_str(g->out,pw_sw); }
    if (fast_vec_recurse(g,fn,owner)) { g->indent--; line(g,"}\n"); return; }
    if (fn->is_cell && fn->per_thread) {
        Text t=starts(g->ret,"&")?g->ret+1:g->ret,end=fmt(g,"%s__end",symbol(g,fn,owner)); bool drops=managed(g,t);
        if (drops) sb_printf(&g->protos,"static void %s(void *);\n",end);
        line(g,"static _Thread_local %s cl_cell; static _Thread_local char cl_there;",storage(g,t));
        line(g,"if (cl_there != 1) {"); g->indent++;
        line(g,"if (cl_there) clack_panic(\"a thread_local! is used while it is made\", %s);",loc(g,fn->body));
        line(g,"cl_there = 2;");
        line(g,"cl_cell = %s;",transfer(g,eval(g,operand(fn->body->tail_expr),t)).code);
        line(g,"cl_there = 1;");
        if (drops) line(g,"clack_at_thread_end(%s, &cl_cell);",end);
        g->indent--; line(g,"}");
        line(g,t==g->ret?"return clack_str_clone(cl_cell);":"return &cl_cell;"); g->indent--; line(g,"}\n");
        if (drops) {
            line(g,"static void %s(void *cl_x) {",end); g->indent++;
            drop(g,val(t,fmt(g,"(*(%s *)cl_x)",storage(g,t))));
            g->indent--; line(g,"}\n");
        }
        return;
    }
    if (fn->is_cell) {
        Text t=g->ret+(starts(g->ret,"&mut ")?5:starts(g->ret,"&")?1:0);  /* a `&String` is the text itself */
        line(g,"static %s cl_cell; static int64_t cl_once;",storage(g,t));
        line(g,"if (clack_once_first(&cl_once)) {"); g->indent++;
        line(g,"ClackKept cl_ok; clack_keep(NULL, &cl_ok, &cl_once, clack_once_poison);");
        size_t at=g->out->len; Text sl=g->stop_label; g->stop_label="cl_once_stop";
        line(g,"cl_cell = %s;",transfer(g,eval(g,operand(fn->body->tail_expr),t)).code);
        g->stop_label=sl;
        line(g,"clack_let_go(NULL, &cl_ok);");
        line(g,"clack_once_done(&cl_once);");
        if (g->out->data && strstr(g->out->data+at,"cl_once_stop")) {
            line(g,"goto cl_once_end;");
            line(g,"cl_once_stop: clack_let_go(NULL, &cl_ok); clack_once_reset(&cl_once); return %s;",t==g->ret?"clack_str_new()":"&cl_cell");
            line(g,"cl_once_end: ;");
        }
        g->indent--; line(g,"}");
        line(g,t==g->ret?"return clack_str_clone(cl_cell);":"return &cl_cell;"); g->indent--; line(g,"}\n");
        return;
    }
    g->return_mark=g->drops;
    Value tail=block(g,fn->body,g->probing?NULL:g->ret);
    if (g->probing) { if (!g->dead) g->probed=both(g,tail.type,g->probed); return; }
    if (!g->dead) tail=given_up(g,tail);
    if (!empty(g->ret) && !eq(g->ret,"!") && !empty(tail.type)) { stays_here(g,tail,fn->body->tail_expr?fn->body->tail_expr:fn->body); line(g,"cl_result = %s;",transfer(g,tail).code); }
    else discard(g,tail);
    leave(g,g->return_mark);
    g->dead=false;
    if (g->has_return) line(g,"cl_return: ;");
    if (g->tops.len) sb_insert(g->out,top,g->tops.data);
    if (g->unwinds) sb_insert(g->out,top,"    bool cl_leaving = false;\n");
    if (g->keeps) sb_insert(g->out,top,"    ClackKept **const cl_panic_at = &clack_kept;\n");
    g->vars=g->params; g->whole=true;
    if (!empty(g->ret)) {
        bind(g,"result",val(g->ret,"cl_result"));
        bind(g,"ret",val(g->ret,"cl_result"));
    }
    for (int i=0;i<fn->ensures_count;i++) assertion(g,fn->ensures_clauses[i],MIR_ENSURE,"ensures");
    leave(g,NULL);
    g->return_mark=NULL;
    if (eq(g->ret,"!")) line(g,"clack_panic(\"a function that never returns came to its end\", %s);",loc(g,fn->body));  /* who called it has no value to go on with */
    if (!empty(g->ret)) line(g,"return cl_result;");
    g->indent--; line(g,"}\n");
}
/* A small function that calls itself is put into itself a few levels deep: most of its calls are gone then, and with them what each
 * would save and restore. The C compiler does not do this by itself. The copies are named after it, and the innermost calls it. */
static size_t calls_of(Text body,Text name,StrBuf *out,Text instead) {
    size_t n=strlen(name),count=0; Text from=body,in=body;
    for (Text at=body;(at=strstr(at,name));at+=n) {
        for (;in<at;in++) {  /* not the ones in a text */
            if (*in!='"' && *in!='\'') continue;
            char quote=*in++; while (*in && *in!=quote) in+=*in=='\\' && in[1]?2:1;
        }
        if (in>at || at[n]!='(' || (at>body && (isalnum((unsigned char)at[-1]) || at[-1]=='_'))) continue;
        count++;
        if (!out) continue;
        sb_push_len(out,from,(size_t)(at-from)); sb_push_str(out,instead); from=at+n;
    }
    if (out) sb_push_str(out,from);
    return count;
}
/* A line that is only there for a panic, or empty: it says nothing of the size of a function. */
static bool for_panics(Text at) { at+=strspn(at," "); return *at=='\n' || starts(at,"ClackKept ") || starts(at,"clack_let_go("); }
static void unroll(CG *g,Item *fn,Text owner,size_t start) {
    enum { LEVELS=4, BODY=2400, ALL=48000 };
    if (!g->opt->release_mode || g->opt->opt_size || g->opt->disable_opts || g->header || !fn->body || fn->is_extern_c || !g->out->data) return;
    Text name=symbol(g,fn,owner),sig=strstr(g->out->data+start,fmt(g,"%s(",name)),body=sig?strchr(sig,'{'):NULL;
    size_t size=0;
    for (Text at=body;at && *at;) {  /* without the lines that only say where the source is */
        size_t n=strcspn(at,"\n"); if (*at!='#' && !for_panics(at)) size+=n;
        at+=n; if (*at) at++;
    }
    size_t calls=body && size<=BODY?calls_of(body,name,NULL,NULL):0;
    if (!calls) return;
    int levels=0;
    for (size_t copies=calls,all=0;levels<LEVELS && (all+=copies*size)<=ALL;copies*=calls) levels++;
    if (!levels) return;
    Text params=arena_strndup(&g->mem,sig+strlen(name),(size_t)(body-sig)-strlen(name)),text=arena_strdup(&g->mem,body);
    Text ahead=arena_strndup(&g->mem,g->out->data+start,(size_t)(body-(g->out->data+start))),ret=ctype(g,g->ret),inner=name;
    g->out->len=start; g->out->data[start]=0;
    for (int i=1;i<=levels;i++) {
        Text copy_name=fmt(g,"clack_level%d_%s",i,name);  /* names of the program begin with clack_user_ */
        sb_printf(g->out,"CLACK_INTO %s %s%s",ret,copy_name,params);
        calls_of(text,name,g->out,inner); inner=copy_name;
    }
    sb_push_str(g->out,ahead); calls_of(text,name,g->out,inner);
}
/* A small function that calls none of the program's is always put into its callers. */
static void into_callers(CG *g,Item *fn,size_t start) {
    enum { BODY=700 };
    if (!g->opt->release_mode || g->opt->opt_size || g->opt->disable_opts || g->header || !fn->body || fn->is_extern_c || g->calls || !g->out->data) return;
    Text sig=strstr(g->out->data+start,"CLACK_OWN "); size_t size=0;
    for (Text at=sig;at && *at;) {
        if (at>sig && at[-1]=='\n' && (*at=='#' || for_panics(at))) { at+=strcspn(at,"\n"); if (*at) at++; continue; }
        if (*at=='"') { for (at++;*at && *at!='"';at++) if (*at=='\\' && at[1]) at++; }  /* a name of a file may be long */
        size++; if (*at) at++;
    }
    if (sig && size<=BODY) sb_insert(g->out,(size_t)(sig-g->out->data)+strlen("CLACK_OWN "),"CLACK_SMALL ");
}
/* Until no type is open any more. Mostly that is once; each time more is known than before, so it ends. */
static void emit_fn(CG *g,Item *fn,Text owner) {
    mark_found(g,fn->body);
    StrBuf *parts[]={&g->forwards,&g->types,&g->protos,&g->helpers,&g->body};
    size_t was[5]; for (int i=0;i<5;i++) was[i]=parts[i]->len;
    DiagList *diags=g->diags; Def *defs=g->defs; Glue *glue=g->glue,*shows=g->shows,*writers=g->writers,*readers=g->readers,*ops=g->ops;
    int serial=g->serial=0; bool failed=g->failed; struct Kept *all_kept=g->all_kept;
    g->open=NULL;
    for (;;) {
        DiagList said={0};
        g->diags=diags?&said:NULL; g->failed=g->learnt=false;
        int fact_idx = -1;
        if (g->opt && g->opt->facts && !g->header) {
            const SourceFile *fsf = g->ss && fn->span.file_id >= 0 && fn->span.file_id < g->ss->count ? &g->ss->files[fn->span.file_id] : NULL;
            fact_idx = clack_facts_begin_fn(g->opt->facts, owner ? fmt(g, "%s::%s", owner, fn->name) : fn->name, fsf ? fsf->path : "", fn->span.line);
        }
        emit_once(g,fn,owner);
        bool left=false;
        for (Open *o=g->open;o;o=o->next) if (!o->type) left=true;
        if (!left && !g->learnt) {
            for (int i=0;i<said.count;i++) {
                const Diag *one=&said.items[i];
                if (one->fix.present) (one->fix.applies?diag_add_with_fix:diag_add_with_suggestion)(diags,one->level,one->code,one->span,one->message,one->note,one->fix.span,one->fix.replacement,one->fix.message);
                else diag_add(diags,one->level,one->code,one->span,one->message,one->note);
            }
            diag_free(&said);
            break;
        }
        if (fact_idx >= 0 && g->opt && g->opt->facts && g->opt->facts->fn_count > 0) {
            FnFact *drop_f = &g->opt->facts->fns[--g->opt->facts->fn_count];
            free(drop_f->name); free(drop_f->file);
            for (int fi = 0; fi < drop_f->pass_count; ++fi) free(drop_f->passes[fi]);
            free(drop_f->passes);
            for (int fi = 0; fi < drop_f->refusal_count; ++fi) { free(drop_f->refusals[fi].pass); free(drop_f->refusals[fi].reason); }
            free(drop_f->refusals);
            g->opt->facts->current_fn = -1;
        }
        if (!g->learnt) for (Open *o=g->open;o;o=o->next) if (!o->type) o->type=o->otherwise;
        diag_free(&said);
        for (int i=0;i<5;i++) if ((parts[i]->len=was[i]),parts[i]->data) parts[i]->data[was[i]]=0;
        forget_since(g,defs,glue);
        g->all_kept=all_kept; g->defs=defs; g->glue=glue; g->shows=shows; g->writers=writers; g->readers=readers; g->ops=ops; g->serial=serial;  /* what was cut off is written again */
        for (Def *d=defs;d;d=d->next) if (d->at>was[1]) d->complete=false;
    }
    g->diags=diags; g->failed|=failed;
    if (!g->failed) { unroll(g,fn,owner,was[4]); into_callers(g,fn,was[4]); }
    if (g->opt && g->opt->facts && !g->header && g->opt->facts->current_fn >= 0)
        clack_facts_end_fn(g->opt->facts, g->opt->facts->current_fn, g->body.len > was[4] ? g->body.len - was[4] : 0);
}
/* ---- A long program in parts ----
 * Each part has all types, all declarations and its share of the functions, and besides a copy of every small function that these
 * call, for the C compiler to put into its callers. Where the parts begin only depends on the program. */
typedef struct Piece { size_t from,len,weight; int own; bool exported,alone; int *calls; int call_count,call_cap,wanted; } Piece;
enum { UNIT=220000, SMALL=1600, MOST_UNITS=24 };
static size_t weight_of(Text s,size_t n) {  /* without the lines that only say where the source is */
    size_t w=0;
    for (size_t i=0;i<n;) { size_t k=0; while (i+k<n && s[i+k]!='\n') k++; if (s[i]!='#') w+=k; i+=k+1; }
    return w;
}
/* A variable in there that stays: the cell of a `static`. There is one of it, so there is no second copy of the function. */
static bool holds_static(Text s,size_t n) {
    for (size_t i=0;i+7<n;i++) {
        if (s[i]=='"') { for (i++;i<n && s[i]!='"';i++) if (s[i]=='\\') i++; continue; }
        if (s[i]=='s' && !strncmp(s+i,"static ",7) && (!i || !(isalnum((unsigned char)s[i-1]) || s[i-1]=='_')) && strncmp(s+i+7,"const ",6)) return true;
    }
    return false;
}
static void want_small(Piece *v,int i,int unit) {
    for (int k=0;k<v[i].call_count;k++) {
        Piece *c=&v[v[i].calls[k]];
        if (c->own==unit || c->wanted==unit+1 || c->exported || c->alone || c->weight>SMALL) continue;
        c->wanted=unit+1; want_small(v,v[i].calls[k],unit);
    }
}
static void divide(CG *g,Piece *v,Text *names,int n,Text head,Text tail,size_t tail_len) {
    size_t all=0; for (int i=0;i<n;i++) all+=v[i].weight=weight_of(g->body.data+v[i].from,v[i].len);
    for (int i=0;i<n;i++) v[i].alone=v[i].weight<=SMALL && holds_static(g->body.data+v[i].from,v[i].len);
    int units=(int)(all/UNIT)+1; if (units>MOST_UNITS) units=MOST_UNITS;
    if (units<2) return;
    size_t cap=64; while (cap<4*(size_t)n) cap*=2;
    int *table=arena_alloc(&g->mem,sizeof(int)*cap); memset(table,0,sizeof(int)*cap);
#define HASHED(h,s,len) uint32_t h=2166136261u; for (size_t q_=0;q_<(len);q_++) h=(h^(uint8_t)(s)[q_])*16777619u; h^=h>>15
    for (int i=0;i<n;i++) { HASHED(h,names[i],strlen(names[i])); size_t at=h&(cap-1); while (table[at]) at=(at+1)&(cap-1); table[at]=i+1; }
    size_t sum=0;
    for (int i=0;i<n;i++) {
        v[i].own=(int)(sum*(size_t)units/(all+1)); sum+=v[i].weight;
        Text s=g->body.data+v[i].from;
        for (size_t k=0;k<v[i].len;) {
            if (!isalpha((unsigned char)s[k]) && s[k]!='_') {
                if (s[k]=='"') { k++; while (k<v[i].len && s[k]!='"') k+=s[k]=='\\'?2:1; }
                else while (k<v[i].len && (isdigit((unsigned char)s[k]) && (isalnum((unsigned char)s[k+1])))) k++;
                k++; continue;
            }
            size_t len=0; while (k+len<v[i].len && (isalnum((unsigned char)s[k+len]) || s[k+len]=='_')) len++;
            HASHED(h,s+k,len);
            for (size_t at=h&(cap-1);table[at];at=(at+1)&(cap-1)) {
                int to=table[at]-1; if (strncmp(names[to],s+k,len) || names[to][len]) continue;
                if (to==i || (v[i].call_count && v[i].calls[v[i].call_count-1]==to)) break;
                if (v[i].call_count==v[i].call_cap) {
                    int *more=arena_alloc(&g->mem,sizeof(int)*(size_t)(v[i].call_cap=v[i].call_cap?2*v[i].call_cap:8));
                    if (v[i].call_count) memcpy(more,v[i].calls,sizeof(int)*(size_t)v[i].call_count);
                    v[i].calls=more;
                }
                v[i].calls[v[i].call_count++]=to; break;
            }
            k+=len;
        }
    }
    struct CUnits *out=g->opt->units;
    out->v=calloc((size_t)units,sizeof(*out->v)); if (!out->v) return;
    out->n=units;
    for (int u=0;u<units;u++) {
        StrBuf *b=&out->v[u];
        sb_push_str(b,"#define CLACK_OWN CLACK_PART\n"); sb_push_str(b,head);
        for (int i=0;i<n;i++) if (v[i].own==u && !(g->opt && g->opt->opt_size)) want_small(v,i,u);
        sb_push_str(b,"\n#undef CLACK_OWN\n#define CLACK_OWN CLACK_COPY\n#pragma push_macro(\"CLACK_SMALL\")\n#undef CLACK_SMALL\n#define CLACK_SMALL __attribute__((always_inline))\n");
        for (int i=0;i<n;i++) if (v[i].wanted==u+1) sb_push_len(b,g->body.data+v[i].from,v[i].len);
        sb_push_str(b,"\n#pragma pop_macro(\"CLACK_SMALL\")\n#undef CLACK_OWN\n#define CLACK_OWN CLACK_PART\n");
        for (int i=0;i<n;i++) if (v[i].own==u) sb_push_len(b,g->body.data+v[i].from,v[i].len);
        if (!u) sb_push_len(b,tail,tail_len);
    }
}
static bool attr(Item *it,Text n) {
    for (int i=0;i<it->attr_count;i++) if (eq(it->attrs[i].name,n)) return true;
    return false;
}
#include "sim_glue.h"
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
#include "proptest.h"
#include "wasm_glue.h"
static void entry(CG *g) {
    if (g->opt->wasm) wasm_glue(g);
    if (g->opt->system_heap && !g->header) line(g,"__attribute__((constructor)) static void clack_all_from_malloc(void) { clack_heap_system = true; }");
    int starts_=0;
    for (int i=0;i<g->p->fn_count;i++) if (g->p->all_fns[i]->is_start)
        line(g,"__attribute__((constructor)) static void clack_start%d(int argc, char **argv) { clack_rt_early(argc, argv); %s(); }",starts_++,symbol(g,g->p->all_fns[i],NULL));
    if (g->opt->staticlib_mode) return;
    Item *main_fn=function(g,"main");
    if (!main_fn && !g->opt->emit_bench_runner && !g->opt->emit_test_runner) {
        if (!g->opt->emit_c_header) error(g,(Span){0},"binary requires a main function");
        return;
    }
    StrBuf table={0}; bool tests=g->opt->emit_test_runner,benches=!tests && g->opt->emit_bench_runner;
    if (tests) test_runner(g,&table); else if (benches) bench_runner(g,&table);
    if (tests || benches) { g->needs_rt=true; line(g,"static const %s cl_table[] = {\n%s    { 0 }\n};",tests?"ClackCase":"ClackBench",table.data?table.data:""); sb_free(&table); }
    line(g,"int main(int argc, char **argv) {"); g->indent++;
    line(g,"clack_rt_init(argc, argv);");
    if (tests && g->sim) line(g,"clack_check_sim_asked = clack_sim_args(&argc, argv); clack_check_sim_takes = clack_sim_takes;");
    if (tests || benches) line(g,"return clack_%s_main(argc, argv, cl_table, (int)(sizeof(cl_table) / sizeof(cl_table[0])) - 1);",tests?"check":"bench");
    else {
        Text t=ret_type(g,main_fn,NULL);
        for (int i=0;i<g->p->fn_count && !(result(t) && string(arg(g,t,1)));i++) if (g->p->all_fns[i]->is_entry) main_fn=g->p->all_fns[i];
        exit_status(g,main_fn,false);
    }
    g->indent--; line(g,"}");
}
static void generate(CG *g,StrBuf *out,bool header) {
    g->header=header; g->defs=NULL; g->def_of=(SeenNames){0}; g->out=&g->body; g->needs_rt=!header;
    const SemaProgram *p=g->p;
    for (int i=0;i<p->struct_count;i++) {
        Item *it=p->all_structs[i];
        if (!header || it->is_repr_c) aggregate(g,it->name,it);
    }
    if (!header) {
        for (int i=0;i<p->enum_count;i++) aggregate(g,p->all_enums[i]->name,p->all_enums[i]);
        for (int i=0;i<p->extern_fn_count;i++) {
            Item *fn=p->all_extern_fns[i];
            int at=clack_named(&p->fns,fn->name);
            if (at<0 || p->all_fns[at]!=fn) emit_fn(g,fn,NULL);
        }
    }
    size_t loose=g->body.len;  /* what comes before the first function goes with the last lines */
    int n=0,methods=0; for (int i=0;i<p->impl_count;i++) methods+=p->all_impls[i]->method_count;
    int most=p->fn_count+methods+1+(g->mir?2*g->mir->func_count:0);
    Piece *v=arena_alloc(&g->mem,sizeof(*v)*(size_t)most); Text *names=arena_alloc(&g->mem,sizeof(*names)*(size_t)most);
#define PIECE(fn,owner) do { size_t at_=g->body.len; emit_fn(g,fn,owner); names[n]=symbol(g,fn,owner); v[n++]=(Piece){.from=at_,.len=g->body.len-at_,.exported=(fn)->is_extern_c}; } while (0)
    for (int i=0;i<p->fn_count;i++) {
        Item *fn=p->all_fns[i];
        if (!owner_of(g,fn)) PIECE(fn,NULL);
    }
    for (int i=0;i<p->impl_count;i++) {
        Item *impl=p->all_impls[i];
        for (int j=0;j<impl->method_count;j++) PIECE(impl->methods[j],impl->target_type);
    }
    for (struct Queued *q=header?NULL:g->queued;q;q=q->next) {  /* one task may start more of them */
        PIECE(q->task,q->owner);
        size_t at_=g->body.len; task_start(g,q->task,q->owner);
        names[n]=fmt(g,"cl_run_%s",symbol(g,q->task,q->owner)); v[n++]=(Piece){.from=at_,.len=g->body.len-at_};
    }
    size_t last_lines=g->body.len;
    if (!header) entry(g);
    sb_push_str(out,"/* Generated by Clack " CLACK_VERSION ". */\n");
    if (header) sb_push_str(out,"#ifndef CLACK_GENERATED_H\n#define CLACK_GENERATED_H\n#include <stddef.h>\n#include <stdint.h>\n#include <stdbool.h>\n");
    if (!header) sb_push_str(out,"#ifdef __GNUC__\n#pragma GCC diagnostic ignored \"-Wunused-variable\"\n#pragma GCC diagnostic ignored \"-Wunused-parameter\"\n"
        "#pragma GCC diagnostic ignored \"-Wunused-function\"\n#pragma GCC diagnostic ignored \"-Wunused-but-set-variable\"\n#pragma GCC diagnostic ignored \"-Wunused-label\"\n"
        "#pragma GCC diagnostic ignored \"-Wunused-value\"\n#endif\n#ifdef __clang__\n#pragma clang diagnostic ignored \"-Wparentheses-equality\"\n#endif\n");
    if (g->needs_rt) sb_push_str(out,"#include \"clack_rt.h\"\n");
    if (g->needs_rt && g->tasks && !header) sb_push_str(out,"static ClackKept **const cl_panic_at __attribute__((unused)) = NULL;\n");
    if (header) sb_push_str(out,"#ifdef __cplusplus\nextern \"C\" {\n#endif\n");
    StrBuf *sections[]={&g->forwards,&g->types,&g->protos,&g->helpers,&g->body};
    for (int i=0;i<5;i++) {
        StrBuf *s=sections[i];
        if (i==3 && g->sim && !header) simulated_calls(g,out);
        if (i==4 && !header && g->opt->units && !loose && !g->failed && s->len) divide(g,v,names,n,out->data,s->data+last_lines,s->len-last_lines);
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
    g.verify_opts=getenv("CLACK_VERIFY_OPTS")!=NULL;
    find_own_methods(&g);
    for (int i=0;i<sema->struct_count;i++) g.own_glue|=sema->all_structs[i]->on_drop || sema->all_structs[i]->on_clone;
    for (int i=0;i<sema->enum_count;i++) g.own_glue|=sema->all_enums[i]->on_drop || sema->all_enums[i]->on_clone;
    for (int i=0;mir && i<mir->func_count && !g.tasks;i++) g.tasks=starts(mir->funcs[i].name,"cl_task");
    for (int i=0;g.opt->emit_test_runner && i<sema->fn_count && !g.sim;i++) if (!sema->all_fns[i]->package && sema->all_fns[i]->is_test) for (int k=0;k<sema->all_fns[i]->attr_count;k++)
        g.sim|=sema->all_fns[i]->attrs[k].arg && ((eq(sema->all_fns[i]->attrs[k].name,"test") && *sema->all_fns[i]->attrs[k].arg) || strstr(sema->all_fns[i]->attrs[k].arg,"start_paused"));
    arena_init(&g.mem);
    if (out_c) generate(&g,out_c,false);
    if (out_h && g.opt->emit_c_header) generate(&g,out_h,true);
    arena_free(&g.mem);
    return !g.failed;
}
