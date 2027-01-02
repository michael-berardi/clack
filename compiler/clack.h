/*
 * Clack Programming Language Compiler — Shared Interface Header
 * Copyright 2026 Pareto Cybernetics — Apache-2.0
 * Derived from and inspired by Anthropic's Rattle (Apache-2.0).
 */
#ifndef CLACK_H
#define CLACK_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLACK_VERSION "0.12.0"
#define CLACK_SCHEMA_VERSION "1.0.0"

/* ---- Arena Allocator ---- */
typedef struct ArenaBlock {
    struct ArenaBlock *next;
    size_t cap;
    size_t used;
    uint8_t data[];
} ArenaBlock;

typedef struct Arena {
    ArenaBlock *head;
} Arena;

void arena_init(Arena *a);
void *arena_alloc(Arena *a, size_t size);
char *arena_strdup(Arena *a, const char *s);
char *arena_strndup(Arena *a, const char *s, size_t n);
void arena_free(Arena *a);
size_t arena_used(const Arena *a);

/* ---- Dynamic String Buffer ---- */
typedef struct StrBuf {
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

void sb_init(StrBuf *sb);
void sb_free(StrBuf *sb);
void sb_push_char(StrBuf *sb, char c);
void sb_push_str(StrBuf *sb, const char *s);
void sb_push_len(StrBuf *sb, const char *s, size_t n);
void sb_printf(StrBuf *sb, const char *fmt, ...);
void sb_push_json_str(StrBuf *sb, const char *s);

/* ---- SHA-256 (FIPS 180-4) ---- */
void clack_sha256_raw(const uint8_t *data, size_t len, uint8_t out[32]);
void clack_sha256_hex_buf(const uint8_t *data, size_t len, char out_hex[65]);
bool clack_sha256_file_hex(const char *path, char out_hex[65]);

/* ---- Cross-Platform OS Helpers ---- */
const char *clack_host_os(void);
const char *clack_host_arch(void);
const char *clack_default_target(void);
bool clack_mkdir_p(const char *path);
bool clack_file_exists(const char *path);
bool clack_is_file(const char *path);
bool clack_is_dir(const char *path);
int64_t clack_file_size_bytes(const char *path);
bool clack_write_file_atomic(const char *path, const char *data, size_t len);
bool clack_read_stream(FILE *fp, StrBuf *buf);
char *clack_read_file_all(const char *path, size_t *len_out);
int64_t clack_now_ns(void);
char *clack_home_dir(void);
int clack_exec_cmd(const char *cmd, StrBuf *stdout_out, StrBuf *stderr_out);
bool clack_copy_file(const char *src, const char *dst);
void clack_dirname(const char *path, char *out, size_t out_cap);
void clack_path_join_buf(const char *a, const char *b, char *out, size_t out_cap);

/* ---- Atomic Source Snapshots (Fixes Rattle's Edit-During-Build Race) ---- */
typedef struct SourceFile {
    int id;
    char *path;
    const char *shown;       /* what messages call it, where that is not `path`: `<eval>`; never freed */
    char *data;
    size_t len;
    char sha256[65];
    bool is_rust_dialect;
    bool in_memory;          /* out of a package: there is no file of its own */
    bool from_eval_arg;      /* passed as `clack -e '...'` on argv rather than stdin `-` */
    bool included;           /* by an `include!`, which stands at `within`: what is in it is in that file, too */
    struct { int file_id; uint32_t start; } within;
} SourceFile;

typedef struct SourceSet {
    SourceFile *files;
    int count;
    int cap;
    char **missing;          /* what was looked for and is not there, and would have been taken */
    int missing_count, missing_cap;
    struct Beside { char *path; char *data; size_t len; } *beside;  /* the other files of the packages, for include_str! */
    int beside_count, beside_cap;
} SourceSet;

void sourceset_init(SourceSet *ss);
/* Another copy of a file: one that is included twice stands in two places. */
int sourceset_again(SourceSet *ss, int id);
int sourceset_load(SourceSet *ss, const char *path);
void sourceset_missing(SourceSet *ss, const char *path);
int sourceset_add_memory(SourceSet *ss, const char *path, const char *data, size_t len);
void sourceset_add_beside(SourceSet *ss, const char *path, const char *data, size_t len);
/* A file of a package by its path: a source or another one. NULL if the package has none. */
const char *sourceset_find(const SourceSet *ss, const char *path, size_t *len);
void sourceset_free(SourceSet *ss);

typedef struct Span {
    int file_id;
    uint32_t start;
    uint32_t end;
    uint32_t line;
    uint32_t col;
} Span;

/* ---- Diagnostics (Rich Terminal + Versioned Agent --json with Fixes) ---- */
typedef enum DiagLevel {
    DIAG_ERROR = 0,
    DIAG_WARNING = 1,
    DIAG_NOTE = 2
} DiagLevel;

typedef struct DiagFix {
    bool present;
    bool applies;
    Span span;
    char *replacement;
    char *message;
} DiagFix;

typedef struct Diag {
    DiagLevel level;
    char code[16];
    Span span;
    char *message;
    char *note;
    DiagFix fix;
} Diag;

typedef struct DiagList {
    Diag *items;
    int count;
    int cap;
    int error_count;
    int warning_count;
} DiagList;

void diag_init(DiagList *dl);
void diag_free(DiagList *dl);
void diag_add(DiagList *dl, DiagLevel level, const char *code, Span span,
              const char *message, const char *note);
void diag_add_with_fix(DiagList *dl, DiagLevel level, const char *code, Span span,
                       const char *message, const char *note,
                       Span fix_span, const char *replacement, const char *fix_msg);
void diag_add_with_suggestion(DiagList *dl, DiagLevel level, const char *code, Span span,
                              const char *message, const char *note,
                              Span fix_span, const char *replacement, const char *fix_msg);
void diag_print_human(const DiagList *dl, const SourceSet *ss, FILE *out);
void diag_print_json(const DiagList *dl, const SourceSet *ss, FILE *out);

/* ---- Lexer ---- */
typedef enum TokenKind {
    TOK_EOF = 0,
    TOK_IDENT,
    TOK_INT_LIT,
    TOK_FLOAT_LIT,
    TOK_STR_LIT,
    TOK_LABEL,   /* `'name` of a loop or a lifetime */
    TOK_CHAR_LIT,
    /* Keywords */
    TOK_FN, TOK_LET, TOK_MUT, TOK_PUB, TOK_STRUCT, TOK_ENUM, TOK_IMPL, TOK_TRAIT,
    TOK_TYPE, TOK_CONST, TOK_STATIC, TOK_MOD, TOK_USE, TOK_AS, TOK_IN, TOK_FOR,
    TOK_WHILE, TOK_LOOP, TOK_IF, TOK_ELSE, TOK_MATCH, TOK_RETURN, TOK_BREAK,
    TOK_CONTINUE, TOK_TRUE, TOK_FALSE, TOK_SELF_LOWER, TOK_SELF_UPPER,
    TOK_UNSAFE, TOK_EXTERN, TOK_WHERE, TOK_REF,
    /* Clack/Rattle contract & verification keywords */
    TOK_REQUIRES, TOK_ENSURES, TOK_INVARIANT, TOK_GHOST, TOK_OLD, TOK_NEW_KW,
    /* Punctuation & Operators */
    TOK_LPAREN, TOK_RPAREN, TOK_LBRACE, TOK_RBRACE, TOK_LBRACKET, TOK_RBRACKET,
    TOK_COMMA, TOK_SEMI, TOK_COLON, TOK_COLONCOLON, TOK_DOT, TOK_DOTDOT, TOK_DOTDOTEQ,
    TOK_ARROW, TOK_FATARROW, TOK_HASH, TOK_QUESTION, TOK_AT, TOK_DOLLAR, TOK_BANG,
    TOK_PLUS, TOK_MINUS, TOK_STAR, TOK_SLASH, TOK_PERCENT,
    TOK_AMP, TOK_PIPE, TOK_CARET, TOK_TILDE,
    TOK_ANDAND, TOK_OROR,
    TOK_EQ, TOK_EQEQ, TOK_NEQ, TOK_LT, TOK_LE, TOK_GT, TOK_GE,
    TOK_SHL, TOK_SHR,
    TOK_PLUSEQ, TOK_MINUSEQ, TOK_STAREQ, TOK_SLASHEQ, TOK_PERCENTEQ,
    TOK_AMPEQ, TOK_PIPEEQ, TOK_CARETEQ, TOK_SHLEQ, TOK_SHREQ
} TokenKind;

typedef struct Token {
    TokenKind kind;
    Span span;
    const char *text;
    size_t len;
    int64_t int_val;
    double float_val;
    const char *num_suffix;
    uint32_t end_line;
    uint8_t raw;             /* how many `#` a raw string has */
} Token;

typedef struct TokenList {
    Token *items;
    int count;
    int cap;
    struct Included *included;
} TokenList;
/* What the `include!(..)` of a file stand for: each has the tokens of the other file, which are read where the macro is. */
typedef struct Included { Span site; int file_id; TokenList tokens; const TokenList *read; struct Included *next; } Included;

bool clack_lex(Arena *arena, const SourceFile *sf, bool rust_dialect,
               TokenList *out, DiagList *diags);
void clack_token_list_free(TokenList *tl);
struct SourceSet;
/* The tokens of a file, and of those that it includes. */
bool clack_lex_file(Arena *arena, struct SourceSet *ss, int file_id, bool rust_dialect, TokenList *out, DiagList *diags);
const char *token_kind_name(TokenKind k);

/* ---- cfg and macros (macro.c) ---- */
typedef struct ClackCfg {
    const char *target;      /* NULL: this computer */
    const char *features;    /* "a,b" */
    const char *pkg_name, *pkg_version, *pkg_dir;  /* for env!("CARGO_PKG_..") */
    const char *file;        /* the source being parsed, for include_str! inside concat! */
    bool test, release;
    bool given;              /* `clack test --contracts`: what makes a set or a map of the library is needed, as for a test with parameters */
    int package;             /* the package whose code is read; 0 for the project */
    bool in_package;         /* a package's code: it sees neither `test` nor the project's features */
    bool whole;              /* the stage that knows all types is asked, whatever the program looks like */
    bool read_outside;       /* env! or include_str!: the sources alone do not say what the program is */
} ClackCfg;
extern ClackCfg clack_cfg;

typedef struct ClackMacro {
    const char *name;
    const Token *tokens;
    int from, to;            /* the rules, inside their delimiters */
    const char *crate;       /* what `$crate` is where it is called; NULL: `crate` */
    struct ClackMacro *up;
    const TokenList *file;   /* `include!`: no rules, but this */
} ClackMacro;
typedef struct ClackRename {
    const char *from, *to;
    int serial;
    struct ClackRename *next;
} ClackRename;

struct PackageSet;
/* The macros that packages, and the modules of the project, have for others: `#[macro_export]`, or a `mod` with `#[macro_use]`. */
void clack_exports_of(Arena *arena, SourceSet *ss, const struct PackageSet *packages, const char *entry);
/* `alias::name!` where the package of clack_cfg is read; `crate` is that package itself. NULL if there is none. */
const ClackMacro *clack_exported(Arena *arena, const char *alias, const char *name);
const ClackMacro *clack_macro_used(Arena *arena, const TokenList *file, int file_id, const char *name);
int clack_tree_end(const Token *tokens, int i);        /* past the token tree at i */
const char *clack_cfg_os(void);                       /* "macos", "linux" or "windows": the system the program is for */
bool clack_cfg_holds(const Token *tokens, int *i);     /* reads one cfg predicate */
const char *clack_macro_expand(Arena *arena, const ClackMacro *macro, const Token *in, int from, int to,
                               int serial, TokenList *out, ClackRename **renames);
char *clack_stringify(Arena *arena, const Token *tokens, int from, int to);
char *clack_as_written(Arena *arena, const Token *tokens, int from, int to);
struct Expr;
struct Expr *clack_builtin(Arena *arena, struct Expr *e, Span at, const char **error);

/* ---- AST ---- */
typedef struct TypeExpr TypeExpr;
typedef struct Expr Expr;
typedef struct Stmt Stmt;
typedef struct Pattern Pattern;
typedef struct Item Item;
typedef struct Attr Attr;

struct Attr {
    char *name;
    char *arg;        /* optional parenthesized arg text e.g. Rust, C, Copy,Clone */
    bool is_inner;    /* #![...] vs #[...] */
    Span span;
};

typedef enum TypeKind {
    TY_NAMED,         /* i64, String, Vec<T>, Option<T>, Result<T,E>, MyStruct */
    TY_REF,           /* &T or &mut T */
    TY_SLICE,         /* [T] */
    TY_ARRAY,         /* [T; N] */
    TY_TUPLE,         /* (A, B) or () */
    TY_FN,            /* fn(A) -> B */
    TY_INFER,         /* _ */
    /* Only until generic.c is done; no later stage sees one of these. */
    TY_PARAM,         /* T, a type parameter */
    TY_ASSOC,         /* T::Item or <T as Trait>::Item: `inner` is T, `of_trait` the trait where it is said */
    TY_DYN,           /* dyn Trait: `args` are the traits */
    TY_IMPL,          /* impl Trait: the same */
    TY_BIND,          /* Item = T, among the arguments of a trait */
    TY_FNITEM         /* the type of a function that is given as a value: `item` */
} TypeKind;

struct TypeExpr {
    TypeKind kind;
    Span span;
    char *name;
    bool is_mut;
    TypeExpr **args;
    int arg_count;
    TypeExpr *inner;
    int64_t array_len;
    Expr *length;           /* `[T; N + 1]`, until sema.c has worked it out */
    TypeExpr *of_trait;
    struct Item *item;
    bool lasts;             /* `&'static T`, `State<'static, T>` */
    bool holds_lasting;     /* `Mutex<Vec<&'static str>>`, as it is written: each reference in there lasts. The type that generic.c makes of it does not say so */
    bool any_size;          /* what `T: ?Sized` stands for, while that is found out */
    bool outlives;          /* a lifetime is written with it: `&'a T`, `Fn() + 'static` */
    bool text;              /* of the library, and a text: what `trim()` gives, or `s[a..b]` */
    bool handed_out;        /* a `String` that a function of the library gave: a loan that is put into it goes where it goes */
    bool in_list;           /* .. and it still lies in the list: `first()`, `last()` and `get(i)` give a `&` to it */
    bool library_owner;     /* an opaque library result that owns storage, e.g. Vec<u8> */
    bool bytes;             /* of the library, and a list of its own where Rust gives a `&[u8]` into the value: `as_bytes()` of an OsStr */
    bool stands;            /* a `&` that a type parameter stands for, in a copy of a generic function */
    unsigned char texts;    /* of a field: which texts have come there (views.h) */
    bool raw;         /* `*const T` or `*mut T`: an address, which is a `usize` here */
    TypeExpr *points; /* .. and what is there, where that is said; pointers.h reads and writes it */
};

typedef enum PatKind {
    PAT_WILDCARD,     /* _ */
    PAT_IDENT,        /* x or mut x */
    PAT_INT,          /* 42 */
    PAT_BOOL,         /* true / false */
    PAT_STR,          /* "foo" */
    PAT_ENUM,         /* Some(x) or Foo::Bar(a, b) or Foo::Baz { x, y } */
    PAT_TUPLE,        /* (a, b) */
    PAT_RANGE,        /* 0..10 or 0..=10 */
    PAT_STRUCT,       /* P { a, b: x, .. } or P(a, b) of a struct; the type checker tells it from a variant */
    PAT_OR,           /* a | b */
    PAT_AT,           /* name @ sub */
    PAT_REF,          /* &sub */
    PAT_SLICE,        /* [a, .., z] */
    PAT_VALUE,        /* a constant, or a decimal number: `value` is compared with `==` */
    PAT_REST          /* .. among other parts */
} PatKind;

struct Pattern {
    PatKind kind;
    Span span;
    char *name;
    char *variant;
    bool is_mut;
    int64_t int_val;
    int64_t range_end;
    bool range_inclusive;
    bool bool_val;
    char *str_val; size_t str_len;
    struct Expr *value, *value_end;  /* what a path stands for if it names a constant; the ends of a range that are constants */
    bool from_open, to_open;         /* `..=5`, `5..` */
    Pattern **subpats;
    char **field_names;
    int sub_count;
    bool has_rest;       /* `..` after the named fields */
    int by_ref;          /* `ref` 1, `ref mut` 2: in this name or in one below */
    unsigned char texts, text;  /* views.h: what has come to this name, and whether it is a view (TEXT_VIEW) or has to be a copy of one */
};

typedef enum ExprKind {
    EXPR_INT,
    EXPR_FLOAT,
    EXPR_BOOL,
    EXPR_CHAR,
    EXPR_STR,
    EXPR_IDENT,
    EXPR_PATH,        /* a::b::c */
    EXPR_UNARY,
    EXPR_BINARY,
    EXPR_ASSIGN,
    EXPR_CAST,
    EXPR_CALL,
    EXPR_METHOD_CALL,
    EXPR_MACRO_CALL,
    EXPR_FIELD,
    EXPR_INDEX,
    EXPR_STRUCT_LIT,
    EXPR_ARRAY_LIT,
    EXPR_ARRAY_REPEAT,
    EXPR_TUPLE,
    EXPR_BLOCK,
    EXPR_IF,
    EXPR_MATCH,
    EXPR_WHILE,
    EXPR_LOOP,
    EXPR_FOR,
    EXPR_RETURN,
    EXPR_BREAK,
    EXPR_CONTINUE,
    EXPR_TRY,         /* expr? */
    EXPR_CLOSURE,     /* |a, b| expr */
    EXPR_RANGE,       /* a..b or a..=b */
    EXPR_UNSAFE,      /* unsafe { ... } */
    EXPR_SORT         /* `lhs`, a `&mut` to a list, is put in order; `rhs` says whether the element arms[0] names goes behind the one arms[1] names */
} ExprKind;

typedef struct FieldInit {
    char *name;
    Expr *value;
    Span span;
} FieldInit;

typedef struct MatchArm {
    Pattern *pat;
    Expr *guard;
    Expr *body;
    Span span;
    bool check_only;        /* of a variant that is */
} MatchArm;

typedef struct Param {
    char *name;
    TypeExpr *type;
    bool is_mut;
    bool is_self;
    bool self_ref;
    bool self_mut;
    Pattern *pat;         /* closures: what it is */
    bool once;            /* closures: written `&&T`, and `&T` here */
    unsigned char texts;  /* views.h */
    unsigned char lent;   /* of an arm of join! or select!: the place of the caller, 1 to look at, 2 to change */
    bool passed;          /* of an arm: it gets the caller's reference */
    bool taken;           /* of an arm: it was given to it */
    bool said;            /* its type is written out, without a type parameter */
    bool lasts;           /* all that it refers to is there as long as the program runs: `T: 'static`, `&'static self` */
    Span span;
} Param;

/* What an arm of join! or select! uses of the function around it, and how: 0 looks at it, 1 changes it, 2 takes it. `path`: the part of it. */
typedef struct ArmUse { const char *name, *path; int how; bool copied; struct ArmUse *next; } ArmUse;
struct Expr {
    const char *slot;   /* `map.entry(k).or_insert(v)`: its look for the key, its insert and its use of the place have the same one, and look once */
    ExprKind kind;
    Span span;
    /* Yes or no, one bit each: there are more than a million of these in a large program. What each is for is said at the name. */
    bool bool_val : 1;
    bool lent_cut : 1;        /* one of a list, after a `&`: the borrow checker keeps the list as it is meanwhile, and nothing is copied */
    bool each_lent : 1;         /* a `for` over references: its name is handed on as the `&&T` that it is in Rust */
    bool own_arms : 1;          /* an `if` or `match`: one arm gives a text of its own, so all do */
    bool part_arms : 1;         /* .. one arm gives a part of a list, `&[T]`, so all do, also the one that gives a `&Vec<T>` */
    bool arm_of_free : 1;       /* .. it is the arm of another one, whose type its arms decide */
    bool in_loop : 1;           /* `m.iter_mut()` that a `for` goes over */
    bool of_range : 1;        /* `x[a..b]`, which is written as x.slice(a, b): a new value, not the place */
    bool intrinsic_drop : 1;    /* a call of the language's drop, including the library's generic mem::drop */
    bool names_item : 1;        /* the type checker found the function or constant this names: never a local of that name */
    bool is_mut_ref : 1;
    bool in_place : 1;          /* `&mut v[a..b]`: the part of v itself, to be changed */
    bool was_method : 1;        /* `x.f(a)` written as `f(&mut x, a)`: a may still look at x */
    bool flattens : 1;   /* a match that `x.flatten()` became: x may turn out to be a list */
    bool looked_at : 1;  /* a shared `&` is expected here, and the type checker does not know what it is given */
    bool range_inclusive : 1;
    bool streamed : 1;  /* code generation: a loop goes over these parts of a text, and needs no list of them */
    bool packed : 1;    /* code generation: the strings of this list are kept in one block with it */
    bool reversed : 1;  /* `(a..b).rev()`: what a loop goes through from the end */
    bool unwritten : 1;        /* a call of `deref` or `index` that the program did not write: what it is called on lasts as long as in `&x` */
    bool wants_place : 1;      /* `v.get(i)` whose element is asked for as a `&T`: it says where that is, and copies nothing */
    bool labelled_block : 1;
    bool handed : 1;           /* a cast to a raw pointer right in the argument of a C function: only there may it be of a reference. And that reference itself */
    bool window : 1;           /* the names a match, a loop or a `let` over a `&` gives are references into what it refers to */
    bool let_else : 1;         /* a match that `let .. else` is short for: its first arm gives the names of the pattern */
    bool copies : 1;           /* the names a pattern over this gives are copies: a `&` was on the way, and nothing says that they can be `window`s */
    bool peeks : 1;            /* `matches!(x, ..)`: nothing is taken out of x */
    bool refs : 1;             /* one of the `exits` is a reference, so that all are */
    bool lent_here : 1;        /* a `&` that closures.c puts around what a closure is only shown, unless that is one already */
    bool passed_on : 1;        /* the name of a closure that was given to the function whose body this is */
    bool takes_own : 1;         /* and it is given something to keep that is no plain value */
    bool gives_alone : 1;       /* a closure: it gives a number, a text or nothing, so no part of that refers to something */
    bool moves : 1;            /* `move |..|` */
    bool in_unsafe : 1;        /* a closure that is written in an `unsafe` block */
    bool handed_over : 1;      /* the name of a function, given to one that calls it: whether that may be used was asked where it is written */
    bool here : 1;             /* the body of a closure or an `async` block with a `return` or a `?` in it: they leave only this, with its value */
    bool loose : 1;            /* a block whose variables last as long as what is around it: no name in it can stand for another */
    bool by_ref : 1;           /* a loop that gives a `&` to each element of what is lent, not a copy */
    bool open : 1;             /* a number whose type nothing says yet, not even that it is whole */
    bool each : 1;             /* a method of the library that gives an iterator in Rust: its list can go on as a chain */
    bool of_type : 1;          /* a method that the type itself has, as generic.c found out: `iter()` of it is no list */
    bool of_lists : 1;         /* the other way round: a method of a list, a map or a text that nothing of the program gives */
    bool any_order : 1;        /* a comparison of things of any type that has an order */
    bool checked : 1;          /* the type checker has just been here: the next look takes what it found */
    bool claimed : 1;          /* what is taken apart is seen as a place that this name refers to; it has to be a pointer */
    bool makes : 1;            /* a place that is written to: `value["key"]` puts the key there */
    bool text_seen_as : 1;
    bool as_plain : 1;         /* a number that is matched behind a `&`: `known` is the reference, and later stages have the number */
    bool reads_out : 1;        /* a closure `|k| *k` or `|&k| k` */
    bool owned_copy : 1;       /* given where a value of its own is asked for: where it is a reference, a copy of what it refers to is made there */
    bool awaited : 1;      /* `.await` was written after it: a task that is stopped leaves here */
    bool stop_scope : 1;   /* the operation of task::timeout, or the body of an arm of select!: stopping leaves only this */
    bool async_block : 1;  /* `async { .. }` that stays in its function */
    bool spawns : 1;       /* gives a JoinHandle */
    bool task_moves : 1;   /* a task body takes what it uses; an arm of join! or select! only as far as its body does, and works with the rest in its place */
    bool one_less : 1;       /* a name whose first `*` is taken off: it is a `&&T` in Rust and a `&T` here */
    bool to_call : 1;         /* an argument of a call that cannot keep it: what is made for it lasts until the call is over */
    bool arm_block : 1;       /* the arm was written `async { .. }`: it looks at what it names while it runs, a call has it before */
    bool named_later : 1;  /* the call that the name of an `async` block stands for */
    bool starred : 1;      /* generic.c: `*b` of a Box, as `b.v[0]`: where the value itself is wanted it is moved out */
    bool lends_name : 1;   /* mir.c: `&n` of an `n: &T` where a `&&T` is wanted: it refers to n itself, also where n stands for the place */
    bool lends_dyn : 1;    /* generic.c: a `&mut dyn T` lent once more, as `&mut *x`: what it refers to, and not the variable */
    bool in_pointer : 1;   /* generic.c: the `b.v` of the `b.v[0]` that a Box, an Arc or a guard stands for: no part to be lent or taken for itself */
    bool debug_only : 1;   /* `debug_assert_eq!`, `debug_assert_ne!`: not in a release */
    unsigned char side : 2;      /* codegen_c.c: the left (1) or right (2) side of an `assert_eq!` that became an `assert!` of a call */
    unsigned char compares : 2;  /* that `assert!`: it was `assert_eq!` (1) or `assert_ne!` (2) */
    bool apart : 1;        /* generic.c: a block around what has the `.await`, until the types are known */
    /* Literal / Ident / Path */
    int64_t int_val;
    double float_val;
    char *str_val;
    size_t str_len;
    bool numbered;  /* `Mutex::new(())`: it has its number already (between_tests in generic.c) */
    char *num_suffix;
    char **path_segs;
    int path_len;
    /* Operators */
    TokenKind op;
    Expr *lhs;
    Expr *rhs;
    /* Cast */
    TypeExpr *cast_type;
    /* Call / Method / Macro */
    Expr *callee;
    char *method_name;
    Expr **args;
    int arg_count;
    /* Struct literal */
    FieldInit *fields;
    int field_count;
    /* Block */
    Stmt **stmts;
    int stmt_count;
    Expr *tail_expr;
    /* Control flow */
    Expr *cond;
    Expr *then_branch;
    Expr *else_branch;
    Expr *invariant_expr;
    /* Match */
    MatchArm *arms;
    int arm_count;
    /* For loop */
    char *for_var;
    Expr *for_iter;
    TypeExpr *full;        /* the whole type, found while the MIR is built; the type checker's own says `_` for much of it */
    /* A method of the library that lends out of its receiver, because there is only one of what an element is or holds: the
     * element's own `&mut`, for reading only, or a reference to the place it is in. */
    enum { LENDS_NOTHING, LENDS_READING, LENDS_PLACE } lends;
    /* The label of a loop, or the one a `break` or `continue` names. A labelled block is a loop that runs once. */
    char *label;           /* also of `assert!`: what it asserts, as the program has it */
    Expr **exits;          /* the `break value` of a loop */
    const char *gives;     /* the C type of that, once code generation has seen it */
    int exit_count;
    /* Closure */
    Param *closure_params;
    int closure_param_count;
    TypeExpr *closure_ret;
    const char *changes;   /* of a closure in a `let` without `mut`: a variable around it that it changes, so nobody calls it by that name */
    TypeExpr *result;       /* a closure: what generic.c found that it gives, where nothing says it and there is no `&` in it; a method: the list or option that it gives, if there is one in it */
    TypeExpr *gives_refs;   /* the same where there is one */
    Expr *origin;          /* a closure: what it is a copy of */
    Expr *stands_for;      /* a closure that generic.c made of an `async` block or a call: that */
    /* Written out by closures.c */
    Item *home;            /* a closure, or a body that is written out in another function: the function whose names it uses */
    Expr *lends_place;     /* what was `o.as_ref()`: the `&o` that it looks at */
    MatchArm *as_result;   /* a match on an Option: its two arms if it turns out to be a Result */
    TypeExpr *want;        /* the type that is written where this goes, for `collect` and the like */
    /* Resolved type name filled by Sema */
    char *resolved_type;
    TypeExpr *made;        /* what `serde_json::from_str(..)` and the like have to make, where the program says it */
    TypeExpr *made_type;   /* the same as it stands there: `from_str::<T>(..)` */
    /* Text that is a part of other text (views.h): it is that part itself; a copy, though it is a part; what C can read, with a zero
     * behind it; for `x.clone()`, x itself. */
    enum { TEXT_AS_IT_IS, TEXT_VIEW, TEXT_COPY, TEXT_ZERO, TEXT_SAME } text;
    unsigned char texts;   /* of a match, or what a `let` takes apart: which texts come there */
    /* Generics (generic.c) */
    TypeExpr *on_type;     /* the type before the last `::`, where it is more than a name: `T::f`, `Stack::<i64>::new`, `<T as Trait>::f` */
    TypeExpr *on_trait;    /* the trait of `<T::Item as Trait>::f`: `on_type` says itself which trait it is of */
    TypeExpr **targs;      /* `f::<A, B>` */
    int targ_count;
    TypeExpr *known;       /* what generic.c found it to be */
    TypeExpr *empty_of;    /* `Vec::new()`, `vec![]`, `None`: the whole type, which nothing in it says */
    TypeExpr *parted;      /* of a match: the whole type of what it looks at, as later stages have it */
    struct Site *site;     /* and what it stands for */
    struct Item *means;    /* the method that is called, where generic.c knows it */
    /* async and std::task, set by the parser */
    const char *here_type;  /* what a `here` block gives, once code generation has found out */
    int arm_group;     /* an arm: a number for all arms of one join! or select! */
    ArmUse *arm_uses;
    Item *task;        /* EXPR_CLOSURE: the body of a task, a function of its own */
};

typedef enum StmtKind {
    STMT_LET,
    STMT_EXPR,
    STMT_PROVE,       /* prove! { expr } */
    STMT_ITEM
} StmtKind;

struct Stmt {
    StmtKind kind;
    Span span;
    Pattern *let_pat;
    TypeExpr *let_type;
    bool type_found;        /* generic.c found out let_type; the program does not say it */
    Expr *let_init;
    bool let_mut;
    bool guards_end;  /* mir.c: what its temporaries borrowed or locked is given back when it is over, whatever it made */
    bool whole;            /* a `let` for what a chain goes over, or for an argument of a call that is written out: its temporaries last as long as that */
    Expr *expr;
    bool has_semi;
    Item *item;
    TypeExpr *parted;      /* the whole type of what `let_pat` takes apart, as later stages have it */
};

typedef enum ItemKind {
    ITEM_FN,
    ITEM_STRUCT,
    ITEM_ENUM,
    ITEM_IMPL,
    ITEM_TRAIT,
    ITEM_CONST,
    ITEM_STATIC,
    ITEM_TYPE_ALIAS,
    ITEM_USE,
    ITEM_MOD,
    ITEM_EXTERN_BLOCK
} ItemKind;

typedef struct StructField {
    char *name;
    TypeExpr *type;
    bool is_pub;
    bool is_ghost, may_end;  /* may_end: what a closure took with it here may be gone before the program ends (mir.c) */
    Expr *ghost_inv;
    Span span;
    Attr *attrs;
    int attr_count;
    struct Item *skip_if, *default_fn, *write_fn, *read_fn;  /* what `#[serde(skip_serializing_if = "f", default = "f", serialize_with = "f", deserialize_with = "f")]` names, where that is of this program */
} StructField;

typedef struct EnumVariant {
    char *name;
    TypeExpr **tuple_types;
    int tuple_count;
    StructField *struct_fields;
    int struct_field_count;
    Span span;
    Attr *attrs;
    int attr_count;
    bool is_default;        /* #[default] */
    Expr *value;            /* `Lo = 1` */
    int64_t number;         /* what `as i32` gives, where the enum is `numbered` */
    bool check_only;        /* of a type that generic items are only checked with */
} EnumVariant;

struct Item {
    ItemKind kind;
    Span span;
    bool is_pub;
    Attr *attrs;
    int attr_count;
    char *name;             /* unique among functions and constants once sema has collected them */
    char *source_name;      /* the name as written */
    char *module;           /* the path of the module it is in; NULL for the root */
    int package;            /* the package it is in; 0 for the project itself */
    char *c_name;           /* functions: the C symbol of a #[no_mangle] one */
    bool gives_inner;       /* generic.c: by its types, no argument is lent by what it returns; only what is found in one can be */
    uint64_t given_whole;   /* .. but the ones that are written `x: T` in there: what is returned can be that value itself, and T a reference */
    bool for_types;         /* generic.c made it, for certain types: one for both `&String` and `&str` */
    char *link_name;        /* a C function known by another name there; its texts, bytes and callbacks are passed as C does */
    int number;             /* mir.c: its place among all_fns, plus one */
    bool is_method;
    char **generics;
    int generic_count;
    /* Fn */
    Param *params;
    int param_count;
    TypeExpr *ret_type;
    unsigned char texts;    /* which texts it returns (views.h) */
    bool gives_lasting;     /* `-> State<'static, T>`: what it returns is not lent by an argument, unless its body says so */
    bool stores_texts;      /* something it is given may still be held, as a view, when it returns */
    Expr **requires_clauses;
    int requires_count;
    Expr **ensures_clauses;
    int ensures_count;
    Expr *body;
    bool is_extern_c;
    bool is_total;
    bool is_never_panics;
    bool is_async;
    bool is_unconfined;
    bool is_pure;
    bool is_test;
    bool is_unsafe;         /* `unsafe fn`: called in an unsafe block only */
    bool is_entry;          /* the program begins here: it calls `main` and says why that failed */
    bool is_start;          /* runs before `main`: from a static in the section of the initializers */
    bool is_bench;
    bool is_no_mangle;
    bool is_axiom;
    bool is_variadic;      /* C: `, ...` after the parameters */
    bool takes_closure;     /* written out where it is called, with the closure in place; gone after the type checker */
    /* Struct */
    bool is_unit;           /* `struct S;` */
    bool no_parts;          /* `struct S();`, made with `S()` */
    struct Item *default_fn;
    StructField *fields;
    int field_count;
    bool is_linear;
    bool is_repr_c;
    const char *repr;       /* `#[repr(u8)]`: the type of the number of a variant */
    bool is_copy;
    /* Enum */
    bool numbered;          /* a variant says its number: that is not its place among them */
    EnumVariant *variants;
    int variant_count;
    /* Impl / Trait */
    char *trait_name;
    char *target_type;
    struct Item *next_alias;  /* type aliases, while names are resolved */
    char *impl_alias;       /* Rattle named impl: impl Ord for Point as ByX */
    Item **methods;
    int method_count;
    /* Const / Static / TypeAlias */
    TypeExpr *value_type;
    Expr *init_expr;
    /* Use / Mod */
    char *use_path;
    Item **mod_items;
    int mod_item_count;
    bool mod_is_external;
    /* Extern block */
    Item **extern_fns;
    int extern_fn_count;
    /* Generics: `generics` has the names of the type parameters */
    TypeExpr **generic_defaults;
    char **any_size; int any_size_count;  /* the parameters with `?Sized`: such a T can be `str` */
    struct Bound { TypeExpr *of, *trait; } *bounds;  /* `T: Trait`, wherever it is written; for a trait `Self: Super` */
    int bound_count;
    TypeExpr *trait_ref, *target_ref;  /* impl: both as they are written */
    bool wanted;            /* a type of the library that this program uses */
    bool swaps;             /* a function of the library that exchanges what its two `&mut` point to */
    bool captures, lends, trusted;  /* a closure; one that was made with something in it that may be gone before the program ends, though its type says `'static`; whether mir.c went by that type */
    bool found_out;         /* a type that generic.c made: what its parts are was found out, and a `'static` in there promises nothing */
    bool is_text;           /* a type of the library that is a text to the later stages: Path, OsStr */
    bool is_pointer;        /* one that stands for what is in it, as Box does: Arc, MutexGuard */
    bool is_read_only;      /* a pointer guard that cannot be written through: RwLockReadGuard */
    bool for_static;        /* it makes the first value of a `static`: what is lent in there lasts */
    bool is_mut_static;     /* `static mut` */
    struct Item *cell;      /* static: the function that lends the one value of it, which is made when it is first asked for */
    bool gives_own;         /* what it returns holds no reference to `self`, whatever `T` and `Self::Item` are */
    bool per_thread;        /* in `thread_local!`: each thread has a value of its own; also of the function that lends it */
    bool is_cell;           /* that function: its body is `{ &make() }` */
    bool in_unsafe;         /* a closure that is a function now, from an `unsafe` block */
    bool is_c_static;       /* a variable of C, `static NAME: T;` in an extern block: a function that reads it, and its name a call of that */
    bool is_called;         /* a C function of the library: only what is called is declared */
    bool check_only;        /* a generic function with stand-ins for its parameters: it is checked, and not compiled */
    bool boxed_dyn;         /* the enum that a `Box<dyn Trait>` is: each variant has a `Box` */
    bool self_in_box;       /* a method with `self: Box<Self>` */
    struct Item *of_impl;   /* of a method: where it is written */
    TypeExpr *gives_out;    /* generic.c, of a copy: a `&` that K stands for in `I: Iterator<Item = K>` */
    struct Item *on_drop, *on_debug, *on_eq, *on_order, *on_clone, *on_write, *on_read, *on_put;  /* on_put: insert() or push() of a set, a map or a list of the library. The others: */  /* struct or enum: what it has of its own for these, where nobody wrote the call */
};

typedef struct ModuleAst {
    const Included *included;
    TypeExpr **arrays;      /* `[T; N]` with a name for its length */
    int array_count;
    Expr **repeats;         /* `[x; N]`, where N is no number */
    int repeat_count;
    int file_id;
    char *name;
    Attr *inner_attrs;
    int inner_attr_count;
    Item **items;
    int item_count;
    TypeExpr **types;  /* every type that is written as a name, wherever it stands */
    int type_count;
    Expr **paths;      /* every expression that may name a type: `T::f`, `T { .. }` */
    int path_count;
    Expr **callees; int callee_count; /* `f` of every `f(..)` */
    bool methods;  /* it calls something that clack_methods.cl may have */
    Pattern **pats;    /* every pattern that may name one */
    int pat_count;
    TypeExpr **trait_refs;  /* every trait that is asked for or implemented */
    int trait_ref_count;
    char *path;        /* where it is mounted; NULL for the root */
    bool rust_dialect;
    bool strict_linear;
    bool default_total;
    bool default_never_panics;
    bool forbid_unsafe;
    bool raw;              /* it names a raw pointer */
    bool serde;             /* it names serde_json */
    bool abstract;     /* it has type parameters, traits or the like: generic.c has work to do */
    bool per_thread;        /* it has a thread_local!, which is written with the library */
    bool keeps_chars;       /* `let mut c = s.chars();` */
    int callables;     /* how many `Fn(..)` are in it that are not written out */
} ModuleAst;

ModuleAst *clack_parse(Arena *arena, const TokenList *tokens, int file_id,
                       const char *mod_name, DiagList *diags);
void clack_says_why(Arena *arena, ModuleAst *root, DiagList *diags);

/* ---- Sema / Program Symbol Table ---- */
/* The places in a list that have a name, in the order of the list: for (int i=clack_named(&x,name);i>=0;i=x.next[i]) */
typedef struct NameIndex { const char **names; int *slots, *next, *tails; int cap; } NameIndex;
int clack_named(const NameIndex *x, const char *name);
typedef struct SemaProgram {
    bool whole;  /* generic.c has seen it */
    const SourceSet *ss;
    ModuleAst **modules;
    int module_count;
    Item **all_fns;
    int fn_count;
    Item **all_structs;
    int struct_count;
    Item **all_enums;
    int enum_count;
    Item **all_consts;
    int const_count;
    Item **all_uses;
    int use_count;
    Item **all_extern_fns;
    int extern_fn_count;
    Item **all_impls;
    int impl_count;
    Item **all_traits;
    int trait_count;
    int unsafe_block_count;
    bool has_rust_dialect;
    /* By name, once the checker is done. `fns` as in all_fns, `types` as in all_structs and then all_enums, `methods` as in `method` below,
     * `externs` as in all_extern_fns. `variants` as in `variant`. */
    NameIndex fns, types, methods, externs, variants, impls;  /* impls: by the type they are for */
    struct Method { Item *impl, *fn; } *method;
    struct VariantOf { Item *of; int at; } *variant;
    int library_file, traits_file;  /* the library's own sources, or below 0 */
} SemaProgram;

/* ---- Type parameters and traits (generic.c) ----
 * Every generic item is compiled once for each set of types it is used with. When this returns, `p` has only plain functions and types. */
typedef struct MirProgram MirProgram;
typedef struct GenericHost {
    void *sema;
    Item *(*fn)(void *sema, const Item *from, Expr *e);      /* the function an expression names; the expression is rewritten to its unique name */
    Item *(*constant)(void *sema, const Item *from, Expr *e);
    Item *(*in_c)(void *sema, const Item *from, Expr *e);    /* the same for a function in C */
    void (*to_use)(void *sema, const Item *from, Item *fn, Expr *e);   /* an error where the name of a function that is private to another package is written */
    Item *aliases;
} GenericHost;
void clack_generics(Arena *arena, SourceSet *ss, SemaProgram *p, const GenericHost *host, DiagList *diags);
/* After the borrow checker: takes out what was there only to be checked. */
void clack_generics_checked(Arena *arena, SemaProgram *p, MirProgram *mir, bool strict, DiagList *diags);
/* Writes the names of concrete types in messages as a reader knows them: `Stack<i64>`. */
void clack_generic_names(Arena *arena, DiagList *diags);
/* ---- Closures and iterator chains (closures.c) ---- */
typedef struct ClosureEnv {
    Arena *a; DiagList *d; void *sema; int *serial;
    char *(*type_of)(void *,Expr *);                 /* checks an expression ahead of time */
    Expr *(*held)(void *,const char *);              /* the closure in the variable of this name, or NULL */
    char *(*local)(void *,const char *,bool *mut);   /* the type of the variable of this name, or NULL */
    TypeExpr *(*found)(void *,const char *);         /* the same with all that it holds, where that is known */
    int (*copied)(void *,const char *type);          /* 1 yes, 0 no, -1 not known */
    bool (*any_own)(void *,const char *method);      /* whether a type of the program has such a method */
    bool (*own)(void *,const char *method,Expr *on); /* whether this value may have it */
    int (*takes)(void *,const char *method,const char *type);  /* that method takes its receiver 1: by value, 2: by `&mut`, 3: by `&`; 0: there is none */
    Item *(*taker)(void *,Expr *call,char **type,bool *refers);  /* the function a call means, if it takes a closure; the type it is a method of */
    void (*named)(void *,Expr *);                    /* makes the name of a function mean that wherever it is written */
    Item *(*here)(void *);                           /* the function whose names are used here */
    int (*is_chain)(void *,const char *);            /* the variable holds what a chain gave: 1 in its order, 2 what is still to come, the next one last */
    void (*constant)(void *,Pattern *,Item *in);     /* a name in a pattern that is a constant for that function (NULL: the one at hand) becomes its value */
    bool (*is_fn)(void *,Expr *);                    /* this name is one of a function of the program */
    bool (*own_type)(void *,const char *);           /* this is a type of the program */
    ModuleAst **ready;                               /* what closures.c has in Clack, once it is read */
} ClosureEnv;
bool clack_callable(const TypeExpr *t);   /* a trait that says what can be called: `Fn(A) -> B` */
bool clack_to_call(const TypeExpr *t);    /* `dyn Fn(A) -> B`, `impl Fn(A) -> B` */
bool clack_keeps(const char *method);     /* a method of the library that puts what it is given somewhere */
bool clack_consumes(const char *method);  /* one that takes its receiver */
/* Which parameters are closures that are written out where the function is called, for the functions of these modules. */
void clack_closure_params(Arena *a, ModuleAst **m, int count);
/* `text.find("=")` is a position, or -1, where a number is wanted, and an Option as in Rust everywhere else. */
bool clack_is_find(const Expr *e);
bool clack_some_or_none(const Expr *e);
/* What `block->stmts[at]` names is used as an Option further on. */
bool clack_used_as_option(const Expr *block, int at);
bool clack_char_predicate(const char *method,int args);
/* Writes e out as plain code if it is a chain or gives a closure to the library or calls one. False when it is something else. */
bool clack_expand(const ClosureEnv *env,Expr *e);
Expr *clack_hold(const ClosureEnv *env,Expr *closure,bool mut,Stmt ***lets,int *count);
/* `let mut name = e;` in the block `in`, before its statement `from`: true if e is an iterator that is gone through step by step. */
int clack_iterates(const ClosureEnv *v,Expr *e);
bool clack_hold_chain(const ClosureEnv *env,Expr *e,const char *name,Expr *in,int from);
void clack_over_option(Arena *,Expr *e,Expr *on,bool result,bool lend,bool mut,int serial);
size_t clack_plain_name(const char *name);  /* how much of a name stands in the program */

void clack_no_star(DiagList *diags,Expr *e);  /* `*p` of a raw pointer is refused */
struct PackageSet;      /* package.h */
void clack_index_names(Arena *arena, SemaProgram *p);
bool clack_sema_check(Arena *arena, SourceSet *ss, ModuleAst *root_mod,
                      const char *base_dir, const struct PackageSet *packages, SemaProgram *out_prog, DiagList *diags);

/* ---- Authoritative Typed MIR + Path-Sensitive Borrow & Linearity Checker ---- */
typedef enum MirOp {
    MIR_NOP = 0,
    MIR_CONST_INT,
    MIR_CONST_FLOAT,
    MIR_CONST_BOOL,
    MIR_CONST_STR,
    MIR_ASSIGN,
    MIR_MOVE,
    MIR_BINOP,
    MIR_UNOP,
    MIR_CALL,
    MIR_INDEX,
    MIR_BORROW_SHARED,
    MIR_BORROW_MUT,
    MIR_DROP,
    MIR_REQUIRE,
    MIR_ENSURE,
    MIR_PROVE,
    MIR_INVARIANT,
    MIR_UNSAFE_MARK,
    MIR_FFI_CALL
} MirOp;

typedef struct MirLocal {
    int id;
    char *name;
    char *type_name;
    bool is_mut;
    bool is_linear;
    bool is_copy;
    bool is_param;
    bool view;              /* a copy of a part of what a shared reference refers to: every use of it makes another */
    signed char refs;       /* its value, or what it refers to, can hold references: 1 yes, -1 no, 0 not known */
    bool lent_text;         /* `*k` of a `&String`: its type is that reference, and `&*k` is the same one */
    bool seen;              /* the name a pattern gives to what it found behind a `&`, or the part it was bound from */
    bool frozen;            /* a copy bound through a `&mut` to a shared reference: it cannot be changed */
    bool for_good;          /* a window into a constant or a `static`, which stays where it is */
    bool window;            /* a name a pattern or a loop gives for a place behind a `&`: a borrow of it is one of that place */
    bool pointer;           /* `let r = &place;`: surely a pointer to that, and never changed */
    bool own_list;          /* `let it = p.v.iter();`: code generation makes a list of its own of it, and what is taken out of that is a copy */
    bool behind_claim;      /* a part of what such a name refers to */
    bool claims;            /* a name that a pattern gives, of what is a reference by its type: code generation sees whether it is a pointer */
    bool keeps;             /* the value of a block, a branch or a loop that comes from a `window`: perhaps a reference, whatever its type */
    bool only_looked;       /* a name of a pattern while the condition of its arm is worked out: nothing can be taken out of it yet */
    bool lent;              /* a name for something with a `&mut` in it that is seen through a `&` */
    bool refers;            /* what is copied into it here is a reference in Rust: `Some(x)` of an `x` that is a `window` */
    unsigned char bytes;    /* the bytes of a text that is lent, or one of them (views.h) */
    bool taken_out;         /* `&x` in a pattern: a copy in Rust, too */
    bool past;              /* a name in a call that was written out: nobody can use it after the statement of the call */
    bool parts;             /* it is or holds a view of a text (views.h), whatever its type says */
    bool peek;              /* a copy read out of a place: nothing is owed for it until it is taken from there */
    int once;               /* `let x;`: the local that is used up when x gets its value, plus one */
    bool gate;              /* .. and that is one of those */
    unsigned char in_place; /* of an arm: a variable of the function around it, 1 to look at, 2 to change */
    TypeExpr *full;         /* the whole type, with what a container holds, where it is known; type_name leaves that out */
    const char *spelled; TypeExpr *says;  /* mir.c: the type that the name `spelled` says */
    Span span;
} MirLocal;

/* How a value gives access to what it is about: it is the thing itself, or a reference with only `&mut` on the way, or one with a
 * `&` on the way. Every rule that depends on this asks here, never the spelling `resolved_type`, which may leave it open. */
typedef enum { REACH_UNKNOWN, REACH_OWNED, REACH_MUT, REACH_SHARED } Reach;
bool clack_only_views(unsigned char texts);  /* views.h */
Reach clack_reach_type(const TypeExpr *t);
Reach clack_reach(const Expr *e);
bool clack_gives_ref(const Expr *e);
bool clack_names_list(const Stmt *st);  /* `let it = v.iter();` */  /* whether a variable made from e is a pointer in the generated code, because its type says so */
/* Reports it when `e`, of the type `got`, cannot go where a `want` is; a literal becomes one. */
void clack_check_type(Arena *a,DiagList *d,Expr *e,char *want,char *got);

typedef struct MirInst {
    MirOp op;
    int dst;
    int src1;
    int src2;
    TokenKind bin_op;
    bool within;              /* a pattern takes a part of what this is, and not all of it */
    bool proved_safe;     /* set ONLY by verify.c when statically discharged */
    bool proved_u32_div;  /* both operands fit u32 on every path to / or % */
    bool only_named;      /* a field is named to be written, not read: something may have been taken out of it */
    int64_t int_val;
    double float_val;
    char *str_val;
    char *part;           /* the one field of src1 that is read, lent or written; for a value being put together or taken apart, the field it goes to or comes from; NULL: all of it, or not known */
    const char *variant;  /* "Ok" or "Err": src1 is a Result, and is this one here */
    Expr *expr_ref;       /* original expression for contract prover */
    Span span;
} MirInst;

typedef enum MirTermKind {
    TERM_NONE = 0,
    TERM_GOTO,
    TERM_BRANCH,
    TERM_RETURN,
    TERM_PANIC
} MirTermKind;

typedef struct MirBlock {
    int id;
    MirInst *insts;
    int inst_count;
    int inst_cap;
    MirTermKind term;
    int cond_local;
    Expr *cond_expr;
    int target_true;
    int target_false;
    int ret_local;
} MirBlock;

typedef struct MirFunc {
    char *name;
    Item *ast_item;
    MirLocal *locals;
    int local_count;
    int local_cap;
    MirBlock *blocks;
    int block_count;
    int block_cap;
    bool is_total;
    bool is_never_panics;
    bool is_pure;
    int unsafe_count;
} MirFunc;

struct MirProgram {
    MirFunc *funcs;
    int func_count;
};

/* Library methods that change what they are called on. */
bool clack_only_vec(const char *name);  /* what a part of a list does not have */
bool clack_mutates_receiver(const char *method);
void clack_mir_sha256(const MirProgram *mir, char out[65]);
bool clack_build_and_check_mir(Arena *arena, const SemaProgram *sema,
                               MirProgram *out_mir, DiagList *diags);

/* ---- MIR Static Contract Prover & Evidence Ledger ---- */
typedef enum ObligStatus {
    OBLIG_PROVED = 0,
    OBLIG_RUNTIME_CHECKED = 1,
    OBLIG_UNPROVED = 2
} ObligStatus;

typedef struct ProofObligation {
    char *func_name;
    char *kind;          /* requires | ensures | prove | invariant | overflow | div_zero | bounds | shift */
    char *expr_text;
    Span span;
    ObligStatus status;
    char *reason;
} ProofObligation;

typedef struct VerifyReport {
    ProofObligation *obligations;
    int count;
    int cap;
    int proved_count;
    int runtime_checked_count;
    int unproved_count;
    bool analysis_incomplete;
    const char *assurance_level; /* "checked" | "contract-verified" */
} VerifyReport;

bool clack_verify_mir(Arena *arena, const SemaProgram *sema, MirProgram *mir,
                      bool strict_mode, VerifyReport *out_report, DiagList *diags);
bool clack_write_evidence_json(const char *path, const SourceSet *ss,
                               const SemaProgram *sema, const MirProgram *mir,
                               const VerifyReport *rep, const char *target,
                               const char *cc_version, const char *compiler_sha256,
                               const char *binary_sha256);
bool clack_export_antt(const char *out_dir, const SemaProgram *sema,
                       const MirProgram *mir, const VerifyReport *rep);

/* ---- Tests (proptest.h, testcache.c) ---- */
typedef struct ClackTest {
    const char *name, *entry;    /* the C function that runs it */
    const Item *fn;
    bool ignored, given, alone, panics_with;  /* panics_with: #[should_panic(expected = "..")] */
    const char *skip;            /* why it cannot be run, or NULL */
    char key[65];                /* what its result depends on; "" when it has to be run every time, and then `reaches` says why */
    const char *reaches;
    bool changes;                /* it reaches something that changes things outside of the program */
    bool proved;
    int64_t *words; int word_count;       /* the numbers and the texts in the code it reaches */
    const char **texts; int text_count;
} ClackTest;
typedef struct ClackTests { ClackTest *v; int n, cap; Arena *arena; struct TestIndex *index; } ClackTests;
/* Works out `key`, `reaches`, `words` and `texts` of each from the generated C. `salt`: what else a result depends on. */
void clack_test_keys(Arena *a, const char *c, size_t len, ClackTests *tests, const SourceSet *ss, const char *salt);
/* The same C with only what the tests with `run[i]` reach; in the table the others have no function. After clack_test_keys, while its C is
 * still there. False when it would not be less than half of it. with_c: C files of the project may call what is not `static`. */
bool clack_test_slice(ClackTests *tests, const bool *run, bool with_c, StrBuf *out);

/* ---- Verified-Semantics Portable C11 Backend ---- */
typedef struct CodegenOpts {
    bool emit_line_directives;
    bool emit_test_runner;
    bool emit_bench_runner;
    bool emit_c_header;
    bool release_mode;
    bool staticlib_mode;
    const char *header_out_path;
    const char *source_root;  /* a release build names sources from here on, not by where they are on this machine */
    bool system_heap;        /* C beside the program may give what Clack allocated to free() */
    bool contracts;          /* the tests are the functions with `requires` or `ensures` */
    struct ClackTests *tests;  /* filled in: what there is to run (testcache.c) */
    StrBuf *wasm;            /* for WebAssembly: what the module gives and takes comes here, for its loader */
    struct CUnits { StrBuf *v; int n; } *units;  /* a long program also in parts that are compiled side by side; none for a short one */
    bool opt_size;           /* prefer smaller code over aggressive unrolling/inlining */
    bool disable_opts;       /* skip optional fast-path loop transforms (used by --diff-opt) */
    bool gpu;                /* route eligible std::ml ops through Metal GPU with CPU fallback (--gpu) */
    struct BuildFacts *facts; /* optional optimizer facts collector (--emit-facts) */
} CodegenOpts;

typedef struct PassRefusal {
    char *pass;
    char *reason;
} PassRefusal;

typedef struct FnFact {
    char *name;
    char *file;
    uint32_t line;
    size_t c_bytes;
    int checks_kept;
    int checks_elided;
    char **passes;
    int pass_count, pass_cap;
    PassRefusal *refusals;
    int refusal_count, refusal_cap;
} FnFact;

typedef struct BuildFacts {
    FnFact *fns;
    int fn_count, fn_cap;
    int current_fn;
} BuildFacts;

void clack_facts_init(BuildFacts *f);
void clack_facts_free(BuildFacts *f);
int clack_facts_begin_fn(BuildFacts *f, const char *name, const char *file, uint32_t line);
void clack_facts_end_fn(BuildFacts *f, int idx, size_t c_bytes);
void clack_facts_add_pass(BuildFacts *f, const char *pass);
void clack_facts_add_refusal(BuildFacts *f, const char *pass, const char *reason);
void clack_facts_add_check(BuildFacts *f, bool elided);

/* Whether a path (`std::json::parse`) names a function of the standard library. */
int clack_library_method(const char *name);
const char *clack_sync_type(const char *path);        /* the name of a type of std::task after sema */
bool clack_is_sync_type(const char *name);
const char *clack_sync_returns(const char *of,const char *fn);  /* with T for what it carries; `of` ends in :: for a function */
bool clack_is_library_fn(const char *path);
const char *clack_library_type(const char *path);  /* what a library function returns; NULL when there is none of that name */
bool clack_library_text_field(const TypeExpr *t, const char *field);
/* How many arguments a method of a library type (`of` is its name, as `Vec` or `i64`) or a function (`of` is "Vec::", "fs::") takes; false when there is none of that name. */
bool clack_constant(const Expr *e);  /* a number, a bool or a character that is written out */
bool clack_trims(const char *name);  /* trim, trim_start or trim_end */
bool clack_empty_list(const Expr *e);  /* `[]` */
/* Whether `&e` is there as long as the program runs (lasting.h). `local`: whether this names a variable. */
bool clack_lasts(const SemaProgram *p,const Expr *e,bool (*local)(void *,const Expr *),void *at);
bool clack_type_lasts(const SemaProgram *p,const TypeExpr *t);
bool clack_library_args(const char *of,const char *name,int *least,int *most);
const char *clack_std_dir_note(const char *name);
/* CL3008 about a name that a `let` made without `mut`, `made`: says where that is, and carries the fix. False, and nothing said, where it is no such name. */
const char *clack_raw_note(int marks, uint32_t line);  /* lexer.c */
bool clack_not_mut(DiagList *d, const SourceSet *ss, Arena *a, Span at, const char *message, const char *name, Span made);
/* What to say with a wrong number of arguments; NULL for most. */
const char *clack_arity_note(const char *name, int given);
const char *clack_std_dir_hint(const char *type);
const char *clack_call_name(void *sema,const Item *fn,const char *name);
const char *clack_arity_message(Arena *a,const char *name,int least,int most,int given);
char *clack_near_text_method(Arena *a, const char *name);
bool clack_is_library_method(const char *name);
const char *clack_library_fn(const char *path);  /* the full name of the library function a path means, or NULL */
bool clack_codegen_c(const SemaProgram *sema, const MirProgram *mir,
                     const SourceSet *ss, const CodegenOpts *opts,
                     StrBuf *out_c, StrBuf *out_h, DiagList *diags);

/* ---- Global Content-Addressed Build Cache (CAS) ---- */
typedef struct CasStats {
    int entry_count;
    int64_t total_bytes;
    char root_dir[4096];
} CasStats;

void clack_cas_root(char *out, size_t cap);
bool clack_cas_ensure_dir(const char *root);
void clack_cas_compute_key(const SourceSet *ss, const char *compiler_sha,
                           const char *target, const char *cc_ver,
                           int opt_level, bool test_mode, bool strict_verify,
                           char out_key[65]);
bool clack_cas_ensure_runtime(const char *rt_dir, const char *cc,
                              const char *target, int opt_level,
                              char *out_lib_path, size_t out_cap,
                              char *out_cc_ver, size_t cc_ver_cap);
/* Optional runtime modules. The core archive (libclack_rt.a) stays free of
 * sockets, threads and libcurl; each module below is its own lazily built
 * CAS archive, linked only into programs whose generated C references it. */
enum { CLACK_RT_MOD_SIM = 1u, CLACK_RT_MOD_HTTP = 2u, CLACK_RT_MOD_NET = 4u, CLACK_RT_MOD_THREAD = 8u, CLACK_RT_MOD_GPU = 16u, CLACK_RT_MOD_ML = 32u, CLACK_RT_MOD_STD = 64u, CLACK_RT_MOD_CHECK = 128u, CLACK_RT_MOD_COUNT = 8 };
const char *clack_runtime_mod_name(int index);       /* "sim", "http", "net", "thread", "gpu", "ml", "std", "check" */
unsigned clack_runtime_mods_used(const char *c_text); /* CLACK_RT_MOD_* bit set */
/* core_lib_path is the archive returned by clack_cas_ensure_runtime; the
 * module is compiled against the header published beside it. out_deps
 * receives the modules the module's own source refers to. */
bool clack_cas_ensure_runtime_mod(const char *core_lib_path, int mod_index, const char *cc,
                                  const char *cc_ver, const char *target, int opt_level,
                                  char *out_lib_path, size_t out_cap, unsigned *out_deps);
void clack_cas_used(const char *path);
bool clack_cas_lookup_bin(const char *key, char *out_bin_path, size_t cap);
bool clack_cas_is_whole(const char *key, const char *sha);  /* whether that is the hash the program was kept with */
bool clack_cas_store_bin(const char *key, const char *src_bin_path,
                         char *out_bin_path, size_t cap);
bool clack_cas_lookup_obj(const char *key, char *out_obj_path, size_t cap);
bool clack_cas_store_obj(const char *key, const char *src_obj_path);
CasStats clack_cas_stats(void);
int clack_cas_gc(const char *max_size, const char *older_than);
bool clack_cas_use(bool create);  /* until clack_cas_leave() nothing is removed from the cache */
void clack_cas_leave(bool prune);

/* ---- Driver & CLI ---- */
/* What a check has found out, while all of it is still there. `diags` has what `clack check` would print. */
typedef struct ClackSeen {
    const SourceSet *ss; const SemaProgram *sema; const MirProgram *mir; const VerifyReport *proofs; const DiagList *diags;
    const struct PackageSet *packages; bool ok;
    int of;                      /* 0: all of the program; 1: of what an edit can have changed; 2: nothing, for no edit matters */
} ClackSeen;
typedef struct BuildRequest {
    const char *input_path;      /* .cl/.rt/.rs file or project directory */
    const char *output_path;     /* explicit -o path or NULL */
    const char *eval_source;     /* materialize input_path while protected by the cache lock */
    bool eval_from_arg;          /* true for `clack -e '...'`, false for `clack -e -` */
    const char *target;          /* e.g. aarch64-apple-darwin, x86_64-unknown-linux-gnu */
    const char *crate_type;      /* bin | staticlib | cdylib */
    const char *evidence_path;   /* --emit-evidence path */
    const char *antt_out_dir;    /* --emit-antt dir */
    const char *header_out_path; /* --emit-header path */
    bool release;
    bool json_diag;
    bool test_mode;
    bool bench_mode;
    bool check_only;
    bool verify_strict;
    bool no_cache;
    bool strip_binary;
    bool gpu;
    bool verbose;
    const char *loader_out_path; /* --emit-loader path: JavaScript that loads a WebAssembly module */
    bool locked, offline;        /* packages: keep clack.lock as it is; ask no network */
    const char *features;        /* --features a,b */
    bool contracts;              /* test: --contracts */
    const char *save, *compare, *against;  /* bench */
    bool fail_on_regression;
    struct TestRun *tests;       /* testrun.h: which tests there are, and which have to be run */
    int run_argc;
    char **run_argv;
    void (*seen)(void *at, const ClackSeen *);  /* a check for the language server: told instead of printed */
    void *seen_at;
    bool seen_parts;             /* it is enough to look at what the edits since the last such check can have changed */
    bool whole;                  /* go through the stage that knows all types, whatever the program looks like */
    bool diff_opt;               /* run: compare unoptimized vs optimized execution */
    bool opt_size;               /* build: optimize for binary size (-Oz/-Os) */
    bool fix;                    /* check: apply unambiguous diagnostic fixes */
    bool dry_run;                /* check --fix: show unified diff without writing */
    bool pgo_train;              /* build: instrument, train with run_argv, rebuild with PGO */
    bool no_opt;                 /* internal: disable backend and codegen optimizations */
    const char *facts_path;      /* --emit-facts path */
    const char *pgo_use;         /* --pgo-use profile path */
} BuildRequest;

int clack_cmd_new(const char *name);
int clack_cmd_build(const BuildRequest *req, char *out_bin_path, size_t out_cap);
int clack_cmd_run(const BuildRequest *req);
int clack_cmd_eval(const BuildRequest *req, const char *code);
int clack_cmd_test(const BuildRequest *req);
int clack_bench_run(const BuildRequest *req, const char *program);  /* benchrun.c */
int clack_cmd_bench(const BuildRequest *req);
int clack_cmd_check(const BuildRequest *req);
int clack_cmd_check_fix(const BuildRequest *req);
int clack_cmd_verify(const BuildRequest *req);
int clack_cmd_fmt(const char *path, bool check_only);
int clack_cmd_doctor(bool json_out);
int clack_cmd_cache(const char *subcmd, const char *max_size, const char *older_than, bool json_out);
int clack_cmd_migrate(const char *path);

/* ---- Language server (lsp*.c) ---- */
/* Told of the type of every expression and name, and of the function every call means, as generic.c finds them. NULL in every other command. */
typedef struct ClackWatch { void (*type)(Span at, const TypeExpr *type, const char *name); void (*calls)(Span at, const Item *fn); void (*all)(const SourceSet *ss, const SemaProgram *sema); } ClackWatch;  /* `all`: that was the last of them, and none was an error */
extern const ClackWatch *clack_watch;
/* The text of a file as an editor has it, not saved yet; NULL for any other file. */
extern const char *(*clack_unsaved)(const char *path, size_t *len);
/* Where the program of a folder begins; NULL if its clack.toml does not say it in a way that can be read. */
const char *clack_entry_of(Arena *a, const char *root);
bool clack_format_text(const char *path, const char *text, size_t len, StrBuf *out);
int clack_cmd_lsp(int argc, char **argv);

#endif /* CLACK_H */
