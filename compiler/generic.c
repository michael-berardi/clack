/* Type parameters and traits. Works out which concrete types every generic item is used with, makes one plain copy of it for each, and
 * points every use at its copy. The later stages see functions, structs and enums without parameters, and check each of them as they
 * check any other: what is proved about a copy is proved about the code that runs.
 *
 * A generic function is also checked once with a stand-in for each parameter, a type of which only the bounds are known. That is where a
 * missing bound or a second use of a value that may not be copied is found, whatever the function is used with. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L  /* strdup */
#endif
#include "clack.h"
#include <ctype.h>
#include <stdarg.h>

typedef TypeExpr T;
typedef struct Table { const char **keys; void **values; int cap, count; } Table;
/* What the parameters in a type stand for. `up`: those of the impl, around those of the function. */
typedef struct Sub { char **names; T **types; int count; T *self; const struct Sub *up; T *trait; } Sub;  /* `trait`: whose `Self::Item` is meant */
typedef struct Impl {
    Item *it, *trait;
    T *of, *ref;            /* the type, and the trait with its arguments */
    bool assumed;           /* a bound of a stand-in: `ref` has the associated types */
    bool library;           /* only says what the library has */
    bool rest;              /* `impl<T> Future for T`: of what has no other */
    const char *head;       /* the name of the type it is for, once known to be the same for every use */
} Impl;
typedef struct Env { const char *name; T *type; struct Env *up; bool plain, twice; } Env;  /* `plain`: a number that is matched behind a `&`; later stages have it as the number itself; `twice`: a `&T` that is matched behind a `&`, so a `&&T` in Rust */
typedef enum { DO_NOTHING, DO_CALL, DO_METHOD, DO_VALUE, DO_CONST, DO_TYPE, DO_INDIRECT, DO_LEND, DO_KEEP, DO_CALLED, DO_NAME, DO_TASK, DO_CHANNEL } Do;
struct Site {
    Do what;
    Item *fn; Impl *im; Sub *sub; T *self;   /* the function, before a copy is made */
    T *type;                                  /* what a struct or a variant is of; of DO_METHOD: the receiver */
    T *from, *to;                             /* a value of one type goes where a `dyn` is wanted */
    struct Kept *kept;
    struct Env *env;                          /* of DO_TASK: the names around an arm of join! or select! */
};
typedef enum { WAIT_BOUND, WAIT_ASSOC, WAIT_METHOD, WAIT_FIELD, WAIT_TRY, WAIT_INDEX, WAIT_COLLECT, WAIT_PUT, WAIT_TASK } WaitFor;
typedef struct Wait {
    WaitFor what; T *of, *trait, *result; const char *name; Expr *e; Span at; const char *who;
    Env *env; T *ret; struct Kept *frame;    /* of a method with a closure, which is looked at once it is known what takes it */
    struct Wait *next;
} Wait;
typedef struct Work { Item *fn; T *self; struct Work *next, *from; const Item *like; const Sub *by; } Work;  /* `from`: what is being gone through where this is asked for */
/* `dyn Trait` is an enum of all types that are given as one: the first in a Box, the second by `&`, the third by `&mut`. An `fn(A) -> B` is
 * the fourth: an enum of the functions, and closures without anything around them, that are given as one. */
/* A closure that is a value: a struct of what it uses from around it, with one method, `call__`. A closure in a `let` that is only called
 * is none: closures.c writes it out. `value`: it is one; `uses`: closures that it is used in, and is a value if one of them is. */
typedef enum { READ, MUT, MOVE } How;
typedef struct Capture { const char *name; T *type; How how; bool lent; Expr *part; const char *of; } Capture;  /* `part`: it is `x.a` and no more of the variable `of` */
typedef struct Kept {
    Expr *e; Item *it, *in; T *type, *sig; Env *env; bool value, pointer, done; int kind;  /* kind: Fn, FnMut, FnOnce */
    struct Kept **uses; int use_count; struct Kept *frame;
    Capture *all; int count;
    struct Used *parts; bool split;  /* what it uses of variables that it does not use as a whole */
    struct Kept *next;
} Kept;
typedef struct Ask { Kept *of; const char *trait; Span at; T *type; } Ask;  /* `type`: of what goes to a thread */
typedef struct Dyn { T *type; Item *item[4], *call; T **of; int count; struct Dyn *next; } Dyn;
typedef struct DynFn { Dyn *of; int way; Item *fn, *like; T *trait; bool built; int seen; struct DynFn *next; } DynFn;
typedef struct {
    Arena *a; DiagList *d; SemaProgram *p; const GenericHost *h; const SourceSet *files;
    Table types, traits, made, owners;
    bool contract;                            /* `requires` or `ensures` is looked at */
    Impl **impls; int impl_count;
    Table by_method, by_trait;                /* lists of impls */
    Work *first, *last, *doing; int nested;
    Item *fn; T *self, *of_trait, *ret; Env *env; Wait *waits;
    T **trail; int trail_count; bool trailing; bool falling;  /* nothing more is said of a number: it is what one is without a type */
    T ***late; int late_count;                /* types that others still read as they are written: made plain at the very end */
    struct Named { Pattern *p; T *of; } *patterns; int pattern_count;
    const Item *like; const Sub *by;  /* what the function at hand is a copy of, and for which types */
    struct Untold { Stmt *let; T *type; } *untold; int untold_count;  /* a `let` without a type */
    Dyn *dyns; DynFn *dyn_fns; bool dyn_new;  /* there is one that needed() has not seen */
    Table names;                              /* those that are taken: `Owner::name`, `::name` */
    int library_file;
    Item **fns, **structs, **enums, **consts, **own; int fn_count, struct_count, enum_count, const_count, own_count;
    bool checking;                            /* the function at hand is one with stand-ins */
    Span *over;                               /* where copies are said to be, for what no file has */
    int serial, deep, asking;
    Table kept, again;                        /* closures by the name of their struct; those of a function whose result is found out first */
    Expr *asked;  /* whose method is looked for */
    Kept *all_kept, *frame; Ask *asks; int ask_count; bool held, quiet, first_look, outside;  /* `outside`: for a function in C */
    const char *once;                         /* the static whose get_or_init() is at hand */
    T *hint;                                  /* the `dyn Fn` that a closure goes into a box for */
    ModuleAst *library;
    T **ends; int end_count;                  /* what a body gives that never comes to its end: `()`, where nothing says more */
    struct Leaves { Expr *of; T *gives; struct Leaves *up; } *leaves;  /* the loops and labelled blocks around, and what `break` gives them */
    T *went;  /* what coerce() has made of an expression by `deref()` */
} G;
typedef struct Name { const char *name, *shown; struct Name *next; } Name;
static _Thread_local Name *shown_names;

static bool eq(const char *a, const char *b) { return a && b && !strcmp(a, b); }
static const char *last(const char *s) { const char *c = s ? strrchr(s, ':') : NULL; return c ? c + 1 : s; }
static void *grow(Arena *a, void *old, int n, size_t size) {
    if (n && (n & (n - 1))) return old;
    void *r = arena_alloc(a, size * (n ? 2 * (size_t)n : 1));
    if (n) memcpy(r, old, size * (size_t)n);
    return r;
}
#define ADD(v, n, x) do { (v) = grow(g->a, (v), (n), sizeof(*(v))); (v)[(n)] = (x); ++(n); } while (0)
#define NEW(t) ((t *)memset(arena_alloc(g->a, sizeof(t)), 0, sizeof(t)))
static char *fmt(G *g, const char *f, ...) {
    va_list v, w; va_start(v, f); va_copy(w, v);
    int n = vsnprintf(NULL, 0, f, w); va_end(w);
    char *s = arena_alloc(g->a, (size_t)n + 1);
    vsnprintf(s, (size_t)n + 1, f, v); va_end(v);
    return s;
}
static uint32_t hash(const char *s) { uint32_t h = 2166136261u; for (; *s; ++s) h = (h ^ (uint8_t)*s) * 16777619u; return h ^ h >> 15; }
static void **slot(G *g, Table *t, const char *key, bool add) {
    if (add && 2 * (t->count + 1) > t->cap) {
        Table n = {.cap = t->cap ? 2 * t->cap : 64};
        n.keys = memset(arena_alloc(g->a, sizeof(char *) * (size_t)n.cap), 0, sizeof(char *) * (size_t)n.cap);
        n.values = memset(arena_alloc(g->a, sizeof(void *) * (size_t)n.cap), 0, sizeof(void *) * (size_t)n.cap);
        for (int i = 0; i < t->cap; ++i) if (t->keys[i]) *slot(g, &n, t->keys[i], true) = t->values[i];
        *t = n;
    }
    if (!t->cap || !key) return NULL;
    uint32_t at = hash(key) & (uint32_t)(t->cap - 1);
    while (t->keys[at] && strcmp(t->keys[at], key)) at = (at + 1) & (uint32_t)(t->cap - 1);
    if (!t->keys[at]) { if (!add) return NULL; t->keys[at] = key; ++t->count; }
    return &t->values[at];
}
static void *get(G *g, Table *t, const char *key) { void **v = slot(g, t, key, false); return v ? *v : NULL; }
typedef struct List { Impl *im; struct List *next; } List;
static void enlist(G *g, Table *t, const char *key, Impl *im) {
    List **at = (List **)slot(g, t, key, true), *l = NEW(List);
    while (*at) at = &(*at)->next;
    l->im = im; *at = l;
}
static void error(G *g, Span at, const char *code, const char *msg, const char *note) {
    for (int i = 0; i < g->d->count; ++i) {
        const Diag *d = &g->d->items[i];
        if (d->level == DIAG_ERROR && d->span.file_id == at.file_id && d->span.start == at.start && eq(d->code, code)) return;
    }
    diag_add(g->d, DIAG_ERROR, code, at, msg, note);
}

/* ---- types ---- */
static const char INT[] = "{integer}", FLOAT[] = "{float}";
static T *resolve(T *t) { while (t && t->kind == TY_INFER && t->inner) t = t->inner; return t; }
static T *type(G *g, TypeKind k, const char *name, T *inner) { T *t = NEW(T); t->kind = k; t->name = (char *)name; t->inner = inner; return t; }
static T *named(G *g, const char *name, int n, T *a, T *b) {
    T *t = type(g, TY_NAMED, name, NULL);
    if (n) { t->args = arena_alloc(g->a, 2 * sizeof(T *)); t->args[0] = a; t->args[1] = b; t->arg_count = n; }
    return t;
}
static T *open(G *g, const char *kind) { return type(g, TY_INFER, kind, NULL); }
static T *unit(G *g) { return type(g, TY_TUPLE, NULL, NULL); }
static T *ref(G *g, T *t, bool mut) { T *r = type(g, TY_REF, NULL, t); r->is_mut = mut; return r; }
static T *plain(T *t) { t = resolve(t); while (t && t->kind == TY_REF) t = resolve(t->inner); return t; }
static bool is_open(T *t) { return !t || t->kind == TY_INFER; }
static bool is(T *t, const char *n) { return t && t->kind == TY_NAMED && eq(t->name, n); }
static bool integer(const char *n) {
    static const char *const all[] = {"i64","usize","i32","u8","u64","u32","i8","i16","i128","isize","u16","u128",NULL};
    for (int i = 0; n && all[i]; ++i) if (eq(n, all[i])) return true;
    return false;
}
static bool is_float(const char *n) { return eq(n, "f64") || eq(n, "f32"); }
/* How many bits a number type has; `usize` and `isize` have 16 for sure where something goes into them, and no fixed number beyond that. */
static int room(const char *n) { return eq(n + 1, "size") ? 17 : (int)strtol(n + 1, NULL, 10); }
static bool text(T *t) { return is(t, "String") || is(t, "str"); }
static bool textlike(const char *n) { return eq(n, "String") || eq(n, "str"); }
static bool number(T *t) { return t && ((t->kind == TY_NAMED && (integer(t->name) || is_float(t->name))) || (t->kind == TY_INFER && t->name && *t->name == '{')); }
static Item *type_item(G *g, T *t) { return t && t->kind == TY_NAMED ? get(g, &g->types, t->name) : NULL; }
/* Path and OsStr are texts with methods of their own; the later stages know them as String and &str. */
static bool textual(G *g, T *t) { Item *it = type_item(g, t); return it && it->is_text; }
static bool in_library(G *g, const Item *it) { return it && it->span.file_id == g->library_file; }
static bool stand_in(G *g, T *t) { Item *it = type_item(g, t); return it && it->check_only; }
static bool callable(const char *trait);
static void write_type(G *g, StrBuf *b, T *t) {
    t = resolve(t);
    if (!t) { sb_push_str(b, "()"); return; }
    switch (t->kind) {
    case TY_REF: sb_push_str(b, t->is_mut ? "&mut " : "&"); write_type(g, b, t->inner); return;
    case TY_SLICE: sb_push_str(b, "["); write_type(g, b, t->inner); sb_push_str(b, "]"); return;
    case TY_ARRAY: sb_push_str(b, "["); write_type(g, b, t->inner); if (t->arg_count) { sb_push_str(b, "; "); write_type(g, b, t->args[0]); sb_push_str(b, "]"); } else sb_printf(b, "; %lld]", (long long)t->array_len); return;
    case TY_INFER: sb_push_str(b, t->name && *t->name == '{' ? t->name : "_"); return;
    case TY_FNITEM: sb_printf(b, "fn %s", t->item->source_name ? t->item->source_name : t->item->name); break;
    case TY_FN: case TY_TUPLE:
        sb_push_str(b, t->kind == TY_FN ? "fn(" : "(");
        for (int i = 0; i < t->arg_count; ++i) { if (i) sb_push_str(b, ", "); write_type(g, b, t->args[i]); }
        if (t->kind == TY_TUPLE && t->arg_count == 1) sb_push_str(b, ",");
        sb_push_str(b, ")");
        if (t->kind == TY_FN && t->inner) { sb_push_str(b, " -> "); write_type(g, b, t->inner); }
        return;
    case TY_DYN: case TY_IMPL:
        sb_push_str(b, t->kind == TY_DYN ? "dyn " : "impl ");
        for (int i = 0; i < t->arg_count; ++i) { if (i) sb_push_str(b, " + "); write_type(g, b, t->args[i]); }
        return;
    case TY_BIND: sb_printf(b, "%s = ", t->name); write_type(g, b, t->inner); return;
    case TY_ASSOC: write_type(g, b, t->inner); sb_printf(b, "::%s", t->name); return;
    default:
        if (t->name && callable(t->name) && t->arg_count == 1 && resolve(t->args[0])->kind == TY_TUPLE) {
            T *in = resolve(t->args[0]); sb_push_str(b, last(t->name)); sb_push_str(b, "(");
            for (int i = 0; i < in->arg_count; ++i) { if (i) sb_push_str(b, ", "); write_type(g, b, in->args[i]); }
            sb_push_str(b, ")"); if (t->inner) { sb_push_str(b, " -> "); write_type(g, b, t->inner); }
            return;
        }
        { Item *it = type_item(g, t); sb_push_str(b, it && it->source_name ? it->source_name : t->name ? last(t->name) : "_"); }
    }
    if (!t->arg_count) return;
    sb_push_str(b, "<");
    for (int i = 0; i < t->arg_count; ++i) { if (i) sb_push_str(b, ", "); write_type(g, b, t->args[i]); }
    sb_push_str(b, ">");
}
static char *shown(G *g, T *t) { StrBuf b = {0}; write_type(g, &b, t); char *s = arena_strndup(g->a, b.data ? b.data : "", b.len); sb_free(&b); return s; }
/* The same with the names that are unique, to know one type from another. */
static void key_of(G *g, StrBuf *b, T *t) {
    t = resolve(t);
    if (!t) { sb_push_str(b, "()"); return; }
    sb_printf(b, "%d%s", (int)t->kind, t->is_mut ? "m" : "");
    if (t->kind == TY_DYN) {  /* `dyn a::T` is `dyn T`: a trait is known by its name alone */
        for (int i = 0; i < t->arg_count; ++i) { T one = *t->args[i]; one.name = (char *)last(one.name); sb_push_str(b, i ? "," : "<"); key_of(g, b, &one); }
        sb_push_str(b, ">"); return;
    }
    if (t->kind == TY_FNITEM) sb_printf(b, "%p", (void *)t->item);
    else if (t->name) sb_push_str(b, eq(t->name, "str") ? "String" : t->name);
    if (t->kind == TY_ARRAY) sb_printf(b, ";%lld", (long long)t->array_len);
    if (t->inner) { sb_push_str(b, "("); key_of(g, b, t->inner); sb_push_str(b, ")"); }
    for (int i = 0; i < t->arg_count; ++i) { sb_push_str(b, i ? "," : "<"); key_of(g, b, t->args[i]); }
    if (t->arg_count) sb_push_str(b, ">");
}
static bool same(G *g, T *a, T *b) {
    StrBuf x = {0}, y = {0}; key_of(g, &x, a); key_of(g, &y, b);
    bool r = eq(x.data, y.data); sb_free(&x); sb_free(&y); return r;
}
/* The number a `const N: usize` stands for is a type with that number as its name; an array whose length depends on one has it in `args`. */
static bool is_length(T *t) { return t && t->kind == TY_NAMED && t->name && isdigit((unsigned char)*t->name); }
static T *length_of(G *g, T *array) { return array->arg_count ? array->args[0] : named(g, fmt(g, "%lld", (long long)array->array_len), 0, NULL, NULL); }
/* A name for C: letters, digits and `_`. */
static char *flat(G *g, T *t) {
    char *s = shown(g, t), *out = arena_alloc(g->a, strlen(s) + 1), *to = out;
    if (!strncmp(s, "&mut ", 5)) { char *in = flat(g, resolve(t)->inner); return fmt(g, "refmut_%s", in); }
    if (*s == '&') return fmt(g, "ref_%s", flat(g, resolve(t)->inner));
    for (; *s; ++s) {
        if (isalnum((unsigned char)*s) || *s == '_') *to++ = *s;
        else if (to > out && to[-1] != '_') *to++ = '_';
    }
    while (to > out && to[-1] == '_') --to;
    *to = 0; return *out ? out : "unit";
}

/* ---- the same, or could it be? ---- */
static void bind(G *g, T *var, T *to) {
    if (to && !var->any_size && to->kind == TY_NAMED && eq(to->name, "str")) { T *own = NEW(T); *own = *to; own->name = "String"; to = own; }  /* what has a name has a size */
    var->inner = to;
    if (g->trailing) ADD(g->trail, g->trail_count, var);
}
static void undo(G *g, int mark) { while (g->trail_count > mark) g->trail[--g->trail_count]->inner = NULL; }
static bool within(T *t, T *var) {
    t = resolve(t);
    if (!t) return false;
    if (t == var || within(t->inner, var)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (within(t->args[i], var)) return true;
    return false;
}
static bool copies(G *g, T *t);
static T *element(T *t) {
    if (t && (t->kind == TY_SLICE || t->kind == TY_ARRAY)) return t->inner;
    return is(t, "Vec") && t->arg_count ? t->args[0] : NULL;
}
static bool shares(T *t);
/* `Arc<dyn Shape>` is an `Arc<Box<dyn Shape>>` here: see inst. */
static T *shared_as(G *g, T *t) {
    if (!shares(t) || !t->arg_count || !resolve(t->args[0])) return t;
    if (resolve(t->args[0])->kind == TY_SLICE) return named(g, t->name, 1, named(g, "Vec", 1, resolve(t->args[0])->inner, NULL), NULL);
    if (resolve(t->args[0])->kind != TY_DYN) return t;
    return named(g, t->name, 1, named(g, "Box", 1, t->args[0], NULL), NULL);
}
static bool unify(G *g, T *a, T *b) {
    a = resolve(a); b = resolve(b);
    if (!a) a = unit(g);
    if (!b) b = unit(g);
    if (a == b) return true;
    if (b->kind == TY_INFER && (a->kind != TY_INFER || (a->name && !b->name))) { T *t = a; a = b; b = t; }
    if (a->kind == TY_INFER) {
        if (a->name == INT && !(b->kind == TY_NAMED && (integer(b->name) || is_float(b->name))) && b->kind != TY_INFER) return false;
        if (a->name == INT && b->kind == TY_NAMED && is_float(b->name)) return false;
        if (a->name == FLOAT && b->kind != TY_INFER && !(b->kind == TY_NAMED && is_float(b->name))) return false;
        if (within(b, a)) return false;
        bind(g, a, b); return true;
    }
    if (shares(a) && shares(b)) { a = shared_as(g, a); b = shared_as(g, b); }
    if (a->kind == TY_ARRAY && b->kind == TY_ARRAY && (a->arg_count || b->arg_count) && !unify(g, length_of(g, a), length_of(g, b))) return false;
    if (a->kind == TY_ARRAY && b->kind == TY_ARRAY && !a->arg_count && !b->arg_count && a->array_len > 0 && b->array_len > 0 && a->array_len != b->array_len) return false;
    if (element(a) && element(b)) return unify(g, element(a), element(b));
    if (a->kind != b->kind) return false;
    switch (a->kind) {
    case TY_REF: return unify(g, a->inner, b->inner);
    case TY_PARAM: return eq(a->name, b->name);
    case TY_NAMED:
        if (text(a) && text(b)) return true;
        if (!eq(a->name, b->name)) return false;
        break;
    case TY_FNITEM: if (a->item != b->item) return false; break;
    case TY_DYN: if (!eq(last(a->args[0]->name), last(b->args[0]->name))) return false; break;
    case TY_BIND: case TY_ASSOC: if (!eq(a->name, b->name)) return false; break;
    default: break;
    }
    if (a->kind != TY_NAMED && a->arg_count != b->arg_count) return false;
    for (int i = 0; i < a->arg_count && i < b->arg_count; ++i) if (!unify(g, a->args[i], b->args[i])) return false;
    return a->kind == TY_FN || a->kind == TY_BIND || a->kind == TY_ASSOC || a->inner || b->inner ? unify(g, a->inner, b->inner) : true;
}
static bool try_unify(G *g, T *a, T *b) {
    bool was = g->trailing; int mark = g->trail_count; g->trailing = true;
    bool ok = unify(g, a, b);
    if (!ok) undo(g, mark);
    g->trailing = was; if (!was && ok) g->trail_count = mark;
    return ok;
}
static T *project(G *g, T *base, const char *name, T *trait, Span at);
static Item *trait_named(G *g, const char *n);
static Item *member(Item *it, const char *name, ItemKind kind);
/* A type of the program as it is written, with what its parameters stand for; every `_` is a question of its own. */
/* An `Arc`, an `Rc` or a `Weak` of the library. */
static bool shares(T *t) { t = resolve(t); return is(t, "Arc__std") || is(t, "Weak__std"); }
static T *inst(G *g, T *t, const Sub *s) {
    t = resolve(t);
    if (!t) return NULL;
    if (t->kind == TY_INFER) return t->name && *t->name == '{' ? t : eq(t->name, "_") ? open(g, NULL) : t;
    if (t->kind == TY_PARAM) {
        for (const Sub *u = s; u; u = u->up) for (int i = 0; i < u->count; ++i) if (eq(u->names[i], t->name)) return u->types[i];
        return t;
    }
    if (is(t, "Self")) {
        for (const Sub *u = s; u; u = u->up) if (u->self) return u->self;
        return g->self ? g->self : t;
    }
    if (t->kind == TY_ASSOC) {
        T *of = inst(g, t->inner, s), *tr = NULL;
        if (!t->of_trait && is(resolve(t->inner), "Self")) {
            for (const Sub *u = s; u && !tr; u = u->up) tr = u->trait;
            if (!s) tr = g->of_trait;
            if (tr && !member(trait_named(g, tr->name), t->name, ITEM_TYPE_ALIAS)) tr = NULL;
        }
        return project(g, of, t->name, t->of_trait ? inst(g, t->of_trait, s) : tr, t->span);
    }
    if (eq(t->name, "serde_json::Map")) t->name = "Map";  /* its other name */
    Item *it = type_item(g, t);
    int want = it && !it->check_only ? it->generic_count : 0;
    if (t->raw && t->points) { T *r = NEW(T); *r = *t; r->points = inst(g, t->points, s); return r; }
    if (!t->inner && !t->arg_count && !want) return t;
    T *r = NEW(T); *r = *t; r->inner = t->inner ? inst(g, t->inner, s) : NULL;
    if (t->arg_count > want && it) { error(g, t->span, "CL3003", "this type has fewer parameters than are given", it->source_name); r->arg_count = t->arg_count = want; }
    int n = t->arg_count > want ? t->arg_count : want;
    r->args = arena_alloc(g->a, sizeof(T *) * (size_t)(n + 1)); r->arg_count = n;
    for (int i = 0; i < t->arg_count; ++i) r->args[i] = inst(g, t->args[i], s);
    if (n == 1 && shares(t)) r->args[0] = shared_as(g, r)->args[0];  /* what is shared is behind a pointer of its own */
    for (int i = t->arg_count; i < n; ++i) {
        Sub sofar = {it->generics, r->args, i, r, NULL, NULL};
        r->args[i] = it->generic_defaults && it->generic_defaults[i] && t->arg_count ? inst(g, it->generic_defaults[i], &sofar) : open(g, NULL);
        for (int k = 0; k < it->any_size_count && !in_library(g, it); ++k) if (eq(it->any_size[k], it->generics[i]) && r->args[i]->kind == TY_INFER) r->args[i]->any_size = true;
    }
    return r;
}
static Sub *fresh(G *g, Item *it, T *self, const Sub *up) {
    Sub *s = NEW(Sub);
    *s = (Sub){it->generics, NULL, it->generic_count, self, up, NULL};
    if (it->generic_count) s->types = arena_alloc(g->a, sizeof(T *) * (size_t)it->generic_count);
    for (int i = 0; i < it->generic_count; ++i) s->types[i] = open(g, NULL);
    for (int i = 0; i < it->any_size_count && !in_library(g, it); ++i) for (int k = 0; k < it->generic_count; ++k) if (eq(it->generics[k], it->any_size[i])) s->types[k]->any_size = true;
    for (int i = 0; i < it->bound_count; ++i) if (it->bounds[i].of->kind == TY_PARAM && eq(last(it->bounds[i].trait->name), "Future"))
        for (int k = 0; k < it->generic_count; ++k) if (eq(it->generics[k], it->bounds[i].of->name)) s->types[k]->of_trait = it->bounds[i].trait;  /* what goes here is not run before it is waited for */
    return s;
}

/* ---- traits ---- */
static Item *trait_named(G *g, const char *n) { return get(g, &g->traits, last(n)); }
static Item *member(Item *it, const char *name, ItemKind kind) {
    for (int i = 0; it && i < it->method_count; ++i) if (it->methods[i]->kind == kind && eq(it->methods[i]->source_name ? it->methods[i]->source_name : it->methods[i]->name, name)) return it->methods[i];
    return NULL;
}
static bool derives(Item *it, const char *trait) {
    for (int i = 0; i < it->attr_count; ++i) {
        const char *s = eq(it->attrs[i].name, "derive") ? it->attrs[i].arg : NULL;
        while (s && *s) {
            size_t n = strcspn(s, ","); const char *w = s; size_t len = n;
            for (size_t k = 0; k < n; ++k) if (s[k] == ':') { w = s + k + 1; len = n - k - 1; }
            if (strlen(trait) == len && !strncmp(w, trait, len)) return true;
            s = s[n] ? s + n + 1 : NULL;
        }
    }
    return false;
}
/* ---- serde ---- */
static Item *serde_item(G *g, const char *n) {
    for (int i = 0; i < g->p->struct_count + g->p->enum_count; ++i) {
        Item *it = i < g->p->struct_count ? g->p->all_structs[i] : g->p->all_enums[i - g->p->struct_count];
        if (eq(it->module, "serde_json") && eq(it->source_name, n)) return it;
    }
    return NULL;
}
static T *serde_type(G *g, const char *n) { Item *it = serde_item(g, n); return it ? named(g, it->name, 0, NULL, NULL) : open(g, NULL); }
static bool json_value(G *g, T *t) { Item *it = type_item(g, plain(t)); return it && eq(it->module, "serde_json") && eq(it->source_name, "Value"); }
static bool callable(const char *trait) { trait = last(trait); return eq(trait, "Fn") || eq(trait, "FnMut") || eq(trait, "FnOnce"); }
typedef enum { NO, YES, NOT_KNOWN } Answer;
static Answer implements(G *g, T *of, T *trait, Sub **sub, Impl **found);
/* What the language itself says of a type: 1 yes, 0 no, -1 it does not decide this. */
static const char *not_copied(G *g, Kept *k, bool copy);
static int by_nature(G *g, T *of, const char *trait) {
    static const char *const marks[] = {"Send","Sync","Sized","Unpin","UnwindSafe","RefUnwindSafe",NULL};
    if (eq(trait, "Num__") || eq(trait, "Whole__") || eq(trait, "Int__") || eq(trait, "Float__") || eq(trait, "Native__")) {
        bool letter = is(of, "char"), whole = (of->kind == TY_INFER && of->name == INT) || (of->kind == TY_NAMED && integer(of->name)), real = (of->kind == TY_INFER && of->name == FLOAT) || (of->kind == TY_NAMED && is_float(of->name));
        return *trait == 'I' ? whole : *trait == 'W' ? whole || letter : *trait == 'F' ? real : eq(trait, "Num__") ? whole || real || letter : whole || real || letter || text(of) || is(of, "bool");
    }
    if (eq(trait, "Length__")) return is_length(of);
    static const char *const structural[] = {"Copy","Clone","Debug","PartialEq","Eq","Hash","Serialize","Deserialize",NULL};
    trait = last(trait);
    if (eq(trait, "DeserializeOwned")) trait = "Deserialize";
    for (int i = 0; marks[i]; ++i) if (eq(trait, marks[i])) return 1;
    bool shape = false;
    for (int i = 0; structural[i]; ++i) shape |= eq(trait, structural[i]);
    bool copy = eq(trait, "Copy");
    if (of->kind == TY_REF) {
        if (copy) return !of->is_mut;
        if (eq(trait, "Clone")) return !of->is_mut;
        static const char *const through[] = {"Debug","Display","PartialEq","Eq","Hash","PartialOrd","Ord","Error","Serialize",NULL};
        for (int i = 0; through[i]; ++i) if (eq(trait, through[i])) {
            T *in = resolve(of->inner);
            if (is_open(in) && !in->name) return -1;
            return implements(g, in, named(g, trait, 0, NULL, NULL), NULL, NULL) == YES;
        }
        return -1;
    }
    if (!shape) return -1;
    if (of->kind == TY_FNITEM || of->kind == TY_FN) return copy || eq(trait, "Clone");
    if (of->kind == TY_DYN) return -1;
    if (of->kind == TY_INFER) return !((eq(trait, "Eq") || eq(trait, "Hash")) && of->name == FLOAT);
    if (of->kind == TY_NAMED) {
        if ((eq(trait, "Eq") || eq(trait, "Hash")) && is_float(of->name)) return 0;
        if (number(of) || eq(of->name, "bool") || eq(of->name, "char") || eq(of->name, "!")) return 1;
        Item *it = type_item(g, of);
        if (it) {
            Kept *k = eq(trait, "Clone") ? get(g, &g->kept, it->name) : NULL;
            if (k) return !k->done || !not_copied(g, k, false);  /* before it is done, `answer` finds out whether it can */
            if (it->check_only) return -1;
            if (copy && it->is_copy) return 1;
            if (eq(it->module, "serde_json") && (eq(trait, "Serialize") || eq(trait, "Deserialize"))) return !eq(it->source_name, "Error");
            if (!derives(it, trait)) return -1;
            for (int i = 0; i < of->arg_count; ++i) if (!is_open(resolve(of->args[i])) && implements(g, resolve(of->args[i]), named(g, trait, 0, NULL, NULL), NULL, NULL) == NO) return 0;
            return 1;
        }
        if (copy && !eq(of->name, "Option") && !eq(of->name, "Result")) return 0;
        if ((eq(trait, "Serialize") || eq(trait, "Deserialize")) && (clack_is_sync_type(of->name) || eq(of->name, "JoinHandle"))) return 0;
    }
    if (copy && of->kind == TY_SLICE) return 0;
    if (of->inner && !is_open(resolve(of->inner)) && implements(g, resolve(of->inner), named(g, trait, 0, NULL, NULL), NULL, NULL) == NO) return 0;
    for (int i = 0; i < of->arg_count; ++i) if (!is_open(resolve(of->args[i])) && implements(g, resolve(of->args[i]), named(g, trait, 0, NULL, NULL), NULL, NULL) == NO) return 0;
    return 1;
}
static T *param_type(G *g, Param *p, const Sub *s, T *self);
static char *unique(G *g, const char *owner, const char *name);
static void show_as(G *g, const char *name, const char *text_);
static T *box_of(T *t) { t = resolve(t); return is(t, "Box") && t->arg_count ? resolve(t->args[0]) : NULL; }
static Kept *kept_of(G *g, T *t) { t = resolve(t); return g->kept.count && t && t->kind == TY_NAMED ? get(g, &g->kept, t->name) : NULL; }
/* `fn(A) -> B` */
static T *settled(G *g, T *t);
/* Why a closure cannot be copied, as `Clone` or `Copy` asks; NULL where it can. */
static const char *not_copied(G *g, Kept *k, bool copy) {
    for (int i = 0; i < k->count; ++i) {
        Capture *c = &k->all[i]; T *t = settled(g, c->type);
        if (c->lent ? c->how == MUT : !t || (t->kind == TY_REF ? t->is_mut : implements(g, t, named(g, copy ? "Copy" : "Clone", 0, NULL, NULL), NULL, NULL) != YES)) return c->name;
    }
    return NULL;
}
static bool pointer(T *t) { t = resolve(t); return t && t->kind == TY_FN && !t->name; }
/* The `Fn(A) -> B` of a `dyn` of it. */
static T *to_call(T *t) { t = resolve(t); return t && t->kind == TY_DYN && t->arg_count && callable(t->args[0]->name) ? t->args[0] : NULL; }
static bool signature(G *g, T *f, T **args, T **ret) {  /* of something that can be called */
    f = plain(f);
    Kept *k = kept_of(g, f); if (k) f = k->sig;
    if (box_of(f)) f = plain(box_of(f));
    T *said = to_call(f);
    if (said) { *args = said->arg_count ? resolve(said->args[0]) : unit(g); *ret = said->inner ? said->inner : unit(g); return true; }
    if (f && f->kind == TY_FN) { T *all = type(g, TY_TUPLE, NULL, NULL); all->args = f->args; all->arg_count = f->arg_count; *args = all; *ret = f->inner ? f->inner : unit(g); return true; }
    if (!f || f->kind != TY_FNITEM) return false;
    Sub s = {f->item->generics, f->args, f->item->generic_count, f->inner, NULL, NULL};
    T *all = type(g, TY_TUPLE, NULL, NULL);
    for (int i = 0; i < f->item->param_count; ++i) ADD(all->args, all->arg_count, param_type(g, &f->item->params[i], &s, f->inner));
    *args = all; *ret = f->item->ret_type ? inst(g, f->item->ret_type, &s) : unit(g);
    return true;
}
/* Whether a type is what an impl is written for to the letter: a `Vec`, an array and a part of a list are three types there, and so are
 * `String` and `str`, which else go for each other. */
static bool to_the_letter(T *a, T *b) {
    a = resolve(a); b = resolve(b);
    if (!a || !b || a->kind == TY_PARAM || a->kind == TY_INFER || b->kind == TY_INFER || a->kind == TY_ASSOC || b->kind == TY_ASSOC || b->kind == TY_PARAM) return true;
    if (a->kind != b->kind || (a->kind == TY_NAMED && !eq(a->name, b->name) && !eq(last(a->name), last(b->name)))) return false;
    for (int i = 0; a->kind != TY_ARRAY && i < a->arg_count && i < b->arg_count; ++i) if (!to_the_letter(a->args[i], b->args[i])) return false;
    return to_the_letter(a->inner, b->inner);
}
static bool written_for(Impl *im, T *of, T *trait) {
    if (!to_the_letter(im->of, of)) return false;
    for (int i = 0; trait && im->ref && i < trait->arg_count && i < im->ref->arg_count; ++i) if (trait->args[i]->kind != TY_BIND && !to_the_letter(im->ref->args[i], trait->args[i])) return false;
    return true;
}
/* The library that every program has, and what it has of Rust's `std`. */
static bool from_std(G *g, const Item *it) { return it && (in_library(g, it) || (g->p->library_file > 0 && it->span.file_id == g->p->library_file)); }
static T *trait_bind(T *trait, const char *name);
static Sub *match(G *g, Impl *im, T *of, T *trait) {
    if (im->assumed) {
        if (!unify(g, im->of, of)) return NULL;
        for (int i = 0, k = 0; trait && i < trait->arg_count; ++i) if (trait->args[i]->kind != TY_BIND) {
            while (k < im->ref->arg_count && im->ref->args[k]->kind == TY_BIND) ++k;
            if (k < im->ref->arg_count && !unify(g, im->ref->args[k++], trait->args[i])) return NULL;
        }
        return NEW(Sub);
    }
    T *on = resolve(of);
    if (im->head && on && (on->kind == TY_NAMED ? !eq(on->name, im->head) && !(text(on) && textlike(im->head)) :
        on->kind == TY_REF || on->kind == TY_TUPLE || on->kind == TY_DYN || on->kind == TY_PARAM || on->kind == TY_FN || on->kind == TY_FNITEM)) return NULL;  /* most are for another type: unify would say so */
    Sub *s = fresh(g, im->it, NULL, NULL);
    T *t = inst(g, im->of, s);
    T *for_ = resolve(im->of), *is_for = resolve(t);
    if (!im->head && for_ && for_->kind == TY_NAMED && is_for && is_for->kind == TY_NAMED && !is(for_, "Self") && eq(for_->name, is_for->name)) im->head = is_for->name;
    if (resolve(t)->kind == TY_REF && of->kind == TY_REF && (resolve(t)->is_mut ? !of->is_mut : of->is_mut && !in_library(g, im->it))) return NULL;  /* what a `&mut R` does, a `&` cannot */
    if (resolve(t)->kind == TY_REF && of->kind == TY_REF && !resolve(t)->is_mut && of->is_mut && resolve(t)->inner && resolve(resolve(t)->inner)->kind == TY_SLICE && im->trait && eq(im->trait->name, "Default")) return NULL;  /* an empty `&[T]` is no `&mut [T]` */
    if (im->trait && eq(im->trait->name, "Write__std")) {  /* a part of a list is written over, a list grows */
        T *to = resolve(t), *is_ = to->kind == TY_REF && of->kind == TY_REF ? resolve(of->inner) : of, *in = to->kind == TY_REF ? resolve(to->inner) : to; bool part = is_ && (is_->kind == TY_SLICE || is_->kind == TY_ARRAY);
        if (to->kind == TY_REF && of->kind == TY_REF && (part != (in->kind == TY_SLICE)) && (part || in->kind == TY_SLICE)) return NULL;
        if (to->kind != TY_REF && part && is(in, "Vec")) return NULL;
    }
    if (resolve(t)->kind != TY_INFER && of->kind == TY_INFER && of->name && !(number(resolve(t)))) return NULL;
    if (resolve(t)->kind == TY_ARRAY && of->kind != TY_ARRAY && !is_open(of)) return NULL;  /* a list is no array, */
    if (of->kind == TY_ARRAY && is(resolve(t), "Vec") && im->ref && (!from_std(g, im->it) || eq(last(im->ref->name), "Default"))) return NULL;  /* and an array not made like a list, nor has it what a program gives lists */
    if (im->trait && !from_std(g, im->it) && !written_for(im, of, trait))
        for (List *l = get(g, &g->by_trait, im->trait->name); l; l = l->next) if (l->im != im && !l->im->assumed && !from_std(g, l->im->it) && resolve(l->im->of)->kind != TY_PARAM && written_for(l->im, of, trait)) return NULL;
    if (!unify(g, t, of)) return NULL;
    s->self = of;
    T *r = im->ref ? inst(g, im->ref, s) : NULL; s->trait = r;
    for (int i = 0; trait && r && i < trait->arg_count && i < r->arg_count; ++i) if (trait->args[i]->kind != TY_BIND && !unify(g, r->args[i], trait->args[i])) return NULL;
    for (int i = 0; i < im->it->bound_count; ++i) {
        T *b = inst(g, im->it->bounds[i].of, s), *want = inst(g, im->it->bounds[i].trait, s);
        b = resolve(b);
        if (is_open(b) && !b->name) continue;
        if (implements(g, b, want, NULL, NULL) == NO) return NULL;
        for (int k = 0; k < want->arg_count; ++k) {  /* `I: Iterator<Item = &T>` says what T is */
            T *bind = want->args[k], *have = NULL; Sub *in = NULL; Impl *by = NULL;
            if (bind->kind != TY_BIND || implements(g, b, want, &in, &by) != YES || !by) continue;
            if (by->assumed) have = trait_bind(by->ref, bind->name);
            else { Item *is = member(by->it, bind->name, ITEM_TYPE_ALIAS); if (is) have = inst(g, is->value_type, in); }
            if (have && !unify(g, bind->inner, have)) return NULL;
        }
        T *args, *ret;
        if (callable(want->name) && signature(g, b, &args, &ret)) {  /* `F: Fn(A) -> B` says what B is */
            if (want->arg_count) try_unify(g, args, want->args[0]);
            try_unify(g, ret, want->inner ? want->inner : unit(g));
        }
    }
    return s;
}
static bool open_part(T *t);
/* Whether more than one impl fits as far as is known: `Convert<_>` of a type that has `Convert<String>` and `Convert<bool>`. */
static bool several(G *g, T *of, T *trait) {
    bool open_ = false; int fit = 0;
    for (int i = 0; i < trait->arg_count; ++i) open_ |= trait->args[i]->kind != TY_BIND && open_part(trait->args[i]);
    if (!open_) return false;
    for (List *l = get(g, &g->by_trait, last(trait->name)); l && fit < 2; l = l->next) { int mark = g->trail_count; if (match(g, l->im, of, trait)) ++fit; undo(g, mark); }
    return fit > 1;
}
/* What a String is made from: a `&str` or a `char`. */
static bool from_text(T *to, T *from) { return is(to, "String") && ((from->kind == TY_REF && text(resolve(from->inner))) || is(from, "char")); }
static bool widens(T *to, T *from) {
    if (to->kind != TY_NAMED || from->kind != TY_NAMED || !number(to)) return false;
    if (is(from, "bool")) return !is_float(to->name);
    if (is(from, "char")) return is(to, "u32") || is(to, "u64") || is(to, "u128");
    if (!number(from)) return false;
    int a = room(to->name), b = room(from->name);
    if (is_float(from->name)) return is_float(to->name) && a >= b;
    if (is_float(to->name)) return b < (a == 64 ? 53 : 24);
    if (a == 17) return b <= (*to->name == *from->name ? 16 : 8) && (*from->name == 'u' || *to->name == 'i');
    if (b == 17) return false;
    return *from->name == 'u' ? a > b : *to->name == 'i' && a > b;
}
static Answer implements(G *g, T *of, T *trait, Sub **sub, Impl **found) {
    of = resolve(of);
    const char *n = last(trait->name);
    if (eq(n, "DeserializeOwned")) { T *t = NEW(T); *t = *trait; t->name = "Deserialize"; trait = t; n = "Deserialize"; }
    if (found) *found = NULL;
    if (callable(n)) { T *a, *r; T *p = plain(of); return is_open(p) ? NOT_KNOWN : signature(g, p, &a, &r) ? YES : NO; }
    if (of->kind == TY_REF && eq(n, "AsRef")) return implements(g, of->inner, trait, sub, found);
    if (is_open(plain(of)) && !(plain(of) && plain(of)->name) && !g->trailing) return NOT_KNOWN;
    if (is(of, "Later__") && eq(n, "Future") && is_open(resolve(of->args[0]))) return NOT_KNOWN;  /* the closure in it says what it gives */
    if (++g->deep > 64) { --g->deep; return NO; }
    int nature = by_nature(g, of, n);
    if (nature >= 0) { --g->deep; return nature ? YES : NO; }
    if (of->kind == TY_DYN) {
        for (int i = 0; i < of->arg_count; ++i) if (eq(last(of->args[i]->name), n)) { --g->deep; return YES; }
        for (int i = 0; i < of->arg_count; ++i) { Item *t = trait_named(g, of->args[i]->name); for (int k = 0; t && k < t->bound_count; ++k) if (eq(last(t->bounds[k].trait->name), n)) { --g->deep; return YES; } }
    }
    bool was = g->trailing; g->trailing = true; Answer a = NO;
    if (sub && several(g, of, trait)) { g->trailing = was; if (!was) g->trail_count = 0; --g->deep; return NOT_KNOWN; }
    T *tries[3] = {of, NULL, NULL};
    if (of->kind == TY_INFER) { tries[0] = named(g, of->name == INT ? "i64" : "f64", 0, NULL, NULL); tries[1] = named(g, of->name == INT ? "i32" : "f32", 0, NULL, NULL); tries[2] = of; }
    if (of->kind == TY_INFER && sub && !g->falling) {  /* a number without a type: which one, the rest of the function may still say, unless one impl alone fits */
        int fit = 0; for (List *l = get(g, &g->by_trait, n); l && fit < 2; l = l->next) { if (l->im->rest) continue; int mark = g->trail_count; if (match(g, l->im, of, trait)) ++fit; undo(g, mark); }
        if (fit > 1) { g->trailing = was; if (!was) g->trail_count = 0; --g->deep; return NOT_KNOWN; }
        if (fit) { tries[0] = of; tries[1] = tries[2] = NULL; }
    }
    for (int k = 0; k < 3 && a == NO && tries[k]; ++k) for (List *l = get(g, &g->by_trait, n); l && a == NO; l = l->next) {
        if (l->im->rest) continue;
        int mark = g->trail_count;
        Sub *s = match(g, l->im, tries[k], trait);
        if (s && sub) { a = YES; *sub = s; if (found) *found = l->im; if (of->kind == TY_INFER && tries[k] != of) unify(g, of, tries[k]); break; }
        if (s) a = YES;
        undo(g, mark);
    }
    if (a == NO && eq(n, "Future") && !is_open(of) && of->kind != TY_FN && of->kind != TY_FNITEM && !kept_of(g, of)) for (List *l = get(g, &g->by_trait, n); l; l = l->next) if (l->im->rest) {
        Sub *s = match(g, l->im, of, NULL); a = YES; if (sub) *sub = s; if (found) *found = l->im;
    }
    if (a == NO && (eq(n, "Into") || eq(n, "From")) && trait->arg_count == 1) {  /* what every type has: `From<T> for T`, and `Into` where there is a `From` */
        T *to = resolve(eq(n, "Into") ? trait->args[0] : of), *from = resolve(eq(n, "Into") ? of : trait->args[0]);
        int mark = g->trail_count;
        if (eq(n, "Into") && !is_open(to) && is_open(from) && from->name) { Sub *is; g->trailing = was; a = implements(g, to, named(g, "From", 1, from, NULL), &is, NULL); g->trailing = true; }  /* `f(12)`: the one number it can be made from */
        else if (is_open(to) || is_open(from)) a = NOT_KNOWN;
        else if (from_text(to, from) || widens(to, from) || unify(g, to, from)) a = YES;
        else { undo(g, mark); if (eq(n, "Into")) a = implements(g, to, named(g, "From", 1, from, NULL), sub, found); }
    }
    g->trailing = was; if (!was) g->trail_count = 0;
    --g->deep;
    return a;
}
static void later(G *g, Wait w) { Wait *n = NEW(Wait); *n = w; Wait **at = &g->waits; while (*at) at = &(*at)->next; *at = n; }
static T *trait_bind(T *trait, const char *name) {
    for (int i = 0; trait && i < trait->arg_count; ++i) if (trait->args[i]->kind == TY_BIND && eq(trait->args[i]->name, name)) return trait->args[i]->inner;
    return NULL;
}
static T *assoc(G *g, T *base, const char *name, T *trait, Span at) {
    base = resolve(base);
    if (is_open(base) && !base->name) return NULL;
    if (trait) { Item *in = trait_named(g, trait->name); if (in && !member(in, name, ITEM_TYPE_ALIAS)) trait = NULL; }  /* `Self::Item` of a `trait DoubleEndedIterator: Iterator` is that of the other */
    Item *owner = type_item(g, base);
    if (owner && owner->kind == ITEM_ENUM && !trait) for (int i = 0; i < owner->variant_count; ++i) if (eq(owner->variants[i].name, name)) return base;
    if (base->kind == TY_DYN) for (int i = 0; i < base->arg_count; ++i) { T *b = trait_bind(base->args[i], name); if (b) return b; }
    for (int i = 0; i < g->p->trait_count; ++i) {
        Item *t = g->p->all_traits[i];
        if (!member(t, name, ITEM_TYPE_ALIAS) || (trait && !eq(last(trait->name), t->name))) continue;
        T *want = trait; Sub *s; Impl *im;
        if (!want) { want = named(g, t->name, 0, NULL, NULL); }
        Answer a = implements(g, base, want, &s, &im);
        if (a == NOT_KNOWN && is(base, "Later__")) return NULL;
        if (a != YES || !im) continue;
        if (im->assumed) { T *b = trait_bind(im->ref, name); if (b) return b; continue; }
        Item *is = member(im->it, name, ITEM_TYPE_ALIAS);
        if (is && g->asking > 64) { error(g, at, "CL3003", "what this type is hangs on itself", name); return open(g, NULL); }
        if (is) { ++g->asking; T *t = inst(g, is->value_type, s); --g->asking; return t; }
    }
    error(g, at, "CL3003", fmt(g, "`%s` has no associated type `%s`", shown(g, base), name), trait ? shown(g, trait) : NULL);
    return open(g, NULL);
}
static T *project(G *g, T *base, const char *name, T *trait, Span at) {
    T *t = assoc(g, base, name, trait, at);
    if (t) return t;
    t = open(g, NULL);
    later(g, (Wait){.what = WAIT_ASSOC, .of = base, .trait = trait, .name = name, .result = t, .at = at});
    return t;
}
/* `of` must implement `trait`, and what that says of associated types holds. False: not known yet. */
static bool open_part(T *t);
/* Whether it is or holds a number that has no type yet. */
static bool open_number(T *t) {
    t = resolve(t);
    if (!t || t->kind == TY_INFER) return t && t->name;
    if (open_number(t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (open_number(t->args[i])) return true;
    return false;
}
static void require(G *g, T *of, T *trait, Span at, const char *who);
static bool has_std_dir(T *t) {
    t = resolve(t);
    if (!t) return false;
    if (t->kind == TY_NAMED && t->name && (eq(t->name, "ReadDir__std") || eq(t->name, "DirEntry__std"))) return true;
    if (t->inner && has_std_dir(t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (has_std_dir(t->args[i])) return true;
    return false;
}
static bool oblige(G *g, T *of, T *trait, Span at, const char *who) {
    of = resolve(of);
    const char *n = last(trait->name);
    if (eq(n, "Sized") || eq(n, "Send") || eq(n, "Sync")) return true;
    if (callable(n)) {
        T *f = plain(of), *args, *ret;
        if (is_open(f)) return false;
        if (!signature(g, f, &args, &ret)) { error(g, at, "CL3003", fmt(g, "`%s` cannot be called; %s takes a function here", shown(g, of), who ? who : "this"), shown(g, trait)); return true; }
        if (kept_of(g, f)) { Ask a = {kept_of(g, f), n, at, NULL}; ADD(g->asks, g->ask_count, a); }
        T *want = trait->arg_count ? resolve(trait->args[0]) : unit(g);
        if (want->arg_count != args->arg_count) { error(g, at, "CL3006", fmt(g, "a function of %d is needed here, and this takes %d", want->arg_count, args->arg_count), shown(g, trait)); return true; }
        if (!try_unify(g, args, want) || !try_unify(g, ret, trait->inner ? trait->inner : unit(g))) {
            T *is = type(g, TY_FN, NULL, ret); is->args = args->args; is->arg_count = args->arg_count;
            error(g, at, "CL3003", fmt(g, "type mismatch: expected %s, found %s", shown(g, trait), shown(g, is)), NULL);
        }
        return true;
    }
    if (is_open(of) && !of->name) return false;
    if ((eq(n, "Clone") || eq(n, "Copy")) && kept_of(g, of)) { Ask a = {kept_of(g, of), eq(n, "Copy") ? "Copy" : "Clone", at, NULL}; ADD(g->asks, g->ask_count, a); a.of->value = true; return true; }  /* what it captures says */
    if (!trait_named(g, n) && !eq(n, "DeserializeOwned") && by_nature(g, of, n) < 0) { error(g, trait->span.line ? trait->span : at, "CL3003", "there is no trait of this name", n); return true; }
    Sub *s = NULL; Impl *im = NULL;
    Answer a = implements(g, of, trait, &s, &im);
    if (a == NOT_KNOWN) return false;
    if (a == NO) { const char *dir = has_std_dir(of) ? clack_std_dir_hint("DirEntry__std") : NULL; error(g, at, "CL3003", fmt(g, "`%s` does not implement `%s`", shown(g, of), shown(g, trait)), dir ? dir : who ? fmt(g, "`%s` asks for it", who) : NULL); return true; }
    for (int i = 0; i < trait->arg_count; ++i) if (trait->args[i]->kind == TY_BIND) {
        T *have = project(g, of, trait->args[i]->name, trait, at);
        if (!try_unify(g, have, trait->args[i]->inner)) error(g, at, "CL3003", fmt(g, "type mismatch: expected %s, found %s", shown(g, trait->args[i]), shown(g, have)), who);
    }
    /* What the impl asks for in turn says more: `Result<C, E>: FromIterator<Result<T, E>>` where `C: FromIterator<T>`, of a C that is known. */
    bool some = im && s && !im->assumed && open_part(trait);
    if (im && s && !im->assumed && (some || open_part(of))) for (int i = 0; i < im->it->bound_count; ++i) {
        T *b = resolve(inst(g, im->it->bounds[i].of, s)), *want = inst(g, im->it->bounds[i].trait, s);
        if (g->asking > 32) { error(g, at, "CL3003", fmt(g, "whether `%s` implements `%s` hangs on itself", shown(g, of), shown(g, trait)), "the impl for every type asks for what it gives; write it for `&T`, or for the types that are meant"); return true; }
        ++g->asking;
        if ((some && !is_open(b) && open_part(want)) || open_number(b) || (!is_open(b) && open_part(b))) require(g, b, want, at, who);  /* also `(Vec<_>, Vec<_>)` of an `unzip` */
        --g->asking;
    }
    return true;
}
static void require(G *g, T *of, T *trait, Span at, const char *who) {
    if (!oblige(g, of, trait, at, who)) later(g, (Wait){.what = WAIT_BOUND, .of = of, .trait = trait, .at = at, .who = who});
}
static void require_all(G *g, Item *it, const Sub *s, Span at) {
    const char *who = it->source_name ? it->source_name : it->name;
    for (int i = 0; it && i < it->bound_count; ++i) require(g, inst(g, it->bounds[i].of, s), inst(g, it->bounds[i].trait, s), at, who);
}

/* ---- which function is meant ---- */
typedef struct { Item *fn; Impl *im; Item *trait; Sub *sub; T *self; } Found;
static const char *source(const Item *it) { return it->source_name ? it->source_name : it->name; }
static Sub *trait_sub(G *g, Item *trait, T *self, T *ref_) {
    Sub *s = fresh(g, trait, self, NULL);
    for (int i = 0, k = 0; ref_ && i < ref_->arg_count && k < s->count; ++i) if (ref_->args[i]->kind != TY_BIND) s->types[k++] = ref_->args[i];
    T *t = named(g, trait->name, 0, NULL, NULL); t->args = s->types; t->arg_count = s->count; s->trait = t;
    return s;
}
/* `p.as_ref()` of a `P: AsRef<Path>`: what the bound says goes for every copy, whatever else the type can do. Where two parameters stand for
 * the same type, it is the one the variable was declared with that counts: `fs::write("a", "b")`. */
static const TypeExpr *declared_as(G *g) {
    if (!g->asked || g->asked->kind != EXPR_IDENT) return NULL;
    for (int i = 0; i < g->like->param_count; ++i) if (eq(g->like->params[i].name, g->asked->str_val)) {
        const TypeExpr *t = g->like->params[i].type; while (t && t->kind == TY_REF) t = t->inner;
        return t;
    }
    return NULL;
}
static T *bound_says(G *g, T *on, const char *trait) {
    if (!g->like) return NULL;
    const Item *from[2] = {g->like, g->like->of_impl}; const TypeExpr *said = declared_as(g);
    T *one = NULL; bool several_ = false;
    on = plain(on);
    for (int k = 0; k < 2; ++k) for (int i = 0; from[k] && i < from[k]->bound_count; ++i) {
        T *t = from[k]->bounds[i].trait, *of = from[k]->bounds[i].of;
        if (!eq(last(t->name), trait) || !t->arg_count || !same(g, plain(inst(g, of, g->by)), on)) continue;
        T *is = inst(g, t, g->by);
        if (said && of && said->kind == of->kind && eq(said->name, of->name)) return is;
        if (one && !same(g, one, is)) several_ = true;
        if (!one) one = is;
    }
    return several_ ? NULL : one;
}
static T *pointer_to(G *g, T *t);
static bool find_method(G *g, T *on, const char *name, T *trait, Found *f) {
    on = resolve(on);
    if (is_open(on) && !on->name) return false;
    if (on->kind == TY_DYN) for (int i = 0; i < on->arg_count; ++i) {
        Item *t = trait_named(g, on->args[i]->name);
        Item *m = member(t, name, ITEM_FN);
        T *at = on->args[i];
        for (int k = 0; t && !m && k < t->bound_count; ++k) if ((m = member(trait_named(g, t->bounds[k].trait->name), name, ITEM_FN))) { at = t->bounds[k].trait; t = trait_named(g, at->name); }
        if (m) { *f = (Found){m, NULL, t, trait_sub(g, t, on, at), on}; return true; }
    }
    T *tries[3] = {on, NULL, NULL};
    if (on->kind == TY_INFER) { tries[0] = named(g, on->name == INT ? "i64" : "f64", 0, NULL, NULL); tries[1] = named(g, on->name == INT ? "i32" : "f32", 0, NULL, NULL); tries[2] = on; }
    /* The traits of other packages come last: what a package calls is what it has itself, or the library. */
    for (int pass = trait ? 1 : 0; pass < (trait ? 2 : 3); ++pass) for (int k = 0; k < 3 && tries[k]; ++k) for (List *l = get(g, &g->by_method, name); l; l = l->next) {
        Impl *im = l->im; bool far = !trait && im->trait && im->trait->package && (!g->fn || im->trait->package != g->fn->package);
        if (im->rest || (im->trait != NULL) != (pass > 0) || (!trait && pass && far != (pass == 2)) || (trait && !eq(last(trait->name), im->trait->name))) continue;
        Item *own = im->assumed ? NULL : member(im->it, name, ITEM_FN);
        if (!pass && own && tries[k]->kind == TY_ARRAY && in_library(g, im->it) && !(own->param_count && own->params[0].is_self)) continue;  /* `Vec::new` makes no array */
        bool was = g->trailing; g->trailing = true; int mark = g->trail_count;
        T *of = tries[k];
        Sub *s = match(g, im, of, trait);
        if (!s) undo(g, mark);
        if (s && im->trait && im->trait->generic_count && !trait) {  /* which of the impls it is, the types around it say */
            undo(g, mark); T *said = bound_says(g, of, im->trait->name), *any = said ? said : named(g, im->trait->name, 0, NULL, NULL);
            if (!said) for (int q = 0; q < im->trait->generic_count; ++q) { T *o = open(g, NULL); ADD(any->args, any->arg_count, o); }
            if (several(g, of, any)) { g->trailing = was; if (!was) g->trail_count = 0; if (on->kind == TY_INFER && of != on) unify(g, on, of); *f = (Found){member(im->trait, name, ITEM_FN), NULL, im->trait, trait_sub(g, im->trait, on, any), on}; return true; }
            s = match(g, im, of, said);
        }
        g->trailing = was; if (!was) g->trail_count = 0;
        if (!s) continue;
        if (on->kind == TY_INFER && of != on && !im->library) unify(g, on, of);
        if (!trait && im->trait && eq(im->trait->name, "Borrow__std") && !im->assumed && pointer_to(g, on) && !bound_says(g, of, "Borrow__std")) continue;  /* `cell.borrow()` of an `Rc<RefCell<T>>` */
        s->self = on;
        *f = (Found){own ? own : member(im->trait, name, ITEM_FN), im, im->trait, own ? s : trait_sub(g, im->trait, on, im->assumed ? im->ref : inst(g, im->ref, s)), on};
        if (!own && !im->assumed) f->im = im;
        return true;
    }
    return false;
}

/* Which method it would be, and nothing said of the types: `once(0).chain(..)` is not that of `Read`, which would make the 0 a `u8`. */
static bool would_find(G *g, T *on, const char *n, T *trait, Found *f) {
    bool was = g->trailing; int mark = g->trail_count; g->trailing = true;
    bool yes = find_method(g, on, n, trait, f);
    undo(g, mark); g->trailing = was; if (!was) g->trail_count = 0;
    return yes;
}

/* ---- what an expression is ---- */
static T *infer(G *g, Expr *e, T *want);
static void part_by_steps(G *g, Expr *e);
/* The name of a thread_local!, which has a value only through what is asked of it. */
static bool names_thread_local(G *g, Expr *f);
static T *infer_any(G *g, Expr *e, T *want);
static T *use_found(G *g, Expr *e, Found *f, int skip, T *want, Do what);
static T *block(G *g, Expr *e, T *want);
static T *here(G *g, T **at);
static void solve(G *g);
static void fall_back(G *g);
static Expr *node(G *g, ExprKind k, Span at) { Expr *e = NEW(Expr); e->kind = k; e->span = at; return e; }
/* A name the compiler writes. A function of the library is meant wherever it is written: a package does not see it by its name alone. */
static Expr *name_expr(G *g, const char *n, Span at) {
    Expr *e = node(g, EXPR_IDENT, at); e->str_val = (char *)n;
    size_t len = strlen(n); Item *it = len > 2 && eq(n + len - 2, "__") ? get(g, &g->names, fmt(g, "::%s", n)) : NULL;
    if (it && it->kind == ITEM_FN && in_library(g, it)) e->names_item = true;
    return e;
}
static Expr *path_expr(G *g, const char *type_name, const char *n, Span at) {
    Expr *e = node(g, EXPR_PATH, at);
    e->path_segs = arena_alloc(g->a, 2 * sizeof(char *)); e->path_segs[0] = (char *)type_name; e->path_segs[1] = (char *)n; e->path_len = 2;
    e->str_val = fmt(g, "%s::%s", type_name, n);
    return e;
}
static Expr *call_expr(G *g, Expr *f, Expr *arg, Span at) {
    Expr *e = node(g, EXPR_CALL, at); e->callee = f;
    if (arg) ADD(e->args, e->arg_count, arg);
    return e;
}
static Expr *method_expr(G *g, Expr *on, const char *n, Expr *arg, Span at) {
    Expr *e = node(g, EXPR_METHOD_CALL, at); e->callee = on; e->method_name = e->str_val = (char *)n;
    if (arg) ADD(e->args, e->arg_count, arg);
    return e;
}
static Expr *unary(G *g, TokenKind op, bool mut, Expr *of) { Expr *e = node(g, EXPR_UNARY, of->span); e->op = op; e->is_mut_ref = mut; e->rhs = of; return e; }
/* What is in a Box: `b.v[0]`. */
static Expr *unboxed(G *g, Expr *b) {
    Expr *f = node(g, EXPR_FIELD, b->span), *i = node(g, EXPR_INDEX, b->span), *zero = node(g, EXPR_INT, b->span);
    f->lhs = b; f->method_name = f->str_val = "v"; f->in_pointer = true; zero->num_suffix = "usize"; i->lhs = f; i->rhs = zero;
    return i;
}
static Stmt *let_stmt(G *g, const char *n, bool mut, Expr *init);
static Expr *moved(G *g, Expr *e) { Expr *n = NEW(Expr); *n = *e; memset(e, 0, sizeof(*e)); e->span = n->span; return n; }
static Expr *operand(Expr *e) { return e->rhs ? e->rhs : e->lhs; }
static Expr *callee(Expr *e) { return e->callee ? e->callee : e->lhs; }
static const char *name_of(Expr *e) { return !e ? NULL : e->method_name ? e->method_name : e->path_len ? e->path_segs[e->path_len - 1] : e->str_val; }
static struct Site *site(G *g, Expr *e) { if (!e->site) e->site = NEW(struct Site); return e->site; }
static void let_name(G *g, const char *n, T *t) { if (!n || eq(n, "_")) return; Env *v = NEW(Env); *v = (Env){n, t, g->env, false, false}; g->env = v; }
static bool reaches(Env *all, Env *v) { while (all && all != v) all = all->up; return all != NULL; }
static Env *variable(G *g, const char *n) { Env *v = g->env; while (v && !eq(v->name, n)) v = v->up; return v; }
/* The variable n is named here; `value`: for more than to call it. */
static void used(G *g, const char *n, bool value) {
    Env *v = variable(g, n); Kept *k = v ? kept_of(g, plain(v->type)) : NULL;
    if (!k) return;
    k->value |= value;
    for (Kept *f = g->frame; f; f = f->frame) if (reaches(f->env, v)) ADD(k->uses, k->use_count, f);
}
static bool is_plain(G *g, Env *v) { T *in = v && v->plain ? plain(v->type) : NULL; return in && (number(in) || is(in, "bool") || is(in, "char")); }
static T *local(G *g, const char *n) { Env *v = variable(g, n); return v ? v->type : NULL; }
/* What a value stands for that is a Box or one of the library's own that work as it does: `v[0]` in it. */
static T *pointer_to(G *g, T *t) { t = resolve(t); if (box_of(t)) return box_of(t); Item *it = type_item(g, t); return it && it->is_pointer && t->arg_count ? resolve(t->args[0]) : NULL; }
static bool read_only_pointer(G *g, T *t) { Item *it = type_item(g, resolve(t)); return it && it->is_read_only; }
static bool has_dyn(T *t) {
    t = resolve(t);
    if (!t) return false;
    if (t->kind == TY_DYN || has_dyn(t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (has_dyn(t->args[i])) return true;
    return false;
}
static bool open_part(T *t);
static bool unsaid(T *t) {  /* a part of it may still turn out to be anything, or a number of any size */
    t = resolve(t);
    if (!t) return false;
    if (t->kind == TY_INFER || unsaid(t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (unsaid(t->args[i])) return true;
    return false;
}
static Dyn *dyn_of(G *g, T *t) {
    t = settled(g, t);
    for (Dyn *d = g->dyns; d; d = d->next) if (same(g, d->type, t)) return d;
    Dyn *d = NEW(Dyn); d->type = t; d->next = g->dyns; g->dyns = d;
    return d;
}
/* `of` is given as this `dyn`. What is not known yet waits for `to_dyn`. */
static void given_to(G *g, T *to, T *of, bool now) {
    if (!now && (unsaid(to) || unsaid(of))) return;
    Dyn *d = dyn_of(g, to); of = settled(g, of);
    for (int i = 0; i < d->count; ++i) if (same(g, d->of[i], of)) return;
    ADD(d->of, d->count, of); g->dyn_new = true;
}
/* The same type, as far as is known; a reference goes where the value itself is wanted and the other way round, as the later stages have it.
 * What does not fit is theirs to report: they know every rule and say so at the same place. */
static void meet(G *g, T *got, T *want) {
    got = resolve(got); want = resolve(want);
    if (!got || !want || try_unify(g, got, want)) return;
    if (got->kind == TY_REF && want->kind == TY_REF) { meet(g, got->inner, want->inner); return; }
    if (got->kind == TY_REF) { meet(g, got->inner, want); return; }
    if (want->kind == TY_REF) { meet(g, got, want->inner); return; }
    if (got->kind == want->kind && got->arg_count == want->arg_count && (got->kind != TY_NAMED || eq(got->name, want->name))) for (int i = 0; i < got->arg_count; ++i) meet(g, got->args[i], want->args[i]);
}
/* A number without a type is given as this `dyn`: it is the one that has the traits, and an i64 or f64 where more than one has them. */
static void number_for(G *g, T *of, T *dyn) {
    bool whole = of->name == INT; const char *const as[] = {whole ? "i64" : "f64", whole ? "i32" : "f32"};
    for (int i = 0; i < dyn->arg_count && is_open(resolve(of)); ++i) { Sub *s; implements(g, of, dyn->args[i], &s, NULL); }
    for (int k = 0; k < 2 && is_open(resolve(of)); ++k) {
        T *t = named(g, as[k], 0, NULL, NULL); bool has = true;
        for (int i = 0; i < dyn->arg_count; ++i) has &= implements(g, t, dyn->args[i], NULL, NULL) != NO;
        if (has) try_unify(g, of, t);
    }
    if (is_open(resolve(of))) try_unify(g, of, named(g, as[0], 0, NULL, NULL));
}
static bool ends(Expr *e);
/* `{ x }` of an `x: &&T` where a `&T` is wanted: whether its last value has become the `&T`. */
static bool end_fits(Expr *e, T *in) {
    if (e->kind != EXPR_BLOCK && e->kind != EXPR_UNSAFE) return false;
    Expr *end = e->tail_expr; if (!end) return false;
    if (end->kind == EXPR_BLOCK || end->kind == EXPR_UNSAFE) return end_fits(end, in);
    T *is = end->kind == EXPR_UNARY && end->op == TOK_STAR && end->known ? resolve((T *)end->known) : NULL;
    return is && is->kind == TY_REF && resolve(is->inner) && resolve(is->inner)->kind != TY_REF && resolve(in)->kind == TY_REF;
}
static bool value_branches(Expr *e) { return e->kind == EXPR_IF || e->kind == EXPR_MATCH || ((e->kind == EXPR_BLOCK || e->kind == EXPR_UNSAFE) && (e->tail_expr || e->then_branch)); }
/* A closure parameter that is written out where the function is called: `Fn(A) -> B` as closures.c has it. */
static T *closure_type(T *t) { t = plain(t); return t && t->kind == TY_FN && t->name ? t : NULL; }
static void library_fn(G *g, Expr *e, T *trait);
static void as_pointed(G *g, Expr *e, T *want) {
    T *w = resolve(want), *in = type(g, TY_TUPLE, NULL, NULL), *as = named(g, "Fn", 1, in, NULL);
    in->args = w->args; in->arg_count = w->arg_count; as->inner = w->inner; library_fn(g, e, as);
}
/* A `&str` in an option, a list or the like, where `want` has a `String`. */
static bool lent_inside(T *got, T *want) {
    got = resolve(got); want = resolve(want);
    if (!got || !want || want->kind == TY_REF) return false;
    if (got->kind == TY_REF) return !got->is_mut && text(want) && text(plain(got));
    if (element(got) && element(want)) return lent_inside(element(got), element(want));
    for (int i = 0; got->kind == want->kind && i < got->arg_count && i < want->arg_count; ++i) if (lent_inside(got->args[i], want->args[i])) return true;
    return false;
}
/* The value of `e` goes where a `want` is. */
static bool copies(G *g, T *t);
/* `b.v[0]` that is `*b`, or what a method takes by value: b is gone then, and nothing is left in it that would be dropped once more. */
static void out_of_box(G *g, Expr *e) {
    Expr *b = e->kind == EXPR_INDEX && e->lhs && e->lhs->kind == EXPR_FIELD && eq(name_of(e->lhs), "v") ? e->lhs->lhs : NULL; T *t = b ? resolve(b->known) : NULL, *in = box_of(t);
    if (!in || is_open(in) || in->kind == TY_DYN || copies(g, in) || (g->fn && in_library(g, g->fn) && box_of(g->self))) return;
    struct Site *s = e->site; Expr *now = method_expr(g, b, "out__", NULL, e->span); *e = *now; e->site = s; infer(g, e, NULL);
}
/* The name of a function is what closures.c calls. One of the library is compiled only where something names it here. */
static void by_name(G *g, Expr *e) {
    struct Site *s = e->site; if (!s || s->what != DO_VALUE) return;
    s->what = in_library(g, s->fn) && !s->fn->generic_count && !s->fn->is_method && !s->im ? DO_NAME : DO_NOTHING;
}
static void coerce(G *g, Expr *e, T *got, T *want) {
    got = resolve(got); want = resolve(want);
    if (!e || !got || !want) return;
    if (want->raw && want->points && got->kind == TY_REF && resolve(got->inner)) { T *a = resolve(got->inner), *b = resolve(want->points); if (a->kind == TY_INFER && b->kind == TY_NAMED && (integer(b->name) || is(b, "f64") || is(b, "f32"))) try_unify(g, a, b); }  /* `&mut n` for a `*mut i32`: n is an i32 */
    if (got->raw && got->points && (want->raw ? want->points != NULL : want->kind == TY_REF)) { T *a = resolve(got->points), *b = want->raw ? want->points : want->inner; if (is_open(a)) try_unify(g, a, b); return; }
    if (got->bytes && want->kind == TY_REF && !want->is_mut && element(resolve(want->inner))) { Expr *in = NEW(Expr); struct Site *s = e->site; *in = *e; in->known = got; *e = *unary(g, TOK_AMP, false, in); e->known = ref(g, got, false); e->site = s; in->site = s && in->kind != EXPR_IDENT ? s : NULL; if (in->site) e->site = NULL; return; }
    if (is(want, "Vec") && got->kind == TY_REF && !got->is_mut && resolve(got->inner)->kind == TY_SLICE && is(resolve(element(resolve(got->inner))), "u8") && element(want) && !e->starred && !(g->fn && in_library(g, g->fn))) {  /* `as_bytes()` was a list of its own before it was Rust's, and still is one where a list is wanted */
        T *of = resolve(element(want)); if (is(of, "u8") || is_open(of)) { meet(g, of, resolve(element(resolve(got->inner)))); Expr *in = NEW(Expr); struct Site *s = e->site; *in = *e; *e = *method_expr(g, in, "to_vec", NULL, e->span); in->site = s; infer(g, e, NULL); return; }
    }
    if (e->starred) out_of_box(g, e);
    if (pointer(want) && is_open(got) && !got->name && (e->kind == EXPR_PATH || (e->kind == EXPR_IDENT && !local(g, name_of(e))))) {  /* `f64::sqrt`, or a tuple struct */
        as_pointed(g, e, want); if (e->kind == EXPR_CLOSURE) { coerce(g, e, infer(g, e, want), want); return; }
    }
    if (want->kind == TY_FN && (got->kind == TY_FNITEM || (pointer(want) && kept_of(g, got)))) {
        T *args, *ret, *args_, *ret_;
        if (signature(g, got, &args, &ret) && signature(g, want, &args_, &ret_)) { meet(g, args, args_); meet(g, ret, ret_); }
        if (g->outside || !pointer(want)) { by_name(g, e); return; }
        if (value_branches(e)) return;
        if (kept_of(g, got)) { Ask a = {kept_of(g, got), "fn", e->span, NULL}; ADD(g->asks, g->ask_count, a); }
        given_to(g, want, got, false);
        struct Site *s = site(g, e); s->from = got; s->to = want; return;
    }
    if (want->kind == TY_REF && !want->is_mut && got->kind == TY_REF && e->kind == EXPR_IDENT && e->path_len < 2) {
        if (is_plain(g, variable(g, name_of(e)))) { meet(g, got, want); site(g, e)->what = DO_LEND; return; }
    }
    if (closure_type(want) && kept_of(g, plain(got))) { meet(g, kept_of(g, plain(got))->sig, closure_type(want)); return; }
    T *to = box_of(want), *from = box_of(got);
    bool boxed = to && to->kind == TY_DYN;
    if (!boxed && want->kind == TY_REF) { to = resolve(want->inner); from = got->kind == TY_REF ? resolve(got->inner) : got; }
    if (to && to->kind == TY_DYN && from && from->kind == TY_INFER && from->name) { number_for(g, from, to); from = resolve(from); }  /* `&5` */
    if (to && to->kind == TY_DYN && from && !is_open(from)) {
        if (value_branches(e)) return;  /* each branch did so for itself */
        if (from->kind == TY_DYN && (boxed || (got->is_mut == want->is_mut && !want->is_mut))) {  /* what one says of its types, the other says too */
            for (int i = 0; i < to->arg_count; ++i) for (int k = 0; k < from->arg_count; ++k) if (eq(to->args[i]->name, from->args[k]->name)) {
                meet(g, from->args[k], to->args[i]); if (from->args[k]->inner && to->args[i]->inner) meet(g, from->args[k]->inner, to->args[i]->inner);
            }
            return;
        }
        if (from->kind != TY_DYN && !(box_of(from) && box_of(from)->kind == TY_DYN)) {
            for (int i = 0; i < to->arg_count; ++i) require(g, from, to->args[i], e->span, shown(g, to));
            given_to(g, to, from, false);
        }
        struct Site *s = site(g, e); s->from = got; s->to = want;
        return;
    }
    for (T *in; want->kind == TY_REF && !want->is_mut && got->kind == TY_REF && (in = resolve(got->inner)) && in->kind == TY_REF && resolve(want->inner) && !is_open(resolve(want->inner)) && resolve(want->inner)->kind != TY_REF; got = in) {
        if (e->kind == EXPR_UNARY && e->op == TOK_AMP && !e->is_mut_ref) { Expr *of = operand(e); of->known = in; *e = *of; continue; }  /* `&v` of a `v` that is a `&T` */
        if (in->is_mut) {  /* `&mut v` of a `v` that is a `&mut T`: what it leads to is only looked at, `&*v` */
            bool lent = e->kind == EXPR_UNARY && e->op == TOK_AMP; Expr *of = lent ? operand(e) : unary(g, TOK_STAR, false, moved(g, e)); if (!lent) operand(of)->known = got;
            of->known = in; Expr *star = unary(g, TOK_STAR, false, of); star->known = in->inner;
            struct Site *s = e->site; *e = *unary(g, TOK_AMP, false, star); e->site = s; in = ref(g, in->inner, false); e->known = in; continue;
        }
        if (end_fits(e, in)) { e->known = in; continue; }  /* what is at the end of the block was taken out already */
        Expr *of = moved(g, e); of->known = got; *e = *unary(g, TOK_STAR, false, of); e->known = in;  /* a `&&T` where a `&T` is wanted */
    }
    for (T *in; want->kind == TY_REF && want->is_mut && got->kind == TY_REF && got->is_mut && (in = resolve(got->inner)) && in->kind == TY_REF && in->is_mut && resolve(want->inner) && !is_open(resolve(want->inner)) && resolve(want->inner)->kind != TY_REF; got = in) {
        bool lent = e->kind == EXPR_UNARY && e->op == TOK_AMP && e->is_mut_ref; Expr *of = lent ? operand(e) : unary(g, TOK_STAR, false, moved(g, e));  /* `&mut v` of a `v` that is a `&mut T`: `&mut *v` */
        if (!lent) operand(of)->known = got;
        of->known = in; Expr *star = unary(g, TOK_STAR, false, of); star->known = in->inner;
        struct Site *s = e->site; *e = *unary(g, TOK_AMP, true, star); e->site = s; e->known = in;
    }
    if (want->kind == TY_REF && got->kind == TY_REF && type_item(g, resolve(got->inner)) && !pointer_to(g, got->inner) && !is_open(resolve(want->inner)) && !try_unify(g, got->inner, want->inner)) {
        T *x = resolve(want->inner); Found f;
        if (x->kind != TY_DYN && find_method(g, resolve(got->inner), "deref", named(g, "Deref", 0, NULL, NULL), &f)) {  /* `&x` where a `&Target` is wanted */
            Expr *of = moved(g, e), *now = method_expr(g, of, want->is_mut ? "deref_mut" : "deref", NULL, of->span); of->known = got;
            if (want->is_mut && !find_method(g, resolve(got->inner), "deref_mut", named(g, "DerefMut", 0, NULL, NULL), &f)) { *e = *of; return; }
            now->unwritten = of->kind == EXPR_UNARY && of->op == TOK_AMP; T *to = use_found(g, now, &f, 1, NULL, DO_METHOD); now->known = to; *e = *now; coerce(g, e, to, want); g->went = want; return;
        }
    }
    if (want->kind == TY_REF && got->kind == TY_REF && pointer_to(g, got->inner) && !(want->is_mut && read_only_pointer(g, got->inner)) && !is_open(resolve(want->inner)) && !pointer_to(g, want->inner)) {
        T *in = pointer_to(g, got->inner);
        if (try_unify(g, in, want->inner)) { struct Site *s = site(g, e); s->from = got; s->to = want; g->went = want; return; }
    }
    if (shares(got) && shares(want) && got->arg_count && want->arg_count && box_of(want->args[0]) && box_of(want->args[0])->kind == TY_DYN && !box_of(got->args[0]) && !is_open(resolve(got->args[0]))) {
/* `{ let shared__ = e; let inside__: Box<dyn Shape> = arc__inside__(&shared__); arc__as_dyn__(shared__, inside__) }` */
        if (value_branches(e)) return;
        bool weak = is(got, "Weak__std"); struct Site *was = e->site; Expr *of = moved(g, e); Env *up = g->env; Span at = of->span; of->site = was;
        Stmt *let = let_stmt(g, "shared__", false, of); let_name(g, "shared__", got);
        Expr *in = call_expr(g, name_expr(g, weak ? "weak__inside__" : "arc__inside__", at), unary(g, TOK_AMP, false, name_expr(g, "shared__", at)), at);
        Stmt *inside = let_stmt(g, "inside__", false, in); inside->let_type = want->args[0]; ADD(g->late, g->late_count, &inside->let_type); coerce(g, in, infer(g, in, NULL), want->args[0]); let_name(g, "inside__", want->args[0]);
        Expr *now = call_expr(g, name_expr(g, weak ? "weak__as_dyn__" : "arc__as_dyn__", at), name_expr(g, "shared__", at), at); ADD(now->args, now->arg_count, name_expr(g, "inside__", at));
        infer(g, now, want); g->env = up;
        e->kind = EXPR_BLOCK; e->tail_expr = now; ADD(e->stmts, e->stmt_count, let); ADD(e->stmts, e->stmt_count, inside); e->known = want; return;
    }
    e->owned_copy = want->kind == TY_NAMED && !want->raw && (got->kind == TY_REF ? !got->is_mut : text(want));
    e->owned_copy |= got->kind != TY_REF && lent_inside(got, want);
    meet(g, got, want);
}
static T *give(G *g, Expr *e, T *want) {
    if (!e) return unit(g);
    if (pointer(want) && !e->known && e->kind == EXPR_PATH) as_pointed(g, e, want);
    T *t = infer(g, e, want); if (!want) { if (e->starred) out_of_box(g, e); return t; }
    T *went = g->went; g->went = NULL; coerce(g, e, t, want); if (g->went) t = g->went;  /* the end of a block that is there now is not taken there again */
    g->went = went; return t;
}

/* The type before the last `::`. `trait`: where that is a trait, and the type a question. */
static T *path_type(G *g, Expr *e, T **trait) {
    *trait = NULL;
    if (e->on_type) {
        T *t = inst(g, e->on_type, NULL);
        if (e->on_trait) *trait = inst(g, e->on_trait, NULL);
        else if (e->on_type->of_trait && e->on_type->kind != TY_ASSOC) *trait = inst(g, e->on_type->of_trait, NULL);
        return t;
    }
    if (e->path_len < 2 || e->names_item) return NULL;
    const char *n = e->path_segs[e->path_len - 2];
    if (eq(n, "Self")) return g->self;
    T *t = named(g, n, 0, NULL, NULL); t->span = e->span;
    if (get(g, &g->types, n)) return inst(g, t, NULL);
    if (number(t) || eq(n, "bool") || eq(n, "char") || eq(n, "String") || eq(n, "str")) return t;
    if (eq(n, "Vec") || eq(n, "Option")) return named(g, n, 1, open(g, NULL), NULL);
    if (eq(n, "Result")) return named(g, n, 2, open(g, NULL), open(g, NULL));
    if (eq(n, "Map")) return named(g, n, 2, named(g, "String", 0, NULL, NULL), open(g, NULL));
    for (Item *a = g->h->aliases; a; a = a->next_alias) if (eq(a->name, n)) return inst(g, a->value_type, NULL);
    if (trait_named(g, n)) { Item *tr = trait_named(g, n); T *r = named(g, tr->name, 0, NULL, NULL); Sub *s = fresh(g, tr, NULL, NULL); r->args = s->types; r->arg_count = s->count; *trait = r; return open(g, NULL); }
    return NULL;
}
static EnumVariant *variant_of(G *g, T *t, const char *n, Item **en) {
    Item *it = type_item(g, plain(t));
    if (en) *en = it;
    if (it && it->kind == ITEM_ENUM) for (int i = 0; i < it->variant_count; ++i) if (eq(it->variants[i].name, last(n))) return &it->variants[i];
    return NULL;
}
static Sub *type_sub(G *g, Item *it, T *t) {
    Sub *s = NEW(Sub); t = plain(t);
    *s = (Sub){it->generics, t->args, t->arg_count < it->generic_count ? t->arg_count : it->generic_count, t, NULL, NULL};
    return s;
}
static T *spelled(G *g, const char *s) {  /* what the library says of its functions */
    if (!s) return open(g, NULL);
    if (eq(s, "()")) return unit(g);
    if (eq(s, "_")) return open(g, NULL);
    size_t n = strcspn(s, "<"), len = strlen(s);
    if (n == len) return named(g, s, 0, NULL, NULL);
    T *t = named(g, arena_strndup(g->a, s, n), 0, NULL, NULL);
    int deep = 0; size_t from = n + 1;
    for (size_t i = from; i < len; ++i) {
        if ((s[i] == ',' || i + 1 == len) && !deep) { T *one = spelled(g, arena_strndup(g->a, s + from, i - from)); ADD(t->args, t->arg_count, one); from = i + 1; }
        else deep += s[i] == '<' ? 1 : s[i] == '>' ? -1 : 0;
    }
    return t;
}
static T *fn_value(G *g, Item *fn, Sub *s, T *self) { T *t = type(g, TY_FNITEM, NULL, self); t->item = fn; t->args = s->types; t->arg_count = s->count; return t; }
static T *param_type(G *g, Param *p, const Sub *s, T *self) {
    if (!p->is_self) return inst(g, p->type, s);
    T *t = p->type ? inst(g, p->type, s) : self;
    return p->self_ref && t && resolve(t)->kind != TY_REF ? ref(g, t, p->self_mut) : t;
}
static Item *fn_copy(G *g, Item *like, Sub *s, T *self, bool no_body, const char *trait, Span at);
static void work(G *g, Item *fn, T *self);
static Expr *copy_expr(G *g, Expr *e, const Sub *s, bool free_);
static bool hidden(T *t) { t = resolve(t); return t && t->kind == TY_IMPL; }
/* `-> impl Trait`: the type is what the body gives. That is found out on a copy of the body, and written where the `impl` was. */
/* What a function gives as `impl Iterator`: a chain over a list is a list here, and is handed on one by one. */
static void given_one_by_one(G *g, Expr *e, bool value) {
    if (!e || e->kind == EXPR_CLOSURE) return;
    if (value && e->kind != EXPR_BLOCK && e->kind != EXPR_IF && e->kind != EXPR_MATCH && e->kind != EXPR_RETURN && e->kind != EXPR_UNSAFE) {
        given_one_by_one(g, e, false); Expr *of = moved(g, e); *e = *call_expr(g, name_expr(g, "each_of__", of->span), of, of->span); return;
    }
    if (e->kind == EXPR_RETURN) { given_one_by_one(g, operand(e), true); return; }
    Expr *parts[] = {e->lhs, e->rhs, e->callee, e->cond, e->for_iter, e->tail_expr, e->then_branch, e->else_branch};
    bool on = value && (e->kind == EXPR_BLOCK || e->kind == EXPR_IF || e->kind == EXPR_UNSAFE);
    for (int i = 0; i < 8; ++i) { bool seen = false; for (int k = 0; k < i; ++k) seen |= parts[k] == parts[i]; if (!seen) given_one_by_one(g, parts[i], on && i > 4); }
    for (int i = 0; i < e->arg_count; ++i) given_one_by_one(g, e->args[i], false);
    for (int i = 0; i < e->stmt_count; ++i) { given_one_by_one(g, e->stmts[i]->let_init, false); given_one_by_one(g, e->stmts[i]->expr, false); }
    for (int i = 0; i < e->arm_count; ++i) { given_one_by_one(g, e->arms[i].guard, false); given_one_by_one(g, e->arms[i].body, value); }
}
static bool of_each(const char *trait) { const char *n = last(trait); return eq(n, "Iterator") || eq(n, "IntoIterator") || eq(n, "DoubleEndedIterator"); }
static void reveal(G *g, Item *fn, T *self) {
    T *said = resolve(fn->ret_type);
    if (!hidden(said) || !fn->body) return;
    if (of_each(said->args[0]->name)) given_one_by_one(g, fn->body, true);
    fn->ret_type = type(g, TY_INFER, "_", NULL);  /* what it says of itself while this is worked out: nothing */
    G was = *g;
    g->fn = fn; g->self = self; g->of_trait = fn->trait_ref; g->env = NULL; g->waits = NULL; g->late = NULL; g->late_count = 0; g->patterns = NULL; g->pattern_count = 0; g->untold = NULL; g->untold_count = 0; g->trailing = false; g->trail = NULL; g->trail_count = 0;
    for (int i = 0; i < fn->param_count; ++i) { Param *p = &fn->params[i]; T *t = p->type ? inst(g, p->type, NULL) : self; let_name(g, p->name, p->is_self && p->self_ref ? ref(g, t, p->self_mut) : t); }
    bool first = g->first_look; Kept *frame = g->frame; g->first_look = true; g->frame = NULL;
    T *all = g->ret = open(g, NULL); if (callable(said->args[0]->name) || eq(last(said->args[0]->name), "Future")) all->of_trait = inst(g, said->args[0], NULL);
    T *t = give(g, copy_expr(g, fn->body, NULL, false), all);
    solve(g); fall_back(g);
    t = settled(g, is_open(resolve(all)) ? t : all);
    if (!is_open(t)) for (int i = 0; i < said->arg_count; ++i) require(g, t, inst(g, said->args[i], NULL), said->span, source(fn));
    solve(g);
    g->fn = was.fn; g->self = was.self; g->of_trait = was.of_trait; g->env = was.env; g->waits = was.waits; g->late = was.late; g->late_count = was.late_count; g->patterns = was.patterns; g->pattern_count = was.pattern_count; g->untold = was.untold; g->untold_count = was.untold_count; g->trailing = was.trailing; g->trail = was.trail; g->trail_count = was.trail_count; g->ret = was.ret;
    g->first_look = first; g->frame = frame;
    if (is_open(t)) error(g, said->span, "CL3003", "it is not known here which type this is", "Write the type that is returned.");
    fn->ret_type = is_open(t) ? unit(g) : t;
}
static bool of_future(T *t);
/* `Value::as_str`, `Some`, `Into::into` or a generic function where a closure belongs: `|a| Value::as_str(a)`. */
static void as_closure(G *g, Expr *e, T *want) {
    want = closure_type(want);
    while (e && e->kind == EXPR_UNARY && e->op == TOK_AMP) e = operand(e);
    if (!want || !e || (e->kind != EXPR_IDENT && e->kind != EXPR_PATH)) return;
    if (e->path_len < 2 && !e->on_type) {
        if (!e->names_item && local(g, name_of(e))) return;
        Item *fn = g->h->fn(g->h->sema, g->fn, e);
        if (fn && !fn->generic_count && !in_library(g, fn) && !(fn->is_async && of_future(want->inner))) return;  /* one of the library is there only where it is called */
    }
    Expr *of = moved(g, e), *body = call_expr(g, of, NULL, of->span);
    e->kind = EXPR_CLOSURE;
    for (int i = 0; i < want->arg_count; ++i) {
        Param p = {.name = fmt(g, "given%d__", ++g->serial), .span = of->span}; Pattern *is = NEW(Pattern);
        *is = (Pattern){.kind = PAT_IDENT, .name = p.name, .span = of->span}; p.pat = is;
        ADD(e->closure_params, e->closure_param_count, p); ADD(body->args, body->arg_count, name_expr(g, p.name, of->span));
    }
    static const char *const makes[] = {"from","new","from_utf8","from_str","with_capacity","from_str_radix","from_u32","from_digit","try_from","default","from_utf8_lossy","from_iter",NULL};
    if (body->arg_count && of->path_len == 2 && !of->on_type) {  /* `i64::abs`, `str::trim`: of what comes first */
        const char *t = of->path_segs[0]; bool makes_ = false; for (int i = 0; makes[i]; ++i) makes_ |= eq(of->path_segs[1], makes[i]);
        const char *does = of->path_segs[1];
        if (eq(does, "as_slice") || eq(does, "as_mut_slice")) { e->rhs = body->args[0]; return; }  /* a list is seen as one already */
        if (!makes_ && ((eq(does, "clone") && !eq(t, "Clone")) || ((eq(t, "ToString") || eq(t, "ToOwned")) && !trait_named(g, t)) || integer(t) || is_float(t) || eq(t, "char") || eq(t, "str") || eq(t, "String") || eq(t, "bool") || eq(t, "Vec") || eq(t, "Option") || eq(t, "Result"))) {
            Expr **rest = body->args; int count = body->arg_count; body = method_expr(g, rest[0], of->path_segs[1], NULL, of->span); body->targs = of->targs; body->targ_count = of->targ_count;
            if (eq(of->path_segs[1], "Some") || eq(of->path_segs[1], "Ok") || eq(of->path_segs[1], "Err")) { body = call_expr(g, name_expr(g, of->path_segs[1], of->span), rest[0], of->span); count = 1; }
            for (int i = 1; i < count; ++i) ADD(body->args, body->arg_count, rest[i]);
        }
    }
    if (body->arg_count == 1 && of->path_len == 2 && eq(of->path_segs[0], "Into") && eq(of->path_segs[1], "into")) body = method_expr(g, body->args[0], "into", NULL, of->span);
    e->rhs = body;
}
/* `.map(f)` of an f that is a value: `.map(|a| f(a))`. */
static Stmt *let_stmt(G *g, const char *n, bool mut, Expr *init);
static void as_called(G *g, Expr *e) {
    Expr *of = e; while (of->kind == EXPR_UNARY && of->op == TOK_AMP && operand(of)) of = operand(of);
    bool made = of->kind == EXPR_CALL || of->kind == EXPR_METHOD_CALL;  /* `.map_err(failed("copy"))`: worked out once, before anything is given to it */
    if (of->kind != EXPR_IDENT && of->kind != EXPR_FIELD && !made) return;
    if (of->kind == EXPR_IDENT && (of->path_len > 1 || of->names_item || !local(g, name_of(of)))) return;
    T *t = plain(of->kind == EXPR_IDENT ? local(g, name_of(of)) : infer(g, of, NULL)), *args, *ret;
    if (box_of(t)) t = plain(box_of(t));
    Kept *k = kept_of(g, t);
    if (!t || (k && !k->value && of->kind == EXPR_IDENT) || t->kind == TY_FN || !signature(g, t, &args, &ret)) return;
    Expr *body = moved(g, of); const char *name = made ? fmt(g, "called%d__", ++g->serial) : NULL; Stmt *first = made ? let_stmt(g, name, false, body) : NULL;
    body = call_expr(g, made ? name_expr(g, name, of->span) : body, NULL, of->span); memset(e, 0, sizeof(*e)); e->span = body->span;
    if (made) { e->kind = EXPR_BLOCK; ADD(e->stmts, e->stmt_count, first); e = e->tail_expr = node(g, EXPR_CLOSURE, body->span); }
    e->kind = EXPR_CLOSURE;
    for (int i = 0; i < args->arg_count; ++i) {
        Param p = {.name = fmt(g, "given%d__", ++g->serial), .span = e->span}; Pattern *is = NEW(Pattern);
        *is = (Pattern){.kind = PAT_IDENT, .name = p.name, .span = e->span}; p.pat = is;
        ADD(e->closure_params, e->closure_param_count, p); ADD(body->args, body->arg_count, name_expr(g, p.name, e->span));
    }
    e->rhs = body;
}
/* A closure in a place where it is only called, or the name of one. */
static T *written_out(G *g, Expr *e, T *want) {
    Expr *of = e; while (of->kind == EXPR_UNARY && (of->op == TOK_AMP || of->op == TOK_STAR) && operand(of)) of = operand(of);
    if (of->kind == EXPR_CLOSURE) of->here = true;
    if (of->kind == EXPR_IDENT && of->path_len < 2 && !of->names_item && kept_of(g, plain(local(g, name_of(of))))) { g->quiet = true; T *t = infer(g, of, want); g->quiet = false; if (of == e) return t; }
    return infer(g, e, want);
}
/* `Some` or `i64::abs`, which no function of the program is: a closure that calls it. */
static void library_fn(G *g, Expr *e, T *trait) {
    if ((e->kind != EXPR_PATH && e->kind != EXPR_IDENT) || (e->path_len < 2 && !e->names_item && local(g, name_of(e)))) return;
    if (!is_open(resolve(infer(g, e, NULL)))) return;
    T *sig = type(g, TY_FN, "Fn", trait->inner ? trait->inner : unit(g)), *in = trait->arg_count ? resolve(trait->args[0]) : NULL;
    if (in) { sig->args = in->args; sig->arg_count = in->arg_count; }
    e->known = NULL; e->site = NULL; as_closure(g, e, sig);
}
/* The arguments of a function whose parameters may depend on types to be found out, and what it returns. */
/* Where an iterator is asked for, by `I: Iterator` or `I: IntoIterator`: a list, a range or a map is made one. */
static bool asks_each(G *g, const Item *fn, const Sub *s, T *to) {
    if (!is_open(resolve(to))) return false;
    for (int i = 0; i < fn->bound_count; ++i) {
        if (of_each(fn->bounds[i].trait->name) && resolve(inst(g, fn->bounds[i].of, s)) == resolve(to)) return true;
    }
    const Item *around = in_library(g, fn) ? NULL : fn->of_impl;  /* `impl<I: Iterator> Source<I> { fn new(items: I) }` */
    for (int i = 0; around && i < around->bound_count; ++i) if (of_each(around->bounds[i].trait->name) && resolve(inst(g, around->bounds[i].of, s)) == resolve(to)) return true;
    return false;
}
/* `a..b` as an iterator: which function makes it. */
static bool ticks(G *g, Expr *e) {
    if (e->kind != EXPR_RANGE || !e->lhs) return false;
    bool closed = e->range_inclusive, back = e->reversed; Expr *from = e->lhs, *to = e->rhs; struct Site *s = e->site; Span at = e->span;
    *e = *call_expr(g, name_expr(g, !to ? "ticks_on__" : closed ? "ticks_to__" : "ticks__", at), from, at); if (to) ADD(e->args, e->arg_count, to);
    if (back) { Expr *of = moved(g, e); *e = *method_expr(g, of, "rev", NULL, at); }
    e->site = s; return true;
}
static T *one_by_one(G *g, Expr *e, T *t) {
    T *whole = resolve(t), *in = plain(t); Found f; const char *by = NULL; Expr *of;
    if (in && box_of(in) && box_of(in)->kind != TY_DYN) { in = box_of(in); }
    bool lent_ = whole && whole->kind == TY_REF, mut = lent_ && whole->is_mut; Span at = e->span;
    if (is(in, "Range") && ticks(g, e)) { e->known = NULL; return infer(g, e, NULL); }
    if (element(in)) by = lent_ ? mut ? "lent_mut__" : "lent__" : "taken__";
    if (by) {
        of = moved(g, e); struct Site *s = of->site; *e = *call_expr(g, name_expr(g, by, at), of, at); (void)s;
        if (!lent_ && in->kind == TY_ARRAY) e->args[0] = method_expr(g, of, "to_vec", NULL, at);
        return infer(g, e, NULL);
    }
    if (!in || is_open(in) || stand_in(g, in) || !type_item(g, in) || find_method(g, in, "next", named(g, "Iterator", 0, NULL, NULL), &f)) return t;
    by = lent_ ? mut ? "iter_mut" : "iter" : "into_iter";
    if (!in_library(g, type_item(g, in)) || !find_method(g, in, by, NULL, &f)) return t;
    of = moved(g, e); *e = *method_expr(g, of, by, NULL, at); return one_by_one(g, e, infer(g, e, NULL));
}
static bool bound_by(Item *it, const char *param, const char *trait);
static bool reads_from(Item *fn, int i) {
    T *p = i < fn->param_count ? resolve(fn->params[i].type) : NULL; Item *from[2] = {fn, fn->of_impl};
    for (int k = 0; p && p->kind == TY_PARAM && k < 2; ++k) if (bound_by(from[k], p->name, "Read__std") || bound_by(from[k], p->name, "BufRead__std")) return true;
    return false;
}
static bool nominal(G *g, T *t);
static bool in_box(Item *fn);
/* A method without type parameters, of a type without any: it is used as it is written. */
static bool its_own_copy(G *g, Item *fn, Impl *im, T *of) {
    return im && !im->assumed && !im->it->generic_count && !fn->generic_count && of && nominal(g, of) && !in_box(fn) && !(type_item(g, of) && type_item(g, of)->generic_count) && member(im->it, source(fn), ITEM_FN) == fn;
}
static T *apply(G *g, Expr *e, Item *fn, Impl *im, Sub *up, T *self, int skip, T *want, const char *who, Sub **own) {
    Sub *s = fresh(g, fn, self, up);
    if (own) *own = s;
    for (int i = 0; i < e->targ_count && i < s->count; ++i) unify(g, s->types[i], inst(g, e->targs[i], NULL));
    if (e->targ_count > s->count && !im) error(g, e->span, "CL3006", "more types are given than there are type parameters", who);
    bool hides = hidden(fn->ret_type), abstract = fn->generic_count || up;
    T *ret = hides ? open(g, NULL) : fn->ret_type ? inst(g, fn->ret_type, s) : unit(g);
    if (!hides && abstract && want && !has_dyn(want)) try_unify(g, ret, want);
    int params = fn->param_count - skip;
    int least, most;
    if (abstract && params != e->arg_count && !(fn->is_variadic && e->arg_count > params) && !(im && im->library && im->of && clack_library_args(last(im->of->name), who, &least, &most) && e->arg_count >= least && e->arg_count <= most))
        error(g, e->span, "CL3006", clack_arity_message(g->a, clack_call_name(g->h->sema, fn, who), params, params, e->arg_count), clack_arity_note(clack_call_name(g->h->sema, fn, who), e->arg_count));
    T **to = arena_alloc(g->a, sizeof(T *) * (size_t)(e->arg_count + 1));
    for (int late = 0; late < 2; ++late) {
        for (int i = 0; i < e->arg_count; ++i) {
            if (!late) { to[i] = i < params ? param_type(g, &fn->params[i + skip], s, self) : NULL; if (closure_type(to[i])) { as_called(g, e->args[i]); as_closure(g, e->args[i], to[i]); } }
            Expr *given = e->args[i]; while (given->kind == EXPR_UNARY && given->op == TOK_AMP && operand(given)) given = operand(given);
            bool closure = given->kind == EXPR_CLOSURE;
            if (closure != (late == 1)) continue;
            T *as = to[i];
            if (as && !closure && (given->kind == EXPR_PATH || given->kind == EXPR_IDENT)) for (int k = 0; k < fn->bound_count; ++k) { T *p = plain(fn->params[i + skip].type); if (callable(fn->bounds[k].trait->name) && p->kind == TY_PARAM && eq(p->name, fn->bounds[k].of->name)) { T *sig = inst(g, fn->bounds[k].trait, s); if (of_future(sig->inner)) { T *w = type(g, TY_FN, NULL, sig->inner); if (sig->arg_count) { w->args = resolve(sig->args[0])->args; w->arg_count = resolve(sig->args[0])->arg_count; } as_closure(g, given, w); } if (given->kind != EXPR_CLOSURE) library_fn(g, given, sig); closure = given->kind == EXPR_CLOSURE; break; } }
            if (closure && as) for (int k = 0; k < fn->bound_count; ++k) {
                T *p = plain(fn->params[i + skip].type);
                if (!callable(fn->bounds[k].trait->name) || p->kind != TY_PARAM || !eq(p->name, fn->bounds[k].of->name)) continue;
                T *sig = inst(g, fn->bounds[k].trait, s); as = type(g, TY_FN, NULL, sig->inner);
                if (sig->arg_count) { as->args = sig->args[0]->args; as->arg_count = sig->args[0]->arg_count; }
            }
            if (e->args[i]->kind == EXPR_ARRAY_LIT && in_library(g, fn) && is(resolve(as), "Vec")) {  /* `HashSet::from([1, 2])` is given a list */
                e->args[i]->kind = EXPR_MACRO_CALL; e->args[i]->method_name = "vec"; e->args[i]->op = TOK_LBRACKET;
            }
            g->outside = fn->is_extern_c && !fn->body && pointer(to[i]);
            bool each = to[i] && asks_each(g, fn, s, to[i]);  /* before it is looked at: that may say what `I` is */
            T *t = closure_type(to[i]) ? written_out(g, e->args[i], as) : infer(g, e->args[i], each ? NULL : as);
            if (each) t = one_by_one(g, e->args[i], t);
            if (!closure && as && is_open(resolve(as)) && resolve(t) && resolve(t)->kind == TY_REF && !resolve(t)->is_mut && is(resolve(element(resolve(resolve(t)->inner))), "u8") && reads_from(fn, i + skip)) {  /* `f(&bytes[..])` of an `R: Read`: the reader goes on in a list of its own */
                Expr *of = moved(g, e->args[i]); *e->args[i] = *method_expr(g, of, "to_vec", NULL, of->span); t = infer(g, e->args[i], NULL);
            }
            if (to[i]) coerce(g, e->args[i], t, to[i]);
            g->outside = false;
        }
        if (!late) { require_all(g, fn, s, e->span); solve(g); }
    }
    if (hides) {
        Item *is = (fn->generic_count || up) && !(!in_library(g, fn) && self && its_own_copy(g, fn, im, settled(g, self))) ? fn_copy(g, fn, s, self, false, im && im->trait ? im->trait->name : NULL, e->span) : fn;
        if (is) { reveal(g, is, self); ret = inst(g, is->ret_type, NULL); if (want) meet(g, ret, want); }
    }
    return ret;
}
static T *use_found(G *g, Expr *e, Found *f, int skip, T *want, Do what) {
    Sub *own; const char *who = source(f->fn);
    if (clack_watch) clack_watch->calls(e->span, f->fn);
    if (f->trait && !f->im && resolve(f->self)->kind != TY_DYN) {
        T *t = named(g, f->trait->name, 0, NULL, NULL); t->args = f->sub->types; t->arg_count = f->sub->count;
        T *ret = apply(g, e, f->fn, NULL, f->sub, f->self, skip, want, who, &own);
        require(g, f->self, t, e->span, who);
        struct Site *s = site(g, e); *s = (struct Site){.what = what, .fn = f->fn, .im = NULL, .sub = own, .self = f->self, .type = t, .from = s->from, .to = s->to};
        return ret;
    }
    T *ret = apply(g, e, f->fn, f->im, f->sub, f->self, skip, want, who, &own);
    if (in_library(g, f->fn) && is(resolve(ret), "Vec") && strstr(source(f->fn), "_bytes") && !(g->fn && in_library(g, g->fn)) && (!strncmp(source(f->fn), "as_", 3) || !strncmp(source(f->fn), "to_bytes", 8))) { T *own_ = NEW(T); *own_ = *resolve(ret); own_->bytes = true; ret = own_; }
    if (f->im && !f->im->assumed && f->im->it->bound_count) require_all(g, f->im->it, f->im->trait && f->sub->names == f->im->trait->generics && f->sub->names != f->im->it->generics ? match(g, f->im, f->self, f->sub->trait) : f->sub, e->span);
    if (f->im && f->im->library) return ret;
    struct Site *s = site(g, e); *s = (struct Site){.what = what, .fn = f->fn, .im = f->im, .sub = own, .self = f->self, .from = s->from, .to = s->to};
    return ret;
}
static T *path_type(G *g, Expr *e, T **trait);
static T *give(G *g, Expr *e, T *want);
static EnumVariant *variant_of(G *g, T *t, const char *n, Item **in);
/* `Code::NOT_FOUND`, `T::LIMIT` and `i32::MAX` in a pattern: constants of a type. Any other constant is found in sema.c. */
static void constant_in(G *g, Pattern *p, T *t) {
    if (p->kind == PAT_VALUE || p->kind == PAT_RANGE) { if (p->value) give(g, p->value, t); if (p->value_end) give(g, p->value_end, t); return; }
    if (p->kind != PAT_ENUM || !p->value) return;
    T *trait, *on = path_type(g, p->value, &trait);
    if (on && !variant_of(g, on, name_of(p->value), NULL)) { p->kind = PAT_VALUE; give(g, p->value, t); }
}
static void pattern_in(G *g, Pattern *p, T *t, bool by_ref);
static T *simple(G *g, const char *n);
/* `a | b`, `&p`, `n @ p` and `[a, .., b]`; false for any other. */
static bool pattern_around(G *g, Pattern *p, T *t, bool by_ref) {
    T *whole = resolve(t), *el;
    switch (p->kind) {
    case PAT_OR: for (int i = 0; i < p->sub_count; ++i) pattern_in(g, p->subpats[i], t, by_ref); return true;
    case PAT_REF: pattern_in(g, p->subpats[0], whole && whole->kind == TY_REF && !is(resolve(whole->inner), "str") ? whole->inner : t, false); return true;  /* a `str` has no name of its own: that was a `&&str` */
    case PAT_AT: let_name(g, p->name, t); if (p->subpats[0]->kind != PAT_REST) pattern_in(g, p->subpats[0], t, by_ref); return true;
    case PAT_SLICE:
        el = element(plain(t)); if (!el) el = open(g, NULL);
        for (int i = 0; i < p->sub_count; ++i) {
            Pattern *one = p->subpats[i]; bool seen = whole && whole->kind == TY_REF && resolve(el)->kind != TY_REF;
            if (one->kind == PAT_AT && one->subpats[0]->kind == PAT_REST) { T *rest = type(g, TY_SLICE, NULL, el); let_name(g, one->name, whole && whole->kind == TY_REF ? ref(g, rest, whole->is_mut) : rest); }
            else pattern_in(g, one, seen ? ref(g, el, whole->is_mut) : el, seen && !whole->is_mut);
        }
        return true;
    default: return false;
    }
}
/* `(a, .., z)` of a tuple: a `_` for each part that is not named, as later stages may not know how many there are. */
static void rest_of(G *g, Pattern *p, int parts) {
    int at = 0; while (at < p->sub_count && p->subpats[at]->kind != PAT_REST) ++at;
    if (at == p->sub_count || p->sub_count - 1 > parts) return;
    Pattern **all = arena_alloc(g->a, sizeof(*all) * (size_t)(parts + 1)); int after = p->sub_count - at - 1;
    for (int i = 0; i < parts; ++i) {
        if (i < at) all[i] = p->subpats[i];
        else if (i >= parts - after) all[i] = p->subpats[p->sub_count - (parts - i)];
        else { all[i] = NEW(Pattern); all[i]->kind = PAT_WILDCARD; all[i]->span = p->subpats[at]->span; }
    }
    p->subpats = all; p->sub_count = parts;
}
static void pattern_in(G *g, Pattern *p, T *t, bool by_ref) {
    if (!p || pattern_around(g, p, t, by_ref)) return;
    T *whole = resolve(t), *in = plain(t);
    bool seen = whole && whole->kind == TY_REF, mut = seen && whole->is_mut;
    constant_in(g, p, in);
    if (clack_watch && (p->kind == PAT_IDENT || p->kind == PAT_AT)) clack_watch->type(p->span, t, p->name);
    if (p->kind == PAT_IDENT) { let_name(g, p->name, t); if (g->env && by_ref && eq(g->env->name, p->name)) g->env->plain = true; return; }
    if (p->kind == PAT_OR) { for (int i = 0; i < p->sub_count; ++i) pattern_in(g, p->subpats[i], t, by_ref); return; }
    if (p->kind == PAT_REF) { if (p->sub_count) pattern_in(g, p->subpats[0], seen ? whole->inner : t, false); return; }
    if (p->kind == PAT_AT) { let_name(g, p->name, t); if (p->sub_count) pattern_in(g, p->subpats[0], t, by_ref); return; }
    if (p->kind == PAT_SLICE) {
        T *each = element(in); if (!each) { each = open(g, NULL); if (is_open(in) && in) unify(g, in, named(g, "Vec", 1, each, NULL)); }
        for (int i = 0; i < p->sub_count; ++i) {
            Pattern *one = p->subpats[i]; bool lent = seen && resolve(each)->kind != TY_REF;
            if (one->kind == PAT_AT && one->sub_count && one->subpats[0]->kind == PAT_REST) let_name(g, one->name, ref(g, type(g, TY_SLICE, NULL, each), mut));
            else pattern_in(g, one, lent ? ref(g, each, mut) : each, lent && !mut);
        }
        return;
    }
    if (in && is_open(in) && !in->name) {  /* a literal says what is looked at: `matches!(s.as_ref(), "a" | "b")` */
        T *is_ = p->kind == PAT_STR ? seen ? simple(g, "str") : ref(g, simple(g, "str"), false) : p->kind == PAT_BOOL ? simple(g, "bool") : NULL;
        if (is_) unify(g, in, is_);
    }
    if (p->kind != PAT_ENUM && p->kind != PAT_TUPLE && p->kind != PAT_STRUCT) return;
    if (p->kind == PAT_TUPLE && in && in->kind == TY_TUPLE) rest_of(g, p, in->arg_count);
    int rest = -1; for (int i = 0; i < p->sub_count; ++i) if (p->subpats[i]->kind == PAT_REST) rest = i;  /* `(a, .., z)`: the ones after it count from the end */
#define PART_AT(i, all) (rest < 0 || (i) < rest ? (i) : (i) == rest ? (all) : (all) - (p->sub_count - (i)))
    T **parts = arena_alloc(g->a, sizeof(T *) * (size_t)(p->sub_count + 1));
    for (int i = 0; i < p->sub_count; ++i) parts[i] = open(g, NULL);
    if (p->kind == PAT_TUPLE) {
        if (is_open(in) && rest < 0) { T *all = type(g, TY_TUPLE, NULL, NULL); all->args = parts; all->arg_count = p->sub_count; if (in) unify(g, in, all); }
        else if (in && in->kind == TY_TUPLE) for (int i = 0; i < p->sub_count; ++i) { int at = PART_AT(i, in->arg_count); if (at >= 0 && at < in->arg_count) parts[i] = in->args[at]; }
    } else {
        const char *v = last(p->variant ? p->variant : p->name);
        if (is_open(in) && in && (!p->variant || p->variant == p->name) && p->sub_count) {  /* `P { x, .. }` says what it is itself */
            T *of = eq(v, "Self") ? g->self : get(g, &g->types, v) ? inst(g, named(g, v, 0, NULL, NULL), NULL) : NULL;
            if (of) { unify(g, in, of); in = plain(in); }
        }
        if (p->name && p->variant != p->name && is_open(in)) {
            const char *n = last(p->name); T *of = eq(n, "Self") ? g->self : get(g, &g->types, n) ? inst(g, named(g, n, 0, NULL, NULL), NULL) : NULL;
            if (of && in) { unify(g, in, of); in = plain(in); }
        }
        if (is_open(in) && in) {
            T *of = eq(v, "Some") || eq(v, "None") ? named(g, "Option", 1, open(g, NULL), NULL) : eq(v, "Ok") || eq(v, "Err") ? named(g, "Result", 2, open(g, NULL), open(g, NULL)) : NULL;
            if (of) { unify(g, in, of); in = plain(in); }
        }
        Item *en = NULL; EnumVariant *ev = variant_of(g, in, v, &en);
        if (ev) {
            Sub *s = type_sub(g, en, in);
            for (int i = 0; i < p->sub_count; ++i) {
                if (!p->field_names) { int at = PART_AT(i, ev->tuple_count); if (at >= 0 && at < ev->tuple_count) parts[i] = inst(g, ev->tuple_types[at], s); }
                else for (int k = 0; k < ev->struct_field_count; ++k) if (eq(ev->struct_fields[k].name, p->field_names[i])) parts[i] = inst(g, ev->struct_fields[k].type, s);
            }
            if (p->name && p->variant != p->name) { struct Named n = {p, in}; ADD(g->patterns, g->pattern_count, n); }
        } else if (type_item(g, in) && type_item(g, in)->kind == ITEM_STRUCT) {
            Item *st = type_item(g, in); Sub *s = type_sub(g, st, in);
            for (int i = 0; i < p->sub_count; ++i) {
                if (!p->field_names) { int at = PART_AT(i, st->field_count); if (at >= 0 && at < st->field_count) parts[i] = inst(g, st->fields[at].type, s); }
                else for (int k = 0; k < st->field_count; ++k) if (eq(st->fields[k].name, p->field_names[i])) parts[i] = inst(g, st->fields[k].type, s);
            }
            struct Named n = {p, in}; ADD(g->patterns, g->pattern_count, n);
        } else if (is(in, "Option") && in->arg_count && p->sub_count) parts[0] = in->args[0];
        else if (is(in, "Result") && in->arg_count > 1 && p->sub_count) parts[0] = in->args[eq(v, "Err")];
    }
    for (int i = 0; i < p->sub_count; ++i) { bool lent = seen && resolve(parts[i])->kind != TY_REF; Env *before = g->env; pattern_in(g, p->subpats[i], lent ? ref(g, parts[i], mut) : parts[i], lent && !mut);
        if (seen && !lent && !mut && !resolve(parts[i])->is_mut && p->subpats[i]->kind == PAT_IDENT && g->env != before && eq(g->env->name, p->subpats[i]->name)) g->env->twice = true; }
}
#undef PART_AT
static void pattern(G *g, Pattern *p, T *t) { pattern_in(g, p, t, false); }
static Pattern *variant_pattern(G *g, const char *v, const char *n, Span at) {
    Pattern *p = NEW(Pattern); p->kind = PAT_ENUM; p->name = p->variant = (char *)v; p->span = at;
    if (n) { Pattern *in = NEW(Pattern); in->kind = PAT_IDENT; in->name = (char *)n; in->span = at; ADD(p->subpats, p->sub_count, in); }
    return p;
}
static Stmt *let_stmt(G *g, const char *n, bool mut, Expr *init) {
    Stmt *s = NEW(Stmt); Pattern *p = NEW(Pattern);
    p->kind = PAT_IDENT; p->name = (char *)n; p->is_mut = mut; p->span = init->span;
    s->kind = STMT_LET; s->span = init->span; s->let_pat = p; s->let_init = init; s->let_mut = mut; s->has_semi = true;
    return s;
}
/* `for x in it` over a value with `next`: that is called until there is nothing more. */
static void loop_by_next(G *g, Expr *e) {
    Expr *loop = moved(g, e), *match_ = node(g, EXPR_MATCH, loop->span), *body = node(g, EXPR_BLOCK, loop->span), *again = node(g, EXPR_LOOP, loop->span);
    match_->cond = method_expr(g, name_expr(g, "it__", loop->for_iter->span), "next", NULL, loop->for_iter->span);
    MatchArm some = {.pat = variant_pattern(g, "Some", loop->for_var, loop->span), .body = loop->then_branch, .span = loop->span};
    MatchArm none = {.pat = variant_pattern(g, "None", NULL, loop->span), .body = node(g, EXPR_BREAK, loop->span), .span = loop->span};
    if (eq(loop->for_var, "_")) some.pat->subpats[0]->kind = PAT_WILDCARD;
    ADD(match_->arms, match_->arm_count, some); ADD(match_->arms, match_->arm_count, none);
    body->tail_expr = match_; again->then_branch = body; again->invariant_expr = loop->invariant_expr;
    e->kind = EXPR_BLOCK;
    ADD(e->stmts, e->stmt_count, let_stmt(g, "it__", true, loop->for_iter));
    e->stmts[e->stmt_count - 1]->whole = true;  /* what is made on the way stays until the loop is over: the guard of `for x in m.lock().unwrap().iter_mut()` */
    e->tail_expr = again;
}
/* What the output of a command and an HTTP response have as a text: the runtime's structs, which no program declares. */
static const char *library_field_type(const TypeExpr *t, const char *n) {
    if (!t || t->kind != TY_NAMED) return NULL;
    if (eq(t->name, "ClackCmdOutput") || eq(t->name, "CmdOutput") || eq(t->name, "ProcessOutput")) {
        if (eq(n, "stdout") || eq(n, "stderr") || eq(n, "stdout_str") || eq(n, "stderr_str")) return "String";
        if (eq(n, "code") || eq(n, "status") || eq(n, "exit_code")) return "i64";
        if (eq(n, "ok") || eq(n, "success")) return "bool";
        return NULL;
    }
    if (eq(t->name, "ClackHttpResponse") || eq(t->name, "HttpResponse")) {
        if (eq(n, "body") || eq(n, "headers") || eq(n, "headers_json") || eq(n, "error") || eq(n, "error_kind")) return "String";
        if (eq(n, "status") || eq(n, "code")) return "i64";
        if (eq(n, "ok") || eq(n, "success")) return "bool";
    }
    return NULL;
}
bool clack_library_text_field(const TypeExpr *t, const char *n) {
    const char *ft = library_field_type(t, n);
    return ft && eq(ft, "String");
}
/* A `Json`, or what is in one: `j.get("a")`, `j["a"]`. */
static bool in_json(Expr *e) {
    if (!e || is(plain(e->known), "Json")) return e != NULL;
    if (e->kind == EXPR_INDEX) return in_json(e->lhs);
    return e->kind == EXPR_METHOD_CALL && (eq(name_of(e), "get") || eq(name_of(e), "at")) && in_json(callee(e));
}
static T *field_of(G *g, T *t, const char *n) {
    t = plain(t);
    Item *it = type_item(g, t);
    if (t && t->kind == TY_TUPLE && isdigit((unsigned char)*n)) { int i = atoi(n); return i < t->arg_count ? t->args[i] : NULL; }
    if (!it || it->kind != ITEM_STRUCT) return NULL;
    Sub *s = type_sub(g, it, t);
    for (int i = 0; i < it->field_count; ++i) if (eq(it->fields[i].name, n)) return inst(g, it->fields[i].type, s);
    return NULL;
}
static T *through_boxes(G *g, Expr **at, T *t);
/* The same for what a method is called on, or a field is taken of. */
static T *base_through_boxes(G *g, Expr *e, T *t) {
    Item *own = g->fn && in_library(g, g->fn) ? type_item(g, plain(t)) : NULL;  /* the library reads the fields of its own boxes */
    for (int i = 0; own && i < own->field_count; ++i) if (eq(own->fields[i].name, name_of(e))) return t;
    Expr *was = callee(e), *now = was; t = through_boxes(g, &now, t);
    if (e->callee == was) e->callee = now;
    if (e->lhs == was) e->lhs = now;
    return t;
}
/* Goes into the boxes on the way to a place that has what is asked for. */
static T *through_boxes(G *g, Expr **at, T *t) {
    if (g->fn && in_library(g, g->fn) && pointer_to(g, plain(g->self))) return t;  /* where Box itself is written */
    for (T *in; (in = pointer_to(g, plain(t))) && in->kind != TY_DYN;) {
        Expr *was = *at; *at = unboxed(g, was); (*at)->known = in; (*at)->lhs->known = named(g, "Vec", 1, in, NULL); (*at)->rhs->known = named(g, "usize", 0, NULL, NULL); t = in;
    }
    return t;
}
/* `x.deref()` in place of an x whose type has a `Deref` of its own, and the type that gives; NULL where it has none. */
static T *dereferenced(G *g, Expr **at, T *t, bool mut) {
    T *of = plain(t); Found f; const char *n = mut ? "deref_mut" : "deref";
    if (!type_item(g, of) || !find_method(g, of, n, named(g, mut ? "DerefMut" : "Deref", 0, NULL, NULL), &f)) return NULL;
    Expr *now = method_expr(g, *at, n, NULL, (*at)->span); T *to = use_found(g, now, &f, 1, NULL, DO_METHOD);
    now->known = to; now->unwritten = true; *at = now; return to;
}
static T *base_dereferenced(G *g, Expr *e, T *t, bool mut) {
    Expr *was = callee(e), *now = was; T *to = dereferenced(g, &now, t, mut);
    if (to) { if (e->callee == was) e->callee = now; if (e->lhs == was) e->lhs = now; }
    return to;
}
/* `x[i]` of an x with an `Index` of its own: `*x.index(i)`. */
static T *indexed(G *g, Expr *e, T *of) {
    Found f; T *i = resolve(e->rhs->known); of = plain(of);
    if (!type_item(g, of) || !i || !find_method(g, of, "index", named(g, "Index", 1, i, NULL), &f)) return NULL;
    struct Site *s = e->site; Expr *was = moved(g, e), *now = method_expr(g, was->lhs, "index", was->rhs, was->span);
    T *to = resolve(use_found(g, now, &f, 1, NULL, DO_METHOD)); now->known = to; now->unwritten = true;
    *e = *unary(g, TOK_STAR, false, now); e->span = was->span; e->site = s;
    return to->kind == TY_REF ? to->inner : to;
}
/* A place that is written to, or lent as `&mut`: on the way there `index` becomes `index_mut`, and `deref` becomes `deref_mut`. */
static void to_change(G *g, Expr *e) {
    while (e && (e->kind == EXPR_FIELD || e->kind == EXPR_INDEX || (e->kind == EXPR_UNARY && e->op == TOK_STAR))) {
        if (e->kind == EXPR_FIELD && e->in_pointer && e->lhs && read_only_pointer(g, plain(e->lhs->known))) {
            error(g, e->span, "CL3008", fmt(g, "`%s` does not implement `DerefMut`, so this cannot be changed through it", shown(g, plain(e->lhs->known))), NULL); return; }
        Expr *in = e->kind == EXPR_UNARY ? operand(e) : e->lhs ? e->lhs : e->callee;
        struct Site *s = in ? in->site : NULL; const char *n = in && in->kind == EXPR_METHOD_CALL && s && s->what == DO_METHOD ? name_of(in) : NULL;
        bool index = n && eq(n, "index"); const char *m = index ? "index_mut" : "deref_mut", *trait = index ? "IndexMut" : "DerefMut";
        const char *of_trait = !n ? NULL : s->im && s->im->trait ? s->im->trait->name : NULL;
        if (of_trait && ((index && eq(of_trait, "Index")) || (eq(n, "deref") && eq(of_trait, "Deref")))) {
            Found f; T *on = plain(callee(in)->known);
            if (!find_method(g, on, m, index ? named(g, trait, 1, resolve(in->args[0]->known), NULL) : named(g, trait, 0, NULL, NULL), &f)) {
                error(g, e->span, "CL3008", fmt(g, "`%s` does not implement `%s`, so this cannot be changed through it", shown(g, on), trait), NULL); return; }
            in->method_name = in->str_val = (char *)m; in->known = use_found(g, in, &f, 1, NULL, DO_METHOD);
            in = callee(in);
        }
        e = in;
    }
}
static bool changes_it(const Found *f, const char *n) { return f->im && f->im->library ? clack_mutates_receiver(n) : f->fn->param_count && f->fn->params[0].self_ref && f->fn->params[0].self_mut; }
/* `self: Box<Self>` */
static bool in_box(Item *fn) { return fn->self_in_box; }
static T *vec(G *g, T *of);
/* A text as a `Box<dyn Error>`. */
static Expr *boxed_text(G *g, Expr *of) {
    return call_expr(g, path_expr(g, "Box", "new", of->span), call_expr(g, path_expr(g, "TextError", "of__", of->span), of, of->span), of->span);
}
/* Whether `==` of this type compares what is in it, part by part, and nothing of the program or the library says otherwise. */
static bool by_nature_eq(G *g, T *t) { return !textual(g, t) && by_nature(g, t, "PartialEq") > 0; }
/* What the language's own sort() does not put in order: only numbers and text. */
static bool compound(T *t) { return t && (t->kind == TY_TUPLE || element(t) || is(t, "Option") || is(t, "bool")); }
/* ---- closures that the library takes ---- */
static T *vec(G *g, T *of) { return named(g, "Vec", 1, of, NULL); }
static T *maybe(G *g, T *of) { return named(g, "Option", 1, of, NULL); }
static T *pair(G *g, T *a, T *b) { T *t = type(g, TY_TUPLE, NULL, NULL); ADD(t->args, t->arg_count, a); ADD(t->args, t->arg_count, b); return t; }
static bool lent_twice(G *g, Expr *e);
static T *lent(G *g, T *t) { T *r = resolve(t); return r && r->kind == TY_REF ? t : ref(g, t, false); }
static T *simple(G *g, const char *n) { return named(g, n, 0, NULL, NULL); }
/* What going through a value gives, one after the other; NULL for what nothing is known of. */
static T *item_of(G *g, Expr *e, T *t) {
    T *whole = resolve(t), *in = plain(t); bool behind = whole && whole->kind == TY_REF, mut = behind && whole->is_mut;
    while (e && e->kind == EXPR_METHOD_CALL && eq(name_of(e), "rev") && callee(e)) e = callee(e);
    if (is(in, "Range")) return e && e->kind == EXPR_RANGE && e->lhs && e->lhs->known ? plain(e->lhs->known) : in->arg_count ? in->args[0] : open(g, INT);
    if (is(in, "Map") && in->arg_count > 1) return pair(g, behind ? ref(g, in->args[0], false) : in->args[0], behind ? ref(g, in->args[1], mut) : in->args[1]);
    T *el = element(in);
    if (!el) return NULL;
    return behind && resolve(el)->kind != TY_REF ? ref(g, el, mut) : el;
}
/* An array that is given away, where a list is made of it. */
static T *array_as_list(G *g, Expr *a, T *t) {
    T *lent = resolve(t);
    if (lent && lent->kind == TY_REF && a->kind != EXPR_UNARY && resolve(lent->inner)->kind != TY_REF && element(resolve(lent->inner))) {  /* a name of a list that is lent gives what `iter()` does */
        Expr *of = NEW(Expr); struct Site *s = a->site; *of = *a; *a = *method_expr(g, of, lent->is_mut ? "iter_mut" : "iter", NULL, a->span); a->site = s; return infer(g, a, NULL);
    }
    if (!t || resolve(t)->kind != TY_ARRAY) return t;
    Expr *of = NEW(Expr), *to = name_expr(g, "list_of__", a->span); struct Site *s = a->site; *of = *a; to->names_item = true;
    *a = *call_expr(g, to, of, a->span); a->site = s; return infer(g, a, NULL);
}
static T *pair_or_one(G *g, T *a, T *b) { if (a && b) return pair(g, a, b); T *t = type(g, TY_TUPLE, NULL, NULL); if (a) ADD(t->args, t->arg_count, a); return t; }
static bool is_callable(G *g, T *t) { T *a, *r; return signature(g, plain(t), &a, &r); }
/* `splitn(2, |c| ..)` of a text; the name of a constant is none. */
static bool takes_last(G *g, Expr *e) {
    if (!clack_char_predicate(name_of(e), e->arg_count)) return false;
    Expr *f = e->args[e->arg_count - 1]; while (f->kind == EXPR_UNARY && f->op == TOK_AMP) f = operand(f);
    if (f->kind == EXPR_CLOSURE) return true;
    if ((f->kind != EXPR_PATH && f->kind != EXPR_IDENT) || (f->kind == EXPR_IDENT && f->path_len < 2 && local(g, name_of(f)) && resolve(local(g, name_of(f)))->kind != TY_FN && !is_callable(g, local(g, name_of(f))))) return false;
    return !g->h->constant(g->h->sema, g->fn, f);
}
static bool takes_closure(G *g, Expr *e) { while (e && e->kind == EXPR_UNARY && e->op == TOK_AMP) e = operand(e); return e && (e->kind == EXPR_CLOSURE || e->kind == EXPR_PATH || (e->kind == EXPR_IDENT && !local(g, name_of(e)))); }
/* A closure that is written out, or what stands for one, with what it is given; gives back what it gives. */
static T *with(G *g, Expr *e, T *a, T *b, T *back) {
    T *sig = type(g, TY_FN, "Fn", back ? back : open(g, NULL));
    if (a) ADD(sig->args, sig->arg_count, a);
    if (b) ADD(sig->args, sig->arg_count, b);
    as_called(g, e); as_closure(g, e, sig);
    T *t = written_out(g, e, sig), *args, *ret;
    if (t && resolve(t)->kind == TY_FNITEM) by_name(g, e);  /* its name is what closures.c calls */
    if (t && resolve(t)->kind != TY_FN && signature(g, t, &args, &ret)) { try_unify(g, args, a || b ? pair_or_one(g, a, b) : unit(g)); try_unify(g, ret, sig->inner); }
    return sig->inner;
}
/* `into` is made of what is `item`, one by one: what its `FromIterator` says of the two. */
static void put_into(G *g, T *into, T *item, Expr *e) {
    into = resolve(into); T *i = resolve(item);
    if (!into || !i) return;
    if (is_open(into)) { later(g, (Wait){.what = WAIT_PUT, .of = into, .trait = item, .e = e, .at = e->span}); return; }
    if (element(into)) { try_unify(g, element(into), i); return; }
    if (is(into, "Map") && into->arg_count > 1 && i->kind == TY_TUPLE && i->arg_count == 2) { try_unify(g, into->args[0], i->args[0]); try_unify(g, into->args[1], i->args[1]); return; }
    if (type_item(g, into) && !box_of(into)) { Sub *s; Impl *im; implements(g, into, named(g, "FromIterator", 1, i, NULL), &s, &im); }
}
/* What a chain is collected into: what it says, or what is wanted. */
static T *collected(G *g, Expr *e, T *item, T *want) {
    T *to = e->targ_count ? here(g, &e->targs[0]) : want && !is_open(resolve(want)) ? want : NULL, *t = to ? resolve(to) : NULL, *i = resolve(item);
    if (!to) {  /* what is done with it later says so: `let all = v.iter().map(..).collect(); Pool { all }` */
        T *t_ = open(g, NULL); if (!e->targ_count) later(g, (Wait){.what = WAIT_COLLECT, .of = t_, .trait = item, .result = t_, .e = e, .at = e->span, .env = g->env, .ret = g->ret, .frame = g->frame});
        return t_;
    }
    if ((is(t, "Result") || is(t, "Option")) && t->arg_count && i && i->kind == TY_NAMED && eq(i->name, t->name)) {
        put_into(g, t->args[0], i->args[0], e);
        if (is(t, "Result") && i->arg_count > 1 && t->arg_count > 1) try_unify(g, t->args[1], i->args[1]);
    } else if (is(t, "Map") && i && i->kind == TY_TUPLE && i->arg_count == 2) { if (t->arg_count > 1) { try_unify(g, t->args[0], i->args[0]); try_unify(g, t->args[1], i->args[1]); } }
    else if (t->arg_count == 1 && i) try_unify(g, t->args[0], i);
    return to;
}
/* `*s` of a `&&str` is read as a `str`, as the two `&` are one here: a value of it is a `&str`. */
static T *texts_lent(G *g, T *t) {
    t = resolve(t);
    if (is(t, "str")) return ref(g, t, false);
    if (!t || t->kind != TY_TUPLE) return t;
    T *all = NEW(T); *all = *t; all->args = NULL; all->arg_count = 0;
    for (int i = 0; i < t->arg_count; ++i) ADD(all->args, all->arg_count, texts_lent(g, t->args[i]));
    return all;
}
/* The methods of the library that take a closure, and those that a chain goes on with. The code is that of closures.c; this says what is given
 * to the closure, and what comes out. NULL: none of them. */
/* A chain that goes into a type with a `FromIterator` of its own, as a HashMap: a list first, and that is handed over one by one. */
static bool gathered(G *g, Expr *e, const char *into, T *item, T *want, T **made_) {
    T *to = e->targ_count ? inst(g, e->targs[0], NULL) : want, *t = to ? resolve(to) : NULL;
    if (t && (is(t, "Result") || is(t, "Option")) && t->arg_count) t = resolve(t->args[0]);
    if (!t || t->kind != TY_NAMED || !type_item(g, t) || box_of(t)) return false;  /* also `sum` of what is no number, as a Duration */
    Expr *list = moved(g, e); struct Site *s = list->site; list->site = NULL; list->known = NULL;
    list->targs = NULL; list->targ_count = 0; T *one = vec(g, texts_lent(g, item)); ADD(list->targs, list->targ_count, one); ADD(g->late, g->late_count, &list->targs[0]);
    if (into) list->method_name = list->str_val = "collect";
    *e = *call_expr(g, name_expr(g, into ? into : "collected__", list->span), list, list->span); e->site = s;
    *made_ = infer(g, e, to); return true;
}
/* `Vec<&str>` of what gives texts of their own, as `trim()` does here: a list of those, which is seen as one of `&str`. */
static bool own_texts(G *g, Expr *e, T *base, T *want, T **made_) {
    T *to = e->targ_count ? inst(g, e->targs[0], NULL) : want, *t = to ? resolve(to) : NULL, *el = t ? resolve(element(t)) : NULL; Found f;
    if (!el || el->kind != TY_REF || !text(plain(el)) || !find_method(g, base, "next", named(g, "Iterator", 0, NULL, NULL), &f)) return false;
    T *item = project(g, base, "Item", named(g, "Iterator", 0, NULL, NULL), e->span);
    if (!is(resolve(item), "String")) return false;
    e->targs = NULL; e->targ_count = 0; T *own = vec(g, item); ADD(e->targs, e->targ_count, own);
    if (!find_method(g, base, "collect", NULL, &f)) return false;
    use_found(g, e, &f, 1, own, DO_METHOD); *made_ = to; return true;
}
static bool twice(T *t) { t = resolve(t); T *in = t && t->kind == TY_REF ? resolve(t->inner) : NULL; return in && in->kind == TY_REF && !in->is_mut; }
static bool walks(G *g, Expr *e);
/* A step of an iterator, not a list that has a name or that a function gave. */
static bool goes_through(Expr *e) {
    static const char *const steps[] = {"iter","iter_mut","into_iter","map","filter","filter_map","flat_map","flatten","enumerate","rev","take","skip","take_while","skip_while","map_while","step_by","chain","zip","cloned","copied","inspect","peekable","fuse",NULL};
    if (!e || e->kind != EXPR_METHOD_CALL) return false;
    for (int i = 0; steps[i]; ++i) if (eq(name_of(e), steps[i])) return e->arg_count || !eq(steps[i], "take");  /* `cell.take()` is none */
    return false;
}
/* `unzip` and `partition` into a pair of which one is no list: two lists first, and each is handed over one by one. */
static bool parted(G *g, Expr *e, bool unzip, T *want, T **to, T **made_) {
    T *t = want ? resolve(want) : NULL;
    if (unzip && e->targ_count == 4) t = pair(g, inst(g, e->targs[2], NULL), inst(g, e->targs[3], NULL));
    else if (!unzip && e->targ_count) { T *one = inst(g, e->targs[0], NULL); t = pair(g, one, one); }
    *to = t = t && t->kind == TY_TUPLE && t->arg_count == 2 ? t : NULL;
    bool other = false; for (int i = 0; t && i < 2; ++i) { T *in = resolve(t->args[i]); other |= !is_open(in) && !element(in); }
    if (!other) return false;
    Expr *lists = moved(g, e); struct Site *s = lists->site; lists->site = NULL; lists->targs = NULL; lists->targ_count = 0;
    *e = *call_expr(g, name_expr(g, "both_into__", lists->span), lists, lists->span); e->site = s;
    *made_ = infer(g, e, t); return true;
}
static T *chain(G *g, Expr *e, T *on, T *want) {
    const char *n = name_of(e); T *base = plain(on); int count = e->arg_count; Expr **a = e->args; T *truth = simple(g, "bool"), *t;
#define IS(x) eq(n, x)
    if ((is(base, "Option") || is(base, "Result")) && base->arg_count) {
        bool may = is(base, "Option"); T *in = base->args[0], *err = may || base->arg_count < 2 ? NULL : base->args[1], *whole = resolve(on);
        if (whole->kind == TY_REF && resolve(in)->kind != TY_REF && (IS("map") || IS("and_then") || IS("is_some_and")) && !copies(g, in)) in = ref(g, in, whole->is_mut);
        if (count == 1) {
            if (IS("map")) { T *w = plain(want); t = with(g, a[0], in, NULL, w && w->arg_count && eq(w->name, base->name) ? w->args[0] : NULL); return may ? maybe(g, t) : named(g, "Result", 2, t, err); }
            if (IS("and_then")) { t = with(g, a[0], in, NULL, may ? maybe(g, open(g, NULL)) : named(g, "Result", 2, open(g, NULL), err)); return t; }
            if (IS("map_err") && err) { T *w = plain(want); t = with(g, a[0], err, NULL, is(w, "Result") && w->arg_count == 2 && !is_open(resolve(w->args[1])) ? w->args[1] : NULL); return named(g, "Result", 2, in, t); }
            if (IS("or_else")) return with(g, a[0], err, NULL, may ? base : named(g, "Result", 2, in, open(g, NULL)));
            if (IS("ok_or_else")) return named(g, "Result", 2, in, with(g, a[0], NULL, NULL, NULL));
            if (IS("ok_or")) { T *w = plain(want), *to = is(w, "Result") && w->arg_count > 1 ? w->args[1] : NULL; t = infer(g, a[0], NULL); (void)to; return named(g, "Result", 2, in, t); }
            if (IS("unwrap_or_else")) return with(g, a[0], err, NULL, in);
            if (IS("filter") && may) { with(g, a[0], lent(g, in), NULL, truth); return base; }
            if (IS("is_some_and") || IS("is_ok_and") || IS("is_none_or")) { with(g, a[0], in, NULL, truth); return truth; }
            if (IS("is_err_and") && err) { with(g, a[0], err, NULL, truth); return truth; }
            if (IS("inspect")) { with(g, a[0], lent(g, in), NULL, unit(g)); return base; }
            if (IS("get_or_insert_with") && may) { with(g, a[0], NULL, NULL, in); return ref(g, in, true); }
            if (IS("or") || IS("xor")) { give(g, a[0], base); return base; }
        }
        if (count == 2 && IS("map_or")) { t = infer(g, a[0], want); T *r_ = with(g, a[1], in, NULL, t); return r_; }
        if (count == 2 && IS("map_or_else")) { t = with(g, a[0], err, NULL, want); return with(g, a[1], in, NULL, t); }
        if (!count) {
            if (IS("ok") && err) return maybe(g, in);
            if (IS("as_deref") && text(plain(in))) { T *s = ref(g, simple(g, "str"), false); return may ? maybe(g, s) : named(g, "Result", 2, s, ref(g, err, false)); }
            if (IS("err") && err) return maybe(g, err);
            if (IS("cloned") && may && twice(in)) e->method_name = "copied";  /* of a `&&T`: the `&T`, and no T of its own */
            if ((IS("cloned") || IS("copied")) && may) return maybe(g, resolve(in)->kind == TY_REF ? resolve(in)->inner : in);
            if (IS("flatten")) return in;
            if (IS("unwrap_or_default")) return in;
        }
        return NULL;
    }
    if (is(base, "bool") && count == 1 && IS("then")) { T *w = plain(want); return maybe(g, with(g, a[0], NULL, NULL, is(w, "Option") && w->arg_count ? w->args[0] : NULL)); }
    if (is(base, "bool") && count == 1 && IS("then_some")) { T *w = plain(want); t = is(w, "Option") && w->arg_count ? w->args[0] : NULL; if (t) { give(g, a[0], t); return maybe(g, t); } return maybe(g, infer(g, a[0], NULL)); }
    if (is(base, "String") || is(base, "str")) {
        static const struct { const char *names; int of; } gives[] = {{" split_whitespace splitn rsplitn rsplit split_terminator split_inclusive split_ascii_whitespace split lines ", 1}, {" split_once rsplit_once split_at ", 2},
            {" trim trim_start trim_end trim_matches trim_start_matches trim_end_matches ", 7}, {" repeat replacen to_ascii_lowercase to_ascii_uppercase to_owned as_str ", 3}, {" strip_prefix strip_suffix ", 4}, {" char_indices ", 5}, {" eq_ignore_ascii_case is_char_boundary is_ascii ", 6}};
        T *size_ = simple(g, "usize");
        if (IS("as_str") && !count) return ref(g, simple(g, "str"), false);
        if (!takes_last(g, e)) {
            const char *in = fmt(g, " %s ", n); T *own_ = simple(g, "String"), *s = ref(g, simple(g, "str"), false);  /* a part of a text is a `&str`: it may be used twice */
            for (size_t i = 0; i < sizeof(gives) / sizeof(*gives); ++i) if (strstr(gives[i].names, in)) {
                for (int k = 0; k < count; ++k) infer(g, a[k], NULL);
                switch (gives[i].of) { case 1: return vec(g, s); case 2: return eq(n, "split_at") ? pair(g, s, s) : maybe(g, pair(g, s, s)); case 3: return own_; case 7: return s; case 4: return maybe(g, s); case 5: return vec(g, pair(g, simple(g, "usize"), simple(g, "char"))); default: return truth; }
            }
            return NULL;
        }
        T *letter = simple(g, "char");
        for (int i = 0; i + 1 < count; ++i) infer(g, a[i], size_);
        with(g, a[count - 1], letter, NULL, truth);
        static const char *const lists[] = {"split","rsplit","splitn","rsplitn","split_terminator","split_inclusive","matches",NULL}, *const tests[] = {"contains","starts_with","ends_with",NULL};
        for (int i = 0; lists[i]; ++i) if (IS(lists[i])) return vec(g, ref(g, simple(g, "str"), false));
        for (int i = 0; tests[i]; ++i) if (IS(tests[i])) return truth;
        if (IS("find") || IS("rfind")) return maybe(g, size_);
        if (IS("match_indices")) return vec(g, pair(g, size_, ref(g, simple(g, "str"), false)));
        if (IS("split_once") || IS("rsplit_once")) return maybe(g, pair(g, ref(g, simple(g, "str"), false), ref(g, simple(g, "str"), false)));
        if (IS("strip_prefix") || IS("strip_suffix")) return maybe(g, ref(g, simple(g, "str"), false));
        return ref(g, simple(g, "str"), false);  /* trim*_matches */
    }
    if (is(base, "Entry__") && count == 1) {
        if (IS("or_insert")) { give(g, a[0], base->args[0]); return ref(g, base->args[0], true); }
        if (IS("or_insert_with")) { with(g, a[0], NULL, NULL, base->args[0]); return ref(g, base->args[0], true); }
        if (IS("or_insert_with_key") && base->arg_count > 1) { with(g, a[0], ref(g, base->args[1], false), NULL, base->args[0]); return ref(g, base->args[0], true); }
        if (IS("and_modify")) { with(g, a[0], ref(g, base->args[0], true), NULL, unit(g)); return base; }
    }
    T *item = item_of(g, callee(e), on), *size = simple(g, "usize");
    if (is(base, "Entry__")) item = base;
    if (!item) return NULL;
    T *own = element(base) ? element(base) : item, *seen = lent(g, item);
    if (!count) {
        if (IS("rev") || IS("peekable") || IS("fuse") || IS("into_iter") || IS("iter") || IS("by_ref")) return is(base, "Range") ? (IS("rev") ? on : NULL) : IS("rev") || IS("peekable") || IS("fuse") ? on : NULL;
        if (IS("as_str") && is(resolve(item), "char")) return simple(g, "String");  /* what is left of `s.chars()` */
        if (IS("enumerate")) return vec(g, pair(g, size, item));
        if (IS("peek") && element(base)) return maybe(g, seen);  /* what `next` will give, where it is */
        if (IS("cloned") && (twice(item) || lent_twice(g, callee(e)))) e->method_name = "copied";
        if (IS("cloned") || IS("copied")) return vec(g, resolve(item)->kind == TY_REF && !lent_twice(g, callee(e)) ? resolve(item)->inner : item);
        if (IS("or_default") && is(base, "Entry__")) return ref(g, base->args[0], true);
        if (IS("values") && is(base, "Map")) return vec(g, ref(g, base->args[1], false));
        if (IS("values_mut") && is(base, "Map")) return vec(g, ref(g, base->args[1], true));
        if (IS("into_values") && is(base, "Map")) return vec(g, base->args[1]);
        if (IS("unzip")) {
            T *to, *both = resolve(item); if (parted(g, e, true, want, &to, &t)) return t;
            if (both->kind != TY_TUPLE || both->arg_count != 2) return NULL;
            for (int i = 0; to && i < 2; ++i) if (element(resolve(to->args[i]))) try_unify(g, element(resolve(to->args[i])), both->args[i]);
            t = to && element(resolve(to->args[0])) && element(resolve(to->args[1])) ? to : pair(g, vec(g, both->args[0]), vec(g, both->args[1]));
            if (e->targ_count) { e->targs = NULL; e->targ_count = 0; }
            return t;
        }
        if (IS("count")) return size;
        if (IS("next_back") && goes_through(callee(e)) && !is(base, "Range")) { Expr *back = method_expr(g, callee(e), "rev", NULL, e->span); e->callee = back; if (e->lhs) e->lhs = back; e->method_name = e->str_val = "next"; infer(g, back, NULL); return maybe(g, item); }
        if (IS("next_back") && element(base) && callee(e)->kind == EXPR_IDENT) return maybe(g, item);  /* `it.next_back()` of what has a name */
        if (IS("last") && (is(base, "Range") || walks(g, callee(e)))) return maybe(g, item);
        if (IS("min") || IS("max") || IS("next")) return is(base, "Range") || element(base) ? maybe(g, item) : NULL;
        if ((IS("sum") || IS("product")) && gathered(g, e, IS("sum") ? "summed__" : "multiplied__", item, want, &t)) return t;
        if (IS("sum") || IS("product")) {
            T *sum = e->targ_count ? inst(g, e->targs[0], NULL) : want && !is_open(resolve(want)) ? want : plain(item), *of = plain(item);
            if (of && of->kind == TY_INFER && of->name && number(resolve(sum))) try_unify(g, of, sum);  /* `vec![1, 2]` is a list of what is asked for */
            if (!e->targ_count) { ADD(e->targs, e->targ_count, sum); ADD(g->late, g->late_count, &e->targs[0]); }  /* for closures.c */
            return sum;
        }
        if (IS("collect")) {
            if (gathered(g, e, NULL, item, want, &t)) return t;
            bool said = e->targ_count || !want || is_open(resolve(want)); t = collected(g, e, item, want);
            if (!said) { ADD(e->targs, e->targ_count, t); ADD(g->late, g->late_count, &e->targs[0]); }  /* what is wanted there, for closures.c */
            return t;
        }
        if (IS("flatten")) { T *in = plain(item); Found own;
            T *whole = resolve(item); const char *way = whole->kind != TY_REF ? "into_iter" : whole->is_mut ? "iter_mut" : "iter";
            bool own_type = in && !element(in) && !is_open(in) && type_item(g, in), goes = own_type && find_method(g, in, "next", named(g, "Iterator", 0, NULL, NULL), &own);
            if (goes || (own_type && !is(in, "Option") && !is(in, "Result") && find_method(g, in, way, NULL, &own))) {  /* `read_dir(p).into_iter().flatten()`: `.flat_map(|x| x)`; of a HashMap: `|x| x.iter()` */
                Expr *f = node(g, EXPR_CLOSURE, e->span); Param p = {.name = fmt(g, "given%d__", ++g->serial), .span = e->span}; Pattern *is = NEW(Pattern);
                *is = (Pattern){.kind = PAT_IDENT, .name = p.name, .span = e->span}; p.pat = is; ADD(f->closure_params, f->closure_param_count, p); f->rhs = name_expr(g, p.name, e->span); if (!goes) f->rhs = method_expr(g, f->rhs, way, NULL, e->span);
                e->method_name = e->str_val = "flat_map"; ADD(e->args, e->arg_count, f); return chain(g, e, on, want);
            } if (is(in, "Map") && in->arg_count > 1) return vec(g, item_of(g, NULL, item));
            return element(in) ? vec(g, element(in)) : (is(in, "Option") || is(in, "Result")) && in->arg_count ? vec(g, in->args[0]) : NULL; }
        return NULL;
    }
    if (count == 1) {
        if (IS("entry") && is(base, "Map") && base->arg_count > 1) { give(g, a[0], base->args[0]); return named(g, "Entry__", 2, base->args[1], base->args[0]); }
        if (IS("map")) return vec(g, with(g, a[0], item, NULL, NULL));
        if (IS("for_each")) { with(g, a[0], item, NULL, unit(g)); return unit(g); }
        if (IS("filter") || IS("take_while") || IS("skip_while") || IS("inspect")) { with(g, a[0], seen, NULL, IS("inspect") ? unit(g) : truth); return vec(g, item); }
        if (IS("filter_map") || IS("map_while")) { t = open(g, NULL); with(g, a[0], item, NULL, maybe(g, t)); return vec(g, t); }
        if (IS("find_map")) return with(g, a[0], item, NULL, maybe(g, open(g, NULL)));
        if (IS("flat_map")) { t = with(g, a[0], item, NULL, NULL); T *in = plain(t);
            if (is(in, "String") && a[0]->kind == EXPR_CLOSURE) { Expr *gives = a[0]->rhs, *all = method_expr(g, moved(g, gives), "chars", NULL, e->span); *gives = *all; return vec(g, simple(g, "char")); }  /* `c.to_uppercase()` */
            Found own; T *all_ = resolve(t); const char *way = all_ && all_->kind == TY_REF ? all_->is_mut ? "iter_mut" : "iter" : "into_iter";
            if (a[0]->kind == EXPR_CLOSURE && in && !element(in) && !is(in, "Map") && !is(in, "Option") && !is(in, "Result") && !is_open(in) && in_library(g, type_item(g, in)) && !find_method(g, in, "next", named(g, "Iterator", 0, NULL, NULL), &own) && find_method(g, in, way, NULL, &own)) {  /* a set or a map itself: what is in it */
                Expr *gives = a[0]->rhs, *all = method_expr(g, moved(g, gives), way, NULL, gives->span); *gives = *all; t = infer(g, gives, NULL); in = plain(t);
            }
            if (a[0]->kind == EXPR_CLOSURE && in && !element(in) && type_item(g, in) && find_method(g, in, "next", named(g, "Iterator", 0, NULL, NULL), &own)) {  /* `map.values()`: all of them */
                Expr *gives = a[0]->rhs, *was = moved(g, gives), *all = call_expr(g, name_expr(g, "every__", was->span), was, was->span); *gives = *all; t = infer(g, gives, NULL);
            }
            T *one = item_of(g, NULL, t); return vec(g, one ? one : is(in, "Option") && in->arg_count ? in->args[0] : open(g, NULL)); }
        if (IS("find")) { with(g, a[0], seen, NULL, truth); return maybe(g, item); }
        if (IS("position") || IS("rposition")) { with(g, a[0], item, NULL, truth); return maybe(g, size); }
        if (IS("nth") || IS("nth_back")) { infer(g, a[0], size); return is(base, "Range") || element(base) ? maybe(g, item) : NULL; }
        if (IS("any") || IS("all")) { with(g, a[0], item, NULL, truth); return truth; }
        if (IS("partition")) { T *to; if (parted(g, e, false, want, &to, &t)) return t;
            with(g, a[0], seen, NULL, truth); T *v = vec(g, item), *w = plain(want);
            for (int i = 0; w && w->kind == TY_TUPLE && i < w->arg_count; ++i) if (element(resolve(w->args[i]))) try_unify(g, element(resolve(w->args[i])), item);
            return want && !is_open(resolve(want)) ? want : pair(g, v, v); }
        if (IS("min_by_key") || IS("max_by_key")) { with(g, a[0], seen, NULL, NULL); return maybe(g, item); }
        if (IS("min_by") || IS("max_by")) { with(g, a[0], seen, seen, simple(g, "Ordering")); return maybe(g, item); }
        if (IS("reduce")) { with(g, a[0], item, item, item); return maybe(g, item); }
        if (IS("sort_by") || IS("sort_unstable_by")) { with(g, a[0], lent(g, own), lent(g, own), simple(g, "Ordering")); return unit(g); }
        if (IS("sort_by_key") || IS("sort_unstable_by_key") || IS("sort_by_cached_key") || IS("dedup_by_key")) { with(g, a[0], lent(g, own), NULL, NULL); return unit(g); }
        if (IS("partition_point") && element(base)) { with(g, a[0], lent(g, own), NULL, truth); return size; }
        if (IS("binary_search_by") && element(base)) { with(g, a[0], lent(g, own), NULL, simple(g, "Ordering")); return named(g, "Result", 2, size, size); }
        if (IS("retain") && element(base)) { with(g, a[0], lent(g, own), NULL, truth); return unit(g); }
        if (IS("retain") && is(base, "Map")) { with(g, a[0], ref(g, base->args[0], false), ref(g, base->args[1], true), truth); return unit(g); }
        if (IS("skip") || IS("take") || IS("step_by")) { infer(g, a[0], size); return vec(g, item); }
        if (IS("try_for_each")) { t = with(g, a[0], item, NULL, want && !is_open(resolve(want)) ? want : NULL); if (!e->want && !e->targ_count && t) { e->want = t; ADD(g->late, g->late_count, &e->want); } return t; }
        if (IS("zip")) { t = array_as_list(g, a[0], infer(g, a[0], NULL)); T *other = item_of(g, a[0], t); return other ? vec(g, pair(g, item, other)) : NULL; }
        if (IS("chain")) { T *more = item_of(g, a[0], infer(g, a[0], NULL)); if (more) try_unify(g, item, more); return vec(g, item); }
        if ((IS("windows") || IS("chunks") || IS("chunks_exact")) && element(base)) { infer(g, a[0], size); return vec(g, ref(g, type(g, TY_SLICE, NULL, own), false)); }
        return NULL;
    }
    if (count == 2 && IS("scan")) { t = infer(g, a[0], NULL); T *one = open(g, NULL); with(g, a[1], ref(g, t, true), item, maybe(g, one)); return vec(g, one); }
    if (count == 2 && IS("binary_search_by_key") && element(base)) { T *key = open(g, NULL); infer(g, a[0], ref(g, key, false)); try_unify(g, resolve(a[0]->known), ref(g, key, false)); with(g, a[1], lent(g, own), NULL, key); return named(g, "Result", 2, size, size); }
    if (count == 2 && (IS("fold") || IS("rfold"))) { t = infer(g, a[0], want); return with(g, a[1], t, item, t); }
    if (count == 2 && IS("try_fold")) { t = infer(g, a[0], NULL); t = with(g, a[1], t, item, want); if (!e->want && !e->targ_count && t) { e->want = t; ADD(g->late, g->late_count, &e->want); } return t; }
#undef IS
    return NULL;
}
static bool cased(G *g, Expr *e) {
    if (!e || e->kind != EXPR_METHOD_CALL || e->arg_count || (!eq(name_of(e), "to_uppercase") && !eq(name_of(e), "to_lowercase"))) return false;
    return is(plain(infer(g, callee(e), NULL)), "char");
}
static T *waited(G *g, T *t);
/* A `T` of the function at hand that is a `&U` in this copy of it: `(*x).clone()` is one of the `T`. */
static bool stands_for_ref(G *g, T *t) {
    for (const Sub *s = g->like ? g->by : NULL; s; s = s->up) for (int i = 0; i < s->count; ++i) if (resolve(s->types[i])->kind == TY_REF && same(g, s->types[i], t)) return true;
    return false;
}
/* What is gone through is a list of `&T`, seen through a `&`: one of them is a `&&T`, which is written `&T` here. */
static bool lent_twice(G *g, Expr *e) {
    static const char *const same_ones[] = {"filter","rev","skip","take","skip_while","take_while","step_by","inspect","peekable","fuse","by_ref","chain","into_iter","iter",NULL};
    for (; e && e->kind == EXPR_METHOD_CALL && callee(e); e = callee(e)) {
        bool on = false; for (int i = 0; same_ones[i]; ++i) on |= eq(name_of(e), same_ones[i]);
        if (!on) return false;
        T *whole = resolve(infer(g, callee(e), NULL)), *el = element(plain(whole)); el = el ? resolve(el) : NULL;
        if (el && el->kind == TY_REF && (whole->kind == TY_REF || (eq(name_of(e), "iter") && callee(e)->kind != EXPR_METHOD_CALL))) return true;
    }
    return false;
}
static bool native(T *t);
/* A `Box<dyn Iterator>` is one itself: this is what goes through it. */
static Expr *dealt(G *g, Expr *of, Expr *box, T *base) {
    Expr *now = call_expr(g, name_expr(g, "dealt__", of->span), box, of->span); T *item = assoc(g, base, "Item", NULL, of->span); if (item) ADD(now->targs, now->targ_count, item);
    return now;
}
static bool boxed_iterator(G *g, T *t) { Found f; T *in = resolve(t)->kind == TY_REF ? NULL : box_of(t); return in && in->kind == TY_DYN && find_method(g, in, "next", named(g, "Iterator", 0, NULL, NULL), &f) && f.trait && eq(f.trait->name, "Iterator"); }
/* `list.extend(it)` of what is no list and has a `next`: all of it first, as a list of the same. */
static void all_of_it(G *g, Expr *e, T *into) {
    Expr *of = e->args[0]; T *t = infer(g, of, NULL), *to = element(into); Found f;
    if (boxed_iterator(g, t)) t = infer(g, of = e->args[0] = dealt(g, of, of, box_of(t)), NULL);
    T *it = plain(t);
    if (is_open(it) || element(it) || native(it) || is(it, "Range") || is(it, "Map") || !type_item(g, it) || !find_method(g, it, "next", named(g, "Iterator", 0, NULL, NULL), &f)) return;
    T *item = resolve(project(g, it, "Item", named(g, "Iterator", 0, NULL, NULL), e->span)); if (!item || is_open(item)) return;
    if (item->kind == TY_REF && !item->is_mut && resolve(to)->kind != TY_REF && !text(item->inner)) { of = method_expr(g, of, "copied", NULL, of->span); item = resolve(item->inner); }
    try_unify(g, to, item);
    Expr *all = method_expr(g, of, "collect", NULL, of->span); T *list = vec(g, to); ADD(all->targs, all->targ_count, list); ADD(g->late, g->late_count, &all->targs[0]); e->args[0] = all;
}
/* `set.extend(&list)`, as `Extend<&T>` has it: of what is lent there, copies go in. */
static void copied_into(G *g, Expr *e, T *into) {
    T *t = one_by_one(g, e->args[0], infer(g, e->args[0], NULL)), *it = plain(t); Sub *s; Impl *im;
    if (is_open(it) || implements(g, it, named(g, "Iterator", 0, NULL, NULL), &s, &im) != YES) return;
    T *item = resolve(project(g, it, "Item", named(g, "Iterator", 0, NULL, NULL), e->span)), *to = resolve(into->args[0]);
    const char *how = NULL;
    if (into->arg_count == 1 && item && item->kind == TY_REF && !is_open(to) && (to->kind != TY_REF ? !(text(to) && is(resolve(item->inner), "str")) : resolve(item->inner)->kind == TY_REF && resolve(to->inner)->kind != TY_REF)) how = "copied";
    if (into->arg_count == 2 && item && item->kind == TY_TUPLE && item->arg_count == 2 && resolve(item->args[0])->kind == TY_REF && resolve(item->args[1])->kind == TY_REF && !is_open(to) && to->kind != TY_REF) how = "pairs_copied__";
    if (!how) return;
    Expr *of = e->args[0]; e->args[0] = into->arg_count == 1 ? method_expr(g, of, how, NULL, of->span) : call_expr(g, name_expr(g, how, of->span), of, of->span);
}
/* What takes an iterator by `&mut`: one with a name can be asked again afterwards. */
static bool goes_on(const char *n) {
    static const char *const all[] = {"next","find","find_map","any","all","position","try_for_each",NULL};
    for (int i = 0; all[i]; ++i) if (eq(n, all[i])) return true;
    return false;
}
/* `std::iter::once(x)` and the like, which closures.c writes out as they are. */
static bool of_iter(Expr *e) { Expr *f = callee(e); return f && f->path_len > 1 && eq(f->path_segs[f->path_len - 2], "iter"); }
/* A method that cuts a text, by its name. */
static bool cuts(const char *n) {
    static const char *const names[] = {"split", "rsplit", "splitn", "rsplitn", "split_terminator", "split_inclusive", "split_whitespace", "split_ascii_whitespace", "lines", "matches", "chars", NULL};
    for (int i = 0; names[i]; ++i) if (eq(n, names[i])) return true;
    return false;
}
/* `text.split(..)` and its like, written right here. */
static bool gives_parts(Expr *e) {
    if (!e || e->kind != EXPR_METHOD_CALL || !callee(e)) return false;
    if (is(plain(callee(e)->known), "Path__std") && (eq(name_of(e), "components") || eq(name_of(e), "iter"))) return true;
    return text(plain(callee(e)->known)) && cuts(name_of(e));
}
/* Whether a type parameter stands for this `&`. */
static bool stands(G *g, T *t) { t = resolve(t); return t && t->kind == TY_REF && (t->stands || (g->fn && g->fn->gives_out && same(g, t, g->fn->gives_out))); }
/* An iterator, also one with a name: `take`, `chain` and `by_ref` of one over bytes are not those of `Read`. */
static bool walks_before(G *g, Expr *e, int lets) {
    if (goes_through(e) || gives_parts(e)) return true;
    if (e && e->kind == EXPR_METHOD_CALL) return eq(name_of(e), "bytes") || eq(name_of(e), "drain") || ((eq(name_of(e), "by_ref") || eq(name_of(e), "clone")) && walks_before(g, callee(e), lets));
    if (e && e->kind == EXPR_IDENT) for (int i = lets - 1; i >= 0; --i) if (eq(g->untold[i].let->let_pat->name, e->str_val)) return walks_before(g, g->untold[i].let->let_init, i);  /* in `let c = c.clone()` the other c is the one before */
    return false;
}
static bool walks(G *g, Expr *e) { return walks_before(g, e, g->untold_count); }
/* What a field gets: an iterator in one whose type is a parameter stays one, `Pairs { it: v.iter() }`. */
static T *give_field(G *g, Expr *e, T *of, T *to, Item *it, Sub *s) {
    if (!of || of->kind != TY_PARAM || !is_open(resolve(to)) || resolve(to)->name) return give(g, e, to);
    bool asked = asks_each(g, it, s, to);
    if (!asked && e->kind == EXPR_METHOD_CALL && callee(e) && !e->known && !callee(e)->known && !e->arg_count && eq(name_of(e), "chars")) infer(g, callee(e), NULL);
    if (!asked && !walks(g, e)) return give(g, e, to);
    T *t = infer(g, e, NULL), *in = plain(t), *on = e->kind == EXPR_METHOD_CALL && callee(e) ? plain(callee(e)->known) : NULL;
    if (asked || (in && element(in) && (in->kind != TY_ARRAY || eq(name_of(e), "into_iter")) && !(on && type_item(g, on) && !in_library(g, type_item(g, on))))) t = one_by_one(g, e, t);
    coerce(g, e, t, to); return t;
}
/* A type with a `next`, or a set, map or queue of the library: closures.c has no loop for it. */
static bool own_iterator(G *g, T *t) {
    Found f; t = plain(t);
    if (!t || is_open(t) || element(t) || native(t) || is(t, "Range") || is(t, "Map") || is(t, "Option") || is(t, "Result") || !type_item(g, t) || text(t)) return false;
    return find_method(g, t, "next", named(g, "Iterator", 0, NULL, NULL), &f) || (in_library(g, type_item(g, t)) && find_method(g, t, "into_iter", NULL, &f));
}
static bool own_iterator(G *g, T *t);
/* `v.iter().map(f).chain(set.iter())`: a list, and then what has a `next` of its own. The list is gone through one by one, too, from where
 * its steps start, so that each step is done when its turn comes; nothing of it has a type yet. */
static void joins_iterator(G *g, Expr *e) {
    const char *n = name_of(e); if (e->arg_count != 1 || !(eq(n, "chain") || eq(n, "zip")) || (g->fn && in_library(g, g->fn)) || e->args[0]->kind == EXPR_CLOSURE) return;
    Expr *from = callee(e); while (goes_through(from) && !eq(name_of(from), "iter") && !eq(name_of(from), "iter_mut") && !eq(name_of(from), "into_iter")) from = callee(from);
    if (from->known || !own_iterator(g, infer(g, e->args[0], NULL))) return;
    T *t = infer(g, from, NULL); Expr *by = from->kind == EXPR_CALL ? callee(from) : NULL;
    if (by && by->path_len > 1 && eq(by->path_segs[by->path_len - 2], "iter") && element(plain(t)) && (eq(name_of(by), "once") || eq(name_of(by), "empty") || eq(name_of(by), "repeat_n"))) {
        Expr *list = method_expr(g, moved(g, from), "collect", NULL, e->span); T *all = vec(g, element(plain(t))); ADD(list->targs, list->targ_count, all); ADD(g->late, g->late_count, &list->targs[0]); *from = *list; t = infer(g, from, NULL);
    }
    if (element(plain(t)) || is(plain(t), "Range")) one_by_one(g, from, t);
}
/* `boxed.take(4)`: a method that takes `self`, of the impl for a `Box`, gets the Box and not what is in it. */
static bool whole_box(const Found *f) { return f->im && f->im->trait && is(resolve(f->im->of), "Box") && f->fn->param_count && f->fn->params[0].is_self && !f->fn->params[0].self_ref && !f->fn->self_in_box; }
static T *method_on(G *g, Expr *e, T *on, T *want, bool *done) {
    const char *n = name_of(e); Found f;
    g->asked = callee(e);
    T *base = plain(on);
    *done = true;
    if (is_open(base) && !(base && base->name)) { *done = false; return NULL; }
    if (clack_only_vec(n) && !walks(g, callee(e)) && element(base) && !(g->fn && from_std(g, g->fn)) && (base->kind == TY_SLICE || (callee(e)->kind == EXPR_METHOD_CALL && callee(e)->of_range && eq(name_of(callee(e)), "slice"))) && !(find_method(g, base, n, NULL, &f) && f.im && !from_std(g, f.im->it)))
        { error(g, e->span, "CL3009", fmt(g, "a part of a list has no `%s`: it cannot get longer or shorter", n), NULL); return open(g, NULL); }
    if (is(base, "String") && cased(g, callee(e))) {  /* what `c.to_uppercase()` gives is gone through one by one in Rust, and a text here */
        static const char *const each[] = {"next","collect","chain","map","filter","for_each","all","any","count","last","zip","eq","fold","rev","filter_map","flat_map","enumerate","nth","take","skip",NULL};
        for (int i = 0; each[i]; ++i) if (eq(n, each[i])) {
            Expr *was = callee(e), *now = method_expr(g, was, "chars", NULL, was->span); if (e->callee == was) e->callee = now; if (e->lhs == was) e->lhs = now;
            return method_on(g, e, infer(g, now, NULL), want, done);
        }
    }
    if ((eq(n, "chain") || eq(n, "zip")) && e->arg_count == 1 && element(base) && callee(e) && !own_iterator(g, base)) {  /* `list.iter().chain(set.iter())`: the other one is gone through with its `next`, so the list is, too */
        T *more = plain(infer(g, e->args[0], NULL));
        if (own_iterator(g, more)) {
            Expr *was = callee(e), *now = NEW(Expr); *now = *was; if (e->callee == was) e->callee = now; if (e->lhs == was) e->lhs = now;
            return method_on(g, e, one_by_one(g, now, on), want, done);
        }
    }
    if ((eq(n, "get") || eq(n, "get_mut")) && e->arg_count == 1 && json_value(g, base)) {  /* `value.get(0)`: in a list, by its place */
        T *at = resolve(e->args[0]->known ? e->args[0]->known : infer(g, e->args[0], NULL));
        if (at && ((at->kind == TY_INFER && at->name == INT) || (at->kind == TY_NAMED && integer(at->name)))) e->method_name = e->str_val = (char *)(n = eq(n, "get") ? "item__" : "item_mut__");
    }
    if (eq(n, "cycle") && !e->arg_count && !(type_item(g, base) && !in_library(g, type_item(g, base)) && find_method(g, base, n, NULL, &f))) {  /* all of it once, and that again and again */
        T *item = item_of(g, callee(e), on); if (!item && find_method(g, base, "next", named(g, "Iterator", 0, NULL, NULL), &f)) item = project(g, base, "Item", named(g, "Iterator", 0, NULL, NULL), e->span);
        if (item) {
            Expr *list = moved(g, e); struct Site *s = list->site; list->site = NULL; list->method_name = list->str_val = "collect";
            T *all = vec(g, texts_lent(g, item)); ADD(list->targs, list->targ_count, all); ADD(g->late, g->late_count, &list->targs[0]);
            *e = *call_expr(g, name_expr(g, "cycled__", list->span), list, list->span); e->site = s; return infer(g, e, NULL);
        }
    }
    if (eq(n, "extend") && e->arg_count == 1 && type_item(g, base) && in_library(g, type_item(g, base)) && base->arg_count && find_method(g, base, "extend", NULL, &f) && !(g->fn && in_library(g, g->fn))) copied_into(g, e, base);
    if (eq(n, "extend") && e->arg_count == 1 && is(base, "Map") && !walks(g, e->args[0])) {  /* a whole map goes into another */
        T *more = resolve(infer(g, e->args[0], NULL));
        if (more && more->kind != TY_REF && is(more, "Map")) {
            Expr *to = resolve(on)->kind == TY_REF ? callee(e) : unary(g, TOK_AMP, true, callee(e)), *in = e->args[0]; struct Site *s = e->site; Expr *f = name_expr(g, "map_extend__", e->span); f->names_item = true;
            *e = *call_expr(g, f, to, e->span); ADD(e->args, e->arg_count, in); e->site = s; return infer(g, e, want);
        }
    }
    if (eq(n, "extend") && e->arg_count == 1 && cased(g, e->args[0])) { Expr *of = e->args[0]; e->args[0] = method_expr(g, of, "chars", NULL, of->span); }
    if (eq(n, "extend") && e->arg_count == 1 && (text(base) || element(base) || in_library(g, type_item(g, base))) && is(plain(infer(g, e->args[0], NULL)), "Option")) {  /* one or none */
        Expr *of = e->args[0]; e->args[0] = method_expr(g, of, "many__", NULL, of->span);
    }
    if (eq(n, "extend") && e->arg_count == 1 && element(base) && !(g->fn && in_library(g, g->fn))) all_of_it(g, e, base);
    if (eq(n, "extend") && e->arg_count == 1 && element(base) && resolve(element(base))->kind == TY_REF && !resolve(element(base))->is_mut) {  /* where each of them is, and no copies of them */
        Expr *of = e->args[0]; bool iter = of->kind == EXPR_METHOD_CALL && eq(name_of(of), "iter") && !of->arg_count, lent = of->kind == EXPR_UNARY && of->op == TOK_AMP && !of->is_mut_ref;
        T *from = iter || lent ? element(plain(infer(g, iter ? callee(of) : operand(of), NULL))) : NULL;
        if (from && !is_open(resolve(from)) && resolve(from)->kind != TY_REF) {
            if (lent) of = method_expr(g, operand(of), "iter", NULL, of->span);
            Expr *all = method_expr(g, of, "collect", NULL, of->span); T *list = vec(g, element(base)); ADD(all->targs, all->targ_count, list); ADD(g->late, g->late_count, &all->targs[0]); e->args[0] = all;
        }
    }
    if (e->arg_count == 1 && walks(g, callee(e)) && element(base)) {  /* `a.iter().eq(b.iter())`: one after the other, as two lists are compared */
        static const struct { const char *name; TokenKind op; } all[] = {{"eq",TOK_EQEQ},{"ne",TOK_NEQ},{"lt",TOK_LT},{"le",TOK_LE},{"gt",TOK_GT},{"ge",TOK_GE},{"cmp",TOK_EOF},{"partial_cmp",TOK_EOF}};
        for (size_t i = 0; i < sizeof(all) / sizeof(*all); ++i) if (eq(n, all[i].name)) {
            Expr *with[2] = {callee(e), e->args[0]}; T *of = resolve(infer(g, e->args[0], NULL)); struct Site *s = e->site; Span at = e->span;
            if (!of || !element(plain(of))) break;
            for (int k = 0; k < 2; ++k) { T *t = k ? of : resolve(on), *item = item_of(g, with[k], t); if (!item) item = element(plain(t));
                Expr *list = method_expr(g, k && !walks(g, with[k]) ? method_expr(g, with[k], t->kind == TY_REF ? "iter" : "into_iter", NULL, at) : with[k], "collect", NULL, at); T *whole = vec(g, texts_lent(g, item)); ADD(list->targs, list->targ_count, whole); ADD(g->late, g->late_count, &list->targs[0]); with[k] = list; }
            Expr *now = all[i].op != TOK_EOF ? node(g, EXPR_BINARY, at) : method_expr(g, with[0], n, unary(g, TOK_AMP, false, with[1]), at);
            if (all[i].op != TOK_EOF) { now->op = all[i].op; now->lhs = with[0]; now->rhs = with[1]; }
            *e = *now; e->site = s; return infer(g, e, want);
        }
    }
    if (e->arg_count == 1 && (number(base) || is(base, "bool") || is(base, "char")) && !is_open(base)) {  /* `n.eq(&0)`: `n == 0` */
        static const struct { const char *name; TokenKind op; } all[] = {{"eq",TOK_EQEQ},{"ne",TOK_NEQ},{"lt",TOK_LT},{"le",TOK_LE},{"gt",TOK_GT},{"ge",TOK_GE}};
        for (size_t i = 0; i < sizeof(all) / sizeof(*all); ++i) if (eq(n, all[i].name)) {
            Expr *with[2] = {callee(e), e->args[0]}; T *of[2] = {resolve(on), resolve(infer(g, e->args[0], ref(g, base, false)))}; struct Site *s = e->site;
            if (of[1]->kind != TY_REF || !try_unify(g, plain(of[1]), base)) break;
            for (int k = 0; k < 2; ++k) for (; of[k]->kind == TY_REF; of[k] = resolve(of[k]->inner)) with[k] = with[k]->kind == EXPR_UNARY && with[k]->op == TOK_AMP ? operand(with[k]) : unary(g, TOK_STAR, false, with[k]);
            Expr *now = node(g, EXPR_BINARY, e->span); now->op = all[i].op; now->lhs = with[0]; now->rhs = with[1];
            *e = *now; e->site = s; return infer(g, e, want);
        }
    }
    if (eq(n, "clone_from") && e->arg_count == 1 && !stand_in(g, base) && !would_find(g, base, n, NULL, &f)) {  /* `x = y.clone()` */
        Expr *to = callee(e); struct Site *s = e->site; Span at = e->span; T *t = resolve(on); if (t->kind == TY_REF) { to = unary(g, TOK_STAR, false, to); t = resolve(t->inner); }
        Expr *put = node(g, EXPR_ASSIGN, at); put->op = TOK_EQ; put->lhs = to; put->rhs = method_expr(g, e->args[0], "clone", NULL, at); *e = *put; e->site = s; return infer(g, e, want);
    }
    if (eq(n, "clone") && !e->arg_count && stands(g, on) && !resolve(on)->is_mut) { struct Site *s = e->site; Expr own = *callee(e); *e = own; if (s && !e->site) e->site = s; return on; }  /* of a `T` that is a `&` */
    if (eq(n, "clone") && !e->arg_count && twice(on)) { struct Site *s = e->site; *e = *unary(g, TOK_STAR, false, moved(g, callee(e))); e->site = s; return infer_any(g, e, want); }  /* of a `&&T`: the `&T` */
    if (eq(n, "clone") && !e->arg_count && base && base->kind == TY_ARRAY && element(base)) return base;  /* an array, not a list */
    if (eq(n, "clone") && !e->arg_count && resolve(on)->kind == TY_REF && !resolve(on)->is_mut && callee(e)->kind == EXPR_UNARY && callee(e)->op == TOK_STAR && (stands_for_ref(g, on) || implements(g, base, named(g, "Clone", 0, NULL, NULL), NULL, NULL) == NO)) { struct Site *s = e->site; *e = *callee(e); if (s) e->site = s; return on; }
    if (eq(n, "as_ref") && !e->arg_count && type_item(g, base) && !pointer_to(g, base) && !shares(base) && !stand_in(g, base) && !is(base, "Option") && !is(base, "Result") && !would_find(g, base, n, NULL, &f) && !dereferenced(g, &(Expr *){callee(e)}, base, false)) {
        struct Site *s = e->site; Expr *of = callee(e); Span at = e->span;  /* a `Cow` is what it would own: what it refers to is the thing itself */
        if (resolve(on)->kind == TY_REF) { *e = *of; if (s && !e->site) e->site = s; return on; }
        memset(e, 0, sizeof(*e)); e->kind = EXPR_UNARY; e->op = TOK_AMP; e->rhs = of; e->span = at; e->site = s; return ref(g, base, false);
    }
    if (shares(base) && eq(n, "as_ref") && !e->arg_count && base->arg_count) {
        T *in = resolve(base->args[0]); struct Site *s = e->site; Expr *of = unary(g, TOK_STAR, false, callee(e)); if (resolve(on)->kind == TY_REF) of = unary(g, TOK_STAR, false, of);
        if (box_of(in) && box_of(in)->kind == TY_DYN) of = unary(g, TOK_STAR, false, of);
        if (!text(in)) { *e = *unary(g, TOK_AMP, false, of); e->site = s; return infer_any(g, e, want); }
    }
    if (box_of(base) && box_of(base)->kind == TY_DYN && (eq(n, "as_ref") || eq(n, "as_mut"))) {
        Expr *of = callee(e); T *in = box_of(base); bool mut = eq(n, "as_mut"); Expr *star = unary(g, TOK_STAR, false, of);
        memset(e, 0, sizeof(*e)); e->kind = EXPR_UNARY; e->op = TOK_AMP; e->is_mut_ref = mut; e->rhs = star; e->span = of->span; star->known = in;
        return ref(g, in, mut);
    }
    Expr *whole_ = callee(e); bool opened = false;
    if (pointer_to(g, base) && !(g->fn && in_library(g, g->fn) && pointer_to(g, plain(g->self)))) {  /* one level at a time: `a.lock()` of an Arc<Mutex<T>> */
        for (T *in; !would_find(g, base, n, NULL, &f) && (in = pointer_to(g, base)) && in->kind != TY_DYN; base = plain(in)) {
            Expr *was = callee(e), *now = unboxed(g, was); now->known = in; now->lhs->known = named(g, "Vec", 1, in, NULL); now->rhs->known = named(g, "usize", 0, NULL, NULL);
            opened = true;
            if (e->callee == was) e->callee = now;
            if (e->lhs == was) e->lhs = now;
        }
        if (opened && !is_open(base) && (find_method(g, base, n, NULL, &f) ? changes_it(&f, n) : !type_item(g, base) && clack_mutates_receiver(n))) to_change(g, callee(e));
        if (box_of(base) && box_of(base)->kind == TY_DYN && (!would_find(g, base, n, NULL, &f) || (f.fn->span.file_id == g->library_file && !whole_box(&f) && would_find(g, box_of(base), n, NULL, &f)))) base = box_of(base);
    }
    if (base->kind == TY_DYN && resolve(on)->kind != TY_REF && box_of(on) && !eq(n, "wait__") && find_method(g, base, n, named(g, "Iterator", 0, NULL, NULL), &f) && f.trait && eq(f.trait->name, "Iterator") && f.fn->span.file_id == g->library_file && f.fn->param_count && (f.fn->generic_count || !f.fn->params[0].self_ref)) {
        Expr *was = callee(e), *now = dealt(g, was, whole_, base); if (e->callee == was) e->callee = now; if (e->lhs == was) e->lhs = now;  /* a `Box<dyn Iterator>` is one itself */
        return method_on(g, e, infer(g, now, NULL), want, done);
    }
    if ((eq(n, "into_boxed_str") && text(base)) || (eq(n, "into_boxed_slice") && element(base))) { Expr *of = callee(e); struct Site *s = e->site; Expr own = *of; *e = own; if (s && !e->site) e->site = s; return on; }  /* a `Box<str>` is a String here */
    if ((eq(n, "range") || eq(n, "range_mut")) && e->arg_count == 1 && e->args[0]->kind == EXPR_RANGE && type_item(g, base) && in_library(g, type_item(g, base))) {  /* of a sorted map or set */
        Expr *r = e->args[0], *ends[2] = {r->lhs, r->rhs}, *closed = node(g, EXPR_BOOL, r->span); closed->bool_val = r->range_inclusive;
        e->args = NULL; e->arg_count = 0; e->targ_count = 0;
        for (int i = 0; i < 2; ++i) { Expr *x = ends[i]; while (x && x->kind == EXPR_UNARY && x->op == TOK_AMP && !is(base->arg_count ? resolve(base->args[0]) : NULL, "&")) x = operand(x);
            if (x && base->arg_count && is(resolve(base->args[0]), "String")) x = method_expr(g, x, "to_string", NULL, x->span);
            Expr *one = x ? call_expr(g, name_expr(g, "Some", r->span), x, r->span) : name_expr(g, "None", r->span); ADD(e->args, e->arg_count, one); }
        ADD(e->args, e->arg_count, closed); e->method_name = e->str_val = fmt(g, "%s__", n); n = e->method_name;
    }
    if (eq(n, "collect") && !e->arg_count && type_item(g, base)) { T *made_ = NULL; if (own_texts(g, e, base, want, &made_)) return made_; }
    if (eq(n, "write_fmt") && e->arg_count == 1 && !text(base) && !find_method(g, base, n, NULL, &f) && find_method(g, base, "write_str", NULL, &f)) {  /* `write!(f, ..)` to what takes text */
        e->method_name = e->str_val = "write_str"; n = "write_str"; e->args[0] = unary(g, TOK_AMP, false, e->args[0]);
    }
    if (eq(n, "as_bytes") && !e->arg_count && text(base) && callee(e) && callee(e)->kind != EXPR_STR && !(g->fn && in_library(g, g->fn))) {  /* a reference into the text */
        Expr *of = callee(e); struct Site *s = e->site; Span at = e->span;
        if (opened || resolve(on)->kind != TY_REF) { Expr *lent = unary(g, TOK_AMP, false, of); lent->known = ref(g, base, false); of = lent; }
        memset(e, 0, sizeof(*e)); e->kind = EXPR_CALL; e->callee = name_expr(g, "text_bytes__", at); e->span = at; e->site = s; ADD(e->args, e->arg_count, of);
        return infer_any(g, e, want);
    }
    if ((eq(n, "sort") || eq(n, "sort_unstable") || (eq(n, "contains") && e->arg_count == 1)) && element(base) && (type_item(g, resolve(element(base))) || (*n == 's' && (compound(resolve(element(base))) || (resolve(element(base))->kind == TY_REF && (!text(plain(element(base))) || resolve(resolve(element(base))->inner)->kind == TY_REF))))) && !box_of(element(base)) && !(g->fn && in_library(g, g->fn))) {  /* by the order, or the `==`, of what is in it */
        bool sort = *n == 's'; Expr *of = callee(e), *f_ = name_expr(g, sort ? "sort__" : "contains__", e->span); struct Site *s = e->site; Span at = e->span; Expr *arg = sort ? NULL : e->args[0];
        if (sort || !by_nature_eq(g, resolve(element(base)))) {
            if (opened || resolve(on)->kind != TY_REF) { Expr *lent = unary(g, TOK_AMP, sort, of); lent->known = ref(g, base, sort); of = lent; }
            memset(e, 0, sizeof(*e)); e->kind = EXPR_CALL; e->callee = f_; e->span = at; e->site = s; ADD(e->args, e->arg_count, of); if (arg) ADD(e->args, e->arg_count, arg);
            return infer_any(g, e, want);
        }
    }
    if (is(base, "JoinHandle") && base->arg_count && eq(n, "join") && !e->arg_count) {  /* `std::task::join(h)` */
        Expr *of = callee(e), *f = path_expr(g, "std", "task", e->span); struct Site *s = e->site; Span at = e->span;
        ADD(f->path_segs, f->path_len, "join"); f->str_val = "std::task::join";
        memset(e, 0, sizeof(*e)); e->kind = EXPR_CALL; e->callee = f; e->span = at; e->site = s; ADD(e->args, e->arg_count, of);
        return waited(g, base);
    }
    if (eq(n, "parse") && text(base) && !e->arg_count) {  /* `s.parse::<T>()` is `T::from_str(s)` */
        T *w = plain(want), *to = e->targ_count ? inst(g, e->targs[0], NULL) : is(w, "Result") && w->arg_count ? w->args[0] : open(g, NULL);
        Expr *of = callee(e), *from = path_expr(g, "FromStr", "from_str", e->span); struct Site *s = e->site; Span at = e->span;
        T *as = named(g, "FromStr", 0, NULL, NULL), *asked = NEW(T); *asked = *type(g, TY_INFER, NULL, to); asked->of_trait = as; from->on_type = asked;
        if (opened || resolve(on)->kind != TY_REF) { Expr *lent = unary(g, TOK_AMP, false, of); lent->known = ref(g, base, false); of = lent; }
        memset(e, 0, sizeof(*e)); e->kind = EXPR_CALL; e->callee = from; e->span = at; e->site = s; ADD(e->args, e->arg_count, of);
        return infer_any(g, e, want);
    }
    if (eq(n, "slice") && e->of_range && text(base)) { for (int i = 0; i < e->arg_count; ++i) give(g, e->args[i], named(g, "usize", 0, NULL, NULL)); return named(g, "String", 0, NULL, NULL); }
    if (eq(n, "slice") && e->arg_count == 1 && element(base)) { give(g, e->args[0], named(g, "usize", 0, NULL, NULL)); return named(g, "Vec", 1, element(base), NULL); }  /* `v[1..]` */
    if (eq(n, "slice") && text(base) && e->arg_count) { for (int i = 0; i < e->arg_count; ++i) give(g, e->args[i], named(g, "usize", 0, NULL, NULL)); return named(g, "String", 0, NULL, NULL); }  /* `s[1..]` */
    if (eq(n, "as_str") && !e->arg_count && callee(e)->kind == EXPR_METHOD_CALL && eq(name_of(callee(e)), "chars") && !callee(e)->arg_count && callee(callee(e)) && text(plain(infer(g, callee(callee(e)), NULL)))) {  /* `s.chars().as_str()`: nothing of it was taken yet */
        e->callee = e->lhs = callee(callee(e)); return ref(g, named(g, "str", 0, NULL, NULL), false);
    }
    if ((eq(n, "trim") || eq(n, "as_str")) && text(base) && !e->arg_count) return ref(g, named(g, "str", 0, NULL, NULL), false);
    if (eq(n, "to_vec") && !e->arg_count && element(base)) return vec(g, element(base));
    if (eq(n, "extend_from_slice") && e->arg_count == 1 && element(base)) { T *of = infer(g, e->args[0], ref(g, base, false)); if (element(plain(of))) meet(g, element(plain(of)), element(base)); return unit(g); }
    if ((eq(n, "as_slice") || eq(n, "as_mut_slice")) && !e->arg_count && element(base)) {  /* the type checker writes it as `&v` */
        T *whole = resolve(on), *part = type(g, TY_SLICE, NULL, element(base)); if (n[3] != 'm' && whole->kind == TY_REF && !whole->is_mut && callee(e)) { *e = *callee(e); return resolve(whole->inner)->kind == TY_SLICE ? on : ref(g, part, false); }  /* seen as one already */
        if (n[3] == 'm' && whole->kind == TY_REF && whole->is_mut && callee(e)) {  /* `&mut *v` */
            Expr *of = callee(e), *star = node(g, EXPR_UNARY, e->span); star->op = TOK_STAR; star->rhs = of; star->known = base;
            struct Site *was = e->site; Span at = e->span; memset(e, 0, sizeof(*e)); e->kind = EXPR_UNARY; e->op = TOK_AMP; e->is_mut_ref = true; e->rhs = star; e->span = at; e->site = was; return ref(g, base, true);
        }
        if (callee(e) && whole->kind != TY_REF) {  /* in a closure the type checker did not know the list yet: `&v` */
            Expr *of = callee(e); struct Site *was = e->site; Span at = e->span; bool mut = n[3] == 'm';
            memset(e, 0, sizeof(*e)); e->kind = EXPR_UNARY; e->op = TOK_AMP; e->is_mut_ref = mut; e->rhs = of; e->span = at; e->site = was; return ref(g, mut ? base : part, mut);
        }
        return ref(g, n[3] == 'm' ? base : part, n[3] == 'm');
    }
    if (eq(n, "map") && e->arg_count == 1 && callee(e) && resolve(on)->kind == TY_ARRAY && g->fn && !in_library(g, g->fn)) {  /* `[a, b].map(f)` is an array too */
        struct Site *s = e->site; Expr *of = callee(e), *f_ = e->args[0], *to = name_expr(g, "array_map__", e->span); to->names_item = true;
        *e = *call_expr(g, to, of, e->span); ADD(e->args, e->arg_count, f_); e->site = s; return infer_any(g, e, want);
    }
    if (element(base) && callee(e) && ((callee(e)->kind == EXPR_CALL && !of_iter(callee(e))) || callee(e)->kind == EXPR_IDENT) && g->fn && !in_library(g, g->fn)) {  /* an iterator that was kept, or that a closure gave: it is a list here */
        static const char *const going[] = {"any","all","count","filter","map","position","find","filter_map","find_map","fold","sum","product","enumerate","zip","chain","skip","take_while","skip_while","map_while","for_each","flat_map","collect","max_by_key","min_by_key","max_by","min_by","rev","cloned","copied","try_for_each","partition","peekable","next",NULL};
        for (int i = 0; going[i]; ++i) if (eq(n, going[i]) && (callee(e)->kind != EXPR_IDENT || !goes_on(n)) && !would_find(g, base, n, NULL, &f)) { Expr *of = method_expr(g, callee(e), "into_iter", NULL, e->span); if (e->lhs) e->lhs = of; e->callee = of; T *t = infer(g, of, NULL); return method_on(g, e, t, want, done); }
    }
    if (element(base) && ((e->arg_count == 1 && (eq(n, "split") || eq(n, "rsplit") || eq(n, "split_inclusive"))) || (e->arg_count == 2 && (eq(n, "splitn") || eq(n, "rsplitn"))))) n = e->method_name = e->str_val = fmt(g, "%s_by__", n);  /* `list.split(|x| ..)` */
    if (eq(n, "join") && e->arg_count == 1 && element(base) && element(plain(element(base)))) {  /* lists, with one thing or several between them */
        T *with_ = plain(infer(g, e->args[0], NULL)); n = e->method_name = e->str_val = element(with_) && !element(plain(element(plain(element(base))))) ? "join_list__" : "join_one__";
    }
    if (text(base) && ((eq(n, "replace") && e->arg_count == 2) || (eq(n, "replacen") && e->arg_count == 3))) {
        Expr *f_ = e->args[0]; T *of = f_->kind == EXPR_CLOSURE ? NULL : plain(infer(g, f_, NULL));
        if (!of || of->kind == TY_FNITEM || of->kind == TY_FN || kept_of(g, of)) n = e->method_name = e->str_val = fmt(g, "%s_by__", n);
        else if (element(of) && eq(n, "replace")) n = e->method_name = e->str_val = "replace_any__";
    }
    if (eq(n, "iter") && !e->arg_count && is(base, "Option") && base->arg_count && callee(e)) {
        Expr *of = callee(e); T *in = resolve(base->args[0]);
        if (in->kind == TY_REF && !in->is_mut) { if (!opened && resolve(on)->kind == TY_REF) { of = unary(g, TOK_STAR, false, of); of->known = base; } }  /* the reference in it is what is given: a `&&T` is one here */
        else if (opened || resolve(on)->kind != TY_REF) { Expr *lent = unary(g, TOK_AMP, false, of); lent->known = ref(g, base, false); of = lent; }
        struct Site *s = e->site; Expr *list = method_expr(g, of, "many__", NULL, e->span); *e = *method_expr(g, list, "into_iter", NULL, e->span); e->site = s; return infer_any(g, e, want);
    }
    if (eq(n, "into_iter") && !e->arg_count && (is(base, "Option") || (is(base, "Result") && resolve(on)->kind != TY_REF)) && base->arg_count && callee(e)) {  /* a list of one or none */
        struct Site *s = e->site; Expr *list = method_expr(g, callee(e), "many__", NULL, e->span); *e = *method_expr(g, list, "into_iter", NULL, e->span); e->site = s; return infer_any(g, e, want);
    }
    if (eq(n, "try_into") && !e->arg_count && !stand_in(g, base) && !find_method(g, base, n, NULL, &f)) {  /* `T::try_from(x)`, where what is wanted says T */
        T *w = plain(want), *asked = type(g, TY_INFER, NULL, is(w, "Result") && w->arg_count ? w->args[0] : open(g, NULL));
        Expr *of = callee(e), *from = path_expr(g, "TryFrom", "try_from", e->span); struct Site *s = e->site; Span at = e->span;
        if (of->kind == EXPR_METHOD_CALL && eq(name_of(of), "slice") && element(base)) { of = unary(g, TOK_AMP, false, of); of->known = ref(g, base, false); }
        asked->of_trait = named(g, "TryFrom", 1, element(base) ? of->kind == EXPR_UNARY ? of->known : resolve(on) : open(g, NULL), NULL); from->on_type = asked;
        memset(e, 0, sizeof(*e)); e->kind = EXPR_CALL; e->callee = from; e->span = at; e->site = s; ADD(e->args, e->arg_count, of);
        return infer_any(g, e, want);
    }
    static const struct { const char *of, *method, *fn; int args; bool mut; } lending[] = {
        {"[", "first", "first__", 0, false}, {"[", "last", "last__", 0, false}, {"[", "get", "get__", 1, false}, {"[", "first_mut", "first_mut__", 0, true}, {"[", "last_mut", "last_mut__", 0, true}, {"[", "get_mut", "get_mut__", 1, true},
        {"Map", "get", "map_get__", 1, false}, {"Map", "get_mut", "map_get_mut__", 1, true}, {"Map", "remove", "map_remove__", 1, true}, {"Map", "insert", "map_insert__", 2, true}, {"Option", "as_ref", "as_ref__", 0, false}, {"Option", "as_mut", "as_mut__", 0, true}, {"Result", "as_ref", "result_as_ref__", 0, false}, {"Result", "as_mut", "result_as_mut__", 0, true},
        {"Option", "take", "option_take__", 0, true}, {"Option", "replace", "option_replace__", 1, true}, {"Option", "insert", "option_insert__", 1, true}, {"Option", "get_or_insert", "option_get_or_insert__", 1, true}};
    if ((eq(n, "last") || eq(n, "next_back")) && !e->arg_count && element(base) && gives_parts(callee(e)) && !(g->fn && g->fn->span.file_id == g->library_file)) {  /* of an iterator, which is a list here: what is taken out of it does not refer to it */
        e->method_name = e->str_val = "pop"; return method_on(g, e, on, want, done);
    }
    if (eq(n, "last") && !e->arg_count && element(base) && resolve(on)->kind == TY_REF && resolve(on)->is_mut && callee(e)->kind == EXPR_METHOD_CALL && eq(name_of(callee(e)), "iter_mut")) {  /* it is there to be changed */
        Expr *of = callee(callee(e)), *was = callee(e); if (e->lhs == was) e->lhs = of;
        e->callee = of; e->method_name = e->str_val = "last_mut"; return method_on(g, e, of->known ? of->known : infer(g, of, NULL), want, done);
    }
    if (eq(n, "keys") && !e->arg_count && is(base, "Map") && base->arg_count > 1 && json_value(g, base->args[1]) && g->fn && g->fn->span.file_id != g->library_file) {  /* the keys of a `serde_json::Map` are lent; those of Clack's own are copies */
        Expr *of = callee(e), *f_ = name_expr(g, "map_keys__", e->span); f_->names_item = true; struct Site *s = e->site;
        if (opened || resolve(on)->kind != TY_REF) { Expr *lent = unary(g, TOK_AMP, false, of); lent->known = ref(g, base, false); of = lent; }
        *e = *method_expr(g, call_expr(g, f_, of, e->span), "into_iter", NULL, e->span); e->site = s; return infer(g, e, want);
    }
    if (eq(n, "iter_mut") && !e->arg_count && is(base, "Map") && base->arg_count > 1 && json_value(g, base->args[1]) && g->fn && g->fn->span.file_id != g->library_file && !e->in_loop) {  /* its pairs can be kept */
        Expr *of = callee(e), *f_ = name_expr(g, "map_pairs_mut__", e->span); f_->names_item = true; struct Site *s = e->site;
        if (opened || resolve(on)->kind != TY_REF) { Expr *lent = unary(g, TOK_AMP, true, of); lent->known = ref(g, base, true); of = lent; }
        *e = *method_expr(g, call_expr(g, f_, of, e->span), "into_iter", NULL, e->span); e->site = s; return infer(g, e, want);
    }
    T *asks = plain(want); T *told = is(asks, "Option") && asks->arg_count ? resolve(asks->args[0]) : NULL;
    if (g->fn && g->fn->span.file_id != g->library_file) for (size_t i = 0; i < sizeof(lending) / sizeof(*lending); ++i) {
        if (!eq(n, lending[i].method) || e->arg_count != lending[i].args || !(*lending[i].of == '[' ? element(base) != NULL : is(base, lending[i].of))) continue;
        bool taken = !strcmp(lending[i].fn, "map_remove__") || !strcmp(lending[i].fn, "map_insert__");  /* a `serde_json::Map` gives what was there; Clack's own says whether there was one, or nothing */
        if (taken && (base->arg_count < 2 || !json_value(g, base->args[1]))) break;
        if (eq(n, "last") && walks(g, callee(e)) && !(callee(e)->kind == EXPR_METHOD_CALL && eq(name_of(callee(e)), "iter"))) break;  /* the last that comes */
        if ((!taken && told && !is_open(told) && told->kind != TY_REF && strncmp(lending[i].fn, "option_", 7)) || (e->arg_count && e->args[0]->kind == EXPR_RANGE)) break;  /* a copy is asked for */
        if (e->arg_count && !strncmp(lending[i].fn, "option_", 7)) { e->method_name = e->str_val = (char *)lending[i].fn; return method_on(g, e, opened ? base : on, want, done); }
        Expr *of = callee(e), *f_ = name_expr(g, lending[i].fn, e->span); f_->names_item = true; struct Site *s = e->site; Span at = e->span; Expr *arg = e->arg_count ? e->args[0] : NULL, *second = e->arg_count > 1 ? e->args[1] : NULL;
        if (opened || resolve(on)->kind != TY_REF) { Expr *lent = unary(g, TOK_AMP, lending[i].mut, of); lent->known = ref(g, base, lending[i].mut); of = lent; }
        memset(e, 0, sizeof(*e)); e->kind = EXPR_CALL; e->callee = f_; e->span = at; e->site = s; ADD(e->args, e->arg_count, of); if (arg) ADD(e->args, e->arg_count, arg); if (second) ADD(e->args, e->arg_count, second);
        return infer_any(g, e, want);
    }
    if ((eq(n, "as_deref") || eq(n, "as_deref_mut")) && !e->arg_count && is(base, "Option") && base->arg_count && !text(plain(base->args[0])) && !is_open(resolve(base->args[0]))) {
        T *in = plain(base->args[0]); bool mut = eq(n, "as_deref_mut"), boxed = box_of(in) && box_of(in)->kind != TY_DYN && resolve(base->args[0])->kind != TY_REF;
        if (boxed || type_item(g, in) || element(in)) {
            bool listed = !boxed && !mut && is(in, "Vec") && resolve(base->args[0])->kind != TY_REF;  /* parts of a list, as in Rust: `.or(slice)` fits it */
            bool shared_ = !boxed && !mut && resolve(base->args[0])->kind != TY_REF && is(in, "Arc__std") && in->arg_count && !has_dyn(in->args[0]);  /* `Option<Arc<str>>`: a `&str` */
            Expr *of = callee(e), *f_ = name_expr(g, shared_ ? "std__arc_deref" : boxed ? mut ? "as_deref_mut__" : "as_deref__" : mut ? "as_mut__" : listed ? "as_deref_list__" : "as_ref__", e->span); struct Site *s = e->site; Span at = e->span; f_->names_item = true;
            if (opened || resolve(on)->kind != TY_REF) { Expr *lent = unary(g, TOK_AMP, mut, of); lent->known = ref(g, base, mut); of = lent; }
            memset(e, 0, sizeof(*e)); e->kind = EXPR_CALL; e->callee = f_; e->span = at; e->site = s; ADD(e->args, e->arg_count, of);
            return infer_any(g, e, want);
        }
    }
    if (eq(n, "into") && !e->arg_count && !(type_item(g, base) && !in_library(g, type_item(g, base)) && find_method(g, base, n, NULL, &f) && f.im && !f.im->trait)) {
        T *to = want && !is_open(resolve(want)) ? want : NULL, *said = to ? NULL : bound_says(g, on, "Into");
        if (said) to = said->args[0];
        if (!to) { *done = false; return NULL; }
        T *from = resolve(on);
        if (stand_in(g, plain(from)) && implements(g, from, named(g, "Into", 1, to, NULL), NULL, NULL) == YES) { site(g, e)->what = DO_NOTHING; return to; }  /* only checked: the bound says so */
        if (is(resolve(to), "String") && is(from, "char")) { site(g, e)->what = DO_NOTHING; e->method_name = e->str_val = "to_string"; return to; }
        if (is(resolve(to), "Vec") && from->kind == TY_ARRAY) { if (element(from) && element(resolve(to))) meet(g, element(from), element(resolve(to))); struct Site *s = e->site; *e = *callee(e); if (s) e->site = s; array_as_list(g, e, from); return to; }
        if (try_unify(g, from, to) || (text(plain(from)) && text(resolve(to)))) { site(g, e)->what = text(resolve(to)) ? DO_NOTHING : DO_TYPE; if (text(resolve(to))) e->method_name = e->str_val = "to_string"; else site(g, e)->fn = NULL; return to; }
        T *in_box = box_of(to);
        if (in_box && in_box->kind == TY_DYN && text(plain(from))) { struct Site *s = e->site; *e = *boxed_text(g, callee(e)); e->site = s; T *is = infer(g, e, to); coerce(g, e, is, to); return to; }
        Expr *of = callee(e); struct Site *s = e->site; Expr *f_ = node(g, EXPR_PATH, e->span);
        if (in_box && in_box->kind == TY_DYN && !box_of(plain(from))) { *e = *call_expr(g, path_expr(g, "Box", "new", e->span), of, e->span); e->site = s; T *is = infer(g, e, to); coerce(g, e, is, to); return to; }
        if (json_value(g, to) && resolve(to)->kind == TY_NAMED) { *e = *call_expr(g, path_expr(g, "serde_json", "value__", e->span), of, e->span); e->site = s; return infer(g, e, want); }
        f_->on_type = to; f_->str_val = "From::from"; f_->path_segs = arena_alloc(g->a, 2 * sizeof(char *)); f_->path_segs[0] = "From"; f_->path_segs[1] = "from"; f_->path_len = 2;
        Span at = e->span; memset(e, 0, sizeof(*e)); e->kind = EXPR_CALL; e->callee = f_; e->span = at; e->site = s; ADD(e->args, e->arg_count, of);
        return infer(g, e, want);
    }
    if (eq(n, "serialize") && e->arg_count == 1 && trait_named(g, "Serializer") && !find_method(g, base, n, NULL, &f)) {  /* nothing of its own: what is derived, or a number, a list.. */
        Expr *of = callee(e), *to = e->args[0]; struct Site *s = e->site;
        *e = *method_expr(g, to, "put__", unary(g, TOK_AMP, false, of), e->span); e->site = s; return infer(g, e, want);
    }
    if (eq(n, "write_fmt") && e->arg_count == 1) {  /* what `write!` is */
        T *result = named(g, "Result", 2, unit(g), named(g, "FmtError", 0, NULL, NULL));
        if (text(base)) { infer(g, e->args[0], NULL); return result; }
    }
    if (callee(e)->kind == EXPR_METHOD_CALL && callee(e)->of_range && eq(name_of(callee(e)), "slice") && (is(base, "Vec") || is(base, "String"))) {  /* `v[1..].say()`: a part is no `Vec` where a program tells them apart */
        T *part = is(base, "Vec") ? type(g, TY_SLICE, NULL, element(base)) : simple(g, "str");
        if (find_method(g, part, n, NULL, &f) && f.im && f.im->trait && !in_library(g, f.im->it) && written_for(f.im, part, NULL)) return use_found(g, e, &f, 1, want, DO_METHOD);
    }
    if ((element(base) && (eq(n, "chain") || eq(n, "take") || eq(n, "by_ref")) && (walks(g, callee(e)) || (resolve(on)->kind != TY_REF && !callee(e)->of_range && callee(e)->kind != EXPR_INDEX))) || !find_method(g, base, n, NULL, &f) || (f.im && f.im->library && e->arg_count == 1 && takes_closure(g, e->args[0])) || (text(base) && in_library(g, f.fn) && takes_last(g, e)) || (!e->arg_count && (eq(n, "max") || eq(n, "min")))) {
        T *t = chain(g, e, opened ? base : on, want);
        if (t && !is(base, "Option") && !is(base, "Result") && is(resolve(t), "Option") && e->kind == EXPR_METHOD_CALL && !e->want && !e->targ_count) { e->want = t; ADD(g->late, g->late_count, &e->want); }  /* `iter().next()`: for closures.c, which spells it out */
        if (t) return t;
        if (eq(n, "by_ref") && walks(g, callee(e))) return on;
    }
    if (find_method(g, base, n, NULL, &f) && in_box(f.fn)) {
        Expr *now = callee(e); T *self = resolve(f.fn->params[0].type), *is_ = resolve(whole_->known);
        if (self && self->kind == TY_REF && is_ && is_->kind != TY_REF) { whole_ = unary(g, TOK_AMP, self->is_mut, whole_); whole_->known = ref(g, is_, self->is_mut); }  /* `self: &Arc<Self>` */
        if (e->callee == now) e->callee = whole_; if (e->lhs == now) e->lhs = whole_; }
    if (eq(n, "flat_map") && e->arg_count == 1 && e->args[0]->kind == EXPR_CLOSURE && find_method(g, base, n, NULL, &f)) {
        Expr *c = e->args[0], *gives = c->rhs; while (gives && gives->kind == EXPR_BLOCK && gives->tail_expr) gives = gives->tail_expr;
        if (gives) ticks(g, gives);
    }
    if (eq(n, "collect") && !e->arg_count && find_method(g, base, n, NULL, &f) && f.trait && eq(f.trait->name, "Iterator")) {  /* what `_` stands for in `collect::<Result<Vec<_>, _>>()` */
        if (e->targ_count) here(g, &e->targs[0]);
        T *item = assoc(g, base, "Item", NULL, e->span); if (item) collected(g, e, item, want);
    }
    g->asked = callee(e);
    if (!e->arg_count && (eq(n, "max") || eq(n, "min")) && element(base) && callee(e)->kind == EXPR_METHOD_CALL) return named(g, "Option", 1, ref(g, element(base), resolve(on)->kind == TY_REF && resolve(on)->is_mut && eq(name_of(callee(e)), "iter_mut")), NULL);  /* the largest that an iterator gives, not `Ord::max` */
    if (find_method(g, base, n, NULL, &f)) {
        /* `self` or `&mut self` of a trait that both `T` and `&T` have: it is the one of the reference */
        Found r; T *whole = resolve(on);
        Param *me = f.fn->param_count && f.fn->params[0].is_self ? &f.fn->params[0] : NULL;
        const char *of_trait = f.trait ? f.trait->name : f.im && f.im->trait ? f.im->trait->name : NULL;
        if (!opened && of_trait && !eq(of_trait, "Iterator") && (f.im ? f.im->of->kind != TY_REF : base->kind == TY_DYN) && me)
            /* As Rust looks for it: what the receiver is, then a `&` to that, then what it refers to. */
            for (T *t = whole; t->kind == TY_REF; t = resolve(t->inner)) {
                T *in = resolve(t->inner), *tries_[2] = {!me->self_ref ? t : stands(g, t) || (me->self_mut && !t->is_mut) ? NULL : in, me->self_ref ? t : NULL}; bool done_ = false;
                for (int k = 0; k < 2 && !done_; ++k) if (tries_[k]) {
                    if (tries_[k]->kind != TY_REF) { done_ = true; break; }
                    if (find_method(g, tries_[k], n, named(g, of_trait, 0, NULL, NULL), &r) && r.im && r.im->of && resolve(r.im->of)->kind == TY_REF && (!in_library(g, r.im->it) || !me->self_ref || me->self_mut)) { f = r; done_ = true; }
                }
                if (done_) break;
            }
        if (f.fn->param_count && f.fn->params[0].is_self && !f.fn->params[0].self_ref && !in_box(f.fn) && (!(f.im && f.im->library) || ((is(base, "Option") || is(base, "Result")) && strncmp(n, "as_", 3) && strncmp(n, "is_", 3))) && callee(e)->kind == EXPR_INDEX) out_of_box(g, callee(e));
        T *gives = use_found(g, e, &f, f.fn->param_count && f.fn->params[0].is_self ? 1 : 0, want, DO_METHOD), *lent_ = resolve(on);
        /* `into_iter` of a list or a map that is only lent gives what `iter` does: references into it. */
        return eq(n, "into_iter") && lent_->kind == TY_REF && f.im && f.im->library && (element(base) || is(base, "Map")) ? ref(g, plain(gives), lent_->is_mut) : gives;
    }
    T *whole = resolve(on);
    if (whole && whole->kind == TY_REF && find_method(g, whole, n, NULL, &f) && f.im && !f.im->library && resolve(f.im->of)->kind == TY_REF) return use_found(g, e, &f, 1, want, DO_METHOD);
    if (!e->arg_count && (eq(n, "to_owned") || eq(n, "into_owned") || eq(n, "into_string") || eq(n, "to_vec"))) {  /* a value of its own; there is no Cow, so what one would give is one already */
        bool list = element(base) != NULL;
        if (text(base) && !eq(n, "to_vec")) { site(g, e)->what = DO_NOTHING; e->method_name = e->str_val = "to_string"; return named(g, "String", 0, NULL, NULL); }
        if (eq(n, "into_owned") && !list && type_item(g, base) && whole && whole->kind != TY_REF) { Expr *x = callee(e); struct Site *s = e->site; *e = *x; if (s) e->site = s; return whole; }
        if (list || eq(n, "to_owned")) { site(g, e)->what = DO_NOTHING; e->method_name = e->str_val = "clone"; T *own = list ? named(g, "Vec", 1, element(base), NULL) : base; return find_method(g, base, "clone", NULL, &f) ? use_found(g, e, &f, 1, want, DO_METHOD) : own; }
    }
    if (type_item(g, base) && !field_of(g, base, n) && !eq(n, "clone")) {  /* a method of what it derefs to */
        Expr *look_ = callee(e); T *to = dereferenced(g, &look_, base, false);
        if (to) { bool there = find_method(g, plain(to), n, NULL, &f); return method_on(g, e, base_dereferenced(g, e, on, there ? changes_it(&f, n) : clack_mutates_receiver(n) || (eq(n, "replace") && e->arg_count == 1 && is(plain(to), "Option")) || eq(n, "get_or_insert_with") || eq(n, "retain") || eq(n, "sort_by") || eq(n, "sort_by_key") || eq(n, "sort_unstable_by") || eq(n, "sort_unstable_by_key")), want, done); }
    }
    T *field = field_of(g, base, n), *args, *ret;
    (void)field; (void)args; (void)ret;
    if (stand_in(g, base) && eq(n, "text__") && g->fn && in_library(g, g->fn)) { site(g, e)->what = DO_NOTHING; return ref(g, named(g, "str", 0, NULL, NULL), false); }  /* only checked: what `AsRef<Path>` fits has it */
    if (stand_in(g, base) && eq(n, "into_file__") && g->fn && in_library(g, g->fn)) {  /* only checked: what `AsRef<[u8]>` fits has it */
        for (int i = 0; i < e->arg_count; ++i) infer(g, e->args[i], NULL);
        site(g, e)->what = DO_NOTHING; return named(g, "i64", 0, NULL, NULL);
    }
    if (stand_in(g, base) && eq(n, "hash_of__") && g->fn && in_library(g, g->fn)) {  /* only checked: a key of a map */
        if (implements(g, base, named(g, "Hash", 0, NULL, NULL), NULL, NULL) == NO) error(g, e->span, "CL3003", fmt(g, "`%s` does not implement `Hash`, which a key needs", shown(g, base)), NULL);
        site(g, e)->what = DO_NOTHING; return named(g, "u64", 0, NULL, NULL);
    }
    if (stand_in(g, base) && eq(n, "hash") && e->arg_count == 1 && implements(g, base, named(g, "Hash", 0, NULL, NULL), NULL, NULL) == YES) {  /* only checked: `T: Hash` */
        infer(g, e->args[0], NULL); site(g, e)->what = DO_NOTHING; return type(g, TY_TUPLE, NULL, NULL);
    }
    if (stand_in(g, base) && !eq(n, "clone")) { error(g, e->span, "CL3009", fmt(g, "`%s` has no method `%s`; is a bound missing?", shown(g, base), n), "Only what the bounds of a type parameter say is known of it."); }
    if (eq(n, "clone")) {
        if (stand_in(g, base) && implements(g, base, named(g, "Clone", 0, NULL, NULL), NULL, NULL) == NO) error(g, e->span, "CL3009", fmt(g, "`%s` has no method `clone`; is the bound `Clone` missing?", shown(g, base)), NULL);
        return base;
    }
    T *into = element(base) && e->arg_count ? element(base) : NULL;
    for (int i = 0; i < e->arg_count; ++i) {
        if (!clack_keeps(n)) { T *f_ = open(g, NULL); as_called(g, e->args[i]); f_ = written_out(g, e->args[i], NULL); (void)f_; }
        else if (into && i + 1 == e->arg_count) give(g, e->args[i], into);
        else infer(g, e->args[i], NULL);
    }
    static const char *const changes[] = {"push_str", "push", "clear", "insert", "insert_str", "truncate", "reserve", "shrink_to_fit", "make_ascii_lowercase", "make_ascii_uppercase", NULL};
    if (text(base)) for (int i = 0; changes[i]; ++i) if (eq(n, changes[i])) return unit(g);
    return open(g, NULL);
}
static bool native(T *t) { return is_open(t) || number(t) || text(t) || is(t, "bool") || is(t, "char") || is(t, "Json"); }
static const char *operator_method(TokenKind op, const char **trait) {
    static const struct { TokenKind op; const char *trait, *method; } all[] = {
        {TOK_PLUS,"Add","add"},{TOK_MINUS,"Sub","sub"},{TOK_STAR,"Mul","mul"},{TOK_SLASH,"Div","div"},{TOK_PERCENT,"Rem","rem"},
        {TOK_AMP,"BitAnd","bitand"},{TOK_PIPE,"BitOr","bitor"},{TOK_CARET,"BitXor","bitxor"},{TOK_SHL,"Shl","shl"},{TOK_SHR,"Shr","shr"},
        {TOK_PLUSEQ,"AddAssign","add_assign"},{TOK_MINUSEQ,"SubAssign","sub_assign"},{TOK_STAREQ,"MulAssign","mul_assign"},{TOK_SLASHEQ,"DivAssign","div_assign"},{TOK_PERCENTEQ,"RemAssign","rem_assign"},
        {TOK_AMPEQ,"BitAndAssign","bitand_assign"},{TOK_PIPEEQ,"BitOrAssign","bitor_assign"},{TOK_CARETEQ,"BitXorAssign","bitxor_assign"},{TOK_SHLEQ,"ShlAssign","shl_assign"},{TOK_SHREQ,"ShrAssign","shr_assign"},
        {TOK_EQEQ,"PartialEq","eq"},{TOK_NEQ,"PartialEq","ne"},{TOK_LT,"PartialOrd","lt"},{TOK_LE,"PartialOrd","le"},{TOK_GT,"PartialOrd","gt"},{TOK_GE,"PartialOrd","ge"}};
    for (size_t i = 0; i < sizeof(all) / sizeof(*all); ++i) if (all[i].op == op) { *trait = all[i].trait; return all[i].method; }
    return NULL;
}
/* `g[a] = g[b]` of a g with an `IndexMut` of its own: what is put there is worked out first, as in Rust. */
static void first(G *g, Expr *e, T *t) {
    bool calls = false; int k = e->rhs->kind;
    for (Expr *at = e->lhs; at && (at->kind == EXPR_FIELD || at->kind == EXPR_INDEX || at->kind == EXPR_METHOD_CALL || (at->kind == EXPR_UNARY && at->op == TOK_STAR)); at = at->kind == EXPR_UNARY ? operand(at) : at->kind == EXPR_METHOD_CALL ? callee(at) : at->lhs ? at->lhs : at->callee)
        calls |= at->kind == EXPR_METHOD_CALL;
    if (!calls || k == EXPR_INT || k == EXPR_FLOAT || k == EXPR_BOOL || k == EXPR_CHAR || k == EXPR_STR) return;
    Expr *put = moved(g, e); Stmt *let = let_stmt(g, "put__", false, put->rhs), *then = NEW(Stmt);
    let->let_type = t; ADD(g->late, g->late_count, &let->let_type);
    put->rhs = name_expr(g, "put__", put->span); put->rhs->known = t;
    then->kind = STMT_EXPR; then->expr = put; then->has_semi = true; then->span = put->span;
    e->kind = EXPR_BLOCK; ADD(e->stmts, e->stmt_count, let); ADD(e->stmts, e->stmt_count, then);
}
/* `text.find("=")`, and that as a number: the position, or -1. */
static bool found_text(Expr *e) { return clack_is_find(e) && text(plain(callee(e)->known)); }
static T *position(G *g, Expr *e) { return e->known = named(g, "i64", 0, NULL, NULL); }
/* The same for the value of an `if` or a block. */
static bool found_in(Expr *e) {
    if (!e) return false;
    if (e->kind == EXPR_BLOCK) return found_in(e->tail_expr);
    if (e->kind == EXPR_IF) return e->else_branch && found_in(e->then_branch) && found_in(e->else_branch);
    return found_text(e);
}
static T *position_in(G *g, Expr *e) {
    if (e->kind == EXPR_BLOCK) position_in(g, e->tail_expr); else if (e->kind == EXPR_IF) { position_in(g, e->then_branch); position_in(g, e->else_branch); }
    return position(g, e);
}
/* Whether a path, or another type that is a text to the later stages, is part of this one. */
static bool has_paths(G *g, T *t, int depth) {
    t = resolve(t); if (!t || depth > 8) return false;
    if (textual(g, t)) return true;
    if (t->inner && has_paths(g, t->inner, depth + 1)) return true;
    if (t->kind == TY_NAMED && !eq(t->name, "Option") && !eq(t->name, "Result") && !eq(t->name, "Vec")) return false;
    for (int i = 0; i < t->arg_count; ++i) if (has_paths(g, t->args[i], depth + 1)) return true;
    return false;
}
/* `a == b` of an option, a list, a tuple or a result with a path in it: a function of the library compares it part by part. */
static bool same_by_parts(G *g, Expr *e, T *a, T *b) {
    T *t = plain(a); const char *f = is(t, "Option") ? "same_option__" : is(t, "Result") ? "same_result__" : element(t) ? "same_list__" : NULL;
    if (t && t->kind == TY_TUPLE && t->arg_count > 1 && t->arg_count < 7) f = fmt(g, "same_%d__", t->arg_count);
    if (!f || !has_paths(g, t, 0)) return false;
    Expr *of = moved(g, e), *parts[] = {of->lhs, of->rhs}, *call = NULL; T *types[] = {a, b};
    for (int i = 0; i < 2; ++i) {
        T *at = resolve(types[i]); Expr *x = parts[i];
        if (at->kind != TY_REF) { x = unary(g, TOK_AMP, false, x); x->known = ref(g, types[i], false); }
        for (; at->kind == TY_REF && resolve(at->inner)->kind == TY_REF; at = resolve(at->inner)) { x = unary(g, TOK_STAR, false, x); x->known = at->inner; }
        if (!call) call = call_expr(g, name_expr(g, f, of->span), x, of->span); else ADD(call->args, call->arg_count, x);
    }
    struct Site *s = of->site; bool other = of->op == TOK_NEQ;
    *e = other ? *unary(g, TOK_BANG, false, call) : *call; e->span = of->span; e->site = s;
    return true;
}
static T *binary(G *g, Expr *e, T *want) {
    if (e->op == TOK_ANDAND || e->op == TOK_OROR) { T *b = named(g, "bool", 0, NULL, NULL); infer(g, e->lhs, b); infer(g, e->rhs, b); return b; }
    bool compare = e->op >= TOK_EQEQ && e->op <= TOK_GE, assign = e->kind == EXPR_ASSIGN, shift = e->op == TOK_SHL || e->op == TOK_SHR || e->op == TOK_SHLEQ || e->op == TOK_SHREQ;
    if (assign && e->lhs->kind == EXPR_UNARY && e->lhs->op == TOK_STAR) {  /* `*x = 1` of an x that derefs */
        Expr **in = e->lhs->rhs ? &e->lhs->rhs : &e->lhs->lhs; T *t = resolve(infer(g, *in, NULL));
        if (t && t->kind != TY_REF && !box_of(t)) dereferenced(g, in, t, true);
    }
    T *a = infer(g, e->lhs, compare || assign || !want || !number(resolve(want)) ? NULL : want);
    if (assign) to_change(g, e->lhs);
    if (found_text(e->lhs)) { T *r = resolve(infer(g, e->rhs, NULL)); if (found_text(e->rhs)) r = position(g, e->rhs); if (number(r)) a = position(g, e->lhs); }  /* of two positions either way: -1 comes first, as None does */
    T *l = plain(a), *b;
    if (e->op == TOK_EQ && assign) { give(g, e->rhs, a); first(g, e, a); return unit(g); }
    const char *trait = NULL, *m = operator_method(e->op, &trait); Found f;
    bool order = e->op >= TOK_LT && e->op <= TOK_GE;
    /* Equality of a struct or an enum goes part by part unless it has an `eq` of its own. */
    if (m && !native(l) && (order || !compare || stand_in(g, l) || type_item(g, l))) {
        T *tr = named(g, trait, 0, NULL, NULL);
        b = infer(g, e->rhs, NULL);
        T *r = plain(b);
        tr = named(g, trait, 1, compare ? r : resolve(b), NULL);
        bool has = (!compare && !assign && resolve(a)->kind == TY_REF && find_method(g, a, m, tr, &f)) || find_method(g, l, m, tr, &f) || (!compare && find_method(g, l, m, named(g, trait, 1, r, NULL), &f));  /* `&a + &b` first asks for the one of `&V` */
        if (!has && resolve(a)->kind == TY_REF) has = find_method(g, a, m, tr, &f);
        if (has) {
            Expr *of = moved(g, e), *arg = of->rhs; struct Site *s = of->site;
            if (compare && resolve(b)->kind != TY_REF) { arg = unary(g, TOK_AMP, false, arg); arg->known = ref(g, b, false); }
            *e = *method_expr(g, of->lhs, m, arg, of->span); e->site = s;
            return use_found(g, e, &f, 1, want, DO_METHOD);
        }
        if (compare && !is_open(r) && r->arg_count) try_unify(g, l, r);  /* `x == PhantomData`, `x == None` */
        if (stand_in(g, l) || (order && !(compare && by_nature(g, l, trait) > 0)) || (!compare && type_item(g, l)))
            error(g, e->span, "CL3003", fmt(g, "`%s` does not implement `%s`, which this operator needs", shown(g, l), trait), NULL);
        return compare ? named(g, "bool", 0, NULL, NULL) : assign ? unit(g) : l;
    }
    b = infer(g, e->rhs, shift || !number(l) ? NULL : l);
    if (e->op == TOK_EQEQ || e->op == TOK_NEQ) {
        meet(g, plain(b), l);
        if (same_by_parts(g, e, a, b)) return infer_any(g, e, want);
    }
    if (!shift) {
        T *r = plain(b);
        if (!native(r) && !compare && number(l)) {  /* `2.0 * v` */
            T *tr = named(g, trait, 1, resolve(b), NULL);
            if (find_method(g, l, m, tr, &f)) { Expr *of = moved(g, e); struct Site *s = of->site; *e = *method_expr(g, of->lhs, m, of->rhs, of->span); e->site = s; return use_found(g, e, &f, 1, want, DO_METHOD); }
        }
        if (assign && resolve(b)->kind == TY_REF && (number(r) || (r && r->kind == TY_INFER && r->name))) { Expr *of = e->rhs; e->rhs = unary(g, TOK_STAR, false, of); e->rhs->known = resolve(b)->inner; }  /* `n += x` of an `x: &i32` */
        meet(g, r, l);
    }
    if (assign) first(g, e, shift ? b : l);
    return assign ? unit(g) : compare ? named(g, "bool", 0, NULL, NULL) : l;
}
/* `{}` and `{:?}` of a type with a `fmt` of its own. */
static void show_arguments(G *g, Expr *e, int at) {
    if (at >= e->arg_count || e->args[at]->kind != EXPR_STR || !e->args[at]->str_val) return;
    const char *s = e->args[at]->str_val, *over = s + (e->args[at]->str_len ? e->args[at]->str_len : strlen(s)); int next = 0, given = e->arg_count - at - 1; StrBuf out = {0}; bool changed = false, counted = false;
    int *uses = memset(arena_alloc(g->a, sizeof(int) * (size_t)(given + 1)), 0, sizeof(int) * (size_t)(given + 1));
    for (const char *c = s; c < over; ++c) if (*c == '{') { if (c[1] == '{') { ++c; continue; } int i = isdigit((unsigned char)c[1]) ? atoi(c + 1) : (counted = true, next++); if (i < given) ++uses[i]; }
    if (counted && next != given && !memchr(s, '$', (size_t)(over - s))) { bool all = true; for (int i = 0; i < given; ++i) all &= uses[i] > 0; if (!all || next > given) return; }  /* reported by the checker */
    next = 0;
    while (s < over) {
        if (*s != '{' || s[1] == '{') { sb_push_len(&out, s, *s == '{' ? 2 : 1); s += *s == '{' ? 2 : 1; continue; }
        const char *end = memchr(s, '}', (size_t)(over - s));
        if (!end) break;
        const char *colon = memchr(s, ':', (size_t)(end - s)), *spec = colon ? colon + 1 : end;
        int i = isdigit((unsigned char)s[1]) ? atoi(s + 1) : next++;
        size_t len = (size_t)(end - spec); bool debug = len && end[-1] == '?';
        Expr *arg = i < given ? e->args[at + 1 + i] : NULL;
        T *t = arg ? plain(arg->known) : NULL;
        if (box_of(t)) t = box_of(t)->kind == TY_DYN ? box_of(t) : t;
        const char *trait = debug ? "Debug" : "Display"; Found f;
        bool ours = t && (type_item(g, t) || t->kind == TY_DYN);
        if (ours && find_method(g, t, debug ? "debug__text" : "display__text", named(g, trait, 0, NULL, NULL), &f)) {
            Expr *how = node(g, EXPR_STR, arg->span); how->str_val = arena_strndup(g->a, spec, debug ? len - 1 : len); how->str_len = strlen(how->str_val);
            Expr *shows = method_expr(g, arg, debug ? "debug__text" : "display__text", how, arg->span);
            shows->known = use_found(g, shows, &f, 1, NULL, DO_METHOD);
            if (uses[i] == 1) { e->args[at + 1 + i] = shows; sb_printf(&out, "{%d}", i); }
            else { ADD(e->args, e->arg_count, shows); sb_printf(&out, "{%d}", e->arg_count - at - 2); }  /* shown twice, perhaps in two ways */
            changed = true;
        } else {
            if (stand_in(g, t) && implements(g, t, named(g, trait, 0, NULL, NULL), NULL, NULL) == NO) error(g, arg->span, "CL3003", fmt(g, "`%s` does not implement `%s`", shown(g, t), trait), "`{}` needs `Display`, and `{:?}` needs `Debug`.");
            sb_printf(&out, "{%d", i); sb_push_len(&out, colon ? colon : end, (size_t)(end - (colon ? colon : end))); sb_push_str(&out, "}");
        }
        s = end + 1;
    }
    if (changed) { e->args[at]->str_val = arena_strndup(g->a, out.data ? out.data : "", out.len); if (e->args[at]->str_len) e->args[at]->str_len = out.len; }
    sb_free(&out);
}
static Expr *text_expr(G *g, const char *s, Span at) { Expr *e = node(g, EXPR_STR, at); e->str_val = (char *)s; e->str_len = strlen(s); return e; }
static T *macro(G *g, Expr *e, T *want) {
    const char *n = name_of(e);
    if (eq(n, "vec")) {
        if (!element(plain(want))) for (int i = 0; i < e->arg_count; ++i) part_by_steps(g, e->args[i]);
        T *w = plain(want), *el = element(w), *has = el ? el : open(g, NULL);
        for (int i = 0; i < e->arg_count; ++i) {
            Expr *a = e->args[i];
            if (a->kind == EXPR_ARRAY_REPEAT) { give(g, a->lhs, has); infer(g, a->rhs, named(g, "usize", 0, NULL, NULL)); a->known = named(g, "Vec", 1, has, NULL); }
            else give(g, a, has);
        }
        return named(g, "Vec", 1, has, NULL);
    }
    for (int i = 0; i < e->arg_count; ++i) infer(g, e->args[i], NULL);
    if (eq(n, "assert_eq") || eq(n, "assert_ne")) {
        if (e->arg_count > 1) {
            T *a = plain(e->args[0]->known), *b = plain(e->args[1]->known); meet(g, b, a);
            Found f;
            if ((!native(a) && type_item(g, a) && find_method(g, a, "eq", named(g, "PartialEq", 1, b, NULL), &f)) || (!type_item(g, a) && has_paths(g, a, 0))) {  /* `assert!(a == b)` */
                Expr *same_ = node(g, EXPR_BINARY, e->span); same_->op = eq(n, "assert_eq") ? TOK_EQEQ : TOK_NEQ; same_->lhs = e->args[0]; same_->rhs = e->args[1];
                infer(g, same_, NULL); e->compares = eq(n, "assert_eq") ? 1 : 2;
                Expr **rest = NULL; int count = 0; ADD(rest, count, same_);
                for (int i = 2; i < e->arg_count; ++i) ADD(rest, count, e->args[i]);
                e->args = rest; e->arg_count = count; e->method_name = e->str_val = "assert"; e->path_len = 0;
                show_arguments(g, e, 1); return unit(g);
            }
        }
        show_arguments(g, e, 2); return unit(g);
    }
    show_arguments(g, e, eq(n, "assert") || eq(n, "debug_assert") ? 1 : 0);
    if (eq(n, "format")) return named(g, "String", 0, NULL, NULL);
    static const char *const nothing[] = {"println","print","eprintln","eprint","assert","debug_assert","debug_assert_eq","debug_assert_ne","prove","assume",NULL};
    bool gives = true; for (int i = 0; nothing[i]; ++i) gives &= !eq(n, nothing[i]);
    if (gives) return eq(n, "include_str") || eq(n, "env") || eq(n, "concat") || eq(n, "stringify") || eq(n, "file") || eq(n, "module_path") ? ref(g, named(g, "str", 0, NULL, NULL), false) : eq(n, "matches") ? named(g, "bool", 0, NULL, NULL) : open(g, NULL);
    if (eq(n, "panic") || eq(n, "todo") || eq(n, "unreachable") || eq(n, "unimplemented")) return open(g, NULL);
    return unit(g);
}
/* `Value::from(x)` is `json!(x)`. */
static T *json_from(G *g, Expr *e, T *to) {
    Expr *f = path_expr(g, "serde_json", "value__", e->span), *x = e->args[0]; struct Site *s = e->site;
    *e = *call_expr(g, f, x, e->span); e->site = s; return to;
}
static T *result_of(G *g, T *ok, T *err) { return named(g, "Result", 2, ok, err); }
/* `serde_json::from_str(..)`, `to_value(..)`, and what `json!` is made of. */
/* `to_writer(w, x)` is `json_write__(w, to_vec(x))`, and `from_reader(r)` is `json_read__(r).and_then(|all| from_slice(&all))`. */
static T *serde_stream(G *g, Expr *e, const char *n, T *want) {
    bool writes = !strncmp(n, "to_writer", 9); struct Site *s = e->site; Span at = e->span;
    if (e->arg_count != 1 + writes || !trait_named(g, writes ? "Write__std" : "Read__std")) return NULL;
    Expr *f = name_expr(g, writes ? "json_write__" : "json_read__", at), *now = call_expr(g, f, e->args[0], at); f->names_item = true;
    Expr *in = call_expr(g, path_expr(g, "serde_json", !writes ? "from_slice" : eq(n, "to_writer") ? "to_vec" : "to_vec_pretty", at), NULL, at);
    if (writes) { ADD(in->args, in->arg_count, e->args[1]); ADD(now->args, now->arg_count, in); }
    else {
        if (e->targ_count == 2) ADD(in->targs, in->targ_count, e->targs[1]);
        Param p = {.name = fmt(g, "given%d__", ++g->serial), .span = at}; Pattern *is = NEW(Pattern); *is = (Pattern){.kind = PAT_IDENT, .name = p.name, .span = at}; p.pat = is;
        ADD(in->args, in->arg_count, unary(g, TOK_AMP, false, name_expr(g, p.name, at)));
        Expr *then = node(g, EXPR_CLOSURE, at); ADD(then->closure_params, then->closure_param_count, p); then->rhs = in; now = method_expr(g, now, "and_then", then, at);
    }
    *e = *now; e->site = s; return infer(g, e, want);
}
static T *serde_call(G *g, Expr *e, const char *n, T *want) {
    if (!strncmp(n, "to_writer", 9) || eq(n, "from_reader")) { T *t = serde_stream(g, e, n, want); if (t) return t; }
    size_t len = strlen(n); bool inner = len > 2 && eq(n + len - 2, "__"), reads = !strncmp(n, "from_", 5) || eq(n, "read__");
    T *made = NULL, *truth = resolve(want);
    if (reads) {
        made = e->targ_count ? inst(g, e->targs[0], NULL) : open(g, NULL);
        callee(e)->made_type = NULL; e->targ_count = 0; callee(e)->targ_count = 0;
        if (is(truth, "Result") && truth->arg_count) try_unify(g, made, truth->args[0]);
        e->made = made; ADD(g->late, g->late_count, &e->made);
    }
    for (int i = 0; i < e->arg_count; ++i) {
        T *t = infer(g, e->args[i], NULL);
        if (eq(n, "value__") || eq(n, "array__") || (eq(n, "object__") && i % 2) || (!strncmp(n, "to_", 3) && !i)) require(g, plain(t), named(g, "Serialize", 0, NULL, NULL), e->args[i]->span, NULL);
        if (i && !strncmp(n, "p", 1) && inner) require(g, plain(t), named(g, "Serialize", 0, NULL, NULL), e->args[i]->span, NULL);
    }
    if (reads) require(g, made, named(g, "Deserialize", 0, NULL, NULL), e->span, NULL);
    T *error_ = serde_type(g, "Error");
    if (reads) return result_of(g, made, error_);
    if (eq(n, "put__") || eq(n, "part__") || eq(n, "begin__") || eq(n, "end__")) return result_of(g, unit(g), error_);
    T *v = serde_type(g, "Value");
    if (inner) return v;
    if (!strncmp(n, "pointer", 7)) return named(g, "Option", 1, ref(g, v, eq(n, "pointer_mut")), NULL);
    if (eq(n, "to_value")) return result_of(g, v, error_);
    if (!strncmp(n, "to_vec", 6)) return result_of(g, named(g, "Vec", 1, named(g, "u8", 0, NULL, NULL), NULL), error_);
    if (!strncmp(n, "to_string", 9)) return result_of(g, named(g, "String", 0, NULL, NULL), error_);
    return open(g, NULL);
}
/* `std::iter::once(x)` and the like: written out by closures.c, and a list of what they give until then. */
static T *one_by_one(G *g, Expr *e, T *t);
static T *made_one_by_one(G *g, Expr *e, Expr *f, const char *n) {
    if (f->path_len < 2 || !eq(f->path_segs[f->path_len - 2], "iter")) return NULL;
    if (eq(n, "empty") && !e->arg_count) return vec(g, f->targ_count == 1 ? inst(g, f->targs[0], NULL) : e->targ_count == 1 ? inst(g, e->targs[0], NULL) : open(g, NULL));
    if ((eq(n, "once") || eq(n, "repeat")) && e->arg_count == 1) return vec(g, infer(g, e->args[0], NULL));
    if (eq(n, "repeat_n") && e->arg_count == 2) { T *t = infer(g, e->args[0], NULL); infer(g, e->args[1], simple(g, "usize")); return vec(g, t); }
    if (eq(n, "successors") && e->arg_count == 2) { *f = *name_expr(g, "successors__", f->span); f->names_item = true; return infer_any(g, e, NULL); }
    if (eq(n, "from_fn") && e->arg_count == 1) { T *t = open(g, NULL); with(g, e->args[0], NULL, NULL, maybe(g, t)); return vec(g, t); }
    if (eq(n, "repeat_with") && e->arg_count == 1) return vec(g, with(g, e->args[0], NULL, NULL, NULL));
    return NULL;
}
/* ---- std::task ---- */
static T *here(G *g, T **at);
static bool ends(Expr *e);
static void never_ends(G *g, Expr *body, T *gives);
/* What waiting for this gives; NULL when it is nothing that is waited for. */
static T *waited(G *g, T *t) {
    t = plain(t);
    if (!t || !t->arg_count || !(is(t, "JoinHandle") || is(t, "OneshotReceiver"))) return NULL;
    return result_of(g, t->args[0], named(g, "String", 0, NULL, NULL));
}
/* What a function of std::task gives for a value of type t; NULL when that does not depend on it. */
static T *task_gives(G *g, const char *n, T *t) {
    if (eq(n, "__await")) { T *w = waited(g, t); return w ? w : resolve(t); }
    if (!is(plain(t), "JoinHandle") || !plain(t)->arg_count) return NULL;
    if (eq(n, "__output") || eq(n, "__part")) return plain(t)->args[0];
    return eq(n, "join") ? waited(g, t) : NULL;
}
static T *future_gives(G *g, T *t, Span at);
static T *wait_for(G *g, Expr *e);
static T *awaits(G *g, Expr *e) { struct Site *s = e->site; Expr *of = e->args[0]; *e = *of; T *t = wait_for(g, e); e->site = e->site ? e->site : s; e->known = NULL; return t; }  /* `x.await` of a future: the call itself */
static T *task_call(G *g, Expr *e, const char *n) {
    Expr *f = callee(e);
    if ((eq(n, "spawn") || eq(n, "spawn_blocking")) && e->arg_count == 1) {
        T *body = plain(e->args[0]->known);
        return named(g, "JoinHandle", 1, body && body->kind == TY_FN && body->inner ? body->inner : open(g, NULL), NULL);
    }
    const char *end = eq(n, "mpsc::channel") || eq(n, "mpsc::unbounded_channel") ? "Mpsc" : eq(n, "oneshot::channel") ? "Oneshot" : eq(n, "broadcast::channel") ? "Broadcast" : eq(n, "watch::channel") ? "Watch" : NULL;
    if (end) {
        T *of = f->targ_count ? inst(g, f->targs[0], NULL) : open(g, NULL), *both = type(g, TY_TUPLE, NULL, NULL);
        if (eq(end, "Watch") && e->arg_count) meet(g, e->args[0]->known, of);
        struct Site *s = site(g, f); s->what = DO_CHANNEL; s->type = of;
        ADD(both->args, both->arg_count, named(g, fmt(g, "%sSender", end), 1, of, NULL)); ADD(both->args, both->arg_count, named(g, fmt(g, "%sReceiver", end), 1, of, NULL));
        return both;
    }
    if (!e->arg_count || (strncmp(n, "__", 2) && !eq(n, "join"))) return spelled(g, clack_library_type(fmt(g, "task::%s", n)));
    if (eq(n, "__deadline_push") && is(plain(e->args[0]->known), "Duration__std")) {  /* `timeout(Duration::from_secs(2), ..)` */
        Expr *ms = name_expr(g, "task__ms__", e->span); ms->names_item = true; e->args[0] = call_expr(g, ms, e->args[0], e->span); infer(g, e->args[0], NULL); return unit(g);
    }
    T *of = e->args[0]->known, *t = open(g, NULL);
    if (eq(n, "__await") && future_gives(g, of, e->span)) return awaits(g, e);
    if (!is_open(plain(of))) { T *gives = task_gives(g, n, of); return gives ? gives : t; }
    later(g, (Wait){.what = WAIT_TASK, .of = of, .name = n, .result = t, .e = e, .at = e->span});
    return t;
}
/* The body of a task: a function of its own, whose result it is that a `return` or a `?` in it gives. */
static T *task_body(G *g, Expr *e, T *want) {
    Item *it = e->task; T *ret = g->ret, *w = plain(want); struct Leaves *leaves = g->leaves; Env *save = g->env;
    T *gives = it->ret_type ? here(g, &it->ret_type) : w && w->kind == TY_FN && w->inner ? w->inner : open(g, NULL);
    it->check_only = g->fn && g->fn->check_only;
    g->ret = gives; g->leaves = NULL;
    T *t = infer(g, it->body, gives);
    if (!ends(it->body)) coerce(g, it->body, t, gives);
    never_ends(g, it->body, gives);
    g->ret = ret; g->leaves = leaves; g->env = save;
    struct Site *s = site(g, e); s->what = DO_TASK; s->type = gives; s->env = save;
    return type(g, TY_FN, NULL, gives);
}
/* `async { .. }` that runs where it stands, but whose `return` and `?` leave only it. */
static T *async_block(G *g, Expr *e, T *want) {
    T *ret = g->ret; struct Leaves *leaves = g->leaves; T *gives = want ? want : open(g, NULL);
    g->leaves = NULL; if (e->here) g->ret = gives;
    T *t = block(g, e, gives); if (!ends(e)) coerce(g, e, t, gives);
    g->ret = ret; g->leaves = leaves;
    return gives;
}
/* ---- futures ----
 * `f(async { .. })` and `f(work(x))` where f takes an `F: Future`, a closure that gives one, and `-> impl Future`: what stands there runs when
 * it is waited for. It becomes `later__(|| ..)`. Elsewhere it runs where it stands, and what it gave is a future that is done. */
static bool of_future(T *t) { t = resolve(t); return t && ((is_open(t) && t->of_trait && eq(last(t->of_trait->name), "Future")) || is(t, "Later__") || (box_of(t) && of_future(box_of(t))) || (t->kind == TY_DYN && eq(last(t->args[0]->name), "Future"))); }
/* What waiting for a value of this type gives; NULL where it is no future, or one that is done. */
static T *future_gives(G *g, T *t, Span at) {
    t = resolve(t); Sub *s; Impl *im;
    if (box_of(t)) t = box_of(t);
    if (!t || is_open(t) || !trait_named(g, "Future") || is(t, "JoinHandle") || t->kind == TY_REF || t->kind == TY_FNITEM || t->kind == TY_FN) return NULL;
    if (t->kind != TY_DYN) { if (t->kind != TY_NAMED || !type_item(g, t) || implements(g, t, named(g, "Future", 0, NULL, NULL), &s, &im) != YES || !im || im->rest) return NULL; }
    else if (!eq(last(t->args[0]->name), "Future")) return NULL;
    return project(g, t, "Output", named(g, "Future", 0, NULL, NULL), at);
}
/* `x`, a future, as what it gives. */
static T *wait_for(G *g, Expr *e) { struct Site *s = e->site; Expr *of = moved(g, e); of->site = s; *e = *method_expr(g, of, "wait__", NULL, of->span); return infer(g, e, NULL); }
static bool names_thread_local(G *g, Expr *f) {
    if (!f || (f->kind != EXPR_IDENT && f->kind != EXPR_PATH) || (f->path_len < 2 && local(g, name_of(f)))) return false;
    const Item *c = g->h->constant(g->h->sema, g->fn, f);
    return c && c->per_thread;
}
static Item *async_called(G *g, Expr *e) {
    Expr *f = callee(e);
    if (e->kind == EXPR_CALL) { if (!f || (f->kind != EXPR_IDENT && f->kind != EXPR_PATH) || (f->path_len < 2 && !f->names_item && local(g, name_of(f)))) return NULL; Item *fn = g->h->fn(g->h->sema, g->fn, f); T *tr, *on; Found found; if (!fn && (on = path_type(g, f, &tr)) && would_find(g, on, last(name_of(f)), tr, &found)) fn = found.fn; return fn && fn->is_async ? fn : NULL; }
    if (e->kind != EXPR_METHOD_CALL || !f || (f->kind != EXPR_IDENT && f->kind != EXPR_FIELD && f->kind != EXPR_CALL && f->kind != EXPR_METHOD_CALL && f->kind != EXPR_UNARY)) return NULL;
    if (names_thread_local(g, f)) return NULL;
    T *on = plain(infer(g, f, NULL)); Found found;
    for (int i = 0; on && i < 4; ++i, on = plain(box_of(on) ? box_of(on) : pointer_to(g, on))) if (!is_open(on) && would_find(g, on, name_of(e), NULL, &found)) return found.fn->is_async ? found.fn : NULL;
    return NULL;
}
static bool kept_as_is(const Expr *a) { return a->kind == EXPR_INT || a->kind == EXPR_STR || a->kind == EXPR_BOOL || a->kind == EXPR_FLOAT || a->kind == EXPR_CHAR || a->kind == EXPR_PATH || a->kind == EXPR_CLOSURE; }
static bool made_here(const Expr *a) { return a->kind == EXPR_CALL || a->kind == EXPR_METHOD_CALL || a->kind == EXPR_MACRO_CALL || a->kind == EXPR_STRUCT_LIT || a->kind == EXPR_ARRAY_LIT || a->kind == EXPR_BLOCK; }  /* a new value, not a place */
static void made_first(G *g, Expr *before, Expr **a, Expr *init) {  /* `let arg = init;`, and its name in the call */
    char *n = fmt(g, "arg%d__", ++g->serial); ADD(before->stmts, before->stmt_count, let_stmt(g, n, false, init)); *a = name_expr(g, n, init->span);
}
static bool later_(G *g, Expr *e, T *want) {
    if (!want || e->awaited || e->stop_scope || e->spawns || e->apart || !of_future(want)) return false;
    if (e->named_later && e->kind == EXPR_CALL && !e->arg_count) {  /* `let a = async { .. }; f(a)` */
        struct Site *s = e->site; Expr *from = e->origin; *e = *call_expr(g, name_expr(g, "later__", e->span), callee(e), e->span); e->callee->names_item = true; e->site = s; e->origin = from; return true;
    }
    bool block_ = e->kind == EXPR_BLOCK && e->async_block, moves = block_ ? e->moves : true; Item *fn = block_ ? NULL : async_called(g, e);
    if (!block_ && !fn) return false;
    Expr *all = node(g, EXPR_BLOCK, e->span), *f = node(g, EXPR_CLOSURE, e->span), *of = NEW(Expr); struct Site *s = e->site;
    *of = *e; of->site = NULL; f->stands_for = e; f->moves = moves; of->async_block = of->here = of->moves = false;
    if (!block_) {
        of->args = NULL; of->arg_count = 0;
        for (int i = 0; i < e->arg_count; ++i) {  /* the arguments are worked out here */
            Expr *a = e->args[i]; T *t = a->kind == EXPR_IDENT && a->path_len < 2 && !a->names_item ? resolve(local(g, name_of(a))) : NULL;
            if (t && t->kind == TY_REF && t->is_mut) made_first(g, all, &a, unary(g, TOK_AMP, true, unary(g, TOK_STAR, false, a)));
            else if (a->kind == EXPR_UNARY && a->op == TOK_AMP && (made_here(operand(a)) || operand(a)->kind == EXPR_CLOSURE)) { Expr *in = operand(a); made_first(g, all, &in, in); a = unary(g, TOK_AMP, a->is_mut_ref, in); }  /* `&format!(..)`: the future has it */
            else if ((!kept_as_is(a) && a->kind != EXPR_IDENT) || (a->kind == EXPR_CLOSURE && !a->moves)) made_first(g, all, &a, a);  /* a closure without `move` only looks at what is around it, and not at a copy in the future */
            ADD(of->args, of->arg_count, a);
        }
        if (e->kind == EXPR_METHOD_CALL) {
            Expr *on = callee(e); T *t = resolve(infer(g, on, NULL)); bool lends = fn->params[0].self_ref;
            if (lends && t->kind != TY_REF) made_first(g, all, &on, unary(g, TOK_AMP, fn->params[0].self_mut, on));
            else if (t->kind == TY_REF && t->is_mut) made_first(g, all, &on, unary(g, TOK_AMP, true, unary(g, TOK_STAR, false, on)));
            else if (on->kind != EXPR_IDENT) made_first(g, all, &on, on);
            if (of->lhs == callee(e)) of->lhs = on;
            if (of->callee == callee(e)) of->callee = on;
        }
    }
    f->rhs = of; all->tail_expr = call_expr(g, name_expr(g, "later__", e->span), f, e->span); all->tail_expr->callee->names_item = true;
    Expr *from = e->origin; *e = all->stmt_count ? *all : *all->tail_expr; e->site = s; e->origin = from;
    return true;
}
/* A loop or a labelled block, with what the `break`s in it give. */
static T *looped(G *g, Expr *e, T *want) {
    struct Leaves in = {e, e->kind == EXPR_LOOP ? want ? want : open(g, NULL) : NULL, g->leaves}; g->leaves = &in;
    if (e->cond) infer(g, e->cond, named(g, "bool", 0, NULL, NULL));
    if (e->invariant_expr) infer(g, e->invariant_expr, NULL);
    infer(g, e->then_branch ? e->then_branch : e->tail_expr, NULL); g->leaves = in.up;
    return in.gives ? in.gives : unit(g);
}
static T *broken(G *g, Expr *e) {
    struct Leaves *to = g->leaves; while (to && (e->label ? !eq(to->of->label, e->label) : to->of->labelled_block)) to = to->up;
    T *gives = to ? to->gives : NULL;
    if (operand(e)) give(g, operand(e), gives); else if (gives) try_unify(g, gives, unit(g));
    return open(g, NULL);
}
/* What `.await`, or being the operation of a timeout, says of an expression is kept apart from it while its types are found out: it may
 * become another expression by then. finish() puts it back. */
static void apart(G *g, Expr *e) {
    if ((!e->awaited && !e->stop_scope) || e->kind == EXPR_BLOCK) return;
    Expr *in = NEW(Expr); bool awaited = e->awaited, scope = e->stop_scope; *in = *e; in->awaited = in->stop_scope = false;
    memset(e, 0, sizeof(*e)); e->kind = EXPR_BLOCK; e->span = in->span; e->tail_expr = in; e->apart = true; e->awaited = awaited; e->stop_scope = scope;
}
/* `slice::from_raw_parts(p, n)`: a part of what C has, which is there for as long as the program says. For `_mut` it is `&mut` of a list that is
 * in place where the call is, and cannot leave that. What p points to is told by `cast::<T>()`, by the type of p, or by what is wanted. */
static T *raw_parts(G *g, Expr *e, T *want) {
    Expr *f = callee(e); T *size = named(g, "usize", 0, NULL, NULL), *p = resolve(infer(g, e->args[0], NULL)); give(g, e->args[1], size);
    bool list = eq(last(name_of(f)), "raw_list__"), mut = eq(last(name_of(f)), "from_raw_parts_mut");
    if (e->targ_count != 1) {
        Expr *at = e->args[0]; T *of = at->kind == EXPR_METHOD_CALL && at->targ_count == 1 ? at->targs[0] : at->kind == EXPR_CAST && at->cast_type && at->cast_type->raw ? at->cast_type->points : p && p->raw ? p->points : NULL;
        if (!of || is(of, "c_void") || of->kind == TY_INFER) of = element(plain(want));
        if (!of) { error(g, e->span, "CL3003", "it is not known what this points to", "Write `p.cast::<T>()`."); return open(g, NULL); }
        e->targs = NULL; e->targ_count = 0; ADD(e->targs, e->targ_count, of);
    }
    T *of = e->targs[0], *part = type(g, TY_SLICE, NULL, of);
    if (list) return vec(g, of);
    if (!mut) { *f = *name_expr(g, "raw_slice__", f->span); T *t = ref(g, part, false); t->lasts = true; return e->known = t; }
    Expr *in = node(g, EXPR_CALL, e->span); *in = *e; in->callee = name_expr(g, "raw_list__", f->span); if (e->lhs == f) in->lhs = in->callee; in->known = vec(g, of);
    struct Site *s = e->site; *e = *unary(g, TOK_AMP, true, in); e->site = s; return e->known = ref(g, vec(g, of), true);
}
static T *call(G *g, Expr *e, T *want) {
    Expr *f = callee(e); Found found;
    if (f && f->targ_count && !e->targ_count) { e->targs = f->targs; e->targ_count = f->targ_count; }
    const char *n = f && (f->kind == EXPR_IDENT || f->kind == EXPR_PATH) ? last(name_of(f)) : NULL;
    T *v = n && f->path_len < 2 && !f->names_item ? local(g, n) : NULL;
    bool path_ = f && f->path_len > 1 && eq(f->path_segs[f->path_len - 2], "thread");
    if (!v && eq(n, "spawn") && e->arg_count == 1 && !f->on_type && (path_ || (f->path_len < 2 && !g->h->fn(g->h->sema, g->fn, f)))) {  /* a thread with a closure */
        *f = *name_expr(g, "thread_spawn__", f->span); f->names_item = true; T *t = call(g, e, want);
        Ask a = {NULL, "a thread", e->args[0]->span, e->args[0]->known}; ADD(g->asks, g->ask_count, a); return t;
    }
    if (!v && f && f->path_len > 1 && !f->on_type && e->arg_count == 2 && eq(f->path_segs[f->path_len - 2], "slice") && (eq(n, "from_raw_parts") || eq(n, "from_raw_parts_mut"))) return raw_parts(g, e, want);
    if (!v && f && e->arg_count == 1 && ((f->path_len > 1 && !f->on_type && eq(f->path_segs[f->path_len - 2], "slice") && eq(n, "from_ref")) || (f->path_len < 2 && eq(n, "one_slice__")))) {
        *f = *name_expr(g, "one_slice__", f->span); T *x = resolve(infer(g, e->args[0], NULL)); return e->known = ref(g, type(g, TY_SLICE, NULL, x->kind == TY_REF ? x->inner : x), false); }  /* what stands there, as a list of one */
    if (!v && f && e->arg_count == 1 && f->path_len < 2 && eq(n, "for_good__")) { T *x = resolve(infer(g, e->args[0], NULL)), *t = ref(g, element(x), true); t->lasts = true; return e->known = t; }  /* the first of a list that nobody frees */
    if (!v && f && e->arg_count == 1 && f->path_len < 2 && eq(n, "to_change__")) {  /* the same part, for who has seen to it that nobody else has it */
        if (f->span.file_id != g->library_file && f->span.file_id != g->p->library_file) error(g, f->span, "CL3003", "this name is kept for the language", n);
        T *x = resolve(infer(g, e->args[0], NULL)); return e->known = ref(g, x->kind == TY_REF ? x->inner : x, true); }
    if (!v && f && e->targ_count == 1 && !e->arg_count && (eq(n, "size_of__") || eq(n, "zeroed__"))) here(g, &e->targs[0]);  /* a type that nothing else may use: `size_of::<Option<Arc<str>>>()` */
    if (!v && f && e->targ_count == 1 && e->arg_count == 2 && (eq(n, "raw_slice__") || eq(n, "raw_list__"))) return raw_parts(g, e, want);
    if (!v && !f->names_item && f->span.file_id != g->library_file && eq(n, "thread_spawn__")) error(g, f->span, "CL3003", "this name is kept for the language", n);
    if (v || !n) {  /* a value that can be called */
        T *t = v ? v : infer(g, f, NULL), *args, *ret;
        if (v) { used(g, n, false); f->known = v; }
        if (!e->arg_count && future_gives(g, t, e->span)) { struct Site *s = e->site; bool awaited = e->awaited, scope = e->stop_scope; Expr *of = f; *e = *of; e->known = NULL; T *r = wait_for(g, e); if (!e->site) e->site = s; e->awaited |= awaited; e->stop_scope |= scope; return r; }  /* a task that runs a future */
        Expr **at = e->callee ? &e->callee : &e->lhs; bool both = e->callee && e->callee == e->lhs;
        t = through_boxes(g, at, t); if (both) e->lhs = e->callee;
        T *in = plain(t); if (box_of(in)) in = box_of(in);
        if (kept_of(g, in) || to_call(in) || pointer(in)) { struct Site *s = site(g, e); s->what = DO_CALLED; s->type = in; s->kept = kept_of(g, in); }
        if (!signature(g, t, &args, &ret)) { for (int i = 0; i < e->arg_count; ++i) infer(g, e->args[i], NULL); return open(g, NULL); }
        if (args->arg_count != e->arg_count) error(g, e->span, "CL3006", clack_arity_message(g->a, n, args->arg_count, args->arg_count, e->arg_count), NULL);
        for (int i = 0; i < e->arg_count; ++i) give(g, e->args[i], i < args->arg_count ? args->args[i] : NULL);
        if (plain(t)->kind == TY_FNITEM) { struct Site *s = site(g, e); s->what = DO_INDIRECT; s->type = plain(t); }
        return ret;
    }
    if (eq(n, "each_of__") && e->arg_count == 1) {  /* see given_one_by_one */
        Expr *of = e->args[0]; struct Site *s = e->site; T *t = one_by_one(g, of, infer(g, of, NULL)); *e = *of; if (s && !e->site) e->site = s; return t;
    }
    T *trait, *on = path_type(g, f, &trait);
    if (on && !trait && resolve(on)->kind == TY_ARRAY && eq(n, "try_from") && e->arg_count == 1) trait = named(g, "TryFrom", 1, infer(g, e->args[0], NULL), NULL);  /* from a list or a part of one: what is given says which */
    if (on && shares(on) && (eq(n, "new") || eq(n, "from")) && e->arg_count == 1 && shares(plain(want)) && box_of(plain(want)->args[0]) && box_of(plain(want)->args[0])->kind == TY_DYN && !is(plain(on)->args[0], "Box")) {
        Expr *of = callee(e->args[0]); bool boxed = false;
        if (e->args[0]->kind == EXPR_CALL && of && of->path_len == 2 && eq(of->path_segs[0], "Box")) boxed = true;
        if (!boxed && e->args[0]->kind == EXPR_IDENT && box_of(infer(g, e->args[0], NULL))) boxed = true;
        try_unify(g, on, plain(want));
        if (!boxed) { Expr *make = name_expr(g, "new", f->span); make->kind = EXPR_PATH; char *segs[] = {"Box", "new"}; make->path_segs = arena_alloc(g->a, sizeof(segs)); memcpy(make->path_segs, segs, sizeof(segs)); make->path_len = 2; e->args[0] = call_expr(g, make, e->args[0], e->args[0]->span); }
    }
    if (on && is(resolve(on), "Box") && eq(n, "pin") && e->arg_count == 1) {  /* nothing moves behind the program's back here, so a pinned box is a box */
        T *kept = open(g, NULL); kept->of_trait = named(g, "Future", 0, NULL, NULL); T *t = infer(g, e->args[0], kept); try_unify(g, t, kept);
        f->path_segs[f->path_len - 1] = "new"; if (f->str_val) f->str_val = "Box::new"; n = "new";
    }
    if (on && is(resolve(on), "Box") && eq(n, "new") && e->arg_count == 1 && box_of(plain(want)) && box_of(plain(want))->kind == TY_DYN && of_each(box_of(plain(want))->args[0]->name)) one_by_one(g, e->args[0], infer(g, e->args[0], NULL));
    if (on && eq(n, "new") && e->arg_count == 1 && plain(want) && plain(want)->arg_count == 1 && to_call(plain(want)->args[0])) {
        T *to = to_call(plain(want)->args[0]); library_fn(g, e->args[0], to);
        if (e->args[0]->kind == EXPR_CLOSURE) g->hint = to;
    }
    if (on && is(resolve(on), "Box") && eq(n, "new") && e->arg_count == 1 && plain(want) && plain(want)->kind == TY_FN) { struct Site *s = e->site; *e = *e->args[0]; if (s) e->site = s; T *t = infer(g, e, want); coerce(g, e, t, want); return want; }
    Item *built = !on && f->path_len > 1 && !f->names_item ? get(g, &g->types, n) : NULL;  /* `shapes::Pair(1, 2)` of a type with parameters */
    if (!on && (f->path_len < 2 || f->names_item || (built && built->kind == ITEM_STRUCT && built->generic_count && !built->is_unit && !g->h->fn(g->h->sema, g->fn, f)))) {  /* a name alone */
        if (eq(n, "Some") && e->arg_count == 1) {
            if (is_open(plain(want)) || !plain(want)) part_by_steps(g, e->args[0]);
            T *w = plain(want), *in = e->targ_count ? inst(g, e->targs[0], NULL) : is(w, "Option") && w->arg_count ? w->args[0] : open(g, NULL);
            give(g, e->args[0], in); return named(g, "Option", 1, in, NULL);
        }
        if (g->contract && eq(n, "old") && e->arg_count == 1) return infer(g, e->args[0], want);  /* the contract's word, whatever the program calls its own */
        if ((eq(n, "Ok") || eq(n, "Err")) && e->arg_count == 1) {
            T *w = plain(want); if (e->targ_count == 2) w = result_of(g, inst(g, e->targs[0], NULL), inst(g, e->targs[1], NULL));  /* `Ok::<T, E>(x)` */
            bool err = eq(n, "Err"), told = is(w, "Result") && w->arg_count > 1;
            T *in = told ? w->args[err] : open(g, NULL), *other = told ? w->args[!err] : open(g, NULL);
            give(g, e->args[0], in); return err ? result_of(g, other, in) : result_of(g, in, other);
        }
        Item *it = eq(n, "Self") ? type_item(g, g->self) : get(g, &g->types, n);
        if (it && it->kind == ITEM_STRUCT) {
            T *t = eq(n, "Self") ? g->self : inst(g, named(g, n, 0, NULL, NULL), NULL);
            if (want) try_unify(g, t, plain(want));
            Sub *s = type_sub(g, it, t);
            for (int i = 0; i < e->arg_count; ++i) { if (i < it->field_count) give_field(g, e->args[i], it->fields[i].type, inst(g, it->fields[i].type, s), it, s); else give(g, e->args[i], NULL); }
            struct Site *st = site(g, f); st->what = DO_TYPE; st->type = t; f->known = t;
            return t;
        }
        Item *fn = g->h->fn(g->h->sema, g->fn, f);
        if (fn && !fn->is_method) {
            Sub *own; T *ret = apply(g, e, fn, NULL, NULL, NULL, 0, want, source(fn), &own);
            if (fn->generic_count || in_library(g, fn)) { struct Site *s = site(g, e); s->what = DO_CALL; s->fn = fn; s->sub = own; }
            return ret;
        }
        if (!fn && (fn = g->h->in_c(g->h->sema, g->fn, f))) return apply(g, e, fn, NULL, NULL, NULL, 0, want, source(fn), NULL);
    }
    if (on) {
        EnumVariant *ev = variant_of(g, on, n, NULL);
        if (ev && resolve(on)->kind == TY_NAMED) {
            if (want) try_unify(g, on, plain(want));
            Sub *s = type_sub(g, type_item(g, on), on);
            for (int i = 0; i < e->arg_count; ++i) give(g, e->args[i], i < ev->tuple_count ? inst(g, ev->tuple_types[i], s) : NULL);
            struct Site *st = site(g, f); st->what = DO_TYPE; st->type = on; f->known = on;
            return on;
        }
        if ((is(on, "Option") || is(on, "Result")) && (eq(n, "Some") || eq(n, "Ok") || eq(n, "Err"))) { f->path_len = 0; f->kind = EXPR_IDENT; f->str_val = (char *)n; return call(g, e, want); }
        if (trait && is_open(resolve(on)) && eq(n, "from") && eq(trait->name, "From") && e->arg_count == 1 && want && box_of(plain(want)) && box_of(plain(want))->kind == TY_DYN) on = plain(want);
        if (trait && is_open(resolve(on))) {  /* `Trait::f(..)`: of what is given, or of what is wanted */
            Item *tr = trait_named(g, trait->name), *m = member(tr, n, ITEM_FN);
            if (m) { found = (Found){m, NULL, tr, trait_sub(g, tr, on, trait), on}; T *r = use_found(g, e, &found, 0, want, DO_CALL); return r; }
        }
        T *in_box = box_of(resolve(on));
        if (eq(n, "leak") && e->arg_count == 1 && is(resolve(on), "Box") && text(resolve(infer(g, e->args[0], NULL)))) {  /* a `Box<str>` is a text here */
            struct Site *s = e->site; *e = *method_expr(g, e->args[0], "leak", NULL, e->span); e->site = s; return infer(g, e, want);
        }
        if (eq(n, "from") && e->arg_count == 1 && ((in_box && in_box->kind == TY_DYN) || (is(resolve(on), "Box") && box_of(plain(want)) && box_of(plain(want))->kind == TY_DYN)) && !is_open(plain(infer(g, e->args[0], NULL))) && !box_of(plain(e->args[0]->known))) {
            T *to = in_box && in_box->kind == TY_DYN ? on : plain(want); struct Site *s = e->site; *e = text(plain(e->args[0]->known)) ? *boxed_text(g, e->args[0]) : *call_expr(g, path_expr(g, "Box", "new", e->span), e->args[0], e->span); e->site = s; T *is = infer(g, e, to); coerce(g, e, is, to); return to;
        }
        if (number(resolve(on)) && resolve(on)->name && e->arg_count == 1 && (eq(n, "from_ne_bytes") || eq(n, "from_le_bytes") || eq(n, "from_be_bytes"))) {  /* as many bytes as it has */
            static const char *const wide[][2] = {{"8", "1"}, {"16", "2"}, {"32", "4"}, {"64", "8"}, {"size", "8"}, {"128", "16"}}; const char *size = resolve(on)->name + 1;
            for (int i = 0; i < 6; ++i) if (eq(size, wide[i][0])) { T *bytes = type(g, TY_ARRAY, NULL, named(g, "u8", 0, NULL, NULL)); T *l = named(g, wide[i][1], 0, NULL, NULL); ADD(bytes->args, bytes->arg_count, l); T *t = infer(g, e->args[0], bytes); if (is_open(resolve(t))) try_unify(g, bytes, t); }
        }
        bool from_same = eq(n, "from") && e->arg_count == 1 && !is_open(resolve(on));
        if (from_same) {
            T *t = infer(g, e->args[0], NULL), *to = resolve(on);
            T *tr = named(g, "From", 1, resolve(t), NULL);
            if (find_method(g, to, "from", tr, &found) && !found.im->library) return use_found(g, e, &found, 0, want, DO_CALL);
            if (is(to, "char") && is(resolve(t), "u8")) { Expr *x = e->args[0]; Span at = e->span; struct Site *s = e->site; memset(e, 0, sizeof(*e)); e->kind = EXPR_CAST; e->span = at; e->lhs = x; e->cast_type = to; e->site = s; return to; }
            if (json_value(g, to)) { require(g, plain(t), named(g, "Serialize", 0, NULL, NULL), e->span, NULL); return json_from(g, e, to); }
            if (number(to)) {  /* `i64::from(x)` never loses anything, so it is a cast */
                Expr *x = e->args[0]; Span at = e->span; struct Site *s = e->site; memset(e, 0, sizeof(*e)); e->kind = EXPR_CAST; e->span = at; e->lhs = x; e->cast_type = to; e->site = s; return to;
            }
            if (from_text(to, resolve(t))) { Expr *x = e->args[0]; struct Site *s = e->site; *e = *method_expr(g, x, "to_string", NULL, e->span); e->site = s; return to; }
            T *given_ = resolve(t);
            if (is(to, "Vec") && given_->kind == TY_ARRAY) { if (element(to) && element(given_)) meet(g, element(given_), element(to)); Expr *x = e->args[0]; struct Site *s = e->site; *e = *x; if (s) e->site = s; array_as_list(g, e, given_); return to; }
            if (is(to, "Vec") && given_->kind == TY_REF && (element(plain(t)) || text(plain(t)))) {  /* a copy of what is lent */
                Expr *x = e->args[0]; struct Site *s = e->site; if (text(plain(t))) x = method_expr(g, x, "as_bytes", NULL, e->span);
                *e = *method_expr(g, x, "to_vec", NULL, e->span); e->site = s; T *all = infer(g, e, NULL); if (element(plain(all)) && element(to)) meet(g, element(plain(all)), element(to)); return to;
            }
            if (is(to, "Vec") && text(given_)) { struct Site *s = e->site; *e = *method_expr(g, method_expr(g, e->args[0], "as_bytes", NULL, e->span), "to_vec", NULL, e->span); e->site = s; infer(g, e, NULL); if (element(to)) meet(g, named(g, "u8", 0, NULL, NULL), element(to)); return to; }
            if (try_unify(g, t, to)) { Expr *x = e->args[0]; struct Site *s = e->site; *e = *x; if (s) e->site = s; return to; }
        }
        if (eq(n, "deserialize") && e->arg_count == 1 && trait_named(g, "Deserializer") && resolve(on)->kind != TY_INFER && !find_method(g, on, n, trait, &found)) {
            struct Site *s = e->site; *e = *method_expr(g, e->args[0], "read__", NULL, e->span); e->site = s; ADD(e->targs, e->targ_count, on); return infer(g, e, want);
        }
        if (find_method(g, on, n, trait, &found) || (resolve(on)->kind != TY_INFER && find_method(g, plain(on), n, trait, &found))) {
            if (want && is_open(resolve(on))) meet(g, on, want);
            f->known = found.self;
            return use_found(g, e, &found, 0, want, DO_CALL);
        }
        if (stand_in(g, on)) error(g, e->span, "CL3009", fmt(g, "`%s` has no function `%s`; is a bound missing?", shown(g, on), n), NULL);
        else if (from_same) error(g, e->span, "CL3003", fmt(g, "`%s` does not implement `From<%s>`", shown(g, on), shown(g, e->args[0]->known)), NULL);
        for (int i = 0; i < e->arg_count; ++i) infer(g, e->args[i], NULL);
        return open(g, NULL);
    }
    bool pathed = f->path_len > 1; Item *fn = pathed ? g->h->fn(g->h->sema, g->fn, f) : NULL;  /* it has its one name afterwards */
    if (!fn && pathed && (fn = g->h->in_c(g->h->sema, g->fn, f))) return apply(g, e, fn, NULL, NULL, NULL, 0, want, source(fn), NULL);
    if (fn && !fn->is_method) {
        Sub *own; T *ret = apply(g, e, fn, NULL, NULL, NULL, 0, want, source(fn), &own);
        if (fn->generic_count || in_library(g, fn)) { struct Site *s = site(g, e); s->what = DO_CALL; s->fn = fn; s->sub = own; }
        return ret;
    }
    if (f->path_len == 2 && eq(f->path_segs[0], "serde_json")) return serde_call(g, e, n, want);
    if (eq(n, "from_fn") && e->arg_count == 1 && f->path_len > 1 && eq(f->path_segs[f->path_len - 2], "array")) { *f = *name_expr(g, "array_from__", f->span); f->names_item = true; return infer_any(g, e, want); }
    T *each = made_one_by_one(g, e, f, n); if (each) return each;
    for (int i = 0; i < e->arg_count; ++i) { infer(g, e->args[i], NULL); if (e->args[i]->site && e->args[i]->site->what == DO_VALUE) e->args[i]->site->what = e->args[i]->targ_count ? DO_NAME : DO_NOTHING; }
    char *path = NULL;
    for (int i = 0; i < f->path_len; ++i) path = path ? fmt(g, "%s::%s", path, f->path_segs[i]) : f->path_segs[i];
    const char *full = path ? clack_library_fn(path) : NULL;
    if (full && !strncmp(full, "task::", 6)) return task_call(g, e, full + 6);
    return path ? spelled(g, clack_library_type(path)) : open(g, NULL);
}
/* A name that is not called. */
static T *value(G *g, Expr *e, T *want) {
    const char *n = name_of(e); Found found;
    if (e->path_len < 2 && !e->names_item) { Env *v = variable(g, n); if (v) { used(g, n, !g->quiet); g->quiet = false; e->as_plain = is_plain(g, v); return v->type; } }
    T *trait, *on = path_type(g, e, &trait);
    if (on) {
        EnumVariant *ev = variant_of(g, on, n, NULL);
        if (ev && resolve(on)->kind == TY_NAMED) {
            if (ev->tuple_count) return open(g, NULL);  /* a variant as a function */
            if (want) try_unify(g, on, plain(want));
            struct Site *s = site(g, e); s->what = DO_TYPE; s->type = on;
            return on;
        }
        T *of = resolve(on);
        if (number(of) && eq(n, "BITS")) return named(g, "u32", 0, NULL, NULL);
        if (is(of, "Option") && eq(n, "None")) return of;
        if (number(of) && (eq(n, "MAX") || eq(n, "MIN") || eq(n, "NAN") || eq(n, "INFINITY") || eq(n, "NEG_INFINITY") || eq(n, "EPSILON") || eq(n, "MIN_POSITIVE"))) { struct Site *s = site(g, e); s->what = DO_TYPE; s->type = on; return on; }
        for (int i = 0; i < g->impl_count; ++i) {  /* a constant of a type */
            Impl *im = g->impls[i];
            Item *c = im->assumed ? NULL : member(im->it, n, ITEM_CONST), *said = im->trait ? member(im->trait, n, ITEM_CONST) : NULL;
            if (!c && !said) continue;
            if (trait && !(im->trait && eq(last(trait->name), im->trait->name))) continue;
            bool was = g->trailing; g->trailing = true; int mark = g->trail_count;
            Sub *s = match(g, im, of, trait);
            if (!s) undo(g, mark);
            g->trailing = was; if (!was) g->trail_count = 0;
            if (!s) continue;
            s->self = of;
            struct Site *st = site(g, e); st->what = DO_CONST; st->fn = c ? c : said; st->im = im; st->sub = s; st->self = of;
            return inst(g, st->fn->value_type, s);
        }
        if (find_method(g, on, n, trait, &found)) {
            if (!in_library(g, found.fn)) g->h->to_use(g->h->sema, g->fn, found.fn, e);
            Sub *s = fresh(g, found.fn, on, found.sub); T *t = fn_value(g, found.fn, s, on);
            if (found.im && found.im->library && eq(n, "new") && (is(resolve(on), "Vec") || is(resolve(on), "Map") || text(resolve(on)))) {  /* `or_insert_with(Vec::new)` */
                struct Site *s = e->site; *e = *name_expr(g, is(resolve(on), "Vec") ? "vec_new__" : is(resolve(on), "Map") ? "map_new__" : "string_new__", e->span); e->site = s;
                return infer_any(g, e, want);
            }
            if (found.im && found.im->library) return open(g, NULL);
            struct Site *st = site(g, e); *st = (struct Site){.what = DO_VALUE, .fn = found.fn, .im = found.im, .sub = s, .self = on, .type = t};
            if (found.trait && !found.im) { T *tr = named(g, found.trait->name, 0, NULL, NULL); tr->args = found.sub->types; tr->arg_count = found.sub->count; st->from = NULL; }
            return t;
        }
        if (stand_in(g, on)) error(g, e->span, "CL3009", fmt(g, "`%s` has no `%s`; is a bound missing?", shown(g, on), n), NULL);
        return open(g, NULL);
    }
    if (eq(n, "None")) { T *w = plain(want); return e->targ_count ? named(g, "Option", 1, here(g, &e->targs[0]), NULL) : is(w, "Option") ? w : named(g, "Option", 1, open(g, NULL), NULL); }
    Item *c = g->h->constant(g->h->sema, g->fn, e);
    if (c && c->per_thread) { error(g, e->span, "CL3003", "a thread_local! has no value but that of each thread", "Use `with`, or what its `Cell` or `RefCell` can do: `N.with(|n| ..)`, `N.set(1)`, `N.with_borrow(|v| ..)`."); return open(g, NULL); }
    if (c && c->cell) {  /* what the function of it lends */
        Expr *f = name_expr(g, c->cell->name, e->span), *whole = NEW(Expr); f->names_item = true; *whole = *unary(g, TOK_STAR, false, call_expr(g, f, NULL, e->span));
        *e = *whole; return infer(g, e, want);
    }
    if (c) return c->value_type ? inst(g, c->value_type, NULL) : open(g, NULL);
    Item *it = eq(n, "Self") ? type_item(g, g->self) : get(g, &g->types, n);
    if (it && it->kind == ITEM_STRUCT && e->path_len < 2) {
        T *t = eq(n, "Self") ? g->self : inst(g, named(g, n, 0, NULL, NULL), NULL);
        if (it->field_count) return open(g, NULL);
        if (want) try_unify(g, t, plain(want));
        struct Site *s = site(g, e); s->what = DO_TYPE; s->type = t; return t;
    }
    Item *fn = g->h->fn(g->h->sema, g->fn, e);
    if (fn && !fn->is_method) {
        if (!in_library(g, fn)) g->h->to_use(g->h->sema, g->fn, fn, e);  /* who it is given to asks no more */
        Sub *s = fresh(g, fn, NULL, NULL); T *t = fn_value(g, fn, s, NULL);
        for (int i = 0; i < e->targ_count && i < s->count; ++i) unify(g, s->types[i], inst(g, e->targs[i], NULL));
        struct Site *st = site(g, e); st->what = DO_VALUE; st->fn = fn; st->sub = s; st->type = t;
        return t;
    }
    if (it && it->kind == ITEM_STRUCT && it->is_unit && !it->generic_count && !fn) {  /* `module::Unit` */
        e->kind = EXPR_IDENT; e->path_len = 0; e->str_val = it->name;
        return named(g, it->name, 0, NULL, NULL);
    }
    return open(g, NULL);
}
static bool abstract(G *g, T *t) {
    t = resolve(t);
    if (!t) return false;
    if (pointer(t) || t->kind == TY_PARAM || (t->kind == TY_ARRAY && t->arg_count) || t->kind == TY_ASSOC || t->kind == TY_DYN || t->kind == TY_FNITEM || t->kind == TY_IMPL || t->kind == TY_INFER) return true;
    if (t->kind == TY_REF && !t->is_mut && is(resolve(t->inner), "String")) return true;  /* a `&str` from here on: only one of the two for the copies */
    Item *it = type_item(g, t);
    if (it && (it->generic_count || it->is_text || is(t, "Self"))) return true;
    if (abstract(g, t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (abstract(g, t->args[i])) return true;
    return false;
}
/* A type that is written in a body: from here on with its open parts tied to what is found out. */
static T *here(G *g, T **at) { T *t = inst(g, *at, NULL); if (abstract(g, t)) { *at = t; ADD(g->late, g->late_count, at); } return t; }
/* Whether `n` is only waited for or handed on in e, so that it may be a future; a program may also use what an `async fn` gives as it is. */
static bool handed_on(Expr *e, const char *n) {
    if (!e) return true;
    if (e->kind == EXPR_IDENT && e->path_len < 2 && eq(name_of(e), n)) return false;
    bool call_ = e->kind == EXPR_CALL || e->kind == EXPR_METHOD_CALL;
    Expr *parts[] = {e->lhs, e->rhs, e->callee, e->cond, e->for_iter, e->tail_expr, e->then_branch, e->else_branch};
    for (int i = 0; i < 8; ++i) { bool seen = call_ && !e->arg_count && parts[i] && parts[i]->kind == EXPR_IDENT && e->kind == EXPR_CALL; for (int k = 0; k < i; ++k) seen |= parts[k] == parts[i]; if (!seen && !handed_on(parts[i], n)) return false; }
    for (int i = 0; i < e->arg_count; ++i) { Expr *a = e->args[i]; if (!(call_ && a->kind == EXPR_IDENT) && !handed_on(a, n)) return false; }
    for (int i = 0; i < e->field_count; ++i) if (!handed_on(e->fields[i].value, n)) return false;
    for (int i = 0; i < e->stmt_count; ++i) if (!handed_on(e->stmts[i]->let_init, n) || !handed_on(e->stmts[i]->expr, n)) return false;
    for (int i = 0; i < e->arm_count; ++i) if (!handed_on(e->arms[i].guard, n) || !handed_on(e->arms[i].body, n)) return false;
    return true;
}
/* `let a = work(x);` of an `async fn`: it runs when a is waited for. */
static void let_later(G *g, Expr *in, int at) {
    Stmt *s = in->stmts[at]; Expr *e = s->let_init; bool some = false;
    if (!e || s->let_type || (e->kind != EXPR_CALL && e->kind != EXPR_METHOD_CALL) || e->awaited || e->spawns || e->stop_scope || !s->let_pat || s->let_pat->kind != PAT_IDENT || !s->let_pat->name || !trait_named(g, "Future") || !async_called(g, e)) return;
    for (int i = at + 1; i <= in->stmt_count; ++i) {
        Expr *parts[2] = {i < in->stmt_count ? in->stmts[i]->let_init : in->tail_expr, i < in->stmt_count ? in->stmts[i]->expr : NULL};
        for (int k = 0; k < 2; ++k) { if (!handed_on(parts[k], s->let_pat->name)) return; some |= parts[k] != NULL; }
    }
    T *kept = open(g, NULL); kept->of_trait = named(g, "Future", 0, NULL, NULL);
    if (some) later_(g, e, kept);
}
/* Whether one of the names since `before` has a value of its own that cannot be copied. */
static bool binds_own(G *g, Env *before) { for (Env *v = g->env; v && v != before; v = v->up) { T *t = resolve(v->type); if (t && t->kind != TY_REF && !is_open(t) && !copies(g, t)) return true; } return false; }
#include "rest_of_text.h"
#include "iterators_kept.h"
static T *block(G *g, Expr *e, T *want) {
    Env *save = g->env; T *t = NULL; bool never = false;
    for (int i = 0; i < e->stmt_count; ++i) {
        if (e->stmts[i]->kind == STMT_LET) keeps_text(g, e, i);
        Stmt *s = e->stmts[i];
        if (s->kind == STMT_LET) {
            T *to = s->let_type ? here(g, &s->let_type) : NULL;
            g->held = s->let_init && s->let_init->kind == EXPR_CLOSURE && !to;
            if (!to) let_later(g, e, i);
            if (!to) let_by_steps(g, e, i);
            T *v = s->let_init ? infer(g, s->let_init, to) : to;
            if (to && s->let_init) coerce(g, s->let_init, v, to);
            if (s->let_init && s->let_init->starred && s->let_pat && s->let_pat->kind == PAT_IDENT && !s->let_pat->by_ref) out_of_box(g, s->let_init);
            if (!to && found_text(s->let_init)) { if (clack_used_as_option(e, i)) s->let_type = to = v; else v = position(g, s->let_init); }
            if (!to && s->let_init && s->let_pat && s->let_pat->kind == PAT_IDENT) { struct Untold u = {s, v}; ADD(g->untold, g->untold_count, u); }
            if (s->let_init && s->let_init->kind == EXPR_STR && !s->let_mut && !to) { T *l = NEW(T); *l = *resolve(v); l->lasts = true; v = l; }
            if (!v) { v = s->let_type = open(g, NULL); ADD(g->late, g->late_count, &s->let_type); }
            Env *bare = g->env; pattern(g, s->let_pat, to ? to : v);
            if (s->let_init && s->let_init->starred && s->let_pat && s->let_pat->kind != PAT_IDENT && binds_own(g, bare)) out_of_box(g, s->let_init);
        } else if (s->expr) {
            infer(g, s->expr, NULL);
            never |= s->expr->kind == EXPR_RETURN || s->expr->kind == EXPR_BREAK || s->expr->kind == EXPR_CONTINUE;
        }
        solve(g);
    }
    if (e->tail_expr) t = give(g, e->tail_expr, want);
    else t = never ? open(g, NULL) : unit(g);
    g->env = save;
    return t;
}
static bool ends(Expr *e) {
    if (!e) return false;
    if (e->kind == EXPR_RETURN || e->kind == EXPR_BREAK || e->kind == EXPR_CONTINUE) return true;
    if (e->kind == EXPR_MACRO_CALL) { const char *n = name_of(e); return eq(n, "panic") || eq(n, "todo") || eq(n, "unreachable") || eq(n, "unimplemented"); }
    if (e->kind == EXPR_CALL && callee(e)) {
        const char *whole = callee(e)->str_val; T *t = resolve(e->known);
        return eq(whole, "process::exit") || eq(whole, "std::process::exit") || (t && t->kind == TY_NAMED && eq(t->name, "!"));
    }
    if (e->kind != EXPR_BLOCK) return false;
    if (e->tail_expr) return ends(e->tail_expr);
    return e->stmt_count && e->stmts[e->stmt_count - 1]->expr && ends(e->stmts[e->stmt_count - 1]->expr);
}
static bool try_ready(G *g, Expr *e, T *of, T *result) {
    T *in = plain(of), *ret = resolve(g->ret);
    if (is_open(in) || (is_open(ret) && is(in, "Result"))) return false;
    if (!is(in, "Result") || in->arg_count < 2 || !is(ret, "Result") || ret->arg_count < 2) return true;
    T *from = resolve(in->args[1]), *to = resolve(ret->args[1]);
    if (is_open(from) || is_open(to)) return false;
    if (try_unify(g, from, to)) return true;
    Found f; Expr *fail; T *w = box_of(to); bool boxed = w && w->kind == TY_DYN, words = from_text(to, from), says = text(from) || (from->kind == TY_REF && text(resolve(from->inner)));
    if (!words && !find_method(g, to, "from", named(g, "From", 1, from, NULL), &f) && !boxed) {
        error(g, e->span, "CL3003", fmt(g, "`?` gives a `%s` where the function returns a `%s`, and that does not implement `From<%s>`", shown(g, from), shown(g, to), shown(g, from)), NULL);
        return true;
    }
    Expr *err = name_expr(g, "e__", e->span);
    if (words) fail = method_expr(g, err, "to_string", NULL, e->span);
    else if (boxed && !says) { Expr *b = path_expr(g, "Box", "new", e->span); fail = call_expr(g, b, err, e->span); }
    else {
        if (boxed) { Expr *b = path_expr(g, "Box", "new", e->span), *t = path_expr(g, "TextError", "of__", e->span); fail = call_expr(g, b, call_expr(g, t, err, e->span), e->span); }
        else { Expr *p = path_expr(g, "From", "from", e->span); p->on_type = to; fail = call_expr(g, p, err, e->span); }
    }
    Expr *ret_ = node(g, EXPR_RETURN, e->span); ret_->rhs = call_expr(g, name_expr(g, "Err", e->span), fail, e->span);
    Expr *of_ = operand(e); struct Site *s = e->site; Span at = e->span;
    memset(e, 0, sizeof(*e)); e->kind = EXPR_MATCH; e->span = at; e->cond = of_; e->site = s;
    MatchArm ok = {.pat = variant_pattern(g, "Ok", "v__", at), .body = name_expr(g, "v__", at), .span = at}, no = {.pat = variant_pattern(g, "Err", "e__", at), .body = ret_, .span = at};
    ADD(e->arms, e->arm_count, ok); ADD(e->arms, e->arm_count, no);
    Env *save = g->env; let_name(g, "e__", from); infer(g, ret_, NULL); g->env = save;
    let_name(g, "v__", in->args[0]); infer(g, ok.body, NULL); g->env = save;
    e->known = result;
    return true;
}
/* `|| loop { .. }` and `|| panic!(..)` */
static void never_ends(G *g, Expr *body, T *gives) {
    Expr *e = body; while (e && e->kind == EXPR_BLOCK && e->tail_expr) e = e->tail_expr;
    if (e && (e->kind == EXPR_LOOP || ends(body)) && is_open(resolve(gives))) ADD(g->ends, g->end_count, gives);
}
static void ended(G *g) {
    for (int i = 0; i < g->end_count; ++i) if (is_open(resolve(g->ends[i])) && !resolve(g->ends[i])->name) unify(g, g->ends[i], unit(g));
    if (g->end_count) solve(g);
    g->end_count = 0; g->ends = NULL;
}
static T *closure(G *g, Expr *e, T *want) {
    bool to_c = g->outside; g->outside = false;
    T *w = plain(want), *f = type(g, TY_FN, NULL, NULL), *ret = resolve(g->ret); Env *save = g->env; T *hint = g->hint;
    bool held = g->held, out = e->here; g->held = false; g->hint = NULL; e->here = false;
    if (closure_type(w) && !held) out = true;
    if (to_call(w)) hint = to_call(w);
    if (w && is_open(w) && w->of_trait && callable(w->of_trait->name)) hint = w->of_trait;
    if (hint) { w = type(g, TY_FN, NULL, hint->inner ? hint->inner : unit(g)); if (hint->arg_count) { w->args = resolve(hint->args[0])->args; w->arg_count = resolve(hint->args[0])->arg_count; } }
    Kept *k = NULL;
    if (!out) {
        char *key = fmt(g, "%p", (void *)(e->stands_for ? e->stands_for : e)); k = get(g, &g->again, key);
        if (k) { k->e = e; f = k->sig; k->env = g->env; }
        else {
            k = NEW(Kept); k->it = NEW(Item); *k = (Kept){.e = e, .it = k->it, .sig = f, .env = g->env, .in = g->fn, .value = !held, .next = g->all_kept}; g->all_kept = k;
            k->pointer = to_c;
            Item *it = k->it; it->kind = ITEM_STRUCT; it->found_out = it->captures = true; it->span = e->span; it->is_pub = true;
            it->name = unique(g, "type", fmt(g, "closure%d__", ++g->serial)); it->source_name = "a closure"; show_as(g, it->name, it->source_name);
            if (g->fn) { it->module = g->fn->module; it->package = g->fn->package; it->check_only = g->fn->check_only; }
            *slot(g, &g->types, it->name, true) = it; *slot(g, &g->kept, it->name, true) = k;
            k->type = named(g, it->name, 0, NULL, NULL);
            const Expr *from = e->stands_for ? e->stands_for->origin : e->origin; if (g->first_look && from) *slot(g, &g->again, fmt(g, "%p", (void *)from), true) = k;
        }
        k->frame = g->frame; g->frame = k;
        struct Site *s = site(g, e); s->what = DO_KEEP; s->kept = k;
    }
    bool told = f->arg_count > 0;
    for (int i = 0; i < e->closure_param_count; ++i) {
        Param *p = &e->closure_params[i];
        T *t = told && i < f->arg_count ? f->args[i] : p->type ? here(g, &p->type) : open(g, NULL);
        if (twice(t) && !(w && w->kind == TY_FN && i < w->arg_count && twice(w->args[i]))) { t = resolve(t)->inner; if (p->type && resolve(p->type)->kind == TY_REF) { p->type = resolve(p->type)->inner; p->once = true; } }  /* `|r: &&T|`, as `filter` gives it: the two `&` are one here */
        if (w && w->kind == TY_FN && i < w->arg_count) meet(g, w->args[i], t);
        if (!told) ADD(f->args, f->arg_count, t);
        pattern(g, p->pat, t);
    }
    if (!f->inner) f->inner = e->closure_ret ? here(g, &e->closure_ret) : w && w->kind == TY_FN && w->inner ? w->inner : open(g, NULL);
    g->ret = f->inner; struct Leaves *leaves = g->leaves; g->leaves = NULL;
    Expr *body = e->then_branch ? e->then_branch : operand(e);
    T *t = infer(g, body, f->inner); if (!ends(body)) coerce(g, body, t, f->inner);
    never_ends(g, body, f->inner);
    g->ret = ret; g->env = save; g->leaves = leaves;
    if (k) { g->frame = k->frame; return k->pointer ? f : k->type; }
    return f;
}
/* `set.spawn(work(x))` of a JoinSet or a Runtime: the arguments are worked out here, and the call runs in a task. The parser has done it
 * where an `async` block is given. */
static void task_of_call(G *g, Expr *e, T *on) {
    if (e->arg_count != 1 || !eq(name_of(e), "spawn") || !(is(on, "JoinSet__std") || is(on, "Runtime__std") || is(on, "RuntimeHandle__std"))) return;
    Expr *work = e->args[0]; if ((work->kind != EXPR_CALL && work->kind != EXPR_METHOD_CALL) || work->spawns) return;
    Span at = work->span; Expr *around = node(g, EXPR_BLOCK, at), *body = node(g, EXPR_BLOCK, at), *task = node(g, EXPR_CLOSURE, at), *path = node(g, EXPR_PATH, at);
    for (int i = 0; i < work->arg_count; ++i) {
        const char *n = fmt(g, "given%d__", ++g->serial); Stmt *s = let_stmt(g, n, false, work->args[i]); ADD(around->stmts, around->stmt_count, s); work->args[i] = name_expr(g, n, at);
    }
    body->tail_expr = work;
    Item *it = NEW(Item); it->kind = ITEM_FN; it->span = at; it->name = it->source_name = unique(g, NULL, fmt(g, "cl_task_of%d", ++g->serial)); it->body = body;
    task->rhs = task->then_branch = task->tail_expr = body; task->task = it; task->task_moves = task->moves = true;
    char *segs[] = {"std", "task", "spawn"}; path->path_segs = arena_alloc(g->a, sizeof(segs)); memcpy(path->path_segs, segs, sizeof(segs)); path->path_len = 3; path->str_val = "std::task::spawn";
    around->tail_expr = call_expr(g, path, task, at); around->tail_expr->spawns = true; around->spawns = true; e->args[0] = around;
}
static bool holds_closure(const Expr *e) { while (e && e->kind == EXPR_UNARY && e->op == TOK_AMP) e = e->rhs ? e->rhs : e->lhs; return e && e->kind == EXPR_CLOSURE; }
static bool lent_number(T *t) { t = resolve(t); T *in = plain(t); return t && t->kind == TY_REF && (number(in) || is(in, "bool") || is(in, "char")); }
/* `if c { &s } else { "b" }`: a text whatever it is kept in. */
static bool lent_text(T *t) { t = resolve(t); return t && t->kind == TY_REF && resolve(t->inner)->kind != TY_REF && text(resolve(t->inner)) && !is_open(t->inner); }
/* `if c { r } else { 5 }` where r is a `&i64`, as `m.get(k)` gives one: a number and a reference to one meet as the number. Anything else is refused:
 * the reference would be to a value that ends with its branch. */
static T *level(G *g, Expr **at, T **of, int n, T *all) {
    T *plain_ = NULL; bool some = false;
    for (int i = 0; i < n; ++i) { T *t = resolve(of[i]); if (!at[i] || ends(at[i]) || !t || (t->kind == TY_INFER && !t->name)) continue; if (t->kind == TY_REF) some = true; else plain_ = t; }
    if (!some || !plain_) return all;
    for (int i = 0; i < n; ++i) {
        T *t = resolve(of[i]);
        if (!at[i] || ends(at[i]) || !t || t->kind != TY_REF) continue;
        T *in = plain(t); Expr **e = &at[i];
        if (text(in) && is(plain_, "String")) {  /* a text and a reference to one meet as a copy, as they do without generics */
            while ((*e)->kind == EXPR_BLOCK && (*e)->tail_expr) { (*e)->known = plain_; e = &(*e)->tail_expr; }
            **e = *method_expr(g, moved(g, *e), "to_string", NULL, (*e)->span); infer(g, *e, NULL); (*e)->known = plain_; continue;
        }
        if (!lent_number(t)) { if (!text(in)) error(g, at[i]->span, "CL3003", fmt(g, "type mismatch: expected %s, found %s", shown(g, plain_), shown(g, t)), NULL); continue; }
        while ((*e)->kind == EXPR_BLOCK && (*e)->tail_expr) { (*e)->known = in; e = &(*e)->tail_expr; }
        for (T *r = t; r->kind == TY_REF; r = resolve(r->inner)) { Expr *of_ = moved(g, *e); of_->known = r; **e = *unary(g, TOK_STAR, false, of_); (*e)->known = r->inner; }
    }
    return plain_;
}
/* `N.with(f)` of a thread_local!, and what `N` can do where it is a `Cell` or a `RefCell`. */
static void of_thread(G *g, Expr *e) {
    Expr *on = callee(e); const char *n = name_of(e);
    if (!on || (on->kind != EXPR_IDENT && on->kind != EXPR_PATH) || (on->path_len < 2 && !on->names_item && variable(g, name_of(on)))) return;
    Item *c = g->h->constant(g->h->sema, g->fn, on);
    if (!c || !c->per_thread || !c->cell) return;
    Expr *f = name_expr(g, c->cell->name, on->span); f->names_item = true;
    Expr *lent = unary(g, TOK_AMP, false, unary(g, TOK_STAR, false, call_expr(g, f, NULL, on->span)));
    static const char *const takes[][2] = {{"with", "thread__with"}, {"with_borrow", "thread__with_borrow"}, {"with_borrow_mut", "thread__with_borrow_mut"}};
    for (int i = 0; i < 3; ++i) if (eq(n, takes[i][0]) && e->arg_count == 1) {
        Expr *to = name_expr(g, takes[i][1], e->span), *arg = e->args[0]; to->names_item = true; struct Site *s = e->site; Span at = e->span;
        memset(e, 0, sizeof(*e)); e->kind = EXPR_CALL; e->span = at; e->site = s; e->callee = to; ADD(e->args, e->arg_count, lent); ADD(e->args, e->arg_count, arg);
        return;
    }
    static const char *const own[] = {"get", "set", "take", "replace", NULL};
    for (int i = 0; own[i]; ++i) if (eq(n, own[i])) {
        if (e->callee == on) e->callee = lent;
        if (e->lhs == on) e->lhs = lent;
        if (eq(n, "set") && c->value_type && is(c->value_type, "RefCell__std")) { e->method_name = e->str_val = "replace"; }
        return;
    }
    error(g, e->span, "CL3009", "a thread_local! has no such method", n);
}
#include "pointers.h"
static bool is_step(const char *n, const char *const *all) { for (; *all; ++all) if (eq(n, *all)) return true; return false; }
/* `x.iter_mut()..rev()` is `x.from_end__()..`: the elements come from the last on, and the list stays as it is. */
static bool turned(G *g, Expr *e) {
    static const char *const turns[] = {"map","filter","filter_map","inspect",NULL};
    if (e->kind != EXPR_METHOD_CALL || e->arg_count || !eq(name_of(e), "rev")) return false;
    Expr *at = callee(e); while (at && at->kind == EXPR_METHOD_CALL && at->arg_count == 1 && is_step(name_of(at), turns)) at = callee(at);
    if (!at || at->kind != EXPR_METHOD_CALL || at->arg_count || !(eq(name_of(at), "iter_mut") || eq(name_of(at), "into_iter")) || !callee(at)) return false;
    T *t = resolve(infer(g, callee(at), NULL)); bool mut = eq(name_of(at), "iter_mut");
    if (!t || !element(plain(t)) || (!mut && t->kind != TY_REF)) return false;
    struct Site *s = at->site; *at = *method_expr(g, callee(at), mut || t->is_mut ? "from_end__" : "iter", NULL, at->span); at->site = s;
    Expr *in = callee(e); s = e->site; *e = *in; if (s && !e->site) e->site = s; return true;
}
/* In a test program, `Mutex::new(())` in a `static`, or in what `STATIC.get_or_init(..)` is given: with nothing in it, it keeps something outside
 * of the program apart, and tests run in processes of their own. So it gets a number, by which it is one lock for all of them. */
static bool says_static(Expr *e) {
    const char *n = e && (e->kind == EXPR_IDENT || e->kind == EXPR_PATH) ? last(name_of(e)) : NULL;
    if (!n || !*n) return false;
    for (; *n; ++n) if (!isupper((unsigned char)*n) && !isdigit((unsigned char)*n) && *n != '_') return false;
    return true;
}
static bool between_tests(G *g, Expr *e) {
    if (!clack_cfg.test || !g->fn || !(g->once || g->fn->for_static || !strncmp(last(g->fn->name), "lazy__", 6))) return false;
    Expr *f = callee(e), *in = e->arg_count == 1 ? e->args[0] : NULL; T *trait; Item *of;
    if (e->numbered || !in || in->kind != EXPR_TUPLE || in->arg_count || !f || f->kind != EXPR_PATH || (!eq(name_of(f), "new") && !eq(name_of(f), "const_new"))) return false;
    of = type_item(g, plain(path_type(g, f, &trait)));
    if (!of || !from_std(g, of) || !(eq(of->name, "Mutex__std") || eq(of->name, "RwLock__std") || eq(of->name, "TaskMutex__std") || eq(of->name, "TaskRwLock__std"))) return false;
    uint64_t id = 14695981039346656037u; const char *of_what[] = {g->fn->module, g->fn->name, g->once};
    for (int i = 0; i < 3; ++i) for (const char *c = of_what[i] ? of_what[i] : ""; ; ++c) { id = (id ^ (unsigned char)*c) * 1099511628211u; if (!*c) break; }
    id = (id ^ (uint64_t)(e->span.line - g->fn->span.line) << 16 ^ (uint64_t)e->span.col) * 1099511628211u;
    Expr *lock = moved(g, e), *number = node(g, EXPR_INT, e->span); lock->numbered = true; number->int_val = (int64_t)(id >> 2 | 1);
    *e = *method_expr(g, lock, "between_tests__", number, e->span);
    return true;
}
static T *infer_any(G *g, Expr *e, T *want) {
    if (turned(g, e)) return infer_any(g, e, want);
    if (e->kind == EXPR_UNARY || e->kind == EXPR_FIELD || e->kind == EXPR_ASSIGN || e->kind == EXPR_METHOD_CALL) { T *there = through_pointer(g, e, want); if (there) return there; }
    if (e->kind == EXPR_CALL && of_pointers(g, e)) return infer_any(g, e, want);
    T *a, *b;
    switch (e->kind) {
    case EXPR_INT: return e->num_suffix ? named(g, e->num_suffix, 0, NULL, NULL) : open(g, is_float(plain(want) ? plain(want)->name : NULL) ? NULL : INT);
    case EXPR_FLOAT: return e->num_suffix ? named(g, e->num_suffix, 0, NULL, NULL) : open(g, FLOAT);
    case EXPR_BOOL: return named(g, "bool", 0, NULL, NULL);
    case EXPR_CHAR: return named(g, "char", 0, NULL, NULL);
    case EXPR_STR: return ref(g, named(g, "str", 0, NULL, NULL), false);
    case EXPR_IDENT: case EXPR_PATH: return value(g, e, want);
    case EXPR_BLOCK:
        if (e->apart) { a = infer(g, e->tail_expr, e->awaited && is_open(plain(want)) ? NULL : want);  /* a task is not yet what is wanted of it */
            b = e->awaited && is(plain(a), "JoinHandle") ? waited(g, a) : NULL; if (future_gives(g, a, e->span)) b = wait_for(g, e->tail_expr); return b ? b : a; }
        return e->async_block || e->here ? async_block(g, e, want) : block(g, e, want);
    case EXPR_UNSAFE: return e->stmt_count || e->tail_expr ? block(g, e, want) : infer(g, e->then_branch ? e->then_branch : operand(e), want);
    case EXPR_UNARY:
        if (e->op == TOK_AMP) {
            T *w = resolve(want);
            if (closure_type(w)) { a = give(g, operand(e), closure_type(w)); return ref(g, a, e->is_mut_ref); }
            if (w && w->kind == TY_FN && operand(e)->kind == EXPR_CLOSURE) return ref(g, infer(g, operand(e), w), e->is_mut_ref);
            if (w && w->kind == TY_FN) { struct Site *s = e->site; *e = *operand(e); if (s) e->site = s; return infer_any(g, e, want); }  /* `&f` as a `&dyn Fn` */
            a = infer(g, operand(e), w && w->kind == TY_REF && (!has_dyn(w) || element(resolve(w->inner)) || (operand(e)->kind == EXPR_CLOSURE && to_call(resolve(w->inner)))) ? w->inner : NULL);  /* `&|s| ..` for a `&dyn Fn(&str)`: that says what it is given */
            if (e->in_place) { Expr in_it = {.kind = EXPR_INDEX, .lhs = callee(operand(e)), .span = e->span}; to_change(g, &in_it); if (element(plain(a))) return ref(g, type(g, TY_SLICE, NULL, element(plain(a))), true); }
            if (e->is_mut_ref) to_change(g, operand(e));
            else if (operand(e)->kind == EXPR_METHOD_CALL && operand(e)->of_range && eq(name_of(operand(e)), "slice") && is(resolve(a), "Vec") && element(a)) a = type(g, TY_SLICE, NULL, element(a));  /* a part, and no `Vec` */
            else if (operand(e)->kind == EXPR_METHOD_CALL && operand(e)->of_range && eq(name_of(operand(e)), "slice") && is(resolve(a), "String")) a = simple(g, "str");
            return ref(g, a, e->is_mut_ref);
        }
        a = infer(g, operand(e), e->op == TOK_STAR ? NULL : want);
        if (e->op == TOK_STAR && operand(e)->kind == EXPR_IDENT && operand(e)->path_len < 2 && !operand(e)->one_less && a && resolve(a)->kind == TY_REF) {
            Env *v = variable(g, name_of(operand(e))); struct Site *s = e->site;
            if (v && v->twice) { *e = *operand(e); if (s && !e->site) e->site = s; e->one_less = true; return a; }
        }
        if (e->op == TOK_STAR) {
            T *t = resolve(a);
            if (pointer_to(g, t) && pointer_to(g, t)->kind != TY_DYN) { Expr *of = operand(e); struct Site *s = e->site; T *in = pointer_to(g, t); Expr *u = unboxed(g, of); *e = *u; e->site = s; e->starred = true; e->lhs->known = named(g, "Vec", 1, in, NULL); e->rhs->known = named(g, "usize", 0, NULL, NULL); return in; }
            if (t && t->kind != TY_REF && !pointer_to(g, t)) { T *to = dereferenced(g, e->rhs ? &e->rhs : &e->lhs, t, false); if (to) t = resolve(to); }
            return t && t->kind == TY_REF ? t->inner : box_of(t) ? box_of(t) : t;
        }
        {
            Found f; T *t = plain(a); const char *m = e->op == TOK_MINUS ? "neg" : e->op == TOK_BANG ? "not" : NULL;
            if (m && !native(t) && find_method(g, t, m, NULL, &f)) { Expr *of = operand(e); struct Site *s = e->site; *e = *method_expr(g, of, m, NULL, e->span); e->site = s; return use_found(g, e, &f, 1, want, DO_METHOD); }
            if (m && stand_in(g, t)) error(g, e->span, "CL3003", fmt(g, "`%s` does not implement `%s`, which this operator needs", shown(g, t), e->op == TOK_MINUS ? "Neg" : "Not"), NULL);
            return t;
        }
    case EXPR_BINARY: case EXPR_ASSIGN: return binary(g, e, want);
    case EXPR_CAST: {
        T *to = inst(g, e->cast_type, NULL);
        if (has_dyn(to) || pointer(to)) { struct Site *s = e->site; *e = *operand(e); if (s) e->site = s; coerce(g, e, e->known ? e->known : infer_any(g, e, to), to); return to; }
        T *from = resolve(infer(g, operand(e), NULL)); struct Site *of = operand(e)->site;
        if (from && from->kind == TY_FNITEM && of && of->what == DO_VALUE) of->what = from->arg_count ? DO_NAME : DO_NOTHING;  /* where the function is */
        return here(g, &e->cast_type);
    }
    case EXPR_CALL: if (between_tests(g, e)) return infer(g, e, want); return call(g, e, want);
    case EXPR_METHOD_CALL: {
        if (clack_cfg.test && !g->once && eq(name_of(e), "get_or_init") && says_static(callee(e))) { g->once = name_of(callee(e)); T *t = infer(g, e, want); g->once = NULL; return t; }
        if (e->num_suffix && eq(e->num_suffix, "b")) { infer(g, callee(e), NULL); T *t = type(g, TY_ARRAY, NULL, named(g, "u8", 0, NULL, NULL)); t->array_len = (int64_t)e->callee->str_len; return t; }
        of_thread(g, e);
        if (e->kind != EXPR_METHOD_CALL) { T *t = infer(g, e, want); Ask a_ = {NULL, "thread_local", e->span, t}; ADD(g->asks, g->ask_count, a_); return t; }
        joins_iterator(g, e);
        a = infer(g, callee(e), NULL); bool done;
        if (eq(name_of(e), "cast") && !e->arg_count && resolve(a) && resolve(a)->raw) {  /* the same address */
            T *to = type(g, TY_NAMED, resolve(a)->name, NULL); to->raw = true; to->points = e->targ_count ? e->targs[0] : NULL;
            struct Site *s = e->site; *e = *callee(e); if (s && !e->site) e->site = s; e->known = to; return to;
        } task_of_call(g, e, plain(a));
        { Expr *on = callee(e); Found f; if ((on->kind == EXPR_FIELD || on->kind == EXPR_INDEX || (on->kind == EXPR_UNARY && on->op == TOK_STAR)) && resolve(a)->kind != TY_REF && !is_open(plain(a))
            && (find_method(g, plain(a), name_of(e), NULL, &f) ? changes_it(&f, name_of(e)) : !type_item(g, plain(a)) && clack_mutates_receiver(name_of(e)))) to_change(g, on); }
        const char *asked = name_of(e); T *t = method_on(g, e, a, want, &done);
        if (done && e->kind == EXPR_METHOD_CALL && eq(name_of(e), asked) && g->fn && !in_library(g, g->fn)) {  /* a method that code is generated for: the type checker, which counts for those, may never get to see this */
            T *on = plain(a); Found f; int least, most; const char *of = text(on) ? "String" : on && on->kind == TY_NAMED ? on->name : NULL;
            if (of && clack_library_args(of, asked, &least, &most) && (e->arg_count < least || e->arg_count > most) && !would_find(g, on, asked, NULL, &f))
                error(g, e->span, "CL3006", clack_arity_message(g->a, asked, least, most, e->arg_count), NULL);
        }
        if (done) return want && number(resolve(want)) && found_text(e) ? want : t;
        if (!e->arg_count && in_json(callee(e)) && (eq(asked, "as_str") || eq(asked, "as_string"))) return named(g, "String", 0, NULL, NULL);
        t = open(g, NULL);
        for (int i = 0; i < e->arg_count; ++i) if (!holds_closure(e->args[i])) infer(g, e->args[i], NULL);
        later(g, (Wait){.what = WAIT_METHOD, .of = a, .trait = want, .result = t, .e = e, .at = e->span, .env = g->env, .ret = g->ret, .frame = g->frame});
        return t;
    }
    case EXPR_MACRO_CALL: return macro(g, e, want);
    case EXPR_FIELD: {
        a = infer(g, e->lhs ? e->lhs : e->callee, NULL);
        a = base_through_boxes(g, e, a);
        b = field_of(g, a, name_of(e));
        if (b) return b;
        if ((b = base_dereferenced(g, e, a, false))) { if ((b = field_of(g, base_through_boxes(g, e, b), name_of(e)))) return b; }
        if (stand_in(g, plain(a))) error(g, e->span, "CL3007", fmt(g, "nothing is known of the fields of `%s`", shown(g, plain(a))), NULL);
        const char *lib_ft = library_field_type(plain(a), name_of(e));
        if (lib_ft) return named(g, lib_ft, 0, NULL, NULL);
        b = open(g, NULL);
        if (is_open(plain(a))) later(g, (Wait){.what = WAIT_FIELD, .of = a, .name = name_of(e), .result = b, .e = e, .at = e->span});
        return b;
    }
    case EXPR_INDEX: {
        a = infer(g, e->lhs, NULL); a = through_boxes(g, &e->lhs, a);
        T *t = plain(a); Found by;
        if (type_item(g, t) && in_library(g, type_item(g, t)) && find_method(g, t, "index", NULL, &by) && !by.trait) {  /* `m[k]` is `*m.index(k)` */
            struct Site *s = e->site; Expr *call_ = method_expr(g, e->lhs, "index", e->rhs, e->span); *e = *unary(g, TOK_STAR, false, call_); e->site = s;
            return infer_any(g, e, want);
        }
        if (json_value(g, t)) { infer(g, e->rhs, NULL); return t; }
        infer(g, e->rhs, is(t, "Map") ? NULL : named(g, "usize", 0, NULL, NULL));
        if (element(t)) return element(t);
        if (is(t, "Map") && t->arg_count > 1) return t->args[1];
        if ((b = indexed(g, e, t))) return b;
        b = open(g, NULL);
        if (is_open(t)) later(g, (Wait){.what = WAIT_INDEX, .of = a, .result = b, .e = e, .at = e->span});
        return b;
    }
    case EXPR_STRUCT_LIT: {
        const char *n = last(name_of(e)); T *t; StructField *fields; int count; Item *it, *en = NULL;
        const char *owner = e->path_len > 1 ? e->path_segs[e->path_len - 2] : NULL;
        if (owner && (it = eq(owner, "Self") ? type_item(g, g->self) : get(g, &g->types, owner)) && it->kind == ITEM_ENUM) {
            t = eq(owner, "Self") ? g->self : inst(g, named(g, owner, 0, NULL, NULL), NULL);
            EnumVariant *v = variant_of(g, t, n, &en);
            fields = v ? v->struct_fields : NULL; count = v ? v->struct_field_count : 0;
        } else {
            it = eq(n, "Self") ? type_item(g, g->self) : get(g, &g->types, n);
            t = eq(n, "Self") ? g->self : e->on_type ? inst(g, e->on_type, NULL) : inst(g, named(g, n, 0, NULL, NULL), NULL);
            for (int i = 0; it && it->generic_count == e->targ_count && !eq(n, "Self") && !e->on_type && i < t->arg_count && i < e->targ_count; ++i) try_unify(g, t->args[i], inst(g, e->targs[i], NULL));  /* `Pair::<A, B> { .. }` */
            fields = it ? it->fields : NULL; count = it ? it->field_count : 0;
        }
        if (want && it) try_unify(g, t, plain(want));
        Sub *s = it ? type_sub(g, it, t) : NULL;
        for (int i = 0; i < e->field_count; ++i) {
            T *to = NULL, *of = NULL;
            for (int k = 0; k < count; ++k) if (eq(fields[k].name, e->fields[i].name)) {
                to = inst(g, fields[k].type, s); T *p = fields[k].type; Expr *f = e->fields[i].value;
                if (p->kind == TY_PARAM && f && (f->kind == EXPR_CLOSURE || f->kind == EXPR_PATH || f->kind == EXPR_IDENT)) for (int q = 0; q < it->bound_count; ++q) if (it->bounds[q].of->kind == TY_PARAM && eq(it->bounds[q].of->name, p->name) && callable(it->bounds[q].trait->name)) {
                    T *asks = inst(g, it->bounds[q].trait, s); library_fn(g, f, asks); if (f->kind == EXPR_CLOSURE) g->hint = asks;
                }
                of = p;
            }
            give_field(g, e->fields[i].value, of, to, it, s);
        }
        if (e->rhs) give(g, e->rhs, t);
        if (it) { struct Site *st = site(g, e); st->what = DO_TYPE; st->type = t; }
        return t;
    }
    case EXPR_ARRAY_LIT: case EXPR_ARRAY_REPEAT: {
        T *el = element(plain(want)); if (!el) el = open(g, NULL);
        if (e->lhs) give(g, e->lhs, el);
        if (e->rhs) infer(g, e->rhs, named(g, "usize", 0, NULL, NULL));
        for (int i = 0; i < e->arg_count; ++i) give(g, e->args[i], el);
        T *t = type(g, TY_ARRAY, NULL, el);
        const Item *c = e->kind == EXPR_ARRAY_REPEAT && e->rhs && e->rhs->kind != EXPR_INT ? g->h->constant(g->h->sema, g->fn, e->rhs) : NULL;
        const Expr *many = c && c->init_expr ? c->init_expr : e->rhs;
        t->array_len = e->kind == EXPR_ARRAY_LIT ? e->arg_count : many && many->kind == EXPR_INT ? many->int_val : 0;
        return t;
    }
    case EXPR_TUPLE: {
        T *t = type(g, TY_TUPLE, NULL, NULL), *w = plain(want); bool told = w && w->kind == TY_TUPLE && w->arg_count == e->arg_count;
        for (int i = 0; i < e->arg_count; ++i) { if (!told) part_by_steps(g, e->args[i]); T *one = give(g, e->args[i], told ? w->args[i] : NULL); ADD(t->args, t->arg_count, told ? w->args[i] : one); }
        return t;
    }
    case EXPR_IF:
        infer(g, e->cond, named(g, "bool", 0, NULL, NULL));
        if (!e->else_branch) { infer(g, e->then_branch, NULL); return unit(g); }
        a = give(g, e->then_branch, want); b = infer(g, e->else_branch, want ? want : ends(e->then_branch) || lent_number(a) || lent_text(a) ? NULL : a);
        if (!want && found_in(e->then_branch) && number(resolve(b)) && !found_in(e->else_branch)) a = position_in(g, e->then_branch);
        if (want) coerce(g, e->else_branch, b, want);
        if (ends(e->then_branch)) return want ? want : b;
        if (!want && !ends(e->else_branch)) { if (lent_text(a) && lent_text(b)) return same(g, a, b) ? a : ref(g, named(g, "str", 0, NULL, NULL), false); meet(g, b, a); a = level(g, (Expr *[]){e->then_branch, e->else_branch}, (T *[]){a, b}, 2, a); }
        return want ? want : a;
    case EXPR_MATCH: {
        Expr *over = e->cond ? e->cond : e->lhs;
        a = infer(g, over, NULL); a = through_boxes(g, e->cond ? &e->cond : &e->lhs, a); T *all = want;
        bool own_ = false; T **gave = arena_alloc(g->a, sizeof(T *) * (size_t)(e->arm_count + 1)); Expr **bodies = arena_alloc(g->a, sizeof(Expr *) * (size_t)(e->arm_count + 1));
        for (int i = 0; i < e->arm_count; ++i) {
            Env *save = g->env; MatchArm *arm = &e->arms[i];
            pattern(g, arm->pat, a); own_ |= binds_own(g, save);
            if (arm->guard) infer(g, arm->guard, named(g, "bool", 0, NULL, NULL));
            b = infer(g, arm->body, !want && (lent_number(all) || lent_text(all)) ? NULL : all);
            if (all && want) coerce(g, arm->body, b, want); else if (all && !ends(arm->body)) { if (lent_text(all) && lent_text(b)) { if (!same(g, all, b)) all = ref(g, named(g, "str", 0, NULL, NULL), false); } else meet(g, b, all); }
            if (!all && !ends(arm->body)) all = b;
            gave[i] = b; bodies[i] = arm->body;
            g->env = save; solve(g);
        }
        over = e->cond ? e->cond : e->lhs; if (own_ && over->starred) out_of_box(g, over);  /* `match *b { P { a, .. } => .. }` */
        if (!want && all) all = level(g, bodies, gave, e->arm_count, all);
        return all ? all : open(g, NULL);
    }
    case EXPR_FOR: {
        if (e->for_iter->kind == EXPR_METHOD_CALL && eq(name_of(e->for_iter), "iter_mut")) e->for_iter->in_loop = true;
        a = infer(g, e->for_iter, NULL); T *t = plain(a); Found f;
        if (cased(g, e->for_iter)) { e->for_iter = method_expr(g, e->for_iter, "chars", NULL, e->for_iter->span); t = plain(a = infer(g, e->for_iter, NULL)); }
        if (boxed_iterator(g, a)) t = plain(a = infer(g, e->for_iter = dealt(g, e->for_iter, e->for_iter, box_of(a)), NULL));
        if (box_of(t)) t = plain(a = through_boxes(g, &e->for_iter, a));
        if (is(t, "Map") && t->arg_count > 1 && resolve(a)->kind == TY_REF && resolve(a)->is_mut && !(e->for_iter->kind == EXPR_METHOD_CALL && eq(name_of(e->for_iter), "iter_mut"))) {  /* `for (k, v) in &mut m` */
            Expr *on = e->for_iter; if (on->kind == EXPR_UNARY && on->op == TOK_AMP) on = operand(on);
            if (on->kind == EXPR_UNARY && on->op == TOK_STAR && plain(operand(on)->known) == t) on = operand(on);
            e->for_iter = method_expr(g, on, "iter_mut", NULL, on->span); e->for_iter->in_loop = true; t = plain(a = infer(g, e->for_iter, NULL));
        }
        if (!is_open(t) && !element(t) && !native(t) && !is(t, "Range") && !is(t, "Map")) {
            T *lent = resolve(a); const char *by = lent->kind == TY_REF ? lent->is_mut ? "iter_mut" : "iter" : "into_iter";
            if (type_item(g, t) && in_library(g, type_item(g, t)) && find_method(g, t, by, NULL, &f)) {  /* `for x in &map` */
                Expr *it = method_expr(g, e->for_iter, by, NULL, e->for_iter->span); e->for_iter = it;
                a = infer(g, it, NULL); t = plain(a);
            } else if (find_method(g, t, "into_iter", named(g, "IntoIterator", 0, NULL, NULL), &f)) {
                Expr *it = method_expr(g, e->for_iter, "into_iter", NULL, e->for_iter->span); e->for_iter = it;
                a = infer(g, it, NULL); t = plain(a);
            }
            if (element(t)) goto over_list;
            if (find_method(g, t, "next", named(g, "Iterator", 0, NULL, NULL), &f)) { loop_by_next(g, e); return infer_any(g, e, want); }
            if (type_item(g, t)) error(g, e->for_iter->span, "CL3003", fmt(g, "`%s` does not implement `Iterator`", shown(g, t)), NULL);
        }
    over_list:;
        Env *save = g->env; T *one = open(g, NULL), *r = resolve(a);
        if (e->for_iter->kind == EXPR_RANGE) one = plain(e->for_iter->lhs->known);
        else if (is(t, "Map") && t->arg_count > 1) { Env *by = e->for_iter->kind == EXPR_IDENT && e->for_iter->path_len < 2 ? variable(g, name_of(e->for_iter)) : NULL; bool seen = r->kind == TY_REF || (by && by->plain);
            bool each = r->kind == TY_REF && r->is_mut && e->for_iter->kind == EXPR_METHOD_CALL && eq(name_of(e->for_iter), "iter_mut");
            if (r->kind == TY_REF && !r->is_mut && !is_open(t)) e->by_ref = true;  /* a `&` to each key and value, and no copies */
            one = type(g, TY_TUPLE, NULL, NULL); for (int i = 0; i < 2; ++i) { T *of = t->args[i]; bool lent = each || (seen && !is_open(resolve(of)) && resolve(of)->kind != TY_REF && (type_item(g, of) || (e->by_ref && r->kind == TY_REF && !r->is_mut))); ADD(one->args, one->arg_count, lent ? ref(g, of, i && r->kind == TY_REF && r->is_mut) : of); } }
        else if (element(t)) one = r->kind == TY_REF && resolve(element(t))->kind != TY_REF ? ref(g, element(t), r->is_mut) : element(t);
        Expr *body = e->then_branch ? e->then_branch : e->tail_expr; Stmt *first = body && body->stmt_count ? body->stmts[0] : NULL;
        if (r->kind == TY_REF && element(t) && resolve(element(t))->kind == TY_REF && first && first->let_pat && first->let_pat->kind == PAT_REF && first->let_init && first->let_init->kind == EXPR_IDENT && eq(name_of(first->let_init), e->for_var)) one = ref(g, one, r->is_mut);  /* `for &x in &list` of a list of references */
        let_name(g, e->for_var, one);
        if (e->invariant_expr) infer(g, e->invariant_expr, NULL);
        struct Leaves in = {e, NULL, g->leaves}; g->leaves = &in;
        infer(g, e->then_branch ? e->then_branch : e->tail_expr, NULL); g->env = save; g->leaves = in.up;
        return unit(g);
    }
    case EXPR_WHILE: case EXPR_LOOP: return looped(g, e, want);
    case EXPR_RANGE: {
        T *i = open(g, INT);
        if (e->lhs) { i = infer(g, e->lhs, NULL); } if (e->rhs) { b = infer(g, e->rhs, NULL); meet(g, plain(b), plain(i)); }
        return named(g, "Range", 0, NULL, NULL);
    }
    case EXPR_BREAK: return broken(g, e);
    case EXPR_RETURN: case EXPR_CONTINUE:
        if (operand(e)) give(g, operand(e), g->ret);
        return open(g, NULL);
    case EXPR_TRY: {
        a = infer(g, operand(e), NULL); T *in = plain(a), *t = open(g, NULL);
        if (is_open(in) && in) { T *ret = resolve(g->ret); T *w = ret && is(ret, "Option") ? named(g, "Option", 1, t, NULL) : result_of(g, t, open(g, NULL)); later(g, (Wait){.what = WAIT_TRY, .of = a, .result = t, .e = e, .at = e->span, .env = g->env, .ret = g->ret, .frame = g->frame}); (void)w; return t; }
        if (in && in->arg_count && (is(in, "Option") || is(in, "Result"))) t = in->args[0];
        if (!try_ready(g, e, a, t)) later(g, (Wait){.what = WAIT_TRY, .of = a, .result = t, .e = e, .at = e->span, .env = g->env, .ret = g->ret, .frame = g->frame});
        return t;
    }
    case EXPR_CLOSURE: return e->task ? task_body(g, e, want) : closure(g, e, want);
    default: return open(g, NULL);
    }
}
static T *infer(G *g, Expr *e, T *want) {
    if (!e) return unit(g);
    if (e->known) return e->known;
    apart(g, e); later_(g, e, want);
    if (want && (e->kind == EXPR_METHOD_CALL || e->kind == EXPR_IDENT) && kept_iterator(g, want) && g->fn && !in_library(g, g->fn)) { by_steps(g, e); if (e->known) return e->known; }
    Span at = e->span;
    T *t = infer_any(g, e, want);
    if (!t) t = open(g, NULL);
    if (clack_watch) clack_watch->type(at, t, NULL);
    return e->known = t;
}
static bool wait_over(G *g, Wait *w) {
    T *of = resolve(w->of);
    if (w->what == WAIT_BOUND) return oblige(g, eq(w->trait->name, "Serialize") ? plain(of) : of, w->trait, w->at, w->who);
    if (w->what == WAIT_ASSOC) { T *t = assoc(g, of, w->name, w->trait, w->at); if (t) try_unify(g, w->result, t); return t != NULL; }
    if (is_open(plain(of)) && !(plain(of) && plain(of)->name)) return false;
    if (w->what == WAIT_METHOD) {
        Env *env = g->env; T *ret = g->ret; Kept *frame = g->frame; g->env = w->env; g->ret = w->ret; g->frame = w->frame;
        bool done; T *t = method_on(g, w->e, of, eq(name_of(w->e), "into") && !w->trait ? w->result : w->trait, &done);
        g->env = env; g->ret = ret; g->frame = frame;
        if (done) meet(g, t, w->result);
        return done;
    }
    if (w->what == WAIT_COLLECT) {
        if (w->e->kind != EXPR_METHOD_CALL || !eq(name_of(w->e), "collect") || w->e->targ_count) return true;
        Env *env = g->env; T *ret = g->ret, *made = NULL; Kept *frame = g->frame; g->env = w->env; g->ret = w->ret; g->frame = w->frame;
        if (!gathered(g, w->e, NULL, w->trait, of, &made)) { collected(g, w->e, w->trait, of); ADD(w->e->targs, w->e->targ_count, of); ADD(g->late, g->late_count, &w->e->targs[0]); }
        g->env = env; g->ret = ret; g->frame = frame; return true;
    }
    if (w->what == WAIT_PUT) { put_into(g, of, w->trait, w->e); return true; }
    if (w->what == WAIT_FIELD) { T *t = field_of(g, base_through_boxes(g, w->e, of), w->name); if (t) meet(g, t, w->result); return true; }
    if (w->what == WAIT_INDEX) { T *in = through_boxes(g, &w->e->lhs, of), *t = element(plain(in)); if (!t) t = is(plain(in), "Map") && plain(in)->arg_count > 1 ? plain(in)->args[1] : indexed(g, w->e, in); if (t) meet(g, t, w->result); return true; }
    if (w->what == WAIT_TASK && eq(w->name, "__await") && future_gives(g, of, w->at)) { T *known = w->e->known, *t = awaits(g, w->e); w->e->known = known; meet(g, t, w->result); return true; }
    if (w->what == WAIT_TASK) { T *t = task_gives(g, w->name, of); if (t) meet(g, t, w->result); return true; }
    T *in = plain(of);
    if (in->arg_count && (is(in, "Option") || is(in, "Result"))) meet(g, in->args[0], w->result);
    Env *env = g->env; T *ret = g->ret; Kept *frame = g->frame; g->env = w->env; g->ret = w->ret; g->frame = w->frame;  /* of the body it stands in */
    bool done = try_ready(g, w->e, of, w->result);
    g->env = env; g->ret = ret; g->frame = frame; return done;
}
static void solve(G *g) {
    static _Thread_local int busy;
    if (busy > 8 || !g->waits) return;
    ++busy;
    for (bool some = true; some;) {
        some = false;
        Wait *all = g->waits, *left = NULL, **end = &left; g->waits = NULL;
        for (Wait *w = all, *next; w; w = next) {
            next = w->next; w->next = NULL;
            if (wait_over(g, w)) some = true; else { *end = w; end = &w->next; }
        }
        *end = g->waits; g->waits = left;
    }
    --busy;
}

/* ---- copies ---- */
static Expr *copy_expr(G *g, Expr *e, const Sub *s, bool free_);
static Pattern *copy_pattern(G *g, Pattern *p, const Sub *s);
static Stmt *copy_stmt(G *g, Stmt *s, const Sub *u, bool free_) {
    if (!s) return NULL;
    Stmt *n = NEW(Stmt); *n = *s;
    n->let_pat = copy_pattern(g, s->let_pat, u); n->let_type = inst(g, s->let_type, u); n->let_init = copy_expr(g, s->let_init, u, free_); n->expr = copy_expr(g, s->expr, u, free_);
    return n;
}
static Pattern *copy_pattern(G *g, Pattern *p, const Sub *s) {
    if (!p) return NULL;
    Pattern *n = NEW(Pattern); *n = *p;
    n->subpats = p->sub_count ? arena_alloc(g->a, sizeof(Pattern *) * (size_t)p->sub_count) : NULL;
    for (int i = 0; i < p->sub_count; ++i) n->subpats[i] = copy_pattern(g, p->subpats[i], s);
    n->value = copy_expr(g, p->value, s, false); n->value_end = copy_expr(g, p->value_end, s, false);
    return n;
}
static Expr **copy_list(G *g, Expr **v, int n, const Sub *s, bool free_) {
    Expr **r = n ? arena_alloc(g->a, sizeof(Expr *) * (size_t)n) : NULL;
    for (int i = 0; i < n; ++i) r[i] = copy_expr(g, v[i], s, free_);
    return r;
}
/* The body of a task in a copy is a function of its own, too. */
static Item *task_copy(G *g, const Item *from, Expr *body, const Sub *s) {
    Item *it = NEW(Item); *it = *from;
    it->name = it->source_name = unique(g, NULL, fmt(g, "%s_%d", from->name, ++g->serial));
    it->params = NULL; it->param_count = 0; it->ret_type = inst(g, from->ret_type, s); it->body = body;
    return it;
}
/* `free_`: `self` has become a parameter like any other, with a name of its own. */
static Expr *copy_expr(G *g, Expr *e, const Sub *s, bool free_) {
    if (!e) return NULL;
    Expr *n = NEW(Expr); *n = *e;
    n->full = n->known = NULL; n->site = NULL; if (e->kind == EXPR_CLOSURE || e->kind == EXPR_BLOCK || e->kind == EXPR_CALL || e->kind == EXPR_METHOD_CALL) n->origin = e;
    if (e->kind == EXPR_IDENT && e->path_len < 2) for (const Sub *u = s; u; u = u->up) for (int i = 0; i < u->count; ++i) if (eq(u->names[i], name_of(e)) && is_length(resolve(u->types[i]))) {
        *n = (Expr){.kind = EXPR_INT, .span = e->span, .int_val = atoll(resolve(u->types[i])->name), .num_suffix = "usize"}; return n;
    }
    if (free_ && e->kind == EXPR_IDENT && e->path_len < 2 && eq(name_of(e), "self")) { n->str_val = "self__v"; n->path_len = 0; n->path_segs = NULL; }
    Expr **parts[] = {&n->lhs, &n->rhs, &n->callee, &n->tail_expr, &n->cond, &n->then_branch, &n->else_branch, &n->invariant_expr, &n->for_iter};
    Expr *was[9]; for (int i = 0; i < 9; ++i) was[i] = *parts[i];
    for (int i = 0; i < 9; ++i) {
        for (int k = 0; k < i; ++k) if (was[i] && was[k] == was[i]) *parts[i] = *parts[k];
        if (*parts[i] == was[i]) *parts[i] = copy_expr(g, was[i], s, free_);
    }
    n->args = copy_list(g, e->args, e->arg_count, s, free_);
    if (e->path_len) { n->path_segs = arena_alloc(g->a, sizeof(char *) * (size_t)e->path_len); memcpy(n->path_segs, e->path_segs, sizeof(char *) * (size_t)e->path_len); }
    if (e->field_count) { n->fields = arena_alloc(g->a, sizeof(FieldInit) * (size_t)e->field_count); for (int i = 0; i < e->field_count; ++i) { n->fields[i] = e->fields[i]; n->fields[i].value = copy_expr(g, e->fields[i].value, s, free_); } }
    if (e->stmt_count) { n->stmts = arena_alloc(g->a, sizeof(Stmt *) * (size_t)e->stmt_count); for (int i = 0; i < e->stmt_count; ++i) n->stmts[i] = copy_stmt(g, e->stmts[i], s, free_); }
    if (e->arm_count) n->arms = arena_alloc(g->a, sizeof(MatchArm) * (size_t)e->arm_count);
    for (int i = 0; i < e->arm_count; ++i) n->arms[i] = (MatchArm){copy_pattern(g, e->arms[i].pat, s), copy_expr(g, e->arms[i].guard, s, free_), copy_expr(g, e->arms[i].body, s, free_), e->arms[i].span, e->arms[i].check_only};
    n->cast_type = inst(g, e->cast_type, s); n->closure_ret = inst(g, e->closure_ret, s);
    if (e->closure_param_count) { n->closure_params = arena_alloc(g->a, sizeof(Param) * (size_t)e->closure_param_count); for (int i = 0; i < e->closure_param_count; ++i) { n->closure_params[i] = e->closure_params[i]; n->closure_params[i].type = inst(g, e->closure_params[i].type, s); } }
    if (e->on_trait) n->on_trait = inst(g, e->on_trait, s);
    if (e->on_type) { n->on_type = inst(g, e->on_type, s); if (e->on_type->of_trait && e->on_type->kind != TY_ASSOC) { T *t = NEW(T); *t = *resolve(n->on_type); t->of_trait = inst(g, e->on_type->of_trait, s); n->on_type = t; } }
    if (e->targ_count) { n->targs = arena_alloc(g->a, sizeof(T *) * (size_t)e->targ_count); for (int i = 0; i < e->targ_count; ++i) n->targs[i] = inst(g, e->targs[i], s); }
    if (e->task) n->task = task_copy(g, e->task, n->rhs, s);
    return n;
}
/* With numbers of no other type as the language takes them. */
static T *settled(G *g, T *t) {
    t = resolve(t);
    if (!t) return NULL;
    if (t->kind == TY_INFER) return t->name == INT ? named(g, "i64", 0, NULL, NULL) : t->name == FLOAT ? named(g, "f64", 0, NULL, NULL) : t;
    t = shared_as(g, t);
    if (!t->inner && !t->arg_count) return t;
    T *r = NEW(T); *r = *t; r->inner = settled(g, t->inner);
    r->args = t->arg_count ? arena_alloc(g->a, sizeof(T *) * (size_t)t->arg_count) : NULL;
    for (int i = 0; i < t->arg_count; ++i) r->args[i] = settled(g, t->args[i]);
    return r;
}
static bool open_part(T *t) {
    t = resolve(t);
    if (!t) return false;
    if (t->kind == TY_INFER || open_part(t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (open_part(t->args[i])) return true;
    return false;
}
static bool holds_ref(T *t) {
    t = resolve(t);
    if (!t) return false;
    if (t->kind == TY_REF || holds_ref(t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (holds_ref(t->args[i])) return true;
    return false;
}
/* A `&mut` that goes into a list with a type that is written is lent; into one without, it is moved. */
static bool holds_fn(T *t) {
    t = resolve(t);
    if (!t || t->kind == TY_FN || t->kind == TY_FNITEM || t->kind == TY_DYN) return t != NULL;
    if (holds_fn(t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (holds_fn(t->args[i])) return true;
    return false;
}
/* Whether a number in there is of a type that a number is not of by itself. */
/* `let s = std::encoding::hex::decode(..)`: a Result of Clack's own library is also lent as what is in it, `&Vec<u8>`, as long as
 * nobody wrote down that it is a Result. */
static bool gives_library_value(G *g, Expr *e) {
    Expr *f = e && e->kind == EXPR_CALL ? callee(e) : NULL; char *path = NULL;
    if (!f || f->path_len < 2 || (e->site && e->site->what == DO_CALL)) return false;
    for (int i = 0; i < f->path_len; ++i) path = path ? fmt(g, "%s::%s", path, f->path_segs[i]) : f->path_segs[i];
    const char *of = clack_library_type(path); return of && (!strncmp(of, "Option<", 7) || !strncmp(of, "Result<", 7));
}
static bool holds_said_number(T *t) {
    t = resolve(t);
    if (!t || t->kind == TY_FN || t->kind == TY_FNITEM || t->kind == TY_DYN) return false;
    if (number(t)) return !is(t, "i64") && !is(t, "f64");
    if (holds_said_number(t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (holds_said_number(t->args[i])) return true;
    return false;
}
static bool holds_mut(T *t) {
    t = resolve(t);
    if (!t) return false;
    if ((t->kind == TY_REF && t->is_mut) || holds_mut(t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (holds_mut(t->args[i])) return true;
    return false;
}
static bool only_checked(G *g, T *t) {
    t = resolve(t);
    if (!t) return false;
    if (stand_in(g, t) || (is_length(t) && strchr(t->name, '_')) || (t->kind == TY_FNITEM && t->item->check_only) || only_checked(g, t->inner)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (only_checked(g, t->args[i])) return true;
    return false;
}
static int depth(T *t) { int most = 0; t = resolve(t); if (!t) return 0; if (t->inner) most = depth(t->inner); for (int i = 0; i < t->arg_count; ++i) { int d = depth(t->args[i]); if (d > most) most = d; } return most + 1; }
static void show_as(G *g, const char *name, const char *text_) { if (eq(name, text_)) return; Name *n = NEW(Name); *n = (Name){name, text_, shown_names}; shown_names = n; }
/* A name that nothing else has: of the functions of `owner`, or of all where there is none. */
static char *unique(G *g, const char *owner, const char *name) {
    char *key = fmt(g, "%s::%s", owner ? owner : "", name), *n = (char *)name;
    for (int i = 2; get(g, &g->names, key); ++i) { n = fmt(g, "%s_%d", name, i); key = fmt(g, "%s::%s", owner ? owner : "", n); }
    *slot(g, &g->names, key, true) = n;
    return n;
}
static T *conc(G *g, T *t);
/* A type of the library is compiled once something of the program has it, and then what it is made of, too. */
static void want_type(G *g, Item *it) {
    if (it->wanted) return;
    it->wanted = true;
    for (int i = 0; i < it->field_count; ++i) conc(g, it->fields[i].type);
    for (int i = 0; i < it->variant_count; ++i) {
        for (int k = 0; k < it->variants[i].tuple_count; ++k) conc(g, it->variants[i].tuple_types[k]);
        for (int k = 0; k < it->variants[i].struct_field_count; ++k) conc(g, it->variants[i].struct_fields[k].type);
    }
}
static Item *type_copy(G *g, T *t) {
    Item *it = type_item(g, t);
    if (it && !it->generic_count && in_library(g, it)) want_type(g, it);
    if (!it || !it->generic_count) return it;
    StrBuf b = {0}; key_of(g, &b, t); char *key = arena_strndup(g->a, b.data, b.len); sb_free(&b);
    Item *n = get(g, &g->made, key);
    if (n) return n;
    n = NEW(Item); *n = *it; *slot(g, &g->made, key, true) = n;
    n->name = unique(g, "type", flat(g, t)); show_as(g, n->name, shown(g, t));
    n->generics = NULL; n->generic_count = n->bound_count = 0; n->found_out = true;
    n->check_only = only_checked(g, t); n->target_ref = t;
    if (depth(t) > 40) { error(g, it->span, "CL3010", "a type that holds itself with ever larger types in it", shown(g, it->generic_count ? named(g, it->name, 0, NULL, NULL) : t)); return n; }
    Sub *s = type_sub(g, it, t);
    for (int i = 0; i < it->generic_count; ++i) if (it->is_copy && implements(g, s->types[i], named(g, "Copy", 0, NULL, NULL), NULL, NULL) != YES) n->is_copy = false;
    if (it->kind == ITEM_STRUCT) ADD(g->structs, g->struct_count, n); else ADD(g->enums, g->enum_count, n);
    n->fields = it->field_count ? arena_alloc(g->a, sizeof(StructField) * (size_t)it->field_count) : NULL;
    for (int i = 0; i < it->field_count; ++i) { n->fields[i] = it->fields[i]; n->fields[i].type = conc(g, inst(g, it->fields[i].type, s)); }
    n->variants = it->variant_count ? arena_alloc(g->a, sizeof(EnumVariant) * (size_t)it->variant_count) : NULL;
    for (int i = 0; i < it->variant_count; ++i) {
        EnumVariant *v = &n->variants[i]; *v = it->variants[i];
        v->tuple_types = v->tuple_count ? arena_alloc(g->a, sizeof(T *) * (size_t)v->tuple_count) : NULL;
        for (int k = 0; k < v->tuple_count; ++k) v->tuple_types[k] = conc(g, inst(g, it->variants[i].tuple_types[k], s));
        v->struct_fields = v->struct_field_count ? arena_alloc(g->a, sizeof(StructField) * (size_t)v->struct_field_count) : NULL;
        for (int k = 0; k < v->struct_field_count; ++k) { v->struct_fields[k] = it->variants[i].struct_fields[k]; v->struct_fields[k].type = conc(g, inst(g, v->struct_fields[k].type, s)); }
    }
    return n;
}
static Item *dyn_item(G *g, Dyn *d, int way) {
    if (d->item[way]) return d->item[way];
    static const char *const how[] = {"box_", "ref_", "refmut_", "one_"};
    static const char *const as[] = {"Box<%s>", "&%s", "&mut %s", "%s"};
    Item *it = d->item[way] = NEW(Item);
    it->kind = ITEM_ENUM; it->is_pub = it->found_out = true; it->span = d->type->span; it->is_copy = way & 1; it->boxed_dyn = !way;
    it->name = unique(g, "type", fmt(g, "%s%s", how[way], flat(g, d->type)));
    it->source_name = fmt(g, as[way], shown(g, d->type)); show_as(g, it->name, it->source_name);
    *slot(g, &g->types, it->name, true) = it;
    ADD(g->enums, g->enum_count, it);
    return it;
}
/* The type as the later stages know it. */
/* Whether there is a `&` among the arguments of this type, and each one is a `&'static`: 1; 0 where one is not, or a closure or a `dyn` may have one; -1 without any. */
static int lasting(G *g, T *t) {
    t = resolve(t);
    if (!t) return -1;
    if (t->kind == TY_DYN || t->kind == TY_FN || t->kind == TY_INFER || (t->kind == TY_REF && !t->lasts) || kept_of(g, t)) return 0;
    int all = t->kind == TY_REF ? 1 : -1, one = t->inner ? lasting(g, t->inner) : -1;
    if (!one) return 0;
    if (one > 0) all = 1;
    for (int i = 0; i < t->arg_count; ++i) { if (!(one = lasting(g, t->args[i]))) return 0; if (one > 0) all = 1; }
    return all;
}
/* Whether what is written in this type itself has a `&` that need not last: `struct G<'a, T> { a: &'a str, t: T }`. */
static bool own_ref(G *g, T *t, int deep);
static bool own_refs(G *g, Item *it, int deep) {
    if (!it) return false;
    if (deep > 6) return true;
    for (int i = 0; i < it->field_count; ++i) if (own_ref(g, it->fields[i].type, deep)) return true;
    for (int i = 0; i < it->variant_count; ++i) {
        for (int k = 0; k < it->variants[i].tuple_count; ++k) if (own_ref(g, it->variants[i].tuple_types[k], deep)) return true;
        for (int k = 0; k < it->variants[i].struct_field_count; ++k) if (own_ref(g, it->variants[i].struct_fields[k].type, deep)) return true;
    }
    return false;
}
static bool own_ref(G *g, T *t, int deep) {
    t = resolve(t);
    if (!t) return false;
    if (t->kind == TY_DYN || t->kind == TY_FN || (t->kind == TY_REF && !t->lasts) || own_ref(g, t->inner, deep)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (own_ref(g, t->args[i], deep)) return true;
    return t->kind == TY_NAMED && own_refs(g, type_item(g, t), deep + 1);
}
static T *conc(G *g, T *t) {
    t = resolve(t);
    if (!t) return NULL;
    if (t->kind == TY_INFER) return t->name && *t->name == '{' ? settled(g, t) : type(g, TY_INFER, "_", NULL);
    if (t->kind == TY_FNITEM) return named(g, "u8", 0, NULL, NULL);  /* which function it is, the type says; the value says nothing */
    T *in = t->kind == TY_REF ? resolve(t->inner) : box_of(t);
    if (in && in->kind == TY_DYN) { T *r = named(g, dyn_item(g, dyn_of(g, in), t->kind != TY_REF ? 0 : t->is_mut ? 2 : 1)->name, 0, NULL, NULL); r->span = t->span; return r; }
    if (pointer(t)) return named(g, dyn_item(g, dyn_of(g, t), 3)->name, 0, NULL, NULL);
    if (t->kind == TY_DYN) { error(g, t->span, "CL3003", "a `dyn` has no size of its own: put it in a `Box`, or behind a `&`", shown(g, t)); return named(g, "u8", 0, NULL, NULL); }
    if (t->kind == TY_IMPL) { error(g, t->span, "CL3003", "`impl Trait` stands for the type of an argument, or for all that a function returns; write the type here", shown(g, t)); return named(g, "u8", 0, NULL, NULL); }
    if (textual(g, t)) { T *r = named(g, "String", 0, NULL, NULL); r->span = t->span; return r; }
    if (t->kind == TY_REF && !t->is_mut && (textual(g, in) || is(in, "String"))) { T *r = ref(g, named(g, "str", 0, NULL, NULL), false); r->span = t->span; return r; }
    t = shared_as(g, t);
    Item *it = type_item(g, t);
    if (it) {
        t = settled(g, t);
        T *r = NEW(T); *r = *t; r->args = NULL; r->arg_count = 0; r->name = type_copy(g, t)->name;
        r->holds_lasting = lasting(g, t) == 1 && !own_refs(g, it, 0);
        return r;
    }
    if (!t->inner && !t->arg_count) return t;
    if (t->kind == TY_ARRAY && t->arg_count) {
        T *n = resolve(t->args[0]);
        if (!is_length(n)) error(g, t->span, "CL3003", "it is not known here how long this array is", "Write its type out: `let x: [T; 3] = ..`.");
        T *r = NEW(T); *r = *t; r->args = NULL; r->arg_count = 0; r->inner = conc(g, t->inner); r->array_len = is_length(n) ? atoll(n->name) : 0; return r;
    }
    T *r = NEW(T); *r = *t; r->inner = conc(g, t->inner);
    r->args = t->arg_count ? arena_alloc(g->a, sizeof(T *) * (size_t)t->arg_count) : NULL;
    for (int i = 0; i < t->arg_count; ++i) r->args[i] = conc(g, t->args[i]);
    return r;
}
static bool nominal(G *g, T *t) { t = resolve(t); return (type_item(g, t) && !textual(g, t)) || (t && t->kind == TY_DYN); }
static Item *owner_impl(G *g, const char *type_name) {
    Item **at = (Item **)slot(g, &g->owners, type_name, true);
    if (!*at) { Item *it = NEW(Item); it->kind = ITEM_IMPL; it->target_type = it->name = (char *)type_name; *at = it; ADD(g->own, g->own_count, it); }
    return *at;
}
static void work(G *g, Item *fn, T *self) {
    Work *w = NEW(Work); *w = (Work){.fn = fn, .self = self, .from = g->doing};
    if (g->last) g->last->next = w; else g->first = w;
    g->last = w;
}
/* The parameters of a function that are no `&` where it is written, whatever their type becomes. */
static uint64_t written_whole(const Item *f) {
    uint64_t of = 0;
    for (int i = 0; i < f->param_count && i < 64; ++i) if (f->params[i].is_self ? !f->params[i].self_ref : f->params[i].type && f->params[i].type->kind != TY_REF) of |= (uint64_t)1 << i;
    return of;
}
/* `Option<T>` of a `T` of the function: Rust has no lifetime of an argument in there, so `q.pop_front()` of a queue of `&N` does not lend the queue. */
static bool only_params(const T *t) {
    if (!t) return false;
    if (t->kind == TY_PARAM) return true;
    bool known = t->kind == TY_TUPLE || (t->kind == TY_NAMED && (eq(t->name, "Option") || eq(t->name, "Result") || eq(t->name, "Vec"))); if (!known || !t->arg_count) return false;
    for (int i = 0; i < t->arg_count; ++i) if (!only_params(t->args[i]) && !(t->args[i]->kind == TY_NAMED && !t->args[i]->arg_count && (number(t->args[i]) || is(t->args[i], "bool") || is(t->args[i], "String")))) return false;
    return true;
}
/* The copy of `like` for these types. */
static Item *fn_copy(G *g, Item *like, Sub *s, T *self, bool no_body, const char *trait, Span at) {
    StrBuf b = {0}; sb_printf(&b, "%p", (void *)like); bool checked = false;
    if (self) {
        self = settled(g, self); T *like_ = like->of_impl && like->of_impl->target_ref ? resolve(like->of_impl->target_ref) : NULL;
        for (int i = 0; like_ && like_->kind == TY_NAMED && self->kind == TY_NAMED && i < like_->arg_count && i < self->arg_count; ++i)
            if (resolve(like_->args[i])->kind == TY_PARAM && self->args[i]->kind == TY_REF) { T *own = NEW(T); *own = *self->args[i]; own->stands = true; self->args[i] = own; }
        sb_push_str(&b, self->kind == TY_REF && is(plain(self), "str") ? "@str " : "@"); key_of(g, &b, self); checked |= only_checked(g, self);
    }
    Sub *top = NULL, **up = &top;
    for (const Sub *u = s; u; u = u->up) {
        Sub *n = NEW(Sub); *n = *u; *up = n; up = (Sub **)&n->up; if (self) n->self = self;
        n->types = u->count ? arena_alloc(g->a, sizeof(T *) * (size_t)u->count) : NULL;
        for (int i = 0; i < u->count; ++i) {
            n->types[i] = settled(g, u->types[i]); if (n->types[i] && n->types[i]->kind == TY_REF) { if (n->types[i] == u->types[i]) { T *own = NEW(T); *own = *n->types[i]; n->types[i] = own; } n->types[i]->stands = true; }
            if (open_part(n->types[i])) {
                error(g, at, "CL3003", fmt(g, "it is not known here what `%s` of `%s` stands for", u->names[i], source(like)), "Write it out: `f::<T>(..)`, or `let x: T = ..`.");
                sb_free(&b); return NULL;
            }
            if (depth(n->types[i]) > 40) { error(g, at, "CL3099", "a function that calls itself with ever larger types", source(like)); sb_free(&b); return NULL; }
            sb_push_str(&b, is(n->types[i], "str") ? ";str " : ";"); key_of(g, &b, n->types[i]); checked |= only_checked(g, n->types[i]);
        }
    }
    char *key = arena_strndup(g->a, b.data, b.len); sb_free(&b);
    Item *n = get(g, &g->made, key);
    if (n) return n;
    /* Each closure is a type of its own, so `fn f(w: impl Fn()) { f(|| w()) }` never comes to its end, and no type in it gets large. */
    int same_ = 0; for (Work *w = g->doing; w; w = w->from) same_ += w->like == like;
    if (same_ > 64 || (same_ > 8 && ++g->nested > 2000)) { error(g, at, "CL3099", "a function that calls itself with a new type each time", fmt(g, "There is no end to the copies of `%s`. Take a `&dyn Fn()`, or another type that stays the same.", source(like))); return NULL; }
    if (!top) { top = NEW(Sub); top->self = self; }
    n = NEW(Item); *n = *like; *slot(g, &g->made, key, true) = n;
    bool method = self && nominal(g, self) && !in_box(like);
    const char *owner = method ? conc(g, self)->name : NULL; char *name = (char *)source(like), *say = name;
    if (self && !method) { name = fmt(g, "%s__%s", name, flat(g, self)); say = fmt(g, "<%s>::%s", shown(g, self), say); }
    for (int i = 0; i < like->generic_count; ++i) name = fmt(g, "%s%s%s", name, i ? "_" : "__", flat(g, top->types[i]));
    if (method && trait && get(g, &g->names, fmt(g, "%s::%s", owner, name))) name = fmt(g, "%s__%s", name, trait);
    n->name = n->c_name = unique(g, owner, name); n->source_name = (char *)source(like); show_as(g, n->name, say);
    n->trait_ref = NULL; n->of_impl = NULL; n->self_in_box = false; n->target_ref = self; n->generics = NULL; n->generic_count = n->bound_count = 0; n->is_method = method; n->check_only = checked;
    n->is_no_mangle = n->is_test = n->is_bench = false; n->for_types = true;
    n->params = like->param_count ? arena_alloc(g->a, sizeof(Param) * (size_t)like->param_count) : NULL;
    for (int i = 0; i < like->param_count; ++i) {
        Param *p = &n->params[i]; *p = like->params[i]; p->type = inst(g, p->type, top);
        if (p->is_self && !method) {
            if (!p->type) p->type = p->self_ref ? ref(g, self, p->self_mut) : self;
            p->is_self = false; p->name = "self__v"; if (p->self_ref) p->is_mut = false;
            p->self_ref = p->self_mut = false;
        }
    }
    n->ret_type = inst(g, like->ret_type, top); n->gives_inner = only_params(like->ret_type); n->given_whole = written_whole(like); n->gives_out = NULL;
    for (int i = 0; i < like->bound_count; ++i) for (int k = 0; k < like->bounds[i].trait->arg_count; ++k) {
        T *bind = like->bounds[i].trait->args[k], *is = bind->kind == TY_BIND ? resolve(bind->inner) : NULL;
        if (is && is->kind == TY_PARAM && (is = resolve(inst(g, is, top))) && is->kind == TY_REF) n->gives_out = is;
    }
    n->requires_clauses = copy_list(g, like->requires_clauses, like->requires_count, top, self && !method);
    n->ensures_clauses = copy_list(g, like->ensures_clauses, like->ensures_count, top, self && !method);
    if (no_body || !like->body) {  /* a stand-in for whatever a type does */
        Expr *stop = node(g, EXPR_MACRO_CALL, like->span); stop->method_name = stop->str_val = "unreachable"; stop->op = TOK_LPAREN;
        n->body = node(g, EXPR_BLOCK, like->span); n->body->tail_expr = stop; n->requires_count = n->ensures_count = 0;
        n->is_total = n->is_pure = n->is_never_panics = false; n->is_unconfined = true;
    } else n->body = copy_expr(g, like->body, top, self && !method);
    if (method) { Item *im = owner_impl(g, owner); ADD(im->methods, im->method_count, n); }
    ADD(g->fns, g->fn_count, n);
    work(g, n, self); g->last->like = like; g->last->by = top;
    return n;
}
static Item *dyn_fn(G *g, T *of, int way, Item *like, T *trait) {
    Dyn *d = dyn_of(g, of); 
    for (DynFn *f = g->dyn_fns; f; f = f->next) if (f->of == d && f->way == way && f->like == like) return f->fn;
    Item *it = dyn_item(g, d, way), *n = NEW(Item); *n = *like;
    Sub *s = trait ? trait_sub(g, trait_named(g, trait->name), of, trait) : NULL;
    n->name = n->c_name = unique(g, it->name, source(like)); n->source_name = (char *)source(like); show_as(g, n->name, n->source_name);
    n->is_method = true; n->check_only = only_checked(g, of);
    if (!like->param_count || !like->params[0].is_self || like->generic_count) error(g, like->span, "CL3003", "this cannot be called on a `dyn`: it has no `self`, or type parameters of its own", n->source_name);
    if (like->param_count && !like->params[0].self_ref && way) error(g, like->span, "CL3003", "a method that takes `self` by value cannot be called on a `&dyn`", n->source_name);
    n->params = like->param_count ? arena_alloc(g->a, sizeof(Param) * (size_t)like->param_count) : NULL;
    for (int i = 0; i < like->param_count; ++i) { n->params[i] = like->params[i]; n->params[i].type = inst(g, like->params[i].type, s); if (i) n->params[i].name = fmt(g, "a%d__", i); }
    if (in_box(like)) { n->params[0].type = NULL; if (way) error(g, like->span, "CL3003", "a method that takes `self` in a `Box` cannot be called on a `&dyn`", n->source_name); }
    n->ret_type = inst(g, like->ret_type, s); n->body = NULL; n->gives_inner = only_params(like->ret_type); n->given_whole = written_whole(like);
    Item *im = owner_impl(g, it->name); ADD(im->methods, im->method_count, n);
    ADD(g->fns, g->fn_count, n);
    DynFn *f = NEW(DynFn), **at = &g->dyn_fns; *f = (DynFn){.of = d, .way = way, .fn = n, .like = like, .trait = trait}; while (*at) at = &(*at)->next; *at = f; g->dyn_new = true;
    return n;
}
/* The function a use of a trait's method means, now that all types are known. `by_nature`: the language does this by itself. */
static Item *meant(G *g, Item *fn, Impl *im, Sub *s, T *self, T *trait, Span at, bool *natural) {
    *natural = false;
    const char *tr = im && im->trait ? im->trait->name : trait ? last(trait->name) : NULL;
    T *of = self ? settled(g, self) : NULL;
    if (trait && !im) {
        if (is_open(of)) { error(g, at, "CL3003", fmt(g, "it is not known here which type's `%s` this is", source(fn)), "Write it out: `T::f(..)`, or `let x: T = ..`."); return NULL; }
        Sub *is = NULL; T *want = settled(g, trait);
        if (implements(g, of, want, &is, &im) != YES) return NULL;  /* has been reported */
        if (!im) { *natural = true; return NULL; }
        Item *own = im->assumed ? NULL : member(im->it, source(fn), ITEM_FN);
        Sub *n = NEW(Sub); *n = *s;
        if (own) { n->names = own->generics; n->up = is; is->self = of; fn = own; }
        s = n;
    }
    if (!im && !s->count && !s->up && !self && !in_library(g, fn)) return fn;
    bool ours = fn->span.file_id != g->library_file;
    if (ours && its_own_copy(g, fn, im, of)) return fn;
    return fn_copy(g, fn, s, of, im && im->assumed, tr, at);
}
static Item *const_copy(G *g, struct Site *s, Span at) {
    T *self = settled(g, s->self); Sub *u = NEW(Sub); *u = *s->sub; u->self = self;
    StrBuf b = {0}; sb_printf(&b, "%p@", (void *)s->fn); key_of(g, &b, self); char *key = arena_strndup(g->a, b.data, b.len); sb_free(&b);
    Item *n = get(g, &g->made, key);
    if (n) return n;
    n = NEW(Item); *n = *s->fn; *slot(g, &g->made, key, true) = n;
    n->name = unique(g, NULL, fmt(g, "%s__%s", flat(g, self), source(s->fn))); n->source_name = n->name; show_as(g, n->name, fmt(g, "%s::%s", shown(g, self), source(s->fn)));
    n->check_only = only_checked(g, self); n->module = NULL;
    n->value_type = inst(g, s->fn->value_type, u); n->init_expr = copy_expr(g, s->fn->init_expr, u, false);
    if (!n->init_expr) {  /* of a stand-in: any value will do */
        T *t = plain(n->value_type), *all = resolve(n->value_type); Expr *e;
        if (t->kind != TY_NAMED || (all->kind == TY_REF && !text(t))) {
            e = n->init_expr = node(g, EXPR_MACRO_CALL, at); e->method_name = e->str_val = "panic"; Expr *say = node(g, EXPR_STR, at); say->str_val = ""; ADD(e->args, e->arg_count, say);
        } else e = n->init_expr = node(g, text(t) ? EXPR_STR : is_float(t->name) ? EXPR_FLOAT : is(t, "bool") ? EXPR_BOOL : EXPR_INT, at); e->str_val = "";
    }
    ADD(g->consts, g->const_count, n);
    T *was = g->self; g->self = self; Env *env = g->env; g->env = NULL;
    give(g, n->init_expr, n->value_type); g->env = env; g->self = was;
    return n;
}

/* ---- closures that are values ---- */
typedef struct Bound_ { const char *name; const struct Bound_ *up; } Bound_;
/* Goes through the body of a closure. First to find what it uses from around it, and how; then, once the body is finished, to put
 * `self.x` where it says `x`. */
typedef struct Body { Kept *k; const Bound_ *in; bool put; Expr *arm; const char *path; } Body;  /* `arm`: of join! or select!, and the part of a name it is at */
static void names(G *g, Body *b, const Pattern *p) {
    if (!p) return;
    if ((p->kind == PAT_IDENT || p->kind == PAT_AT) && p->name) { Bound_ *n = NEW(Bound_); *n = (Bound_){p->name, b->in}; b->in = n; }
    for (int i = 0; i < p->sub_count; ++i) names(g, b, p->subpats[i]);
}
static bool takes(const Pattern *p) {  /* whether something is bound, and so taken out */
    if (!p || p->by_ref) return false;
    if ((p->kind == PAT_IDENT || p->kind == PAT_AT) && p->name && !eq(p->name, "_")) return true;
    for (int i = 0; i < p->sub_count; ++i) if (takes(p->subpats[i])) return true;
    return false;
}
static bool copies(G *g, T *t) { t = resolve(t); if (t && t->kind == TY_INFER && t->name) return true; return t && !is_open(t) && implements(g, t, named(g, "Copy", 0, NULL, NULL), NULL, NULL) == YES; }
static Capture *capture(Kept *k, const char *n) { for (int i = 0; i < k->count; ++i) if (eq(k->all[i].name, n)) return &k->all[i]; return NULL; }
static const char *field_name(const char *n) { return eq(n, "self") ? "self__" : n; }
static Env *outside(Body *b, const char *n) {
    for (const Bound_ *v = b->in; v; v = v->up) if (eq(v->name, n)) return NULL;
    Env *v = b->k->env; while (v && !eq(v->name, n)) v = v->up;
    return v;
}
static void walk(G *g, Body *b, Expr *e, How how, bool bare);
/* `x.a.b` in a closure, of a struct or a tuple that is in the variable itself: only that part is lent to the closure or goes into it. */
typedef struct Used { const char *of, *path, *name; T *type; Expr *e; struct Used *next; } Used;
static T *var_type(G *g, Env *v) { T *t = resolve(v->type); return is_plain(g, v) ? plain(t) : t; }
static bool has_trait(G *g, T *t, const char *trait) { return implements(g, t, named(g, trait, 0, NULL, NULL), NULL, NULL) == YES; }
static bool in_parts(G *g, T *t, const char *field, bool moves, T *of) {
    t = resolve(t); if (!t) return false;
    if (t->kind == TY_TUPLE) return t->arg_count > 0;
    Item *it = t->kind == TY_NAMED && !box_of(t) && !kept_of(g, t) ? type_item(g, t) : NULL; bool there = false;
    if (!it || it->kind != ITEM_STRUCT || in_library(g, it)) return false;
    for (int i = 0; i < it->field_count; ++i) there |= eq(it->fields[i].name, field);
    return there && !(moves && has_trait(g, t, "Drop") && !copies(g, of));
}
static Expr *own_part(G *g, Body *b, Expr *e, const char **of, const char **path, T **type) {
    if (e->kind == EXPR_IDENT) {
        Env *v = e->path_len > 1 || e->names_item ? NULL : outside(b, name_of(e)); if (!v) return NULL;
        *of = name_of(e); *path = ""; *type = var_type(g, v); if (*type && (*type)->kind == TY_REF && (*type)->is_mut && !b->k->e->moves) *type = plain(*type);
        return e;
    }
    Expr *in = e->kind == EXPR_FIELD ? e->lhs ? e->lhs : e->callee : NULL, *p = in ? own_part(g, b, in, of, path, type) : NULL;
    if (!p || p != in || !e->known || !in_parts(g, *type, name_of(e), b->k->e->moves, e->known)) return p;
    *path = fmt(g, "%s.%s", *path, name_of(e)); *type = resolve(e->known); return e;
}
static bool goes_into(const char *path, const char *part) { size_t n = strlen(part); return !strncmp(path, part, n) && (!path[n] || path[n] == '.'); }
static Expr *chain_of(G *g, Expr *e) {
    (void)g; Expr *n = NEW(Expr); *n = *e; if (e->kind != EXPR_FIELD) return n;
    n->lhs = chain_of(g, e->lhs ? e->lhs : e->callee); if (e->callee) n->callee = n->lhs;
    return n;
}
static void met_as(G *g, Body *b, Expr *e, const char *n, T *t, const Used *part, How how, bool bare);
static void met(G *g, Body *b, Expr *e, How how, bool bare) {
    const char *n = name_of(e); Env *v = outside(b, n);
    if (!v || (e->path_len > 1) || e->names_item) return;
    met_as(g, b, e, n, b->put ? NULL : var_type(g, v), NULL, how, bare);
}
static void met_as(G *g, Body *b, Expr *e, const char *n, T *t, const Used *part, How how, bool bare) {
    if (!b->put) {
        Capture *c = capture(b->k, n);
        if (!c) { Capture one = {.name = n, .type = t, .part = part ? part->e : NULL, .of = part ? part->of : NULL}; ADD(b->k->all, b->k->count, one); c = &b->k->all[b->k->count - 1]; }
        if (how == MOVE && t && t->kind == TY_REF && t->is_mut) how = MUT;
        if (how == MOVE && copies(g, t)) how = READ;
        if (how > c->how) c->how = how;
        if (b->arm && t && kept_of(g, t) && !kept_of(g, t)->value) {  /* a closure that is written out there: what it uses */
            Kept *of = kept_of(g, t); Body in = {.k = NEW(Kept), .arm = b->arm}; in.k->env = of->env;
            for (int i = 0; i < of->e->closure_param_count; ++i) names(g, &in, of->e->closure_params[i].pat);
            if (!of->e->moves) walk(g, &in, operand(of->e), MOVE, false);
            return;
        }
        if (b->arm) { ArmUse *u = NEW(ArmUse); *u = (ArmUse){n, b->path ? b->path : "", how, how == READ && !(t && t->kind == TY_REF) && copies(g, t), b->arm->arm_uses}; b->arm->arm_uses = u; }
        return;
    }
    Capture *c = capture(b->k, n);
    if (!c) return;
    Expr *f = node(g, EXPR_FIELD, e->span); f->lhs = name_expr(g, "self", e->span); f->method_name = f->str_val = (char *)field_name(n); f->known = e->known;
    if (c->lent && !bare) { Expr *star = unary(g, TOK_STAR, false, f); star->known = e->known; f = star; }
    T *known = e->known; *e = *f; e->known = known;
}
static void walk(G *g, Body *b, Expr *e, How how, bool bare);
static void walk_text(G *g, Body *b, Expr *e) {  /* `{x}` names a variable, too */
    int at = 0; while (at < e->arg_count && at < 3 && (!e->args[at] || e->args[at]->kind != EXPR_STR)) ++at;
    if (at == e->arg_count || at == 3 || !e->args[at]->str_val) return;
    const char *t = e->args[at]->str_val, *over = t + (e->args[at]->str_len ? e->args[at]->str_len : strlen(t)); StrBuf out = {0}; bool changed = false;
    while (t < over) {
        if (*t != '{' || t[1] == '{') { int n = *t == '{' ? 2 : 1; sb_push_len(&out, t, (size_t)n); t += n; continue; }
        const char *end = memchr(t, '}', (size_t)(over - t)); if (!end) { sb_push_len(&out, t, (size_t)(over - t)); break; }
        for (sb_push_char(&out, *t++); t < end;) {
            size_t n = 0; while (t + n < end && (isalnum((unsigned char)t[n]) || t[n] == '_')) ++n;
            if (!n || isdigit((unsigned char)*t) || !(t[-1] == '{' || t[n] == '$')) { sb_push_len(&out, t, n ? n : 1); t += n ? n : 1; continue; }
            Expr *x = name_expr(g, arena_strndup(g->a, t, n), e->span); t += n;
            Env *v = outside(b, x->str_val); if (v) x->known = v->type;
            met(g, b, x, READ, true);
            if (x->kind == EXPR_IDENT) { sb_push_str(&out, x->str_val); continue; }
            changed = true; sb_printf(&out, "%d", e->arg_count - at - 1); ADD(e->args, e->arg_count, x);
        }
    }
    if (changed) { Expr *n = NEW(Expr); *n = *e->args[at]; n->str_val = arena_strndup(g->a, out.data, out.len); n->str_len = out.len; e->args[at] = n; }
    sb_free(&out);
}
static How receiver(G *g, Expr *e) {
    struct Site *s = e->site; const Item *f = s && s->what == DO_METHOD ? s->fn : NULL; const char *n = name_of(e);
    if (f) return !f->param_count || !f->params[0].is_self ? READ : f->self_in_box || !f->params[0].self_ref ? MOVE : f->params[0].self_mut ? MUT : READ;
    static const char *const taking[] = {"unwrap_or","ok_or","ok_or_else","map","and_then","map_err","or_else","into_bytes","into_boxed_str","unwrap_or_default",NULL};
    if (clack_mutates_receiver(n)) return MUT;
    bool takes_ = clack_consumes(n); for (int i = 0; taking[i]; ++i) takes_ |= eq(n, taking[i]);
    return takes_ ? MOVE : READ;
}
static How to_be_called(G *g, Expr *f, struct Site *s) {
    if (!s || s->what != DO_CALLED) return READ;
    int kind = s->kept ? s->kept->kind : 0; T *t = to_call(s->type);
    if (t) kind = eq(last(t->name), "FnOnce") ? 2 : eq(last(t->name), "FnMut");
    return kind == 2 ? MOVE : kind == 1 ? MUT : READ;
}
/* What a task in the closure uses of what the closure holds. */
static Kept *task_uses(G *g, Body *b, Expr *task) {
    Body own = {.k = NEW(Kept), .in = b->in}; own.k->env = b->k->env; walk(g, &own, operand(task), MOVE, false);
    return own.k;
}
/* A task takes only that, and not the closure: `{ let x = self.x; task::spawn(async move { .. x .. }) }`. The names it has then are bound. */
static void task_takes(G *g, Body *b, Expr *e) {
    Expr *task = e->kind == EXPR_CALL && e->arg_count == 1 && e->args[0]->kind == EXPR_CLOSURE && e->args[0]->task ? e->args[0] : NULL, *around = NULL;
    Kept *k = task ? task_uses(g, b, task) : NULL;
    for (int i = 0; k && i < k->count; ++i) {
        const char *n = k->all[i].name; Capture *c = capture(b->k, n);
        if (!c || eq(n, "self")) continue;
        Expr *x = name_expr(g, n, e->span); x->known = c->type; bool lend = !task->task_moves && !task->moves && k->all[i].how != MOVE && !(c->type && c->type->kind == TY_REF), mut = k->all[i].how == MUT;
        met(g, b, x, MOVE, false);
        if (lend) { x = unary(g, TOK_AMP, mut, x); x->known = ref(g, c->type, mut); }
        if (!around) around = node(g, EXPR_BLOCK, e->span);
        Stmt *let = let_stmt(g, (char *)n, false, x); ADD(around->stmts, around->stmt_count, let);
    }
    if (!around) return;
    for (int i = 0; i < around->stmt_count; ++i) names(g, b, around->stmts[i]->let_pat);
    Expr *in = NEW(Expr); *in = *e; T *known = e->known; around->tail_expr = in; *e = *around; e->known = known;
}
/* `a.b` of `x.a.b`; nothing where there is more on the way to the name than fields. */
static const char *part_of(G *g, Expr *e) {
    Expr *in = e->lhs ? e->lhs : e->callee; const char *n = name_of(e);
    if (!in || !n || in->kind == EXPR_IDENT) return in ? n : NULL;
    const char *before = in->kind == EXPR_FIELD ? part_of(g, in) : NULL;
    return before ? fmt(g, "%s.%s", before, n) : NULL;
}
static void walk(G *g, Body *b, Expr *e, How how, bool bare) {
    if (!e) return;
    const Bound_ *save = b->in; Expr *of;
    switch (e->kind) {
    case EXPR_IDENT: met(g, b, e, how, bare); return;
    case EXPR_PATH: return;
    case EXPR_FIELD: {
        const char *root, *path; T *t; Expr *p = b->k->split || b->k->parts ? own_part(g, b, e, &root, &path, &t) : NULL;
        if (p && p->kind == EXPR_FIELD && b->k->split) {
            Used *u = NEW(Used); *u = (Used){.of = root, .path = path, .type = t, .e = chain_of(g, p), .next = b->k->parts}; b->k->parts = u; return;
        }
        if (p == e && e->kind == EXPR_FIELD) for (Used *u = b->k->parts; u; u = u->next) if (eq(u->of, root) && eq(u->path, path)) { met_as(g, b, e, u->name, u->type, u, how, bare); return; }
        const char *was = b->path; if (b->arm && !was) b->path = part_of(g, e);
        walk(g, b, e->lhs ? e->lhs : e->callee, how == MOVE && copies(g, e->known) ? READ : how, true); b->path = was; return;
    }
    case EXPR_INDEX: walk(g, b, e->lhs, how == MOVE ? (box_of(e->lhs->known) ? MOVE : READ) : how, true); walk(g, b, e->rhs, MOVE, false); return;
    case EXPR_UNARY:
        of = operand(e);
        if (e->op == TOK_AMP) { walk(g, b, of, e->is_mut_ref ? MUT : READ, false); return; }
        walk(g, b, of, e->op == TOK_STAR ? (how == MOVE && copies(g, e->known) ? READ : how) : MOVE, false); return;
    case EXPR_ASSIGN: walk(g, b, e->lhs, MUT, false); walk(g, b, e->rhs, MOVE, false); return;
    case EXPR_BINARY: { How each = e->op >= TOK_EQEQ && e->op <= TOK_GE ? READ : MOVE; walk(g, b, e->lhs, each, false); walk(g, b, e->rhs, each, false); return; }
    case EXPR_CAST: walk(g, b, operand(e), READ, false); return;
    case EXPR_CALL:
        if (b->put) task_takes(g, b, e);
        if (e->kind == EXPR_BLOCK) e = e->tail_expr;
        of = callee(e);
        if (of) walk(g, b, of, to_be_called(g, of, e->site), true);
        bool waits = b->arm && of && name_of(of) && eq(last(name_of(of)), "__await");  /* what an arm waits for stays where it is: another turn may go on waiting */
        const char *made = of && of->path_len == 2 && eq(of->path_segs[0], "serde_json") ? of->path_segs[1] : NULL;
        bool looks = made && strlen(made) > 2 && eq(made + strlen(made) - 2, "__");  /* what `json!` is made of takes references */
        for (int i = 0; i < e->arg_count; ++i) walk(g, b, e->args[i], waits || looks ? READ : MOVE, false);
        b->in = save; return;
    case EXPR_METHOD_CALL:
        walk(g, b, callee(e), e->of_range && how == MUT ? MUT : receiver(g, e), true);  /* `&mut v[a..b]` changes v */
        for (int i = 0; i < e->arg_count; ++i) walk(g, b, e->args[i], MOVE, false);
        return;
    case EXPR_MACRO_CALL: {
        bool shows = !eq(e->method_name, "vec");
        for (int i = 0; i < e->arg_count; ++i) walk(g, b, e->args[i], shows ? READ : MOVE, false);
        if (shows) walk_text(g, b, e);
        return;
    }
    case EXPR_CLOSURE: {
        for (int i = 0; i < e->closure_param_count; ++i) names(g, b, e->closure_params[i].pat);
        bool copied = e->task && !e->task_moves;  /* an arm of join! or select! */
        if ((e->moves || copied) && !b->put) {  /* what goes into it goes out of here */
            Kept *own = task_uses(g, b, e);
            for (int i = 0; i < own->count; ++i) { Expr *x = name_expr(g, own->all[i].name, e->span); met(g, b, x, copied && !e->moves ? own->all[i].how : MOVE, false); }
            if (copied) { b->in = save; return; }
        }
        walk(g, b, operand(e), MOVE, false); b->in = save; return;
    }
    case EXPR_MATCH: {
        Expr *over = e->cond ? e->cond : e->lhs; bool out = false;
        for (int i = 0; i < e->arm_count; ++i) out |= takes(e->arms[i].pat);
        How by = READ; for (int i = 0; i < e->arm_count; ++i) if (e->arms[i].pat && e->arms[i].pat->by_ref > 1) by = MUT;
        T *t = resolve(over->known); if (out && t && t->kind == TY_REF && t->is_mut) by = MUT;
        walk(g, b, over, out && !e->peeks && by != MUT ? MOVE : by, false);
        for (int i = 0; i < e->arm_count; ++i) { names(g, b, e->arms[i].pat); walk(g, b, e->arms[i].guard, READ, false); walk(g, b, e->arms[i].body, how, false); b->in = save; }
        return;
    }
    case EXPR_FOR:
        walk(g, b, e->for_iter, MOVE, false);
        if (e->for_var) { Bound_ *n = NEW(Bound_); *n = (Bound_){e->for_var, b->in}; b->in = n; }
        walk(g, b, e->invariant_expr, READ, false); walk(g, b, e->then_branch ? e->then_branch : e->tail_expr, how, false); b->in = save; return;
    default: break;
    }
    for (int i = 0; i < e->stmt_count; ++i) { Stmt *s = e->stmts[i]; walk(g, b, s->let_init, s->let_pat && s->let_pat->kind == PAT_WILDCARD ? READ : MOVE, false); walk(g, b, s->expr, READ, false); names(g, b, s->let_pat); }
    Expr *parts[] = {e->lhs, e->rhs, e->callee, e->cond, e->for_iter, e->then_branch, e->else_branch, e->tail_expr, e->invariant_expr};
    for (int i = 0; i < 9; ++i) { bool seen = false; for (int k = 0; k < i; ++k) seen |= parts[k] == parts[i]; if (!seen) walk(g, b, parts[i], MOVE, false); }
    for (int i = 0; i < e->arg_count; ++i) walk(g, b, e->args[i], MOVE, false);
    for (int i = 0; i < e->field_count; ++i) walk(g, b, e->fields[i].value, MOVE, false);
    b->in = save;
}
static T *conc(G *g, T *t);
static void to_name(G *g, Expr *e, const char *owner, const char *n);
static Item *owner_impl(G *g, const char *type_name);
/* What the closure uses from around it, before its body is finished. */
static void captures(G *g, Kept *k) {
    Body b = {.k = k}; Expr *e = k->e;
    for (int turn = 0; turn < 2; ++turn) {
        k->all = NULL; k->count = 0; k->split = !turn; b.in = NULL; if (!turn) k->parts = NULL;
        for (int i = 0; i < e->closure_param_count; ++i) names(g, &b, e->closure_params[i].pat);
        walk(g, &b, operand(e), MOVE, false);
        if (turn) break;
        Used *all = k->parts, *left = NULL;
        for (Used *u = all, *next; u; u = next) {  /* one that is in another, or in a variable that is used as a whole, is not one of its own */
            next = u->next; bool in = capture(k, u->of) != NULL;
            for (Used *o = left; o && !in; o = o->next) in = eq(u->of, o->of) && goes_into(u->path, o->path);
            for (Used *o = next; o && !in; o = o->next) in = eq(u->of, o->of) && goes_into(u->path, o->path);
            if (in) continue;
            char *n = fmt(g, "%s%s__", field_name(u->of), u->path); for (char *c = n; *c; ++c) if (*c == '.') *c = '_';
            u->name = n; u->next = left; left = u;
        }
        k->parts = left;
    }
    k->kind = 0;
    for (int i = 0; i < k->count; ++i) {
        Capture *c = &k->all[i]; bool shared = c->type && c->type->kind == TY_REF && !c->type->is_mut;
        if (c->how > (How)k->kind) k->kind = c->how;
        c->lent = !e->moves && c->how != MOVE && !shared && !(c->type && c->type->kind == TY_REF);
    }
}
static bool reads_out(const Expr *e) {
    const Pattern *p = e->closure_param_count == 1 ? e->closure_params[0].pat : NULL; const Expr *b = e->rhs; bool star = p && p->kind == PAT_IDENT;
    if (p && p->kind == PAT_REF) p = p->subpats[0];
    if (star) b = b && b->kind == EXPR_UNARY && b->op == TOK_STAR ? b->rhs : NULL;
    return p && p->kind == PAT_IDENT && b && b->kind == EXPR_IDENT && b->path_len < 2 && eq(b->str_val, p->name);
}
/* The closure becomes its struct with what it captured, and its body the method. */
static void keep(G *g, Expr *e, Kept *k) {
    Body b = {.k = k, .put = true}; Span at = e->span; Item *fn = NEW(Item); bool out = reads_out(e);
    fn->in_unsafe = k->e->in_unsafe; fn->kind = ITEM_FN; fn->span = at; fn->is_pub = true; fn->module = k->it->module; fn->package = k->it->package; fn->check_only = k->it->check_only;
    if (k->pointer && k->count) { error(g, at, "CL3003", fmt(g, "this closure uses `%s` from around it, and an `fn` has nothing around it", k->all[0].of ? k->all[0].of : k->all[0].name), "Take a `Box<dyn Fn(..)>`, or an `impl Fn(..)`."); return; }
    Expr *body = node(g, EXPR_BLOCK, at); body->tail_expr = operand(e);
    for (int i = 0; i < e->closure_param_count; ++i) names(g, &b, e->closure_params[i].pat);
    walk(g, &b, body->tail_expr, MOVE, false);
    if (!k->pointer) { Param self = {.name = "self", .is_self = true, .self_ref = k->kind < 2, .self_mut = k->kind == 1, .is_mut = k->kind == 2, .span = at}; ADD(fn->params, fn->param_count, self); }
    for (int i = 0; i < e->closure_param_count; ++i) {
        Param p = e->closure_params[i]; Pattern *is = p.pat; p.pat = NULL; p.type = conc(g, k->sig->args[i]); p.is_mut = is && is->is_mut;
        if (open_part(settled(g, k->sig->args[i]))) { error(g, p.span.line ? p.span : at, "CL3003", "it is not known here which type this is", "Write it: `|x: T| ..`."); return; }
        if (is && is->kind == PAT_IDENT && !is->by_ref) p.name = is->name;
        else { p.name = fmt(g, "given%d__", ++g->serial); if (is && is->kind != PAT_WILDCARD) { Stmt *s = let_stmt(g, p.name, false, name_expr(g, p.name, at)); s->let_pat = is; ADD(body->stmts, body->stmt_count, s); } }
        ADD(fn->params, fn->param_count, p);
    }
    T *ret = settled(g, k->sig->inner); fn->ret_type = !ret || is_open(ret) || (ret->kind == TY_TUPLE && !ret->arg_count) ? NULL : conc(g, ret);
    if (!fn->ret_type) { Stmt *s = NEW(Stmt); s->kind = STMT_EXPR; s->expr = body->tail_expr; s->has_semi = true; s->span = at; ADD(body->stmts, body->stmt_count, s); body->tail_expr = NULL; }
    fn->body = body; ADD(g->fns, g->fn_count, fn);
    T *known = e->known; memset(e, 0, sizeof(*e)); e->span = at; e->known = known; e->reads_out = out;
    if (k->pointer) { fn->name = fn->c_name = unique(g, NULL, "closure__"); fn->source_name = "a closure"; show_as(g, fn->name, fn->source_name); to_name(g, e, NULL, fn->name); return; }
    fn->name = fn->c_name = "call__"; fn->source_name = "call__"; fn->is_method = true; fn->target_ref = k->type;
    Item *im = owner_impl(g, k->it->name); ADD(im->methods, im->method_count, fn);
    e->kind = EXPR_STRUCT_LIT; e->method_name = e->str_val = k->it->name;
    bool copy = true;
    for (int i = 0; i < k->count; ++i) {
        Capture *c = &k->all[i]; Expr *x = c->part ? c->part : name_expr(g, c->name, at); x->known = c->type; T *t = c->type; bool is_ref = t && t->kind == TY_REF, mut = c->how == MUT;
        t = settled(g, t);
        if (open_part(t)) { error(g, at, "CL3003", fmt(g, "it is not known here which type `%s` is", c->name), "Write it: `let x: T = ..`."); return; }
        if (c->lent) { t = ref(g, t, mut); x = unary(g, TOK_AMP, mut, x); }
        else if (is_ref && t->is_mut && !k->e->moves) { t = ref(g, t->inner, mut); x = unary(g, TOK_AMP, mut, unary(g, TOK_STAR, false, x)); }
        copy &= copies(g, t);
        StructField f = {.name = (char *)field_name(c->name), .type = conc(g, t), .span = at}; ADD(k->it->fields, k->it->field_count, f);
        FieldInit init = {.name = f.name, .value = x, .span = at}; ADD(e->fields, e->field_count, init);
    }
    k->it->is_copy = copy; k->done = true;
    ADD(g->structs, g->struct_count, k->it);
}
/* Whether something in a value of this type may be gone before a thread is done with it. */
static bool borrows(G *g, T *t, const char **what, int deep) {
    t = resolve(t);
    if (!t || deep > 12) return false;
    if (t->kind == TY_REF) return !t->lasts;
    Kept *k = kept_of(g, t);
    if (k) for (int i = 0; i < k->count; ++i) if (k->all[i].lent || borrows(g, k->all[i].type, what, deep + 1)) { *what = k->all[i].of ? k->all[i].of : k->all[i].name; return true; }
    if (is(t, "Json")) return true;  /* all who hold it change the same one */
    Item *it = k ? NULL : type_item(g, t); Sub *s = it ? type_sub(g, it, t) : NULL;
    for (int i = 0; it && i < it->field_count; ++i) if (borrows(g, inst(g, it->fields[i].type, s), what, deep + 1)) return true;
    for (int i = 0; it && i < it->variant_count; ++i) {
        for (int j = 0; j < it->variants[i].tuple_count; ++j) if (borrows(g, inst(g, it->variants[i].tuple_types[j], s), what, deep + 1)) return true;
        for (int j = 0; j < it->variants[i].struct_field_count; ++j) if (borrows(g, inst(g, it->variants[i].struct_fields[j].type, s), what, deep + 1)) return true;
    }
    if (t->kind == TY_DYN) { Dyn *d = dyn_of(g, t); for (int i = 0; i < d->count; ++i) if (borrows(g, d->of[i], what, deep + 1)) return true; return false; }
    if (t->kind == TY_FN || t->kind == TY_FNITEM) return false;
    if (t->inner && borrows(g, t->inner, what, deep + 1)) return true;
    for (int i = 0; i < t->arg_count; ++i) if (borrows(g, t->args[i], what, deep + 1)) return true;
    return false;
}
/* The same where it is certain: a closure that has only a reference to a variable. What other references refer to is known to mir.c, which is
 * asked where a `T: 'static` gets its value. */
static bool only_here(G *g, T *t, const char **what, int deep) {
    if (is(t = resolve(t), "Json")) return true;
    Kept *k = deep < 12 ? kept_of(g, t) : NULL;
    if (k) for (int i = 0; i < k->count; ++i) if (k->all[i].lent || only_here(g, k->all[i].type, what, deep + 1)) { *what = k->all[i].name; return true; }
    return false;
}
/* Where the closure is that refers to something: a function of the library may have it from the program. */
static Span borrower(G *g, T *t, Span at, const char **what) {
    for (Kept *k = kept_of(g, t); k; ) {
        Kept *in = NULL; if (k->e && k->e->span.file_id != g->library_file) at = k->e->span;
        for (int i = 0; i < k->count && !in; ++i) { const char *deeper = NULL; if (k->all[i].lent || only_here(g, k->all[i].type, &deeper, 0)) { *what = k->all[i].name; if (k->all[i].lent) return at; in = kept_of(g, k->all[i].type); break; } }
        k = in;
    }
    return at;
}
/* What was asked of the closures: one that changes what it holds is no `Fn`, one that gives it away can be called once. */
static void answer(G *g) {
    for (int i = 0; i < g->ask_count; ++i) {
        Ask *a = &g->asks[i]; const char *borrowed = NULL;
        if (a->type) {
            Kept *own = kept_of(g, a->type);
            for (int c = 0; own && own->kind < 2 && c < own->count; ++c) { Item *it = type_item(g, resolve(own->all[c].type)); if (it && it->is_linear) error(g, a->at, "CL4001", "linear value not consumed on this path", own->all[c].name); }
            if (eq(a->trait, "thread_local")) {
                if (!is(plain(a->type), "Json") && borrows(g, a->type, &borrowed, 0)) error(g, a->at, "CL4005", "what a thread_local! lends cannot leave the closure", "Give back a value of its own: a clone.");
                continue;
            }
            if (only_here(g, a->type, &borrowed, 0)) error(g, borrower(g, a->type, a->at, &borrowed), "CL4005", borrowed ? fmt(g, "a thread may go on when `%s`, which this refers to, is gone", borrowed) : "a thread may go on when what this refers to is gone", "Write `move ||`, and give the thread a value of its own: a clone, or an `Arc`.");
            continue;
        }
        int most = eq(a->trait, "Fn") ? 0 : eq(a->trait, "FnMut") ? 1 : 2; Kept *k = a->of; const char *what = "";
        if (*a->trait == 'C') {
            const char *held = not_copied(g, k, eq(a->trait, "Copy"));
            if (held) error(g, a->at, "CL3003", fmt(g, "this closure is no `%s`, because the `%s` it uses is not", a->trait, held), NULL);
            continue;
        }
        if (eq(a->trait, "fn") && k->count) { error(g, a->at, "CL3003", fmt(g, "this closure uses `%s` from around it, and an `fn` has nothing around it", k->all[0].of ? k->all[0].of : k->all[0].name), "Take a `Box<dyn Fn(..)>`, or an `impl Fn(..)`."); continue; }
        if (!k->value || k->kind <= most) continue;
        for (int c = 0; c < k->count; ++c) if ((int)k->all[c].how == k->kind) what = k->all[c].of ? k->all[c].of : k->all[c].name;
        error(g, a->at, "CL3003", k->kind == 2 ? fmt(g, "this closure gives `%s` away, so it can be called once; `%s` is asked for", what, a->trait) : fmt(g, "this closure changes `%s`, and `Fn` is asked for", what), k->kind == 2 ? "Take an `FnOnce`, or give a clone away." : "Take an `FnMut`.");
    }
}
/* A closure in a `let` is a value if one that uses it is. */
static void which_are_values(G *g) {
    for (bool more = true; more;) {
        more = false;
        for (Kept *k = g->all_kept; k; k = k->next) for (int i = 0; !k->value && i < k->use_count; ++i) if (k->uses[i]->value) k->value = more = true;
    }
}
/* The method of a `dyn Fn` as a trait would have it. */
static Item *dyn_call(G *g, T *of) {
    of = resolve(of); Dyn *d = dyn_of(g, of);
    if (d->call) return d->call;
    T *t = to_call(of), *args = !t ? of : t->arg_count ? resolve(t->args[0]) : unit(g); const char *n = t ? last(t->name) : "Fn"; if (!t) t = of; Item *f = d->call = NEW(Item);
    f->kind = ITEM_FN; f->span = of->span; f->name = f->source_name = "call__"; f->ret_type = t->inner; f->is_pub = true;
    Param self = {.name = "self", .is_self = true, .self_ref = !eq(n, "FnOnce"), .self_mut = eq(n, "FnMut")}; ADD(f->params, f->param_count, self);
    for (int i = 0; i < args->arg_count; ++i) { Param p = {.name = fmt(g, "a%d__", i + 1), .type = args->args[i], .span = of->span}; ADD(f->params, f->param_count, p); }
    return f;
}

/* ---- the body as the later stages see it ---- */
static void finish(G *g, Expr *e);
static void to_name(G *g, Expr *e, const char *owner, const char *n) {
    e->path_len = owner ? 2 : 1; e->path_segs = arena_alloc(g->a, 2 * sizeof(char *)); e->path_segs[0] = (char *)(owner ? owner : n); e->path_segs[1] = (char *)n;
    e->str_val = owner ? fmt(g, "%s::%s", owner, n) : (char *)n; e->kind = owner ? EXPR_PATH : EXPR_IDENT; e->names_item = !owner; e->on_type = NULL; e->method_name = NULL;
}
static int refs(T *t) { int n = 0; for (t = resolve(t); t && t->kind == TY_REF; t = resolve(t->inner)) ++n; return n; }
static bool place(Expr *e) { return e->kind == EXPR_IDENT || e->kind == EXPR_FIELD || e->kind == EXPR_INDEX || (e->kind == EXPR_UNARY && e->op == TOK_STAR); }
static void wrap(G *g, Expr *e, const char *owner, const char *variant, Expr *in);
static void lends_dyn(Expr *e) { e->lends_dyn = e->args[0]->lends_dyn = true; }
static Item *dyn_item(G *g, Dyn *d, int way);
/* The receiver as an argument: `&x` or `*x`, as `self` asks for. */
static Expr *as_self(G *g, Expr *e, T *is, Item *fn) {
    if (!fn->param_count) return e;  /* it has no `self`, though its trait does: that is an error already */
    int have = refs(is), want = refs(fn->params[0].type); T *to = resolve(fn->params[0].type);
    for (; have < want; ++have) { bool mut = to->kind == TY_REF && to->is_mut; T *in = e->known; e = unary(g, TOK_AMP, mut, e); if (in && have + 1 == want) e->known = ref(g, in, mut); }
    for (; have > want; --have) e = unary(g, TOK_STAR, false, e);
    T *own = e->known ? resolve(e->known) : NULL, *in = own && own->kind == TY_REF ? resolve(own->inner) : NULL;
    if (have == want && in && in->kind == TY_DYN && own->is_mut && place(e)) {  /* `d.take(4)` of a `&mut dyn Read` lends it once more */
        Expr *one = node(g, EXPR_CALL, e->span); wrap(g, one, dyn_item(g, dyn_of(g, in), 2)->name, "Again", unary(g, TOK_AMP, true, e)); lends_dyn(one); one->known = e->known; return one;
    }
    return e;
}
static int dyn_way(T *t) {
    int way = 1;
    if (pointer(plain(t))) return 3;
    for (t = resolve(t); t && t->kind != TY_DYN;) { if (t->kind == TY_REF) { way = t->is_mut ? 2 : 1; t = resolve(t->inner); } else if (box_of(t)) { way = 0; t = box_of(t); } else break; }
    return way;
}
static void wrap(G *g, Expr *e, const char *owner, const char *variant, Expr *in) {
    Expr *n = call_expr(g, path_expr(g, owner, variant, e->span), in, e->span); *e = *n;
}
static void to_dyn(G *g, Expr *e, T *from, T *to) {
    from = settled(g, from); to = settled(g, to);
    if (pointer(to)) {
        given_to(g, to, from, true);
        Dyn *d = dyn_of(g, to); Item *it = dyn_item(g, d, 3); Expr *in = moved(g, e);
        for (int i = 0; i < d->count; ++i) if (same(g, d->of[i], from)) { wrap(g, e, it->name, fmt(g, "V%d", i), in); return; }
        return;
    }
    T *w = box_of(to); bool boxed = w && w->kind == TY_DYN;
    if (!boxed) w = resolve(to->inner);
    if (!w || w->kind != TY_DYN) {  /* `&b` of a Box where a `&` to what is in it is wanted */
        Expr *of = moved(g, e); *e = *unary(g, TOK_AMP, to->is_mut, unboxed(g, of)); return;
    }
    Dyn *d = dyn_of(g, w); T *of = boxed ? box_of(from) : from->kind == TY_REF ? resolve(from->inner) : from;
    int way = boxed ? 0 : to->is_mut ? 2 : 1; Item *it = dyn_item(g, d, way);
    Expr *in = moved(g, e);
    if (!boxed && from->kind != TY_REF) in = unary(g, TOK_AMP, to->is_mut, in);
    if (!boxed && of->kind == TY_DYN) {  /* from a `&mut dyn`, which is lent once more */
        if (way == 2 && !place(in)) { *e = *in; return; }
        wrap(g, e, it->name, way == 2 ? "Again" : "OfMut", unary(g, TOK_AMP, way == 2, in)); lends_dyn(e); return;
    }
    if (!boxed && box_of(of) && box_of(of)->kind == TY_DYN) { wrap(g, e, it->name, "OfBox", in); return; }
    if (way == 1 && from->kind == TY_REF && from->is_mut) in = unary(g, TOK_AMP, false, unary(g, TOK_STAR, false, in));
    if (of->kind != TY_DYN) given_to(g, w, of, true);
    for (int i = 0; i < d->count; ++i) if (same(g, d->of[i], of)) { wrap(g, e, it->name, fmt(g, "V%d", i), in); return; }
}
/* What `fn` of a trait is on a `dyn` of it, or of a trait that asks for it: NULL where neither has it. */
static Item *of_dyn(G *g, T *of, Expr *on, Item *fn) {
    for (int i = 0; i < of->arg_count; ++i) {
        Item *t = trait_named(g, of->args[i]->name);
        if (member(t, source(fn), ITEM_FN) == fn) return dyn_fn(g, of, dyn_way(on->known), fn, of->args[i]);
        for (int k = 0; t && k < t->bound_count; ++k) if (member(trait_named(g, t->bounds[k].trait->name), source(fn), ITEM_FN) == fn) return dyn_fn(g, of, dyn_way(on->known), fn, t->bounds[k].trait);
    }
    return NULL;
}
static void finish_site(G *g, Expr *e, struct Site *s) {
    bool natural = false; Span at = e->span;
    switch (s->what) {
    case DO_CALL: {
        if (!s->im && s->type && eq(source(s->fn), "fmt")) s->self = plain(s->self);  /* a reference shows as what it refers to */
        T *of = resolve(s->self);
        T *dyn = box_of(of) ? box_of(of) : of;
        if (dyn && dyn->kind == TY_DYN && !s->im && e->arg_count) {  /* `Display::fmt(&x, f)`, of a `dyn` or of a box with one */
            Item *fn = of_dyn(g, dyn, e->args[0], s->fn);
            if (fn) { Expr *n = method_expr(g, e->args[0], fn->name, NULL, at); for (int i = 1; i < e->arg_count; ++i) ADD(n->args, n->arg_count, e->args[i]); *e = *n; return; }
        }
        Item *fn = meant(g, s->fn, s->im, s->sub, s->self, s->type, at, &natural);
        if (natural && e->arg_count) { Expr *n = method_expr(g, e->args[0], source(s->fn), NULL, at); for (int i = 1; i < e->arg_count; ++i) ADD(n->args, n->arg_count, e->args[i]); *e = *n; return; }
        if (!fn) return;
        Expr *f = callee(e); if (!e->callee) e->callee = f;
        if (fn->is_method) to_name(g, f, conc(g, of)->name, fn->name); else to_name(g, f, NULL, fn->name);
        return;
    }
    case DO_METHOD: {
        T *of = resolve(s->self);
        if (of && of->kind == TY_DYN) {
            Item *tr = NULL; T *ref_ = NULL;
            for (int i = 0; i < of->arg_count && !tr; ++i) { Item *t = trait_named(g, of->args[i]->name); ref_ = of->args[i]; if (member(t, source(s->fn), ITEM_FN) == s->fn) tr = t; for (int k = 0; t && !tr && k < t->bound_count; ++k) { Item *up = trait_named(g, t->bounds[k].trait->name); if (member(up, source(s->fn), ITEM_FN) == s->fn) { tr = up; ref_ = t->bounds[k].trait; } } }
            T *way = callee(e)->known; for (Expr *x = callee(e); x && x->kind == EXPR_UNARY && x->op == TOK_STAR && resolve(way) && resolve(way)->kind == TY_DYN && operand(x)->known; x = operand(x)) way = operand(x)->known;  /* `(**self).n()` */
            Item *fn = dyn_fn(g, of, dyn_way(way), s->fn, ref_); e->method_name = e->str_val = fn->name; return;
        }
        Item *fn = meant(g, s->fn, s->im, s->sub, s->self, s->type, at, &natural);
        if (!fn) return;
        if (fn->is_method) { if (!eq(fn->name, name_of(e))) e->method_name = e->str_val = fn->name; e->means = fn; return; }
        Expr *on = callee(e), *n = node(g, EXPR_CALL, at); n->callee = node(g, EXPR_IDENT, at); to_name(g, n->callee, NULL, fn->name);
        ADD(n->args, n->arg_count, as_self(g, on, on->as_plain ? plain(on->known) : on->known, fn));
        for (int i = 0; i < e->arg_count; ++i) ADD(n->args, n->arg_count, e->args[i]);
        n->was_method = true; n->unwritten = e->unwritten; *e = *n; return;
    }
    case DO_LEND: { Expr *of = moved(g, e); *e = *unary(g, TOK_AMP, false, of); return; }
    case DO_VALUE: memset(e, 0, sizeof(*e)); e->kind = EXPR_INT; e->num_suffix = "u8"; e->span = at; return;
    case DO_INDIRECT: {
        T *f = resolve(s->type); Sub u = {f->item->generics, f->args, f->arg_count, NULL, NULL, NULL}, *own = &u; Impl *im = NULL; T *tr = NULL; Item *like = f->item;
        if (f->inner) { Found found; if (!find_method(g, f->inner, source(like), NULL, &found)) return; u.up = found.sub; im = found.im; like = found.fn; if (!im && found.trait) tr = named(g, found.trait->name, 0, NULL, NULL); }
        Item *fn = like->check_only || (!like->generic_count && !f->inner && !in_library(g, like)) ? like : meant(g, like, im, own, f->inner, tr, at, &natural);
        if (!fn) return;
        Expr *was = callee(e), *to = node(g, EXPR_IDENT, at); to_name(g, to, fn->is_method ? conc(g, f->inner)->name : NULL, fn->name);
        e->lhs = NULL; e->callee = to; to->handed_over = true;
        if (was->kind == EXPR_CALL || was->kind == EXPR_METHOD_CALL || was->kind == EXPR_BLOCK) {
            Expr *c = moved(g, e); e->kind = EXPR_BLOCK; Stmt *st = NEW(Stmt); st->kind = STMT_EXPR; st->expr = was; st->has_semi = true; st->span = at; ADD(e->stmts, e->stmt_count, st); e->tail_expr = c;
        }
        return;
    }
    case DO_NAME: { Item *fn = meant(g, s->fn, s->im, s->sub, s->self, NULL, at, &natural); if (fn) { to_name(g, e, NULL, fn->name); e->targ_count = 0; } return; }
    case DO_KEEP: if (s->kept->value) keep(g, e, s->kept); return;
    case DO_CALLED: {
        if (s->kept && !s->kept->value) return;
        Expr *f = callee(e); const char *n = s->kept ? "call__" : dyn_fn(g, s->type, dyn_way(f->known), dyn_call(g, s->type), NULL)->name;
        Expr *now = method_expr(g, f, n, NULL, at); now->args = e->args; now->arg_count = e->arg_count; *e = *now; return;
    }
    case DO_TASK: {
        T *t = settled(g, s->type), *in = t && t->kind == TY_REF ? plain(t) : NULL;
        if (in && !is_open(in) && !text(in)) { error(g, at, "CL4005", fmt(g, "a task cannot give `%s`: what it refers to may be gone by then", shown(g, t)), "Let it give a value of its own: a clone."); return; }
        if (!e->task->ret_type && !open_part(t) && !holds_ref(t) && !(t->kind == TY_TUPLE && !t->arg_count)) e->task->ret_type = conc(g, t);
        return;
    }
    case DO_CHANNEL: { T *t = settled(g, s->type); if (open_part(t)) return; e->targs = NULL; e->targ_count = 0; ADD(e->targs, e->targ_count, conc(g, t)); return; }
    case DO_CONST: { Item *c = const_copy(g, s, at); to_name(g, e, NULL, c->name); return; }
    case DO_TYPE: {
        if (e->kind == EXPR_METHOD_CALL) { Expr *on = callee(e); *e = *on; return; }
        T *t = settled(g, s->type);
        if (open_part(t)) { error(g, at, "CL3003", fmt(g, "it is not known here what the parameters of `%s` stand for", shown(g, t)), "Write it out: `let x: T = ..`."); return; }
        const char *n = conc(g, t)->name, *last_ = last(name_of(e)); Item *it = type_item(g, t);
        bool variant = it ? it->kind == ITEM_ENUM : e->kind == EXPR_PATH; ExprKind k = e->kind;
        if (it && !it->generic_count && !e->on_type && !(variant && e->path_len < 2) && !(e->path_len > 1 && eq(e->path_segs[e->path_len - 2], "Self")) && !eq(last_, "Self")) return;
        to_name(g, e, variant ? n : NULL, variant ? last_ : n);
        if (!variant) { e->path_len = 0; e->names_item = false; }
        if (k == EXPR_STRUCT_LIT) e->kind = k;
        return;
    }
    default: return;
    }
}
/* What is an iterator in Rust where the library gives a list. */
static bool gives_each(G *g, const Item *fn) {
    static const char *const names[] = {"splitn","rsplitn","rsplit","split_terminator","split_inclusive","split_whitespace","split_ascii_whitespace","matches","match_indices","char_indices","windows","chunks","chunks_exact","chunks_mut","chunks_exact_mut","rchunks_mut","split_mut","from_end__",
        "rchunks","chunk_by","splice__","extract_if__","split_by__","splitn_by__","rsplitn_by__","rsplit_by__","split_inclusive_by__","rsplit_terminator","rmatches","rmatch_indices","encode_utf16","into_keys","into_values","into_iter","drain","drain__","iter","iter_mut","values_mut","difference","intersection","union","symmetric_difference","components","ancestors","args","args_os","vars","vars_os","split_paths","get_args","get_envs",NULL};
    if (!in_library(g, fn) || !fn->ret_type || !element(plain(fn->ret_type))) return false;
    const char *n = fn->source_name ? fn->source_name : fn->name, *cut = strstr(n, "__"); if (cut && cut[2]) n = cut + 2;
    for (int i = 0; names[i]; ++i) if (eq(n, names[i])) return true;
    return false;
}
static void finish_pattern(G *g, Pattern *p) {
    if (!p) return;
    finish(g, p->value); finish(g, p->value_end);
    for (int i = 0; i < p->sub_count; ++i) finish_pattern(g, p->subpats[i]);
}
static T *parted_type(G *g, Expr *e) { T *t = e ? settled(g, e->known) : NULL; return t && !open_part(t) ? conc(g, t) : NULL; }
static bool starts_empty(Expr *e);
/* `v.iter_mut().max()`: which of them it is, to be changed where it is. */
static bool finds_to_change(Expr *e, T *r) {
    static const char *const ends[] = {"min", "max", "min_by", "max_by", "min_by_key", "max_by_key", "reduce", "last", NULL};
    T *in = is(r, "Option") && r->arg_count == 1 ? resolve(r->args[0]) : NULL; if (!in || in->kind != TY_REF || !in->is_mut || holds_mut(in->inner)) return false;
    for (int i = 0; ends[i]; ++i) if (eq(name_of(e), ends[i])) return true;
    return false;
}
static void finish(G *g, Expr *e) {
    if (!e) return;
    if (starts_empty(e)) e->empty_of = parted_type(g, e);
    struct Site *s = e->site;
    if (s && s->what == DO_KEEP && s->kept->value) captures(g, s->kept);
    if (s && s->what == DO_TASK && !e->task_moves) { Body b = {.k = NEW(Kept), .arm = e}; b.k->env = s->env; e->arm_uses = NULL; walk(g, &b, operand(e), MOVE, false); }
    Expr *parts[] = {e->lhs, e->rhs, e->callee, e->tail_expr, e->cond, e->then_branch, e->else_branch, e->invariant_expr, e->for_iter};
    for (int i = 0; i < 9; ++i) { bool seen = false; for (int k = 0; k < i; ++k) seen |= parts[k] == parts[i]; if (!seen) finish(g, parts[i]); }
    for (int i = 0; i < e->arg_count; ++i) finish(g, e->args[i]);
    for (int i = 0; i < e->field_count; ++i) finish(g, e->fields[i].value);
    for (int i = 0; i < e->stmt_count; ++i) {
        Stmt *st = e->stmts[i]; finish_pattern(g, st->let_pat); finish(g, st->let_init); finish(g, st->expr);
        if (st->let_pat && st->let_pat->kind != PAT_IDENT && st->let_init) st->parted = parted_type(g, st->let_init);
    }
    if (e->kind == EXPR_MATCH) e->parted = parted_type(g, e->cond ? e->cond : e->lhs);
    for (int i = 0; i < e->arm_count; ++i) { finish_pattern(g, e->arms[i].pat); finish(g, e->arms[i].guard); finish(g, e->arms[i].body); }
    if (e->apart && e->awaited && !e->stop_scope && is(plain(e->tail_expr->known), "JoinHandle") && !(e->tail_expr->kind == EXPR_CALL && callee(e->tail_expr)->str_val && strstr(callee(e->tail_expr)->str_val, "task::__"))) {
        /* `work().await` where work() gives a task: waited for by name, so that every later stage sees what it gives */
        Expr *in = e->tail_expr, *path = node(g, EXPR_PATH, e->span); T *t = e->known; char *segs[] = {"std", "task", "__await"};
        path->path_segs = arena_alloc(g->a, sizeof(segs)); memcpy(path->path_segs, segs, sizeof(segs)); path->path_len = 3; path->str_val = "std::task::__await";
        *e = *call_expr(g, path, in, e->span); e->known = t; e->site = s; e->awaited = true;
    }
    if (e->apart) { Expr *in = e->tail_expr; T *t = e->known; bool awaited = e->awaited, scope = e->stop_scope, owned = e->owned_copy; *e = *in; e->known = t; e->site = s; e->awaited |= awaited; e->stop_scope |= scope; e->owned_copy |= owned; }
    if (e->kind == EXPR_UNARY && e->op == TOK_AMP && operand(e)->kind == EXPR_UNARY && operand(e)->op == TOK_STAR && resolve(operand(e)->known) && resolve(operand(e)->known)->kind == TY_DYN) {
        /* `&*b` of a boxed `dyn`, or of a reference to one */
        Expr *of = operand(operand(e)); T *t = resolve(of->known), *in = plain(operand(e)->known); bool mut = e->is_mut_ref; Item *it = dyn_item(g, dyn_of(g, in), mut ? 2 : 1); struct Site *was = e->site;
        if (t->kind == TY_REF && box_of(plain(t))) {  /* `b` of `for b in &boxes` */
            bool many = refs(t) > 1; for (; refs(t) > 1; t = resolve(t->inner)) of = unary(g, TOK_STAR, false, of);
            if (many || of->kind != EXPR_IDENT) { of = unary(g, TOK_STAR, false, of); of = unary(g, TOK_AMP, mut, of); }
            wrap(g, e, it->name, "OfBox", of);
        } else if (t->kind == TY_REF && !t->is_mut) *e = *of;
        else wrap(g, e, it->name, t->kind != TY_REF ? "OfBox" : mut ? "Again" : "OfMut", unary(g, TOK_AMP, mut, of));
        if (e->kind == EXPR_CALL && t->kind == TY_REF && t->is_mut && !box_of(plain(t))) lends_dyn(e);
        e->site = was;
    }
    if (e->kind == EXPR_CLOSURE) {
        T *f = resolve(e->known); Kept *k = kept_of(g, f); if (k) f = resolve(k->sig);
        T *r = e->closure_ret ? resolve(e->closure_ret) : f && f->kind == TY_FN ? settled(g, f->inner) : NULL;
        e->gives_alone = r && (number(r) || is(r, "bool") || is(r, "char") || is(r, "String") || (r->kind == TY_TUPLE && !r->arg_count));
        for (int i = 0; e->gives_alone && f && f->kind == TY_FN && i < f->arg_count; ++i) { T *t = settled(g, f->args[i]); e->takes_own |= t && t->kind == TY_NAMED && !is(t, "String") && !kept_of(g, t) && !is_open(t) && !copies(g, t); }
    }
    if (e->kind == EXPR_CLOSURE && !e->closure_ret) { T *f = resolve(e->known), *r = f && f->kind == TY_FN ? settled(g, f->inner) : NULL; e->gives_refs = r && !open_part(r) && holds_ref(r) && !holds_mut(r) && !holds_fn(r) ? conc(g, r) : NULL; e->result = r && !open_part(r) && !holds_ref(r) && !(r->kind == TY_TUPLE && !r->arg_count) ? conc(g, r) : NULL; }
    if (e->kind == EXPR_METHOD_CALL && e->known) { T *r = settled(g, e->known); if (r && (element(r) || is(r, "Option")) && holds_ref(r) && (!holds_mut(r) || finds_to_change(e, r)) && !open_part(r)) e->result = conc(g, r); }  /* closures.c makes a variable of it */
    if (e->kind == EXPR_INT && !e->num_suffix) { T *t = resolve(e->known); if (t && t->kind == TY_NAMED && integer(t->name)) e->resolved_type = t->name; }  /* it is what it is used as */
    if (e->kind == EXPR_FLOAT && !e->num_suffix && is(resolve(e->known), "f32")) e->num_suffix = "f32";
    if (e->kind == EXPR_METHOD_CALL && callee(e) && (!s || s->what == DO_NOTHING)) {
        T *on = plain(callee(e)->known); e->of_lists = on && !is_open(on) && (element(on) || is(on, "Map") || is(on, "Entry__") || text(on)) && !type_item(g, on);
        Expr *of = callee(e); e->of_lists |= of->kind == EXPR_METHOD_CALL && of->of_lists && (eq(name_of(of), "entry") || eq(name_of(of), "and_modify"));  /* the entry of such a map */
    }
    if (!s) return;
    struct Site now = *s; *s = (struct Site){0};
    bool each = (now.what == DO_CALL || now.what == DO_METHOD) && now.fn && gives_each(g, now.fn);
    T *known = e->known, *self = now.what == DO_METHOD && now.self ? plain(now.self) : NULL; bool own = !each && self && type_item(g, self) && !textual(g, self);
    bool owned = e->owned_copy; finish_site(g, e, &now); e->owned_copy |= owned;  /* a method of a text or a list has become a call: a copy is asked for all the same */
    e->each = each; e->of_type = own && e->kind == EXPR_METHOD_CALL;
    if (now.to) to_dyn(g, e, now.from, now.to);
    e->known = known; e->site = NULL;
}

static bool in_eval(G *g, Span at) { for (int i = 0; i < g->files->count; ++i) if (g->files->files[i].id == at.file_id) return eq(g->files->files[i].shown, "<eval>"); return false; }
/* What Rust falls back on where nothing in the function says more: a text seen `as_ref()` is a `str`, which is all that a `Cow<str>` can be seen as. */
static void fall_back(G *g) {
    for (bool some = true; some;) {
        some = false;
        for (Wait *w = g->waits; w && !some; w = w->next) if (w->what == WAIT_BOUND && eq(last(w->trait->name), "AsRef") && w->trait->arg_count && text(plain(w->of))) {
            T *to = resolve(w->trait->args[0]); if (is_open(to)) some = unify(g, to, named(g, "str", 0, NULL, NULL));
        }
        /* In a snippet of `clack -e`, JSON of which nothing says what it is becomes a `Value`. A file has to say so. */
        for (Wait *w = g->waits; w && !some; w = w->next) if (w->what == WAIT_BOUND && is_open(resolve(w->of)) && (eq(last(w->trait->name), "Deserialize") || eq(last(w->trait->name), "DeserializeOwned")) && in_eval(g, w->at)) {
            T *v = serde_type(g, "Value"); if (!is_open(v)) some = unify(g, w->of, v);
        }
        if (some) solve(g);
    }
    if (g->waits) { g->falling = true; solve(g); g->falling = false; }  /* and a number is what one is without a type */
}
/* `Vec::new()`, `Vec::with_capacity(n)`, `vec![]` and `None`: what it is made with does not say what it is one of. */
static bool starts_empty(Expr *e) {
    if (e && e->kind == EXPR_MACRO_CALL) return eq(name_of(e), "vec") && !e->arg_count;
    if (e && (e->kind == EXPR_IDENT || e->kind == EXPR_PATH)) return eq(e->str_val, "None");
    const char *n = e && e->kind == EXPR_CALL && callee(e) ? callee(e)->str_val : NULL;
    return n && (eq(n, "Vec::new") || eq(n, "Vec::with_capacity"));
}

/* ---- one function at a time ---- */
/* `let mut r = &l[0];`: r is given other references later, so it is one, and no copy of what is there; a text is seen to in views.h. */
static bool is_kept_ref(G *g, Stmt *let, T *t) {
    if (!(let->let_mut || (let->let_pat && let->let_pat->is_mut)) || t->kind != TY_REF || t->is_mut) return false;
    T *in = resolve(t->inner);
    return in && in->kind != TY_REF && in->kind != TY_DYN && in->kind != TY_SLICE && !textual(g, in) && !text(in) && !kept_of(g, in);
}
static void function(G *g, Item *fn, T *self) {
    int errors = g->d->error_count;
    reveal(g, fn, self);
    g->fn = fn; g->self = self; g->of_trait = fn->trait_ref; g->env = NULL; g->waits = NULL; g->late = NULL; g->late_count = 0; g->patterns = NULL; g->pattern_count = 0; g->untold = NULL; g->untold_count = 0; g->trailing = false; g->trail_count = 0;
    for (int i = 0; i < fn->param_count; ++i) {
        Param *p = &fn->params[i];
        T *t = p->type ? inst(g, p->type, NULL) : self;
        if (p->is_self && p->self_ref) t = ref(g, t, p->self_mut);
        let_name(g, p->name, t);
    }
    g->ret = fn->ret_type ? inst(g, fn->ret_type, NULL) : unit(g);
    T *truth = named(g, "bool", 0, NULL, NULL); g->contract = true;
    for (int i = 0; i < fn->requires_count; ++i) give(g, fn->requires_clauses[i], truth);
    Env *before = g->env; let_name(g, "result", g->ret);
    for (int i = 0; i < fn->ensures_count; ++i) give(g, fn->ensures_clauses[i], truth);
    g->env = before; g->contract = false;
    T *t = infer(g, fn->body, fn->ret_type ? g->ret : NULL);
    if (fn->ret_type && !ends(fn->body)) coerce(g, fn->body, t, g->ret);
    solve(g); fall_back(g);
    for (bool some = true; some;) {  /* a closure that goes to a method nobody knows: the type checker finds out */
        some = false;
        for (Wait *w = g->waits; w && !some; w = w->next) if (w->what == WAIT_METHOD) for (int i = 0; i < w->e->arg_count; ++i) if (holds_closure(w->e->args[i]) && !w->e->args[i]->known) {
            g->env = w->env; g->ret = w->ret; g->frame = w->frame; written_out(g, w->e->args[i], NULL); some = true;
        }
        if (some) solve(g);
    }
    ended(g);
    for (Wait *w = g->waits; w && g->d->error_count == errors; w = w->next) {
        if (w->what == WAIT_BOUND) error(g, w->at, "CL3003", fmt(g, "it is not known here which type %s%s%s takes", w->who ? "`" : "", w->who ? w->who : "this", w->who ? "`" : ""), fmt(g, "It has to implement `%s`%s. Write the type out: `let x: T = ..`, or `f::<T>(..)`.%s", shown(g, w->trait), is_open(resolve(w->of)) ? "" : fmt(g, ", and all that is known is `%s`", shown(g, w->of)), !strncmp(shown(g, w->trait), "Deserialize", 11) ? " For any JSON: `let v: serde_json::Value = serde_json::from_str(..)?;`" : ""));
        else if (w->what == WAIT_METHOD && eq(name_of(w->e), "into")) error(g, w->at, "CL3003", "it is not known here what `into` is to make", "Give the result a type: `let x: T = a.into();`.");
    }
    if (g->d->error_count != errors) return;
    if (g->all_kept) which_are_values(g);
    for (int i = 0; i < fn->requires_count; ++i) finish(g, fn->requires_clauses[i]);
    for (int i = 0; i < fn->ensures_count; ++i) finish(g, fn->ensures_clauses[i]);
    finish(g, fn->body);
    for (int i = 0; i < g->late_count; ++i) *g->late[i] = conc(g, *g->late[i]);
    /* What holds references says so: later stages would take a list of what they refer to. So does what is empty at first: they would guess from what goes in. */
    /* An iterator with a name is none of these: closures.c makes the list of what is still to come. */
    for (int i = 0; i < g->untold_count; ++i) { Expr *init = g->untold[i].let->let_init; if (init && (init->each || gives_library_value(g, init) || (init->kind == EXPR_METHOD_CALL && walks_before(g, init, i)))) continue; T *of = settled(g, g->untold[i].type); Expr *in = init; bool made = in && (in->kind == EXPR_BLOCK || in->kind == EXPR_UNSAFE) && in->tail_expr; if (of && ((of->kind == TY_NAMED && of->arg_count && !type_item(g, of) && (holds_ref(of) || holds_said_number(of) || starts_empty(g->untold[i].let->let_init))) || (of->kind == TY_TUPLE && (holds_said_number(of) || (made && holds_ref(of)))) || (made && of->kind == TY_REF && !of->is_mut && number(resolve(of->inner))) || is_kept_ref(g, g->untold[i].let, of)) && !holds_mut(of) && !open_part(of)) { g->untold[i].let->let_type = conc(g, of); g->untold[i].let->type_found = true; } }
    for (int i = 0; i < g->pattern_count; ++i) { T *of = settled(g, g->patterns[i].of); if (open_part(of)) continue; Pattern *p = g->patterns[i].p; Item *it = type_item(g, of); char *was = p->name; p->name = conc(g, of)->name; if (it && it->kind == ITEM_STRUCT && (!p->variant || !was || eq(p->variant, was) || eq(p->variant, it->name) || eq(p->variant, it->source_name))) p->variant = p->name; }  /* also `std::cmp::Reverse(n)` */
}
/* ---- `dyn` ---- */
static Expr *arm_body(G *g, DynFn *f, const char *method, Expr *on) {
    Expr *e = method_expr(g, on, method, NULL, f->fn->span);
    for (int i = 1; i < f->fn->param_count; ++i) ADD(e->args, e->arg_count, name_expr(g, f->fn->params[i].name, f->fn->span));
    return e;
}
static bool derives_debug(G *g, T *of, T *trait) { Impl *im = NULL; return eq(last(trait->name), "Debug") && implements(g, of, named(g, "Debug", 0, NULL, NULL), NULL, &im) == YES && !im; }
static T *given_as(G *g, Dyn *d, int i, int way) { return way == 3 ? d->of[i] : way ? ref(g, d->of[i], way == 2) : named(g, "Box", 1, d->of[i], NULL); }
/* Every type that is given as this `dyn` needs the methods that are called on it. */
static bool needed(G *g) {
    bool some = false;
    if (!g->dyn_new) return false;
    g->dyn_new = false;
    for (DynFn *f = g->dyn_fns; f; f = f->next) for (; f->seen < f->of->count; ++f->seen) {
        if (!f->trait) continue;
        T *of = f->of->of[f->seen]; bool natural; Item *tr = trait_named(g, f->trait->name);
        Sub *s = fresh(g, f->like, of, trait_sub(g, tr, of, f->trait));
        T *t = named(g, tr->name, 0, NULL, NULL); t->args = s->up->types; t->arg_count = s->up->count;
        meant(g, f->like, NULL, s, of, t, f->fn->span, &natural); some = true;
    }
    return some;
}
static void dispatch(G *g) {
    /* The variants of the three enums: a value of each type, and one enum in another where it is lent on. */
    for (Dyn *d = g->dyns; d; d = d->next) for (int way = 0; way < 4; ++way) {
        Item *it = d->item[way];
        if (!it) continue;
        it->variants = NULL; it->variant_count = 0; bool real = false;
        for (int i = 0; i < d->count; ++i) { EnumVariant v = {.name = fmt(g, "V%d", i), .span = it->span, .check_only = only_checked(g, d->of[i])}; real |= !v.check_only; ADD(v.tuple_types, v.tuple_count, given_as(g, d, i, way)); ADD(it->variants, it->variant_count, v); }
        static const struct { int way, of; const char *name; } more[] = {{1, 0, "OfBox"}, {1, 2, "OfMut"}, {2, 0, "OfBox"}, {2, 2, "Again"}};
        for (int i = 0; i < 4; ++i) if (more[i].way == way && d->item[more[i].of]) { real = true; EnumVariant v = {.name = (char *)more[i].name, .span = it->span}; ADD(v.tuple_types, v.tuple_count, ref(g, named(g, d->item[more[i].of]->name, 0, NULL, NULL), way == 2)); ADD(it->variants, it->variant_count, v); }
        if (!real) { EnumVariant v = {.name = "None_", .span = it->span}; ADD(it->variants, it->variant_count, v); }
    }
    for (DynFn *f = g->dyn_fns; f; f = f->next) {
        if (f->built) continue;
        f->built = true;
        Item *it = f->of->item[f->way]; T *self = named(g, it->name, 0, NULL, NULL); Span at = f->fn->span;
        Expr *m = node(g, EXPR_MATCH, at); m->cond = name_expr(g, "self", at);
        for (int i = 0; i < it->variant_count; ++i) {
            EnumVariant *v = &it->variants[i]; Pattern *p = variant_pattern(g, v->name, v->tuple_count ? "x__" : NULL, at); p->name = it->name; Expr *body;
            if (!v->tuple_count) { body = node(g, EXPR_MACRO_CALL, at); body->method_name = body->str_val = "unreachable"; body->op = TOK_LPAREN; }
            else if (*v->name == 'V' && !f->trait) { body = arm_body(g, f, NULL, name_expr(g, "x__", at)); body->kind = EXPR_CALL; }
            else if (*v->name == 'V' && f->way && derives_debug(g, f->of->of[i], f->trait)) {  /* its `Debug` is derived: there is no method to call */
                Expr *x = name_expr(g, "x__", at);
                body = arm_body(g, f, NULL, name_expr(g, eq(source(f->like), "fmt") ? "derived_fmt__" : "derived_debug__", at)); body->kind = EXPR_CALL;
                if (f->way > 1) x = unary(g, TOK_AMP, false, f->way == 2 ? unary(g, TOK_STAR, false, x) : x);
                Expr **args = NULL; int n = 0; ADD(args, n, x); for (int k = 0; k < body->arg_count; ++k) ADD(args, n, body->args[k]);
                body->args = args; body->arg_count = n;
            }
            else if (*v->name == 'V' && eq(source(f->like), "fmt")) {  /* more than one trait has a `fmt` */
                Expr *x = name_expr(g, "x__", at); if (f->way == 2) x = unary(g, TOK_AMP, false, unary(g, TOK_STAR, false, x));
                body = arm_body(g, f, NULL, path_expr(g, last(f->trait->name), "fmt", at)); body->kind = EXPR_CALL;
                Expr **args = NULL; int n = 0; ADD(args, n, x); for (int k = 0; k < body->arg_count; ++k) ADD(args, n, body->args[k]);
                body->args = args; body->arg_count = n;
            }
            else if (*v->name == 'V') {
                Expr *x = name_expr(g, "x__", at); Found own; T *in_box_ = !f->way && !in_box(f->like) ? named(g, "Box", 1, f->of->of[i], NULL) : NULL;
                if (in_box_ && find_method(g, in_box_, source(f->like), named(g, f->trait->name, 0, NULL, NULL), &own) && own.im && !in_library(g, own.im->it) && is(resolve(own.im->of), "Box")) { x = unary(g, TOK_STAR, false, x); if (f->like->params[0].self_ref) x = unary(g, TOK_STAR, false, x); }  /* not the one that Boxes have */
                body = arm_body(g, f, source(f->like), x);
            }
            else {
                Item *to = f->of->item[eq(v->name, "OfBox") ? 0 : 2], *fn = dyn_fn(g, f->of->type, eq(v->name, "OfBox") ? 0 : 2, f->like, f->trait);
                (void)to; body = arm_body(g, f, fn->name, name_expr(g, "x__", at)); body->known = f->fn->ret_type ? f->fn->ret_type : unit(g);
            }
            MatchArm arm = {.pat = p, .body = body, .span = at, .check_only = v->check_only}; ADD(m->arms, m->arm_count, arm);
        }
        f->fn->body = node(g, EXPR_BLOCK, at); f->fn->body->tail_expr = m;
        work(g, f->fn, self);
    }
}
static void drain(G *g) {
    for (;;) {
        while (g->first && g->d->error_count < 200) { Work *w = g->first; g->first = w->next; g->doing = w; if (!g->first) g->last = NULL; if (w->fn->body) { g->like = w->like; g->by = w->by; function(g, w->fn, w->self); g->like = NULL; } }
        g->first = g->last = g->doing = NULL;
        if (g->d->error_count || (!needed(g) && !g->first)) return;
    }
}

/* ---- setting up ---- */
static void known_impl(G *g, Impl *im) {
    if (!im->assumed) for (int i = 0; i < im->it->method_count; ++i) { im->it->methods[i]->trait_ref = im->ref; im->it->methods[i]->of_impl = im->it; im->it->methods[i]->target_ref = im->of; }
    ADD(g->impls, g->impl_count, im); im->rest = im->it->span.file_id == g->library_file && im->of->kind == TY_PARAM && im->trait && eq(im->trait->name, "Future");
    if (im->trait) enlist(g, &g->by_trait, im->trait->name, im);
    if (!im->assumed) for (int i = 0; i < im->it->method_count; ++i) if (im->it->methods[i]->kind == ITEM_FN) enlist(g, &g->by_method, source(im->it->methods[i]), im);
    for (int i = 0; im->trait && i < im->trait->method_count; ++i) if (im->trait->methods[i]->kind == ITEM_FN && (im->assumed || !member(im->it, source(im->trait->methods[i]), ITEM_FN))) enlist(g, &g->by_method, source(im->trait->methods[i]), im);
}
/* With what the trait says for the arguments that are left out: `Add` is `Add<Self>`. */
static T *whole_trait(G *g, Item *trait, T *t, T *self) {
    int have = 0; for (int i = 0; i < t->arg_count; ++i) have += t->args[i]->kind != TY_BIND;
    if (have >= trait->generic_count) return t;
    T *r = NEW(T); *r = *t; r->args = NULL; r->arg_count = 0; Sub s = {trait->generics, NULL, 0, self, NULL, NULL};
    for (int i = 0; i < t->arg_count; ++i) if (t->args[i]->kind != TY_BIND) ADD(r->args, r->arg_count, t->args[i]);
    for (int i = have; i < trait->generic_count; ++i) { s.types = r->args; s.count = r->arg_count; T *d = trait->generic_defaults[i]; ADD(r->args, r->arg_count, d ? (is(d, "Self") ? self : inst(g, d, &s)) : open(g, NULL)); }
    for (int i = 0; i < t->arg_count; ++i) if (t->args[i]->kind == TY_BIND) ADD(r->args, r->arg_count, t->args[i]);
    return r;
}
static T *stand_for(G *g, const char *name, bool copy, Span at) {
    Item *it = NEW(Item); it->kind = ITEM_STRUCT; it->span = at; it->check_only = it->is_pub = true; it->is_copy = copy;
    it->name = unique(g, "type", fmt(g, "%s__any%d", name, ++g->serial)); it->source_name = (char *)name; show_as(g, it->name, name);
    StructField f = {.name = "is__", .type = named(g, copy ? "u8" : "String", 0, NULL, NULL), .span = at}; ADD(it->fields, it->field_count, f);
    *slot(g, &g->types, it->name, true) = it; ADD(g->structs, g->struct_count, it);
    return named(g, it->name, 0, NULL, NULL);
}
static void assume(G *g, T *of, T *trait, int deep) {
    of = resolve(of);
    Item *t = trait_named(g, trait->name);
    if (!t || deep > 8 || !stand_in(g, of)) return;
    for (List *l = get(g, &g->by_trait, t->name); l; l = l->next) if (l->im->assumed && eq(resolve(l->im->of)->name, of->name) && same(g, l->im->ref, trait)) return;
    T *r = NEW(T); *r = *whole_trait(g, t, trait, of); T **args = NULL; int n = 0;
    for (int i = 0; i < r->arg_count; ++i) ADD(args, n, r->args[i]);
    r->args = args; r->arg_count = n;
    Impl *im = NEW(Impl); *im = (Impl){.it = t, .trait = t, .of = of, .ref = r, .assumed = true};
    known_impl(g, im);
    Item *is = type_item(g, of);
    if (eq(last(t->name), "Copy") && is && is->check_only && !is->is_copy && is->field_count == 1 && eq(is->fields[0].name, "is__")) { is->is_copy = true; is->fields[0].type = named(g, "u8", 0, NULL, NULL); }  /* `where I::Item: Copy` */
    for (int i = 0; i < t->method_count; ++i) {
        Item *a = t->methods[i];
        if (a->kind != ITEM_TYPE_ALIAS || trait_bind(r, a->name)) continue;
        T *b = type(g, TY_BIND, a->name, NULL); bool copy = false;
        for (int k = 0; k < a->bound_count; ++k) copy |= eq(last(a->bounds[k].trait->name), "Copy");
        b->inner = stand_for(g, a->name, copy, a->span); ADD(r->args, r->arg_count, b);
        Sub s = {NULL, NULL, 0, of, NULL, NULL};
        for (int k = 0; k < a->bound_count; ++k) assume(g, b->inner, inst(g, a->bounds[k].trait, &s), deep + 1);
    }
    Sub *s = trait_sub(g, t, of, r);
    for (int i = 0; i < t->bound_count; ++i) assume(g, inst(g, t->bounds[i].of, s), inst(g, t->bounds[i].trait, s), deep + 1);
}
static bool bound_by(Item *it, const char *param, const char *trait) {
    for (int i = 0; it && i < it->bound_count; ++i) if (it->bounds[i].of->kind == TY_PARAM && eq(it->bounds[i].of->name, param) && (trait ? eq(last(it->bounds[i].trait->name), trait) : callable(it->bounds[i].trait->name))) return true;
    return false;
}
static void assume_all(G *g, Item *it, Sub *s) {
    for (int i = 0; i < it->bound_count; ++i) if (!callable(it->bounds[i].trait->name)) assume(g, inst(g, it->bounds[i].of, s), inst(g, it->bounds[i].trait, s), 0);
}
/* Types of which only the bounds are known, for each parameter of `it`. */
static Sub *stand_ins(G *g, Item *it, T *self, Sub *up, Item *also) {
    Sub *s = fresh(g, it, self, up);
    for (int i = 0; i < it->generic_count; ++i) {
        const char *n = it->generics[i];
        if (bound_by(it, n, "Length__")) s->types[i] = named(g, fmt(g, "61__%s", n), 0, NULL, NULL);  /* some number */
        else if (bound_by(it, n, NULL) || bound_by(also, n, NULL)) {
            Item *f = NEW(Item); f->kind = ITEM_FN; f->check_only = f->is_pub = true; f->span = it->span; f->name = f->c_name = unique(g, NULL, fmt(g, "%s__any%d", n, ++g->serial)); f->source_name = (char *)n; show_as(g, f->name, n);
            s->types[i] = type(g, TY_FNITEM, NULL, NULL); s->types[i]->item = f;
        } else s->types[i] = stand_for(g, n, bound_by(it, n, "Copy") || bound_by(also, n, "Copy"), it->span);
    }
    assume_all(g, it, s);
    for (int i = 0; i < it->bound_count; ++i) if (callable(it->bounds[i].trait->name)) {
        T *of = resolve(inst(g, it->bounds[i].of, s)), *sig = inst(g, it->bounds[i].trait, s);
        if (of->kind != TY_FNITEM || !of->item->check_only || of->item->body) continue;
        Item *f = of->item;
        for (int k = 0; sig->arg_count && k < resolve(sig->args[0])->arg_count; ++k) { Param p = {.name = fmt(g, "a%d__", k), .type = resolve(sig->args[0])->args[k], .span = f->span}; ADD(f->params, f->param_count, p); }
        f->ret_type = sig->inner; Expr *stop = node(g, EXPR_MACRO_CALL, f->span); stop->method_name = stop->str_val = "unreachable"; stop->op = TOK_LPAREN;
        f->body = node(g, EXPR_BLOCK, f->span); f->body->tail_expr = stop; ADD(g->fns, g->fn_count, f); work(g, f, NULL);
    }
    return s;
}
static bool same_shape(Item *a, Item *b) {
    if (a->param_count != b->param_count || a->generic_count != b->generic_count) return false;
    for (int i = 0; i < a->param_count; ++i) if (a->params[i].is_self != b->params[i].is_self || a->params[i].self_ref != b->params[i].self_ref || (a->params[i].self_ref && a->params[i].self_mut != b->params[i].self_mut)) return false;
    return true;
}
/* An impl has what its trait asks for, and nothing else. */
static void check_impl(G *g, Impl *im) {
    Item *it = im->it, *t = im->trait; Sub *mine = stand_ins(g, it, NULL, NULL, NULL);
    T *self = inst(g, im->of, mine); mine->self = self; mine->trait = inst(g, im->ref, mine);
    Sub *its = trait_sub(g, t, self, inst(g, im->ref, mine));
    for (int i = 0; i < t->method_count; ++i) {
        Item *m = t->methods[i], *have = member(it, source(m), m->kind);
        if (!have && (m->kind == ITEM_FN ? !m->body : m->kind == ITEM_CONST ? !m->init_expr : !m->value_type)) error(g, it->span, "CL3007", fmt(g, "`%s` of the trait `%s` is missing", source(m), t->name), NULL);
        if (!have || m->kind != ITEM_FN) continue;
        bool ok = same_shape(m, have); Sub *also = NULL;
        for (int k = 0; ok && k < m->param_count + 1; ++k) {
            T *a = k < m->param_count ? m->params[k].type : m->ret_type, *b = k < m->param_count ? have->params[k].type : have->ret_type;
            if (k < m->param_count && m->params[k].is_self) continue;
            Sub names = {m->generics, NULL, m->generic_count, self, its, NULL};
            Sub *own = also ? also : (also = stand_ins(g, have, self, mine, NULL)); names.types = own->types;
            if (!a != !b && !(resolve(a ? a : b)->kind == TY_TUPLE && !resolve(a ? a : b)->arg_count)) ok = false;
            else if (a && b) { int was = g->d->error_count; T *x = inst(g, a, &names), *y = inst(g, b, own); if (g->d->error_count == was) ok = try_unify(g, x, y) && refs(x) == refs(y); }
        }
        if (!ok) error(g, have->span, "CL3003", fmt(g, "`%s` is not as the trait `%s` has it", source(m), t->name), "The parameters and the result must be the same.");
        else if (m->requires_count || m->ensures_count) error(g, m->span, "CL3003", "a contract in a trait is not carried over to its impls; write it on each of them", source(m));
    }
    for (int i = 0; i < it->method_count; ++i) if (!member(t, source(it->methods[i]), it->methods[i]->kind)) error(g, it->methods[i]->span, "CL3009", fmt(g, "the trait `%s` has no `%s`", t->name, source(it->methods[i])), NULL);
}
/* ---- derives that are written out: the others go part by part without a function ---- */
static void write_generics(StrBuf *b, Item *it, const char *trait) {
    sb_printf(b, "impl");
    for (int i = 0; i < it->generic_count; ++i) sb_printf(b, "%s%s: %s", i ? ", " : "<", it->generics[i], trait);
    sb_printf(b, "%s %s for %s", it->generic_count ? ">" : "", trait, it->name);
    for (int i = 0; i < it->generic_count; ++i) sb_printf(b, "%s%s", i ? ", " : "<", it->generics[i]);
    sb_printf(b, "%s {\n", it->generic_count ? ">" : "");
}
/* A type that derives its `==` and has a path in it. */
static bool holds_paths(G *g, Item *it) {
    for (int i = 0; i < it->field_count; ++i) if (has_paths(g, it->fields[i].type, 0)) return true;
    for (int i = 0; i < it->variant_count; ++i) {
        EnumVariant *v = &it->variants[i];
        for (int k = 0; k < v->tuple_count; ++k) if (has_paths(g, v->tuple_types[k], 0)) return true;
        for (int k = 0; k < v->struct_field_count; ++k) if (has_paths(g, v->struct_fields[k].type, 0)) return true;
    }
    return false;
}
static void write_eq(StrBuf *b, Item *it) {
    write_generics(b, it, "PartialEq"); sb_push_str(b, "fn eq(&self, other: &Self) -> bool { ");
    if (it->kind == ITEM_STRUCT) { sb_push_str(b, "true"); for (int i = 0; i < it->field_count; ++i) sb_printf(b, " && &self.%s == &other.%s", it->fields[i].name, it->fields[i].name); }
    else {
        sb_push_str(b, "match self { ");
        for (int i = 0; i < it->variant_count; ++i) {
            EnumVariant *v = &it->variants[i]; int n = v->tuple_count ? v->tuple_count : v->struct_field_count;
            for (int side = 0; side < 2; ++side) {
                sb_printf(b, "%s::%s", it->name, v->name);
                for (int k = 0; k < n; ++k) { sb_push_str(b, k ? ", " : v->tuple_count ? "(" : " { "); if (!v->tuple_count) sb_printf(b, "%s: ", v->struct_fields[k].name); sb_printf(b, "%c%d", side ? 'q' : 'p', k); }
                sb_printf(b, "%s => %s", !n ? "" : v->tuple_count ? ")" : " }", side ? "true" : "match other { ");
            }
            for (int k = 0; k < n; ++k) sb_printf(b, " && p%d == q%d", k, k);
            sb_push_str(b, it->variant_count > 1 ? ", _ => false }, " : " }, ");
        }
        sb_push_str(b, "}");
    }
    sb_push_str(b, " } }\n");
}
static void write_default(StrBuf *b, Item *it) {
    write_generics(b, it, "Default"); sb_push_str(b, "fn default() -> Self { ");
    if (it->kind == ITEM_ENUM) { for (int i = 0; i < it->variant_count; ++i) if (it->variants[i].is_default) sb_printf(b, "%s::%s", it->name, it->variants[i].name); }
    else if (it->field_count) {
        bool tuple = isdigit((unsigned char)*it->fields[0].name); sb_printf(b, "%s%s", it->name, tuple ? "(" : " { ");
        for (int i = 0; i < it->field_count; ++i) sb_printf(b, "%s%s%sDefault::default()", i ? ", " : "", tuple ? "" : it->fields[i].name, tuple ? "" : ": ");
        sb_push_str(b, tuple ? ")" : " }");
    } else sb_push_str(b, it->name);
    sb_push_str(b, " }\n}\n");
}
static void write_order(StrBuf *b, Item *it, bool total) {
    const char *f = total ? "cmp" : "partial_cmp", *equal = total ? "Ordering::Equal" : "Some(Ordering::Equal)";
    write_generics(b, it, total ? "Ord" : "PartialOrd");
    sb_printf(b, "fn %s(&self, other: &Self) -> %s {\n", f, total ? "Ordering" : "Option<Ordering>");
    if (it->kind == ITEM_STRUCT) for (int i = 0; i < it->field_count; ++i) sb_printf(b, "let c%d = self.%s.%s(&other.%s); if c%d != %s { return c%d; }\n", i, it->fields[i].name, f, it->fields[i].name, i, equal, i);
    else {
        for (int side = 0; side < 2; ++side) {
            sb_printf(b, "let n%d: i64 = match %s { ", side, side ? "other" : "self");
            for (int i = 0; i < it->variant_count; ++i) {
                EnumVariant *v = &it->variants[i]; sb_printf(b, "%s::%s", it->name, v->name);
                for (int k = 0; k < v->tuple_count; ++k) sb_push_str(b, k ? ", _" : "(_");
                for (int k = 0; k < v->struct_field_count; ++k) sb_printf(b, "%s%s: _", k ? ", " : " { ", v->struct_fields[k].name);
                sb_printf(b, "%s => %lld, ", v->tuple_count ? ")" : v->struct_field_count ? " }" : "", it->numbered ? (long long)v->number : (long long)i);
            }
            sb_push_str(b, "};\n");
        }
        sb_printf(b, "if n0 != n1 { return n0.%s(&n1); }\n", f);
        for (int i = 0; i < it->variant_count; ++i) {
            EnumVariant *v = &it->variants[i]; int n = v->tuple_count ? v->tuple_count : v->struct_field_count;
            if (!n) continue;
            for (int side = 0; side < 2; ++side) {
                sb_printf(b, "%s %s { %s::%s%s", side ? "" : "", side ? "match other" : "match self", it->name, v->name, v->tuple_count ? "(" : " { ");
                for (int k = 0; k < n; ++k) { if (k) sb_push_str(b, ", "); if (!v->tuple_count) sb_printf(b, "%s: ", v->struct_fields[k].name); sb_printf(b, "%c%d", side ? 'q' : 'p', k); }
                sb_printf(b, "%s => { ", v->tuple_count ? ")" : " }");
            }
            for (int k = 0; k < n; ++k) sb_printf(b, "let c%d = p%d.%s(q%d); if c%d != %s { return c%d; }\n", k, k, f, k, k, equal, k);
            sb_push_str(b, "} _ => {} } } _ => {} }\n");
        }
    }
    sb_printf(b, "%s\n}\n}\n", equal);
}
/* `derive(Hash)`: what makes the type a key of a HashMap, and what it gives to a Hasher, as in Rust (runtime/clack_std.cl): of an enum with
 * more than one case first the number of the case, as wide as `repr` says. */
static void write_hash(StrBuf *b, Item *it) {
    write_generics(b, it, "Hashed__std");
    for (int feeds = 0; feeds < 2; ++feeds) {
        const char *one = feeds ? "%s%s.hash(to); " : "h = h.mixed__(%s%s.hash_of__()); ";
        sb_push_str(b, feeds ? "fn hash<H__: Hasher__std>(&self, to: &mut H__) { " : "fn hash_of__(&self) -> u64 { ");
        bool as_bytes = false;
        for (int i = 0; feeds && i < it->attr_count; ++i) as_bytes |= eq(it->attrs[i].name, "hash_as");  /* a type of the library that keeps something else than Rust's does */
        if (as_bytes) sb_push_str(b, "self.hash_as__(to); ");
        else if (it->kind == ITEM_STRUCT) {
            if (!feeds) sb_push_str(b, "let mut h: u64 = 1; ");
            for (int i = 0; i < it->field_count; ++i) sb_printf(b, one, "self.", it->fields[i].name);
            if (!feeds) sb_push_str(b, "h");
        } else {
            sb_push_str(b, "match self { ");
            for (int i = 0; i < it->variant_count; ++i) {
                EnumVariant *v = &it->variants[i]; int n = v->tuple_count ? v->tuple_count : v->struct_field_count; char at[16];
                sb_printf(b, "%s::%s", it->name, v->name);
                for (int k = 0; k < n; ++k) { sb_push_str(b, k ? ", " : v->tuple_count ? "(" : " { "); if (!v->tuple_count) sb_printf(b, "%s: ", v->struct_fields[k].name); sb_printf(b, "p%d", k); }
                sb_printf(b, "%s => { ", !n ? "" : v->tuple_count ? ")" : " }");
                if (!feeds) sb_printf(b, "let mut h: u64 = %d; ", i + 11);
                else if (it->variant_count > 1) sb_printf(b, "to.write_%s(%lld); ", it->repr ? it->repr : "isize", it->numbered ? (long long)v->number : (long long)i);
                for (int k = 0; k < n; ++k) { snprintf(at, sizeof at, "%d", k); sb_printf(b, one, "p", at); }
                sb_push_str(b, feeds ? "} " : "h } ");
            }
            sb_push_str(b, "} ");
        }
        sb_push_str(b, "} ");
    }
    sb_push_str(b, "}\n");
}
/* Reads items that are written here; they are said to be at `at`. */
static ModuleAst *read_items(G *g, const char *s, size_t n, Span at) {
    SourceFile sf = {.id = at.file_id, .path = "derive", .data = (char *)s, .len = n}; TokenList tokens = {0};
    if (!clack_lex(g->a, &sf, false, &tokens, g->d)) { clack_token_list_free(&tokens); return NULL; }
    for (int i = 0; i < tokens.count; ++i) tokens.items[i].span = at;
    ModuleAst *m = clack_parse(g->a, &tokens, at.file_id, "derive", g->d);
    clack_token_list_free(&tokens);
    return m;
}
static void add_impl(G *g, Item *it) {
    Impl *im = NEW(Impl); im->it = it; im->of = it->target_ref; im->ref = it->trait_ref;
    for (int i = 0; i < it->method_count; ++i) if (!it->methods[i]->source_name) it->methods[i]->source_name = it->methods[i]->name;
    if (it->trait_ref && it->span.file_id != g->library_file && (eq(last(it->trait_ref->name), "Sum") || eq(last(it->trait_ref->name), "Product")))
        for (int i = 0; i < it->method_count; ++i) if (eq(source(it->methods[i]), "sum") || eq(source(it->methods[i]), "product")) it->methods[i]->source_name = eq(source(it->methods[i]), "sum") ? "add_up__" : "times__";  /* what the library has them as */
    if (it->trait_ref) {
        im->trait = trait_named(g, it->trait_ref->name);
        if (!im->trait) { error(g, it->trait_ref->span, "CL3003", "there is no trait of this name", it->trait_ref->name); return; }
        im->ref = whole_trait(g, im->trait, it->trait_ref, im->of);
        for (List *l = get(g, &g->by_trait, im->trait->name); l; l = l->next) {
            if (l->im->assumed || resolve(im->of)->kind == TY_PARAM || resolve(l->im->of)->kind == TY_PARAM) continue;
            Sub *a = fresh(g, it, NULL, NULL), *b = fresh(g, l->im->it, NULL, NULL); bool was = g->trailing; int mark = g->trail_count; g->trailing = true;
            bool twice = unify(g, inst(g, im->of, a), inst(g, l->im->of, b)) && refs(im->of) == refs(l->im->of) && unify(g, inst(g, im->ref, a), inst(g, l->im->ref, b)); undo(g, mark); g->trailing = was;
            twice &= written_for(im, l->im->of, l->im->ref) && (resolve(im->of)->kind != TY_REF || resolve(l->im->of)->kind != TY_REF || resolve(im->of)->is_mut == resolve(l->im->of)->is_mut);
            if (twice && !it->bound_count && !from_std(g, it)) error(g, it->span, "CL3002", fmt(g, "`%s` is implemented twice for `%s`", im->trait->name, shown(g, im->of)), NULL);
        }
    } else im->library = it->span.file_id == g->library_file && it->method_count && it->methods[0]->kind == ITEM_FN && !it->methods[0]->body;
    if (it->span.file_id != g->library_file) { T *of = resolve(im->of); if (!im->trait && of->kind != TY_PARAM && !type_item(g, of)) error(g, it->span, "CL3003", "only a type of this program can have methods of its own; use a trait", shown(g, of)); }
    known_impl(g, im);
}
static void ask_all(G *g) {  /* every generic item once with stand-ins, and every impl once */
    int count = g->impl_count;
    for (int i = 0; i < g->p->struct_count + g->p->enum_count; ++i) {
        Item *it = i < g->p->struct_count ? g->p->all_structs[i] : g->p->all_enums[i - g->p->struct_count];
        if (!it->generic_count || it->span.file_id == g->library_file) continue;
        Sub *s = stand_ins(g, it, NULL, NULL, NULL); T *t = named(g, it->name, 0, NULL, NULL); t->args = s->types; t->arg_count = s->count; type_copy(g, t);
    }
    for (int i = 0; i < g->p->fn_count; ++i) {
        Item *fn = g->p->all_fns[i];
        if (fn->is_method || !fn->generic_count || !fn->body || fn->span.file_id == g->library_file) continue;
        g->fn = fn; fn_copy(g, fn, stand_ins(g, fn, NULL, NULL, NULL), NULL, false, NULL, fn->span);
    }
    for (int i = 0; i < count; ++i) {
        Impl *im = g->impls[i]; Item *it = im->it;
        if (it->span.file_id == g->library_file) continue;
        if (im->trait) check_impl(g, im);
        if (g->d->error_count) continue;
        Sub *up = stand_ins(g, it, NULL, NULL, NULL); T *self = inst(g, im->of, up); up->self = self; up->trait = im->ref ? inst(g, im->ref, up) : NULL;
        for (int k = 0; im->trait && k < im->trait->bound_count; ++k) {  /* of itself, and of `M` in `trait Real<M: Model>` */
            g->fn = NULL; g->self = self; Sub *is = trait_sub(g, im->trait, self, whole_trait(g, im->trait, up->trait, self)); struct Bound *asks = &im->trait->bounds[k];
            require(g, inst(g, asks->of, is), inst(g, asks->trait, is), it->span, im->trait->name);
        }
        for (int k = 0; k < it->method_count; ++k) {
            Item *m = it->methods[k];
            if (m->kind != ITEM_FN) continue;
            Sub *s = stand_ins(g, m, self, up, NULL); g->fn = m;
            if (!it->generic_count && !m->generic_count && nominal(g, self) && !in_box(m)) continue;  /* it is its own copy */
            fn_copy(g, m, s, self, false, im->trait ? im->trait->name : NULL, m->span);
        }
    }
    for (int i = 0; i < g->p->trait_count; ++i) {
        Item *t = g->p->all_traits[i]; bool some = false;
        for (int k = 0; k < t->method_count; ++k) some |= t->methods[k]->kind == ITEM_FN && t->methods[k]->body;
        if (!some || t->span.file_id == g->library_file) continue;
        T *self = stand_for(g, "Self", false, t->span); Sub *up = stand_ins(g, t, self, NULL, NULL);
        T *r = named(g, t->name, 0, NULL, NULL); r->args = up->types; r->arg_count = up->count; assume(g, self, r, 0);
        for (int k = 0; k < t->method_count; ++k) if (t->methods[k]->kind == ITEM_FN && t->methods[k]->body) {
            Item *m = t->methods[k]; Sub *s = stand_ins(g, m, self, up, NULL); g->fn = m; fn_copy(g, m, s, self, false, t->name, m->span);
        }
    }
}
/* Whether an item is used as it is written, and not only through copies. */
static bool as_written(G *g, Item *it) { return !it->generic_count && it->span.file_id != g->library_file; }
/* `fmt::Result`, `std::fmt::Formatter`, `cmp::Ordering`: what the library of this file has, by its path. */
static void library_names(G *g, ModuleAst *m) {
    static const struct { const char *path, *name; } all[] = {{"fmt::Formatter", "Formatter"}, {"fmt::Error", "FmtError"}, {"cmp::Ordering", "Ordering"},
        {"num::ParseIntError", "ParseIntError"}, {"num::ParseFloatError", "ParseFloatError"}, {"num::IntErrorKind", "IntErrorKind"}, {"num::TryFromIntError", "TryFromIntError"}, {"str::ParseBoolError", "ParseBoolError"},
        {"array::TryFromSliceError", "TryFromSliceError"}, {"convert::Infallible", "Infallible"}, {"boxed::Box", "Box"}, {"marker::PhantomData", "PhantomData"}};
    for (int i = 0; i < m->type_count; ++i) {
        T *t = m->types[i]; const char *n = t->name;
        if (t->kind != TY_NAMED || !n) continue;
        if (!strncmp(n, "std::", 5) || !strncmp(n, "core::", 6)) n = strstr(n, "::") + 2;
        if (eq(n, "fmt::Result")) { t->name = "Result"; t->args = NULL; t->arg_count = 0; ADD(t->args, t->arg_count, unit(g)); ADD(t->args, t->arg_count, named(g, "FmtError", 0, NULL, NULL)); continue; }
        if ((eq(n, "vec::IntoIter") || eq(n, "vec::Drain")) && t->arg_count == 1) t->name = "Vec";
        if (eq(n, "Box") && t->arg_count == 1 && t->args[0]->kind == TY_NAMED && eq(t->args[0]->name, "str")) { t->name = "String"; t->args = NULL; t->arg_count = 0; continue; }
        if (eq(n, "Box") && t->arg_count == 1 && t->args[0]->kind == TY_SLICE) { t->name = "Vec"; t->args[0] = t->args[0]->inner; continue; }
        if (eq(n, "slice::Iter") && t->arg_count == 1) *t = *ref(g, named(g, "Vec", 1, t->args[0], NULL), false);
        for (size_t k = 0; k < sizeof(all) / sizeof(*all); ++k) if (eq(n, all[k].path)) t->name = (char *)all[k].name;
    }
    for (int i = 0; i < m->path_count; ++i) {
        Expr *e = m->paths[i];
        if (e->path_len > 1 && (eq(e->path_segs[0], "std") || eq(e->path_segs[0], "core") || eq(e->path_segs[0], "alloc")) && (g->h->fn(g->h->sema, NULL, e) || g->h->constant(g->h->sema, NULL, e))) continue;  /* it has its own name now */
        while (e->path_len > 2 && (eq(e->path_segs[0], "std") || eq(e->path_segs[0], "core"))) { ++e->path_segs; --e->path_len; }
        if (e->path_len == 2 && eq(e->path_segs[0], "fmt") && eq(e->path_segs[1], "Error")) { e->path_len = 0; e->kind = EXPR_IDENT; e->str_val = "FmtError"; }
        if (e->path_len == 2 && eq(e->path_segs[0], "marker") && eq(e->path_segs[1], "PhantomData")) { e->path_len = 0; e->kind = EXPR_IDENT; e->str_val = "PhantomData"; }
        if (e->path_len == 3 && eq(e->path_segs[0], "cmp") && eq(e->path_segs[1], "Ordering")) { ++e->path_segs; --e->path_len; e->str_val = fmt(g, "Ordering::%s", e->path_segs[1]); }
    }
}
/* Whether a type, as it is written, can hold no reference that a `&self` without a lifetime of its own gives: `Option<Self::Item>`. */
static bool gives_own(const T *t, const Item *f, const Item *in) {
    if (!t) return true;
    if (t->kind == TY_ASSOC || t->kind == TY_PARAM) return true;
    if (t->kind != TY_NAMED && t->kind != TY_TUPLE) return false;
    for (int i = 0; i < t->arg_count; ++i) if (!gives_own(t->args[i], f, in)) return false;
    if (t->kind == TY_TUPLE || !strncmp(t->name, "Self::", 6)) return true;
    for (int i = 0; i < f->generic_count; ++i) if (eq(f->generics[i], t->name)) return true;
    for (int i = 0; in && i < in->generic_count; ++i) if (eq(in->generics[i], t->name)) return true;
    return eq(t->name, "Option") || eq(t->name, "Result") || eq(t->name, "Vec") || eq(t->name, "String") || eq(t->name, "bool") || eq(t->name, "char") || integer(t->name) || is_float(t->name);
}
/* A `static` is one value that everyone sees: `fn make() -> T { init }`, and `fn cell() -> &'static T`, for which codegen_c.c keeps
 * what make() gave the first time. Numbers and texts nobody can change stay constants. */
static void make_cell(G *g, Item *it) {
    T *t = it->value_type;
    if (it->kind != ITEM_STATIC || !it->init_expr || !t || (t->name && clack_is_sync_type(t->name))) return;  /* the runtime keeps a Semaphore */
    if (!it->per_thread && !it->is_mut_static && (t->kind != TY_NAMED || integer(t->name) || is_float(t->name) || eq(t->name, "bool") || eq(t->name, "char")) && t->kind != TY_TUPLE) return;
    Item *make = NEW(Item), *cell = NEW(Item); Expr *in = it->init_expr;
    if (is(t, "LazyLock__std") && in->kind == EXPR_CALL && in->arg_count == 1 && eq(name_of(callee(in)), "new")) {  /* `LazyLock::new(|| ..)`: the static itself is made that late */
        Item *of = NEW(Item); Expr *f = in->args[0], *run = f->kind == EXPR_CLOSURE ? f->rhs : call_expr(g, f, NULL, f->span);
        of->kind = ITEM_FN; of->span = it->span; of->module = it->module; of->package = it->package; of->is_pub = it->is_pub; of->ret_type = t->arg_count ? t->args[0] : NULL;
        of->name = fmt(g, "lazy__%s", it->name); of->source_name = it->source_name ? it->source_name : it->name;
        of->body = run->kind == EXPR_BLOCK ? run : node(g, EXPR_BLOCK, it->span); if (of->body != run) of->body->tail_expr = run;
        ADD(g->p->all_fns, g->p->fn_count, of);
        Expr *n = name_expr(g, of->name, it->span); n->names_item = true;
        it->init_expr = call_expr(g, path_expr(g, "LazyLock__std", "made__", it->span), call_expr(g, n, NULL, it->span), it->span);
    }
    make->kind = ITEM_FN; make->for_static = !it->per_thread; make->span = it->span; make->module = it->module; make->package = it->package; make->is_pub = it->is_pub; make->ret_type = t;
    make->name = fmt(g, "make__%s", it->name); make->source_name = it->source_name ? it->source_name : it->name;
    *cell = *make; cell->name = fmt(g, "cell__%s", it->name); cell->is_cell = true; cell->per_thread = it->per_thread; cell->ret_type = ref(g, t, it->is_mut_static);
    make->body = node(g, EXPR_BLOCK, it->span); make->body->tail_expr = it->init_expr;
    Expr *f = name_expr(g, make->name, it->span); f->names_item = true;
    cell->body = node(g, EXPR_BLOCK, it->span); cell->body->tail_expr = unary(g, TOK_AMP, it->is_mut_static, call_expr(g, f, NULL, it->span));
    it->init_expr = NULL; it->cell = cell;
    ADD(g->p->all_fns, g->p->fn_count, make); ADD(g->p->all_fns, g->p->fn_count, cell);
}
/* The function that an attribute of serde names, for these types of its first two arguments and of what it gives. */
static Item *serde_copy(G *g, Item *fn, T *a, T *b, T *ret, Span at) {
    if (!fn || !fn->generic_count) return fn;
    Sub *s = fresh(g, fn, NULL, NULL);
    if (b && fn->param_count > 1) try_unify(g, inst(g, fn->params[1].type, s), b);
    if (a && fn->param_count) try_unify(g, inst(g, fn->params[0].type, s), a);
    if (ret && fn->ret_type) { T *r = resolve(inst(g, fn->ret_type, s)); if (is(r, "Result") && r->arg_count) try_unify(g, r->args[0], ret); }
    for (int i = 0; i < fn->bound_count; ++i) oblige(g, inst(g, fn->bounds[i].of, s), inst(g, fn->bounds[i].trait, s), at, source(fn));
    return fn_copy(g, fn, s, NULL, false, NULL, at);
}
/* `#[serde(default)]`, without a function. */
static bool says_default(const StructField *f) {
    for (int i = 0; i < f->attr_count; ++i) if (eq(f->attrs[i].name, "serde") && f->attrs[i].arg)
        for (const char *c = strstr(f->attrs[i].arg, "default"); c; c = strstr(c + 1, "default")) {
            const char *after = c + 7; while (*after == ' ') ++after;
            if ((c == f->attrs[i].arg || !(isalnum((unsigned char)c[-1]) || c[-1] == '_' || c[-1] == '"')) && (!*after || *after == ',')) return true;
        }
    return false;
}
/* `skip_serializing_if = "HashMap::is_empty"`: a method of a type of the library. */
static Item *skips(G *g, StructField *f, T *of) {
    for (int i = 0; i < f->attr_count; ++i) if (eq(f->attrs[i].name, "serde") && f->attrs[i].arg) {
        const char *c = strstr(f->attrs[i].arg, "skip_serializing_if"); if (!c || !(c = strchr(c, '"'))) continue;
        size_t len = strcspn(++c, "\""); const char *n = NULL; for (size_t k = 0; k + 1 < len; ++k) if (c[k] == ':' && c[k + 1] == ':') n = c + k + 2;
        Found d; bool natural; if (!n) continue;
        if (find_method(g, of, arena_strndup(g->a, n, (size_t)(c + len - n)), NULL, &d) && d.im && !d.im->assumed && in_library(g, d.fn) && d.fn->param_count == 1) return meant(g, d.fn, d.im, fresh(g, d.fn, of, d.sub), of, NULL, f->span, &natural);
    }
    return NULL;
}
static void serde_fields(G *g, StructField *f, int n) {
    T *to = named(g, "JsonWriter__", 0, NULL, NULL), *from = named(g, "JsonReader__", 0, NULL, NULL);
    for (int i = 0; i < n; ++i) {
        T *lent = ref(g, f[i].type, false);
        f[i].skip_if = serde_copy(g, f[i].skip_if, lent, NULL, NULL, f[i].span);
        f[i].write_fn = serde_copy(g, f[i].write_fn, lent, to, NULL, f[i].span);
        f[i].read_fn = serde_copy(g, f[i].read_fn, from, NULL, f[i].type, f[i].span);
        f[i].default_fn = serde_copy(g, f[i].default_fn, NULL, NULL, f[i].type, f[i].span);
        Found d; bool natural; T *of = resolve(f[i].type);  /* a map of the library: nothing else may ask for its `default` */
        if (!f[i].skip_if && type_item(g, of) && in_library(g, type_item(g, of))) f[i].skip_if = skips(g, &f[i], of);
        if (!f[i].default_fn && says_default(&f[i]) && type_item(g, of) && !element(of) && !text(of) && find_method(g, of, "default", named(g, "Default", 0, NULL, NULL), &d) && d.im && !d.im->assumed && in_library(g, d.fn))
            f[i].default_fn = meant(g, d.fn, d.im, fresh(g, d.fn, of, d.sub), of, NULL, f[i].span, &natural);
    }
}
/* Whether a type that has parameters is part of this one. */
static bool holds_generic(G *g, T *t) {
    if (!t) return false;
    Item *it = t->kind == TY_NAMED && t->arg_count ? type_item(g, t) : NULL; if (it && it->generic_count) return true;
    for (int i = 0; i < t->arg_count; ++i) if (holds_generic(g, t->args[i])) return true;
    return holds_generic(g, t->inner);
}
/* `impl Hash for T { fn hash<H: Hasher>(..) {..} }`: what the library's own trait asks for, and the word that it is there. */
static void hashed_by_hand(G *g) {
    SemaProgram *p = g->p; bool there = false; int count = p->impl_count;
    for (int i = 0; i < p->trait_count; ++i) there |= eq(p->all_traits[i]->name, "Hashed__std");
    for (int i = 0; there && i < count; ++i) {
        Item *im = p->all_impls[i], *says; if (!im->trait_ref || !eq(last(im->trait_ref->name), "Hash") || !im->method_count) continue;
        says = NEW(Item); *says = *im; says->methods = NULL; says->method_count = 0; ADD(p->all_impls, p->impl_count, says);
        im->trait_ref = named(g, "Hashed__std", 0, NULL, NULL); im->trait_name = "Hashed__std";
    }
}
void clack_generics(Arena *arena, SourceSet *ss, SemaProgram *p, const GenericHost *h, DiagList *d) {
    G all = {.a = arena, .d = d, .p = p, .h = h, .files = ss, .library_file = -2}, *g = &all;
    shown_names = NULL;
    for (int i = 0; i < ss->count; ++i) if (ss->files[i].in_memory && eq(ss->files[i].path, "clack/traits.cl")) g->library_file = p->traits_file = ss->files[i].id;
    kept_types(g);
    for (int i = 0; i < p->module_count; ++i) library_names(g, p->modules[i]);
    hashed_by_hand(g);
    for (int i = 0; i < p->impl_count + p->trait_count; ++i) {
        Item *it = i < p->impl_count ? p->all_impls[i] : p->all_traits[i - p->impl_count];
        for (int k = 0; k < it->method_count; ++k) { Item *f = it->methods[k]; T *self = f->param_count && f->params[0].is_self ? plain(f->params[0].type) : NULL; f->self_in_box = is(self, "Box") || (self && shares(self)); }
    }
    for (int i = 0; i < p->struct_count + p->enum_count; ++i) {
        Item *it = i < p->struct_count ? p->all_structs[i] : p->all_enums[i - p->struct_count];
        *slot(g, &g->types, it->name, true) = it; *slot(g, &g->names, fmt(g, "type::%s", it->name), true) = it;
    }
    for (int i = 0; i < p->fn_count; ++i) if (p->all_fns[i]->span.file_id == g->library_file) p->all_fns[i]->is_pub = true;  /* a package can use them, too */
    for (int i = 0; i < p->trait_count; ++i) {
        Item *t = p->all_traits[i]; Item **at = (Item **)slot(g, &g->traits, t->name, true);
        if (*at) { if ((*at)->span.file_id != g->library_file && t->span.file_id != g->library_file) error(g, t->span, "CL3002", "two traits have this name; rename one", t->name); if ((*at)->span.file_id != g->library_file) continue; }
        *at = t;
        for (int k = 0; k < t->method_count; ++k) if (!t->methods[k]->source_name) t->methods[k]->source_name = t->methods[k]->name;
    }
    for (int i = 0; i < p->impl_count; ++i) {
        Item *im = p->all_impls[i], *tr = im->trait_ref ? trait_named(g, im->trait_ref->name) : NULL;
        for (int k = 0; k < im->method_count; ++k) {
            Item *f = im->methods[k], *m = tr && f->kind == ITEM_FN ? member(tr, f->name, ITEM_FN) : NULL;
            f->gives_own = gives_own(f->ret_type, f, im) || (m && gives_own(m->ret_type, m, tr));
        }
    }
    for (int i = 0; i < p->trait_count; ++i) for (int k = 0; k < p->all_traits[i]->method_count; ++k) { Item *f = p->all_traits[i]->methods[k]; f->gives_own = gives_own(f->ret_type, f, p->all_traits[i]); }
    for (int i = 0; i < p->const_count; ++i) make_cell(g, p->all_consts[i]);
    for (int i = 0; i < p->fn_count; ++i) { Item *f = p->all_fns[i]; if (!f->is_method) *slot(g, &g->names, fmt(g, "::%s", f->name), true) = f; }
    for (int i = 0; i < p->const_count; ++i) *slot(g, &g->names, fmt(g, "::%s", p->all_consts[i]->name), true) = p->all_consts[i];
    /* What an impl for a type of the program has stays its method, under a name of its own. */
    for (int i = 0; i < p->impl_count; ++i) {
        Item *im = p->all_impls[i]; T *of = im->target_ref;
        if (of && of->kind == TY_NAMED && type_item(g, of) && !textual(g, of)) for (int k = 0; k < im->method_count && !im->generic_count; ++k) if (im->methods[k]->kind == ITEM_FN && !im->methods[k]->generic_count && im->span.file_id != g->library_file) {
            Item *m = im->methods[k]; char *was = m->name; m->source_name = was;
            if (get(g, &g->names, fmt(g, "%s::%s", of->name, was)) && im->trait_ref) m->name = fmt(g, "%s__%s", was, last(im->trait_ref->name));
            m->name = im->trait_ref ? unique(g, of->name, m->name) : m->name; *slot(g, &g->names, fmt(g, "%s::%s", of->name, m->name), true) = m; show_as(g, m->name, was);
        }
        add_impl(g, im);
    }
    for (int i = 0; i < p->struct_count + p->enum_count; ++i) {
        Item *it = i < p->struct_count ? p->all_structs[i] : p->all_enums[i - p->struct_count]; StrBuf b = {0};
        if (derives(it, "Default")) {
            bool some = it->kind == ITEM_STRUCT; for (int k = 0; k < it->variant_count; ++k) some |= it->variants[k].is_default;
            if (!some) error(g, it->span, "CL3003", "`Default` needs a variant with #[default]", it->source_name);
            write_default(&b, it);
        }
        if (derives(it, "PartialOrd")) write_order(&b, it, false);
        if (derives(it, "Ord")) write_order(&b, it, true);
        if (derives(it, "PartialEq") && !it->is_text && holds_paths(g, it)) write_eq(&b, it);
        if (derives(it, "Hash") && !it->is_text && trait_named(g, "Hashed__std")) write_hash(&b, it);
        ModuleAst *m = b.len ? read_items(g, b.data, b.len, it->span) : NULL;
        for (int k = 0; m && k < m->item_count; ++k) { for (int q = 0; q < m->items[k]->method_count; ++q) { Item *f = m->items[k]->methods[q]; f->module = it->module; f->package = it->package; f->source_name = f->name; } m->items[k]->generic_count = it->generic_count; add_impl(g, m->items[k]); if (!it->generic_count) for (int q = 0; q < m->items[k]->method_count; ++q) { Item *f = m->items[k]->methods[q]; f->is_method = true; if (f->generic_count) continue; f->name = f->c_name = unique(g, it->name, f->name); Item *o = owner_impl(g, it->name); ADD(o->methods, o->method_count, f); ADD(g->fns, g->fn_count, f); work(g, f, named(g, it->name, 0, NULL, NULL)); } }
        sb_free(&b);
    }
    if (d->error_count) return;
    ask_all(g);
    /* What runs: every function as it is written, and what those lead to. */
    for (int i = 0; i < p->const_count && !d->error_count; ++i) { Item *c = p->all_consts[i]; g->fn = c; g->self = NULL; g->env = NULL; if (c->init_expr) { g->late = NULL; g->late_count = 0; give(g, c->init_expr, inst(g, c->value_type, NULL)); solve(g); } }
    for (int i = 0; i < p->fn_count; ++i) { Item *f = p->all_fns[i]; if (!f->is_method && f->body && as_written(g, f)) work(g, f, NULL); }
    for (int i = 0; i < p->impl_count; ++i) {
        Item *im = p->all_impls[i];
        if (!as_written(g, im) || !im->target_ref || !type_item(g, im->target_ref) || textual(g, im->target_ref)) continue;
        T *self = inst(g, im->target_ref, NULL);
        if (type_item(g, self)->generic_count) continue;
        for (int k = 0; k < im->method_count; ++k) if (im->methods[k]->kind == ITEM_FN && im->methods[k]->body && !im->methods[k]->generic_count && !in_box(im->methods[k])) work(g, im->methods[k], self);
    }
    drain(g);
    for (int i = 0; i < p->struct_count + p->enum_count; ++i) {  /* what the program's own types are made of */
        Item *it = i < p->struct_count ? p->all_structs[i] : p->all_enums[i - p->struct_count];
        if (!it->generic_count && !in_library(g, it)) { want_type(g, it); it->wanted = false; }
    }
    /* What runs without a call: `drop`, and what a type has of its own for `{:?}`, `==` and `clone` where it is part of another. */
    static const struct { const char *trait, *method; } unasked[] = {{"Drop", "drop"}, {"Debug", "debug__text"}, {"PartialEq", "eq"}, {"Clone", "clone"}, {"Ord", "cmp"}, {"Serialize", "serialize"}, {"Deserialize", "deserialize"}};
    int given = p->struct_count + p->enum_count; bool given_tests = clack_cfg.given; for (int i = 0; clack_cfg.test && i < p->fn_count; ++i) given_tests |= p->all_fns[i]->is_test && p->all_fns[i]->param_count;
    for (int i = 0; given_tests && i < p->fn_count; ++i) {  /* a parameter that the test does not use is made all the same */
        Item *fn = p->all_fns[i];
        if (fn->is_test && fn->generic_count && !fn->package) error(g, fn->span, "CL3003", "a test cannot be generic: nothing says for which type to run it. Write the type", fn->source_name);
        if (!fn->generic_count && !in_library(g, fn) && (fn->is_test || (clack_cfg.given && (fn->requires_count || fn->ensures_count)))) for (int k = 0; k < fn->param_count; ++k) if (fn->params[k].type && !fn->params[k].is_self) conc(g, inst(g, fn->params[k].type, NULL));
    }
    for (int structs = 0, enums = 0, i = 0; !d->error_count;) {
        Item *it;
        if (i < given) { it = i < p->struct_count ? p->all_structs[i] : p->all_enums[i - p->struct_count]; ++i; if (in_library(g, it)) continue; }
        else if (structs < g->struct_count) it = g->structs[structs++];
        else if (enums < g->enum_count) it = g->enums[enums++];
        else {
            it = NULL;  /* those of the library that have come to be used by now */
            for (int k = 0; k < given && !it; ++k) { Item *l = k < p->struct_count ? p->all_structs[k] : p->all_enums[k - p->struct_count]; if (l->wanted && !l->is_called) (it = l)->is_called = true; }
            if (!it) { int had = g->struct_count + g->enum_count, left = 0; drain(g); for (int k = 0; k < given; ++k) { Item *l = k < p->struct_count ? p->all_structs[k] : p->all_enums[k - p->struct_count]; left += l->wanted && !l->is_called; } if (g->struct_count + g->enum_count == had && !left) break; continue; }
        }
        if (it->generic_count || it->check_only) continue;
        T *of = i <= given && it->target_ref ? it->target_ref : named(g, it->name, 0, NULL, NULL); bool natural;
        /* A type that is only named in a field is made by reading JSON: its copy is needed now, with what it has of its own. */
        for (int k = 0; k < it->field_count; ++k) conc(g, it->fields[k].type);
        for (int k = 0; k < it->variant_count; ++k) {
            for (int q = 0; q < it->variants[k].tuple_count; ++q) conc(g, it->variants[k].tuple_types[q]);
            for (int q = 0; q < it->variants[k].struct_field_count; ++q) conc(g, it->variants[k].struct_fields[q].type);
        }
        if (trait_named(g, "Serializer")) { serde_fields(g, it->fields, it->field_count); for (int k = 0; k < it->variant_count; ++k) serde_fields(g, it->variants[k].struct_fields, it->variants[k].struct_field_count); }
        for (int q = 0; q < 7; ++q) {
            if (q == 4 && derives(it, "Ord")) continue;  /* part by part, as the language compares it by itself */
            if (q > 4 && !trait_named(g, "Serializer")) break;
            Found f; T *tr = named(g, unasked[q].trait, 0, NULL, NULL);
            if (q == 2) { tr->args = arena_alloc(g->a, sizeof(T *)); tr->args[0] = of; tr->arg_count = 1; }
            if (!find_method(g, of, unasked[q].method, tr, &f) || !f.im || f.im->assumed || f.im->library) continue;
            if (q > 4 && implements(g, of, tr, NULL, NULL) == NO) continue;  /* a Map of senders: what is in it has no JSON, and nobody asked for it */
            Item *own = member(f.im->it, unasked[q].method, ITEM_FN);
            Sub *with = fresh(g, f.fn, of, f.sub); if (q > 4 && with->count) with->types[0] = named(g, q == 5 ? "JsonWriter__" : "JsonReader__", 0, NULL, NULL);
            Item *fn = meant(g, f.fn, f.im, with, of, own ? NULL : tr, it->span, &natural);
            if (q == 0) it->on_drop = fn; else if (q == 1) it->on_debug = fn; else if (q == 2) it->on_eq = fn; else if (q == 3) it->on_clone = fn; else if (q == 4) it->on_order = fn; else if (q == 5) it->on_write = fn; else it->on_read = fn;
            if (q == 0 && it->is_copy) error(g, it->span, "CL3003", "a type that has a `Drop` cannot be `Copy`", it->source_name);
            if (q == 0 && it->is_repr_c) error(g, it->span, "CL3003", "a type that has a `Drop` cannot be laid out for C", it->source_name);
        }
        static const char *const holds[][2] = {{"HashMap", "insert"}, {"HashSet", "insert"}, {"BTreeMap", "insert"}, {"BTreeSet", "insert"}, {"BinaryHeap", "push"}, {"VecDeque", "push_back"}};
        for (size_t q = 0; given_tests && it->target_ref && q < sizeof(holds) / sizeof(*holds); ++q) {  /* made for a test with parameters (proptest.h) */
            Found f; size_t n = strlen(holds[q][0]);
            if (strncmp(it->target_ref->name, holds[q][0], n) || strcmp(it->target_ref->name + n, "__std") || !find_method(g, of, holds[q][1], NULL, &f)) continue;
            it->on_put = meant(g, f.fn, f.im, fresh(g, f.fn, of, f.sub), of, NULL, it->span, &natural);
        }
    }
    if (d->error_count) return;
    /* `{:?}` of a `dyn` that is part of something else, as in a list. */
    for (Dyn *y = g->dyns; y; y = y->next) for (int k = 0; y->type->kind == TY_DYN && k < y->type->arg_count; ++k) {
        Item *t = trait_named(g, y->type->args[k]->name), *of = trait_named(g, "Debug"); T *ref_ = t == of ? y->type->args[k] : NULL;
        for (int q = 0; t && !ref_ && q < t->bound_count; ++q) if (trait_named(g, t->bounds[q].trait->name) == of) ref_ = t->bounds[q].trait;
        if (ref_) for (int way = 0; way < 3; ++way) if (y->item[way]) y->item[way]->on_debug = dyn_fn(g, y->type, way, member(of, "debug__text", ITEM_FN), ref_);
        if (ref_) break;
    }
    drain(g);
    if (d->error_count) return;
    dispatch(g); drain(g); answer(g);
    if (d->error_count) return;
    /* Signatures and fields, which others read as they were written until now. */
    for (int i = 0; i < p->fn_count + g->fn_count; ++i) {
        Item *f = i < p->fn_count ? p->all_fns[i] : g->fns[i - p->fn_count];
        if (i < p->fn_count && (!as_written(g, f) || !f->body)) continue;
        if (f->of_impl && (f->of_impl->generic_count || !type_item(g, f->target_ref) || textual(g, f->target_ref) || type_item(g, f->target_ref)->generic_count)) continue;
        T *was = g->self; g->self = f->target_ref; g->of_trait = f->trait_ref;
        for (int k = 0; k < f->param_count; ++k) if (f->params[k].type) f->params[k].type = conc(g, inst(g, f->params[k].type, NULL));
        f->ret_type = conc(g, inst(g, f->ret_type, NULL)); g->self = was;
    }
    for (int i = 0; i < p->extern_fn_count; ++i) {  /* `fn get() -> &'static Arc<T>;` of C */
        Item *f = p->all_extern_fns[i]; if (f->body || !as_written(g, f)) continue;
        for (int k = 0; k < f->param_count; ++k) if (holds_generic(g, f->params[k].type)) f->params[k].type = conc(g, inst(g, f->params[k].type, NULL));
        if (holds_generic(g, f->ret_type)) f->ret_type = conc(g, inst(g, f->ret_type, NULL));
    }
    for (int i = 0; i < p->struct_count + p->enum_count + g->enum_count; ++i) {
        Item *it = i < p->struct_count ? p->all_structs[i] : i < p->struct_count + p->enum_count ? p->all_enums[i - p->struct_count] : g->enums[i - p->struct_count - p->enum_count];
        if (it->generic_count || (in_library(g, it) && i < p->struct_count + p->enum_count && !it->wanted)) continue;
        for (int k = 0; k < it->field_count; ++k) it->fields[k].type = conc(g, it->fields[k].type);
        for (int k = 0; k < it->variant_count; ++k) {
            for (int q = 0; q < it->variants[k].tuple_count; ++q) it->variants[k].tuple_types[q] = conc(g, it->variants[k].tuple_types[q]);
            for (int q = 0; q < it->variants[k].struct_field_count; ++q) it->variants[k].struct_fields[q].type = conc(g, it->variants[k].struct_fields[q].type);
        }
    }
    for (int i = 0; i < p->const_count + g->const_count; ++i) { Item *c = i < p->const_count ? p->all_consts[i] : g->consts[i - p->const_count]; g->fn = c; finish(g, c->init_expr); c->value_type = conc(g, c->value_type); }
    /* The program without what copies are made of. */
    Item **fns = NULL, **impls = NULL, **structs = NULL, **enums = NULL; int fn_count = 0, impl_count = 0, struct_count = 0, enum_count = 0;
    for (int i = 0; i < p->impl_count; ++i) {
        Item *im = p->all_impls[i], *n;
        if (!as_written(g, im) || !type_item(g, im->target_ref) || textual(g, im->target_ref) || type_item(g, im->target_ref)->generic_count) { for (int k = 0; k < im->method_count; ++k) im->methods[k]->check_only = true; continue; }
        n = NEW(Item); *n = *im; n->methods = NULL; n->method_count = 0;
        for (int k = 0; k < im->method_count; ++k) if (im->methods[k]->kind == ITEM_FN && !im->methods[k]->generic_count && !in_box(im->methods[k])) ADD(n->methods, n->method_count, im->methods[k]); else im->methods[k]->check_only = true;
        ADD(impls, impl_count, n);
    }
    for (int i = 0; i < p->fn_count; ++i) if (as_written(g, p->all_fns[i]) && !p->all_fns[i]->check_only && !in_box(p->all_fns[i])) ADD(fns, fn_count, p->all_fns[i]);
    for (int i = 0; i < g->fn_count; ++i) ADD(fns, fn_count, g->fns[i]);
    for (int i = 0; i < g->own_count; ++i) ADD(impls, impl_count, g->own[i]);
    for (int i = 0; i < p->struct_count; ++i) if (!p->all_structs[i]->generic_count && (p->all_structs[i]->wanted || !in_library(g, p->all_structs[i]))) ADD(structs, struct_count, p->all_structs[i]);
    for (int i = 0; i < g->struct_count; ++i) ADD(structs, struct_count, g->structs[i]);
    for (int i = 0; i < p->enum_count; ++i) if (!p->all_enums[i]->generic_count && (p->all_enums[i]->wanted || !in_library(g, p->all_enums[i]))) ADD(enums, enum_count, p->all_enums[i]);
    for (int i = 0; i < g->enum_count; ++i) ADD(enums, enum_count, g->enums[i]);
    for (int i = 0; i < g->const_count; ++i) ADD(p->all_consts, p->const_count, g->consts[i]);
    p->all_fns = fns; p->fn_count = fn_count; p->all_impls = impls; p->impl_count = impl_count;
    p->all_structs = structs; p->struct_count = struct_count; p->all_enums = enums; p->enum_count = enum_count;
}
static int kept(Item **v, int n) { int k = 0; for (int i = 0; i < n; ++i) if (!v[i]->check_only) v[k++] = v[i]; return k; }
static bool same_place(Span a, Span b) { return a.file_id == b.file_id && a.start == b.start; }
/* `verify --strict`: a promise is proved for each type a function is used with, so one that nothing uses is not proved at all. */
static void never_proved(Arena *arena, MirProgram *mir, DiagList *diags) {
    size_t cap = 16;
    while (cap / 2 < (size_t)mir->func_count) cap *= 2;
    Item **seen = memset(arena_alloc(arena, cap * sizeof(*seen)), 0, cap * sizeof(*seen));
    /* A concrete copy anywhere counts. Among checked-only copies only the first can report, even
     * when it has no promises of its own. Visit those in diagnostic order. */
    for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < mir->func_count; ++i) {
        Item *it = mir->funcs[i].ast_item;
        if (it->check_only != (pass != 0)) continue;
        uint32_t h = (uint32_t)it->span.file_id * 2654435761u + it->span.start;
        h = (h ^ (h >> 16)) * 0x45d9f3bu;
        size_t k = (h ^ (h >> 16)) & (cap - 1);
        while (seen[k] && !same_place(seen[k]->span, it->span)) k = (k + 1) & (cap - 1);
        if (seen[k]) continue;
        seen[k] = it;
        if (it->check_only && it->ensures_count) diag_add(diags, DIAG_ERROR, "CL5010", it->ensures_clauses[0]->span, "unproved ensures obligation: nothing uses this function", "What it promises is proved for each type it is used with. Call it, for example in a #[test].");
    }
}
void clack_generics_checked(Arena *arena, SemaProgram *p, MirProgram *mir, bool strict, DiagList *diags) {
    bool some = false; int k = 0;
    for (int i = 0; i < p->module_count; ++i) some |= p->modules[i]->abstract;
    if (!some) return;
    if (strict) never_proved(arena, mir, diags);
    for (int i = 0; i < mir->func_count; ++i) if (!mir->funcs[i].ast_item->check_only) mir->funcs[k++] = mir->funcs[i];
    mir->func_count = k;
    for (int i = 0; i < p->impl_count; ++i) p->all_impls[i]->method_count = kept(p->all_impls[i]->methods, p->all_impls[i]->method_count);
    /* Types that were only checked with leave the `dyn` enums, too. */
    for (int i = 0; i < p->enum_count; ++i) { Item *it = p->all_enums[i]; int n = 0; for (int j = 0; j < it->variant_count; ++j) if (!it->variants[j].check_only) it->variants[n++] = it->variants[j]; it->variant_count = n; }
    for (int i = 0; i < p->fn_count; ++i) {
        Expr *m = p->all_fns[i]->body ? p->all_fns[i]->body->tail_expr : NULL; int n = 0;
        if (!m || m->kind != EXPR_MATCH) continue;
        for (int j = 0; j < m->arm_count; ++j) if (!m->arms[j].check_only) m->arms[n++] = m->arms[j];
        m->arm_count = n;
    }
    p->fn_count = kept(p->all_fns, p->fn_count); p->struct_count = kept(p->all_structs, p->struct_count);
    p->enum_count = kept(p->all_enums, p->enum_count); p->const_count = kept(p->all_consts, p->const_count);
    clack_index_names(arena, p);
}
static char *in_words(Arena *a, const char *s) {
    if (!s) return NULL;
    StrBuf b = {0}; bool some = false;
    while (*s) {
        size_t n = 0; while (isalnum((unsigned char)s[n]) || s[n] == '_') ++n;
        const char *as = NULL;
        for (Name *w = n ? shown_names : NULL; w && !as; w = w->next) if (strlen(w->name) == n && !strncmp(w->name, s, n)) as = w->shown;
        if (as) { sb_push_str(&b, as); some = true; } else sb_push_len(&b, s, n ? n : 1);
        s += n ? n : 1;
    }
    char *r = some ? arena_strndup(a, b.data, b.len) : NULL;
    sb_free(&b); return r;
}
void clack_generic_names(Arena *arena, DiagList *d) {
    if (!shown_names) return;
    for (int i = 0; i < d->count; ++i) {
        char *m = in_words(arena, d->items[i].message), *n = in_words(arena, d->items[i].note);
        if (m) { free(d->items[i].message); d->items[i].message = strdup(m); }
        if (n) { free(d->items[i].note); d->items[i].note = strdup(n); }
    }
}
