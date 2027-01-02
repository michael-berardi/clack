/* Clack Stage 0: the runtime inside the compiler, so that a first build does not start by compiling it.
 *
 * build.sh makes the objects and passes their folder as CLACK_EMBED. Without it (build.ps1) there is nothing here, and the
 * runtime is compiled from its source when it is first needed. */
#include "clack.h"
#include "linker.h"

#if defined(CLACK_EMBED) && defined(__GNUC__)
#ifdef __GLIBC__
#include <gnu/libc-version.h>
#endif
#ifdef __APPLE__
#define SECTION ".section __TEXT,__const\n"
#define NAME(s) "_" #s
#elif defined(_WIN32)
#define SECTION ".section .rdata,\"dr\"\n"
#define NAME(s) #s
#else
#define SECTION ".section .rodata\n"
#define NAME(s) #s
#endif
#define FILE_IN(s, path) \
    __asm__(SECTION ".globl " NAME(s) "\n.balign 16\n" NAME(s) ":\n.incbin \"" path "\"\n.globl " NAME(s##_end) "\n" NAME(s##_end) ":\n.byte 0\n.text\n"); \
    extern const uint8_t s[], s##_end[];
/* On a Mac the object, for the built-in linker; elsewhere the archive that holds it, for the system's linker. */
#ifdef __APPLE__
#define MADE(s) "clack_" #s ".o"
#else
#define MADE(s) "libclack_" #s ".a"
#endif
#define UNIT(s) FILE_IN(clack_in_##s##_c, CLACK_EMBED "/clack_" #s ".c") FILE_IN(clack_in_##s##_made, CLACK_EMBED "/" MADE(s))
FILE_IN(clack_in_header, CLACK_EMBED "/clack_rt.h")
FILE_IN(clack_in_wasm_h, CLACK_EMBED "/clack_wasm.h") FILE_IN(clack_in_wasm_c, CLACK_EMBED "/clack_wasm.c") FILE_IN(clack_in_wasm_tasks, CLACK_EMBED "/clack_wasm_tasks.h")
FILE_IN(clack_in_win_h, CLACK_EMBED "/clack_win.h") FILE_IN(clack_in_win_rt, CLACK_EMBED "/clack_win_rt.h") FILE_IN(clack_in_win_std, CLACK_EMBED "/clack_win_std.h") FILE_IN(clack_in_win_http, CLACK_EMBED "/clack_win_http.h")
UNIT(rt) UNIT(sim) UNIT(http) UNIT(net) UNIT(thread) UNIT(gpu) UNIT(ml) UNIT(std) UNIT(check)
#define ROWS(s) {"clack_" #s ".c", clack_in_##s##_c, clack_in_##s##_c_end}, {MADE(s), clack_in_##s##_made, clack_in_##s##_made_end}
static const struct { const char *name; const uint8_t *from, *to; } files[] = {
    {"clack_rt.h", clack_in_header, clack_in_header_end}, {"clack_wasm.h", clack_in_wasm_h, clack_in_wasm_h_end}, {"clack_wasm.c", clack_in_wasm_c, clack_in_wasm_c_end}, {"clack_wasm_tasks.h", clack_in_wasm_tasks, clack_in_wasm_tasks_end},
    {"clack_win.h", clack_in_win_h, clack_in_win_h_end}, {"clack_win_rt.h", clack_in_win_rt, clack_in_win_rt_end}, {"clack_win_std.h", clack_in_win_std, clack_in_win_std_end}, {"clack_win_http.h", clack_in_win_http, clack_in_win_http_end}, ROWS(rt), ROWS(sim), ROWS(http), ROWS(net), ROWS(thread), ROWS(gpu), ROWS(ml), ROWS(std), ROWS(check)
};

const uint8_t *clack_embedded(const char *name, size_t *len) {
    for (size_t i = 0; i < sizeof(files) / sizeof(*files); ++i) if (!strcmp(files[i].name, name)) {
        if (files[i].from == files[i].to) return NULL;  /* left out by build.sh */
        *len = (size_t)(files[i].to - files[i].from);
        return files[i].from;
    }
    /* "clack_rt.o" out of "libclack_rt.a": the first member that is not an index. */
    size_t n = strlen(name), size = 0;
    char lib[64];
    if (n < 3 || n > 48 || strcmp(name + n - 2, ".o")) return NULL;
    snprintf(lib, sizeof(lib), "lib%.*s.a", (int)n - 2, name);
    const uint8_t *in = clack_embedded(lib, &size), *end = in ? in + size : NULL;
    for (in = in ? in + 8 : NULL; in && end - in > 60;) {
        size_t member = 0;
        for (int i = 48; i < 58 && in[i] >= '0' && in[i] <= '9'; ++i) member = member * 10 + (size_t)(in[i] - '0');
        if (member > (size_t)(end - in) - 60) return NULL;
        if (in[0] != '/' || (in[1] != ' ' && in[1] != '/' && in[1] != 'S')) { *len = member; return in + 60; }
        in += 60 + member + (member & 1);
    }
    return NULL;
}

bool clack_embedded_fits(void) {
#if defined(__APPLE__) || defined(_WIN32)
    return true;
#elif defined(__GLIBC__)
    /* An object may need a function that an older C library does not have. */
    int major = 0, minor = 0;
    return sscanf(gnu_get_libc_version(), "%d.%d", &major, &minor) == 2 && (major > __GLIBC__ || (major == __GLIBC__ && minor >= __GLIBC_MINOR__));
#else
    return false;
#endif
}
#else
const uint8_t *clack_embedded(const char *name, size_t *len) { (void)name; *len = 0; return NULL; }
bool clack_embedded_fits(void) { return false; }
#endif
