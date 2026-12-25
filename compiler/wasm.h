/* Clack Stage 0: WebAssembly (wasm.c). The driver treats it as one more target; what differs is here. */
#ifndef CLACK_WASM_TARGET_H
#define CLACK_WASM_TARGET_H
#include "clack.h"

typedef struct WasmTools {
    const char *cc, *ld;  /* NULL where there is none */
    const char *old_ld;   /* one that is there, but cannot do what is asked of it */
    char said[512];       /* what they are, for keys and for `clack doctor` */
    int major;           /* of the compiler */
    bool together;        /* the linker is of the same version, so that it can read what the compiler keeps for it */
} WasmTools;
bool clack_is_wasm(const char *target);
/* A clang that can compile for WebAssembly, and wasm-ld. It looks once. */
const WasmTools *clack_wasm_tools(void);
/* Runs a program of tests, whose command has `n` words: each test in an instance of its own. */
int clack_wasm_test(Arena *a, const char **argv, int n, bool verbose);
/* What is missing and how to get it, as plain sentences. */
void clack_wasm_missing(StrBuf *out);
int clack_wasm_cc_args(const char **args, const char *cc, const char *target, int opt);
/* The folder with the runtime as objects, and the headers. `root` is the cache, or a folder of the build's own. */
bool clack_wasm_runtime(Arena *a, const char *root, const char *cc, const char *target, int opt, bool verbose, char *dir, size_t cap);
/* Refuses what the module could not do there, by what its exports come to. */
bool clack_wasm_allowed(Arena *a, const SourceSet *ss, const char *target, const char *c_text, DiagList *diags);
/* `told` is what the code generator says of the functions (wasm_glue.h). */
bool clack_wasm_link(Arena *a, const char *target, const char *dir, const char *const *objects, int count, const char *const *libs, int lib_count,
                     const char *told, const char *names_file, bool strip, int opt, bool verbose, const char *result);
/* JavaScript that loads the module at `wasm` (as it is seen from there), or its types. */
void clack_wasm_loader(Arena *a, const char *told, const char *wasm, bool types, StrBuf *out);
/* What starts a program for WASI on this computer, before its own arguments; 0 with a message when nothing does. */
int clack_wasm_runner(Arena *a, const char *program, const char **argv);
#endif
