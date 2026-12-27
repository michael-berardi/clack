/* The language server, `clack lsp`: what its parts know of each other.
 *
 *   jsonrpc.c    JSON, and messages with a Content-Length
 *   lsp_tree.c   a reader of source text that never fails: half-typed code gives a tree, too
 *   lsp_names.c  what a name in such a tree means, and the type of an expression
 *   lsp_look.c   the compiler itself, in a process of its own: diagnostics, types and proofs
 *   lsp.c        the server: documents, projects, and when to check them
 *   lsp_ask.c    an answer to each request
 *
 * The server process never runs the compiler on what is being typed. A child does, so that a crash or an endless loop there costs one
 * check and no more, and every check starts from the same state as `clack check`. */
#ifndef CLACK_LSP_H
#define CLACK_LSP_H
#include "clack.h"
#ifdef _WIN32
typedef int LookPid;
#else
#include <sys/types.h>
typedef pid_t LookPid;
#endif

/* ---- jsonrpc.c ---- */
typedef enum { JS_NULL, JS_BOOL, JS_NUMBER, JS_STRING, JS_ARRAY, JS_OBJECT } JsKind;
typedef struct Js { JsKind kind; bool yes; double number; char *text; size_t len; struct Js *first, *next; char *key; } Js;
Js *js_read(Arena *a, const char *text, size_t len);          /* NULL if it is no JSON */
const Js *js_get(const Js *of, const char *path);             /* "a.b.c"; NULL if there is none */
const char *js_text(const Js *of, const char *path);
int64_t js_int(const Js *of, const char *path, int64_t otherwise);
bool js_yes(const Js *of, const char *path);
void js_write(StrBuf *out, const Js *v);
void js_put(StrBuf *out, const char *s, size_t n);            /* a string, in quotes; what is no UTF-8 becomes U+FFFD */
void js_str(StrBuf *out, const char *s);
/* Takes one message off the front of `in`: its body, or NULL if it is not all there yet. */
char *rpc_take(StrBuf *in, size_t *len, bool *broken);
void rpc_send(int fd, const char *body, size_t len);

/* ---- lsp_tree.c ---- */
typedef struct Tok { uint32_t start, end; TokenKind kind; } Tok;   /* `kind` 1000 and up: a comment */
enum { TOK_COMMENT = 1000, TOK_DOC, TOK_INNER_DOC };
typedef struct Toks { Tok *v; int n, cap; } Toks;
void lsp_scan(const char *text, uint32_t from, uint32_t to, bool comments, Toks *out);

typedef enum NodeKind {
    N_FILE,
    /* items */
    N_FN, N_STRUCT, N_ENUM, N_TRAIT, N_IMPL, N_CONST, N_STATIC, N_ALIAS, N_MOD, N_USE, N_EXTERN, N_MACRO,
    N_VARIANT, N_FIELD, N_GENERIC, N_PARAM, N_CLAUSE,
    /* names of values and types: a path has a segment for each name, and a segment the types in its `<..>` */
    N_PATH, N_SEG,
    N_REF, N_SLICE, N_ARRAY, N_TUPLE, N_FNTYPE, N_DYN, N_BIND, N_HOLE,
    /* patterns; a name it gives, or a path */
    N_NAME, N_PCALL, N_PSTRUCT, N_PFIELD, N_PTUPLE, N_PSLICE, N_POR, N_PREF, N_PLIT,
    /* expressions */
    N_LIT, N_CALL, N_METHOD, N_GET, N_INDEX, N_STRUCTLIT, N_INIT, N_BLOCK, N_LET, N_IF, N_MATCH, N_ARM, N_FOR, N_WHILE, N_LOOP, N_CLOSURE,
    N_UNARY, N_BINARY, N_CAST, N_TRY, N_RANGE, N_INVOKE, N_TUPLELIT, N_LIST, N_RETURN, N_BREAK, N_ASSIGN, N_AWAIT, N_PAREN, N_EMBED, N_ATTR, N_LABEL
} NodeKind;
struct LspFile;
typedef struct Node {
    NodeKind kind;
    uint32_t start, end, name, name_end;     /* byte offsets; name == name_end: it has none */
    uint32_t tall;                           /* how many are below it, one in the other */
    struct Node *first, *last, *next, *up;   /* everything in it, in the order of the text */
    struct Node *type, *value, *body, *on;   /* some of those by what they are for: `let` pattern: on; receiver, callee, scrutinee: on */
    struct Node *let;                        /* the last `let` before it in the same block */
    struct LspFile *file;                    /* of N_FILE and items */
    TokenKind op;                            /* unary, binary, literal; of a ref `mut` */
    uint32_t doc, doc_end;                   /* of an item, field or variant: the comment before it */
    bool pub, self, is_mut, unread, is_async, is_unsafe, is_test, by_ref, star, inner_star, items, held;  /* items: a block with some of its own; held: `let` is known */
    bool gate;                               /* of a `use` with a `*`: what it names is being looked for. When that is known, `value` or `body` has it, and `doc` for which module tree */
} Node;

typedef struct Hole { uint32_t start, end; } Hole;
typedef struct LspFile {
    char *path;                /* as the compiler names it */
    char *text; uint32_t len;
    Node *root;
    Arena mem;
    uint32_t *lines; int line_count;
    bool open; int64_t version;
    bool rust, library;        /* .rs; the text of the library */
    bool bundled;              /* of a package that is kept as one file */
    uint64_t serial;           /* counts up with every text it gets */
    bool has_unread;
    /* What the compiler said of it, moved along with the edits since. */
    Hole *holes; int hole_count;   /* where something of it was lost with an edit */
    bool told_all;             /* all there is to say, but for what edits changed */
    struct Fact *facts; int fact_count;
    struct Call_ *calls; int call_count;
    struct Proof *proofs; int proof_count;
    Arena told;                /* the texts of those */
    bool dirty, lines_stale;   /* the tree, the lines are of an older text */
    bool missing;              /* there is no such file: known until `looked` is old */
    uint32_t looked; int64_t size, time;
    char *uri;                 /* as the editor names it */
    struct Project *home;      /* of an open file: whose rules it follows */
    struct LspFile *next;
} LspFile;
/* `type` with `name@file:offset` for a type of the program. `named`: of a name that a pattern gives. */
typedef struct Fact { uint32_t start, end; const char *type; bool named; } Fact;
typedef struct Call_ { uint32_t start, end; const char *path; uint32_t at; } Call_;
typedef struct Proof { uint32_t start, end; const char *kind, *status, *reason, *fn; } Proof;

void lsp_read_file(LspFile *f);                  /* makes the tree; bodies of functions are left for later */
void lsp_read_body(LspFile *f, Node *body);
Node *lsp_at(LspFile *f, uint32_t at);           /* the innermost node there, with the bodies on the way read */
static inline bool node_is(const char *text, const Node *n, const char *s) { size_t l = strlen(s); return n->name_end - n->name == l && !memcmp(text + n->name, s, l); }

/* ---- lsp_names.c ---- */
typedef struct World {        /* one project, or one file that belongs to none */
    char *root, *entry;       /* `root` NULL: only the file */
    LspFile **files; int file_count, file_cap;
    struct Mod *mods;         /* the module tree */
    Arena mem;                /* of the module tree */
    struct { char *alias; char *entry; } *packages; int package_count;
    bool stale;               /* the module tree has to be made again */
    uint32_t stamp;           /* no two module trees have the same */
    struct World *next;
} World;
typedef struct Mod { const char *name; LspFile *file; Node *node; struct Mod *up, *first, *next; bool package; } Mod;
/* A type as far as it is known. */
typedef enum { TK_NONE, TK_NAMED, TK_REF, TK_LIST, TK_TUPLE, TK_FN, TK_DYN, TK_PARAM, TK_NUMBER, TK_NEVER } TypeKind_;
typedef struct Type { TypeKind_ kind; const char *name; Node *def; bool is_mut; struct Type **args; int count; struct Type *ret; } Type;
/* What a name means: a node that declares it, or a module, or something of the language that has no source. */
typedef struct Meaning { Node *def; Mod *mod; const char *builtin; bool unsure; const char *why; } Meaning;
typedef struct Names { Arena *a; World *w; int deep; int steps; } Names;

char *path_plain(char *path);  /* `a/../b` is `b`, in place */
void world_modules(World *w, LspFile *(*load)(void *at, World *w, const char *path), void *at);
Mod *world_mod_of(World *w, const Node *n);
LspFile *library_files(void);
bool library_doc(const Node *n, StrBuf *out);
void names_keep(bool on);  /* until it is turned off no text changes: what a name means in a module is worked out once */
Meaning names_of(Names *s, Node *path_or_name, int segment);  /* `segment` of an N_PATH; else 0 */
Meaning names_at(Names *s, LspFile *f, uint32_t at, Node **where, uint32_t *from, uint32_t *to);
Type *names_type(Names *s, Node *expr);
Type *names_type_of_def(Names *s, Node *def);
Type *names_fact(Names *s, LspFile *f, const char *text);
void names_show(StrBuf *b, const Type *t);
char *names_plain(Arena *a, const char *fact);                 /* a fact's type as it is shown */
typedef void (*EachName)(void *at, const char *name, size_t len, Node *def, Mod *mod, const Type *self, int far);
void names_members(Names *s, Type *of, bool calls_only, EachName each, void *at);   /* fields and methods */
void names_in_scope(Names *s, Node *at, uint32_t pos, EachName each, void *ctx);
void names_under(Names *s, Node *path, int segments, EachName each, void *ctx);     /* what can follow `a::b::` */
Meaning names_lookup(Names *s, Node *at, const char *name, size_t len, bool type);  /* as if the name stood there */
void names_library(void (*each)(void *at, const char *path, Node *def), void *at);     /* `std::collections::HashMap` and all others */
Node *names_member(Names *s, Type *of, const char *name, size_t len, bool call);
bool names_impls(Names *s, Type *t, bool (*each)(void *at, Node *impl, Node *trait, Type *self), void *at);
Node *names_init_field(Names *s, Node *init);          /* the field that `x` or `x: ..` of a struct literal or a pattern is */
const char *names_said(const LspFile *f, uint32_t from, uint32_t to);  /* what the compiler said of the type there */
bool names_wants_type(const Node *path);
Type *names_each_of(Names *s, Type *t);
Node *node_fn(Node *n);
LspFile *node_file(const Node *n);
Node *names_signature(Names *s, Node *call, Type **self);

/* ---- lsp_look.c ---- */
typedef struct Look {
    LookPid pid; int out, err;
    StrBuf in, said;
    int64_t started;
    bool told;                 /* the diagnostics are there */
} Look;
typedef struct LookAsk {
    const char *path;          /* a folder or a file */
    bool types;                /* also the types of what is in the files that `wants` names */
    bool (*wants)(void *at, const char *path); void *at;
    bool quick;                /* a large program: look only at what the edits can have changed */
    const struct ClackWish *wishes; int wish_count;   /* check what is there, too */
    bool complete;             /* the types are known but for that */
} LookAsk;
bool look_start(Look *l, const LookAsk *ask);
void look_stop(Look *l);
/* Something that runs in a process of its own and gives back a text; false if it did not come to its end in `ms`. */
bool look_aside(void (*work)(void *at, StrBuf *out), void *at, int ms, StrBuf *out);
int64_t look_memory(LookPid pid);
/* What a child writes: fields, each behind its length. */
void put_num(StrBuf *b, uint32_t n);
void put_text(StrBuf *b, const char *s);
typedef struct Reader { const char *at, *end; bool bad; } Reader;
uint32_t get_num(Reader *r);
const char *get_text(Reader *r);

/* ---- lsp.c ---- */
typedef struct Said {          /* a diagnostic */
    int level; const char *code, *path, *message, *note; uint32_t start, end;
    const char *fix_path, *fix_text, *fix_message; uint32_t fix_start, fix_end; bool fix_applies;   /* fix_path NULL: it names no fix */
} Said;
typedef struct Project {
    World w;
    Look look; bool looking, waits; int64_t due, last_ms, edited;   /* `waits`: a check at `due` */
    Said *said; int said_count; Arena said_mem;
    bool known, ok;            /* what the last check that came to its end said; `known` is over with the next edit */
    bool large;                /* a check of all of it takes a while */
    bool got_diags, got_types, got_part, got_all; char **names; int name_count;  /* of the check that runs */
    char **shown; int shown_count;                            /* the files the editor has diagnostics of */
    struct Project *next;
} Project;
typedef struct Server {
    Project *projects;
    bool ready, ending, utf8, snippets, tree_symbols, watches, links;
    bool quiet;                /* no checks in the background: for tests */
    StrBuf out; int64_t asked;
    char *roots[16]; int root_count;
} Server;
extern Server lsp;
#ifndef PATH_CAP
#define PATH_CAP 4096
#endif
extern char lsp_library_path[PATH_CAP];
LspFile *lsp_document(const Js *params);                    /* the one that a request is about; NULL if there is none */
LspFile *file_named(const char *path);                       /* read from the disk if no editor has it open; NULL if there is none */
Project *project_of(LspFile *f);                             /* with all its trees read */
void world_refresh(Project *p);
bool in_project(const Project *p, const LspFile *f);
void put_uri(StrBuf *b, const char *path);
uint32_t offset_at(LspFile *f, int64_t line, int64_t character);
void put_position(StrBuf *b, LspFile *f, uint32_t at);
void put_range(StrBuf *b, LspFile *f, uint32_t from, uint32_t to);
void put_location(StrBuf *b, const Node *n);                 /* where the name of a declaration is */
const char *file_place(LspFile *f);                          /* its path, or one that has the text of the library or of a package */
void lsp_note(int level, const char *text);                  /* to the log of the editor */

/* ---- lsp_ask.c ---- */
/* The result of a request, or false with the reason in `why`; NULL there if the method is not known. */
bool lsp_ask(const char *method, const Js *params, Arena *a, StrBuf *out, int *code, const char **why);
void lsp_abilities(StrBuf *b);
#endif
