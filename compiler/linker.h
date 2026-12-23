/* Clack Stage 0: the built-in linkers (macho.c, elf.c) and the runtime inside the compiler (embed.c). */
#ifndef CLACK_LINK_H
#define CLACK_LINK_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct LinkInput {
    const uint8_t *data;
    size_t len;
    const char *name;
    bool runtime;        /* of the runtime: only its public functions keep their names */
} LinkInput;
typedef struct LinkOptions {
    const char *name;    /* what the signature calls the program */
    bool symbols;        /* keep the names of functions */
    bool curl;           /* std::http is used */
    const char *debug;   /* where to write the debugging information of the first object, or NULL */
} LinkOptions;
/* This system is one of those that the compiler can link for by itself. */
bool clack_has_linker(void);
/* Makes an executable at `path`. False when this is a case for the system's linker, with the reason in `why`. */
bool clack_link_native(const LinkInput *in, int count, const LinkOptions *opt, const char *path, char *why, size_t why_cap);

/* A file of the runtime that is inside the compiler: a source ("clack_rt.c", "clack_rt.h") or the object that the compiler's own
 * build made of it ("clack_rt.o"), or, except on a Mac, the archive with that object ("libclack_rt.a"). NULL when this compiler was built without them. */
const uint8_t *clack_embedded(const char *name, size_t *len);
/* The same objects can be used with the C library of this machine. */
bool clack_embedded_fits(void);

#endif
