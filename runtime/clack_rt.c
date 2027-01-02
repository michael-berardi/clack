/* Clack Stage-0 standard library runtime. Apache-2.0 */
#ifndef _WIN32
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif
#else
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#if defined(__MINGW32__) && !defined(__USE_MINGW_ANSI_STDIO)
#define __USE_MINGW_ANSI_STDIO 1
#endif
#endif

/* SHA-256's inner step (FIPS 180-4, sections 4.1.2, 4.2.2 and 6.2). The compiler uses it too, by including only this part of
 * the file (CLACK_SHA_ONLY). On 64-bit ARM it uses the processor's own SHA-256 instructions when they are there: always on a
 * Mac; on Linux the kernel says so while the program runs. On x86-64 the processor says so itself. Everywhere else it is plain C. */
#include <float.h>
#include <stddef.h>
#include <stdint.h>
#if defined(__SSE2__) && !defined(CLACK_SHA_ONLY)
#include <emmintrin.h>
#endif

#if defined(__aarch64__) && defined(__ARM_NEON) && !defined(__AARCH64EB__)
#if defined(__APPLE__) || defined(__ARM_FEATURE_CRYPTO) || defined(__ARM_FEATURE_SHA2)
#define CLACK_SHA_ARM 1
#define CLACK_SHA_TARGET
#elif defined(__linux__) && ((defined(__clang__) && __clang_major__ >= 16) || (!defined(__clang__) && defined(__GNUC__) && __GNUC__ >= 9))
#include <sys/auxv.h>
#define CLACK_SHA_ARM 2
#ifdef __clang__
#define CLACK_SHA_TARGET __attribute__((target("sha2")))
#else
#define CLACK_SHA_TARGET __attribute__((target("+crypto")))
#endif
#endif
#endif

#if defined(__x86_64__) && ((defined(__clang__) && __clang_major__ >= 7) || (!defined(__clang__) && defined(__GNUC__) && __GNUC__ >= 7))
#include <cpuid.h>
#include <smmintrin.h>
#define CLACK_SHA_X86 1
#endif

static const uint32_t clack_sha_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

#ifdef CLACK_SHA_ARM
#include <arm_neon.h>
#define CLACK_SHA_ROUNDS(w, at) do { \
        uint32x4_t wk_ = vaddq_u32(w, vld1q_u32(clack_sha_k + (at))), prev_ = abcd; \
        abcd = vsha256hq_u32(prev_, efgh, wk_); \
        efgh = vsha256h2q_u32(efgh, prev_, wk_); \
    } while (0)
#define CLACK_SHA_NEXT(a, b, c, d) vsha256su1q_u32(vsha256su0q_u32(a, b), c, d)
#define CLACK_SHA_LOAD(p) vreinterpretq_u32_u8(vrev32q_u8(vld1q_u8(p)))

CLACK_SHA_TARGET static void clack_sha_arm(uint32_t *state, const uint8_t *block, size_t count) {
    /* Four rounds per vector. Keep the state in registers across blocks,
     * advancing the 16-word message schedule in a rotating window. */
    uint32x4_t abcd = vld1q_u32(state), efgh = vld1q_u32(state + 4);
    while (count--) {
        uint32x4_t a0 = abcd, e0 = efgh;
        uint32x4_t w0 = CLACK_SHA_LOAD(block), w1 = CLACK_SHA_LOAD(block + 16);
        uint32x4_t w2 = CLACK_SHA_LOAD(block + 32), w3 = CLACK_SHA_LOAD(block + 48);
        for (unsigned i = 0; i < 48; i += 16) {
            CLACK_SHA_ROUNDS(w0, i);
            w0 = CLACK_SHA_NEXT(w0, w1, w2, w3);
            CLACK_SHA_ROUNDS(w1, i + 4);
            w1 = CLACK_SHA_NEXT(w1, w2, w3, w0);
            CLACK_SHA_ROUNDS(w2, i + 8);
            w2 = CLACK_SHA_NEXT(w2, w3, w0, w1);
            CLACK_SHA_ROUNDS(w3, i + 12);
            w3 = CLACK_SHA_NEXT(w3, w0, w1, w2);
        }
        CLACK_SHA_ROUNDS(w0, 48);
        CLACK_SHA_ROUNDS(w1, 52);
        CLACK_SHA_ROUNDS(w2, 56);
        CLACK_SHA_ROUNDS(w3, 60);
        abcd = vaddq_u32(abcd, a0);
        efgh = vaddq_u32(efgh, e0);
        block += 64;
    }
    vst1q_u32(state, abcd);
    vst1q_u32(state + 4, efgh);
}
#endif

#if !defined(CLACK_SHA_ARM) || CLACK_SHA_ARM == 2
static inline uint32_t clack_sha_ror(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

/* One round: instead of the eight values their names move on. Of the words only the last sixteen are kept. */
#define CLACK_SHA_ROUND(a, b, c, d, e, f, g, h, i) do { \
    uint32_t t_ = h + (clack_sha_ror(e, 6) ^ clack_sha_ror(e, 11) ^ clack_sha_ror(e, 25)) + (g ^ (e & (f ^ g))) + k[i] + w[i]; \
    d += t_; \
    h = t_ + (clack_sha_ror(a, 2) ^ clack_sha_ror(a, 13) ^ clack_sha_ror(a, 22)) + ((a & b) | (c & (a | b))); \
} while (0)
#define CLACK_SHA_EIGHT(i) do { \
    CLACK_SHA_ROUND(a, b, c, d, e, f, g, h, i);     CLACK_SHA_ROUND(h, a, b, c, d, e, f, g, i + 1); \
    CLACK_SHA_ROUND(g, h, a, b, c, d, e, f, i + 2); CLACK_SHA_ROUND(f, g, h, a, b, c, d, e, i + 3); \
    CLACK_SHA_ROUND(e, f, g, h, a, b, c, d, i + 4); CLACK_SHA_ROUND(d, e, f, g, h, a, b, c, i + 5); \
    CLACK_SHA_ROUND(c, d, e, f, g, h, a, b, i + 6); CLACK_SHA_ROUND(b, c, d, e, f, g, h, a, i + 7); \
} while (0)
#define CLACK_SHA_WORD(i) do { \
    uint32_t x_ = w[(i + 1) & 15], y_ = w[(i + 14) & 15]; \
    w[i] += (clack_sha_ror(x_, 7) ^ clack_sha_ror(x_, 18) ^ (x_ >> 3)) + w[(i + 9) & 15] + (clack_sha_ror(y_, 17) ^ clack_sha_ror(y_, 19) ^ (y_ >> 10)); \
} while (0)
#define CLACK_SHA_FOUR(i) CLACK_SHA_WORD(i); CLACK_SHA_WORD(i + 1); CLACK_SHA_WORD(i + 2); CLACK_SHA_WORD(i + 3)
static void clack_sha_plain(uint32_t *state, const uint8_t *block, size_t count) {
    for (; count--; block += 64) {
        uint32_t w[16];
        for (unsigned i = 0; i < 16; ++i) {
            const uint8_t *p = block + i * 4;
            w[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
        }
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (const uint32_t *k = clack_sha_k;;) {
            CLACK_SHA_EIGHT(0); CLACK_SHA_EIGHT(8);
            if ((k += 16) == clack_sha_k + 64) break;
            CLACK_SHA_FOUR(0); CLACK_SHA_FOUR(4); CLACK_SHA_FOUR(8); CLACK_SHA_FOUR(12);
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }
}
#undef CLACK_SHA_ROUND
#undef CLACK_SHA_EIGHT
#undef CLACK_SHA_WORD
#undef CLACK_SHA_FOUR
#endif

#ifdef CLACK_SHA_X86
/* The state is kept as the instructions want it: a, b, e, f and c, d, g, h. By their own names, as <immintrin.h> takes long to read. */
#define CLACK_SHA_ROUNDS(w, at) do { \
        __m128i wk_ = _mm_add_epi32(w, _mm_loadu_si128((const __m128i *)(const void *)(clack_sha_k + (at)))); \
        cdgh = (__m128i)__builtin_ia32_sha256rnds2((__v4si)cdgh, (__v4si)abef, (__v4si)wk_); \
        abef = (__m128i)__builtin_ia32_sha256rnds2((__v4si)abef, (__v4si)cdgh, (__v4si)_mm_shuffle_epi32(wk_, 0x0E)); \
    } while (0)
#define CLACK_SHA_NEXT(a, b, c, d) (__m128i)__builtin_ia32_sha256msg2((__v4si)_mm_add_epi32( \
        (__m128i)__builtin_ia32_sha256msg1((__v4si)(a), (__v4si)(b)), _mm_alignr_epi8(d, c, 4)), (__v4si)(d))
#define CLACK_SHA_LOAD(p) _mm_shuffle_epi8(_mm_loadu_si128((const __m128i *)(const void *)(p)), turn)
__attribute__((target("sha,sse4.1"))) static void clack_sha_x86(uint32_t *state, const uint8_t *block, size_t count) {
    const __m128i turn = _mm_set_epi64x(0x0c0d0e0f08090a0bLL, 0x0405060700010203LL);
    __m128i x = _mm_shuffle_epi32(_mm_loadu_si128((const __m128i *)(const void *)state), 0xB1);
    __m128i y = _mm_shuffle_epi32(_mm_loadu_si128((const __m128i *)(const void *)(state + 4)), 0x1B);
    __m128i abef = _mm_alignr_epi8(x, y, 8), cdgh = _mm_blend_epi16(y, x, 0xF0);
    for (; count--; block += 64) {
        __m128i a0 = abef, c0 = cdgh;
        __m128i w0 = CLACK_SHA_LOAD(block), w1 = CLACK_SHA_LOAD(block + 16);
        __m128i w2 = CLACK_SHA_LOAD(block + 32), w3 = CLACK_SHA_LOAD(block + 48);
        for (unsigned i = 0; i < 48; i += 16) {
            CLACK_SHA_ROUNDS(w0, i);
            w0 = CLACK_SHA_NEXT(w0, w1, w2, w3);
            CLACK_SHA_ROUNDS(w1, i + 4);
            w1 = CLACK_SHA_NEXT(w1, w2, w3, w0);
            CLACK_SHA_ROUNDS(w2, i + 8);
            w2 = CLACK_SHA_NEXT(w2, w3, w0, w1);
            CLACK_SHA_ROUNDS(w3, i + 12);
            w3 = CLACK_SHA_NEXT(w3, w0, w1, w2);
        }
        CLACK_SHA_ROUNDS(w0, 48);
        CLACK_SHA_ROUNDS(w1, 52);
        CLACK_SHA_ROUNDS(w2, 56);
        CLACK_SHA_ROUNDS(w3, 60);
        abef = _mm_add_epi32(abef, a0);
        cdgh = _mm_add_epi32(cdgh, c0);
    }
    x = _mm_shuffle_epi32(abef, 0x1B); y = _mm_shuffle_epi32(cdgh, 0xB1);
    _mm_storeu_si128((__m128i *)(void *)state, _mm_blend_epi16(x, y, 0xF0));
    _mm_storeu_si128((__m128i *)(void *)(state + 4), _mm_alignr_epi8(y, x, 8));
}
#undef CLACK_SHA_ROUNDS
#undef CLACK_SHA_NEXT
#undef CLACK_SHA_LOAD
static int clack_sha_there(void) {
    unsigned a, b, c, d;
    if (!__get_cpuid(1, &a, &b, &c, &d) || !(c & (1u << 9)) || !(c & (1u << 19))) return 0;  /* SSSE3, SSE4.1 */
    return __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b & (1u << 29)) != 0;
}
#elif defined(CLACK_SHA_ARM) && CLACK_SHA_ARM == 2
static int clack_sha_there(void) { return (getauxval(AT_HWCAP) & (1UL << 6)) != 0; }  /* HWCAP_SHA2 */
#endif

static inline void clack_sha_blocks(uint32_t *state, const uint8_t *block, size_t count) {
#if defined(CLACK_SHA_X86) || (defined(CLACK_SHA_ARM) && CLACK_SHA_ARM == 2)
    /* Asked once; two threads that ask at the same time get the same answer. */
    static int there;  /* 0: not known yet, 1: no, 2: yes */
    int is = __atomic_load_n(&there, __ATOMIC_RELAXED);
    if (!is) __atomic_store_n(&there, is = 1 + clack_sha_there(), __ATOMIC_RELAXED);
    if (is == 1) { clack_sha_plain(state, block, count); return; }
#endif
#if defined(CLACK_SHA_X86)
    clack_sha_x86(state, block, count);
#elif !defined(CLACK_SHA_ARM)
    clack_sha_plain(state, block, count);
#else
    clack_sha_arm(state, block, count);
#endif
}

#ifndef CLACK_SHA_ONLY
#include "clack_rt.h"
#include <errno.h>
#include <inttypes.h>
#include <locale.h>
#include <stdarg.h>
#include <time.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#endif
#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#define CLACK_NEON 1
#endif
#ifdef __wasm_simd128__
#include <wasm_simd128.h>
#endif
#ifdef CLACK_OS_WINDOWS
#include "clack_win.h"
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <wchar.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdatomic.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/clonefile.h>
#elif defined(__linux__)
#include <sys/ioctl.h>
#endif
#if defined(__APPLE__) || defined(__GLIBC__)
#include <execinfo.h>
#define CLACK_HAS_BACKTRACE 1
#ifdef __linux__
#include <elf.h>
#include <fcntl.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/stat.h>
#endif
#endif
#if defined(__linux__)
#include <sys/random.h>
#endif
#endif

/* Allocation and diagnostics */
#define CLACK_ON_NONE "called `Option::unwrap()` on a `None` value"
#ifdef __wasm__  /* as below, without what fills in a format: a small module has nothing else that needs it */
void clack_panic(const char *msg, const char *file, int line) {
    char digits[12], *at = digits + sizeof digits - 1;
    unsigned n = line < 0 ? 0 : (unsigned)line;
    *at = 0;
    do *--at = (char)('0' + n % 10); while (n /= 10);
    const char *const parts[] = {file ? file : "<unknown>", ":", at, ": panic: ", msg ? msg : "panic", "\n"};
    for (size_t i = 0; i < sizeof parts / sizeof *parts; ++i) fputs(parts[i], stderr);
    fflush(stderr);
    if (clack_stop_ops) clack_stop_ops->panicked(parts[4]);
    abort();
}
#else
void clack_panic(const char *msg, const char *file, int line) {
    if (!msg) msg = "panic";
    clack_panic_len(msg, strlen(msg), file, line);
}
#endif

/* What was printed before is seen. Not if a thread is busy printing: this one may be it. A panic is no crash: the program ends with 134, as after
 * abort(), but the system does not write a crash report about it. abort() is for who asks for it, or listens for SIGABRT. */
static void flush_stdout_safe(void) {
#ifdef _WIN32
    fflush(stdout);  /* there is no asking; a thread that prints is done soon */
#elif !defined(__wasm__)
    if (!ftrylockfile(stdout)) { fflush(stdout); funlockfile(stdout); }
#endif
}
static CLACK_NORETURN void stop_here(void) {
    flush_stdout_safe();
#if !defined(_WIN32) && !defined(__wasm__)
    fflush(stderr);
    const char *asked = getenv("CLACK_ABORT_ON_PANIC");
    struct sigaction now;
    bool heard = !sigaction(SIGABRT, NULL, &now) && now.sa_handler != SIG_DFL && now.sa_handler != SIG_IGN;
    if (!heard && (!asked || !*asked || !strcmp(asked, "0"))) _exit(134);
#endif
    abort();
}
#ifdef CLACK_HAS_BACKTRACE
#ifdef __linux__
/* glibc knows only the names that a program gives to others, and a program gives none: they are in the symbol table of its file, unless it was
 * built with `--strip`. Copies the name of the function that `at` is in, and says how far in; -1 if there is none. */
static long named_in_file(const char *at, char *name, size_t room) {
    static const char *file;  /* stays there: the program is about to end, or a task of it is */
    static size_t size;
    if (!file) {
        int fd = open("/proc/self/exe", O_RDONLY | O_CLOEXEC);
        struct stat is;
        void *all = fd >= 0 && !fstat(fd, &is) && is.st_size > (off_t)sizeof(Elf64_Ehdr) ? mmap(NULL, (size_t)is.st_size, PROT_READ, MAP_PRIVATE, fd, 0) : MAP_FAILED;
        if (fd >= 0) close(fd);
        if (all == MAP_FAILED) return -1;
        size = (size_t)is.st_size; file = all;
    }
    const Elf64_Ehdr *head = (const Elf64_Ehdr *)file;
    if (head->e_ident[EI_CLASS] != ELFCLASS64 || head->e_shentsize != sizeof(Elf64_Shdr) || head->e_shoff > size || (size - head->e_shoff) / sizeof(Elf64_Shdr) < head->e_shnum) return -1;
    uint64_t where = (uint64_t)(uintptr_t)at;
    if (head->e_type == ET_DYN) where -= (uint64_t)getauxval(AT_PHDR) - head->e_phoff;
    const Elf64_Shdr *parts = (const Elf64_Shdr *)(file + head->e_shoff);
    for (int i = 0; i < head->e_shnum; ++i) {
        const Elf64_Shdr *t = parts + i;
        if (t->sh_type != SHT_SYMTAB || t->sh_link >= head->e_shnum || t->sh_offset > size || t->sh_size > size - t->sh_offset) continue;
        const Elf64_Shdr *names = parts + t->sh_link;
        if (names->sh_offset > size || names->sh_size > size - names->sh_offset) continue;
        const Elf64_Sym *s = (const Elf64_Sym *)(file + t->sh_offset), *end = s + t->sh_size / sizeof *s;
        for (; s < end; ++s) if (ELF64_ST_TYPE(s->st_info) == STT_FUNC && s->st_name < names->sh_size && where >= s->st_value && where - s->st_value < s->st_size) {
            snprintf(name, room, "%.*s", (int)(names->sh_size - s->st_name > 4096 ? 4096 : names->sh_size - s->st_name), file + names->sh_offset + s->st_name);
            return (long)(where - s->st_value);
        }
    }
    return -1;
}
#endif
/* The name of the function in a line of backtrace_symbols(): `3   a program   0x0000000100003f00 name + 12`, or `./program(name+0xc) [0x55..]`.
 * What is before it is the name of the program, which may be anything. */
static const char *name_in(const char *line) {
#ifdef __APPLE__
    const char *at = NULL;
    for (const char *p = line; (p = strstr(p, " 0x")); ++p) at = p + 3;
    return at ? at + strspn(at, "0123456789abcdef") + 1 : line + strlen(line);
#else
    const char *at = strrchr(line, '(');
    return at ? at + 1 : line + strlen(line);
#endif
}
/* Whether this is of the way to a panic, and not who called it. */
static bool of_a_panic(const char *name) {
    static const char *const own[] = {"stop_with", "print_backtrace", "clack_panic", "clack_fatal", "clack_fail", "clack_bounds_check", "clack_c_str", "clack_assert_",
        "clack_add_", "clack_sub_", "clack_mul_", "clack_div_", "clack_mod_", "clack_neg_", "clack_shl_", "clack_shr_", "cl_fail_", "cl_sides_"};
    for (size_t i = 0; i < sizeof own / sizeof *own; ++i) if (!strncmp(name, own[i], strlen(own[i]))) return true;
    return !strncmp(name, "RefCell_", 8) && strstr(name, "__borrow");
}
/* A return address is of what comes after the call, which may be the next function: one less is in the call. */
static void print_backtrace(void) {
    const char *asked = getenv("CLACK_BACKTRACE");
    if (!asked || !*asked || !strcmp(asked, "0")) return;
    void *frames[40];
    int n = backtrace(frames, 40);
    for (int i = 1; i < n; ++i) frames[i] = (char *)frames[i] - 1;
    char **lines = n > 1 ? backtrace_symbols(frames, n) : NULL;
    if (!lines) return;
    int from = 1;
    for (int i = 1; i < n; ++i) {
        const char *name = name_in(lines[i]);
#ifdef __linux__
        char own[256];
        if (named_in_file(frames[i], own, sizeof own) >= 0) name = own;
#endif
        if (of_a_panic(name)) from = i + 1;
        else if (*name && *name != '+') break;  /* one without a name is the runtime's if more of the runtime called it */
    }
    if (from < n) fputs("stack backtrace:\n", stderr);
    for (int i = from; i < n; ++i) {
#ifdef __linux__
        char own[256];
        long in = named_in_file(frames[i], own, sizeof own);
        if (in >= 0) { fprintf(stderr, "%-3d %p %s + %ld\n", i, frames[i], own, in); continue; }
#endif
        fprintf(stderr, "%s\n", lines[i]);
    }
    free(lines);
}
#endif
/* Says it, and ends the task or the program. The message is its own, from malloc. */
static CLACK_NORETURN void stop_with(char *message, const char *file, int line) {
    flush_stdout_safe();
#ifdef CLACK_HAS_BACKTRACE
    print_backtrace();  /* before the reason, which then is the last thing to be seen */
#endif
    fprintf(stderr, "%s:%d: panic: %s\n", file ? file : "<unknown>", line, message);
    fflush(stderr);
    if (clack_stop_ops) clack_stop_ops->panicked(message);  /* a task takes ownership and does not return */
    free(message);
    stop_here();
}

/* A program that only needs a message on failure need not carry the small-block heap. */
static char *panic_buffer(size_t n) {
    if (n >= PTRDIFF_MAX) clack_fatal("allocation too large");
    char *own = malloc(n + 1);
    if (!own) clack_fatal("out of memory");
    return own;
}

void clack_panic_len(const char *msg, size_t n, const char *file, int line) {
    char *own = panic_buffer(n);
    if (n) memcpy(own, msg, n);
    own[n] = 0;
    stop_with(own, file, line);
}

void clack_panic_none(const char *file, int line) { clack_panic(CLACK_ON_NONE, file, line); }

void clack_panic_text(ClackString text, const char *file, int line) {
    char *own = panic_buffer(text.len);
    if (text.len) memcpy(own, text.data, text.len);
    own[text.len] = 0;
    clack_str_drop(&text);
    stop_with(own, file, line);
}

ClackString clack_fail_with(const char *what, size_t n) {
    ClackString s = clack_str_with_cap(n + 64);
    if (n) clack_str_push_len(&s, what, n);
    clack_str_push_len(&s, ": ", 2);
    return s;
}

void clack_panic_unit(const char *what, size_t n, const char *file, int line) {
    ClackString s = clack_fail_with(what, n);
    clack_str_push_len(&s, "()", 2);
    clack_panic_text(s, file, line);
}

static ClackString comparison(const char *op, const char *msg, size_t n) {
    ClackString s = clack_str_with_cap(n + 128);
    clack_str_push_cstr(&s, "assertion `left ");
    clack_str_push_cstr(&s, op);
    clack_str_push_cstr(&s, " right` failed");
    if (msg) {
        clack_str_push_len(&s, ": ", 2);
        clack_str_push_len(&s, msg, n);
    }
    return s;
}
ClackString clack_fail_sides(const char *op, const char *msg, size_t n) {
    ClackString s = comparison(op, msg, n);
    clack_str_push_cstr(&s, "\n  left: ");
    return s;
}
void clack_panic_sides(const char *op, const char *msg, size_t n, const char *file, int line) { clack_panic_text(comparison(op, msg, n), file, line); }

void clack_panic_fmt(const char *file, int line, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) clack_panic_len(fmt, strlen(fmt), file, line);
    char *own = panic_buffer((size_t)n);
    va_start(ap, fmt);
    vsnprintf(own, (size_t)n + 1, fmt, ap);
    va_end(ap);
    stop_with(own, file, line);
}

/* What cannot be left behind, as a lock of the runtime that is held or no memory, ends the program. */
void clack_fatal(const char *msg) {
    flush_stdout_safe();
    fprintf(stderr, "fatal: %s\n", msg);
    fflush(stderr);
    stop_here();
}

void clack_panic_index(size_t idx, size_t len, const char *file, int line) {
    clack_panic_fmt(file, line, "index out of bounds: index %zu >= length %zu", idx, len);
}

#define REQUIRE(c, msg) do { \
    if (CLACK_UNLIKELY(!(c))) clack_panic((msg), __FILE__, __LINE__); \
} while (0)

static size_t size_add(size_t a, size_t b) {
    REQUIRE(a <= SIZE_MAX - b, "size overflow");
    return a + b;
}

/* memcpy for what is mostly a word or two, without a call. */
static inline void copy_short(char *to, const char *from, size_t n) {
    if (n > 16) memcpy(to, from, n);
    else if (n >= 8) { uint64_t a, b; memcpy(&a, from, 8); memcpy(&b, from + n - 8, 8); memcpy(to, &a, 8); memcpy(to + n - 8, &b, 8); }
    else if (n >= 4) { uint32_t a, b; memcpy(&a, from, 4); memcpy(&b, from + n - 4, 4); memcpy(to, &a, 4); memcpy(to + n - 4, &b, 4); }
    else if (n) { char a = from[n / 2], b = from[n - 1]; to[0] = from[0]; to[n / 2] = a; to[n - 1] = b; }
}
static inline bool same_short(const char *a, const char *b, size_t n) {
    if (n > 16) return !memcmp(a, b, n);
    if (n >= 8) { uint64_t x, y, z, w; memcpy(&x, a, 8); memcpy(&y, b, 8); memcpy(&z, a + n - 8, 8); memcpy(&w, b + n - 8, 8); return !((x ^ y) | (z ^ w)); }
    if (n >= 4) { uint32_t x, y, z, w; memcpy(&x, a, 4); memcpy(&y, b, 4); memcpy(&z, a + n - 4, 4); memcpy(&w, b + n - 4, 4); return !((x ^ y) | (z ^ w)); }
    return !n || (a[0] == b[0] && a[n / 2] == b[n / 2] && a[n - 1] == b[n - 1]);
}

static size_t size_mul(size_t a, size_t b) {
    REQUIRE(!b || a <= SIZE_MAX / b, "size overflow");
    return a * b;
}

/* ---- small blocks ----
 * Most of what a program allocates is small and soon gone, and the system's malloc takes about as long for it as the work it is for.
 * Blocks of up to HEAP_MOST bytes come from pages of 64 KB, each with blocks of one size. A page belongs to one thread, which takes from
 * it and gives back to it without a lock; another thread leaves a block in the page's `sent` list. All pages lie in one range of
 * addresses, so a pointer from malloc is known by not being in it: clack_free takes both, and what is larger is malloc's as before.
 * An empty page serves for another size, or another thread. It is left out (all is malloc's) on Windows, under a sanitizer or a tool
 * that watches malloc, and in a program with C that knows Clack's types and calls free() itself, as well as in a library (clack_heap_system). */
bool clack_heap_system = false;  /* set before main by a program with C of its own that may give a block to free() */
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define HEAP_OFF 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer) || __has_feature(memory_sanitizer)
#define HEAP_OFF 1
#endif
#endif
#if !defined(_WIN32) && !defined(HEAP_OFF) && defined(__GNUC__) && __SIZEOF_POINTER__ == 8
#define HEAP_ON 1
#include <pthread.h>
#include <sys/mman.h>
enum { HEAP_MOST = 1024, HEAP_SIZES = HEAP_MOST / 16 + 1, HEAP_PAGE = 65536, HEAP_HEAD = 128, HEAP_KEPT = 64 };
#define HEAP_RANGE ((size_t)1 << 36)
typedef struct HeapBlock { struct HeapBlock *next; } HeapBlock;
typedef struct HeapPage {
    HeapBlock *ready;                     /* only for the thread that has the page */
    uint32_t used, size;                  /* blocks that are out, or in `sent`; bytes of each */
    struct Heap *owner;                   /* atomic; NULL: its thread is gone */
    char *fresh;                          /* from here on nothing was ever taken */
    struct HeapPage *next, *prev;
    bool full;                            /* is in the list `full` of its owner */
    HeapBlock *sent __attribute__((aligned(64)));  /* atomic: what other threads gave back */
} HeapPage;
typedef struct Heap { HeapPage *page[HEAP_SIZES], *full[HEAP_SIZES], *full_end[HEAP_SIZES]; } Heap;
static struct { char *base; size_t made; HeapPage *empty, *left[HEAP_SIZES]; uint32_t kept; bool locked; } heap_all;
static HeapPage heap_none;                /* stands where there is no page: it has nothing ready */
static Heap heap_gone;                    /* of a thread that has ended */
static Heap heap_left;                    /* owns the pages that ended threads left: no thread has it, not even one that has no heap yet */
#define HEAP_NONE ((uintptr_t)1 << 63)    /* no address is in the range from here */
static uintptr_t heap_base;               /* atomic: base ^ HEAP_NONE, so zero means no heap */
static uint8_t heap_state;                /* 0: not started, 1: in heap_begin, 2: done (even on failure) */
static pthread_key_t heap_key;
#if defined(__APPLE__) && defined(__aarch64__)
/* What pthread_getspecific does. heap_begin looks whether it does. */
static inline Heap *heap_mine(void) { uintptr_t at; __asm__("mrs %0, tpidrro_el0" : "=r"(at)); return ((Heap **)(at & ~(uintptr_t)7))[heap_key]; }  /* the low bits said which processor it is, once */
#define heap_mine_is(h) ((void)0)
#else
static _Thread_local Heap *heap_here;
#define heap_mine() heap_here
#define heap_mine_is(h) (heap_here = (h))
#endif
static void heap_lock(void) { while (__atomic_test_and_set(&heap_all.locked, __ATOMIC_ACQUIRE)) sched_yield(); }
static void heap_unlock(void) { __atomic_clear(&heap_all.locked, __ATOMIC_RELEASE); }
static inline bool heap_has(const void *p) { return (uintptr_t)p - (__atomic_load_n(&heap_base, __ATOMIC_RELAXED) ^ HEAP_NONE) < HEAP_RANGE; }
static inline HeapPage *heap_page(const void *p) { return (HeapPage *)((uintptr_t)p & ~(uintptr_t)(HEAP_PAGE - 1)); }
static void heap_out(HeapPage **first, HeapPage **last, HeapPage *p) {
    if (p->prev) p->prev->next = p->next; else *first = p->next;
    if (p->next) p->next->prev = p->prev; else if (last) *last = p->prev;
    p->next = p->prev = NULL;
}
/* What other threads gave back is ready again. */
static void heap_collect(HeapPage *p) {
    HeapBlock *b = __atomic_load_n(&p->sent, __ATOMIC_RELAXED) ? __atomic_exchange_n(&p->sent, NULL, __ATOMIC_ACQUIRE) : NULL;
    for (HeapBlock *next; b; b = next) { next = b->next; b->next = p->ready; p->ready = b; --p->used; }
}
static void heap_empty(HeapPage *p) {
    heap_lock();
    bool keep = heap_all.kept < HEAP_KEPT;
    heap_all.kept += keep;
    __atomic_store_n(&p->owner, NULL, __ATOMIC_RELAXED);
    p->size = keep;
    if (!keep) {  /* the memory goes back to the system: all but the head of the page */
        size_t whole = (size_t)sysconf(_SC_PAGESIZE);
#ifdef MADV_FREE
        if (whole < HEAP_PAGE) madvise((char *)p + whole, HEAP_PAGE - whole, MADV_FREE);
#else
        if (whole < HEAP_PAGE) madvise((char *)p + whole, HEAP_PAGE - whole, MADV_DONTNEED);
#endif
    }
    p->next = heap_all.empty; heap_all.empty = p;
    heap_unlock();
}
static void heap_end(void *of) {
    Heap *h = of;
    if (h == &heap_gone) return;
    pthread_setspecific(heap_key, &heap_gone); heap_mine_is(&heap_gone);
    for (int c = 1; c < HEAP_SIZES; ++c) for (int k = 0; k < 2; ++k) for (HeapPage *p = k ? h->full[c] : h->page[c], *next; p && p != &heap_none; p = next) {
        next = p->next; p->next = p->prev = NULL; p->full = false;
        heap_collect(p);
        if (!p->used) { heap_empty(p); continue; }
        heap_lock();
        __atomic_store_n(&p->owner, &heap_left, __ATOMIC_RELEASE);
        p->next = heap_all.left[c]; heap_all.left[c] = p;
        heap_unlock();
    }
    free(h);
}
#ifdef __GLIBC__  /* pthread_atfork is in no shared library of glibc, only in the archive beside it, and this is all it does */
extern int __register_atfork(void (*)(void), void (*)(void), void (*)(void), void *);
#define pthread_atfork(before, parent, child) __register_atfork(before, parent, child, NULL)
#endif
static void heap_begin(void) {
    static const char *const watched[] = {"CLACK_SYSTEM_MALLOC", "MallocStackLogging", "MallocStackLoggingNoCompact", "MallocScribble", "MallocGuardEdges", "MALLOC_CHECK_", "LD_PRELOAD", "DYLD_INSERT_LIBRARIES"};
    if (pthread_key_create(&heap_key, heap_end)) return;
    for (size_t i = 0; i < sizeof watched / sizeof *watched; ++i) if (getenv(watched[i])) return;
    if (clack_heap_system) return;
#if defined(__APPLE__) && defined(__aarch64__)
    if (pthread_setspecific(heap_key, &heap_gone) || heap_mine() != &heap_gone || pthread_setspecific(heap_key, NULL) || heap_mine()) return;
#endif
    int how = MAP_PRIVATE | MAP_ANON;
#ifdef MAP_NORESERVE
    how |= MAP_NORESERVE;
#endif
    char *at = mmap(NULL, HEAP_RANGE + HEAP_PAGE, PROT_READ | PROT_WRITE, how, -1, 0);
    if (at == MAP_FAILED) return;
    heap_all.base = (char *)(((uintptr_t)at + HEAP_PAGE - 1) & ~(uintptr_t)(HEAP_PAGE - 1));
    pthread_atfork(heap_lock, heap_unlock, heap_unlock);
    __atomic_store_n(&heap_base, (uintptr_t)heap_all.base ^ HEAP_NONE, __ATOMIC_RELEASE);
}
static void heap_ready(HeapPage *p) {  /* some that were never taken: not all at once, so that memory is only used when it is needed */
    size_t n = 4096 / p->size; char *end = (char *)p + HEAP_PAGE;
    if (n < 4) n = 4;
    HeapBlock *first = NULL, **last = &first;
    for (; n && (size_t)(end - p->fresh) >= p->size; --n, p->fresh += p->size) { HeapBlock *b = (HeapBlock *)(void *)p->fresh; *last = b; last = &b->next; }
    *last = p->ready; p->ready = first;
}
/* A page of this size for this thread: one that a thread left, an empty one, or a new one. */
static HeapPage *heap_get(Heap *h, uint32_t size) {
    heap_lock();
    HeapPage *p = heap_all.left[size / 16];
    if (p) { heap_all.left[size / 16] = p->next; __atomic_store_n(&p->owner, h, __ATOMIC_RELAXED); heap_unlock(); p->next = p->prev = NULL; heap_collect(p); return p; }
    if ((p = heap_all.empty)) { heap_all.empty = p->next; heap_all.kept -= p->size; }
    else if (heap_all.made < HEAP_RANGE / HEAP_PAGE) p = (HeapPage *)(void *)(heap_all.base + HEAP_PAGE * heap_all.made++);
    heap_unlock();
    if (!p) return NULL;
    *p = (HeapPage){.size = size, .owner = h, .fresh = (char *)p + HEAP_HEAD};
    return p;
}
static __attribute__((noinline)) void *heap_more(size_t n) {
    if (__atomic_load_n(&heap_state, __ATOMIC_ACQUIRE) != 2) {
        uint8_t expected = 0;
        if (__atomic_compare_exchange_n(&heap_state, &expected, 1, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
            heap_begin();
            __atomic_store_n(&heap_state, 2, __ATOMIC_RELEASE);
        } else {
            while (__atomic_load_n(&heap_state, __ATOMIC_ACQUIRE) != 2) sched_yield();
        }
    }
    Heap *h = heap_all.base ? heap_mine() : &heap_gone;
    if (h == &heap_gone) return malloc(n);
    if (!h) {
        h = malloc(sizeof *h);
        if (!h) return NULL;
        memset(h, 0, sizeof *h);
        for (int c = 0; c < HEAP_SIZES; ++c) h->page[c] = &heap_none;
        if (pthread_setspecific(heap_key, h)) { free(h); return malloc(n); }
        heap_mine_is(h);
    }
    size_t c = (n + 15) / 16;
    HeapPage *p = h->page[c];
    for (;;) {
        if (p == &heap_none) {
            for (int i = 0; i < 8 && (p = h->full[c]); ++i) {  /* full ones that other threads gave something back to */
                heap_out(&h->full[c], &h->full_end[c], p);
                heap_collect(p);
                if (p->ready) { p->full = false; break; }
                p->prev = h->full_end[c]; if (p->prev) p->prev->next = p; else h->full[c] = p;
                h->full_end[c] = p; p = NULL;
            }
            if (!p) p = heap_get(h, (uint32_t)c * 16);
            if (!p) return malloc(n);
            h->page[c] = p;
        }
        heap_collect(p);
        if (!p->ready) heap_ready(p);
        if (p->ready) break;
        HeapPage *next = p->next;
        heap_out(&h->page[c], NULL, p);
        p->full = true;
        p->prev = h->full_end[c]; if (p->prev) p->prev->next = p; else h->full[c] = p;
        h->full_end[c] = p;
        if (!next) h->page[c] = &heap_none;
        p = h->page[c];
    }
    HeapBlock *b = p->ready;
    p->ready = b->next; ++p->used;
    return b;
}
static inline void *heap_alloc(size_t n) {
    if (n > HEAP_MOST) return malloc(n);
    Heap *h = __atomic_load_n(&heap_base, __ATOMIC_ACQUIRE) ? heap_mine() : NULL;
    if (CLACK_UNLIKELY(!h || !n)) return heap_more(n ? n : 1);
    HeapPage *p = h->page[(n + 15) / 16];
    if (CLACK_UNLIKELY(!p) || CLACK_UNLIKELY(!p->ready)) return heap_more(n);
    HeapBlock *b = p->ready;
    p->ready = b->next; ++p->used;
    return b;
}
static __attribute__((noinline)) void heap_rare(HeapPage *p) {  /* the last block of a page, or the first of a full one */
    Heap *h = heap_mine(); size_t c = p->size / 16;
    if (p->full) {
        heap_out(&h->full[c], &h->full_end[c], p); p->full = false;
        HeapPage *at = h->page[c];  /* second: the first one is in use */
        if (at == &heap_none) h->page[c] = p;
        else { p->prev = at; p->next = at->next; if (at->next) at->next->prev = p; at->next = p; }
    }
    if (!p->used && p->prev) { heap_out(&h->page[c], NULL, p); heap_empty(p); }
}
static inline void heap_free(void *ptr) {
    if (!heap_has(ptr)) { free(ptr); return; }
    HeapPage *p = heap_page(ptr); HeapBlock *b = ptr;
    if (CLACK_UNLIKELY(__atomic_load_n(&p->owner, __ATOMIC_RELAXED) != heap_mine())) {
        HeapBlock *was = __atomic_load_n(&p->sent, __ATOMIC_RELAXED);
        do b->next = was; while (!__atomic_compare_exchange_n(&p->sent, &was, b, true, __ATOMIC_RELEASE, __ATOMIC_RELAXED));
        return;
    }
    b->next = p->ready; p->ready = b;
    --p->used;
    if (CLACK_UNLIKELY(p->full) || CLACK_UNLIKELY(!p->used && p->prev)) heap_rare(p);  /* the first page of a size stays, empty or not */
}
static void *heap_realloc(void *ptr, size_t n) {
    if (!ptr) return heap_alloc(n);
    if (!heap_has(ptr)) return realloc(ptr, n);
    size_t had = heap_page(ptr)->size;
    if (n <= had && n * 2 > had) return ptr;
    void *to = heap_alloc(n);
    if (to) { memcpy(to, ptr, n < had ? n : had); heap_free(ptr); }
    return to;
}
#else
#define heap_alloc malloc
#define heap_realloc realloc
#define heap_free free
#endif

void *clack_realloc(void *ptr, size_t n) {
    REQUIRE(n <= PTRDIFF_MAX, "allocation too large");
    void *p = heap_realloc(ptr, n ? n : 1);
    if (CLACK_UNLIKELY(!p)) clack_fatal("out of memory");
    return p;
}

void *clack_alloc(size_t n) {
    REQUIRE(n <= PTRDIFF_MAX, "allocation too large");
    void *p = heap_alloc(n ? n : 1);
    if (CLACK_UNLIKELY(!p)) clack_fatal("out of memory");
    return p;
}

void *clack_calloc(size_t count, size_t size) {
    size_t n = size_mul(count, size);
    REQUIRE(n <= PTRDIFF_MAX, "allocation too large");
    void *p = n > 1024 ? calloc(1, n) : heap_alloc(n ? n : 1);
    if (CLACK_UNLIKELY(!p)) clack_fatal("out of memory");
    if (n <= 1024) memset(p, 0, n);
    return p;
}

void clack_free(void *ptr) { heap_free(ptr); }
#define free(p) clack_free(p)  /* from here on: also for what malloc gave */

int64_t clack_pow_i64(int64_t a, uint64_t n, const char *file, int line) {
    int64_t r = 1;
    if (n & 1) r = a;
    while (n >>= 1) {  /* the square is only taken where it is needed, so it overflows only with the result */
        a = clack_mul_i64(a, a, file, line);
        if (n & 1) r = clack_mul_i64(r, a, file, line);
    }
    return r;
}
uint64_t clack_pow_u64(uint64_t a, uint64_t n, const char *file, int line) {
    uint64_t r = 1;
    if (n & 1) r = a;
    while (n >>= 1) {
        a = clack_mul_u64(a, a, file, line);
        if (n & 1) r = clack_mul_u64(r, a, file, line);
    }
    return r;
}
#if defined(__SIZEOF_INT128__)
#define WIDE_POW(name, type, mul) \
type name(type a, uint64_t n, const char *file, int line) { \
    type r = n & 1 ? a : 1; \
    while (n >>= 1) { a = mul(a, a, file, line); if (n & 1) r = mul(r, a, file, line); } \
    return r; \
}
WIDE_POW(clack_pow_i128, clack_i128, clack_mul_i128)
WIDE_POW(clack_pow_u128, clack_u128, clack_mul_u128)
#undef WIDE_POW
#endif
static size_t growth(size_t cap, size_t need) {
    size_t next = cap < 8 ? 8 : size_add(cap, cap);
    return next > need ? next : need;
}

static void *grow_array(void *data, size_t *cap, size_t need, size_t width) {
    if (*cap >= need) return data;
    /* The first room is Rust's: for 8 bytes, 4 elements, or 1 of more than a KB. A program keeps many lists of a few long records. */
    size_t next = *cap ? size_add(*cap, *cap) : width == 1 ? 8 : width <= 1024 ? 4 : 1;
    *cap = next > need ? next : need;
    return clack_realloc(data, size_mul(*cap, width));
}

ClackRoom clack_room(void *data, size_t cap, size_t need, size_t width) {
    REQUIRE(width, "invalid vector push");
    ClackRoom r = {data, cap};
    r.data = grow_array(data, &r.cap, need, width);
    return r;
}
void *clack_array(size_t count, size_t width) {
    REQUIRE(width != 0, "zero-sized vector element");
    return clack_alloc(size_mul(width, count));
}

/* Strings are length-delimited; capacity does not count the trailing NUL. */
static size_t str_capacity(size_t len);
static ClackString str_buffer(size_t cap) {
    cap = str_capacity(cap);
    ClackString s = {clack_alloc(size_add(cap, 1)), 0, cap};
    s.data[0] = 0;
    return s;
}

/* Use the allocator's small-block pool, not a private cache: data remains
 * directly freeable, including across threads and conversions to byte vectors.
 * Keep the spare bytes of a small size class available for appends. */
static size_t str_capacity(size_t len) {
    return len < 256 ? len | (size_t)15 : len;
}

ClackString clack_str_from_len(const char *s, size_t len) {
    REQUIRE(!len || s, "null string data");
    size_t cap = str_capacity(len);
    ClackString r = {clack_alloc(size_add(cap, 1)), len, cap};
    if (len) memcpy(r.data, s, len);
    r.data[len] = 0;
    return r;
}

ClackString clack_str_from_cstr(const char *s) {
    return clack_str_from_len(s, s ? strlen(s) : 0);
}

ClackString clack_str_clone(ClackString s) { return clack_str_from_len(s.data, s.len); }

/* A buffer of its own with room for `cap` bytes. What the string has now may be text of the program. */
static void str_room(ClackString *s, size_t cap) {
    cap = str_capacity(cap);
    if (s->cap) s->data = clack_realloc(s->data, size_add(cap, 1));
    else {
        char *data = clack_alloc(size_add(cap, 1));
        if (s->len) memcpy(data, s->data, s->len);
        data[s->len] = 0;
        s->data = data;
    }
    s->cap = cap;
}

void clack_str_own(ClackString *s) { if (!s->cap) str_room(s, s->len); }

ClackString clack_str_pushed(ClackString s, const char *p, size_t len) {
    if (!len) return s;
    REQUIRE(p != NULL, "null string data");
    size_t n = size_add(s.len, len);
    if (n > s.cap) {
        /* p may be a part of this very string: where in it stays the same. */
        uintptr_t from = (uintptr_t)p - (uintptr_t)s.data;
        bool own = s.cap && from <= s.len;
        str_room(&s, growth(s.cap, n));
        if (own) p = s.data + from;
    }
    memmove(s.data + s.len, p, len);
    s.data[n] = 0;
    s.len = n;
    return s;
}
ClackString clack_str_roomy(ClackString s, size_t n) { str_room(&s, growth(s.cap, size_add(s.len, n))); return s; }
void clack_str_push_cstr(ClackString *s, const char *p) { if (p) clack_str_push_len(s, p, strlen(p)); }

ClackString clack_str_concat(ClackString a, ClackString b) {
    ClackString r = str_buffer(size_add(a.len, b.len));
    clack_str_push_str(&r, a);
    clack_str_push_str(&r, b);
    return r;
}

int clack_str_cmp_rest(ClackString a, ClackString b) {
    size_t n = a.len < b.len ? a.len : b.len;
    int c = n ? memcmp(a.data, b.data, n) : 0;
    return c ? c : (a.len > b.len) - (a.len < b.len);
}

bool clack_str_starts_with(ClackString s, ClackString p) {
    return !p.len || (s.len >= p.len && !memcmp(s.data, p.data, p.len));
}

bool clack_str_ends_with(ClackString s, ClackString p) {
    return !p.len || (s.len >= p.len && !memcmp(s.data + (s.len - p.len), p.data, p.len));
}

static size_t find_from(ClackString s, ClackString needle, size_t pos) {
    if (!needle.len) return pos;
    while (s.len - pos >= needle.len) {
        const char *p = memchr(s.data + pos, needle.data[0], s.len - pos - needle.len + 1);
        if (!p) break;
        pos = (size_t)(p - s.data);
        if (!memcmp(p, needle.data, needle.len)) return pos;
        ++pos;
    }
    return SIZE_MAX;
}

int64_t clack_str_find(ClackString s, ClackString needle) {
    size_t pos = find_from(s, needle, 0);
    return pos == SIZE_MAX ? -1 : (int64_t)pos;
}

int64_t clack_str_rfind(ClackString s, ClackString needle) {
    if (needle.len > s.len) return -1;
    for (size_t at = s.len - needle.len + 1; at-- > 0;)
        if (!needle.len || !memcmp(s.data + at, needle.data, needle.len)) return (int64_t)at;
    return -1;
}

bool clack_str_contains(ClackString s, ClackString needle) { return clack_str_find(s, needle) >= 0; }

ClackString clack_str_slice(ClackString s, size_t start, size_t end) {
    REQUIRE(start <= end && end <= s.len, "string slice out of bounds");
    return start == end ? clack_str_new() : clack_str_from_len(s.data + start, end - start);
}

static size_t utf8_read(const char *p, size_t len, uint32_t *out);
static bool ascii_space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
static bool digit(char c) { return c >= '0' && c <= '9'; }

/* How many bytes of white space begin at `at`, or end there: Unicode has more of it than ASCII. */
static size_t space_at(ClackString s, size_t at, bool back) {
    if (back ? !at : at >= s.len) return 0;
    if (back) { size_t end = at--; while (at && end - at < 4 && ((unsigned char)s.data[at] & 0xc0) == 0x80) --at; s.len = end; }
    if ((unsigned char)s.data[at] < 128) return ascii_space(s.data[at]);
    uint32_t c = 0;
    size_t n = utf8_read(s.data + at, s.len - at, &c);
    if (!n || (back && at + n != s.len)) return 0;
    return c == 0x85 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000 ? n : 0;
}
/* What is left of it: a part, no copy. */
ClackString clack_str_trimmed_start(ClackString s) {
    size_t i = 0, n;
    while ((n = space_at(s, i, false))) i += n;
    return clack_str_part(s, i, s.len);
}
ClackString clack_str_trimmed_end(ClackString s) {
    size_t j = s.len, n;
    while ((n = space_at(s, j, true))) j -= n;
    return clack_str_part(s, 0, j);
}
ClackString clack_str_trimmed(ClackString s) { return clack_str_trimmed_end(clack_str_trimmed_start(s)); }
bool clack_cstr_open(ClackCStr *c, ClackString s) {
    c->heap = NULL;
    if (!s.len) { c->p = ""; return true; }
    if (!s.data || memchr(s.data, 0, s.len)) { c->p = NULL; return false; }
    if (s.cap >= s.len && !s.data[s.len]) { c->p = s.data; return true; }
    char *to = s.len < sizeof c->room ? c->room : (c->heap = (char *)clack_alloc(s.len + 1));
    memcpy(to, s.data, s.len);
    to[s.len] = 0;
    c->p = to;
    return true;
}
void clack_cstr_free(char *p) { int e = errno; free(p); errno = e; }
void clack_cstr_close_ptr(void *p) { clack_cstr_close((ClackCStr *)p); }
ClackString clack_str_zero(ClackString s) {
    if (!s.len) return clack_str_new();
    if (s.cap >= s.len && !s.data[s.len]) return CLACK_STR(s.data, s.len);
    return clack_str_clone(s);
}
ClackString clack_str_trim(ClackString s) { return clack_str_clone(clack_str_trimmed(s)); }
ClackString clack_str_with_capacity(size_t n) { ClackString s = clack_str_new(); if (n) str_room(&s, n); return s; }
ClackString clack_str_trim_start(ClackString s) { return clack_str_clone(clack_str_trimmed_start(s)); }
ClackString clack_str_trim_end(ClackString s) { return clack_str_clone(clack_str_trimmed_end(s)); }

/* A copy in which the 26 letters from `first` have the other case, 16 or more bytes at once. */
static ClackString other_case(ClackString s, uint8_t first) {
    ClackString r = str_buffer(s.len);
    const uint8_t *from = (const uint8_t *)s.data;
    uint8_t *to = (uint8_t *)r.data;
    size_t n = s.len, i = 0;
#if defined(__aarch64__) && defined(__ARM_NEON)
    const uint8x16_t low = vdupq_n_u8(first), many = vdupq_n_u8(26), flip = vdupq_n_u8(0x20);
    for (; n - i >= 32; i += 32) {
        uint8x16_t a = vld1q_u8(from + i), b = vld1q_u8(from + i + 16);
        vst1q_u8(to + i, veorq_u8(a, vandq_u8(vcltq_u8(vsubq_u8(a, low), many), flip)));
        vst1q_u8(to + i + 16, veorq_u8(b, vandq_u8(vcltq_u8(vsubq_u8(b, low), many), flip)));
    }
    for (; n - i >= 16; i += 16) {
        uint8x16_t a = vld1q_u8(from + i);
        vst1q_u8(to + i, veorq_u8(a, vandq_u8(vcltq_u8(vsubq_u8(a, low), many), flip)));
    }
#elif defined(__SSE2__)
    /* There is only a signed comparison: the letters are moved to the lowest 26 numbers. */
    const __m128i low = _mm_set1_epi8((char)(first + 128)), end = _mm_set1_epi8(-128 + 26), flip = _mm_set1_epi8(0x20);
    for (; n - i >= 16; i += 16) {
        __m128i a = _mm_loadu_si128((const __m128i *)(const void *)(from + i));
        _mm_storeu_si128((__m128i *)(void *)(to + i), _mm_xor_si128(a, _mm_and_si128(_mm_cmplt_epi8(_mm_sub_epi8(a, low), end), flip)));
    }
#endif
    for (; i < n; ++i) to[i] = from[i] ^ (uint8_t)(((uint8_t)(from[i] - first) < 26) << 5);
    to[n] = 0;
    r.len = n;
    return r;
}
ClackString clack_str_to_lower(ClackString s) { return other_case(s, 'A'); }
ClackString clack_str_to_upper(ClackString s) { return other_case(s, 'a'); }

ClackString clack_str_replace(ClackString s, ClackString from, ClackString to) {
    if (!from.len) {
        ClackString r = clack_str_new();
        clack_str_push_str(&r, to);
        size_t i = 0;
        while (i < s.len) {
            uint32_t cp;
            size_t n = utf8_read(s.data + i, s.len - i, &cp);
            if (!n) n = 1;
            clack_str_push_len(&r, s.data + i, n);
            clack_str_push_str(&r, to);
            i += n;
        }
        return r;
    }
    ClackString r = clack_str_new();
    size_t i = 0, j;
    while ((j = find_from(s, from, i)) != SIZE_MAX) {
        clack_str_push_len(&r, s.data + i, j - i);
        clack_str_push_str(&r, to);
        i = j + from.len;
    }
    if (i < s.len) clack_str_push_len(&r, s.data + i, s.len - i);
    return r;
}

ClackString (clack_str_fmt)(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    REQUIRE(n >= 0, "invalid format");
    ClackString r = str_buffer((size_t)n);
    va_start(ap, fmt);
    int written = vsnprintf(r.data, r.cap + 1, fmt, ap);
    va_end(ap);
    REQUIRE(written == n, "format error");
    r.len = (size_t)n;
    return r;
}

static inline size_t decimal_len(uint64_t v) {
    static const uint64_t least[20] = {0, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000, 1000000000, UINT64_C(10000000000), UINT64_C(100000000000),
        UINT64_C(1000000000000), UINT64_C(10000000000000), UINT64_C(100000000000000), UINT64_C(1000000000000000), UINT64_C(10000000000000000),
        UINT64_C(100000000000000000), UINT64_C(1000000000000000000), UINT64_C(10000000000000000000)};
    size_t n = (size_t)(64 - __builtin_clzll(v | 1)) * 1233 >> 12;
    return n + (v >= least[n]);
}
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
/* The last n of the 8 digits of v, worked out all at once. */
static inline void decimal_8(char *to, uint32_t v, size_t n) {
    uint64_t x = v / 10000 | (uint64_t)(v % 10000) << 32;
    uint64_t t = (x * 10486 >> 20) & UINT64_C(0x7f0000007f);
    x = t | (x - t * 100) << 16;
    t = (x * 103 >> 10) & UINT64_C(0x000f000f000f000f);
    x = (t | (x - t * 10) << 8) + UINT64_C(0x3030303030303030);
    x >>= 8 * (8 - n);
    memcpy(to, &x, 8);
}
#else
static inline void decimal_8(char *to, uint32_t v, size_t n) { while (n) { to[--n] = (char)('0' + v % 10); v /= 10; } }
#endif
/* Up to 20 digits; how many it was. Writes over 8 bytes at least, and 21 at most with a sign before them. */
#define DIGITS_ROOM 32
static inline size_t decimal_u64(char *to, uint64_t v) {
    const uint32_t part = 100000000;
    size_t n = decimal_len(v), first = n;
    if (n > 8) {
        uint64_t high = v / part;
        if (n > 16) { first = n - 16; decimal_8(to, (uint32_t)(high / part), first); decimal_8(to + first, (uint32_t)(high % part), 8); }
        else { first = n - 8; decimal_8(to, (uint32_t)high, first); }
        decimal_8(to + n - 8, (uint32_t)(v % part), 8);
    } else decimal_8(to, (uint32_t)v, n);
    return n;
}
static inline size_t decimal_i64(char *to, int64_t v) {  /* unsigned negation covers INT64_MIN */
    *to = '-';
    return (size_t)(v < 0) + decimal_u64(to + (v < 0), v < 0 ? 0 - (uint64_t)v : (uint64_t)v);
}
static inline ClackString decimal_text(uint64_t v, bool minus) {
    size_t cap = v < UINT64_C(100000000000000) ? 15 : 31;  /* with a sign, at most 15 and at most 21 */
    char *own = heap_alloc(cap + 1);
    if (CLACK_UNLIKELY(!own)) clack_fatal("out of memory");
    *own = '-';
    size_t n = minus + decimal_u64(own + minus, v);
    own[n] = 0;
    return (ClackString){own, n, cap};
}
ClackString clack_str_from_i64(int64_t v) { return decimal_text(v < 0 ? 0 - (uint64_t)v : (uint64_t)v, v < 0); }
ClackString clack_str_from_u64(uint64_t v) { return decimal_text(v, false); }
static __attribute__((noinline)) void push_digits(ClackString *s, uint64_t v, bool minus) {  /* there may not be enough room */
    char buf[DIGITS_ROOM] = "-"; clack_str_push_len(s, buf, minus + decimal_u64(buf + minus, v));
}
void clack_str_push_i64(ClackString *s, int64_t v) {
    if (CLACK_UNLIKELY(s->len + 21 > s->cap)) { push_digits(s, v < 0 ? 0 - (uint64_t)v : (uint64_t)v, v < 0); return; }
    s->len += decimal_i64(s->data + s->len, v); s->data[s->len] = 0;
}
void clack_str_push_u64(ClackString *s, uint64_t v) {
    if (CLACK_UNLIKELY(s->len + 21 > s->cap)) { push_digits(s, v, false); return; }
    s->len += decimal_u64(s->data + s->len, v); s->data[s->len] = 0;
}

char *clack_put_i64(char *to, int64_t v) { return to + decimal_i64(to, v); }
char *clack_put_u64(char *to, uint64_t v) { return to + decimal_u64(to, v); }

ClackString clack_str_with_cap(size_t cap) { return str_buffer(cap); }

ClackString clack_str_from_bool(bool v) { return clack_str_from_cstr(v ? "true" : "false"); }

bool clack_str_parse_i64(ClackString s, int64_t *out) {
    if (!s.len) return false;
    bool neg = s.data[0] == '-';
    size_t i = neg || s.data[0] == '+';
    if (i == s.len) return false;
    uint64_t n = 0, limit = (uint64_t)INT64_MAX + neg;
    for (; i < s.len; ++i) {
        if (!digit(s.data[i])) return false;
        unsigned d = (unsigned)(s.data[i] - '0');
        if (n > (limit - d) / 10) return false;
        n = n * 10 + d;
    }
    if (out) *out = n > INT64_MAX ? INT64_MIN : neg ? -(int64_t)n : (int64_t)n;
    return true;
}

/* Decimals. A power of ten is worked out from one of 26 and a power of five; ten_fix has two bits for each: by how much it comes out too small
 * that way (all of them were compared with the exact numbers). */
enum { TEN_LEAST = -342, TEN_MOST = 324 };
static const uint64_t ten_base[][2] = {  /* the first 128 bits of 10^(27 i - 351) */
    {0x8049a4ac0c5811ae, 0x205b896d777d6278}, {0xcf42894a5dce35ea, 0x52064cac828675b9}, {0xa76c582338ed2621, 0xaf2af2b80af6f24e}, {0x873e4f75e2224e68,
    0x5a7744a6e804a291}, {0xda7f5bf590966848, 0xaf39a475506a899e}, {0xb080392cc4349dec, 0xbd8d794d96aacfb3}, {0x8e938662882af53e, 0x547eb47b7282ee9c},
    {0xe65829b3046b0afa, 0x0cb4a5a3112a5112}, {0xba121a4650e4ddeb, 0x92f34d62616ce413}, {0x964e858c91ba2655, 0x3a6a07f8d510f86f}, {0xf2d56790ab41c2a2,
    0xfae27299423fb9c3}, {0xc428d05aa4751e4c, 0xaa97e14c3c26b886}, {0x9e74d1b791e07e48, 0x775ea264cf55347d}, {0x8000000000000000, 0x0000000000000000},
    {0xcecb8f27f4200f3a, 0x0000000000000000}, {0xa70c3c40a64e6c51, 0x999090b65f67d924}, {0x86f0ac99b4e8dafd, 0x69a028bb3ded71a3}, {0xda01ee641a708de9,
    0xe80e6f4820cc9495}, {0xb01ae745b101e9e4, 0x5ec05dcff72e7f8f}, {0x8e41ade9fbebc27d, 0x14588f13be847307}, {0xe5d3ef282a242e81, 0x8f1668c8a86da5fa},
    {0xb9a74a0637ce2ee1, 0x6d953e2bd7173692}, {0x95f83d0a1fb69cd9, 0x4abdaf101564f98e}, {0xf24a01a73cf2dccf, 0xbc633b39673c8cec}, {0xc3b8358109e84f07,
    0x0a862f80ec4700c8}, {0x9e19db92b4e31ba9, 0x6c07a2c26a8346d1}
};
static const uint64_t ten_fix[] = {
    0x1501000455555551, 0x0001400041450500, 0x9565555944541005, 0x4105540544544116, 0x1041551596525555, 0x4010404441054005, 0x0000000010040015,
    0x9551556955400000, 0x0010000050401165, 0x4515544115051554, 0x0000045451055195, 0x0000000000000000, 0x0000000000000000, 0x969965a555590000,
    0x5050155555455505, 0x0010555514545511, 0x5515541000110100, 0x4415050445545455, 0x0010000000015414, 0x0000000400400000, 0x0000000000000000
};
/* The first 128 bits of 10^k: 10^k is ten * 2^(ten_log2(k) - 127), and a little more unless k is in 0..=55. */
static inline int ten_log2(int k) { return (int)((k * INT64_C(1741647)) >> 19); }
static inline clack_u128 ten_bits(int k) {
    static const uint64_t five[] = {1, 5, 25, 125, 625, 3125, 15625, 78125, 390625, 1953125, 9765625, 48828125, 244140625, 1220703125, 6103515625, 30517578125,
        152587890625, 762939453125, 3814697265625, 19073486328125, 95367431640625, 476837158203125, 2384185791015625, 11920928955078125,
        59604644775390625, 298023223876953125, 1490116119384765625};
    unsigned i = (unsigned)(k + 351) / 27, o = (unsigned)(k + 351) % 27, nth = (unsigned)(k - TEN_LEAST);
    clack_u128 r = (clack_u128)ten_base[i][0] << 64 | ten_base[i][1];
    if (o) {
        clack_u128 low = (clack_u128)ten_base[i][1] * five[o], high = (clack_u128)ten_base[i][0] * five[o] + (uint64_t)(low >> 64);
        int empty = __builtin_clzll((uint64_t)(high >> 64));
        r = high << empty | (uint64_t)low >> (64 - empty);  /* five[o] < 2^61, so some are empty */
    }
    return r + (ten_fix[nth / 32] >> 2 * (nth % 32) & 3);
}
/* The floating point number nearest to m * 10^power, without its sign: Lemire, "Number parsing at a gigabyte per second", and Mushtaq and Lemire,
 * "Fast number parsing without fallback". `bits` are those of the fraction, `least` is the exponent below all. */
static uint64_t decimal_to_float(uint64_t m, int64_t power, int bits, int least) {
    uint64_t none = (uint64_t)(-2 * least + 1) << bits;  /* infinity */
    if (!m || power < TEN_LEAST) return 0;
    if (power > 308) return none;
    int k = (int)power, zeros = __builtin_clzll(m);
    clack_u128 ten = ten_bits(k);
    if (k < 0 && k >= -27) ++ten;
    m <<= zeros;
    clack_u128 r = (clack_u128)m * (uint64_t)(ten >> 64);
    uint64_t rest = UINT64_MAX >> (bits + 3);
    if (((uint64_t)(r >> 64) & rest) == rest) r += (uint64_t)((clack_u128)m * (uint64_t)ten >> 64);
    uint64_t high = (uint64_t)(r >> 64);
    int upper = (int)(high >> 63), shift = upper + 64 - bits - 3;
    uint64_t f = high >> shift;
    int e = ten_log2(k) + upper + 63 - zeros - least;
    if (e <= 0) {  /* subnormal, or none */
        if (e <= -63) return 0;
        f >>= 1 - e;
        return (f + (f & 1)) >> 1;  /* the bit above the fraction makes it the least normal one */
    }
    /* Half way between two, exactly: to the even one. */
    if ((uint64_t)r <= 1 && (bits == 52 ? k >= -4 && k <= 23 : k >= -17 && k <= 10) && (f & 3) == 1 && f << shift == high) f &= ~(uint64_t)1;
    f = (f + (f & 1)) >> 1;
    if (f >> (bits + 1)) { f >>= 1; ++e; }
    if (e >= -2 * least + 1) return none;
    return ((uint64_t)e << bits) | (f & ((UINT64_C(1) << bits) - 1));
}
static double decimal_f64_near(uint64_t m, int64_t power) {
    static const double tens[] = {1, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    if (FLT_EVAL_METHOD == 0 && m <= (uint64_t)1 << 53 && power >= -22 && power <= 22) return power < 0 ? (double)m / tens[-power] : (double)m * tens[power];  /* both are exact, so one step rounds right */
    uint64_t f = decimal_to_float(m, power, 52, -1023);
    double v;
    memcpy(&v, &f, sizeof v);
    return v;
}
static float decimal_f32_near(uint64_t m, int64_t power) {
    uint32_t f = (uint32_t)decimal_to_float(m, power, 23, -127);
    float v;
    memcpy(&v, &f, sizeof v);
    return v;
}
/* The number between s and end, without a sign: digits with at most one point, then an exponent or none, all known to be right. `wide`: into *d, or else *f. */
static void decimal_slow(const char *s, const char *end, double *d, float *f) {
    /* The first 19 digits, and how far the point is off. If one more in the last place makes no difference, nor do the digits after it. */
    uint64_t m = 0;
    int64_t power = 0, e = 0;
    int kept = 0;
    bool point = false, more = false;
    const char *at = s;
    for (; at < end && (digit(*at) || *at == '.'); ++at) {
        if (*at == '.') { point = true; continue; }
        if (kept == 19) { more |= *at != '0'; power += !point; continue; }
        m = m * 10 + (unsigned)(*at - '0');
        kept += m != 0; power -= point;
    }
    const char *digits_end = at;
    if (at < end) {
        bool less = *++at == '-';
        for (at += less || *at == '+'; at < end; ++at) if (e < 1000000000000) e = e * 10 + (*at - '0');
        if (less) e = -e;
    }
    power += e;
    if (d) { *d = decimal_f64_near(m, power); if (!more || decimal_f64_near(m + 1, power) == *d) return; }
    else { *f = decimal_f32_near(m, power); if (!more || decimal_f32_near(m + 1, power) == *f) return; }
    /* The C library knows, given its own point. It needs no more of the exponent than says "none" or "infinite". */
    const char *mark = localeconv()->decimal_point;
    size_t width = strlen(mark), n = size_add((size_t)(digits_end - s), width + 24);
    char local[128], *buf = n <= sizeof local ? local : clack_alloc(n), *to = buf;
    for (at = s; at < digits_end; ++at) if (*at == '.') { memcpy(to, mark, width); to += width; } else *to++ = *at;
    snprintf(to, 24, "e%" PRId64, e);
    if (d) *d = strtod(buf, NULL); else *f = strtof(buf, NULL);
    if (buf != local) free(buf);
}
/* All of s as Rust reads a number: `1`, `-1.5e3`, `.5`, `5.`, `inf`, `NaN`. */
static bool decimal_read(ClackString s, double *d, float *f) {
    const char *at = s.data, *end = s.data + s.len;
    if (at == end) return false;
    bool minus = *at == '-';
    at += minus || *at == '+';
    const char *start = at;
    uint64_t m = 0;
    size_t n = 0;
    int64_t power = 0;
    for (; at < end && digit(*at); ++at, ++n) m = m * 10 + (unsigned)(*at - '0');
    if (at < end && *at == '.') {
        const char *from = ++at;
        for (; at < end && digit(*at); ++at) m = m * 10 + (unsigned)(*at - '0');
        power = from - at; n += (size_t)(at - from);
    }
    if (!n) {
        size_t left = (size_t)(end - start);
        double named;
        if ((left == 3 && !strncasecmp(start, "inf", 3)) || (left == 8 && !strncasecmp(start, "infinity", 8))) named = INFINITY;
        else if (left == 3 && !strncasecmp(start, "nan", 3)) named = NAN;
        else return false;
        if (minus) named = -named;
        if (d) *d = named; else *f = (float)named;
        return true;
    }
    if (at < end) {
        if (*at != 'e' && *at != 'E') return false;
        bool less = ++at < end && *at == '-';
        if (at < end && (*at == '-' || *at == '+')) ++at;
        if (at == end) return false;
        int64_t e = 0;
        for (; at < end; ++at) { if (!digit(*at)) return false; if (e < 100000) e = e * 10 + (*at - '0'); }
        power += less ? -e : e;
    }
    if (n > 19) decimal_slow(start, end, d, f);
    else if (d) *d = decimal_f64_near(m, power);
    else *f = decimal_f32_near(m, power);
    if (minus) { if (d) *d = -*d; else *f = -*f; }
    return true;
}
bool clack_str_parse_f64(ClackString s, double *out) { double v; if (!decimal_read(s, &v, NULL)) return false; if (out) *out = v; return true; }
bool clack_str_parse_f32(ClackString s, float *out) { float v; if (!decimal_read(s, NULL, &v)) return false; if (out) *out = v; return true; }

/* The fewest digits that read back as f * 2^e, a float above 0, and of those the nearest; the number is what is returned times 10^*power.
 * Giulietti, "The Schubfach way to render doubles". `close`: the next float below is only half as far as the one above. */
static uint64_t decimal_shortest(uint64_t f, int e, bool close, int *power) {
    if (e <= 0 && e > -53 && !(f & ((UINT64_C(1) << -e) - 1))) { *power = 0; return f >> -e; }  /* a whole number that has all its digits */
    bool odd = f & 1;
    int k = (int)((e * INT64_C(1262611) - (close ? 524031 : 0)) >> 22), h = e + ten_log2(-k) + 1;
    clack_u128 ten = ten_bits(-k) + (-k < 0 || -k > 55);
    uint64_t v[3] = {4 * f - 2 + close, 4 * f, 4 * f + 2};
    for (int i = 0; i < 3; ++i) {  /* times the power of ten; a last bit that is 1 where more follows */
        uint64_t c = v[i] << h;
        clack_u128 x = (clack_u128)(uint64_t)ten * c, y = (clack_u128)(uint64_t)(ten >> 64) * c + (uint64_t)(x >> 64);
        v[i] = (uint64_t)(y >> 64) | ((uint64_t)y > 1);
    }
    uint64_t low = v[0] + odd, high = v[2] - odd, s = v[1] / 4;
    if (s >= 10) {
        uint64_t t = s / 10;
        bool down = low <= 40 * t, up = 40 * t + 40 <= high;
        if (down != up) { *power = k + 1; return t + up; }
    }
    bool down = low <= 4 * s, up = 4 * s + 4 <= high;
    *power = k;
    if (down != up) return s + up;
    uint64_t mid = 4 * s + 2;
    return s + (v[1] > mid || (v[1] == mid && (s & 1)));
}
/* The digits of a float above 0, at least 32 bytes of room; the first stands before the point, times ten to the power *power. */
static int decimal_spell(uint64_t m, char *digits, int *power) {
    size_t n = decimal_u64(digits, m);
    *power += (int)n - 1;
    while (n > 1 && digits[n - 1] == '0') --n;
    return (int)n;
}
static int decimal_digits(double v, char digits[32], int *power) {
    uint64_t b;
    memcpy(&b, &v, sizeof b);
    uint64_t f = b & ((UINT64_C(1) << 52) - 1);
    int e = (int)(b >> 52 & 2047);
    uint64_t m = decimal_shortest(e ? f | UINT64_C(1) << 52 : f, (e ? e : 1) - 1075, !f && e > 1, power);
    return decimal_spell(m, digits, power);
}
static uint64_t decimal_shortest_f32(float v, int *power) {
    uint32_t b;
    memcpy(&b, &v, sizeof b);
    uint32_t f = b & ((UINT32_C(1) << 23) - 1);
    int e = (int)(b >> 23 & 255);
    return decimal_shortest(e ? f | UINT32_C(1) << 23 : f, (e ? e : 1) - 150, !f && e > 1, power);
}
static int decimal_digits_f32(float v, char digits[32], int *power) { uint64_t m = decimal_shortest_f32(v, power); return decimal_spell(m, digits, power); }
/* Shortest round-trip decimal; the point is placed here.
 * JSON has ECMAScript's cutoffs between fixed and exponential, `{:?}` has Rust's, and `{}` is never exponential. */
typedef enum { FOR_JSON, FOR_DISPLAY, FOR_DEBUG } DecimalStyle;
enum { DECIMAL_ROOM = 352 };
static size_t decimal_f64(char *out, size_t room, double v, DecimalStyle style) {
    size_t len = 0;
    if (style != FOR_JSON && signbit(v)) { out[len++] = '-'; v = -v; }
    if (v == 0) { out[len++] = '0'; return len; }
    if (v < 0) { out[len++] = '-'; v = -v; }
    char digits[48];
    int exp, n = decimal_digits(v, digits, &exp);
    bool scientific = style == FOR_JSON ? exp < -6 || exp >= 21 : style == FOR_DEBUG && (exp < -4 || exp >= 16);
    int point = scientific ? 1 : exp + 1;
    if (!scientific && point > 0 && point < n) {
        memcpy(out + len, digits, 24); out += len + (size_t)point;
        *out = '.'; memcpy(out + 1, digits + point, 24);
        return len + (size_t)n + 1;
    }
    if (point <= 0) out[len++] = '0';
    for (int i = point < 0 ? point : 0; i < n || i < point; ++i) {
        if (i == point) out[len++] = '.';
        out[len++] = i < 0 || i >= n ? '0' : digits[i];
    }
    if (scientific) {
        int count = snprintf(out + len, room - len, style == FOR_JSON ? "e%+d" : "e%d", exp);
        REQUIRE(count > 0 && (size_t)count < room - len, "invalid exponent");
        len += (size_t)count;
    }
    return len;
}

static ClackString text_of_f64(double v, DecimalStyle style) {
    if (!isfinite(v)) return clack_str_from_cstr(isnan(v) ? "NaN" : v < 0 ? "-inf" : "inf");
    char buf[DECIMAL_ROOM];
    size_t len = decimal_f64(buf, sizeof buf, v, style);
    return clack_str_from_len(buf, len);
}
ClackString clack_str_from_f64(double v) { return text_of_f64(v, FOR_DISPLAY); }

/* The double that is written with as few digits as this float needs: 0.1f is 0.1, not 0.10000000149011612. */
double clack_f32_wide(float v) {
    if (!isfinite(v) || v == 0) return v;
    int power;
    uint64_t m = decimal_shortest_f32(fabsf(v), &power);
    double wide = decimal_f64_near(m, power);
    return v < 0 ? -wide : wide;
}
ClackString clack_str_from_f32(float v) { return clack_str_from_f64(clack_f32_wide(v)); }
/* `{:?}` of 1.0 is 1.0, and of 1e16 it is 1e16. */
ClackString clack_str_debug_f64(double v) {
    ClackString s = text_of_f64(v, FOR_DEBUG);
    for (size_t i = 0; i < s.len; ++i) if (!strchr("-0123456789", s.data[i])) return s;
    clack_str_push_len(&s, ".0", 2);
    return s;
}

void clack_str_push_f64(ClackString *s, double v) {
    ClackString text = clack_str_from_f64(v);
    clack_str_push_str(s, text);
    clack_str_drop(&text);
}

/* UTF-8. Return one scalar's width, or zero for malformed input. */
static size_t utf8_read(const char *p, size_t len, uint32_t *out) {
    if (!len) return 0;
    unsigned a = (unsigned char)p[0];
    if (a < 128) { *out = a; return 1; }
    if (a < 0xc2 || a > 0xf4) return 0;
    size_t width = a < 0xe0 ? 2 : a < 0xf0 ? 3 : 4;
    if (width > len) return 0;
    uint32_t cp = a & (0x7fu >> width);
    for (size_t i = 1; i < width; ++i) {
        unsigned b = (unsigned char)p[i];
        if ((b & 0xc0) != 0x80) return 0;
        cp = (cp << 6) | (b & 63);
    }
    if ((width == 3 && cp < 0x800) || (width == 4 && cp < 0x10000) ||
        (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return 0;
    *out = cp;
    return width;
}

/* Keep valid text intact. Copy a borrowed buffer only if it needs repair. */
void clack_str_fix_utf8(ClackString *s) {
    for (size_t i = 0; i < s->len;) {
        if ((unsigned char)s->data[i] < 128) { ++i; continue; }
        uint32_t cp;
        size_t n = utf8_read(s->data + i, s->len - i, &cp);
        if (n) { i += n; continue; }
        if (!s->cap) *s = clack_str_clone(*s);
        s->data[i++] = '?';
    }
}

static size_t utf8_write(char *bytes, uint32_t cp) {
    if (cp < 128) { bytes[0] = (char)cp; return 1; }
    size_t n = cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
    for (size_t i = n - 1; i; --i) {
        bytes[i] = (char)(0x80 | (cp & 63));
        cp >>= 6;
    }
    bytes[0] = (char)((n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0) | cp);
    return n;
}

static void utf8_push(ClackString *s, uint32_t cp) {
    char bytes[4];
    size_t n = utf8_write(bytes, cp);
    clack_str_push_len(s, bytes, n);
}

ClackString clack_str_pushed_rune(ClackString s, uint32_t c) {
    utf8_push(&s, c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff) ? 0xfffd : c);
    return s;
}
/* As the text is written in a program. */
/* Spaces of another kind, marks nobody sees, combining marks and private characters: written by their number, as Rust does it. */
/* 742 ranges */
static const uint32_t uni_unseen_base_at[] = {
    0,2721811,3600420,4390964,5083205,5189717,5357669,5451893,5628037,5777557,5920933,6066357,
    6172869,6377685,6500581,6705397,6852869,7182613,7311653,7682357,8096069,9589079,9814375,10223991,
    12190088,12614040,13246888,13892024,14801353,16400858,16658922,17015290,22786573,23937566,24379950,25791039,
    88050260,89029220,89672308,113083013,131711640,133382825,134152891,134382283,135529180,136200940,137093885,137364237,
    138433310,138926894,139504446,139985742,140903262,141908847,142541695,143242127,143938463,144219055,144358335,144554959,
    144894943,146015216,147323905,147653649,148767777,149244977,149619777,150406226,153322595,188744826,190481547,192414877,
    226460847,227247296,242603221,244047078,245691639,245906695,246060311,251675948,252314940,255198544,256261474,259067252,
    259145092,259186068,259247524,260048309,261129670,264177113,264635881,265711098,376800784,
};
static const uint8_t uni_unseen_base[] = {
    128,1,33,12,1,202,5,2,6,4,7,1,1,1,20,1,141,3,1,38,2,50,2,3,1,55,8,27,4,6,17,22,1,192,1,1,48,2,59,2,
    101,14,59,2,49,2,15,1,28,2,1,1,11,5,32,7,75,1,161,1,1,8,2,2,2,22,1,7,1,1,3,4,2,9,2,2,2,4,8,1,
    4,2,1,5,2,25,2,3,1,6,4,2,2,22,1,7,1,2,1,2,1,2,2,1,1,5,4,2,2,3,3,1,7,4,1,1,7,17,10,3,
    1,9,1,3,1,22,1,7,1,2,1,5,2,10,1,3,1,3,2,1,15,4,2,12,7,7,1,3,1,8,2,2,2,22,1,7,1,2,1,5,
    2,9,2,2,2,3,7,3,4,2,1,5,2,18,10,2,1,6,3,3,1,4,3,2,1,1,1,2,3,2,3,3,3,12,4,5,3,3,1,4,
    2,1,6,1,14,21,5,13,1,3,1,23,1,16,2,9,1,3,1,4,7,2,1,3,1,2,2,4,2,10,7,22,1,3,1,23,1,10,1,5,
    2,9,1,3,1,4,7,2,5,3,1,4,2,10,1,3,12,13,1,3,1,51,1,3,1,6,4,16,2,26,1,3,1,18,3,24,1,9,1,1,
    2,7,3,1,4,6,1,1,1,8,6,10,2,3,12,58,4,29,37,2,1,1,1,5,1,24,1,1,1,23,2,5,1,1,1,7,1,10,2,4,
    32,72,1,36,4,39,1,36,1,15,1,13,37,198,1,1,1,5,1,2,249,2,1,4,2,7,1,1,1,4,2,41,1,4,2,33,1,4,2,7,
    1,1,1,4,2,15,1,57,1,4,2,67,2,32,3,26,6,86,2,6,2,128,5,1,28,3,89,7,22,9,24,9,20,12,13,1,3,1,2,12,
    94,2,10,6,10,6,14,1,11,6,89,7,43,5,70,10,31,1,12,4,12,4,1,3,42,2,5,11,44,4,26,6,11,3,62,2,65,1,29,2,
    11,6,10,6,14,2,46,2,12,20,77,1,166,1,8,60,3,15,3,62,5,43,2,11,8,43,5,150,4,2,6,2,38,2,6,2,8,1,1,1,
    1,1,1,1,31,2,53,1,15,1,14,2,6,1,19,2,3,1,9,17,24,8,47,17,2,2,27,1,13,3,34,14,33,15,140,1,4,154,5,22,
    11,21,148,14,2,254,2,5,45,1,1,5,1,2,56,7,2,14,24,9,7,1,7,1,7,1,7,1,7,1,7,1,7,1,7,1,126,34,26,1,
    89,12,214,1,26,16,1,63,1,86,2,103,5,43,1,94,1,86,9,48,1,237,228,1,3,55,9,220,2,20,184,1,8,221,1,20,60,3,10,6,
    56,8,70,8,12,6,116,11,30,3,78,1,11,4,33,1,55,9,14,2,10,2,103,24,28,10,6,2,6,2,6,9,7,1,7,1,60,4,126,2,
    10,6,164,87,12,23,4,49,4,128,16,128,50,238,2,2,106,38,7,12,5,5,26,1,5,1,1,1,2,1,2,1,138,5,32,42,6,51,1,19,
    1,4,4,5,1,135,1,4,190,1,3,6,2,6,2,6,2,3,3,7,1,7,13,2,2,12,1,26,1,19,1,2,1,15,2,14,34,123,5,3,
    4,45,3,88,1,13,3,1,47,46,130,1,29,3,49,15,28,4,36,9,30,5,43,5,30,1,37,4,14,42,158,1,2,10,6,36,4,36,4,40,
    8,52,11,12,1,15,1,7,1,2,1,11,1,15,1,7,1,2,3,52,12,183,2,9,22,10,8,24,6,1,42,1,9,69,6,2,1,1,44,1,
    2,3,1,2,23,1,72,8,9,48,19,1,2,5,33,3,27,5,27,38,56,4,20,2,50,1,2,5,8,1,3,1,29,2,3,4,10,7,9,7,
    64,32,39,4,12,9,54,3,29,2,27,5,26,7,4,12,7,80,73,55,51,13,51,7,46,8,10,6,38,3,29,8,2,208,1,31,1,42,1,3,
    2,2,16,6,8,9,33,46,8,42,22,26,38,28,20,23,9,78,4,36,9,62,1,5,13,25,7,10,6,53,1,18,8,39,9,96,1,20,11,18,
    1,47,62,7,1,1,1,4,1,15,1,11,6,59,5,10,6,4,1,8,2,2,2,22,1,7,1,2,1,5,1,10,2,2,2,3,2,1,6,1,
    5,7,2,7,3,5,11,10,1,1,2,1,1,38,1,10,1,1,2,1,1,4,1,10,1,2,8,2,29,92,1,5,30,72,8,10,166,1,54,2,
    38,34,69,11,10,6,13,19,58,6,10,6,20,28,27,2,15,4,23,185,1,60,100,83,12,8,2,1,2,8,1,2,1,30,1,2,2,12,9,10,
    70,8,2,46,2,11,27,72,8,83,13,73,7,10,86,8,88,34,14,10,6,9,1,45,1,14,10,29,3,32,2,22,1,14,73,7,1,2,1,44,
    3,1,1,2,1,9,8,10,6,6,1,2,1,37,1,2,1,6,7,10,6,44,4,10,246,1,25,7,17,1,41,3,29,85,1,15,50,13,155,7,
    102,111,1,5,11,196,1,204,20,99,13,176,8,16,22,10,155,31,5,199,4,185,53,58,198,13,185,4,7,31,1,10,4,81,1,10,6,30,2,6,
    10,70,10,10,1,7,1,21,5,19,176,3,58,198,1,91,5,25,2,25,44,75,4,57,7,17,64,5,11,7,9,214,57,41,32,97,115,253,67,4,
    1,7,1,2,1,163,2,15,1,29,3,2,1,14,4,8,140,3,132,18,107,5,13,3,9,7,10,2,4,224,30,253,1,3,180,3,6,23,15,17,
    15,46,2,23,9,116,60,246,1,10,39,2,74,8,112,21,70,122,20,12,20,12,87,9,25,135,1,85,1,71,1,2,2,1,2,2,2,4,1,12,
    1,1,1,7,1,65,1,4,2,8,1,7,1,28,1,4,1,5,1,1,3,7,1,212,2,2,164,2,2,190,5,15,5,1,15,208,8,31,6,6,
    213,1,7,1,17,2,7,1,2,1,5,5,62,33,1,112,45,3,14,2,10,4,2,192,2,31,17,58,5,1,208,3,42,214,1,43,4,1,192,1,
    31,1,22,8,2,224,1,7,1,4,1,2,1,15,1,197,1,2,16,41,76,4,10,4,2,145,6,68,76,61,194,1,4,1,27,1,2,1,1,2,
    1,1,10,1,4,1,1,1,1,6,1,4,1,1,1,1,1,1,3,1,2,1,1,2,1,1,1,1,1,1,1,1,1,1,2,1,1,2,4,1,
    7,1,4,1,4,1,1,1,10,1,17,5,3,1,5,1,17,52,2,142,2,44,4,100,12,15,2,15,1,15,1,37,10,174,1,56,29,13,44,4,
    9,7,2,14,6,154,1,217,7,3,17,3,13,3,218,1,6,12,4,1,15,12,4,56,8,10,6,40,8,30,2,12,4,2,14,9,39,216,2,8,
    14,2,13,3,11,3,57,1,1,4,16,2,12,4,10,7,147,1,1,103,133,8,224,205,2,32,158,34,2,142,45,2,177,58,15,238,4,162,19,158,
    4,226,11,203,38,5,170,66,134,153,43,240,1,144,252,11,255,255,59,
};
/* 381 ranges */
static const uint32_t uni_grapheme_extend_at[] = {
    0,3201043,3823651,4382771,4898883,5185619,5476451,5767283,6035587,6424723,6690979,6957235,
    7256259,7917779,8251619,8628467,12230917,12615957,13689126,14086454,14512454,15141207,23855467,88086911,
    88699280,89076128,89500080,90141121,139469273,141912556,142873084,143397388,143790620,144359981,144607805,145082957,
    145623646,146338414,147464832,148028049,149025443,149549747,150592196,190429911,244011756,248754942,251747087,255277860,
};
static const uint8_t uni_grapheme_extend[] = {
    128,6,112,147,2,7,135,2,45,1,1,1,2,1,2,1,1,72,11,48,21,16,1,101,7,2,6,2,2,1,4,35,1,30,27,91,11,58,9,9,
    1,24,4,1,9,1,3,1,5,43,3,59,9,42,24,1,32,55,1,1,1,4,8,4,1,3,7,10,2,29,1,58,1,1,1,2,4,8,1,9,
    1,10,2,26,1,2,2,57,1,4,2,4,2,2,3,3,1,30,2,3,1,11,2,57,1,4,5,1,2,4,1,20,2,22,6,1,1,58,1,1,
    2,1,4,8,1,7,3,10,2,30,1,59,1,1,1,12,1,9,1,40,1,3,1,55,1,1,3,5,3,1,4,7,2,11,2,29,1,58,1,2,
    2,1,1,3,3,1,4,7,2,11,2,28,2,57,2,1,1,2,4,8,1,9,1,10,2,29,1,72,1,4,1,2,3,1,1,8,1,81,1,2,
    7,12,8,98,1,2,9,11,7,73,2,27,1,1,1,1,1,55,14,1,5,1,2,5,11,1,36,9,1,102,4,1,6,1,2,2,2,25,2,4,
    3,16,4,13,1,2,2,6,1,15,1,191,5,3,178,7,4,28,3,29,2,30,2,64,2,1,7,8,1,2,11,9,1,45,3,1,1,117,2,34,
    1,118,3,4,2,9,1,6,3,219,1,2,2,1,58,1,1,7,1,1,1,1,2,8,6,10,2,1,48,46,2,12,20,4,48,10,4,3,38,9,
    12,2,32,4,2,6,56,1,1,2,3,1,1,5,56,8,2,2,152,1,3,1,13,1,7,4,1,6,1,3,2,198,1,64,208,5,33,254,23,3,
    141,1,1,96,32,170,4,6,105,2,212,235,1,4,1,10,32,2,80,2,144,2,1,3,1,4,1,25,2,5,1,151,1,2,26,18,13,1,38,8,
    25,11,1,1,44,3,48,1,2,4,2,2,2,1,36,1,67,6,2,2,2,2,12,1,8,1,47,1,51,1,1,3,2,2,5,2,1,1,42,2,
    8,1,238,1,1,2,1,4,1,176,158,1,1,225,5,16,16,16,238,2,2,221,4,1,226,1,1,149,1,5,134,13,3,1,2,5,4,40,3,4,
    1,165,1,2,189,4,4,65,5,189,2,2,77,6,70,11,49,4,123,1,54,15,41,1,2,2,10,3,49,4,2,2,7,1,61,3,36,5,1,8,
    62,1,12,2,52,9,1,1,8,4,2,1,95,3,2,4,6,1,2,1,157,1,1,3,8,21,2,57,2,1,1,1,1,12,1,9,1,14,7,3,
    5,67,1,2,6,1,1,2,1,1,3,4,3,1,1,14,2,85,8,2,3,1,1,23,1,81,1,2,6,1,1,2,1,1,2,1,2,235,1,1,
    2,4,6,2,1,2,27,2,85,8,2,1,1,2,106,1,1,1,2,8,101,1,1,1,2,4,1,5,131,2,9,1,2,245,1,1,10,4,4,1,
    144,1,4,2,2,4,1,32,10,40,6,2,4,8,1,9,6,2,3,46,13,1,2,198,1,1,1,3,1,1,201,1,7,1,6,1,1,82,22,2,
    7,1,2,1,2,122,6,3,1,1,2,1,7,1,1,72,2,3,1,1,1,219,2,2,11,2,52,5,5,3,23,1,229,41,1,6,15,200,89,12,
    3,3,192,19,5,59,7,152,8,1,63,4,81,1,11,2,171,153,1,2,225,36,46,2,23,158,4,5,3,6,8,8,2,7,30,4,148,1,3,187,
    15,55,4,50,8,1,14,1,22,5,1,15,208,10,7,1,17,2,7,1,2,1,5,100,1,160,1,7,247,2,1,61,4,252,3,4,254,1,2,243,
    1,1,2,1,7,2,5,1,218,3,7,109,7,181,175,48,240,1,143,252,71,
};

/* Whether a character is in one of the ranges. They are kept as the distances from one border to the next, seven bits in a byte, which takes
 * a quarter of the room of the numbers; `at` has for each 16th border the one before it, and where the distances go on from there. */
bool clack_in_runs(const uint32_t *at, size_t n, const uint8_t *runs, uint32_t c) {
    size_t lo = 0, hi = n;
    while (lo + 1 < hi) { size_t mid = (lo + hi) / 2; if (c < at[mid] >> 11) hi = mid; else lo = mid; }
    uint32_t border = at[lo] >> 11; bool in = false;
    for (const uint8_t *p = runs + (at[lo] & 2047);; in = !in) {
        uint32_t step = 0;
        for (int shift = 0;; shift += 7) { step |= (uint32_t)(*p & 127) << shift; if (*p++ < 128) break; }
        if (c < (border += step)) return in;
    }
}
static bool unseen_base(uint32_t c) { return CLACK_IN_RUNS(uni_unseen_base, c); }
static bool unseen(uint32_t c) { return unseen_base(c) || CLACK_IN_RUNS(uni_grapheme_extend, c); }
/* The text with four spaces after each end of a line: a part of what `{:#?}` writes. */
void clack_str_push_further_in(ClackString *s, ClackString text) {
    size_t at = 0;
    for (size_t i = 0; i < text.len; i++) if (text.data[i] == '\n') {
        clack_str_push_len(s, text.data + at, i + 1 - at); clack_str_push_len(s, "    ", 4); at = i + 1;
    }
    clack_str_push_len(s, text.data + at, text.len - at);
}
ClackString clack_str_quoted(ClackString s) {
    ClackString out = str_buffer(size_add(s.len, 2));
    clack_str_push_char(&out, '"');
    for (size_t i = 0; i < s.len; ++i) {
        unsigned char c = (unsigned char)s.data[i];
        if (!c || c == '\n' || c == '\t' || c == '\r' || c == '"' || c == '\\') {
            clack_str_push_char(&out, '\\');
            clack_str_push_char(&out, !c ? '0' : c == '\n' ? 'n' : c == '\t' ? 't' : c == '\r' ? 'r' : (char)c);
        } else if (c < 32 || c == 127) {
            char hex[8];
            clack_str_push_len(&out, hex, (size_t)snprintf(hex, sizeof hex, "\\u{%x}", c));
        } else if (c >= 0xc2) {
            uint32_t cp = 0;
            size_t n = utf8_read(s.data + i, s.len - i, &cp);
            if (n && unseen(cp)) {
                char hex[16];
                clack_str_push_len(&out, hex, (size_t)snprintf(hex, sizeof hex, "\\u{%x}", (unsigned)cp));
            } else clack_str_push_len(&out, s.data + i, n ? n : 1);
            if (n) i += n - 1;
        } else clack_str_push_char(&out, (char)c);
    }
    clack_str_push_char(&out, '"');
    return out;
}

ClackString clack_str_quoted_char(uint32_t c) {
    ClackString one = clack_str_from_char(c), text = clack_str_quoted(one), out = str_buffer(size_add(text.len, 1));
    clack_str_push_char(&out, '\'');
    if (c == '"') clack_str_push_char(&out, '"');
    else if (c == '\'') clack_str_push_len(&out, "\\'", 2);
    else clack_str_push_len(&out, text.data + 1, text.len - 2);
    clack_str_push_char(&out, '\'');
    clack_str_drop(&one);
    clack_str_drop(&text);
    return out;
}

ClackString clack_str_escape_debug(ClackString s) {
    ClackString out = str_buffer(s.len);
    for (size_t i = 0; i < s.len; ++i) {
        unsigned char c = (unsigned char)s.data[i];
        if (!c || c == '\n' || c == '\t' || c == '\r' || c == '"' || c == '\'' || c == '\\') {
            clack_str_push_char(&out, '\\');
            clack_str_push_char(&out, !c ? '0' : c == '\n' ? 'n' : c == '\t' ? 't' : c == '\r' ? 'r' : (char)c);
        } else if (c < 32 || c == 127) {
            char hex[8];
            clack_str_push_len(&out, hex, (size_t)snprintf(hex, sizeof hex, "\\u{%x}", c));
        } else if (c >= 0xc2) {
            uint32_t cp = 0;
            size_t n = utf8_read(s.data + i, s.len - i, &cp);
            if (n && (i == 0 ? unseen(cp) : unseen_base(cp))) {
                char hex[16];
                clack_str_push_len(&out, hex, (size_t)snprintf(hex, sizeof hex, "\\u{%x}", (unsigned)cp));
            } else clack_str_push_len(&out, s.data + i, n ? n : 1);
            if (n) i += n - 1;
        } else clack_str_push_char(&out, (char)c);
    }
    return out;
}

/* Text in a field: cut to `most` characters unless that is negative, then filled up to `width` characters. */
static ClackString laid_out(const char *head, size_t head_len, const char *data, size_t len, const char *fill, char how, size_t width) {
    size_t chars = 0;
    for (size_t i = 0; i < head_len; ++i) chars += ((unsigned char)head[i] & 0xc0) != 0x80;
    for (size_t i = 0; i < len; ++i) chars += ((unsigned char)data[i] & 0xc0) != 0x80;
    size_t missing = width > chars ? width - chars : 0, before = how == '>' ? missing : how == '^' ? missing / 2 : 0, n = strlen(fill);
    REQUIRE(width <= 1u << 30, "a field this wide is not possible");
    ClackString out = str_buffer(size_add(size_add(head_len, len), missing * n));
    for (size_t i = 0; i < before; ++i) clack_str_push_len(&out, fill, n);
    clack_str_push_len(&out, head, head_len);
    clack_str_push_len(&out, data, len);
    for (size_t i = before; i < missing; ++i) clack_str_push_len(&out, fill, n);
    return out;
}
ClackString clack_str_laid_out(ClackString s, const char *fill, char how, size_t width, int64_t most) {
    size_t len = s.len;
    if (most >= 0) for (size_t i = 0, chars = 0; i < s.len; ++i)
        if (((unsigned char)s.data[i] & 0xc0) != 0x80 && chars++ == (uint64_t)most) { len = i; break; }
    return laid_out("", 0, s.data, len, fill, how, width);
}
/* The sign or `0x` first, then as many zeros as the field has room for. */
static ClackString number_out(const char *head, const char *digits, size_t len, bool zeros, const char *fill, char how, size_t width) {
    size_t before = strlen(head);
    if (!zeros) return laid_out(head, before, digits, len, fill, how ? how : '>', width);
    ClackString out = laid_out(head, before, "", 0, "0", '<', width > len ? width - len : 0);
    clack_str_push_len(&out, digits, len);
    return out;
}
#if defined(__SIZEOF_INT128__)
ClackString clack_str_int_as_wide(clack_u128 v, bool negative, char as, bool plus, bool prefix, bool zeros, const char *fill, char how, size_t width) {
    char buf[128], head[4] = {0}, *at = buf + sizeof buf;
    unsigned base = as == 'd' ? 10 : as == 'o' ? 8 : as == 'b' ? 2 : 16;
    if (negative) v = 0 - v;
    do *--at = (as == 'X' ? "0123456789ABCDEF" : "0123456789abcdef")[v % base]; while (v /= base);
    size_t n = 0;
    if (negative || plus) head[n++] = negative ? '-' : '+';
    if (prefix && base != 10) { head[n++] = '0'; head[n] = as == 'X' ? 'x' : as; }
    return number_out(head, at, (size_t)(buf + sizeof buf - at), zeros, fill, how, width);
}
ClackString clack_str_from_i128(clack_i128 v) { return clack_str_int_as_wide((clack_u128)v, v < 0, 'd', false, false, false, " ", 0, 0); }
ClackString clack_str_from_u128(clack_u128 v) { return clack_str_int_as_wide(v, false, 'd', false, false, false, " ", 0, 0); }
#endif
ClackString clack_str_int_as(uint64_t v, bool negative, char as, bool plus, bool prefix, bool zeros, const char *fill, char how, size_t width) {
    char buf[64], head[4] = {0}, *at = buf + sizeof buf;
    unsigned base = as == 'd' ? 10 : as == 'o' ? 8 : as == 'b' ? 2 : 16;
    if (negative) v = 0 - v;
    do *--at = (as == 'X' ? "0123456789ABCDEF" : "0123456789abcdef")[v % base]; while (v /= base);
    size_t n = 0;
    if (negative || plus) head[n++] = negative ? '-' : '+';
    if (prefix && base != 10) { head[n++] = '0'; head[n] = as == 'X' ? 'x' : as; }
    return number_out(head, at, (size_t)(buf + sizeof buf - at), zeros, fill, how, width);
}
static void normalize_decimal_point(ClackString *s) {
    const char *point = localeconv()->decimal_point;
    if (!point || (point[0] == '.' && !point[1])) return;
    size_t plen = strlen(point);
    if (!plen) return;
    for (size_t i = 0; i + plen <= s->len; ++i) {
        if (!memcmp(s->data + i, point, plen)) {
            s->data[i] = '.';
            if (plen > 1) {
                memmove(s->data + i + 1, s->data + i + plen, s->len - i - plen + 1);
                s->len -= plen - 1;
            }
            return;
        }
    }
}
/* v with this many decimals, rounded from its exact value, half way to the even digit as in C and Rust; 0 where that takes more than 128 bits.
 * Needs room for 48 bytes. */
static size_t decimal_fixed(char *out, double v, int64_t decimals) {
    uint64_t b;
    memcpy(&b, &v, sizeof b);
    int e = (int)(b >> 52 & 2047);
    uint64_t f = b & ((UINT64_C(1) << 52) - 1);
    if (e) f |= UINT64_C(1) << 52; else e = 1;
    e -= 1075;
    if (decimals > 19 || e > 0) return 0;
    static const uint64_t tens[] = {1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000, 1000000000, UINT64_C(10000000000), UINT64_C(100000000000),
        UINT64_C(1000000000000), UINT64_C(10000000000000), UINT64_C(100000000000000), UINT64_C(1000000000000000), UINT64_C(10000000000000000),
        UINT64_C(100000000000000000), UINT64_C(1000000000000000000), UINT64_C(10000000000000000000)};
    clack_u128 x = (clack_u128)f * tens[decimals], r = 0;  /* v times that power, times 2^-e */
    if (e > -128) {
        r = x >> -e;
        clack_u128 rest = e ? x << (128 + e) : 0, half = (clack_u128)1 << 127;
        r += rest > half || (rest == half && ((uint64_t)r & 1));
        if (r >> 64) return 0;
    }  /* or else it is below a half, for x has at most 117 bits */
    uint64_t whole = (uint64_t)r / tens[decimals], part = (uint64_t)r % tens[decimals];
    *out = '-';
    size_t len = b >> 63;
    len += decimal_u64(out + len, whole);
    if (!decimals) return len;
    out[len++] = '.';
    size_t n = decimal_len(part), empty = (size_t)decimals - n;
    memset(out + len, '0', 20);
    decimal_u64(out + len + empty, part);
    return len + (size_t)decimals;
}
static ClackString text_of_fixed(double v, int64_t decimals) {
    char buf[64];
    size_t len = decimal_fixed(buf, v, decimals);
    if (len) return clack_str_from_len(buf, len);
    ClackString s = clack_str_fmt("%.*f", (int)decimals, v);
    normalize_decimal_point(&s);
    return s;
}
ClackString clack_str_f64_as(double v, int64_t digits, bool plus, bool zeros, const char *fill, char how, size_t width) {
    double size = fabs(v);
    REQUIRE(digits < 1000, "this many decimals are not possible");
    if (!width && !plus && digits >= 0 && isfinite(v)) return text_of_fixed(v, digits);
    ClackString text = digits < 0 || !isfinite(v) ? clack_str_from_f64(size) : text_of_fixed(size, digits);
    ClackString out = number_out(signbit(v) && !isnan(v) ? "-" : plus && !isnan(v) ? "+" : "", text.data, text.len, zeros && isfinite(v), fill, how, width);
    clack_str_drop(&text);
    return out;
}

/* `{:e}`: 1234.5 is 1.2345e3. Without a number of decimals it has as few as tell the number apart. */
ClackString clack_str_exp_as(double v, bool single, char as, int64_t digits, bool plus, bool zeros, const char *fill, char how, size_t width) {
    if (!isfinite(v)) return clack_str_f64_as(v, -1, plus, zeros, fill, how, width);
    REQUIRE(digits < 1000, "this many decimals are not possible");
    double size = fabs(v);
    if (digits < 0 && size > 0) {
        char least[32];
        int power;
        digits = (single ? decimal_digits_f32((float)size, least, &power) : decimal_digits(size, least, &power)) - 1;
    }
    ClackString text = clack_str_fmt("%.*e", digits < 0 ? 0 : (int)digits, size);
    normalize_decimal_point(&text);
    char tail[16];
    size_t at = strcspn(text.data, "e");
    snprintf(tail, sizeof tail, "%c%d", as, atoi(text.data + at + 1));
    ClackString all = clack_str_from_len(text.data, at);
    clack_str_push_len(&all, tail, strlen(tail));
    ClackString out = number_out(signbit(v) ? "-" : plus ? "+" : "", all.data, all.len, zeros, fill, how, width);
    clack_str_drop(&text);
    clack_str_drop(&all);
    return out;
}

/* A byte that is no part of a character counts as U+FFFD. */
ClackVec clack_str_chars(ClackString s) {
    ClackVec v = clack_vec_with_cap(sizeof(uint32_t), s.len);
    uint32_t *out = (uint32_t *)(void *)v.data;
    for (size_t i = 0; i < s.len;) {
        unsigned char c = (unsigned char)s.data[i++];
        unsigned more = c < 0x80 ? 0 : c >= 0xc2 && c < 0xe0 ? 1 : c >= 0xe0 && c < 0xf0 ? 2 : c >= 0xf0 && c < 0xf5 ? 3 : 4;
        uint32_t cp = more == 4 ? 0xfffd : more ? c & (0x3fu >> more) : c;
        size_t j = i;
        for (unsigned k = 0; more < 4 && k < more; ++k, ++j) {
            if (j >= s.len || ((unsigned char)s.data[j] & 0xc0) != 0x80) { more = 4; break; }
            cp = cp << 6 | ((unsigned char)s.data[j] & 0x3f);
        }
        if (more == 4 || (more == 2 && (cp < 0x800 || (cp >= 0xd800 && cp < 0xe000))) || (more == 3 && (cp < 0x10000 || cp > 0x10ffff))) cp = 0xfffd;
        else i = j;
        out[v.len++] = cp;
    }
    return v;
}

ClackString clack_str_from_char(uint32_t c) { return clack_str_pushed_rune(clack_str_new(), c); }

/* Sorted canonical two-scalar compositions for Latin-1, Latin Extended
 * A/B and Latin Extended Additional. Numeric scalars keep the table independent
 * of the host compiler's source and execution character sets. */
static uint32_t latin_compose(uint32_t base, uint32_t mark) {
    static const struct { uint16_t base, mark, result; } pairs[] = {
        {0x0041,0x0300,0x00c0}, {0x0041,0x0301,0x00c1}, {0x0041,0x0302,0x00c2}, {0x0041,0x0303,0x00c3},
        {0x0041,0x0304,0x0100}, {0x0041,0x0306,0x0102}, {0x0041,0x0307,0x0226}, {0x0041,0x0308,0x00c4},
        {0x0041,0x0309,0x1ea2}, {0x0041,0x030a,0x00c5}, {0x0041,0x030c,0x01cd}, {0x0041,0x030f,0x0200},
        {0x0041,0x0311,0x0202}, {0x0041,0x0323,0x1ea0}, {0x0041,0x0325,0x1e00}, {0x0041,0x0328,0x0104},
        {0x0042,0x0307,0x1e02}, {0x0042,0x0323,0x1e04}, {0x0042,0x0331,0x1e06}, {0x0043,0x0301,0x0106},
        {0x0043,0x0302,0x0108}, {0x0043,0x0307,0x010a}, {0x0043,0x030c,0x010c}, {0x0043,0x0327,0x00c7},
        {0x0044,0x0307,0x1e0a}, {0x0044,0x030c,0x010e}, {0x0044,0x0323,0x1e0c}, {0x0044,0x0327,0x1e10},
        {0x0044,0x032d,0x1e12}, {0x0044,0x0331,0x1e0e}, {0x0045,0x0300,0x00c8}, {0x0045,0x0301,0x00c9},
        {0x0045,0x0302,0x00ca}, {0x0045,0x0303,0x1ebc}, {0x0045,0x0304,0x0112}, {0x0045,0x0306,0x0114},
        {0x0045,0x0307,0x0116}, {0x0045,0x0308,0x00cb}, {0x0045,0x0309,0x1eba}, {0x0045,0x030c,0x011a},
        {0x0045,0x030f,0x0204}, {0x0045,0x0311,0x0206}, {0x0045,0x0323,0x1eb8}, {0x0045,0x0327,0x0228},
        {0x0045,0x0328,0x0118}, {0x0045,0x032d,0x1e18}, {0x0045,0x0330,0x1e1a}, {0x0046,0x0307,0x1e1e},
        {0x0047,0x0301,0x01f4}, {0x0047,0x0302,0x011c}, {0x0047,0x0304,0x1e20}, {0x0047,0x0306,0x011e},
        {0x0047,0x0307,0x0120}, {0x0047,0x030c,0x01e6}, {0x0047,0x0327,0x0122}, {0x0048,0x0302,0x0124},
        {0x0048,0x0307,0x1e22}, {0x0048,0x0308,0x1e26}, {0x0048,0x030c,0x021e}, {0x0048,0x0323,0x1e24},
        {0x0048,0x0327,0x1e28}, {0x0048,0x032e,0x1e2a}, {0x0049,0x0300,0x00cc}, {0x0049,0x0301,0x00cd},
        {0x0049,0x0302,0x00ce}, {0x0049,0x0303,0x0128}, {0x0049,0x0304,0x012a}, {0x0049,0x0306,0x012c},
        {0x0049,0x0307,0x0130}, {0x0049,0x0308,0x00cf}, {0x0049,0x0309,0x1ec8}, {0x0049,0x030c,0x01cf},
        {0x0049,0x030f,0x0208}, {0x0049,0x0311,0x020a}, {0x0049,0x0323,0x1eca}, {0x0049,0x0328,0x012e},
        {0x0049,0x0330,0x1e2c}, {0x004a,0x0302,0x0134}, {0x004b,0x0301,0x1e30}, {0x004b,0x030c,0x01e8},
        {0x004b,0x0323,0x1e32}, {0x004b,0x0327,0x0136}, {0x004b,0x0331,0x1e34}, {0x004c,0x0301,0x0139},
        {0x004c,0x030c,0x013d}, {0x004c,0x0323,0x1e36}, {0x004c,0x0327,0x013b}, {0x004c,0x032d,0x1e3c},
        {0x004c,0x0331,0x1e3a}, {0x004d,0x0301,0x1e3e}, {0x004d,0x0307,0x1e40}, {0x004d,0x0323,0x1e42},
        {0x004e,0x0300,0x01f8}, {0x004e,0x0301,0x0143}, {0x004e,0x0303,0x00d1}, {0x004e,0x0307,0x1e44},
        {0x004e,0x030c,0x0147}, {0x004e,0x0323,0x1e46}, {0x004e,0x0327,0x0145}, {0x004e,0x032d,0x1e4a},
        {0x004e,0x0331,0x1e48}, {0x004f,0x0300,0x00d2}, {0x004f,0x0301,0x00d3}, {0x004f,0x0302,0x00d4},
        {0x004f,0x0303,0x00d5}, {0x004f,0x0304,0x014c}, {0x004f,0x0306,0x014e}, {0x004f,0x0307,0x022e},
        {0x004f,0x0308,0x00d6}, {0x004f,0x0309,0x1ece}, {0x004f,0x030b,0x0150}, {0x004f,0x030c,0x01d1},
        {0x004f,0x030f,0x020c}, {0x004f,0x0311,0x020e}, {0x004f,0x031b,0x01a0}, {0x004f,0x0323,0x1ecc},
        {0x004f,0x0328,0x01ea}, {0x0050,0x0301,0x1e54}, {0x0050,0x0307,0x1e56}, {0x0052,0x0301,0x0154},
        {0x0052,0x0307,0x1e58}, {0x0052,0x030c,0x0158}, {0x0052,0x030f,0x0210}, {0x0052,0x0311,0x0212},
        {0x0052,0x0323,0x1e5a}, {0x0052,0x0327,0x0156}, {0x0052,0x0331,0x1e5e}, {0x0053,0x0301,0x015a},
        {0x0053,0x0302,0x015c}, {0x0053,0x0307,0x1e60}, {0x0053,0x030c,0x0160}, {0x0053,0x0323,0x1e62},
        {0x0053,0x0326,0x0218}, {0x0053,0x0327,0x015e}, {0x0054,0x0307,0x1e6a}, {0x0054,0x030c,0x0164},
        {0x0054,0x0323,0x1e6c}, {0x0054,0x0326,0x021a}, {0x0054,0x0327,0x0162}, {0x0054,0x032d,0x1e70},
        {0x0054,0x0331,0x1e6e}, {0x0055,0x0300,0x00d9}, {0x0055,0x0301,0x00da}, {0x0055,0x0302,0x00db},
        {0x0055,0x0303,0x0168}, {0x0055,0x0304,0x016a}, {0x0055,0x0306,0x016c}, {0x0055,0x0308,0x00dc},
        {0x0055,0x0309,0x1ee6}, {0x0055,0x030a,0x016e}, {0x0055,0x030b,0x0170}, {0x0055,0x030c,0x01d3},
        {0x0055,0x030f,0x0214}, {0x0055,0x0311,0x0216}, {0x0055,0x031b,0x01af}, {0x0055,0x0323,0x1ee4},
        {0x0055,0x0324,0x1e72}, {0x0055,0x0328,0x0172}, {0x0055,0x032d,0x1e76}, {0x0055,0x0330,0x1e74},
        {0x0056,0x0303,0x1e7c}, {0x0056,0x0323,0x1e7e}, {0x0057,0x0300,0x1e80}, {0x0057,0x0301,0x1e82},
        {0x0057,0x0302,0x0174}, {0x0057,0x0307,0x1e86}, {0x0057,0x0308,0x1e84}, {0x0057,0x0323,0x1e88},
        {0x0058,0x0307,0x1e8a}, {0x0058,0x0308,0x1e8c}, {0x0059,0x0300,0x1ef2}, {0x0059,0x0301,0x00dd},
        {0x0059,0x0302,0x0176}, {0x0059,0x0303,0x1ef8}, {0x0059,0x0304,0x0232}, {0x0059,0x0307,0x1e8e},
        {0x0059,0x0308,0x0178}, {0x0059,0x0309,0x1ef6}, {0x0059,0x0323,0x1ef4}, {0x005a,0x0301,0x0179},
        {0x005a,0x0302,0x1e90}, {0x005a,0x0307,0x017b}, {0x005a,0x030c,0x017d}, {0x005a,0x0323,0x1e92},
        {0x005a,0x0331,0x1e94}, {0x0061,0x0300,0x00e0}, {0x0061,0x0301,0x00e1}, {0x0061,0x0302,0x00e2},
        {0x0061,0x0303,0x00e3}, {0x0061,0x0304,0x0101}, {0x0061,0x0306,0x0103}, {0x0061,0x0307,0x0227},
        {0x0061,0x0308,0x00e4}, {0x0061,0x0309,0x1ea3}, {0x0061,0x030a,0x00e5}, {0x0061,0x030c,0x01ce},
        {0x0061,0x030f,0x0201}, {0x0061,0x0311,0x0203}, {0x0061,0x0323,0x1ea1}, {0x0061,0x0325,0x1e01},
        {0x0061,0x0328,0x0105}, {0x0062,0x0307,0x1e03}, {0x0062,0x0323,0x1e05}, {0x0062,0x0331,0x1e07},
        {0x0063,0x0301,0x0107}, {0x0063,0x0302,0x0109}, {0x0063,0x0307,0x010b}, {0x0063,0x030c,0x010d},
        {0x0063,0x0327,0x00e7}, {0x0064,0x0307,0x1e0b}, {0x0064,0x030c,0x010f}, {0x0064,0x0323,0x1e0d},
        {0x0064,0x0327,0x1e11}, {0x0064,0x032d,0x1e13}, {0x0064,0x0331,0x1e0f}, {0x0065,0x0300,0x00e8},
        {0x0065,0x0301,0x00e9}, {0x0065,0x0302,0x00ea}, {0x0065,0x0303,0x1ebd}, {0x0065,0x0304,0x0113},
        {0x0065,0x0306,0x0115}, {0x0065,0x0307,0x0117}, {0x0065,0x0308,0x00eb}, {0x0065,0x0309,0x1ebb},
        {0x0065,0x030c,0x011b}, {0x0065,0x030f,0x0205}, {0x0065,0x0311,0x0207}, {0x0065,0x0323,0x1eb9},
        {0x0065,0x0327,0x0229}, {0x0065,0x0328,0x0119}, {0x0065,0x032d,0x1e19}, {0x0065,0x0330,0x1e1b},
        {0x0066,0x0307,0x1e1f}, {0x0067,0x0301,0x01f5}, {0x0067,0x0302,0x011d}, {0x0067,0x0304,0x1e21},
        {0x0067,0x0306,0x011f}, {0x0067,0x0307,0x0121}, {0x0067,0x030c,0x01e7}, {0x0067,0x0327,0x0123},
        {0x0068,0x0302,0x0125}, {0x0068,0x0307,0x1e23}, {0x0068,0x0308,0x1e27}, {0x0068,0x030c,0x021f},
        {0x0068,0x0323,0x1e25}, {0x0068,0x0327,0x1e29}, {0x0068,0x032e,0x1e2b}, {0x0068,0x0331,0x1e96},
        {0x0069,0x0300,0x00ec}, {0x0069,0x0301,0x00ed}, {0x0069,0x0302,0x00ee}, {0x0069,0x0303,0x0129},
        {0x0069,0x0304,0x012b}, {0x0069,0x0306,0x012d}, {0x0069,0x0308,0x00ef}, {0x0069,0x0309,0x1ec9},
        {0x0069,0x030c,0x01d0}, {0x0069,0x030f,0x0209}, {0x0069,0x0311,0x020b}, {0x0069,0x0323,0x1ecb},
        {0x0069,0x0328,0x012f}, {0x0069,0x0330,0x1e2d}, {0x006a,0x0302,0x0135}, {0x006a,0x030c,0x01f0},
        {0x006b,0x0301,0x1e31}, {0x006b,0x030c,0x01e9}, {0x006b,0x0323,0x1e33}, {0x006b,0x0327,0x0137},
        {0x006b,0x0331,0x1e35}, {0x006c,0x0301,0x013a}, {0x006c,0x030c,0x013e}, {0x006c,0x0323,0x1e37},
        {0x006c,0x0327,0x013c}, {0x006c,0x032d,0x1e3d}, {0x006c,0x0331,0x1e3b}, {0x006d,0x0301,0x1e3f},
        {0x006d,0x0307,0x1e41}, {0x006d,0x0323,0x1e43}, {0x006e,0x0300,0x01f9}, {0x006e,0x0301,0x0144},
        {0x006e,0x0303,0x00f1}, {0x006e,0x0307,0x1e45}, {0x006e,0x030c,0x0148}, {0x006e,0x0323,0x1e47},
        {0x006e,0x0327,0x0146}, {0x006e,0x032d,0x1e4b}, {0x006e,0x0331,0x1e49}, {0x006f,0x0300,0x00f2},
        {0x006f,0x0301,0x00f3}, {0x006f,0x0302,0x00f4}, {0x006f,0x0303,0x00f5}, {0x006f,0x0304,0x014d},
        {0x006f,0x0306,0x014f}, {0x006f,0x0307,0x022f}, {0x006f,0x0308,0x00f6}, {0x006f,0x0309,0x1ecf},
        {0x006f,0x030b,0x0151}, {0x006f,0x030c,0x01d2}, {0x006f,0x030f,0x020d}, {0x006f,0x0311,0x020f},
        {0x006f,0x031b,0x01a1}, {0x006f,0x0323,0x1ecd}, {0x006f,0x0328,0x01eb}, {0x0070,0x0301,0x1e55},
        {0x0070,0x0307,0x1e57}, {0x0072,0x0301,0x0155}, {0x0072,0x0307,0x1e59}, {0x0072,0x030c,0x0159},
        {0x0072,0x030f,0x0211}, {0x0072,0x0311,0x0213}, {0x0072,0x0323,0x1e5b}, {0x0072,0x0327,0x0157},
        {0x0072,0x0331,0x1e5f}, {0x0073,0x0301,0x015b}, {0x0073,0x0302,0x015d}, {0x0073,0x0307,0x1e61},
        {0x0073,0x030c,0x0161}, {0x0073,0x0323,0x1e63}, {0x0073,0x0326,0x0219}, {0x0073,0x0327,0x015f},
        {0x0074,0x0307,0x1e6b}, {0x0074,0x0308,0x1e97}, {0x0074,0x030c,0x0165}, {0x0074,0x0323,0x1e6d},
        {0x0074,0x0326,0x021b}, {0x0074,0x0327,0x0163}, {0x0074,0x032d,0x1e71}, {0x0074,0x0331,0x1e6f},
        {0x0075,0x0300,0x00f9}, {0x0075,0x0301,0x00fa}, {0x0075,0x0302,0x00fb}, {0x0075,0x0303,0x0169},
        {0x0075,0x0304,0x016b}, {0x0075,0x0306,0x016d}, {0x0075,0x0308,0x00fc}, {0x0075,0x0309,0x1ee7},
        {0x0075,0x030a,0x016f}, {0x0075,0x030b,0x0171}, {0x0075,0x030c,0x01d4}, {0x0075,0x030f,0x0215},
        {0x0075,0x0311,0x0217}, {0x0075,0x031b,0x01b0}, {0x0075,0x0323,0x1ee5}, {0x0075,0x0324,0x1e73},
        {0x0075,0x0328,0x0173}, {0x0075,0x032d,0x1e77}, {0x0075,0x0330,0x1e75}, {0x0076,0x0303,0x1e7d},
        {0x0076,0x0323,0x1e7f}, {0x0077,0x0300,0x1e81}, {0x0077,0x0301,0x1e83}, {0x0077,0x0302,0x0175},
        {0x0077,0x0307,0x1e87}, {0x0077,0x0308,0x1e85}, {0x0077,0x030a,0x1e98}, {0x0077,0x0323,0x1e89},
        {0x0078,0x0307,0x1e8b}, {0x0078,0x0308,0x1e8d}, {0x0079,0x0300,0x1ef3}, {0x0079,0x0301,0x00fd},
        {0x0079,0x0302,0x0177}, {0x0079,0x0303,0x1ef9}, {0x0079,0x0304,0x0233}, {0x0079,0x0307,0x1e8f},
        {0x0079,0x0308,0x00ff}, {0x0079,0x0309,0x1ef7}, {0x0079,0x030a,0x1e99}, {0x0079,0x0323,0x1ef5},
        {0x007a,0x0301,0x017a}, {0x007a,0x0302,0x1e91}, {0x007a,0x0307,0x017c}, {0x007a,0x030c,0x017e},
        {0x007a,0x0323,0x1e93}, {0x007a,0x0331,0x1e95}, {0x00c2,0x0300,0x1ea6}, {0x00c2,0x0301,0x1ea4},
        {0x00c2,0x0303,0x1eaa}, {0x00c2,0x0309,0x1ea8}, {0x00c4,0x0304,0x01de}, {0x00c5,0x0301,0x01fa},
        {0x00c6,0x0301,0x01fc}, {0x00c6,0x0304,0x01e2}, {0x00c7,0x0301,0x1e08}, {0x00ca,0x0300,0x1ec0},
        {0x00ca,0x0301,0x1ebe}, {0x00ca,0x0303,0x1ec4}, {0x00ca,0x0309,0x1ec2}, {0x00cf,0x0301,0x1e2e},
        {0x00d4,0x0300,0x1ed2}, {0x00d4,0x0301,0x1ed0}, {0x00d4,0x0303,0x1ed6}, {0x00d4,0x0309,0x1ed4},
        {0x00d5,0x0301,0x1e4c}, {0x00d5,0x0304,0x022c}, {0x00d5,0x0308,0x1e4e}, {0x00d6,0x0304,0x022a},
        {0x00d8,0x0301,0x01fe}, {0x00dc,0x0300,0x01db}, {0x00dc,0x0301,0x01d7}, {0x00dc,0x0304,0x01d5},
        {0x00dc,0x030c,0x01d9}, {0x00e2,0x0300,0x1ea7}, {0x00e2,0x0301,0x1ea5}, {0x00e2,0x0303,0x1eab},
        {0x00e2,0x0309,0x1ea9}, {0x00e4,0x0304,0x01df}, {0x00e5,0x0301,0x01fb}, {0x00e6,0x0301,0x01fd},
        {0x00e6,0x0304,0x01e3}, {0x00e7,0x0301,0x1e09}, {0x00ea,0x0300,0x1ec1}, {0x00ea,0x0301,0x1ebf},
        {0x00ea,0x0303,0x1ec5}, {0x00ea,0x0309,0x1ec3}, {0x00ef,0x0301,0x1e2f}, {0x00f4,0x0300,0x1ed3},
        {0x00f4,0x0301,0x1ed1}, {0x00f4,0x0303,0x1ed7}, {0x00f4,0x0309,0x1ed5}, {0x00f5,0x0301,0x1e4d},
        {0x00f5,0x0304,0x022d}, {0x00f5,0x0308,0x1e4f}, {0x00f6,0x0304,0x022b}, {0x00f8,0x0301,0x01ff},
        {0x00fc,0x0300,0x01dc}, {0x00fc,0x0301,0x01d8}, {0x00fc,0x0304,0x01d6}, {0x00fc,0x030c,0x01da},
        {0x0102,0x0300,0x1eb0}, {0x0102,0x0301,0x1eae}, {0x0102,0x0303,0x1eb4}, {0x0102,0x0309,0x1eb2},
        {0x0103,0x0300,0x1eb1}, {0x0103,0x0301,0x1eaf}, {0x0103,0x0303,0x1eb5}, {0x0103,0x0309,0x1eb3},
        {0x0112,0x0300,0x1e14}, {0x0112,0x0301,0x1e16}, {0x0113,0x0300,0x1e15}, {0x0113,0x0301,0x1e17},
        {0x014c,0x0300,0x1e50}, {0x014c,0x0301,0x1e52}, {0x014d,0x0300,0x1e51}, {0x014d,0x0301,0x1e53},
        {0x015a,0x0307,0x1e64}, {0x015b,0x0307,0x1e65}, {0x0160,0x0307,0x1e66}, {0x0161,0x0307,0x1e67},
        {0x0168,0x0301,0x1e78}, {0x0169,0x0301,0x1e79}, {0x016a,0x0308,0x1e7a}, {0x016b,0x0308,0x1e7b},
        {0x017f,0x0307,0x1e9b}, {0x01a0,0x0300,0x1edc}, {0x01a0,0x0301,0x1eda}, {0x01a0,0x0303,0x1ee0},
        {0x01a0,0x0309,0x1ede}, {0x01a0,0x0323,0x1ee2}, {0x01a1,0x0300,0x1edd}, {0x01a1,0x0301,0x1edb},
        {0x01a1,0x0303,0x1ee1}, {0x01a1,0x0309,0x1edf}, {0x01a1,0x0323,0x1ee3}, {0x01af,0x0300,0x1eea},
        {0x01af,0x0301,0x1ee8}, {0x01af,0x0303,0x1eee}, {0x01af,0x0309,0x1eec}, {0x01af,0x0323,0x1ef0},
        {0x01b0,0x0300,0x1eeb}, {0x01b0,0x0301,0x1ee9}, {0x01b0,0x0303,0x1eef}, {0x01b0,0x0309,0x1eed},
        {0x01b0,0x0323,0x1ef1}, {0x01b7,0x030c,0x01ee}, {0x01ea,0x0304,0x01ec}, {0x01eb,0x0304,0x01ed},
        {0x0226,0x0304,0x01e0}, {0x0227,0x0304,0x01e1}, {0x0228,0x0306,0x1e1c}, {0x0229,0x0306,0x1e1d},
        {0x022e,0x0304,0x0230}, {0x022f,0x0304,0x0231}, {0x0292,0x030c,0x01ef}, {0x1e36,0x0304,0x1e38},
        {0x1e37,0x0304,0x1e39}, {0x1e5a,0x0304,0x1e5c}, {0x1e5b,0x0304,0x1e5d}, {0x1e62,0x0307,0x1e68},
        {0x1e63,0x0307,0x1e69}, {0x1ea0,0x0302,0x1eac}, {0x1ea0,0x0306,0x1eb6}, {0x1ea1,0x0302,0x1ead},
        {0x1ea1,0x0306,0x1eb7}, {0x1eb8,0x0302,0x1ec6}, {0x1eb9,0x0302,0x1ec7}, {0x1ecc,0x0302,0x1ed8},
        {0x1ecd,0x0302,0x1ed9},
    };
    if (mark < 0x300 || mark > 0x36f) return 0;
    size_t lo = 0, hi = sizeof pairs / sizeof *pairs;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        uint32_t a = pairs[mid].base, b = pairs[mid].mark;
        if (base == a && mark == b) return pairs[mid].result;
        if (base < a || (base == a && mark < b)) hi = mid;
        else lo = mid + 1;
    }
    return 0;
}

ClackString clack_str_nfc(ClackString s) {
    ClackString out = str_buffer(s.len);
    for (size_t i = 0; i < s.len;) {
        uint32_t cp;
        size_t w = utf8_read(s.data + i, s.len - i, &cp);
        if (!w) { clack_str_push_char(&out, s.data[i++]); continue; }
        i += w;
        while (i < s.len) {
            uint32_t mark;
            w = utf8_read(s.data + i, s.len - i, &mark);
            uint32_t combined = w ? latin_compose(cp, mark) : 0;
            if (!combined) break;
            cp = combined;
            i += w;
        }
        utf8_push(&out, cp);
    }
    return out;
}

/* Raw containers shallow-copy their values. String keys are owned copies. */
void clack_vec_push_raw(ClackVec *v, const void *elem) {
    REQUIRE(v->elem_size && elem, "invalid vector push");
    if (v->len == v->cap) {
        /* elem may be in the vector itself: where in it stays the same. */
        uintptr_t from = (uintptr_t)elem - (uintptr_t)v->data;
        bool own = v->data && from < v->len * v->elem_size;
        clack_vec_grow(v, v->elem_size);
        if (own) elem = v->data + from;
    }
    memmove(v->data + v->len * v->elem_size, elem, v->elem_size);
    ++v->len;
}

bool clack_vec_pop_raw(ClackVec *v, void *out) {
    if (!v->len) return false;
    --v->len;
    if (out) memmove(out, v->data + v->len * v->elem_size, v->elem_size);
    return true;
}

void *clack_vec_get_raw(ClackVec *v, size_t idx, const char *file, int line) {
    return v->data + clack_bounds_check(idx, v->len, file, line) * v->elem_size;
}

void clack_vec_set_raw(ClackVec *v, size_t idx, const void *elem, const char *file, int line) {
    memmove(clack_vec_get_raw(v, idx, file, line), elem, v->elem_size);
}

ClackVec clack_vec_clone_raw(ClackVec v) {
    ClackVec r = clack_vec_with_cap(v.elem_size, v.len);
    if (v.len) memcpy(r.data, v.data, v.len * v.elem_size);
    r.len = v.len;
    return r;
}

/* ---- Sorting ----
 * Numbers are sorted by their bits: first into 2048 groups by the highest bits in which they differ, then each group, which now fits in
 * the cache, by the next 16 of them; what is left is almost in order and is put right by insertion. Where that would take long (many
 * numbers with the same high bits) the group is sorted by every byte that differs. Nothing here is slower than linear in the number of
 * bits. Strings go by their next eight bytes in the same way. */
typedef struct { uint64_t key; size_t at; } SortPair;
#define SORT_KEY_SELF(x) (x)
#define SORT_KEY_PAIR(x) ((x).key)
#define SORT_WITH(NAME, T, KEY) \
static bool NAME##_insertion(T *a, size_t n, size_t budget) { \
    for (size_t i = 1; i < n; i++) { \
        T x = a[i]; size_t j = i; \
        while (j && KEY(a[j - 1]) > KEY(x)) { a[j] = a[j - 1]; --j; } \
        a[j] = x; \
        if (i - j > budget) return false; \
        budget -= i - j; \
    } \
    return true; \
} \
static void NAME##_bytes(T *a, T *t, size_t n, unsigned from, unsigned to) { \
    for (unsigned shift = from; shift < to; shift += 8) { \
        size_t at[256] = {0}, sum = 0; \
        for (size_t i = 0; i < n; i++) ++at[(uint8_t)(KEY(a[i]) >> shift)]; \
        if (at[(uint8_t)(KEY(a[0]) >> shift)] == n) continue; \
        for (int i = 0; i < 256; i++) { size_t c = at[i]; at[i] = sum; sum += c; } \
        for (size_t i = 0; i < n; i++) t[at[(uint8_t)(KEY(a[i]) >> shift)]++] = a[i]; \
        memcpy(a, t, n * sizeof(T)); \
    } \
} \
static void NAME##_group(T *a, T *t, size_t n, unsigned bits) { \
    /* two passes in one: the counts of both bytes are taken together, and it ends where it began */ \
    unsigned low = bits > 16 ? bits - 16 : 0; \
    size_t lo[256] = {0}, hi[256] = {0}, x = 0, y = 0; \
    for (size_t i = 0; i < n; i++) { uint64_t k = KEY(a[i]) >> low; ++lo[(uint8_t)k]; ++hi[(uint8_t)(k >> 8)]; } \
    for (int i = 0; i < 256; i++) { size_t c = lo[i]; lo[i] = x; x += c; c = hi[i]; hi[i] = y; y += c; } \
    for (size_t i = 0; i < n; i++) t[lo[(uint8_t)(KEY(a[i]) >> low)]++] = a[i]; \
    for (size_t i = 0; i < n; i++) a[hi[(uint8_t)(KEY(t[i]) >> low >> 8)]++] = t[i]; \
    if (low && !NAME##_insertion(a, n, 4 * n)) NAME##_bytes(a, t, n, 0, bits); \
} \
static void NAME##_range(T *a, T *t, size_t n) { \
    if (n <= 48) { NAME##_insertion(a, n, SIZE_MAX); return; } \
    uint64_t first = KEY(a[0]), vary = 0, last = first; bool up = true; \
    for (size_t i = 1; i < n; i++) { uint64_t k = KEY(a[i]); vary |= k ^ first; up &= last <= k; last = k; } \
    if (up) return; \
    unsigned bits = 64 - (unsigned)__builtin_clzll(vary); \
    if (n <= 6144 || bits <= 16) { NAME##_group(a, t, n, bits); return; } \
    enum { GROUPS = 2048 }; \
    size_t *at = clack_calloc(GROUPS, sizeof *at), sum = 0; unsigned shift = bits - 11; \
    for (size_t i = 0; i < n; i++) ++at[(KEY(a[i]) >> shift) & (GROUPS - 1)]; \
    for (int i = 0; i < GROUPS; i++) { size_t c = at[i]; at[i] = sum; sum += c; } \
    for (size_t i = 0; i < n; i++) t[at[(KEY(a[i]) >> shift) & (GROUPS - 1)]++] = a[i]; \
    size_t start = 0; \
    for (int i = 0; i < GROUPS; i++) { \
        size_t len = at[i] - start; \
        if (len) { memcpy(a + start, t + start, len * sizeof(T)); if (len > 1) NAME##_range(a + start, t + start, len); } \
        start = at[i]; \
    } \
    free(at); \
}
SORT_WITH(sort_u32, uint32_t, SORT_KEY_SELF)
SORT_WITH(sort_u64, uint64_t, SORT_KEY_SELF)
SORT_WITH(sort_pair, SortPair, SORT_KEY_PAIR)

/* `kind`: 0 unsigned, 1 signed, 2 floating. The bits are turned into those of an unsigned number with the same order, and back. */
#define SORT_TURN(T, S, x, back) do { \
    for (size_t i = 0; i < n; i++) { \
        T b = (x)[i], top = (T)1 << (sizeof(T) * 8 - 1); \
        T neg = (T)-(T)((back) ? !(b & top) : (b & top) != 0); \
        (x)[i] = b ^ (kind == 1 ? top : (T)(neg | top)); \
    } \
} while (0)
#if defined(__SIZEOF_INT128__)
static int cmp_u128(const void *a, const void *b) { clack_u128 x = *(const clack_u128 *)a, y = *(const clack_u128 *)b; return (x > y) - (x < y); }
static int cmp_i128(const void *a, const void *b) { clack_i128 x = *(const clack_i128 *)a, y = *(const clack_i128 *)b; return (x > y) - (x < y); }
void clack_vec_sort_wide(ClackVec *v, bool with_sign) { if (v->len > 1) qsort(v->data, v->len, sizeof(clack_u128), with_sign ? cmp_i128 : cmp_u128); }
#endif
void clack_vec_sort_num(ClackVec *v, int kind) {
    size_t n = v->len, w = v->elem_size;
    if (n < 2) return;
    if (w == 8) {
        uint64_t *a = (uint64_t *)(void *)v->data;
        if (kind) SORT_TURN(uint64_t, int64_t, a, false);
        uint64_t *t = n > 48 ? clack_alloc(size_mul(n, 8)) : NULL;
        sort_u64_range(a, t, n); free(t);
        if (kind) SORT_TURN(uint64_t, int64_t, a, true);
        return;
    }
    uint32_t *a = w == 4 ? (uint32_t *)(void *)v->data : clack_alloc(size_mul(n, 4));
    uint32_t flip = w == 2 ? 0x8000u : 0x80u;
    if (w == 4) { if (kind) SORT_TURN(uint32_t, int32_t, a, false); }
    else for (size_t i = 0; i < n; i++) {
        uint32_t x = w == 1 ? v->data[i] : ((uint16_t *)(void *)v->data)[i];
        a[i] = kind ? x ^ flip : x;
    }
    uint32_t *t = n > 48 ? clack_alloc(size_mul(n, 4)) : NULL;
    sort_u32_range(a, t, n); free(t);
    if (w == 4) { if (kind) SORT_TURN(uint32_t, int32_t, a, true); return; }
    for (size_t i = 0; i < n; i++) {
        uint32_t x = kind ? a[i] ^ flip : a[i];
        if (w == 1) v->data[i] = (uint8_t)x; else ((uint16_t *)(void *)v->data)[i] = (uint16_t)x;
    }
    free(a);
}

static uint64_t string_key(const ClackString *s, size_t from) {
    uint64_t k = 0;
    if (s->len >= from + 8) memcpy(&k, s->data + from, 8);
    else if (s->len > from) memcpy(&k, s->data + from, s->len - from);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return k;
#else
    return __builtin_bswap64(k);
#endif
}
static int string_cmp_from(const ClackString *a, const ClackString *b, size_t from) {
    size_t x = a->len > from ? a->len - from : 0, y = b->len > from ? b->len - from : 0, n = x < y ? x : y;
    int c = n ? memcmp(a->data + from, b->data + from, n) : 0;
    return c ? c : (a->len > b->len) - (a->len < b->len);
}
/* The strings of p[0..n) are the same up to `from`. */
static void sort_strings(const ClackString *s, SortPair *p, SortPair *t, size_t n, size_t from) {
    while (n > 1) {
        if (n <= 12) {
            for (size_t i = 1; i < n; i++) {
                SortPair x = p[i]; size_t j = i;
                while (j && string_cmp_from(&s[p[j - 1].at], &s[x.at], from) > 0) { p[j] = p[j - 1]; --j; }
                p[j] = x;
            }
            return;
        }
        size_t longest = 0;
        for (size_t i = 0; i < n; i++) if (s[p[i].at].len > longest) longest = s[p[i].at].len;
        bool ended = longest <= from;  /* what is left differs only in how many zero bytes it ends with */
        for (size_t i = 0; i < n; i++) p[i].key = ended ? s[p[i].at].len : string_key(&s[p[i].at], from);
        sort_pair_range(p, t, n);
        if (ended) return;
        from += 8;
        if (p[0].key == p[n - 1].key) continue;
        /* The largest group goes last, in this same loop: that bounds the depth. */
        size_t big = 0, big_n = 0;
        for (size_t i = 0, j; i < n; i = j) {
            for (j = i + 1; j < n && p[j].key == p[i].key; j++) {}
            if (j - i > big_n) { big = i; big_n = j - i; }
        }
        for (size_t i = 0, j; i < n; i = j) {
            uint64_t key = p[i].key;
            for (j = i + 1; j < n && p[j].key == key; j++) {}
            if (i != big && j - i > 1) sort_strings(s, p + i, t + i, j - i, from);
        }
        p += big; t += big; n = big_n;
    }
}
void clack_vec_sort_str(ClackVec *v) {
    size_t n = v->len;
    ClackString *s = (ClackString *)(void *)v->data;
    bool up = true;
    for (size_t i = 1; i < n && up; i++) up = clack_str_cmp(s[i - 1], s[i]) <= 0;
    if (n < 2 || up) return;
    SortPair *p = clack_alloc(size_mul(size_mul(n, 2), sizeof *p));
    for (size_t i = 0; i < n; i++) p[i].at = i;
    sort_strings(s, p, p + n, n, 0);
    bool part = !v->cap;  /* of another list, which it stays in */
    ClackString *r = clack_alloc(size_mul(part ? n : v->cap, sizeof *r));
    for (size_t i = 0; i < n; i++) r[i] = s[p[i].at];
    free(p);
    if (part) { memcpy(s, r, n * sizeof *r); free(r); return; }
    free(v->data);
    v->data = (uint8_t *)r;
}
void clack_vec_reverse(ClackVec *v) {
    size_t w = v->elem_size;
    uint8_t x[64];
    for (size_t i = 0, j = v->len; i + 1 < j; i++) {
        uint8_t *a = v->data + i * w, *b = v->data + --j * w;
        for (size_t k = 0; k < w; k += sizeof x) {
            size_t part = w - k < sizeof x ? w - k : sizeof x;
            memcpy(x, a + k, part); memcpy(a + k, b + k, part); memcpy(b + k, x, part);
        }
    }
}
/* Moves what `from` holds to the end of `v`; `from` is empty after it. */
void clack_vec_append(ClackVec *v, ClackVec *from) {
    REQUIRE(v != from, "a vector cannot be appended to itself");
    if (from->len) {
        v->data = grow_array(v->data, &v->cap, size_add(v->len, from->len), v->elem_size);
        memcpy(v->data + v->len * v->elem_size, from->data, from->len * v->elem_size);
        v->len += from->len; from->len = 0;
    }
}

static void push_string(ClackVec *v, ClackString s) { clack_vec_push_raw(v, &s); }

static void drop_strings(ClackVec *v) {
    for (size_t i = 0; i < v->len; ++i) clack_str_drop(&((ClackString *)v->data)[i]);
    clack_vec_drop(v);
}

/* A bit for each of the n (at most 64) bytes from p that is `c`. */
static uint64_t bytes_like(const char *p, size_t n, char c) {
    char some[64];
    if (n < 64) { memset(some, 0, sizeof some); memcpy(some, p, n); p = some; }
    uint64_t is = 0;
#if defined(__ARM_NEON) && defined(__aarch64__) && !defined(__AARCH64EB__)
    const uint8x16_t like = vdupq_n_u8((uint8_t)c), bit = vreinterpretq_u8_u64(vdupq_n_u64(UINT64_C(0x8040201008040201)));
    const uint8_t *b = (const uint8_t *)p;
    uint8x16_t x = vandq_u8(vceqq_u8(vld1q_u8(b), like), bit), y = vandq_u8(vceqq_u8(vld1q_u8(b + 16), like), bit);
    uint8x16_t z = vandq_u8(vceqq_u8(vld1q_u8(b + 32), like), bit), w = vandq_u8(vceqq_u8(vld1q_u8(b + 48), like), bit);
    x = vpaddq_u8(vpaddq_u8(x, y), vpaddq_u8(z, w));
    is = vgetq_lane_u64(vreinterpretq_u64_u8(vpaddq_u8(x, x)), 0);
#elif defined(__SSE2__)
    const __m128i like = _mm_set1_epi8(c);
    for (int i = 0; i < 4; ++i)
        is |= (uint64_t)(uint32_t)_mm_movemask_epi8(_mm_cmpeq_epi8(_mm_loadu_si128((const __m128i *)(const void *)(p + 16 * i)), like)) << (16 * i);
#elif defined(__wasm_simd128__)
    const v128_t like = wasm_i8x16_splat((int8_t)c);
    for (int i = 0; i < 4; ++i) is |= (uint64_t)wasm_i8x16_bitmask(wasm_i8x16_eq(wasm_v128_load(p + 16 * i), like)) << (16 * i);
#else
    for (int i = 0; i < 64; ++i) is |= (uint64_t)(p[i] == c) << i;
#endif
    return n < 64 ? is & ((UINT64_C(1) << n) - 1) : is;
}
ClackCut clack_cut(ClackString s, ClackString by) {
    ClackCut c = {.at = s.data ? s.data : "", .by = by};
    c.end = c.at + s.len; c.block = c.at;
    if (by.len == 1 && s.len) c.found = bytes_like(c.block, s.len < 64 ? s.len : 64, by.data[0]);
    return c;
}
ClackCut clack_cut_lines(ClackString s) { ClackCut c = clack_cut(s, CLACK_STR("\n", 1)); c.lines = true; return c; }
bool clack_cut_further(ClackCut *c, ClackString *part) {
    if (c->over) return false;
    if (c->by.len == 1) {
        while (!c->found && c->end - c->block > 64) {
            c->block += 64;
            size_t left = (size_t)(c->end - c->block);
            c->found = bytes_like(c->block, left < 64 ? left : 64, c->by.data[0]);
        }
        if (c->found) {
#ifdef __GNUC__
            return clack_cut_next(c, part);
#else
            int k = 0; while (!(c->found >> k & 1)) ++k;
            const char *from = c->at, *to = c->block + k;
            c->found &= c->found - 1; c->at = to + 1;
            *part = CLACK_STR((char *)from, (size_t)(to - from) - (c->lines && to > from && to[-1] == '\r'));
            return true;
#endif
        }
    } else if (c->by.len) {
        size_t to = find_from(CLACK_STR((char *)c->at, (size_t)(c->end - c->at)), c->by, 0);
        if (to != SIZE_MAX) { *part = CLACK_STR((char *)c->at, to); c->at += to + c->by.len; return true; }
    } else if (c->block) { c->block = NULL; *part = CLACK_STR((char *)c->at, 0); return true; }  /* cut by nothing: each character, and nothing before and after them */
    else if (c->at < c->end) {
        uint32_t cp; size_t n = utf8_read(c->at, (size_t)(c->end - c->at), &cp);
        *part = CLACK_STR((char *)c->at, n ? n : 1); c->at += part->len; return true;
    }
    c->over = true;
    if (c->lines && c->at == c->end) return false;
    *part = CLACK_STR((char *)c->at, (size_t)(c->end - c->at));
    return true;
}
/* A list of the parts: each with bytes of its own, all in one block with the list (it is not to be changed then), or no bytes copied,
 * where what they are cut from outlives them. */
static ClackVec all_own(ClackCut c) {
    ClackVec v = clack_vec_new(sizeof(ClackString));
    for (ClackString part; clack_cut_next(&c, &part);) push_string(&v, part.len ? clack_str_from_len(part.data, part.len) : clack_str_new());
    return v;
}
static ClackVec all_parts(ClackCut c) {
#ifdef __GNUC__
    /* As many as the first 64 bytes make expect, and exactly as many where that is all of it. */
    size_t cuts = (size_t)__builtin_popcountll(c.found), len = (size_t)(c.end - c.at);
    ClackVec v = clack_vec_with_cap(sizeof(ClackString), len <= 64 ? cuts + 1 : len / 64 * cuts < 65536 ? len / 64 * cuts + 4 : 65536);
#else
    ClackVec v = clack_vec_new(sizeof(ClackString));
#endif
    for (ClackString part; clack_cut_next(&c, &part);) {
        if (v.len >= v.cap) clack_vec_grow(&v, sizeof part);
        ((ClackString *)(void *)v.data)[v.len++] = part;
    }
    return v;
}
static ClackVec all_packed(ClackString s, ClackCut c) {
    size_t parts = 0;
    ClackCut count = c;
    for (ClackString part; clack_cut_next(&count, &part);) ++parts;
    ClackVec v = clack_vec_new(sizeof(ClackString));
    if (!parts) return v;
    size_t head = size_mul(parts, sizeof(ClackString));
    v.data = clack_alloc(size_add(size_add(head, s.len), 1));
    v.cap = parts;
    char *text = (char *)v.data + head;
    if (s.len) memcpy(text, s.data, s.len);
    text[s.len] = 0;
    for (ClackString part; clack_cut_next(&c, &part);) {
        char *own = text + (part.data - s.data);
        own[part.len] = 0;  /* over the first byte of what cut it off */
        ((ClackString *)(void *)v.data)[v.len++] = (ClackString){own, part.len, 0};
    }
    return v;
}
ClackVec clack_str_split(ClackString s, ClackString delim) { return all_own(clack_cut(s, delim)); }
ClackVec clack_str_lines(ClackString s) { return all_own(clack_cut_lines(s)); }
ClackVec clack_str_split_parts(ClackString s, ClackString delim) { return all_parts(clack_cut(s, delim)); }
ClackVec clack_str_lines_parts(ClackString s) { return all_parts(clack_cut_lines(s)); }
ClackVec clack_str_split_packed(ClackString s, ClackString delim) { return delim.len && s.len ? all_packed(s, clack_cut(s, delim)) : clack_str_split(s, delim); }
ClackVec clack_str_lines_packed(ClackString s) { return all_packed(s, clack_cut_lines(s)); }

ClackString clack_str_join(ClackVec parts, ClackString sep) {
    REQUIRE(!parts.len || parts.elem_size == sizeof(ClackString), "expected vector of strings");
    if (!parts.len) return clack_str_new();
    const ClackString *part = (const ClackString *)(const void *)parts.data;
    size_t all = size_mul(sep.len, parts.len - 1);
    for (size_t i = 0; i < parts.len; ++i) all = size_add(all, part[i].len);
    if (!all) return clack_str_new();
    ClackString out = str_buffer(all);
    char *to = out.data;
    for (size_t i = 0; i < parts.len; ++i) {
        if (i && sep.len) { if (sep.len == 1) *to = *sep.data; else copy_short(to, sep.data, sep.len); to += sep.len; }
        if (part[i].len) { copy_short(to, part[i].data, part[i].len); to += part[i].len; }
    }
    *to = 0;
    out.len = all;
    return out;
}

ClackVec clack_str_to_bytes(ClackString s) {
    ClackVec v = clack_vec_with_cap(1, s.len);
    if (s.len) {
        memcpy(v.data, s.data, s.len);
        v.len = s.len;
    }
    return v;
}

/* ---- The hash of maps ----
 * Multiplies the words of the key with a secret that the system gives each run, as wyhash does and Go's maps do: who chooses the keys
 * does not know which of them meet, and a short key takes a few nanoseconds. Nothing depends on the order it gives: maps keep theirs. */
static uint64_t g_hash_key[4];
#ifdef CLACK_OS_WINDOWS
static volatile LONG g_hash_ready = 0;
#else
static atomic_int g_hash_ready = 0;  /* 1: a thread is making the seed */
#endif

static void hash_make_key(void) {
#ifdef CLACK_OS_WINDOWS
    if (InterlockedCompareExchange(&g_hash_ready, 0, 0) == 2) return;
    if (InterlockedCompareExchange(&g_hash_ready, 1, 0) != 0) {
        while (InterlockedCompareExchange(&g_hash_ready, 0, 0) != 2) Sleep(0);
        return;
    }
#else
    if (CLACK_LIKELY(atomic_load_explicit(&g_hash_ready, memory_order_acquire) == 2)) return;
    int none = 0;
    if (!atomic_compare_exchange_strong(&g_hash_ready, &none, 1)) {
        while (atomic_load_explicit(&g_hash_ready, memory_order_acquire) != 2) sched_yield();
        return;
    }
#endif
    uint64_t keys[4] = {0};
#if defined(__APPLE__)
    arc4random_buf(keys, sizeof keys);
#elif defined(__linux__)
    if (getrandom(keys, sizeof keys, 0) != (ssize_t)sizeof keys) {
        keys[0] = (uint64_t)(uintptr_t)&keys ^ (uint64_t)getpid();
        keys[1] = (uint64_t)time(NULL) * UINT64_C(0x9e3779b97f4a7c15);
    }
#elif defined(CLACK_OS_WINDOWS)
    if (BCryptGenRandom(NULL, (PUCHAR)keys, sizeof keys, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) clack_fatal("the system gives no random numbers");
#else
    keys[0] = (uint64_t)(uintptr_t)&keys ^ (uint64_t)time(NULL);
    keys[1] = keys[0] * UINT64_C(0x9e3779b97f4a7c15) ^ UINT64_C(0xbf58476d1ce4e5b9);
#endif
    for (int i = 0; i < 4; ++i) {  /* odd, so none is 0; what the system did not give is made of the others */
        if (!keys[i]) keys[i] = (keys[(i + 3) % 4] ^ (uint64_t)i) * UINT64_C(0xbf58476d1ce4e5b9) ^ keys[0] >> 29;
        g_hash_key[i] = keys[i] | 1;
    }
#ifdef CLACK_OS_WINDOWS
    InterlockedExchange(&g_hash_ready, 2);
#else
    atomic_store_explicit(&g_hash_ready, 2, memory_order_release);
#endif
}

/* Both halves of a 128-bit product, together. */
static inline uint64_t hash_mix(uint64_t a, uint64_t b) {
#ifdef __SIZEOF_INT128__
    unsigned __int128 r = (unsigned __int128)a * b;
    return (uint64_t)r ^ (uint64_t)(r >> 64);
#else
    uint64_t al = (uint32_t)a, ah = a >> 32, bl = (uint32_t)b, bh = b >> 32;
    uint64_t ll = al * bl, lh = al * bh, hl = ah * bl, mid = (ll >> 32) + (uint32_t)lh + (uint32_t)hl;
    return ((mid << 32) | (uint32_t)ll) ^ (ah * bh + (lh >> 32) + (hl >> 32) + (mid >> 32));
#endif
}
static inline uint64_t hash_8(const uint8_t *p) { uint64_t x; memcpy(&x, p, 8); return x; }
static inline uint64_t hash_4(const uint8_t *p) { uint32_t x; memcpy(&x, p, 4); return x; }
static inline void hash_begin(void) {
#ifdef CLACK_OS_WINDOWS
    if (CLACK_UNLIKELY(InterlockedCompareExchange(&g_hash_ready, 0, 0) != 2)) hash_make_key();
#else
    if (CLACK_UNLIKELY(atomic_load_explicit(&g_hash_ready, memory_order_acquire) != 2)) hash_make_key();
#endif
}
static inline uint64_t hash_end(uint64_t a, uint64_t b, uint64_t h, size_t n) { return hash_mix(g_hash_key[2] ^ n, hash_mix(a ^ g_hash_key[1], b ^ h) ^ g_hash_key[3]); }
static inline uint64_t hash_short(const uint8_t *p, size_t n) {  /* up to 16 bytes */
    uint64_t a = 0, b = 0;
    if (n >= 8) { a = hash_8(p); b = hash_8(p + n - 8); }
    else if (n >= 4) { a = hash_4(p); b = hash_4(p + n - 4); }
    else if (n) a = (uint64_t)p[0] << 16 | (uint64_t)p[n >> 1] << 8 | p[n - 1];
    return hash_end(a, b, g_hash_key[0], n);
}
uint64_t clack_hash_bytes(const void *at, size_t n) {
    const uint8_t *p = at;
    hash_begin();
    if (n <= 16) return hash_short(p, n);
    uint64_t h = g_hash_key[0];
    size_t left = n;
    if (left > 48) {
        uint64_t h1 = h, h2 = h;
        for (; left > 48; left -= 48, p += 48) {
            h = hash_mix(hash_8(p) ^ g_hash_key[1], hash_8(p + 8) ^ h);
            h1 = hash_mix(hash_8(p + 16) ^ g_hash_key[2], hash_8(p + 24) ^ h1);
            h2 = hash_mix(hash_8(p + 32) ^ g_hash_key[3], hash_8(p + 40) ^ h2);
        }
        h ^= h1 ^ h2;
    }
    for (; left > 16; left -= 16, p += 16) h = hash_mix(hash_8(p) ^ g_hash_key[1], hash_8(p + 8) ^ h);
    return hash_end(hash_8(p + left - 16), hash_8(p + left - 8), h, n);
}
uint64_t clack_hash_num(uint64_t n) { hash_begin(); return hash_mix(hash_mix(n ^ g_hash_key[1], g_hash_key[0]) ^ g_hash_key[3], g_hash_key[2]); }
/* Of a key: a map with an index has asked for the hash's own key before. */
static inline uint64_t map_hash(ClackString key) { return CLACK_LIKELY(key.len <= 16) ? hash_short((const uint8_t *)key.data, key.len) : clack_hash_bytes(key.data, key.len); }

/* An entry's key and value share one block, in the entry itself if there is room: adding one is one allocation or none. */
#define MAP_HASH_THRESHOLD 8u
/* ---- the index of a map ----
 * One look at a word tells for eight slots at once which may have the key and whether one is empty, where the search ends. After each
 * such word come the entries of its slots, 4 bytes for each, so that a key costs one look into the index and one into its entry, and a key
 * that is not there mostly only the first. The hash is keyed and good in every bit: a byte of it, and others for the place. */
#define SLOT_LOW UINT64_C(0x0101010101010101)
#define SLOT_HIGH UINT64_C(0x8080808080808080)
enum { SLOT_GONE = 1 };  /* its entry was removed, and a search goes on past it */
static inline uint64_t slot_tag(uint64_t hash) { uint64_t t = hash >> 56; return t < 2 ? t + 2 : t; }
static inline uint64_t slots_like(uint64_t word, uint64_t tag) { word ^= tag * SLOT_LOW; return (word - SLOT_LOW) & ~word & SLOT_HIGH; }  /* the lowest is right, those above may not be */
static inline size_t slot_first(uint64_t found) {
#if defined(__GNUC__)
    return (size_t)__builtin_ctzll(found) >> 3;
#else
    size_t n = 0; while (!(found & 0x80)) { found >>= 8; ++n; } return n;
#endif
}
static inline uint64_t *slot_tags(const ClackMap *m, size_t g) { return m->index + g; }
static inline uint32_t *slot_entry(const ClackMap *m, size_t slot) { return (uint32_t *)(void *)(m->index + m->index_cap / 8) + slot; }
static inline void slot_mark(ClackMap *m, size_t slot, uint64_t tag) {
    uint64_t *word = slot_tags(m, slot / 8); unsigned at = (unsigned)(slot % 8) * 8;
    *word = (*word & ~(UINT64_C(0xff) << at)) | tag << at;
}
/* Three of four slots may be in use: with more, too many searches go on into a second word. */
static inline size_t slots_most(size_t cap) { return cap / 4 * 3; }
/* An empty slot for a key that is not in the map. */
static inline size_t slot_free(const ClackMap *m, uint64_t hash) {
    size_t mask = m->index_cap / 8 - 1, g = (size_t)hash & mask;
    for (uint64_t none;; g = (g + 1) & mask) if ((none = slots_like(*slot_tags(m, g), 0))) return g * 8 + slot_first(none);
}
static inline void slot_take(ClackMap *m, size_t slot, uint64_t hash, size_t entry) { slot_mark(m, slot, slot_tag(hash)); *slot_entry(m, slot) = (uint32_t)entry; }

/* Where the key begins in the block, and whether the block is in the entry. */
static inline size_t map_head(const ClackMap *m) { return (m->val_size + 7) & ~(size_t)7; }
static inline bool map_here(const ClackMap *m, size_t key_len) { return m->val_size < 16 /* an i128 needs an address that `here` does not have */ && key_len < 24 && map_head(m) + key_len < 24; }
static inline void *map_val(const ClackMap *m, const ClackMapEntry *e) { return e->key.data - map_head(m); }
/* The entry comes to `to`, where none is, or none that counts. */
static inline void map_move(const ClackMap *m, ClackMapEntry *to, const ClackMapEntry *e) {
    *to = *e;
    if (e->key.data && map_here(m, e->key.len)) to->key.data = (char *)to->here + map_head(m);
}
static inline void map_entry_free(const ClackMap *m, ClackMapEntry *e) { if (e->key.data && !map_here(m, e->key.len)) free(map_val(m, e)); }
static inline uint64_t entry_hash(ClackMapEntry *e) { if (!e->key.cap) e->key.cap = (size_t)map_hash(e->key); return e->key.cap; }

/* Close the gaps that removed entries left, and make an index for `room` entries. */
static void map_rebuild(ClackMap *m, size_t room) {
    if (m->used != m->len) {
        size_t kept = 0;
        for (size_t i = 0; i < m->used; ++i) {
            ClackMapEntry *e = clack_map_entry(m, i);
            if (!e->key.data) continue;
            if (i != kept) map_move(m, clack_map_entry(m, kept), e);
            ++kept;
        }
        m->used = kept;
    }
    free(m->index);
    m->index = NULL;
    m->index_cap = 0;
    if (room <= MAP_HASH_THRESHOLD) return;
    hash_begin();
    REQUIRE(room < UINT32_MAX / 2, "map too large");
    size_t cap = 32;
    while (slots_most(cap) <= room) cap *= 2;
    m->index = clack_calloc(cap, 5);
    m->index_cap = cap; m->gone = 0;
    /* The places are all over the index: asked for some keys ahead, they are there when their turn comes. */
    enum { AHEAD = 16 };
    uint64_t next[AHEAD]; size_t mask = cap / 8 - 1;
    for (size_t i = 0; i < m->used + AHEAD; ++i) {
        if (i >= AHEAD && i - AHEAD < m->used) { uint64_t hash = next[i % AHEAD]; slot_take(m, slot_free(m, hash), hash, i - AHEAD); }
        if (i < m->used) { uint64_t hash = next[i % AHEAD] = entry_hash(clack_map_entry(m, i)); __builtin_prefetch(slot_tags(m, (size_t)hash & mask), 1); }
    }
}
/* The place after the last entry. */
static ClackMapEntry *map_next(ClackMap *m) {
    if (m->used == m->cap) {
        if (!m->cap) m->few = clack_alloc(CLACK_MAP_FEW * sizeof(ClackMapEntry));
        else {
            if (m->cap == CLACK_MAP_FEW) m->more = clack_calloc(32, sizeof *m->more);
            unsigned part = 60 - (unsigned)__builtin_clzll(m->cap);
            m->more[part] = clack_alloc(size_mul(m->cap, sizeof(ClackMapEntry)));
        }
        m->cap = m->cap ? m->cap * 2 : CLACK_MAP_FEW;
    }
    return clack_map_entry(m, m->used++);
}

ClackMap clack_map_new(size_t val_size) {
    ClackMap m = {.val_size = val_size};
    return m;
}

#define MAP_NONE SIZE_MAX
/* The slot of the entry with this key, or MAP_NONE; `none`: then this is an empty one for it. */
static inline __attribute__((always_inline)) size_t map_find(const ClackMap *m, const char *key, size_t len, uint64_t hash, size_t *none, bool brief) {
    size_t mask = m->index_cap / 8 - 1, g = (size_t)hash & mask;
    uint64_t tag = slot_tag(hash);
    if (!none) __builtin_prefetch(slot_entry(m, g * 8));
    for (;; g = (g + 1) & mask) {
        uint64_t word = *slot_tags(m, g);
        for (uint64_t may = slots_like(word, tag); may; may &= may - 1) {
            size_t slot = g * 8 + slot_first(may);
            const ClackString *own = &clack_map_entry(m, *slot_entry(m, slot))->key;
            if (len == own->len && (brief ? same_short(key, own->data, len) : !memcmp(key, own->data, len))) return slot;
        }
        uint64_t empty = slots_like(word, 0);
        if (empty) { if (none) *none = g * 8 + slot_first(empty); return MAP_NONE; }
    }
}
static __attribute__((noinline)) size_t map_find_long(const ClackMap *m, const char *key, size_t len, uint64_t hash, size_t *none) { return map_find(m, key, len, hash, none, false); }
static inline size_t map_slot(const ClackMap *m, ClackString key, uint64_t hash, size_t *none) {
    return CLACK_LIKELY(key.len <= 16) ? map_find(m, key.data, key.len, hash, none, true) : map_find_long(m, key.data, key.len, hash, none);
}
static inline __attribute__((always_inline)) ClackMapEntry *map_find_entry(const ClackMap *m, const char *key, size_t len, uint64_t hash, bool brief) {
    size_t mask = m->index_cap / 8 - 1, g = (size_t)hash & mask;
    uint64_t tag = slot_tag(hash);
    __builtin_prefetch(slot_entry(m, g * 8));
    for (;; g = (g + 1) & mask) {
        uint64_t word = *slot_tags(m, g);
        for (uint64_t may = slots_like(word, tag); may; may &= may - 1) {
            size_t slot = g * 8 + slot_first(may);
            ClackMapEntry *e = clack_map_entry(m, *slot_entry(m, slot));
            if (len == e->key.len && (brief ? same_short(key, e->key.data, len) : !memcmp(key, e->key.data, len))) return e;
        }
        if (slots_like(word, 0)) return NULL;
    }
}
static __attribute__((noinline)) ClackMapEntry *map_find_entry_long(const ClackMap *m, const char *key, size_t len, uint64_t hash) { return map_find_entry(m, key, len, hash, false); }
/* A value is mostly 8 bytes. */
static inline void map_val_put(const ClackMap *m, void *to, const void *val) {
    if (CLACK_LIKELY(m->val_size == 8)) { uint64_t v; memcpy(&v, val, 8); memcpy(to, &v, 8); }
    else if (m->val_size) memmove(to, val, m->val_size);
}
static inline ClackMapEntry *map_lookup(const ClackMap *m, ClackString key) {
    if (!m->index) {
        for (size_t i = 0; i < m->used; ++i) {
            ClackMapEntry *e = clack_map_entry(m, i);
            if (e->key.len == key.len && e->key.data && clack_str_eq(key, e->key)) return e;
        }
        return NULL;
    }
    uint64_t h = map_hash(key);
    return CLACK_LIKELY(key.len <= 16) ? map_find_entry(m, key.data, key.len, h, true) : map_find_entry_long(m, key.data, key.len, h);
}
static inline size_t map_index(const ClackMap *m, ClackString key) {
    if (!m->index) {
        for (size_t i = 0; i < m->used; ++i)
            if (clack_map_entry(m, i)->key.len == key.len && clack_map_entry(m, i)->key.data && clack_str_eq(key, clack_map_entry(m, i)->key)) return i;
        return MAP_NONE;
    }
    size_t slot = map_slot(m, key, map_hash(key), NULL);
    return slot == MAP_NONE ? MAP_NONE : *slot_entry(m, slot);
}

/* Value, key and the zero after it, in one block. */
static inline void map_block(const ClackMap *m, char *to, ClackString key, const void *val) {
    char *at = to + map_head(m);
    map_val_put(m, to, val);
    copy_short(at, key.data, key.len);
    at[key.len] = 0;
}
/* `slot`: an empty one for the key, or MAP_NONE where it was not looked for. */
static inline void *map_add(ClackMap *m, ClackString key, const void *val, uint64_t hash, size_t slot) {
    size_t head = map_head(m), len = key.len;
    bool here = map_here(m, len);
    uint64_t made[3];
    char *block = NULL;
    if (!here) {
        block = clack_alloc(size_add(size_add(head, len), 1));
        map_block(m, block, key, val);
        m->apart = true;
        key.data = block + head;
    }
    /* Too many slots are not empty: make the index again, larger if they are really in use. */
    if (CLACK_UNLIKELY(m->index ? m->len + m->gone >= slots_most(m->index_cap) : m->used >= MAP_HASH_THRESHOLD)) {
        if (here && m->used != m->len) {  /* entries will move, and key and value may be in one */
            map_block(m, (char *)made, key, val);
            key.data = (char *)made + head; val = made;
        }
        map_rebuild(m, size_add(m->len, m->len / 2 + 1));
        if (m->index && !hash) hash = map_hash(key);
        slot = MAP_NONE;
    }
    size_t entry = m->used;
    ClackMapEntry *e = map_next(m);
    if (here) { block = (char *)e->here; map_block(m, block, key, val); }
    e->key = (ClackString){block + head, len, (size_t)hash};
    ++m->len;
    if (CLACK_UNLIKELY(m->sorted) && !m->dirty && entry && clack_str_cmp(clack_map_entry(m, entry - 1)->key, e->key) > 0) m->dirty = true;
    if (m->index) slot_take(m, slot == MAP_NONE ? slot_free(m, hash) : slot, hash, entry);
    return block;
}
void clack_map_set_raw(ClackMap *m, ClackString key, const void *val) {
    uint64_t hash = 0;
    size_t i = MAP_NONE, none = MAP_NONE;
    if (m->index) {
        hash = map_hash(key);
        size_t slot = map_slot(m, key, hash, &none);
        if (slot != MAP_NONE) i = *slot_entry(m, slot);
    } else i = map_index(m, key);
    if (i != MAP_NONE) {
        map_val_put(m, map_val(m, clack_map_entry(m, i)), val);
        return;
    }
    map_add(m, key, val, hash, none);
}
void *clack_map_add_raw(ClackMap *m, ClackString key, const void *val) { return map_add(m, key, val, m->index ? map_hash(key) : 0, MAP_NONE); }

void *clack_map_get_raw(ClackMap *m, ClackString key) {
    ClackMapEntry *hit = map_lookup(m, key);
    return hit ? map_val(m, hit) : NULL;
}

bool clack_map_contains(ClackMap *m, ClackString key) { return map_lookup(m, key) != NULL; }

bool clack_map_remove(ClackMap *m, ClackString key) {
    size_t i;
    if (m->index) {
        size_t slot = map_slot(m, key, map_hash(key), NULL);
        if (slot == MAP_NONE) return false;
        i = *slot_entry(m, slot);
        bool ends = slots_like(*slot_tags(m, slot / 8), 0) != 0;  /* every search that came here ended here */
        slot_mark(m, slot, ends ? 0 : SLOT_GONE);
        m->gone += !ends;
    } else if ((i = map_index(m, key)) == MAP_NONE) return false;
    map_entry_free(m, clack_map_entry(m, i));
    clack_map_entry(m, i)->key = (ClackString){NULL, 0, 0};
    --m->len;
    while (m->used && !clack_map_entry(m, m->used - 1)->key.data) --m->used;
    if (m->used > 32 && m->used > m->len * 2) map_rebuild(m, m->len * 2);
    return true;
}

ClackVec clack_map_keys(ClackMap *m) {
    ClackVec v = clack_vec_with_cap(sizeof(ClackString), m->len);
    for (size_t i = 0; i < m->used; ++i) if (clack_map_entry(m, i)->key.data) push_string(&v, clack_str_clone(clack_map_entry(m, i)->key));
    if (m->sorted && m->dirty && v.len > 1) clack_vec_sort_str(&v);
    return v;
}

static void map_parts_free(ClackMap *m) {
    free(m->few);
    for (int i = 0; m->more && i < 32; ++i) free(m->more[i]);
    free(m->more);
    m->few = NULL; m->more = NULL; m->cap = 0;
}
void clack_map_drop(ClackMap *m) {
    if (!m) return;
    if (m->apart) for (size_t i = 0; i < m->used; ++i) map_entry_free(m, clack_map_entry(m, i));
    map_parts_free(m);
    free(m->index);
    m->index = NULL;
    m->len = m->cap = m->index_cap = m->used = 0;
    m->dirty = m->apart = false;
}

/* JSON nodes own their children. Keys and string arguments are borrowed and
 * cloned; insertion transfers ownership of the child node. */
#define JSON_MAX_DEPTH 256u
/* Two bytes per value; memcpy avoids aliasing and alignment assumptions. */
#define HEX_ROW(h) h,'0', h,'1', h,'2', h,'3', h,'4', h,'5', h,'6', h,'7', \
                   h,'8', h,'9', h,'a', h,'b', h,'c', h,'d', h,'e', h,'f'
static const char HEX2[512] = {
    HEX_ROW('0'), HEX_ROW('1'), HEX_ROW('2'), HEX_ROW('3'),
    HEX_ROW('4'), HEX_ROW('5'), HEX_ROW('6'), HEX_ROW('7'),
    HEX_ROW('8'), HEX_ROW('9'), HEX_ROW('a'), HEX_ROW('b'),
    HEX_ROW('c'), HEX_ROW('d'), HEX_ROW('e'), HEX_ROW('f')
};
#undef HEX_ROW

static int hex_digit(char c) {
    if (digit(c)) return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* A value is 16 bytes. What parse makes lies in one arena: the values of a list or an object stand side by side in one block (`flat`), the
 * texts apart from them. A value never moves, for a program may hold one while it changes what is around it: the first change makes a
 * list or an object `spread`, with pointers to the values where they are. A value made one by one is a block of its own (`alone`), and so
 * are its text (`loose`) and its pointers. Before the values or pointers stands a JsonBlock; what has none is empty and in no arena.
 * What is `plain` lies in an arena and can be written as it is.
 *
 * A copy of a large part is a view: a handle with an arena of its own, whose block is still that of the original. What a view hands out is
 * its own, one level at a time (json_fill), for a program may change what it is handed; texts and names stay where they are, so a view keeps
 * the arenas it shows (`of`). Only an arena that nothing has changed is shown (`changed`), so all its blocks are flat; before its first
 * change all views get blocks of their own, and a view does before its own (json_changes). Two threads may have a view and its original:
 * the block of another arena is looked at only under the lock of the `top` arena, and a block is put in place in one step. */
#define JSON_SLAB_SIZE 4096u
#define JSON_MOST_SLAB_SIZE ((size_t)1 << 20)
#ifndef JSON_NAMES
  #define JSON_NAMES ((uint32_t)1 << 24)  /* as many as `name` of a value can tell apart; objects with others are `spread` from the start */
#endif
typedef struct JsonSlab { struct JsonSlab *next; } JsonSlab;
typedef struct { const char *text; uint64_t plain : 1, len : 63; } JsonKey;   /* plain: can be written as it is */
typedef struct { ClackJsonArena *arena; size_t cap; } JsonBlock;
struct ClackJsonArena {
    unsigned char *cursor;
    char *text;              /* where the next text goes; behind `room` more bytes are JSON_LOOSE_END that nothing uses */
    size_t room;
    size_t left, next;       /* `next`: the size of the slab after this one */
    size_t size;             /* of all slabs */
    JsonSlab *extra;
    JsonKey *names;          /* of the values in flat objects, each with the number of its name: many have the same ones */
    uint32_t named, names_room;
    bool mixed;              /* something in it is alone, and is to be freed on its own */
    bool changed;            /* or not all flat: copies are no views */
    bool listed, watched;    /* a view that may have blocks of others; some view has blocks of this one */
    JsonBlock none;          /* of the lists and objects in it that are empty */
    ClackJsonArena *of, *top;            /* what it is a view of, and where that ends; itself if it is none */
    ClackJsonArena *before, *after;      /* the views that are `listed`, from top->after on */
    unsigned depth;
    size_t shown;            /* the size `top` had when nothing had changed it */
    int refs;                /* its handle, and the views that are `of` it */
    int reading;             /* of `top`: how many read blocks of others; -1: one fills in blocks */
};
typedef struct { JsonKey key; ClackJson *val; } JsonPair;

/* Before an arena is room for its handle, the value that holds all others in it. */
static ClackJsonArena *json_arena_new(size_t size) {
    unsigned char *data = clack_alloc(size);
    ClackJsonArena *a = (ClackJsonArena *)(void *)(data + sizeof(ClackJson));
    size_t used = sizeof(ClackJson) + sizeof *a;
    *a = (ClackJsonArena){.cursor = data + used, .left = size - used, .next = size * 4, .size = size, .none = {a, 0}, .top = a, .refs = 1};
    return a;
}
static inline ClackJson *json_handle(ClackJsonArena *a) { return (ClackJson *)(void *)a - 1; }
static ClackJson *json_root(ClackJsonArena *a, ClackJson of) {
    ClackJson *v = json_handle(a);
    *v = of; v->alone = v->root = 1;
    return v;
}
static __attribute__((noinline)) void json_arena_extend(ClackJsonArena *a, size_t need) {
    size_t bytes = size_add(sizeof(JsonSlab) + 8, need);
    if (bytes < a->next) bytes = a->next;
    if (a->next < JSON_MOST_SLAB_SIZE) a->next *= 2;
    bytes &= ~(size_t)7;
    unsigned char *data = clack_alloc(bytes);
    JsonSlab *slab = (JsonSlab *)(void *)data;
    slab->next = a->extra; a->extra = slab;
    a->size += bytes;
    a->cursor = data + sizeof *slab;
    a->left = bytes - sizeof *slab;
}
static inline void *json_alloc(ClackJsonArena *a, size_t n) {
    if (CLACK_UNLIKELY(n > a->left)) json_arena_extend(a, n);
    void *p = a->cursor;
    a->cursor += n; a->left -= n;
    return p;
}
/* Texts lie one after the other in blocks of their own. A copy may write JSON_LOOSE_END bytes more than it needs, and reading a text may go as
 * far past it: a short one is then moved in one step, whatever its length. */
enum { JSON_LOOSE_END = 16 };
static __attribute__((noinline)) void json_text_extend(ClackJsonArena *a, size_t need) {
    size_t n = a->size / 16;
    n = n < 256 ? 256 : n > 65536 ? 65536 : n & ~(size_t)7;
    if (n < need) n = size_add(need, 7) & ~(size_t)7;
    a->text = json_alloc(a, n + JSON_LOOSE_END);
    a->room = n;
}
/* Room for a text and the 0 after it. */
static inline char *json_room_for_text(ClackJsonArena *a, size_t len) {
    size_t n = size_add(len, 1);
    if (CLACK_UNLIKELY(n > a->room)) json_text_extend(a, n);
    char *at = a->text;
    a->text += n; a->room -= n;
    return at;
}
static inline const char *json_copy(ClackJsonArena *a, const char *s, size_t len) {
    char *data = json_room_for_text(a, len);
    copy_short(data, s, len);
    data[len] = 0;
    return data;
}
/* A name that is `plain` has the quote before it, too: both are written in one step. */
static inline const char *json_copy_name(ClackJsonArena *a, const char *s, size_t len) {
    char *data = json_room_for_text(a, size_add(len, 1));
    *data = '"'; copy_short(data + 1, s, len); data[len + 1] = 0;
    return data + 1;
}
static inline uint32_t json_key_new(ClackJsonArena *a, JsonKey is) {
    if (a->named == a->names_room) { a->names_room = a->names_room ? a->names_room * 2 : 32; a->names = clack_realloc(a->names, a->names_room * sizeof is); }
    REQUIRE(a->named != JSON_NAMES, "too many names in JSON");  /* those that call it have looked */
    a->names[a->named] = is; return a->named++;
}
/* The same, where 16 bytes can be read at s. */
static inline const char *json_copy_open(ClackJsonArena *a, const char *s, size_t len) {
    char *data = json_room_for_text(a, len);
    memcpy(data, s, 16);
    if (CLACK_UNLIKELY(len > 16)) memcpy(data + 16, s + 16, len - 16);
    data[len] = 0;
    return data;
}
static void json_arena_free(ClackJsonArena *a) {
    while (a && __atomic_fetch_sub(&a->refs, 1, __ATOMIC_ACQ_REL) == 1) {
        ClackJsonArena *of = a->of;
        for (JsonSlab *slab = a->extra, *next; slab; slab = next) { next = slab->next; free(slab); }
        if (!of) free(a->names);
        free(json_handle(a));
        a = of;
    }
}

static inline bool json_holds(const ClackJson *v) { return v->kind == CLACK_JSON_ARRAY || v->kind == CLACK_JSON_OBJECT; }
static inline JsonBlock *json_block(const ClackJson *v) { return (JsonBlock *)v->u.block - 1; }
static inline ClackJsonArena *json_arena(const ClackJson *v) { return v->u.block ? json_block(v)->arena : NULL; }
static inline size_t json_cap(const ClackJson *v) { return v->u.block ? json_block(v)->cap : 0; }
static inline ClackString json_text(const ClackJson *v) { return (ClackString){(char *)(uintptr_t)v->u.text, v->len, 0}; }
static inline size_t json_width(const ClackJson *v) { return v->flat ? sizeof(ClackJson) : v->kind == CLACK_JSON_ARRAY ? sizeof(ClackJson *) : sizeof(JsonPair); }
static inline const JsonKey *json_key(const ClackJson *v, size_t i) { return v->flat ? &json_arena(v)->names[((ClackJson *)v->u.block)[i].name] : &((JsonPair *)v->u.block)[i].key; }
static inline ClackString json_key_text(const JsonKey *k) { return (ClackString){(char *)(uintptr_t)k->text, k->len, 0}; }
static inline ClackJson *json_child(const ClackJson *v, size_t i) {
    if (v->flat) return (ClackJson *)v->u.block + i;
    return v->kind == CLACK_JSON_ARRAY ? ((ClackJson **)v->u.block)[i] : ((JsonPair *)v->u.block)[i].val;
}
ClackString clack_json_text(const ClackJson *v) { return v && v->kind == CLACK_JSON_STR ? json_text(v) : (ClackString){NULL, 0, 0}; }

/* ---- views ---- */
static inline void json_wait(void) {
#ifdef CLACK_OS_WINDOWS
    SwitchToThread();
#else
    sched_yield();
#endif
}
static void json_lock(ClackJsonArena *top) {
    for (int none = 0; !__atomic_compare_exchange_n(&top->reading, &none, -1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED); none = 0) json_wait();
}
static void json_unlock(ClackJsonArena *top) { __atomic_store_n(&top->reading, 0, __ATOMIC_RELEASE); }
/* The arena that what is handed out of v belongs to. NULL: v was made one by one. */
static inline ClackJsonArena *json_owner(const ClackJson *v) { return v->root ? (ClackJsonArena *)(uintptr_t)(const void *)(v + 1) : json_holds(v) ? json_arena(v) : NULL; }
/* While all below v is read: some of it may be in blocks of others. One thread may be in here several times, and nobody waits in json_lock
 * with a lock in hand. */
static ClackJsonArena *json_enter_view(const ClackJson *v) {
    ClackJsonArena *a = json_owner(v);
    if (!a || !a->of || !__atomic_load_n(&a->listed, __ATOMIC_ACQUIRE)) return NULL;
    for (int n = 0; !__atomic_compare_exchange_n(&a->top->reading, &n, n + 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);) if (n < 0) { json_wait(); n = 0; }
    return a->top;
}
/* Set by the first view: a program that makes none has no code for them. */
static ClackJsonArena *(*json_enters)(const ClackJson *);
static inline ClackJsonArena *json_enter(const ClackJson *v) {
    ClackJsonArena *(*enters)(const ClackJson *) = __atomic_load_n(&json_enters, __ATOMIC_ACQUIRE);
    return CLACK_UNLIKELY(enters != NULL) ? enters(v) : NULL;
}
static inline void json_leave(ClackJsonArena *top) { if (top) __atomic_fetch_sub(&top->reading, 1, __ATOMIC_RELEASE); }
/* Gives v, which belongs to the view a, a block of its own. What is in it may still have those of others. */
static void json_fill(ClackJsonArena *a, ClackJson *v) {
    const JsonBlock *was = json_block(v);
    if (was->arena == a) return;
    size_t cap = was->cap, index = v->kind == CLACK_JSON_OBJECT && cap >= 16 ? cap * 2 * sizeof(uint32_t) : 0, room = cap * sizeof *v;
    JsonBlock *b = json_alloc(a, sizeof *b + room + index);
    ClackJson *to = (ClackJson *)(void *)(b + 1);
    *b = (JsonBlock){a, cap};
    memcpy(to, was + 1, v->len * sizeof *v);
    if (index) memcpy((char *)to + room, (const char *)(was + 1) + room, index);
    for (size_t i = 0; i < v->len; ++i) if (json_holds(to + i) && !to[i].len) to[i].u.block = &a->none + 1;
    __atomic_store_n(&v->u.block, (void *)to, __ATOMIC_RELEASE);
}
static __attribute__((noinline)) void json_fill_alone(ClackJsonArena *a, ClackJson *v) { json_lock(a->top); json_fill(a, v); json_unlock(a->top); }
static inline void json_ready(ClackJsonArena *a, const ClackJson *v) {
    const JsonBlock *b = __atomic_load_n(&v->u.block, __ATOMIC_ACQUIRE);
    if (CLACK_UNLIKELY(b[-1].arena != a)) json_fill_alone(a, (ClackJson *)(uintptr_t)v);
}
static inline void json_look(const ClackJson *v) { if (v->root) json_ready(json_owner(v), v); }
/* The i-th value, for the program: it may change it, or ask for what is in it. */
static inline ClackJson *json_hand(const ClackJson *v, size_t i) {
    ClackJson *one = json_child(v, i);
    if (!one->alone && json_holds(one)) json_ready(json_arena(v), one);
    return one;
}
static void json_fill_all(ClackJsonArena *a, ClackJson *v) {  /* at most JSON_MAX_DEPTH deep */
    if (!json_holds(v) || !v->len) return;
    json_fill(a, v);
    for (size_t i = 0; i < v->len; ++i) json_fill_all(a, json_child(v, i));
}
static void json_unlist(ClackJsonArena *a) {
    a->before->after = a->after;
    if (a->after) a->after->before = a->before;
    __atomic_store_n(&a->listed, false, __ATOMIC_RELEASE);
}
/* Before v changes, in any way. */
static __attribute__((noinline)) void json_part(ClackJsonArena *a) {
    json_lock(a->top);
    if (a->listed) { json_fill_all(a, json_handle(a)); json_unlist(a); }
    if (__atomic_load_n(&a->watched, __ATOMIC_RELAXED)) for (ClackJsonArena *view; (view = a->top->after);) { json_fill_all(view, json_handle(view)); json_unlist(view); }
    json_unlock(a->top);
}
static inline void json_changes(const ClackJson *v) {
    ClackJsonArena *a = json_owner(v);
    if (!a || a->changed) return;
    if (a->of || __atomic_load_n(&a->watched, __ATOMIC_RELAXED)) json_part(a);
    a->changed = true;
}
ClackString clack_json_key(const ClackJson *v, size_t i) { json_look(v); return json_key_text(json_key(v, i)); }
ClackJson *clack_json_at(const ClackJson *v, size_t i) { json_look(v); return json_hand(v, i); }

static ClackJson *json_new(ClackJson of) {
    ClackJson *v = clack_alloc(sizeof *v);
    *v = of; v->alone = 1;
    return v;
}
ClackJson *clack_json_null(void) { return json_new((ClackJson){.kind = CLACK_JSON_NULL}); }
ClackJson *clack_json_array(void) { return json_new((ClackJson){.kind = CLACK_JSON_ARRAY}); }
ClackJson *clack_json_object(void) { return json_new((ClackJson){.kind = CLACK_JSON_OBJECT}); }
ClackJson *clack_json_bool(bool b) { return json_new((ClackJson){.kind = CLACK_JSON_BOOL, .u.b = b}); }
ClackJson *clack_json_int(int64_t i) { return json_new((ClackJson){.kind = CLACK_JSON_INT, .u.i = i}); }
ClackJson *clack_json_float(double f) { return json_new((ClackJson){.kind = CLACK_JSON_FLOAT, .u.f = f}); }
static char *json_own(const char *s, size_t n) {
    char *own = clack_alloc(size_add(n, 1));
    if (n) memcpy(own, s, n);
    own[n] = 0;
    return own;
}
#define JSON_LONGEST UINT32_MAX
ClackJson *clack_json_str(ClackString s) {
    REQUIRE(s.len <= JSON_LONGEST, "text too long for JSON");
    return json_new((ClackJson){.kind = CLACK_JSON_STR, .loose = 1, .len = s.len, .u.text = json_own(s.data, s.len)});
}

/* Behind the keys of an object with room for 16 or more is an index: twice as many places, each with the number of a pair,
 * counted from 1, or 0. */
#define JSON_INDEXED 16
static inline uint32_t *json_index(const ClackJson *v) { size_t cap = json_cap(v); return cap < JSON_INDEXED ? NULL : (uint32_t *)(void *)((char *)v->u.block + cap * json_width(v)); }
/* The place of the pair with this key, or the free one where it would go. */
static uint32_t *json_place(const ClackJson *v, ClackString key) {
    uint32_t *index = json_index(v);
    hash_begin();
    size_t mask = json_cap(v) * 2 - 1, at = (size_t)map_hash(key) & mask;
    while (index[at] && !clack_str_eq(key, json_key_text(json_key(v, index[at] - 1)))) at = (at + 1) & mask;
    return index + at;
}
static void json_reindex(const ClackJson *v) {
    uint32_t *index = json_index(v);
    if (!index) return;
    memset(index, 0, json_cap(v) * 2 * sizeof *index);
    for (size_t i = 0; i < v->len; ++i) *json_place(v, json_key_text(json_key(v, i))) = (uint32_t)(i + 1);
}
/* The number of the pair with this key, counted from 1, or 0. */
static size_t json_find(const ClackJson *v, ClackString key) {
    if (!v || v->kind != CLACK_JSON_OBJECT || !v->len) return 0;
    if (json_index(v)) return *json_place(v, key);
    for (size_t i = 0; i < v->len; ++i) if (clack_str_eq(key, json_key_text(json_key(v, i)))) return i + 1;
    return 0;
}

/* What a block has room for that is to hold n: an index needs a power of two. */
static size_t json_fit(const ClackJson *v, size_t n) {
    if (v->kind == CLACK_JSON_ARRAY || n < JSON_INDEXED) return n;
    REQUIRE(n < UINT32_MAX / 8, "JSON object too large");
    size_t cap = JSON_INDEXED;
    while (cap < n) cap *= 2;
    return cap;
}
/* A block for `cap` values, or pointers to them. */
static size_t json_block_size(const ClackJson *v, size_t cap) {
    size_t extra = v->kind == CLACK_JSON_OBJECT && cap >= JSON_INDEXED ? 2 * sizeof(uint32_t) : 0;
    return size_add(sizeof(JsonBlock), size_mul(cap, json_width(v) + extra));
}
static void json_block_new(ClackJsonArena *a, ClackJson *v, size_t n, bool flat) {
    v->flat = flat;
    size_t cap = json_fit(v, n);
    JsonBlock *b = json_alloc(a, json_block_size(v, cap));
    *b = (JsonBlock){a, cap};
    v->u.block = b + 1;
}
/* Ready for a change, with room for one more if there is `one` to come. The buffers before this one stay in the slab: all of them together
 * are no larger than this one. */
static void json_spread(ClackJson *v, bool one) {
    size_t cap = json_cap(v);
    if (!v->flat && !(one && v->len == cap)) return;
    ClackJson was = *v;
    ClackJsonArena *a = json_arena(v);
    if (one && v->len == cap) cap = json_fit(v, cap ? size_mul(cap, 2) : 4);
    v->flat = 0;
    size_t bytes = json_block_size(v, cap);
    JsonBlock *b = a ? json_alloc(a, bytes) : clack_realloc(v->u.block ? json_block(v) : NULL, bytes);
    *b = (JsonBlock){a, cap};
    v->u.block = b + 1;
    if (a && !was.flat) { if (v->len) memcpy(b + 1, was.u.block, v->len * json_width(v)); }
    else if (a) for (size_t i = 0; i < v->len; ++i) {
        if (v->kind == CLACK_JSON_ARRAY) ((ClackJson **)v->u.block)[i] = json_child(&was, i);
        else ((JsonPair *)v->u.block)[i] = (JsonPair){*json_key(&was, i), json_child(&was, i)};
    }
    if (v->kind == CLACK_JSON_OBJECT) json_reindex(v);
}
/* What goes into v from now on is freed with it. */
static ClackJson *json_taken(ClackJson *v, ClackJson *item) {
    if (!item) item = clack_json_null();
    if (json_arena(v)) json_arena(v)->mixed = true;
    return item;
}
void clack_json_array_push(ClackJson *arr, ClackJson *item) {
    REQUIRE(arr && arr->kind == CLACK_JSON_ARRAY && arr != item, "invalid JSON array insertion");
    REQUIRE(arr->len < JSON_LONGEST, "JSON array too long");
    json_changes(arr);
    json_spread(arr, true);
    ((ClackJson **)arr->u.block)[arr->len] = json_taken(arr, item);
    ++arr->len;
}
void clack_json_array_set(ClackJson *arr, size_t idx, ClackJson *item) {
    REQUIRE(arr && arr->kind == CLACK_JSON_ARRAY && arr != item, "invalid JSON array assignment");
    REQUIRE(idx < arr->len, "JSON array index out of bounds");
    json_changes(arr);
    ClackJson *old = json_child(arr, idx);
    if (old == item) return;
    json_spread(arr, false);
    ((ClackJson **)arr->u.block)[idx] = json_taken(arr, item);
    clack_json_free(old);
}
void clack_json_object_set(ClackJson *obj, ClackString key, ClackJson *val) {
    REQUIRE(obj && obj->kind == CLACK_JSON_OBJECT && obj != val, "invalid JSON object insertion");
    json_changes(obj);
    size_t at = json_find(obj, key);
    if (at) {
        ClackJson *old = json_child(obj, at - 1);
        if (old == val) return;
        json_spread(obj, false);
        ((JsonPair *)obj->u.block)[at - 1].val = json_taken(obj, val);
        clack_json_free(old);
        return;
    }
    json_spread(obj, true);
    ClackJsonArena *a = json_arena(obj);
    JsonKey own = {a ? json_copy(a, key.data, key.len) : json_own(key.data, key.len), 0, key.len};
    if (json_index(obj)) *json_place(obj, key) = (uint32_t)(obj->len + 1);
    ((JsonPair *)obj->u.block)[obj->len] = (JsonPair){own, json_taken(obj, val)};
    ++obj->len;
}
ClackJson *clack_json_object_get(ClackJson *obj, ClackString key) {
    if (!obj) return NULL;
    json_look(obj);
    size_t at = json_find(obj, key);
    return at ? json_hand(obj, at - 1) : NULL;
}
bool clack_json_object_has(ClackJson *obj, ClackString key) { if (obj) json_look(obj); return json_find(obj, key) != 0; }
bool clack_json_object_remove(ClackJson *obj, ClackString key) {
    if (!clack_json_object_has(obj, key)) return false;
    json_changes(obj);
    size_t at = json_find(obj, key);
    json_spread(obj, false);
    JsonPair *p = (JsonPair *)obj->u.block + (at - 1), was = *p;
    --obj->len;
    memmove(p, p + 1, (obj->len - (at - 1)) * sizeof *p);
    json_reindex(obj);
    if (!json_arena(obj)) free((void *)(uintptr_t)was.key.text);
    clack_json_free(was.val);
    return true;
}
ClackVec clack_json_keys(const ClackJson *v) {
    ClackVec keys = clack_vec_new(sizeof(ClackString));
    if (v) json_look(v);
    for (size_t i = 0; v && v->kind == CLACK_JSON_OBJECT && i < v->len; ++i) {
        ClackString key = json_key_text(json_key(v, i)); key = clack_str_from_len(key.data, key.len);
        clack_vec_push_raw(&keys, &key);
    }
    return keys;
}
size_t clack_json_len(ClackJson *v) { return v && v->kind >= CLACK_JSON_STR ? v->len : 0; }
ClackJson *clack_json_array_get(ClackJson *arr, size_t idx) {
    return arr && arr->kind == CLACK_JSON_ARRAY && idx < arr->len ? clack_json_at(arr, idx) : NULL;
}

/* What is alone below v, which lies in an arena. Recurses only within one parsed (depth-bounded) arena: what is alone is queued, so that
 * it takes no stack however deep such trees are in each other. */
static void json_collect(const ClackJson *v, ClackVec *stack) {
    if (!json_holds(v)) return;
    for (size_t i = 0; i < v->len; ++i) {
        ClackJson *child = json_child(v, i);
        if (child->alone) clack_vec_push_raw(stack, &child);
        else json_collect(child, stack);
    }
}
void clack_json_free(ClackJson *v) {
    ClackVec stack = clack_vec_new(sizeof v);
    while (v) {
        bool alone = v->alone && !v->root;
        if (v->kind == CLACK_JSON_STR) { if (v->loose) free((void *)(uintptr_t)v->u.text); }
        else if (json_holds(v) && (v->root || v->u.block)) {
            ClackJsonArena *a = json_owner(v);
            if (a) {
                if (a->mixed) json_collect(v, &stack);
                if (v->root) {  /* a value taken out of an arena leaves its place there */
                    if (a->of && __atomic_load_n(&a->listed, __ATOMIC_ACQUIRE)) { json_lock(a->top); if (a->listed) json_unlist(a); json_unlock(a->top); }
                    json_arena_free(a);
                }
            } else {
                for (size_t i = 0; i < v->len; ++i) {
                    ClackJson *child = json_child(v, i);
                    if (v->kind == CLACK_JSON_OBJECT) free((void *)(uintptr_t)json_key(v, i)->text);
                    clack_vec_push_raw(&stack, &child);
                }
                free(json_block(v));
            }
        }
        if (alone) free(v);
        if (!clack_vec_pop_raw(&stack, &v)) break;
    }
    if (stack.data) clack_vec_drop(&stack);
}

typedef struct { ClackJsonArena *arena; const JsonKey *from[64]; uint32_t to[64]; } JsonClone;  /* names it had lately, and what they are in the copy */
static void json_clone_to(JsonClone *c, const ClackJson *v, ClackJson *out, uint32_t name, unsigned depth) {
    ClackJsonArena *a = c->arena;
    REQUIRE(depth <= JSON_MAX_DEPTH, "JSON nesting too deep");
    *out = *v; out->name = name;
    out->alone = out->loose = out->root = out->flat = 0;
    if (v->kind == CLACK_JSON_STR) out->u.text = json_copy(a, v->u.text, v->len);
    if (!json_holds(v)) return;
    if (!v->len) { out->u.block = &a->none + 1; return; }
    ClackJsonArena *top = v->root ? json_enter(v) : NULL;
    size_t n = v->len;
    bool object = v->kind == CLACK_JSON_OBJECT, wide = object && (n > JSON_NAMES || a->named > JSON_NAMES - n);
    ClackJson *to = wide ? json_alloc(a, size_mul(n, sizeof *v)) : NULL;
    a->changed |= wide;
    json_block_new(a, out, n, !wide);
    if (!wide) to = out->u.block;
    for (size_t i = 0; i < n; ++i) {  /* all names first: what is in the values has names, too */
        to[i] = (ClackJson){0};
        if (!object) continue;
        const JsonKey *k = json_key(v, i);
        size_t slot = ((uintptr_t)k >> 3) % 64;
        if (wide) { ((JsonPair *)out->u.block)[i] = (JsonPair){{json_copy_name(a, k->text, k->len), k->plain, k->len}, to + i}; continue; }
        if (c->from[slot] != k) { c->from[slot] = k; c->to[slot] = json_key_new(a, (JsonKey){json_copy_name(a, k->text, k->len), k->plain, k->len}); }
        to[i].name = c->to[slot];
    }
    for (size_t i = 0; i < n; ++i) json_clone_to(c, json_child(v, i), to + i, to[i].name, depth + 1);
    if (object) json_reindex(out);
    json_leave(top);
}
static ClackJson *json_clone_leaf(const ClackJson *v) {
    if (v->kind == CLACK_JSON_STR) return clack_json_str(json_text(v));  /* not `plain`: what is, ends in room to spare */
    return json_new((ClackJson){.kind = v->kind, .u = json_holds(v) ? (ClackJsonData){0} : v->u});
}
/* A small part is copied and does not keep alive what is around it: what it takes up is at most a sixteenth of what a view would hold. */
static bool json_within(const ClackJson *v, size_t *values, size_t *bytes) {
    for (size_t i = 0; i < v->len; ++i) {
        const ClackJson *one = json_child(v, i);
        if (!*values || (one->kind == CLACK_JSON_STR && one->len > *bytes)) return false;
        --*values;
        if (one->kind == CLACK_JSON_STR) *bytes -= one->len;
        else if (json_holds(one) && !json_within(one, values, bytes)) return false;
    }
    return true;
}
static bool json_small(const ClackJsonArena *a, const ClackJson *v) {
    size_t all = a->of ? a->shown : a->size, values = 32 + all / 4096, bytes = all < 8192 ? 512 : all / 16;
    return json_within(v, &values, &bytes);
}
enum { JSON_MAX_VIEWS = 32 };  /* of each other */
static ClackJson *json_view(ClackJsonArena *a, const ClackJson *v, ClackJsonArena *mine) {
    ClackJsonArena *top = a->top;
    __atomic_store_n(&json_enters, json_enter_view, __ATOMIC_RELEASE);
    json_lock(top);  /* until then v may have got a block of its own */
    ClackJsonArena *of = json_block(v)->arena;
    __atomic_fetch_add(&of->refs, 1, __ATOMIC_RELAXED);
    __atomic_store_n(&of->watched, true, __ATOMIC_RELAXED);
    mine->of = of; mine->top = top; mine->depth = of->depth + 1; mine->names = top->names; mine->shown = a->of ? a->shown : a->size;
    mine->before = top; mine->after = top->after; mine->listed = true;
    if (top->after) top->after->before = mine;
    top->after = mine;
    ClackJson *out = json_root(mine, (ClackJson){.kind = v->kind, .flat = 1, .len = v->len, .u.block = v->u.block});
    json_unlock(top);
    return out;
}
ClackJson *clack_json_clone(const ClackJson *v) {
    if (!v) return NULL;
    if (!json_holds(v) || !v->len) return json_clone_leaf(v);
    ClackJsonArena *a = json_owner(v), *top = json_enter(v);
    bool view = a && !a->changed && a->depth < JSON_MAX_VIEWS && !json_small(a, v);
    if (view) { json_leave(top); return json_view(a, v, json_arena_new(512)); }
    ClackJson out;
    JsonClone c = {.arena = json_arena_new(v->len < 8 ? 512 : JSON_SLAB_SIZE)};
    json_clone_to(&c, v, &out, 0, 0);
    json_leave(top);
    return json_root(c.arena, out);
}

static bool json_nodes_equal(const ClackJson *a, const ClackJson *b, unsigned depth) {
    if (a == b) return true;
    if (!a || !b) return false;
    REQUIRE(depth <= JSON_MAX_DEPTH, "JSON nesting too deep");
    if (a->kind != b->kind) {
        if (a->kind == CLACK_JSON_FLOAT) { const ClackJson *t = a; a = b; b = t; }
        if (a->kind != CLACK_JSON_INT || b->kind != CLACK_JSON_FLOAT) return false;
        double f = b->u.f;
        const double limit = 9223372036854775808.0;
        return f >= -limit && f < limit && (int64_t)f == a->u.i && f == (double)a->u.i;
    }
    switch ((ClackJsonKind)a->kind) {
    case CLACK_JSON_NULL: return true;
    case CLACK_JSON_BOOL: return a->u.b == b->u.b;
    case CLACK_JSON_INT: return a->u.i == b->u.i;
    case CLACK_JSON_FLOAT: return a->u.f == b->u.f;
    case CLACK_JSON_STR: return clack_str_eq(json_text(a), json_text(b));
    case CLACK_JSON_ARRAY:
    case CLACK_JSON_OBJECT:
        if (a->len != b->len) return false;
        if (!a->len) return true;
        ClackJsonArena *in = !depth || a->root ? json_enter(a) : NULL, *other = !depth || b->root ? json_enter(b) : NULL;
        bool same = a->u.block == b->u.block;
        for (size_t i = 0; !same && i < a->len; ++i) {
            size_t at = a->kind == CLACK_JSON_ARRAY ? i + 1 : json_find(b, json_key_text(json_key(a, i)));
            if (!at || !json_nodes_equal(json_child(a, i), json_child(b, at - 1), depth + 1)) break;
            same = i + 1 == a->len;
        }
        json_leave(other); json_leave(in);
        return same;
    }
    return false;
}

bool clack_json_eq(const ClackJson *a, const ClackJson *b) { return json_nodes_equal(a, b, 0); }

/* RFC 8259 recursive descent, bounded to keep the C stack small. The values of a list or an object that is not over yet are on `stack`. */
typedef struct {
    const char *s;
    size_t n, pos;
    const char *error;
    ClackJsonArena *arena;
    char *stack;
    size_t top, room;
    uint64_t word[64];  /* of `seen`: their first 8 bytes */
    uint32_t seen[64];   /* 1 + the number of keys that were read lately: the same ones come again and again, and one text serves for all */
    JsonKey *wide;      /* names of values on the stack that got no number: once one has none, no later one has */
    size_t wide_n, wide_room;
    size_t evicted;     /* names that gave their place to another: one of them may come again and is not noticed */
    uint8_t after[64], last;  /* and mostly in the same order: which one came after each, and the last one */
} JsonParser;

static bool json_error(JsonParser *p, const char *msg) { p->error = msg; return false; }

static inline char json_peek(const JsonParser *p) { return p->pos < p->n ? p->s[p->pos] : 0; }
static inline bool json_take(JsonParser *p, char c) {
    if (json_peek(p) != c) return false;
    ++p->pos;
    return true;
}


static int json_hex4(JsonParser *p) {
    int value = 0;
    for (int i = 0; i < 4; ++i) {
        int d = hex_digit(json_peek(p));
        if (d < 0) return -1;
        ++p->pos;
        value = 16 * value + d;
    }
    return value;
}

/* Escapes only contract. Find the closing quote to bound the decoded
 * storage, then decode directly into that allocation without growing it. */
static bool json_escaped(JsonParser *p, size_t start, JsonKey *out) {
    size_t end = p->pos;
    while (end < p->n && p->s[end] != '"') {
        if (p->s[end++] == '\\' && end < p->n) ++end;
    }
    size_t cap = end - start;
    ClackString s = {json_room_for_text(p->arena, cap), p->pos - start, 0};
    if (s.len) memcpy(s.data, p->s + start, s.len);
    const char *error = "unterminated string";
    while (p->pos < end) {
        if (!json_take(p, '\\')) {
            unsigned char c = (unsigned char)p->s[p->pos];
            if (c < 32) { error = "unescaped control character"; goto fail; }
            uint32_t cp;
            size_t n = c < 128 ? 1 : utf8_read(p->s + p->pos, end - p->pos, &cp);
            if (!n) { error = "invalid UTF-8 in string"; goto fail; }
            memcpy(s.data + s.len, p->s + p->pos, n);
            s.len += n;
            p->pos += n;
            continue;
        }
        if (p->pos == end) { error = "incomplete escape"; goto fail; }
        char c = p->s[p->pos++];
        switch (c) {
        case '"': case '\\': case '/': s.data[s.len++] = c; break;
        case 'b': s.data[s.len++] = '\b'; break;
        case 'f': s.data[s.len++] = '\f'; break;
        case 'n': s.data[s.len++] = '\n'; break;
        case 'r': s.data[s.len++] = '\r'; break;
        case 't': s.data[s.len++] = '\t'; break;
        case 'u': {
            int cp = json_hex4(p);
            if (cp < 0) { error = "invalid Unicode escape"; goto fail; }
            if (cp >= 0xd800 && cp <= 0xdbff) {
                int low = json_take(p, '\\') && json_take(p, 'u') ? json_hex4(p) : -1;
                if (low < 0xdc00 || low > 0xdfff) { error = "expected low surrogate"; goto fail; }
                cp = 0x10000 + (cp - 0xd800) * 1024 + low - 0xdc00;
            } else if (cp >= 0xdc00 && cp <= 0xdfff) {
                error = "unexpected low surrogate";
                goto fail;
            }
            s.len += utf8_write(s.data + s.len, (uint32_t)cp);
            break;
        }
        default: error = "invalid string escape"; goto fail;
        }
    }
    if (json_take(p, '"')) {
        s.data[s.len] = 0;
        *out = (JsonKey){s.data, 0, s.len};
        return true;
    }
fail:
    json_error(p, error);
    return false;
}

static inline uint64_t json_first(uint64_t word, size_t n) {  /* the first n of its 8 bytes, n < 8 */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    return word & ((UINT64_C(1) << 8 * n) - 1);
#else
    char b[8] = {0}; memcpy(b, &word, n); memcpy(&word, b, 8); return word;
#endif
}
/* The first of the 8 bytes that ends a text, or needs a closer look: a quote, a backslash, below a space, or not ASCII. 8: none does. */
static inline size_t json_clear(const char *s) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    const uint64_t one = UINT64_C(0x0101010101010101);
    uint64_t w;
    memcpy(&w, s, 8);
    uint64_t found = ((w - one * 32) | ((w ^ one * '"') - one) | ((w ^ one * '\\') - one) | w) & one * 128;  /* one that is found wrongly is after a right one */
    return found ? (size_t)__builtin_ctzll(found) / 8 : 8;
#else
    size_t i = 0;
    while (i < 8 && (unsigned char)s[i] >= 32 && (unsigned char)s[i] < 128 && s[i] != '"' && s[i] != '\\') ++i;
    return i;
#endif
}
/* These go through the input with `at` and give back where they stopped, or NULL: p->pos and p->error then say what is wrong. */
static const char *json_bad(JsonParser *p, const char *at, const char *msg) { p->pos = (size_t)(at - p->s); p->error = msg; return NULL; }
static __attribute__((noinline)) const char *json_skip_some(const char *at, const char *end) {
    while (at < end && (*at == ' ' || *at == '\n' || *at == '\r' || *at == '\t')) ++at;
    return at;
}
static inline const char *json_skip(const char *at, const char *end) { return at < end && (unsigned char)*at <= ' ' ? json_skip_some(at, end) : at; }
/* A text, still where it is in what is read if it can stay as it is: *copied is false then. */
static inline const char *json_scan(JsonParser *p, const char *at, JsonKey *out, bool *copied) {
    const char *end = p->s + p->n;
    *copied = false;
    if (at == end || *at != '"') return json_bad(p, at, "expected quoted string");
    const char *start = ++at;
    for (;;) {
        while (end - at >= 8) { size_t k = json_clear(at); at += k; if (k < 8) break; }
        if (at == end) return json_bad(p, at, "unterminated string");
        unsigned char c = (unsigned char)*at;
        if (c == '"') {
            *out = (JsonKey){start, 1, (size_t)(at - start)};
            return at + 1;
        }
        if (c == '\\') {
            p->pos = (size_t)(at - p->s); *copied = true;
            return json_escaped(p, (size_t)(start - p->s), out) ? p->s + p->pos : NULL;
        }
        if (c < 32) return json_bad(p, at, "unescaped control character");
        if (c < 128) ++at;
        else {
            uint32_t cp;
            size_t n = utf8_read(at, (size_t)(end - at), &cp);
            if (!n) return json_bad(p, at, "invalid UTF-8 in string");
            at += n;
        }
    }
}
static __attribute__((noinline)) void json_name_wide(JsonParser *p, JsonKey one) {
    if (!p->wide_room) memset(p->seen, 0, sizeof p->seen);  /* those have a number */
    if (p->wide_n == p->wide_room) p->wide = clack_realloc(p->wide, size_mul(p->wide_room = p->wide_room ? size_mul(p->wide_room, 2) : 64, sizeof one));
    p->wide[p->wide_n++] = one;
}
/* Sets the bit of the name in *names; *twice where it was set: then two may be the same. */
static inline const char *json_name(JsonParser *p, const char *at, uint32_t *out, uint64_t *names, bool *twice) {
    size_t next = p->after[p->last], left = p->n - (size_t)(at - p->s);
    uint32_t had = p->seen[next];
    const JsonKey *names_of = p->arena->names, *same = had ? &names_of[had - 1] : NULL;
    if (same && left > 10 && left - 2 > same->len && *at == '"' && at[same->len + 1] == '"') {
        uint64_t is;
        memcpy(&is, at + 1, 8); if (same->len < 8) is = json_first(is, same->len);
        if (is == p->word[next] && (same->len <= 8 || same_short(same->text, at + 1, same->len))) {
            *out = had - 1; p->last = (uint8_t)next;
            *twice |= *names >> next & 1; *names |= UINT64_C(1) << next;
            return at + same->len + 2;
        }
    }
    JsonKey one;
    bool copied;
    at = json_scan(p, at, &one, &copied);
    if (!at) return NULL;
    if (CLACK_UNLIKELY(copied || p->arena->named == JSON_NAMES)) {
        *twice = true;
        if (!copied) one.text = json_copy_name(p->arena, one.text, one.len);
        if (p->arena->named == JSON_NAMES) json_name_wide(p, one); else *out = json_key_new(p->arena, one);
        return at;
    }
    uint64_t word = 0;  /* the first 8 bytes */
    if (p->n - (size_t)(one.text - p->s) >= 8) { memcpy(&word, one.text, 8); if (one.len < 8) word = json_first(word, one.len); }
    else memcpy(&word, one.text, one.len);
    size_t slot = (size_t)((word ^ one.len) * UINT64_C(0x9E3779B97F4A7C15) >> 58);
    for (int tries = 0; p->seen[slot] && (p->word[slot] != word || names_of[p->seen[slot] - 1].len != one.len || (one.len > 8 && !same_short(names_of[p->seen[slot] - 1].text, one.text, one.len))); ++tries) {
        if (tries == 4) { p->seen[slot] = 0; ++p->evicted; break; }  /* there are many: this one takes the place of another */
        slot = (slot + 1) % 64;
    }
    if (!p->seen[slot]) {
        one.text = json_copy_name(p->arena, one.text, one.len);
        p->seen[slot] = 1 + json_key_new(p->arena, one); p->word[slot] = word;
    }
    *out = p->seen[slot] - 1;
    p->after[p->last] = (uint8_t)slot; p->last = (uint8_t)slot;
    *twice |= *names >> slot & 1;
    *names |= UINT64_C(1) << slot;
    return at;
}

static const char *json_number(JsonParser *p, const char *at, uint32_t name, ClackJson *v) {
    const char *end = p->s + p->n;
    bool minus = *at == '-';
    at += minus;
    const char *first = at;
    uint64_t m = 0;  /* all digits without the point; wrong where there are more than 19 */
    if (at < end && *at == '0') {
        if (++at < end && digit(*at)) return json_bad(p, at, "leading zero in number");
    } else {
        if (at == end || !digit(*at)) return json_bad(p, at, "expected digit");
        do m = m * 10 + (unsigned)(*at - '0'); while (++at < end && digit(*at));
    }
    size_t n = (size_t)(at - first);
    int64_t power = 0;
    if (at == end || (*at != '.' && *at != 'e' && *at != 'E')) {
        if (n <= 19 && m <= (uint64_t)INT64_MAX + minus) {
            *v = (ClackJson){.name = name, .kind = CLACK_JSON_INT, .u.i = m > INT64_MAX ? INT64_MIN : minus ? -(int64_t)m : (int64_t)m};
            return at;
        }
    }
    if (at < end && *at == '.') {
        const char *from = ++at;
        if (at == end || !digit(*at)) return json_bad(p, at, "expected fractional digits");
        do m = m * 10 + (unsigned)(*at - '0'); while (++at < end && digit(*at));
        n += (size_t)(at - from); power = from - at;
    }
    if (at < end && (*at == 'e' || *at == 'E')) {
        bool less = ++at < end && *at == '-';
        if (at < end && (*at == '-' || *at == '+')) ++at;
        if (at == end || !digit(*at)) return json_bad(p, at, "expected exponent digits");
        int64_t e = 0;
        do if (e < 100000) e = e * 10 + (*at - '0'); while (++at < end && digit(*at));
        power += less ? -e : e;
    }
    double f;
    if (CLACK_UNLIKELY(n > 19)) decimal_slow(first, at, &f, NULL); else f = decimal_f64_near(m, power);
    if (!isfinite(f)) return json_bad(p, at, "number outside representable range");
    if (minus) f = -f;
    *v = (ClackJson){.name = name, .kind = CLACK_JSON_FLOAT, .u.f = f};
    return at;
}

static inline void json_put_on_stack(JsonParser *p, ClackJson one) {
    if (CLACK_UNLIKELY(p->room - p->top < sizeof one)) p->stack = clack_realloc(p->stack, p->room = p->room ? size_mul(p->room, 2) : 1024);
    *(ClackJson *)(void *)(p->stack + p->top) = one;
    p->top += sizeof one;
}
/* A list or an object is over: its values go from the stack, from `from` on, to where they stay. */
static inline void json_close(JsonParser *p, ClackJson *v, size_t from) {
    size_t bytes = p->top - from;
    JsonBlock *b = json_alloc(p->arena, sizeof *b + bytes);
    *b = (JsonBlock){p->arena, bytes / sizeof *v};
    v->u.block = b + 1; v->len = (uint32_t)(bytes / sizeof *v);
    char *to = (char *)(b + 1); const char *at = p->stack + from;
    if (bytes > 256) memcpy(to, at, bytes); else for (size_t i = 0; i < bytes; i += 16) memcpy(to + i, at + i, 16);
    p->top = from;
}
/* The same for an object with an index, or with names that may be the same or that have no number: those are in `wide`, from `names` on. */
static __attribute__((noinline)) void json_close_object(JsonParser *p, ClackJson *v, size_t from, size_t names) {
    ClackJsonArena *a = p->arena;
    size_t n = (p->top - from) / sizeof *v, wide = p->wide_n - names;
    const ClackJson *at = (const ClackJson *)(const void *)(p->stack + from);
    p->top = from; p->wide_n = names;
    ClackJson *values = wide ? json_alloc(a, size_mul(n, sizeof *v)) : NULL;
    a->changed |= wide != 0;
    json_block_new(a, v, n, !wide);
    if (json_index(v)) memset(json_index(v), 0, json_cap(v) * 2 * sizeof(uint32_t));
    for (size_t i = 0; i < n; ++i, ++at) {
        JsonKey name = i < n - wide ? a->names[at->name] : p->wide[names + i - (n - wide)];
        ClackString key = json_key_text(&name);
        size_t was = json_find(v, key);
        if (was) {  /* the last of two with one name counts */
            ClackJson *old = json_child(v, was - 1); uint32_t number = old->name;
            *old = *at; old->name = number; continue;
        }
        if (json_index(v)) *json_place(v, key) = v->len + 1;
        if (wide) { values[i] = *at; ((JsonPair *)v->u.block)[v->len] = (JsonPair){name, &values[i]}; }
        else ((ClackJson *)v->u.block)[v->len] = *at;
        ++v->len;
    }
}

static const char *json_holder(JsonParser *p, const char *at, unsigned depth, uint32_t name, ClackJson *v);
/* White space before it is over. It is a part of json_holder, which is called only for what holds others. */
static inline __attribute__((always_inline)) const char *json_value(JsonParser *p, const char *at, unsigned depth, uint32_t name, ClackJson *v) {
    const char *end = p->s + p->n;
    char c = at < end ? *at : 0;
    if (c == '"') {
        JsonKey t;
        bool copied;
        at = json_scan(p, at, &t, &copied);
        if (!at) return NULL;
        if (CLACK_UNLIKELY(t.len > JSON_LONGEST)) return json_bad(p, at, "text longer than 4 GB");
        if (!copied) t.text = end - t.text >= 16 ? json_copy_open(p->arena, t.text, t.len) : json_copy(p->arena, t.text, t.len);
        *v = (ClackJson){.name = name, .kind = CLACK_JSON_STR, .plain = t.plain, .len = t.len, .u.text = t.text};
        return at;
    }
    if (digit(c)) {  /* most numbers are short and whole */
        int64_t n = c - '0';
        const char *to = at + 1;
        while (end - to > 1 && to - at < 18 && digit(*to)) n = n * 10 + (*to++ - '0');
        if (to < end && (*to == ',' || *to == '}' || *to == ']') && (c != '0' || to - at == 1)) { *v = (ClackJson){.name = name, .kind = CLACK_JSON_INT, .u.i = n}; return to; }
        return json_number(p, at, name, v);
    }
    if (c == '{' || c == '[') return json_holder(p, at, depth, name, v);
    if (c == '-') return json_number(p, at, name, v);
    if (c != 'n' && c != 't' && c != 'f') return json_bad(p, at, "expected JSON value");
    uint32_t word = 0;
    size_t n = c == 'f' ? 5 : 4;
    if ((size_t)(end - at) >= n) memcpy(&word, at + n - 4, 4);
    if (memcmp(&word, c == 'n' ? "null" : c == 't' ? "true" : "alse", 4)) return json_bad(p, at, "invalid literal");
    *v = c == 'n' ? (ClackJson){.name = name, .kind = CLACK_JSON_NULL} : (ClackJson){.name = name, .kind = CLACK_JSON_BOOL, .u.b = c == 't'};
    return at + n;
}
/* A list or an object. */
static __attribute__((noinline)) const char *json_holder(JsonParser *p, const char *at, unsigned depth, uint32_t name, ClackJson *v) {
    if (depth >= JSON_MAX_DEPTH) return json_bad(p, at, "nesting limit exceeded");
    const char *end = p->s + p->n;
    bool object = *at == '{';
    char close = object ? '}' : ']';
    size_t from = p->top, wide = p->wide_n, evicted = p->evicted;
    uint64_t names = 0;
    bool twice = false;
    *v = (ClackJson){.name = name, .kind = object ? CLACK_JSON_OBJECT : CLACK_JSON_ARRAY, .flat = 1};
    at = json_skip(at + 1, end);
    if (at < end && *at == close) ++at;
    else for (;;) {
        ClackJson one;
        uint32_t called = 0;
        if (object) {
            at = json_name(p, at, &called, &names, &twice);
            if (!at) return NULL;
            if (CLACK_UNLIKELY(at == end || *at != ':')) {
                at = json_skip(at, end);
                if (at == end || *at != ':') return json_bad(p, at, "expected ':' after object key");
            }
            at = json_skip(at + 1, end);
        }
        at = json_value(p, at, depth + 1, called, &one);
        if (!at) return NULL;
        json_put_on_stack(p, one);
        if (at == end || *at != ',') {
            at = json_skip(at, end);
            if (at < end && *at == close) { ++at; break; }
            if (at == end || *at != ',') return json_bad(p, at, "expected comma or closing delimiter");
        }
        at = json_skip(at + 1, end);
        if (at < end && *at == close) return json_bad(p, at, "trailing comma");
    }
    size_t bytes = p->top - from;
    if (!bytes) v->u.block = &p->arena->none + 1;
    else if (object && (twice || evicted != p->evicted || wide != p->wide_n || bytes >= JSON_INDEXED * sizeof *v)) json_close_object(p, v, from, wide);
    else if (CLACK_UNLIKELY(bytes / sizeof *v > JSON_LONGEST)) return json_bad(p, at, "too many values in an array");
    else json_close(p, v, from);
    return at;
}

ClackJson *clack_json_parse(ClackString input, ClackString *err_out) {
    JsonParser p = {0};
    p.s = input.data; p.n = input.len; p.arena = json_arena_new(JSON_SLAB_SIZE);
    ClackJson v, *r = NULL;
    const char *end = p.s + p.n, *at = json_value(&p, json_skip(p.s, end), 0, 0, &v);
    if (at && (at = json_skip(at, end)) != end) at = json_bad(&p, at, "trailing data");
    bool ok = at != NULL;
    free(p.stack); free(p.wide);
    if (ok && json_holds(&v) && v.len) return json_root(p.arena, v);
    if (ok) r = json_clone_leaf(&v);  /* it is all there is: no arena for it */
    json_arena_free(p.arena);
    if (!ok && err_out) *err_out = clack_str_fmt("JSON error at byte %zu: %s", p.pos, p.error);
    return r;
}

/* RFC 8785 orders unescaped keys by UTF-16 code units. In scalar order
 * this moves all supplementary characters just before U+E000. */
static uint32_t key_rank(ClackString key, size_t *i) {
    uint32_t cp;
    size_t n = utf8_read(key.data + *i, key.len - *i, &cp);
    if (!n) return 0x110000u + (unsigned char)key.data[(*i)++];
    *i += n;
    if (cp >= 0x10000) return cp - 0x2800;
    return cp >= 0xe000 ? cp + 0x100000 : cp;
}

typedef struct { const JsonKey *key; const ClackJson *val; } JsonShown;
static inline int json_key_order(const JsonShown *left, const JsonShown *right) {
    ClackString a = json_key_text(left->key), b = json_key_text(right->key);
    size_t n = a.len < b.len ? a.len : b.len;
    if (!n) return (a.len > b.len) - (a.len < b.len);
    unsigned char first = (unsigned char)a.data[0], other = (unsigned char)b.data[0];
    if (first != other && (first | other) < 128) return (int)first - other;
    /* For ASCII prefixes byte order and UTF-16 order coincide. */
    size_t i = 0;
    while (i < n && ((unsigned char)a.data[i] | (unsigned char)b.data[i]) < 128) ++i;
    if (i) {
        int cmp = memcmp(a.data, b.data, i);
        if (cmp) return cmp;
    }
    size_t j = i;
    while (i < a.len && j < b.len) {
        unsigned x = (unsigned char)a.data[i], y = (unsigned char)b.data[j];
        if ((x | y) < 128) { ++i; ++j; }
        else { x = key_rank(a, &i); y = key_rank(b, &j); }
        if (x != y) return x < y ? -1 : 1;
    }
    return (i < a.len) - (j < b.len);
}

static int json_key_compare(const void *pa, const void *pb) {
    return json_key_order(pa, pb);
}

typedef enum { JSON_COMPACT, JSON_PRETTY, JSON_CANONICAL } JsonStyle;
/* These write at `to` and give back where they stopped. There is always room for JSON_SPARE more bytes, so only texts have to ask, and every
 * value once it is written. */
enum { JSON_SPARE = 64 };
typedef struct {
    char *data, *end;   /* `end`: JSON_SPARE before the real one */
    char local[512];
} JsonOutput;

static __attribute__((noinline)) char *json_more(JsonOutput *out, char *to, size_t n) {
    size_t len = (size_t)(to - out->data), had = (size_t)(out->end - out->data) + JSON_SPARE;
    size_t bytes = growth(had, size_add(size_add(len, n), JSON_SPARE));
    if (out->data == out->local) {
        out->data = clack_alloc(bytes);
        memcpy(out->data, out->local, len);
    } else out->data = clack_realloc(out->data, bytes);
    out->end = out->data + bytes - JSON_SPARE;
    return out->data + len;
}
static inline char *json_room(JsonOutput *out, char *to, size_t n) { return CLACK_UNLIKELY(out->end - to < (ptrdiff_t)n) ? json_more(out, to, n) : to; }

static char *json_quote_checked(JsonOutput *out, char *to, ClackString s, JsonStyle style) {
    enum { PART = 4096 };
    *to++ = '"';
    for (size_t i = 0; i < s.len;) {
        size_t stop = s.len - i > PART ? i + PART : s.len;
        to = json_room(out, to, (stop - i) * 6 + 64);  /* the most it can become; what is not used is used by what comes after */
        while (i < stop) {
            if (s.len - i >= 8) { size_t k = json_clear(s.data + i); memcpy(to, s.data + i, 8); to += k; i += k; if (k == 8) continue; }
            unsigned c = (unsigned char)s.data[i];
            if (c >= 128) {
                uint32_t cp;
                size_t n = utf8_read(s.data + i, s.len - i, &cp);
                REQUIRE(n || style != JSON_CANONICAL, "invalid UTF-8 in canonical JSON");
                for (n = n ? n : 1; n; --n) *to++ = s.data[i++];
                continue;
            }
            ++i;
            if (c >= 32 && c != '"' && c != '\\') { *to++ = (char)c; continue; }
            *to++ = '\\';
            switch (c) {
            case '"': case '\\': *to++ = (char)c; break;
            case '\b': *to++ = 'b'; break;
            case '\f': *to++ = 'f'; break;
            case '\n': *to++ = 'n'; break;
            case '\r': *to++ = 'r'; break;
            case '\t': *to++ = 't'; break;
            default: memcpy(to, "u00", 3); memcpy(to + 3, HEX2 + 2 * c, 2); to += 5;
            }
        }
    }
    to = json_room(out, to, 0);
    *to++ = '"';
    return to;
}
static inline char *json_quote(JsonOutput *out, char *to, ClackString s, bool plain, JsonStyle style) {
    if (!plain) return json_quote_checked(out, to, s, style);
    to = json_room(out, to, s.len);
    *to = '"'; memcpy(to + 1, s.data, 16);
    if (CLACK_UNLIKELY(s.len > 16)) memcpy(to + 17, s.data + 16, s.len - 16);
    to[s.len + 1] = '"';
    return to + s.len + 2;
}

static inline char *json_quote_name(JsonOutput *out, char *to, const JsonKey *k, JsonStyle style) {
    if (CLACK_UNLIKELY(!k->plain)) { to = json_quote_checked(out, to, json_key_text(k), style); *to++ = ':'; return to; }
    size_t n = k->len;
    to = json_room(out, to, n);
    memcpy(to, k->text - 1, 16);
    if (CLACK_UNLIKELY(n > 15)) memcpy(to + 16, k->text + 15, n - 15);
    memcpy(to + n + 1, "\":", 2);
    return to + n + 3;
}

static char *json_indent(JsonOutput *out, char *to, unsigned depth) {
    to = json_room(out, to, 2 * depth);
    *to = '\n'; memset(to + 1, ' ', 2 * depth);
    return to + 1 + 2 * depth;
}

static char *json_write_compact(JsonOutput *out, char *to, const ClackJson *v, unsigned depth);
static char *json_write_pretty(JsonOutput *out, char *to, const ClackJson *v, unsigned depth);
static char *json_write_canonical(JsonOutput *out, char *to, const ClackJson *v, unsigned depth);
static inline __attribute__((always_inline)) char *json_write(JsonOutput *out, char *to, const ClackJson *v, JsonStyle style, unsigned depth) {
    switch (v ? (ClackJsonKind)v->kind : CLACK_JSON_NULL) {
    case CLACK_JSON_NULL: memcpy(to, "null", 4); return to + 4;
    case CLACK_JSON_BOOL: memcpy(to, v->u.b ? "true" : "false", 5); return to + (v->u.b ? 4 : 5);
    case CLACK_JSON_STR: return json_quote(out, to, json_text(v), v->plain, style);
    case CLACK_JSON_INT:
        if ((uint64_t)v->u.i < 10) { *to = (char)('0' + v->u.i); return to + 1; }
        /* JCS serializes as binary64. Compact/pretty preserve full int64. */
        if (style != JSON_CANONICAL || (v->u.i >= -9007199254740991LL && v->u.i <= 9007199254740991LL)) return to + decimal_i64(to, v->u.i);
        /* fall through */
    case CLACK_JSON_FLOAT: {
        double f = v->kind == CLACK_JSON_INT ? (double)v->u.i : v->u.f;
        if (!isfinite(f)) {
            REQUIRE(style != JSON_CANONICAL, "non-finite number in canonical JSON");
            memcpy(to, "null", 4); return to + 4;
        }
        char buf[64];
        size_t n = decimal_f64(buf, sizeof buf, f, FOR_JSON);
        memcpy(to, buf, n);
        return to + n;
    }
    default: return style == JSON_COMPACT ? json_write_compact(out, to, v, depth) : style == JSON_PRETTY ? json_write_pretty(out, to, v, depth) : json_write_canonical(out, to, v, depth);
    }
}
/* A list or an object, in one style: each has code of its own. */
static inline __attribute__((always_inline)) char *json_write_all(JsonOutput *out, char *to, const ClackJson *v, JsonStyle style, unsigned depth) {
    REQUIRE(depth <= JSON_MAX_DEPTH, "JSON nesting too deep");
    bool object = v->kind == CLACK_JSON_OBJECT;
    ClackJsonArena *top = v->root ? json_enter(v) : NULL;
    size_t len = v->len;
    JsonShown local[16], *order = NULL;
    if (object && style == JSON_CANONICAL && len > 1) {
        order = len <= 16 ? local : clack_alloc(size_mul(len, sizeof *order));
        for (size_t i = 0; i < len; ++i) {
            JsonShown one = {json_key(v, i), json_child(v, i)};
            size_t j = i;
            for (; len <= 16 && j && json_key_order(order + j - 1, &one) > 0; --j) order[j] = order[j - 1];
            order[j] = one;
        }
        if (len > 16) qsort(order, len, sizeof *order, json_key_compare);
    }
    to = json_room(out, to, 0);
    *to++ = object ? '{' : '[';
    if (v->flat && style == JSON_COMPACT) {  /* as it was read: one after the other */
        const ClackJson *one = v->u.block, *end = one + len;
        const JsonKey *names = json_arena(v)->names;
        if (object) for (; one < end; ++one) {
            to = json_quote_name(out, to, names + one->name, style);
            to = json_room(out, json_write(out, to, one, style, depth + 1), 0);
            *to++ = ',';
        } else for (; one < end; ++one) {
            to = json_room(out, json_write(out, to, one, style, depth + 1), 0);
            *to++ = ',';
        }
        to -= len != 0;
    } else for (size_t i = 0; i < len; ++i) {
        if (i) *to++ = ',';
        if (style == JSON_PRETTY) to = json_indent(out, to, depth + 1);
        if (object) {
            const JsonKey *key = order ? order[i].key : json_key(v, i);
            to = json_quote_name(out, to, key, style);
            if (style == JSON_PRETTY) *to++ = ' ';
        }
        to = json_room(out, json_write(out, to, order ? order[i].val : json_child(v, i), style, depth + 1), 0);
    }
    if (len && style == JSON_PRETTY) to = json_indent(out, to, depth);
    *to++ = object ? '}' : ']';
    if (order && order != local) free(order);
    json_leave(top);
    return to;
}
static char *json_write_compact(JsonOutput *out, char *to, const ClackJson *v, unsigned depth) { return json_write_all(out, to, v, JSON_COMPACT, depth); }
static char *json_write_pretty(JsonOutput *out, char *to, const ClackJson *v, unsigned depth) { return json_write_all(out, to, v, JSON_PRETTY, depth); }
static char *json_write_canonical(JsonOutput *out, char *to, const ClackJson *v, unsigned depth) { return json_write_all(out, to, v, JSON_CANONICAL, depth); }

/* About how long the text of a value is that was read in one piece: a third of what it takes up. What is asked for and not written to costs
 * nothing, and what is written once does not have to move. */
static size_t json_guess(const ClackJson *v) {
    ClackJsonArena *a = v && v->root ? json_arena(v) : NULL;
    return a && a->size > 65536 ? a->size / 3 : 0;
}
/* In each of the three of its own, so that a program has only the writer it uses. */
static inline __attribute__((always_inline)) ClackString json_output(const ClackJson *v, JsonStyle style) {
    JsonOutput out;
    ClackJsonArena *top = v && json_holds(v) ? json_enter(v) : NULL;
    size_t guess = json_guess(v);
    out.data = out.local;
    out.end = out.local + sizeof out.local - JSON_SPARE;
    char *to = json_room(&out, json_write(&out, guess ? json_more(&out, out.local, guess) : out.local, v, style, 0), 0);
    json_leave(top);
    size_t len = (size_t)(to - out.data);
    if (guess && len < guess / 2) { out.data = clack_realloc(out.data, len + JSON_SPARE); out.end = out.data + len; to = out.data + len; }
    if (out.data == out.local) return clack_str_from_len(out.data, len);
    *to = 0;
    return (ClackString){out.data, len, (size_t)(out.end - out.data) + JSON_SPARE - 1};
}

ClackString clack_json_stringify(const ClackJson *v) { return json_output(v, JSON_COMPACT); }
ClackString clack_json_stringify_pretty(const ClackJson *v) { return json_output(v, JSON_PRETTY); }
ClackString clack_json_stringify_canonical(const ClackJson *v) { return json_output(v, JSON_CANONICAL); }


/* ---- Typed JSON: what the code made for `#[derive(Serialize, Deserialize)]` calls ----
 * One value after the other, straight from and to the types of the program. Numbers, layout, messages and positions are those of
 * serde_json, so that a program that moves from Rust writes the same bytes and says the same things. */
#define JSON_DEPTH 128
void clack_jw_more(ClackJsonOut *o, size_t n) {
    size_t len = clack_jw_len(o), had = o->data ? (size_t)(o->end - o->data) + CLACK_JSON_BEHIND : 0;
    size_t all = size_add(size_add(len, n), CLACK_JSON_BEHIND), twice = had ? size_mul(had, 2) : 256;
    if (all < twice) all = twice;
    o->data = o->data ? clack_realloc(o->data, all) : clack_alloc(all);
    o->to = o->data + len;
    o->end = o->data + all - CLACK_JSON_BEHIND;
}
/* What is written on several lines: a comma before the next value, the end of a list or an object, or a name as clack_jw_name has it. */
void clack_jw_lines(ClackJsonOut *o, const char *s, size_t n) {
    char c = *s;
    bool close = c == '}' || c == ']';
    if (c == '{') clack_jw_open(o, c);
    if (close) --o->depth;
    if (c == ',' && !o->fresh) clack_jw_raw(o, ",", 1);
    if (!close || !o->fresh) {
        size_t wide = size_mul(o->depth, 2);
        char *to = clack_jw_room(o, size_add(wide, 1));
        *to = '\n'; memset(to + 1, ' ', wide);
        o->to = to + 1 + wide;
    }
    o->fresh = false;
    if (close) clack_jw_raw(o, s, 1);
    else if (n > 1) { clack_jw_raw(o, s + 1, n - 1); clack_jw_raw(o, " ", 1); }
}
void clack_jw_key(ClackJsonOut *o, ClackString key) {
    clack_jw_item(o);
    clack_jw_str(o, key);
    clack_jw_raw(o, ": ", o->pretty ? 2 : 1);
}
/* Which of these bytes a JSON text has to escape: the top bit of each. Only the lowest is certain: a borrow marks what is above it. */
static inline uint64_t jw_escaped(uint64_t x) {
    const uint64_t each = UINT64_C(0x0101010101010101);
    uint64_t quote = x ^ each * '"', slash = x ^ each * '\\';
    return (((x - each * 32) & ~x) | ((quote - each) & ~quote) | ((slash - each) & ~slash)) & each << 7;
}
/* Copies to `to` what needs no escape, at most up to `end`, and gives back how much that was. Up to 16 bytes more are written. */
static inline size_t jw_plain(char *to, const char *from, const char *end) {
    const char *at = from;
#if defined(CLACK_NEON) && !defined(__AARCH64EB__)
    for (; end - at >= 16; at += 16, to += 16) {
        uint8x16_t v = vld1q_u8((const uint8_t *)at);
        vst1q_u8((uint8_t *)to, v);
        uint8x16_t stop = vorrq_u8(vcltq_u8(v, vdupq_n_u8(32)), vorrq_u8(vceqq_u8(v, vdupq_n_u8('"')), vceqq_u8(v, vdupq_n_u8('\\'))));
        uint64_t found = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(stop), 4)), 0);
        if (found) return (size_t)(at - from) + (size_t)__builtin_ctzll(found) / 4;
    }
#elif defined(__SSE2__)
    for (; end - at >= 16; at += 16, to += 16) {
        __m128i v = _mm_loadu_si128((const __m128i *)(const void *)at);
        _mm_storeu_si128((__m128i *)(void *)to, v);
        __m128i stop = _mm_or_si128(_mm_cmpeq_epi8(_mm_min_epu8(v, _mm_set1_epi8(31)), v), _mm_or_si128(_mm_cmpeq_epi8(v, _mm_set1_epi8('"')), _mm_cmpeq_epi8(v, _mm_set1_epi8('\\'))));
        int found = _mm_movemask_epi8(stop);
        if (found) return (size_t)(at - from) + (size_t)__builtin_ctz((unsigned)found);
    }
#endif
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    for (; end - at >= 8; at += 8, to += 8) {
        uint64_t x;
        memcpy(&x, at, 8); memcpy(to, &x, 8);
        uint64_t found = jw_escaped(x);
        if (found) return (size_t)(at - from) + (size_t)__builtin_ctzll(found) / 8;
    }
    size_t n = (size_t)(end - at);
    if (n) {
        uint64_t x;
        if (n >= 4) { uint32_t a, b; memcpy(&a, at, 4); memcpy(&b, at + n - 4, 4); x = a | (uint64_t)b << 8 * (n - 4); }
        else x = (unsigned char)at[0] | (uint64_t)(unsigned char)at[n / 2] << 8 * (n / 2) | (uint64_t)(unsigned char)at[n - 1] << 8 * (n - 1);
        memcpy(to, &x, 8);
        uint64_t found = jw_escaped(x) & ((UINT64_C(1) << 8 * n) - 1);
        at += found ? (size_t)__builtin_ctzll(found) / 8 : n;
    }
#else
    while (at < end && (unsigned char)*at >= 32 && *at != '"' && *at != '\\') *to++ = *at++;
#endif
    return (size_t)(at - from);
}
void clack_jw_str(ClackJsonOut *o, ClackString s) {
    const char *at = s.data, *end = s.len ? at + s.len : at;
    char *to = clack_jw_room(o, size_add(s.len, 2));
    *to++ = '"';
    while (at < end) {
        size_t n = jw_plain(to, at, end);
        at += n; to += n;
        if (at == end) break;
        o->to = to;
        to = clack_jw_room(o, (size_t)(end - at) + 7);
        unsigned char c = (unsigned char)*at++;
        *to++ = '\\';
        switch (c) {
        case '"': case '\\': *to++ = (char)c; break;
        case '\b': *to++ = 'b'; break;
        case '\f': *to++ = 'f'; break;
        case '\n': *to++ = 'n'; break;
        case '\r': *to++ = 'r'; break;
        case '\t': *to++ = 't'; break;
        default: memcpy(to, "u00", 3); memcpy(to + 3, HEX2 + 2 * c, 2); to += 5;
        }
    }
    *to++ = '"';
    o->to = to;
}
void clack_jw_char(ClackJsonOut *o, uint32_t c) {
    char buf[8];
    clack_jw_str(o, (ClackString){buf, utf8_write(buf, c), 0});
}
void clack_jw_i64(ClackJsonOut *o, int64_t v) { o->to += decimal_i64(clack_jw_room(o, DIGITS_ROOM), v); }
void clack_jw_u64(ClackJsonOut *o, uint64_t v) { o->to += decimal_u64(clack_jw_room(o, DIGITS_ROOM), v); }
void clack_jw_wide(ClackJsonOut *o, clack_u128 v, bool with_sign) {
    bool fits = with_sign ? (clack_i128)v >= INT64_MIN && (clack_i128)v <= (clack_i128)UINT64_MAX : v <= UINT64_MAX;
    if (o->wide && !fits) {  /* a Value has only what 64 bits hold */
        if (!o->error.data) o->error = clack_str_from_cstr("number out of range");
        clack_jw_raw(o, "0", 1);
        return;
    }
    ClackString s = with_sign ? clack_str_from_i128((clack_i128)v) : clack_str_from_u128(v);
    clack_jw_raw(o, s.data, s.len);
    clack_str_drop(&s);
}
/* `n` digits, the first of them times ten to the power `exp`, as serde_json lays a float out: 1.0, 0.00001, 1e-6, 1.5e+16. */
static void jw_digits(ClackJsonOut *o, bool minus, const char *digits, int n, int exp, int least, int widest) {
    char *buf = clack_jw_room(o, 64);
    size_t len = 0;
    if (minus) buf[len++] = '-';
    if (exp >= least && exp < widest) {
        if (exp < 0) { buf[len++] = '0'; buf[len++] = '.'; for (int i = -1; i > exp; --i) buf[len++] = '0'; }
        for (int i = 0; i < n || i <= exp; ++i) {
            buf[len++] = i < n ? digits[i] : '0';
            if (exp >= 0 && i == exp) { buf[len++] = '.'; if (i + 1 >= n) buf[len++] = '0'; }
        }
    } else {
        buf[len++] = digits[0];
        if (n > 1) { buf[len++] = '.'; memcpy(buf + len, digits + 1, (size_t)n - 1); len += (size_t)n - 1; }
        buf[len++] = 'e'; buf[len++] = exp < 0 ? '-' : '+';
        len += decimal_u64(buf + len, (uint64_t)(exp < 0 ? -exp : exp));
    }
    o->to += len;
}
void clack_jw_f64(ClackJsonOut *o, double v) {
    char digits[32];
    int exp = 0, n = 1;
    if (!isfinite(v)) { clack_jw_raw(o, "null", 4); return; }
    if (v == 0) digits[0] = '0'; else n = decimal_digits(fabs(v), digits, &exp);
    jw_digits(o, signbit(v) != 0, digits, n, exp, -5, 16);
}
void clack_jw_f32(ClackJsonOut *o, float v) {
    if (!isfinite(v) || v == 0 || o->wide) { clack_jw_f64(o, v); return; }
    char digits[32];
    int exp, n = decimal_digits_f32(fabsf(v), digits, &exp);
    jw_digits(o, v < 0, digits, n, exp, -6, 13);
}
ClackString clack_jw_done(ClackJsonOut *o) {
    if (!o->data) return clack_str_new();
    *o->to = 0;
    return (ClackString){o->data, clack_jw_len(o), (size_t)(o->end - o->data)};
}
static int jw_entry_order(const void *a, const void *b) {
    return clack_str_cmp((*(ClackMapEntry *const *)a)->key, (*(ClackMapEntry *const *)b)->key);
}
/* The entries of a map by their keys: what is written must not depend on the order in which they came. NULL when there are none. */
ClackMapEntry **clack_jw_sorted(const ClackMap *m) {
    if (!m->len) return NULL;
    ClackMapEntry **list = clack_alloc(size_mul(m->len, sizeof *list));
    size_t n = 0;
    bool sorted = true;
    for (size_t i = 0; i < m->used; ++i) if (clack_map_entry(m, i)->key.data) {
        if (n && sorted) sorted = clack_str_cmp(list[n - 1]->key, clack_map_entry(m, i)->key) < 0;
        list[n++] = clack_map_entry(m, i);
    }
    if (!sorted) qsort(list, n, sizeof *list, jw_entry_order);
    return list;
}
ClackVec clack_map_order(const ClackMap *m) {
    if (!m->sorted || !m->dirty || !m->len) return (ClackVec){0};
    ClackMapEntry **list = clack_jw_sorted(m);
    return (ClackVec){(uint8_t *)list, m->len, m->len, sizeof *list};
}
/* A map whose keys stay in order, as those of a serde_json object do: new ones go to their place. */
void clack_map_sort(ClackMap *m) {
    const ClackMapEntry *last = NULL;
    m->sorted = true;
    bool sorted = true;
    size_t n = 0;
    for (size_t i = 0; i < m->used; ++i) if (clack_map_entry(m, i)->key.data) {
        if (last && sorted) sorted = clack_str_cmp(last->key, clack_map_entry(m, i)->key) < 0;
        last = clack_map_entry(m, i); ++n;
    }
    if (n == m->used && sorted) { m->dirty = false; return; }
    m->dirty = true;
    ClackMapEntry **order = clack_jw_sorted(m);
    if (order) {  /* what is in an entry cannot be compared while the entries move */
        ClackMap all = {.val_size = m->val_size};
        for (size_t i = 0; i < n; ++i) map_move(m, map_next(&all), order[i]);
        free(order); map_parts_free(m);
        m->few = all.few; m->more = all.more; m->cap = all.cap;
    }
    m->dirty = false;
    m->used = n;
    if (m->index) map_rebuild(m, m->len);
}

/* The next name on a way like `/a/b~1c/0`, which starts with a slash; as a place in a list too, or a number no list has. */
ClackString clack_json_step(ClackString *path, size_t *at) {
    size_t end = 1, len = 0;
    while (end < path->len && path->data[end] != '/') ++end;
    ClackString key = end == 1 ? clack_str_new() : (ClackString){clack_alloc(end), 0, end - 1};
    *at = 0;
    for (size_t i = 1; i < end; ++i) {
        char c = path->data[i];
        if (c == '~' && i + 1 < end && (path->data[i + 1] == '0' || path->data[i + 1] == '1')) c = path->data[++i] == '1' ? '/' : '~';
        key.data[len++] = c;
        *at = digit(c) && len < 16 ? *at * 10 + (size_t)(c - '0') : SIZE_MAX / 16;
    }
    for (size_t i = 0; i < len; ++i) if (!digit(key.data[i])) *at = SIZE_MAX;
    if (!len || len > 15 || (len > 1 && key.data[0] == '0')) *at = SIZE_MAX;
    if (end > 1) key.data[len] = 0;
    key.len = len;
    path->data += end;
    path->len -= end;
    return key;
}

/* ---- reading ---- */
static inline char jr_at(const ClackJsonIn *in) { return in->pos < in->n ? in->s[in->pos] : 0; }
static inline char jr_peek(ClackJsonIn *in) {
    if (CLACK_LIKELY(in->pos < in->n && (unsigned char)in->s[in->pos] > ' ')) return in->s[in->pos];
    while (in->pos < in->n) {
        char c = in->s[in->pos];
        if (c != ' ' && c != '\n' && c != '\t' && c != '\r') return c;
        ++in->pos;
    }
    return 0;
}
/* The position is that of byte `at`, counted as serde_json does: the bytes before it in its line. */
static bool jr_fail(ClackJsonIn *in, size_t at, char kind, ClackString msg) {
    if (in->kind) { clack_str_drop(&msg); return false; }
    in->kind = kind;
    in->error = msg;
    if (at > in->n) at = in->n;
    if (in->parts) return false;  /* a part of something that was put aside: whoever reads the whole knows the place */
    in->line = 1;
    size_t from = 0;
    for (size_t i = 0; i < at; ++i) if (in->s[i] == '\n') { ++in->line; from = i + 1; }
    in->column = at - from;
    return false;
}
static bool jr_syntax(ClackJsonIn *in, size_t at, const char *msg) {
    return jr_fail(in, at, strncmp(msg, "EOF", 3) ? 's' : 'e', clack_str_from_cstr(msg));
}
bool clack_jr_error(ClackJsonIn *in, ClackString msg) { return jr_fail(in, in->pos, 'd', msg); }
static bool jr_eof(ClackJsonIn *in, const char *msg) { return jr_syntax(in, in->n, msg); }

/* Past the bytes of a string that stand for themselves: up to a quote, a backslash, a control character, what is not ASCII, or the end. */
static inline size_t jr_plain(const char *s, size_t at, size_t n) {
#if defined(CLACK_NEON) && !defined(__AARCH64EB__)
    for (; n - at >= 16; at += 16) {
        uint8x16_t v = vld1q_u8((const uint8_t *)s + at);
        uint8x16_t stop = vorrq_u8(vcgeq_u8(vsubq_u8(v, vdupq_n_u8(32)), vdupq_n_u8(96)), vorrq_u8(vceqq_u8(v, vdupq_n_u8('"')), vceqq_u8(v, vdupq_n_u8('\\'))));
        uint64_t found = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(vreinterpretq_u16_u8(stop), 4)), 0);
        if (found) return at + (size_t)__builtin_ctzll(found) / 4;
    }
#elif defined(__SSE2__)
    for (; n - at >= 16; at += 16) {
        __m128i v = _mm_loadu_si128((const __m128i *)(const void *)(s + at));  /* what is not ASCII is below 0 here */
        int found = _mm_movemask_epi8(_mm_or_si128(_mm_cmplt_epi8(v, _mm_set1_epi8(32)), _mm_or_si128(_mm_cmpeq_epi8(v, _mm_set1_epi8('"')), _mm_cmpeq_epi8(v, _mm_set1_epi8('\\')))));
        if (found) return at + (size_t)__builtin_ctz((unsigned)found);
    }
#endif
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    const uint64_t each = UINT64_C(0x0101010101010101), top = each << 7;
    for (; n - at >= 8; at += 8) {
        uint64_t x;
        memcpy(&x, s + at, 8);
        uint64_t quote = x ^ each * '"', slash = x ^ each * '\\';
        uint64_t stop = (((x - each * 32) | (quote - each) | (slash - each)) | x) & top;  /* a borrow can only mark a byte behind the first one that counts */
        if (stop) return at + (size_t)__builtin_ctzll(stop) / 8;
    }
#endif
    while (at < n && (unsigned char)s[at] >= 32 && (unsigned char)s[at] < 128 && s[at] != '"' && s[at] != '\\') ++at;
    return at;
}
/* A string: what stands in the text itself where nothing is escaped, or else in `in->scratch`, until the next one is read. */
static bool jr_text(ClackJsonIn *in, ClackString *out) {
    size_t start = ++in->pos;
    bool escaped = false;
    in->scratch_len = 0;
    for (;;) {
        in->pos = jr_plain(in->s, in->pos, in->n);
        if (in->pos >= in->n) return jr_eof(in, "EOF while parsing a string");
        unsigned char c = (unsigned char)in->s[in->pos];
        if (c == '"') break;
        if (c < 32) return jr_syntax(in, in->pos + 1, "control character (\\u0000-\\u001F) found while parsing a string");
        if (c >= 128) {
            uint32_t cp;
            size_t n = utf8_read(in->s + in->pos, in->n - in->pos, &cp);
            if (!n) return jr_syntax(in, in->pos + 1, "invalid unicode code point");
            in->pos += n;
            continue;
        }
        size_t plain = in->pos - start;
        if (in->scratch_cap - in->scratch_len < plain + 8) {
            in->scratch_cap = size_add(size_mul(size_add(in->scratch_cap, plain), 2), 64);
            in->scratch = in->scratch ? clack_realloc(in->scratch, in->scratch_cap) : clack_alloc(in->scratch_cap);
        }
        memcpy(in->scratch + in->scratch_len, in->s + start, plain);
        in->scratch_len += plain;
        escaped = true;
        if (++in->pos >= in->n) return jr_eof(in, "EOF while parsing a string");
        char e = in->s[in->pos++];
        static const char from[] = "\"\\/bfnrt", to[] = "\"\\/\b\f\n\r\t";
        const char *at = e ? strchr(from, e) : NULL;
        if (at) in->scratch[in->scratch_len++] = to[at - from];
        else if (e == 'u') {
            uint32_t cp = 0;
            for (int half = 0; half < 2; ++half) {
                uint32_t v = 0;
                if (in->n - in->pos < 4) return jr_eof(in, "EOF while parsing a string");
                for (int i = 0; i < 4; ++i, ++in->pos) {
                    int d = hex_digit(in->s[in->pos]);
                    if (d < 0) return jr_syntax(in, in->pos + (size_t)(4 - i), "invalid escape");
                    v = 16 * v + (uint32_t)d;
                }
                if (!half) {
                    cp = v;
                    if (v >= 0xdc00 && v <= 0xdfff) return jr_syntax(in, in->pos, "lone leading surrogate in hex escape");
                    if (v < 0xd800 || v > 0xdbff) break;
                    if (in->pos >= in->n) return jr_eof(in, "EOF while parsing a string");
                    if (in->s[in->pos] != '\\') return jr_syntax(in, in->pos + 1, "unexpected end of hex escape");
                    if (++in->pos >= in->n) return jr_eof(in, "EOF while parsing a string");
                    if (in->s[in->pos] != 'u') return jr_syntax(in, in->pos + 1, "unexpected end of hex escape");
                    ++in->pos;
                } else {
                    if (v < 0xdc00 || v > 0xdfff) return jr_syntax(in, in->pos, "lone leading surrogate in hex escape");
                    cp = 0x10000 + (cp - 0xd800) * 1024 + v - 0xdc00;
                }
            }
            in->scratch_len += utf8_write(in->scratch + in->scratch_len, cp);
        } else return jr_syntax(in, in->pos, "invalid escape");
        start = in->pos;
    }
    size_t plain = in->pos++ - start;
    if (!escaped) { *out = (ClackString){(char *)(uintptr_t)(in->s + start), plain, 0}; return true; }
    if (in->scratch_cap - in->scratch_len < plain + 1) {
        in->scratch_cap = size_add(size_add(in->scratch_cap, plain), 64);
        in->scratch = clack_realloc(in->scratch, in->scratch_cap);
    }
    memcpy(in->scratch + in->scratch_len, in->s + start, plain);
    in->scratch_len += plain;
    *out = (ClackString){in->scratch, in->scratch_len, 0};
    return true;
}
/* 'u' a number from 0 on, 'i' one below, 'f' with a point or too large for 64 bits; 0 when it is none. */
static char jr_number(ClackJsonIn *in, uint64_t *u, double *f) {
    size_t start = in->pos;
    bool minus = jr_at(in) == '-', large = false;
    if (minus) ++in->pos;
    uint64_t v = 0;
    if (in->pos >= in->n) { jr_eof(in, "EOF while parsing a value"); return 0; }
    if (jr_at(in) == '0') {
        ++in->pos;
        if (digit(jr_at(in))) { jr_syntax(in, in->pos + 1, "invalid number"); return 0; }
    } else {
        if (!digit(jr_at(in))) { jr_syntax(in, in->pos + 1, "invalid number"); return 0; }
        for (; digit(jr_at(in)); ++in->pos) {
            unsigned d = (unsigned)(jr_at(in) - '0');
            if (v >= UINT64_MAX / 10 && (v > UINT64_MAX / 10 || d > UINT64_MAX % 10)) large = true;
            v = v * 10 + d;
        }
    }
    bool whole = true;
    size_t digits = in->pos - start - minus;  /* of v, which holds up to 19 */
    int64_t power = 0;
    if (jr_at(in) == '.') {
        whole = false; ++in->pos;
        if (in->pos >= in->n) { jr_eof(in, "EOF while parsing a value"); return 0; }
        if (!digit(jr_at(in))) { jr_syntax(in, in->pos + 1, "invalid number"); return 0; }
        size_t from = in->pos;
        for (; digit(jr_at(in)); ++in->pos) v = v * 10 + (unsigned)(jr_at(in) - '0');
        digits += in->pos - from; power = -(int64_t)(in->pos - from);
    }
    if (jr_at(in) == 'e' || jr_at(in) == 'E') {
        whole = false; ++in->pos;
        bool less = jr_at(in) == '-';
        if (jr_at(in) == '+' || less) ++in->pos;
        if (in->pos >= in->n) { jr_eof(in, "EOF while parsing a value"); return 0; }
        if (!digit(jr_at(in))) { jr_syntax(in, in->pos + 1, "invalid number"); return 0; }
        int64_t e = 0;
        for (; digit(jr_at(in)); ++in->pos) if (e < 100000) e = e * 10 + (jr_at(in) - '0');
        power += less ? -e : e;
    }
    if (whole && !large && !minus) { *u = v; return 'u'; }
    if (whole && !large && v && v <= (uint64_t)1 << 63) { *u = (uint64_t)0 - v; return 'i'; }
    if (digits <= 19) *f = decimal_f64_near(v, power); else decimal_slow(in->s + start + minus, in->s + in->pos, f, NULL);
    if (minus) *f = -*f;
    if (!isfinite(*f)) {
        /* serde_json stops at the digit with which the exponent no longer fits in 32 bits */
        size_t at = start;
        while (at < in->pos && in->s[at] != 'e' && in->s[at] != 'E') ++at;
        if (++at < in->pos && in->s[at] == '+') ++at;
        for (int64_t e = 0; at < in->pos; ++at) if ((e = e * 10 + in->s[at] - '0') > INT32_MAX) { ++at; break; }
        jr_syntax(in, at < in->pos ? at : in->pos, "number out of range");
        return 0;
    }
    return 'f';
}
/* What stands here instead of `expected`. */
bool clack_jr_unexpected(ClackJsonIn *in, const char *expected) {
    char c = jr_peek(in);
    size_t start = in->pos;
    ClackString s, msg;
    if (c == '"') {
        if (!jr_text(in, &s)) return false;
        ClackString q = clack_str_quoted(s);
        msg = clack_str_fmt("invalid type: string %s, expected %s", q.data, expected);
        clack_str_drop(&q);
    } else if (c == '-' || digit(c)) {
        uint64_t u = 0; double f = 0;
        char k = jr_number(in, &u, &f);
        if (!k) return false;
        if (k == 'u') msg = clack_str_fmt("invalid type: integer `%" PRIu64 "`, expected %s", u, expected);
        else if (k == 'i') msg = clack_str_fmt("invalid type: integer `%" PRId64 "`, expected %s", (int64_t)u, expected);
        else {
            ClackString n = clack_str_from_f64(f);
            msg = clack_str_fmt("invalid type: floating point `%s%s`, expected %s", n.data, strpbrk(n.data, ".e") ? "" : ".0", expected);
            clack_str_drop(&n);
        }
    } else if (c == '{' || c == '[') {
        msg = clack_str_fmt("invalid type: %s, expected %s", c == '{' ? "map" : "sequence", expected);
    } else if (c == 'n' || c == 't' || c == 'f') {
        if (!clack_jr_null(in) && in->kind) return false;
        if (c != 'n') { bool b; if (!clack_jr_bool(in, &b)) return false; }
        msg = clack_str_fmt("invalid type: %s, expected %s", c == 'n' ? "null" : c == 't' ? "boolean `true`" : "boolean `false`", expected);
    } else return start >= in->n ? jr_eof(in, "EOF while parsing a value") : jr_syntax(in, in->pos + 1, "expected value");
    return clack_jr_error(in, msg);
}
static bool jr_word(ClackJsonIn *in, const char *word) {
    for (++in->pos, ++word; *word; ++word, ++in->pos) {
        if (in->pos >= in->n) return jr_eof(in, "EOF while parsing a value");
        if (in->s[in->pos] != *word) return jr_syntax(in, in->pos + 1, "expected ident");
    }
    return true;
}
/* True, and past it, when there is a null. */
bool clack_jr_null(ClackJsonIn *in) { return jr_peek(in) == 'n' && jr_word(in, "null"); }
bool clack_jr_unit(ClackJsonIn *in, const char *expected) { return clack_jr_null(in) || (!in->kind && clack_jr_unexpected(in, expected)); }
char clack_jr_kind(ClackJsonIn *in) { char c = jr_peek(in); return digit(c) || c == '-' ? '0' : c == 'f' ? 't' : c; }
bool clack_jr_bool(ClackJsonIn *in, bool *out) {
    char c = jr_peek(in);
    if (c != 't' && c != 'f') return clack_jr_unexpected(in, "a boolean");
    *out = c == 't';
    return jr_word(in, c == 't' ? "true" : "false");
}
static bool jr_out_of(ClackJsonIn *in, char k, uint64_t u, const char *type) {
    return clack_jr_error(in, k == 'i' ? clack_str_fmt("invalid value: integer `%" PRId64 "`, expected %s", (int64_t)u, type)
                                      : clack_str_fmt("invalid value: integer `%" PRIu64 "`, expected %s", u, type));
}
/* A whole number of up to 18 digits that ends before the text does, and with no more to it. */
static inline bool jr_short(ClackJsonIn *in, bool minus, uint64_t *out) {
    const char *from = in->s + in->pos + minus, *at = from, *end = in->s + in->n;
    uint64_t v = 0;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    if (end - at > 8) {
        uint64_t x;
        memcpy(&x, at, 8);
        x -= UINT64_C(0x3030303030303030);
        if (!((x | (x + UINT64_C(0x7676767676767676))) & UINT64_C(0x8080808080808080))) {  /* eight digits in one step */
            x = x * 10 + (x >> 8);
            v = (((x & UINT64_C(0x000000ff000000ff)) * UINT64_C(0x000f424000000064)) + ((x >> 16 & UINT64_C(0x000000ff000000ff)) * UINT64_C(0x0000271000000001))) >> 32;
            at += 8;
        }
    }
#endif
    while (at < end && at - from < 18 && digit(*at)) v = v * 10 + (unsigned)(*at++ - '0');
    if (at == end || at == from || digit(*at) || *at == '.' || (*at | 32) == 'e' || (*from == '0' && at - from > 1)) return false;
    *out = v;
    in->pos = (size_t)(at - in->s);
    return true;
}
bool clack_jr_i64(ClackJsonIn *in, int64_t *out, int64_t low, int64_t high, const char *type) {
    char c = jr_peek(in);
    size_t start = in->pos;
    uint64_t some;
    if ((c == '-' || digit(c)) && jr_short(in, c == '-', &some)) {
        int64_t v = c == '-' ? -(int64_t)some : (int64_t)some;
        if (CLACK_LIKELY(v >= low && v <= high && (v || c != '-'))) { *out = v; return true; }
        in->pos = start;
    }
    if (c != '-' && !digit(c)) return clack_jr_unexpected(in, type);
    uint64_t u = 0; double f = 0;
    char k = jr_number(in, &u, &f);
    if (k == 'f') { in->pos = start; return clack_jr_unexpected(in, type); }
    if (!k) return false;
    if (k == 'u' ? u > (uint64_t)high : (int64_t)u < low) return jr_out_of(in, k, u, type);
    *out = (int64_t)u;
    return true;
}
bool clack_jr_u64(ClackJsonIn *in, uint64_t *out, uint64_t high, const char *type) {
    char c = jr_peek(in);
    size_t start = in->pos;
    uint64_t some;
    if (digit(c) && jr_short(in, false, &some)) { if (CLACK_LIKELY(some <= high)) { *out = some; return true; } in->pos = start; }
    if (c != '-' && !digit(c)) return clack_jr_unexpected(in, type);
    uint64_t u = 0; double f = 0;
    char k = jr_number(in, &u, &f);
    if (k == 'f') { in->pos = start; return clack_jr_unexpected(in, type); }
    if (!k) return false;
    if (k == 'i' || u > high) return jr_out_of(in, k, u, type);
    *out = u;
    return true;
}
/* 128 bits, as serde_json reads them: from text the digits alone, and from a value that is there already what a u64 or an i64 holds. */
bool clack_jr_wide(ClackJsonIn *in, clack_u128 *out, bool with_sign, const char *type) {
    char c = jr_peek(in);
    if (in->parts) {
        if (with_sign && c == '-') { int64_t v; if (!clack_jr_i64(in, &v, INT64_MIN, INT64_MAX, type)) return false; *out = (clack_u128)(clack_i128)v; return true; }
        uint64_t v; if (!clack_jr_u64(in, &v, UINT64_MAX, type)) return false;
        *out = v; return true;
    }
    if (in->pos >= in->n) return jr_eof(in, "EOF while parsing a value");
    bool minus = c == '-', large = false;
    if (minus && !with_sign) return jr_syntax(in, in->pos + 1, "number out of range");
    if (minus) ++in->pos;
    if (!digit(jr_at(in))) return jr_syntax(in, in->pos + 1, "invalid number");
    clack_u128 v = 0, most = !with_sign ? UINT128_MAX : (clack_u128)INT128_MAX + minus;
    if (jr_at(in) == '0') {
        ++in->pos;
        if (digit(jr_at(in))) return jr_syntax(in, in->pos + 1, "invalid number");
    } else for (; digit(jr_at(in)); ++in->pos) {
        unsigned d = (unsigned)(jr_at(in) - '0');
        if (v > (most - d) / 10) large = true;
        if (!large) v = v * 10 + d;
    }
    if (large) return jr_syntax(in, in->pos, "number out of range");
    *out = minus ? (clack_u128)0 - v : v;
    return true;
}
bool clack_jr_f64(ClackJsonIn *in, double *out, const char *type) {
    char c = jr_peek(in);
    if (c != '-' && !digit(c)) return clack_jr_unexpected(in, type);
    uint64_t u = 0;
    char k = jr_number(in, &u, out);
    if (k == 'u') *out = (double)u;
    if (k == 'i') *out = (double)(int64_t)u;
    return k != 0;
}
char clack_jr_any_number(ClackJsonIn *in, uint64_t *u, double *f) { jr_peek(in); return jr_number(in, u, f); }
/* Text that is only looked at; it is gone with the next string. */
bool clack_jr_text(ClackJsonIn *in, ClackString *out, const char *expected) {
    return jr_peek(in) == '"' ? jr_text(in, out) : clack_jr_unexpected(in, expected);
}
bool clack_jr_str(ClackJsonIn *in, ClackString *out) {
    ClackString s;
    if (!clack_jr_text(in, &s, "a string")) return false;
    *out = clack_str_from_len(s.data, s.len);
    return true;
}
bool clack_jr_char(ClackJsonIn *in, uint32_t *out) {
    ClackString s;
    if (!clack_jr_text(in, &s, "a character")) return false;
    if (s.len && utf8_read(s.data, s.len, out) == s.len) return true;
    ClackString q = clack_str_quoted(s), msg = clack_str_fmt("invalid value: string %s, expected a character", q.data);
    clack_str_drop(&q);
    return clack_jr_error(in, msg);
}
bool clack_jr_open(ClackJsonIn *in, char c, const char *expected) {
    if (jr_peek(in) != c) return clack_jr_unexpected(in, expected);
    if (++in->depth >= JSON_DEPTH) return jr_syntax(in, in->pos + 1, "recursion limit exceeded");
    ++in->pos;
    in->fresh = true;
    return true;
}
bool clack_jr_more(ClackJsonIn *in) {
    char c = jr_peek(in);
    bool fresh = in->fresh;
    in->fresh = false;
    if (in->kind) return false;
    if (in->pos >= in->n) return jr_eof(in, "EOF while parsing a list");
    if (c == ']') { ++in->pos; --in->depth; return false; }
    in->list = true;
    if (fresh) return true;
    if (c != ',') return jr_syntax(in, in->pos + 1, "expected `,` or `]`");
    ++in->pos;
    if (jr_peek(in) == ']') return jr_syntax(in, in->pos + 1, "trailing comma");
    if (in->pos >= in->n) return jr_eof(in, "EOF while parsing a value");
    return true;
}
/* The next key, up to its value; false at the end, past the brace. */
bool clack_jr_key(ClackJsonIn *in, ClackString *key) {
    char c = jr_peek(in);
    bool fresh = in->fresh;
    in->fresh = false;
    if (in->kind) return false;
    if (in->pos >= in->n) return jr_eof(in, "EOF while parsing an object");
    if (c == '}') { ++in->pos; --in->depth; return false; }
    in->list = false;
    if (!fresh) {
        if (c != ',') return jr_syntax(in, in->pos + 1, "expected `,` or `}`");
        ++in->pos;
        c = jr_peek(in);
        if (in->pos >= in->n) return jr_eof(in, "EOF while parsing a value");
        if (c == '}') return jr_syntax(in, in->pos + 1, "trailing comma");
    }
    if (c != '"') return jr_syntax(in, in->pos + 1, "key must be a string");
    if (!jr_text(in, key)) return false;
    c = jr_peek(in);
    in->key_end = in->pos;
    if (in->pos >= in->n) return jr_eof(in, "EOF while parsing an object");
    if (c != ':') return jr_syntax(in, in->pos + 1, "expected `:`");
    ++in->pos;
    return true;
}
/* Past a value of any kind, which must still be one. */
bool clack_jr_skip(ClackJsonIn *in) {
    char c = jr_peek(in);
    ClackString s; bool b; uint64_t u; double f;
    if (c == '"') return jr_text(in, &s);
    if (c == '{') {
        if (!clack_jr_open(in, '{', "")) return false;
        while (clack_jr_key(in, &s)) if (!clack_jr_skip(in)) return false;
        return !in->kind;
    }
    if (c == '[') {
        if (!clack_jr_open(in, '[', "")) return false;
        while (clack_jr_next(in)) if (!clack_jr_skip(in)) return false;
        return !in->kind;
    }
    if (c == 'n') return clack_jr_null(in);
    if (c == 't' || c == 'f') return clack_jr_bool(in, &b);
    if (c == '-' || digit(c)) return jr_number(in, &u, &f) != 0;
    return in->pos >= in->n ? jr_eof(in, "EOF while parsing a value") : jr_syntax(in, in->pos + 1, "expected value");
}
/* A value as it stands, to be read later: a part of the text. */
bool clack_jr_aside(ClackJsonIn *in, ClackString *out) {
    jr_peek(in);
    size_t start = in->pos;
    bool list = in->list;
    if (!clack_jr_skip(in)) return false;
    in->list = list;
    *out = (ClackString){(char *)(uintptr_t)(in->s + start), in->pos - start, 0};
    return true;
}
/* Nothing but space may follow. */
bool clack_jr_end(ClackJsonIn *in) {
    jr_peek(in);
    return in->pos >= in->n || jr_syntax(in, in->pos + 1, "trailing characters");
}
bool clack_jr_missing(ClackJsonIn *in, const char *field) { return clack_jr_error(in, clack_str_fmt("missing field `%s`", field)); }
bool clack_jr_twice(ClackJsonIn *in, const char *field) { in->pos = in->key_end; return clack_jr_error(in, clack_str_fmt("duplicate field `%s`", field)); }
bool clack_jr_length(ClackJsonIn *in, size_t n, const char *expected) { return clack_jr_error(in, clack_str_fmt("invalid length %zu, expected %s", n, expected)); }
bool clack_jr_unknown(ClackJsonIn *in, const char *what, ClackString name, const char *known) {
    ClackString n = clack_str_from_len(name.data, name.len), msg = clack_str_fmt("unknown %s `%s`, %s", what, n.data, known);
    clack_str_drop(&n);
    if (*what == 'f') in->pos = in->key_end;
    return clack_jr_error(in, msg);
}
bool clack_jr_long(ClackJsonIn *in) { return jr_syntax(in, in->pos + 1, "trailing characters"); }
/* An enum is text, or an object with one key: its variant. */
bool clack_jr_no_enum(ClackJsonIn *in) { jr_peek(in); return in->pos >= in->n ? jr_eof(in, "EOF while parsing a value") : jr_syntax(in, in->pos + 1, "expected value"); }
bool clack_jr_variant(ClackJsonIn *in, ClackString *name) {
    if (jr_peek(in) != '"') return clack_jr_no_enum(in);
    in->fresh = in->list = false;
    return jr_text(in, name);
}
/* What comes after that name, which is known by now. */
bool clack_jr_colon(ClackJsonIn *in) {
    char c = jr_peek(in);
    in->key_end = in->pos;
    if (in->pos >= in->n) return jr_eof(in, "EOF while parsing an object");
    if (c != ':') return jr_syntax(in, in->pos + 1, "expected `:`");
    ++in->pos;
    return true;
}
bool clack_jr_end_of_enum(ClackJsonIn *in) {
    if (jr_peek(in) == '}') { ++in->pos; --in->depth; return true; }
    return in->pos >= in->n ? jr_eof(in, "EOF while parsing an object") : jr_syntax(in, in->pos, "expected value");
}
/* Of an object that says in `tag` which variant it is: that name, which is the caller's, and what is in `content`, or else in `rest` all but
 * the tag. */
bool clack_jr_tagged(ClackJsonIn *in, ClackString object, const char *tag, const char *content, ClackString *name, ClackString *body, ClackJsonOut *rest) {
    ClackJsonIn part = clack_jr_part(object);
    ClackString key, raw, t = {(char *)(uintptr_t)tag, strlen(tag), 0}, c = {(char *)(uintptr_t)content, content ? strlen(content) : 0, 0};
    bool found = false, ok = clack_jr_open(&part, '{', "");
    if (!content) clack_jw_open(rest, '{');
    while (ok && clack_jr_key(&part, &key)) {
        if (clack_str_eq(key, t)) {
            if (found) { ok = clack_jr_twice(&part, tag); break; }
            ok = clack_jr_text(&part, name, "variant identifier");
            in->key_end = (size_t)(object.data - in->s) + part.pos;
            if (!ok) in->pos = in->key_end;
            if (ok) { *name = clack_str_from_len(name->data, name->len); found = true; }
        } else if (content && clack_str_eq(key, c)) { ok = clack_jr_aside(&part, body); body->cap = found; }
        else if (content) ok = clack_jr_skip(&part);
        else {
            clack_jw_key(rest, key);
            ok = clack_jr_aside(&part, &raw);
            if (ok) clack_jw_raw(rest, raw.data, raw.len);
        }
    }
    if (!content) clack_jw_close(rest, '}');
    if (ok && !found) ok = clack_jr_missing(&part, tag);
    if (!ok) {
        if (found) clack_str_drop(name);
        free(rest->data);
        rest->data = NULL;
    }
    return clack_jr_joined(in, &part, ok, false);
}
/* Takes some keys out of an object. */
void clack_jr_without(ClackJsonOut *object, const ClackString *keys, int count) {
    ClackJsonIn part = clack_jr_part((ClackString){object->data, clack_jw_len(object), 0});
    ClackJsonOut left = {0};
    ClackString key, raw;
    clack_jw_open(&left, '{');
    if (clack_jr_open(&part, '{', "")) while (clack_jr_key(&part, &key)) {
        bool gone = false;
        for (int i = 0; i < count; ++i) gone |= clack_str_eq(key, keys[i]);
        if (!gone) clack_jw_key(&left, key);
        if (!clack_jr_aside(&part, &raw)) break;
        if (!gone) clack_jw_raw(&left, raw.data, raw.len);
    }
    clack_jw_close(&left, '}');
    clack_jr_free(&part);
    free(object->data);
    *object = left;
}
/* Puts the entries of the object that `from` holds into the one that is being written. */
void clack_jw_spliced(ClackJsonOut *o, ClackJsonOut *from) {
    size_t end = clack_jw_len(from);
    if (end > 2 && from->data[0] == '{') {
        --end;
        while (o->pretty && end > 1 && (from->data[end - 1] == ' ' || from->data[end - 1] == '\n')) --end;
        if (!o->fresh) clack_jw_raw(o, ",", 1);
        clack_jw_raw(o, from->data + 1, end - 1);
        o->fresh = false;
    }
    free(from->data);
}
/* What a reader of the program says went wrong. A place that is known already is the last words of the message; where there is none, it is
 * the one where the reader is, once it is through with the value (line 0, column 1), or with what follows it. */
void clack_jr_custom(ClackJsonIn *in, ClackString msg, size_t line, size_t column) {
    char place[64];
    int size = line ? snprintf(place, sizeof place, " at line %zu column %zu", line, column) : 0;
    if (size > 0 && msg.len >= (size_t)size && !memcmp(msg.data + msg.len - (size_t)size, place, (size_t)size)) msg.len -= (size_t)size;
    ClackString own = clack_str_fmt("%.*s", (int)msg.len, msg.data ? msg.data : "");
    clack_str_drop(&in->error);
    in->error = (ClackString){0};
    in->kind = 0;
    if (!line && column) { clack_jr_error(in, own); return; }
    in->error = own;
    in->kind = 'd';
    in->line = line;
    in->column = column;
}
ClackString clack_jr_said(ClackJsonIn *in) {
    ClackString msg = in->error;
    in->error = (ClackString){0};
    if (!in->line) return msg;
    ClackString all = clack_str_fmt("%s at line %zu column %zu", msg.data, in->line, in->column);
    clack_str_drop(&msg);
    return all;
}
/* A reader for a part that was put aside. What goes wrong there is said of the place where the whole is at, or of none where nothing is
 * around the whole. */
ClackJsonIn clack_jr_part(ClackString s) { return (ClackJsonIn){.s = s.data, .n = s.len, .parts = true}; }
bool clack_jr_outside(ClackJsonIn *in, ClackString msg) {
    char c = in->depth ? jr_peek(in) : 0;
    if (c == '}' || c == ']') ++in->pos;
    if (c == ',' && in->list) { ++in->pos; jr_peek(in); }  /* where serde_json is by then */
    jr_fail(in, in->pos, 'd', msg);
    if (!in->depth) in->line = in->column = 0;
    return false;
}
/* What was put aside with its tag before it is read where it stands: what goes wrong there has its place in the text. */
ClackJsonIn clack_jr_here(const ClackJsonIn *in, ClackString body) {
    if (!body.cap) return clack_jr_part(body);
    size_t from = (size_t)(body.data - in->s);
    return (ClackJsonIn){.s = in->s, .n = from + body.len, .pos = from, .depth = in->depth + 1, .parts = in->parts};
}
bool clack_jr_joined(ClackJsonIn *in, ClackJsonIn *part, bool ok, bool outside) {
    if (!ok) {
        ClackString msg = part->error;
        part->error = (ClackString){0};
        if (outside) clack_jr_outside(in, msg); else clack_jr_error(in, msg);
        if (part->line) { in->line = part->line; in->column = part->column; }
    }
    clack_jr_free(part);
    return ok;
}
void clack_jr_free(ClackJsonIn *in) {
    free(in->scratch);
    in->scratch = NULL;
    clack_str_drop(&in->error);
}

static void sha256_blocks(ClackSha256Ctx *ctx, const uint8_t *block, size_t count) {
    clack_sha_blocks(ctx->state, block, count);
}

void clack_sha256_init(ClackSha256Ctx *ctx) {
    static const uint32_t iv[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    memcpy(ctx->state, iv, sizeof iv);
    ctx->bitlen = ctx->buflen = 0;
}

void clack_sha256_update(ClackSha256Ctx *ctx, const uint8_t *data, size_t len) {
    REQUIRE(len <= (UINT64_MAX - ctx->bitlen) / 8, "SHA-256 message too long");
    ctx->bitlen += (uint64_t)len * 8;
    if (!len) return;
    if (ctx->buflen) {
        size_t n = 64 - ctx->buflen;
        if (n > len) n = len;
        memcpy(ctx->buf + ctx->buflen, data, n);
        ctx->buflen += n;
        if (ctx->buflen < 64) return;
        sha256_blocks(ctx, ctx->buf, 1);
        data += n;
        len -= n;
    }
    if (len >= 64) {
        sha256_blocks(ctx, data, len / 64);
        data += len & ~(size_t)63;
        len &= 63;
    }
    if (len) memcpy(ctx->buf, data, len);
    ctx->buflen = len;
}

void clack_sha256_final(ClackSha256Ctx *ctx, uint8_t out[32]) {
    size_t n = ctx->buflen;
    ctx->buf[n++] = 0x80;
    if (n > 56) {
        memset(ctx->buf + n, 0, 64 - n);
        sha256_blocks(ctx, ctx->buf, 1);
        n = 0;
    }
    memset(ctx->buf + n, 0, 56 - n);
    for (unsigned i = 0; i < 8; ++i) ctx->buf[63 - i] = (uint8_t)(ctx->bitlen >> (8 * i));
    sha256_blocks(ctx, ctx->buf, 1);
    for (unsigned i = 0; i < 32; ++i) out[i] = (uint8_t)(ctx->state[i / 4] >> (24 - 8 * (i % 4)));
}

static ClackString sha256_digest(ClackSha256Ctx *ctx) {
    uint8_t hash[32];
    clack_sha256_final(ctx, hash);
    return clack_hex_encode(hash, sizeof hash);
}

ClackString clack_sha256_hex(const uint8_t *data, size_t len) {
#ifdef __APPLE__
    /* CommonCrypto's one-shot length is only 32 bits. On ARM the inline
     * hardware path avoids substantial setup overhead for short inputs. */
#ifdef CLACK_SHA_ARM
    bool use_commoncrypto = len >= 256 && len <= UINT32_MAX;
#else
    bool use_commoncrypto = len <= UINT32_MAX;
#endif
    if (use_commoncrypto) {
        uint8_t hash[CC_SHA256_DIGEST_LENGTH];
        CC_SHA256(data, (CC_LONG)len, hash);
        return clack_hex_encode(hash, sizeof hash);
    }
#endif
    ClackSha256Ctx ctx;
    clack_sha256_init(&ctx);
    clack_sha256_update(&ctx, data, len);
    return sha256_digest(&ctx);
}

ClackString clack_sha256_str(ClackString s) { return clack_sha256_hex((const uint8_t *)s.data, s.len); }

/* Hex and RFC 4648 base64. Reject stray padding and nonzero unused bits. */
ClackString clack_hex_encode(const uint8_t *data, size_t len) {
    ClackString out = str_buffer(size_mul(len, 2));
    size_t i = 0;
#ifdef CLACK_NEON
    const uint8x16_t digits = vld1q_u8((const uint8_t *)"0123456789abcdef");
    for (; len - i >= 16; i += 16) {
        uint8x16_t bytes = vld1q_u8(data + i);
        uint8x16x2_t hex;
        hex.val[0] = vqtbl1q_u8(digits, vshrq_n_u8(bytes, 4));
        hex.val[1] = vqtbl1q_u8(digits, vandq_u8(bytes, vdupq_n_u8(15)));
        vst2q_u8((uint8_t *)out.data + 2 * i, hex);
    }
#endif
    for (; i < len; ++i) memcpy(out.data + 2 * i, HEX2 + 2 * data[i], 2);
    out.len = 2 * len;
    out.data[out.len] = 0;
    return out;
}

ClackVec clack_hex_decode(ClackString s, bool *ok_out) {
    if (ok_out) *ok_out = false;
    if (s.len % 2) return clack_vec_new(1);
    ClackVec out = clack_vec_with_cap(1, s.len / 2);
    for (size_t i = 0; i < out.cap * 2; i += 2) {
        int a = hex_digit(s.data[i]), b = hex_digit(s.data[i + 1]);
        if (a < 0 || b < 0) { clack_vec_drop(&out); return out; }
        out.data[out.len++] = (uint8_t)(16 * a + b);
    }
    if (ok_out) *ok_out = true;
    return out;
}

static const char b64_digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

ClackString clack_base64_encode(const uint8_t *data, size_t len) {
    ClackString out = str_buffer(size_mul(size_add(len, 2) / 3, 4));
    for (size_t i = 0; i < len; i += 3) {
        size_t n = len - i;
        uint32_t x = (uint32_t)data[i] << 16;
        if (n > 1) x |= (uint32_t)data[i + 1] << 8;
        if (n > 2) x |= data[i + 2];
        out.data[out.len++] = b64_digits[x >> 18];
        out.data[out.len++] = b64_digits[(x >> 12) & 63];
        out.data[out.len++] = n > 1 ? b64_digits[(x >> 6) & 63] : '=';
        out.data[out.len++] = n > 2 ? b64_digits[x & 63] : '=';
    }
    out.data[out.len] = 0;
    return out;
}

ClackVec clack_base64_decode(ClackString s, bool *ok_out) {
    if (ok_out) *ok_out = false;
    if (s.len % 4) return clack_vec_new(1);
    ClackVec out = clack_vec_with_cap(1, s.len / 4 * 3);
    if (!out.cap) {
        if (ok_out) *ok_out = true;
        return out;
    }
    size_t n = s.len;
    if (n && s.data[n - 1] == '=') --n;
    if (n && s.data[n - 1] == '=') --n;
    unsigned bits = 0;
    uint32_t x = 0;
    for (size_t i = 0; i < n; ++i) {
        const char *p = memchr(b64_digits, s.data[i], 64);
        if (!p) { clack_vec_drop(&out); return out; }
        x = (x << 6) | (uint32_t)(p - b64_digits);
        bits += 6;
        if (bits >= 8) { bits -= 8; out.data[out.len++] = (uint8_t)(x >> bits); }
    }
    if (x & ((1u << bits) - 1)) clack_vec_drop(&out);
    else if (ok_out) *ok_out = true;
    return out;
}

/* OS interfaces reject embedded NULs. A zero-initialized empty string is
 * accepted as an empty optional argument. */
static bool os_string(ClackString s) { return !s.len || (s.data && !memchr(s.data, 0, s.len)); }
static bool path_ok(ClackString p) {
    if (p.len && os_string(p)) return true;
    errno = EINVAL;
    return false;
}

static bool fs_error(ClackString *err_out, const char *what, ClackString path) {
    int code = errno;
    if (err_out) {
        int shown = path.len > 4096 ? 4096 : (int)path.len;
        *err_out = clack_str_fmt("%s '%.*s': %s", what, shown, shown && path.data ? path.data : "", strerror(code));
    }
    errno = code;
    return false;
}

#ifdef CLACK_OS_WINDOWS
#define PATH_SEP '\\'
static bool is_sep(char c) { return c == '/' || c == '\\'; }

static wchar_t *win_wide(ClackString s) { return win_wider(s.data, s.len); }  /* clack_free() */
static ClackString win_utf8(const wchar_t *s) { return s ? win_text(s, -1) : clack_str_new(); }
static void win_errno(DWORD code) {
    switch (code) {
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: errno = ENOENT; break;
    case ERROR_FILE_EXISTS: case ERROR_ALREADY_EXISTS: errno = EEXIST; break;
    case ERROR_ACCESS_DENIED: case ERROR_SHARING_VIOLATION: errno = EACCES; break;
    case ERROR_DISK_FULL: errno = ENOSPC; break;
    case ERROR_INVALID_NAME: errno = EINVAL; break;
    default: errno = EIO;
    }
}
#else
#define PATH_SEP '/'
static bool is_sep(char c) { return c == '/'; }
#endif

static size_t path_root(ClackString s) {
#ifdef CLACK_OS_WINDOWS
    if (s.len >= 2 && s.data[1] == ':') return s.len >= 3 && is_sep(s.data[2]) ? 3 : 2;
    if (s.len >= 2 && is_sep(s.data[0]) && is_sep(s.data[1])) {
        size_t i = 2;
        while (i < s.len && !is_sep(s.data[i])) ++i;
        if (i < s.len) ++i;
        while (i < s.len && !is_sep(s.data[i])) ++i;
        return i;
    }
#endif
    return s.len && is_sep(s.data[0]) ? 1 : 0;
}

ClackString clack_path_join(ClackString a, ClackString b) {
    if (!a.len || path_root(b)) return clack_str_clone(b);
    ClackString result = clack_str_clone(a);
    if (b.len && !is_sep(a.data[a.len - 1])) clack_str_push_char(&result, PATH_SEP);
    clack_str_push_str(&result, b);
    return result;
}

static size_t path_end(ClackString p) {
    size_t end = p.len, root = path_root(p);
    while (end > root && is_sep(p.data[end - 1])) --end;
    return end;
}

static size_t file_start(ClackString p) {
    size_t i = path_end(p), root = path_root(p);
    while (i > root && !is_sep(p.data[i - 1])) --i;
    return i;
}

ClackString clack_path_parent(ClackString p) {
    size_t i = file_start(p), root = path_root(p);
    while (i > root && is_sep(p.data[i - 1])) --i;
    return i ? clack_str_slice(p, 0, i) : clack_str_from_cstr(".");
}

ClackString clack_path_file_name(ClackString p) { return clack_str_slice(p, file_start(p), path_end(p)); }

static size_t extension_dot(ClackString p) {
    size_t start = file_start(p), end = path_end(p);
    if (end - start == 2 && !memcmp(p.data + start, "..", 2)) return end;
    for (size_t i = end; i > start + 1; --i) if (p.data[i - 1] == '.') return i - 1;
    return end;
}

ClackString clack_path_extension(ClackString p) {
    size_t i = extension_dot(p), end = path_end(p);
    return i == end ? clack_str_new() : clack_str_slice(p, i + 1, end);
}

ClackString clack_path_stem(ClackString p) { return clack_str_slice(p, file_start(p), extension_dot(p)); }

static FILE *open_file(ClackString path, bool write_mode) {
    if (!path_ok(path)) return NULL;
#ifdef CLACK_OS_WINDOWS
    wchar_t *name = win_path(path);
    if (!name) return NULL;
    FILE *f = _wfopen(name, write_mode ? L"wb" : L"rb");
    free(name);
    return f;
#else
    ClackCStr cs;
    if (!clack_cstr_open(&cs, path)) { errno = EINVAL; return NULL; }
    FILE *f = fopen(cs.p, write_mode ? "wb" : "rb");
    clack_cstr_close(&cs);
    return f;
#endif
}

static bool read_stream(FILE *f, ClackString *str, ClackSha256Ctx *hash) {
    size_t n;
    if (hash) {
        uint8_t buf[65536];
        while ((n = fread(buf, 1, sizeof buf, f)) != 0) clack_sha256_update(hash, buf, n);
        return !ferror(f);
    }
    size_t room = 16384;
#ifndef CLACK_OS_WINDOWS
    struct stat st;
    if (!fstat(fileno(f), &st) && S_ISREG(st.st_mode) && st.st_size > 0 && (uintmax_t)st.st_size < SIZE_MAX / 2) room = (size_t)st.st_size + 1;
#endif
    for (;;) {  /* straight into the string; one byte more than the file has shows that it ended */
        if (str->cap - str->len < room) str_room(str, str->cap ? growth(str->cap, size_add(str->len, room)) : size_add(str->len, room));
        n = fread(str->data + str->len, 1, str->cap - str->len, f);
        str->len += n;
        str->data[str->len] = 0;
        if (!n) break;
        room = 4096;
        if (str->len < str->cap && feof(f)) break;
    }
    return !ferror(f);
}

ClackString clack_sha256_file(ClackString path, bool *ok_out) {
    ClackSha256Ctx ctx;
    clack_sha256_init(&ctx);
    FILE *f = open_file(path, false);
    bool ok = f && read_stream(f, NULL, &ctx);
    if (f && fclose(f)) ok = false;
    if (ok_out) *ok_out = ok;
    return ok ? sha256_digest(&ctx) : clack_str_new();
}

ClackString clack_io_read_stdin(void) {
    ClackString out = clack_str_new();
    read_stream(stdin, &out, NULL);
    return out;
}

/* As in Rust, SIGPIPE is ignored from the start, and a write to a pipe that nobody reads gives an error. What `println!` writes has nobody to
 * give it to: there the signal ends the program after all, so that `program | head -1` comes to an end, unless it was ignored before
 * or the program has a handler for it. */
#if defined(CLACK_OS_WINDOWS) || defined(__wasm__)
static void nobody_reads(FILE *f) { (void)f; }
static void ignore_sigpipe(void) {}
#else
static bool sigpipe_ends;
static void nobody_reads(FILE *f) {
    if (!ferror(f)) return;
    bool ends = errno == EPIPE && sigpipe_ends; struct sigaction now;
    /* A program that has given SIGPIPE a handler of its own since then has said what happens, and it goes on. */
    if (ends && !sigaction(SIGPIPE, NULL, &now) && now.sa_handler == SIG_IGN) { signal(SIGPIPE, SIG_DFL); raise(SIGPIPE); }
    clearerr(f);
}
/* What was printed last is written when the program ends: the same goes for that. Not if a thread is busy printing. */
static void last_words(void) {
    if (ftrylockfile(stdout)) return;
    if (fflush(stdout)) nobody_reads(stdout);
    funlockfile(stdout);
}
#ifdef __linux__
extern int __cxa_atexit(void (*)(void *), void *, void *);
static void last_words_of(void *none) { (void)none; last_words(); }
#endif
static void ignore_sigpipe(void) {
    struct sigaction was;
    if (sigaction(SIGPIPE, NULL, &was) || was.sa_handler != SIG_DFL) return;
    sigpipe_ends = true;
    signal(SIGPIPE, SIG_IGN);
#ifdef __linux__
    __cxa_atexit(last_words_of, NULL, NULL);  /* glibc has no `atexit` in the library itself, which is what Clack links with */
#else
    atexit(last_words);
#endif
}
#endif
void clack_io_print(ClackString s) { if (s.len) { fwrite(s.data, 1, s.len, stdout); nobody_reads(stdout); } }
void clack_io_println(ClackString s) { clack_io_print(s); fputc('\n', stdout); nobody_reads(stdout); }
void clack_io_eprint(ClackString s) { flush_stdout_safe(); if (s.len) { fwrite(s.data, 1, s.len, stderr); nobody_reads(stderr); } }
void clack_io_eprintln(ClackString s) { clack_io_eprint(s); fputc('\n', stderr); nobody_reads(stderr); }
void clack_io_flush(void) { fflush(stdout); fflush(stderr); }

#ifdef CLACK_OS_WINDOWS
/* C's own stdin reads what is typed in the console's old character set. */
static int next_typed(void) {
    static char typed[4096]; static int64_t at, n; DWORD mode;
    if (at < n) return (uint8_t)typed[at++];
    if (!GetConsoleMode(win_handle(0), &mode)) return fgetc(stdin);
    at = 0; n = win_read_console(win_handle(0), typed, sizeof typed);
    return n > 0 ? (uint8_t)typed[at++] : EOF;
}
#define lock_typed() ((void)0)
#define unlock_typed() ((void)0)
#elif defined(__wasm__)
#define next_typed() fgetc(stdin)
#define lock_typed() ((void)0)
#define unlock_typed() ((void)0)
#else  /* one lock for a line, not one for each of its bytes */
#define next_typed() getc_unlocked(stdin)
#define lock_typed() flockfile(stdin)
#define unlock_typed() funlockfile(stdin)
#endif
bool clack_io_read_line(ClackString *out) {
    if (!out) return false;
    *out = (ClackString){0};
    int c;
    char some[1024];
    size_t n = 0;
    lock_typed();
    while ((c = next_typed()) != EOF && c != '\n') {
        some[n++] = (char)c;
        if (n == sizeof some) { clack_str_push_len(out, some, n); n = 0; }
    }
    unlock_typed();
    if (n) clack_str_push_len(out, some, n);
    if (c == EOF) return out->len != 0;
    if (!out->len) *out = clack_str_new();
    else if (out->data[out->len - 1] == '\r') out->data[--out->len] = 0;
    return true;
}

static bool terminal(int fd) {
#ifdef CLACK_OS_WINDOWS
    return _isatty(fd) != 0;
#else
    return isatty(fd) != 0;
#endif
}
bool clack_io_is_tty(void) { return terminal(0); }
bool clack_io_stdout_is_tty(void) { return terminal(1); }
bool clack_io_stderr_is_tty(void) { return terminal(2); }

bool clack_fs_read_to_string(ClackString path, ClackString *out, ClackString *err_out) {
    FILE *f = open_file(path, false);
    if (!f) return fs_error(err_out, "open", path);
    ClackString s = clack_str_new();
    bool ok = read_stream(f, &s, NULL);
    if (fclose(f)) ok = false;
    if (ok && out) *out = s;
    else clack_str_drop(&s);
    return ok || fs_error(err_out, "read", path);
}

bool clack_fs_read_bytes(ClackString path, ClackVec *out, ClackString *err_out) {
    ClackString s;
    if (!clack_fs_read_to_string(path, &s, err_out)) return false;
    if (out) {
        ClackVec bytes = {(uint8_t *)s.data, s.len, s.cap, 1};
        *out = bytes;
    } else clack_str_drop(&s);
    return true;
}

bool clack_fs_read_range(ClackString path, int64_t offset, int64_t max_bytes, ClackVec *out, ClackString *err_out) {
    if (offset < 0 || max_bytes < 0) { if (err_out) *err_out = clack_str_from_cstr("read_range offset and max_bytes must be non-negative"); return false; }
    FILE *f = open_file(path, false);
    if (!f) return fs_error(err_out, "open", path);
    if (max_bytes == 0) { fclose(f); if (out) *out = clack_vec_new(1); return true; }
#ifdef CLACK_OS_WINDOWS
    if (offset > 0 && _fseeki64(f, offset, SEEK_SET) != 0) { fclose(f); return fs_error(err_out, "seek", path); }
#elif defined(__wasm__) || defined(__wasi__)
    if (offset > 0 && lseek(fileno(f), (off_t)offset, SEEK_SET) < 0) { fclose(f); return fs_error(err_out, "seek", path); }
#else
    if (offset > 0 && fseeko(f, (off_t)offset, SEEK_SET) != 0) { fclose(f); return fs_error(err_out, "seek", path); }
#endif
    size_t want = (size_t)max_bytes;
    size_t init_cap = want < 65536u ? want : 65536u;
    ClackVec buf = clack_vec_with_cap(1, init_cap);
    size_t total = 0;
    while (total < want) {
        size_t chunk = want - total;
        if (chunk > 65536u) chunk = 65536u;
        if (buf.cap - total < chunk) {
            size_t next = buf.cap ? buf.cap * 2 : 65536u;
            while (next < total + chunk) next = next < want ? (next * 2 < want ? next * 2 : want) : want;
            buf.data = clack_realloc(buf.data, next);
            buf.cap = next;
        }
        size_t n = fread((uint8_t *)buf.data + total, 1, chunk, f);
        total += n;
        if (n < chunk) {
            if (ferror(f)) { fclose(f); clack_vec_drop(&buf); return fs_error(err_out, "read", path); }
            break;
        }
    }
    fclose(f);
    buf.len = total;
    if (out) *out = buf; else clack_vec_drop(&buf);
    return true;
}

static bool write_and_close(FILE *f, ClackString content) {
    bool ok = !content.len || fwrite(content.data, 1, content.len, f) == content.len;
    if (fclose(f)) ok = false;
    return ok;
}

bool clack_fs_write_str(ClackString path, ClackString content, ClackString *err_out) {
    FILE *f = open_file(path, true);
    if (!f) return fs_error(err_out, "open", path);
    return write_and_close(f, content) || fs_error(err_out, "write", path);
}

bool clack_fs_append_str(ClackString path, ClackString content, ClackString *err_out) {
    if (!path_ok(path)) return fs_error(err_out, "append", path);
#ifdef CLACK_OS_WINDOWS
    wchar_t *name = win_path(path);
    if (!name) return fs_error(err_out, "append", path);
    FILE *f = _wfopen(name, L"ab");
    free(name);
    if (!f) return fs_error(err_out, "append", path);
    return write_and_close(f, content) || fs_error(err_out, "append", path);
#else
    ClackCStr cs;
    if (!clack_cstr_open(&cs, path)) { errno = EINVAL; return fs_error(err_out, "append", path); }
    int fd = open(cs.p, O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW, 0600);
    clack_cstr_close(&cs);
    if (fd < 0) return fs_error(err_out, "append", path);
    size_t sent = 0;
    bool ok = true;
    while (sent < content.len) {
        ssize_t n = write(fd, content.data + sent, content.len - sent);
        if (n < 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        sent += (size_t)n;
    }
    if (close(fd) != 0) ok = false;
    return ok || fs_error(err_out, "append", path);
#endif
}

bool clack_fs_rename(ClackString src, ClackString dst, ClackString *err_out) {
    bool ok = false;
    if (path_ok(src) && path_ok(dst)) {
#ifdef CLACK_OS_WINDOWS
        wchar_t *from = win_path(src), *to = win_path(dst);
        if (from && to) {
            ok = MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
            if (!ok) win_errno(GetLastError());
        }
        free(from);
        free(to);
#else
        ClackCStr from_c, to_c;
        if (clack_cstr_open(&from_c, src)) {
            if (clack_cstr_open(&to_c, dst)) {
                ok = rename(from_c.p, to_c.p) == 0;
                clack_cstr_close(&to_c);
            } else errno = EINVAL;
            clack_cstr_close(&from_c);
        } else errno = EINVAL;
#endif
    }
    return ok || fs_error(err_out, "rename to", dst);
}

bool clack_fs_remove_file(ClackString path, ClackString *err_out) {
    bool ok = false;
    if (path_ok(path)) {
#ifdef CLACK_OS_WINDOWS
        wchar_t *name = win_path(path);
        if (name) {
            ok = DeleteFileW(name) != 0;
            if (!ok) win_errno(GetLastError());
            free(name);
        }
#else
        ClackCStr cs;
        if (clack_cstr_open(&cs, path)) {
            ok = unlink(cs.p) == 0;
            clack_cstr_close(&cs);
        } else errno = EINVAL;
#endif
    }
    return ok || fs_error(err_out, "remove file", path);
}

#ifdef __linux__
int mkostemp(char *name, int how);  /* its headers have it only where _GNU_SOURCE is asked for */
#endif
static bool write_atomic_mode(ClackString path, ClackString content, bool have_mode, unsigned mode, ClackString *err_out) {
    (void)have_mode; (void)mode;
    if (!path_ok(path)) return fs_error(err_out, "atomic write", path);
    ClackString dir = clack_path_parent(path);
    if (!is_sep(dir.data[dir.len - 1])) clack_str_push_char(&dir, PATH_SEP);
    ClackString temp;
    bool created = false, ok = false;
#ifdef CLACK_OS_WINDOWS
    temp = clack_str_new();
    for (unsigned attempt = 0; attempt < 128; ++attempt) {
        clack_str_drop(&temp);
        temp = clack_str_fmt("%s.clack-%lu-%lu-%u.tmp", dir.data,
                             (unsigned long)GetCurrentProcessId(), (unsigned long)GetTickCount(), attempt);
        wchar_t *name = win_path(temp);
        if (!name) break;
        HANDLE h = CreateFileW(name, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        DWORD code = GetLastError();
        free(name);
        if (h == INVALID_HANDLE_VALUE) {
            win_errno(code);
            if (code == ERROR_FILE_EXISTS || code == ERROR_ALREADY_EXISTS) continue;
            break;
        }
        created = true;
        size_t i = 0;
        while (i < content.len) {
            DWORD n = content.len - i > 65536 ? 65536 : (DWORD)(content.len - i), sent;
            if (!WriteFile(h, content.data + i, n, &sent, NULL) || !sent) break;
            i += sent;
        }
        ok = i == content.len && FlushFileBuffers(h);
        if (!CloseHandle(h)) ok = false;
        if (!ok) errno = EIO;
        break;
    }
#else
    temp = clack_str_fmt("%s.clack-XXXXXX", dir.data);
    int fd = mkostemp(temp.data, O_CLOEXEC);
    if (fd >= 0) {
        created = true;
        FILE *f = fdopen(fd, "wb");
        if (f) {
            ok = !content.len || fwrite(content.data, 1, content.len, f) == content.len;
            if (ok && have_mode && fchmod(fd, (mode_t)mode) != 0 && errno != ENOSYS) ok = false;
            if (ok && fflush(f) != 0) ok = false;
            if (ok && fsync(fileno(f)) != 0 && errno != EINVAL && errno != EROFS) ok = false;
            if (fclose(f) != 0) ok = false;
        } else close(fd);
    }
#endif
    if (ok) ok = clack_fs_rename(temp, path, err_out);
    else fs_error(err_out, "write temporary file for", path);
    if (!ok && created) clack_fs_remove_file(temp, NULL);
    clack_str_drop(&temp);
    clack_str_drop(&dir);
    return ok;
}

bool clack_fs_write_atomic(ClackString path, ClackString content, ClackString *err_out) {
    return write_atomic_mode(path, content, false, 0, err_out);
}

static size_t line_at(const char *b, size_t off) { size_t n = 1; for (size_t i = 0; i < off; ++i) n += b[i] == '\n'; return n; }

bool clack_fs_replace_once(ClackString path, ClackString old_t, ClackString new_t, ClackString *err_out) {
    if (!old_t.len) { if (err_out) *err_out = clack_str_fmt("%.*s: replace_once search text must not be empty", (int)path.len, path.data ? path.data : ""); return false; }
    ClackString src = {0};
    if (!clack_fs_read_to_string(path, &src, err_out)) return false;
    size_t n = 0, first = 0, pos = 0, ls[5] = {0};
    for (size_t at; (at = find_from(src, old_t, pos)) != SIZE_MAX; pos = at + old_t.len) {
        if (!n) first = at;
        if (n < 5) ls[n] = line_at(src.data, at);
        ++n;
    }
    if (n != 1) {
        if (err_out) {
            if (!n) {
                const char *p = old_t.data, *e = p + old_t.len;
                size_t hint = 0;
                while (p < e) {
                    const char *nl = memchr(p, '\n', (size_t)(e - p)), *ts = p, *te = nl ? nl : e;
                    while (ts < te && (*ts == ' ' || *ts == '\t' || *ts == '\r')) ++ts;
                    while (te > ts && (te[-1] == ' ' || te[-1] == '\t' || te[-1] == '\r')) --te;
                    if (te > ts) { ClackString k = {(char *)ts, (size_t)(te - ts), 0}; size_t at = find_from(src, k, 0); if (at != SIZE_MAX) hint = line_at(src.data, at); break; }
                    p = nl ? nl + 1 : e;
                }
                *err_out = hint ? clack_str_fmt("%.*s: replace_once expected 1 match, found 0 (first line at line %zu)", (int)path.len, path.data ? path.data : "", hint)
                                : clack_str_fmt("%.*s: replace_once expected 1 match, found 0", (int)path.len, path.data ? path.data : "");
            } else {
                ClackString m = clack_str_fmt("%.*s: replace_once expected 1 match, found %zu (lines %zu", (int)path.len, path.data ? path.data : "", n, ls[0]);
                for (size_t i = 1; i < (n < 5 ? n : 5); ++i) { ClackString q = clack_str_fmt(", %zu", ls[i]); clack_str_push_len(&m, q.data, q.len); clack_str_drop(&q); }
                if (n > 5) clack_str_push_len(&m, ", ...", 5);
                clack_str_push_char(&m, ')');
                *err_out = m;
            }
        }
        clack_str_drop(&src);
        return false;
    }
    ClackString resolved = {0};
    ClackString target = path;
    if (clack_fs_is_symlink(path)) {
        resolved = clack_fs_canonicalize(path);
        if (resolved.len) target = resolved;
    }
    bool hm = false; unsigned mode = 0;
#if !defined(CLACK_OS_WINDOWS) && !defined(__wasm__)
    ClackCStr cs;
    if (clack_cstr_open(&cs, target)) {
        struct stat st;
        if (stat(cs.p, &st) == 0) { hm = true; mode = (unsigned)(st.st_mode & 07777); }
        clack_cstr_close(&cs);
    }
#endif
    ClackString out = clack_str_with_cap(src.len - old_t.len + new_t.len);
    if (first) clack_str_push_len(&out, src.data, first);
    if (new_t.len) clack_str_push_len(&out, new_t.data, new_t.len);
    if (first + old_t.len < src.len) clack_str_push_len(&out, src.data + first + old_t.len, src.len - first - old_t.len);
    clack_str_drop(&src);
    bool ok = write_atomic_mode(target, out, hm, mode, err_out);
    clack_str_drop(&out);
    if (resolved.data) clack_str_drop(&resolved);
    return ok;
}

/* Return a path's kind and, optionally, byte length. Do not follow links
 * during recursive deletion. */
typedef enum { FS_MISSING, FS_OTHER, FS_DIR, FS_FILE, FS_LINK, FS_DIR_LINK } FsKind;

static FsKind fs_kind(ClackString path, bool follow, int64_t *size) {
    if (!path_ok(path)) return FS_MISSING;
#ifdef CLACK_OS_WINDOWS
    wchar_t *name = win_path(path);
    if (!name) return FS_MISSING;
    WIN32_FILE_ATTRIBUTE_DATA info;
    BOOL ok = GetFileAttributesExW(name, GetFileExInfoStandard, &info);
    if (!ok) win_errno(GetLastError());
    free(name);
    if (!ok) return FS_MISSING;
    bool dir = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (!follow && (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) return dir ? FS_DIR_LINK : FS_LINK;
    uint64_t bytes = ((uint64_t)info.nFileSizeHigh << 32) | info.nFileSizeLow;
    if (size && bytes <= INT64_MAX) *size = (int64_t)bytes;
    return dir ? FS_DIR : FS_FILE;
#else
    ClackCStr cs;
    if (!clack_cstr_open(&cs, path)) { errno = EINVAL; return FS_MISSING; }
    struct stat st;
    int st_rc = follow ? stat(cs.p, &st) : lstat(cs.p, &st);
    clack_cstr_close(&cs);
    if (st_rc != 0) return FS_MISSING;
    if (size) *size = st.st_size;
    if (S_ISDIR(st.st_mode)) return FS_DIR;
    if (S_ISREG(st.st_mode)) return FS_FILE;
    if (S_ISLNK(st.st_mode)) return FS_LINK;
    return FS_OTHER;
#endif
}

bool clack_fs_exists(ClackString p) { return fs_kind(p, true, NULL) != FS_MISSING; }
bool clack_fs_is_dir(ClackString p) { return fs_kind(p, true, NULL) == FS_DIR; }
bool clack_fs_is_file(ClackString p) { return fs_kind(p, true, NULL) == FS_FILE; }
bool clack_fs_is_symlink(ClackString p) { FsKind k = fs_kind(p, false, NULL); return k == FS_LINK || k == FS_DIR_LINK; }
int64_t clack_fs_file_size(ClackString path) {
    int64_t size = -1;
    return fs_kind(path, true, &size) == FS_FILE ? size : -1;
}

static bool mkdir_one(ClackString p) {
#ifdef CLACK_OS_WINDOWS
    wchar_t *name = win_path(p);
    if (!name) return false;
    int rc = _wmkdir(name);
    free(name);
#else
    ClackCStr cs;
    if (!clack_cstr_open(&cs, p)) { errno = EINVAL; return false; }
    int rc = mkdir(cs.p, 0777);
    clack_cstr_close(&cs);
#endif
    return !rc || (errno == EEXIST && clack_fs_is_dir(p));
}

bool clack_fs_create_dir_all(ClackString path, ClackString *err_out) {
    if (!path_ok(path)) return fs_error(err_out, "create directory", path);
    size_t root = path_root(path);
    ClackString p = clack_str_slice(path, 0, path_end(path));
    bool ok = true;
    for (size_t i = root; i < p.len && ok; ++i) {
        if (!is_sep(p.data[i]) || i == root || is_sep(p.data[i - 1])) continue;
        char sep = p.data[i];
        p.data[i] = 0;
        ClackString prefix = {p.data, i, i};
        ok = mkdir_one(prefix);
        p.data[i] = sep;
    }
    if (ok) ok = p.len == root ? clack_fs_is_dir(p) : mkdir_one(p);
    if (!ok) fs_error(err_out, "create directory", path);
    clack_str_drop(&p);
    return ok;
}

static int str_compare(const void *a, const void *b) {
    return clack_str_cmp(*(const ClackString *)a, *(const ClackString *)b);
}

/* The text of the error that the last call left in errno. */
ClackString clack_fs_failed(const char *what, ClackString path) { ClackString err = {0}; fs_error(&err, what, path); return err; }

ClackVec clack_fs_read_dir(ClackString path, bool *ok_out) {
    ClackVec names = clack_vec_new(sizeof(ClackString));
    if (ok_out) *ok_out = false;
    if (!path_ok(path)) return names;
    bool ok = false;
#ifdef CLACK_OS_WINDOWS
    ClackString pattern = clack_str_clone(path);
    if (!is_sep(pattern.data[pattern.len - 1])) clack_str_push_char(&pattern, PATH_SEP);
    clack_str_push_char(&pattern, '*');
    wchar_t *wide = win_path(pattern);
    clack_str_drop(&pattern);
    if (!wide) return names;
    WIN32_FIND_DATAW entry;
    HANDLE h = FindFirstFileW(wide, &entry);
    DWORD code = GetLastError();
    free(wide);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(entry.cFileName, L".") && wcscmp(entry.cFileName, L".."))
                push_string(&names, win_utf8(entry.cFileName));
        } while (FindNextFileW(h, &entry));
        code = GetLastError();
        ok = code == ERROR_NO_MORE_FILES;
        FindClose(h);
    } else if (code == ERROR_FILE_NOT_FOUND) ok = clack_fs_is_dir(path);
    if (!ok) win_errno(code);
#else
    ClackCStr cs;
    if (!clack_cstr_open(&cs, path)) { errno = EINVAL; return names; }
    DIR *dir = opendir(cs.p);
    clack_cstr_close(&cs);
    if (!dir) return names;
    for (;;) {
        errno = 0;
        struct dirent *e = readdir(dir);
        if (!e) { ok = !errno; break; }
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
            push_string(&names, clack_str_from_cstr(e->d_name));
    }
    int saved = errno;
    closedir(dir);
    errno = saved;
#endif
    if (!ok) drop_strings(&names);
    if (names.len > 1) qsort(names.data, names.len, names.elem_size, str_compare);
    if (ok_out) *ok_out = ok;
    return names;
}

/* The paths of all that is in a folder, and in the folders in it, in the order of their bytes: a folder comes before what is in it. Links are
 * named and never followed, also where one takes the place of a folder meanwhile. */
enum { WALK_DEPTH = 256, WALK_MOST = 1000000 };
#if defined(CLACK_OS_WINDOWS) || defined(__wasm__)
typedef struct { ClackString path; unsigned depth; } WalkDir;
static bool walk_one(const WalkDir *in, ClackVec *dirs, ClackVec *out, const char **bound) {
    bool ok;
    ClackVec names = clack_fs_read_dir(in->path, &ok);
    for (size_t i = 0; ok && i < names.len; ++i) {
        ClackString path = clack_path_join(in->path, ((ClackString *)names.data)[i]);
        bool dir = fs_kind(path, false, NULL) == FS_DIR;
        if (out->len >= WALK_MOST) *bound = "more than 1000000 entries";
        else if (dir && in->depth >= WALK_DEPTH) *bound = "folders more than 256 deep";
        else if (dir) clack_vec_push_raw(dirs, &(WalkDir){clack_str_clone(path), in->depth + 1});
        push_string(out, path);
        ok = !*bound;
    }
    int saved = errno;
    drop_strings(&names);
    errno = saved;
    return ok;
}
#else
/* Traverse strictly relative to open parent dirfds via openat(..., O_NOFOLLOW) so a symlink swap
 * of any ancestor directory during traversal cannot escape the tree. */
static bool walk_posix(int fd, ClackString dir_path, unsigned depth, ClackVec *out, const char **bound, ClackString *err_path) {
    for (;;) {
        DIR *list = fdopendir(fd);
        if (!list) {
            int saved = errno;
            close(fd);
            *err_path = dir_path;
            errno = saved;
            return false;
        }
        int dfd = dirfd(list);
        ClackVec subs = clack_vec_new(sizeof(ClackString));
        bool ok = true;
        for (struct dirent *e; ok; ) {
            errno = 0;
            if (!(e = readdir(list))) { ok = !errno; break; }
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            ClackString name = (ClackString){e->d_name, strlen(e->d_name), 0};
            ClackString child_path = clack_path_join(dir_path, name);
            bool dir = e->d_type == DT_DIR;
            if (e->d_type == DT_UNKNOWN) {
                struct stat st;
                dir = fstatat(dfd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISDIR(st.st_mode);
            }
            if (out->len >= WALK_MOST) *bound = "more than 1000000 entries";
            else if (dir && depth >= WALK_DEPTH) *bound = "folders more than 256 deep";
            else if (dir) push_string(&subs, clack_str_from_len(name.data, name.len));
            push_string(out, child_path);
            ok = !*bound;
        }
        if (!ok) {
            int saved = errno;
            closedir(list);
            drop_strings(&subs);
            *err_path = dir_path;
            errno = saved;
            return false;
        }
        if (subs.len == 0) {
            closedir(list);
            clack_vec_drop(&subs);
            clack_str_drop(&dir_path);
            return true;
        }
        ClackString *names = (ClackString *)subs.data;
        for (size_t i = 0; i + 1 < subs.len; ++i) {
            ClackString child_path = clack_path_join(dir_path, names[i]);
            int cfd = openat(dfd, names[i].data, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (cfd < 0) {
                int saved = errno;
                closedir(list);
                drop_strings(&subs);
                clack_str_drop(&dir_path);
                *err_path = child_path;
                errno = saved;
                return false;
            }
            if (!walk_posix(cfd, child_path, depth + 1, out, bound, err_path)) {
                int saved = errno;
                closedir(list);
                drop_strings(&subs);
                clack_str_drop(&dir_path);
                errno = saved;
                return false;
            }
        }
        ClackString last_name = names[subs.len - 1];
        ClackString last_path = clack_path_join(dir_path, last_name);
        int last_fd = openat(dfd, last_name.data, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        int saved = errno;
        closedir(list);
        drop_strings(&subs);
        clack_str_drop(&dir_path);
        if (last_fd < 0) {
            *err_path = last_path;
            errno = saved;
            return false;
        }
        fd = last_fd;
        dir_path = last_path;
        depth += 1;
    }
}
#endif
bool clack_fs_walk(ClackString path, ClackVec *out, ClackString *err_out) {
    *out = clack_vec_new(sizeof(ClackString));
    if (!path_ok(path)) return fs_error(err_out, "walk directory", path);
#if defined(CLACK_OS_WINDOWS) || defined(__wasm__)
    ClackVec dirs = clack_vec_new(sizeof(WalkDir));
    WalkDir at = {clack_str_clone(path), 0};
    bool ok;
    const char *bound = NULL;
    do {
        ok = walk_one(&at, &dirs, out, &bound);
        if (bound) { if (err_out) *err_out = clack_str_fmt("walk directory '%s': %s", at.path.len > 4096 ? "" : at.path.data, bound); }
        else if (!ok) fs_error(err_out, "walk directory", at.path);
        clack_str_drop(&at.path);
    } while (ok && clack_vec_pop_raw(&dirs, &at));
    while (clack_vec_pop_raw(&dirs, &at)) clack_str_drop(&at.path);
    clack_vec_drop(&dirs);
    if (!ok) drop_strings(out);
    else if (out->len > 1) qsort(out->data, out->len, out->elem_size, str_compare);
    return ok;
#else
    ClackCStr cs;
    if (!clack_cstr_open(&cs, path)) { errno = EINVAL; return fs_error(err_out, "walk directory", path); }
    int fd = open(cs.p, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    clack_cstr_close(&cs);
    if (fd < 0) return fs_error(err_out, "walk directory", path);
    const char *bound = NULL;
    ClackString err_path = {0};
    bool ok = walk_posix(fd, clack_str_clone(path), 0, out, &bound, &err_path);
    if (!ok) {
        if (bound) { if (err_out) *err_out = clack_str_fmt("walk directory '%s': %s", err_path.len > 4096 ? "" : err_path.data, bound); }
        else fs_error(err_out, "walk directory", err_path);
        clack_str_drop(&err_path);
        drop_strings(out);
        return false;
    }
    if (out->len > 1) qsort(out->data, out->len, out->elem_size, str_compare);
    return true;
#endif
}

#ifndef CLACK_OS_WINDOWS
/* Work relative to an open directory, never following a link substituted for
 * a subdirectory between enumeration and removal. */
static bool remove_at(int parent, const char *name, unsigned depth) {
    if (depth >= 256) { errno = ELOOP; return false; }
    struct stat st;
    if (fstatat(parent, name, &st, AT_SYMLINK_NOFOLLOW) != 0) return false;
    if (!S_ISDIR(st.st_mode)) {
        if (!depth && !S_ISLNK(st.st_mode)) { errno = ENOTDIR; return false; }
        return unlinkat(parent, name, 0) == 0;
    }
    int fd = openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return false;
    DIR *dir = fdopendir(fd);
    if (!dir) { close(fd); return false; }
    bool ok = true;
    for (bool found = true; found && ok;) {
        found = false;
        rewinddir(dir);
        while (ok) {
            errno = 0;
            struct dirent *e = readdir(dir);
            if (!e) { ok = !errno; break; }
            if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) {
                found = true;
                ok = remove_at(fd, e->d_name, depth + 1);
            }
        }
    }
    int saved = errno;
    closedir(dir);
    errno = saved;
    return ok && unlinkat(parent, name, AT_REMOVEDIR) == 0;
}
#else
static bool remove_tree(ClackString path, unsigned depth) {
    if (depth >= 256) { errno = ENAMETOOLONG; return false; }
    FsKind kind = fs_kind(path, false, NULL);
    if (kind == FS_MISSING) return false;
    if (kind == FS_DIR) {
        bool ok;
        ClackVec names = clack_fs_read_dir(path, &ok);
        for (size_t i = 0; ok && i < names.len; ++i) {
            ClackString name = ((ClackString *)names.data)[i];
            if (!name.len) { errno = EILSEQ; ok = false; break; }
            ClackString child = clack_path_join(path, name);
            ok = remove_tree(child, depth + 1);
            clack_str_drop(&child);
        }
        drop_strings(&names);
        if (!ok) return false;
    } else if (kind != FS_DIR_LINK) {
        if (!depth && kind != FS_LINK) { errno = ENOTDIR; return false; }
        return clack_fs_remove_file(path, NULL);
    }
    wchar_t *name = win_path(path);
    if (!name) return false;
    bool ok = _wrmdir(name) == 0;
    free(name);
    return ok;
}
#endif

bool clack_fs_remove_dir_all(ClackString path, ClackString *err_out) {
    if (!path_ok(path)) return fs_error(err_out, "remove directory", path);
    ClackString p = clack_str_slice(path, 0, path_end(path));
    const char *base = p.data + file_start(p);
    bool ok = false;
    if (!*base || !strcmp(base, ".") || !strcmp(base, "..")) errno = EINVAL;
#ifdef CLACK_OS_WINDOWS
    else ok = remove_tree(p, 0);
#else
    else ok = remove_at(AT_FDCWD, p.data, 0);
#endif
    if (!ok) fs_error(err_out, "remove directory", p);
    clack_str_drop(&p);
    return ok;
}

bool clack_fs_copy_file(ClackString src, ClackString dst, ClackString *err_out) {
    if (!path_ok(src) || !path_ok(dst)) return fs_error(err_out, "copy to", dst);
#ifdef CLACK_OS_WINDOWS
    wchar_t *from = win_path(src), *to = win_path(dst);
    bool ok = false;
    if (from && to) {
        ok = CopyFileW(from, to, FALSE) != 0;
        if (!ok) win_errno(GetLastError());
    }
    free(from);
    free(to);
#else
    FILE *in = open_file(src, false);
    if (!in) return fs_error(err_out, "open", src);
    struct stat a, b;
    bool ok = fstat(fileno(in), &a) == 0;
    ClackCStr dst_c;
    int fd = -1;
#ifdef __APPLE__
    /* A new file shares its blocks with the original until one of them changes; any failure leaves the copy below. */
    if (ok && S_ISREG(a.st_mode) && !(a.st_mode & 07000) && clack_cstr_open(&dst_c, dst)) {
        bool shared = !fclonefileat(fileno(in), AT_FDCWD, dst_c.p, 0);
        clack_cstr_close(&dst_c);
        if (shared) { fclose(in); return true; }
    }
#endif
    if (ok) {
        if (clack_cstr_open(&dst_c, dst)) {
            fd = open(dst_c.p, O_WRONLY | O_CREAT | O_CLOEXEC, a.st_mode & 0777);
            clack_cstr_close(&dst_c);
        } else errno = EINVAL;
    }
    ok = fd >= 0 && fstat(fd, &b) == 0;
    if (ok && (a.st_dev == b.st_dev && a.st_ino == b.st_ino)) { errno = EINVAL; ok = false; }
    if (ok) ok = ftruncate(fd, 0) == 0;
#ifdef __linux__
    if (ok && a.st_size > 0 && !ioctl(fd, _IOW(0x94, 9, int), fileno(in))) {  /* FICLONE: Btrfs, XFS */
        ok = close(fd) == 0;
        fclose(in);
        return ok || fs_error(err_out, "copy to", dst);
    }
#endif
    FILE *out = ok ? fdopen(fd, "wb") : NULL;
    if (out) {
        uint8_t buf[16384];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, in)) != 0) {
            if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
        }
        if (ferror(in)) ok = false;
        if (fclose(out)) ok = false;
    } else {
        ok = false;
        if (fd >= 0) close(fd);
    }
    fclose(in);
#endif
    return ok || fs_error(err_out, "copy to", dst);
}

ClackString clack_fs_canonicalize(ClackString path) {
    if (!path_ok(path)) return clack_str_new();
#ifdef CLACK_OS_WINDOWS
    wchar_t *name = win_path(path);
    if (!name) return clack_str_new();
    HANDLE h = CreateFileW(name, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    DWORD code = GetLastError(), room = h == INVALID_HANDLE_VALUE ? 0 : GetFinalPathNameByHandleW(h, NULL, 0, 0);
    free(name);
    wchar_t *full = clack_calloc((size_t)room + 1, sizeof *full);
    if (h == INVALID_HANDLE_VALUE) win_errno(code);
    else { if (GetFinalPathNameByHandleW(h, full, room, 0) >= room) *full = 0; CloseHandle(h); }
    /* It begins with `\\?\`, which few programs understand and few paths need. */
    bool plain = !wcsncmp(full, L"\\\\?\\", 4) && full[5] == ':' && wcslen(full) < 260;
    ClackString result = win_utf8(full + (plain ? 4 : 0));
#else
    ClackCStr cs;
    if (!clack_cstr_open(&cs, path)) { errno = EINVAL; return clack_str_new(); }
    char *full = realpath(cs.p, NULL);
    clack_cstr_close(&cs);
    ClackString result = clack_str_from_cstr(full);
#endif
    free(full);
    return result;
}

#ifdef CLACK_OS_WINDOWS
#include "clack_win_rt.h"
#endif

/* Environment. argv is borrowed for the lifetime of the program. */
static int rt_argc;
static char **rt_argv;
#ifdef CLACK_OS_WINDOWS
static int win_argc;
static char **win_argv;
#endif

void clack_rt_init(int argc, char **argv) {
    clack_test_locks = -1;  /* the test runner sets the descriptor after startup */
    rt_argc = argv ? argc : 0;
    rt_argv = argv;
    ignore_sigpipe();
#ifdef CLACK_OS_WINDOWS
    if (clack_win_main) { rt_argc = win_argc; rt_argv = win_argv; return; }  /* something ran before `main` */
    clack_win_main = GetCurrentThreadId();
    rt_argv = win_argv = win_arguments(&rt_argc); win_argc = rt_argc;
    console_begin();
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
#endif
}

void clack_rt_early(int argc, char **argv) {
#if defined(__APPLE__) || defined(__GLIBC__) || defined(CLACK_OS_WINDOWS)
    clack_rt_init(argc, argv);
#else
    (void)argc; (void)argv;  /* only these give them to what runs before main */
#endif
}

ClackVec clack_env_args(void) {
    ClackVec args = clack_vec_new(sizeof(ClackString));
    for (int i = 0; i < rt_argc; ++i) push_string(&args, clack_str_from_cstr(rt_argv[i]));
    return args;
}

bool clack_env_var(ClackString key, ClackString *out) {
    if (!key.len || !os_string(key) || memchr(key.data, '=', key.len)) return false;
#ifdef CLACK_OS_WINDOWS
    wchar_t *name = win_wide(key);
    if (!name) return false;
    const wchar_t *value = _wgetenv(name);
    if (out && value) *out = win_utf8(value);
    free(name);
#else
    ClackCStr cs;
    if (!clack_cstr_open(&cs, key)) return false;
    const char *value = getenv(cs.p);
    clack_cstr_close(&cs);
    if (out && value) *out = clack_str_from_cstr(value);
#endif
    return value != NULL;
}

void clack_env_set_var(ClackString key, ClackString val) {
    if (!key.len || !os_string(key) || !os_string(val) || memchr(key.data, '=', key.len)) return;
#ifdef CLACK_OS_WINDOWS
    wchar_t *name = win_wide(key), *value = win_wide(val);
    if (name && value) _wputenv_s(name, value);
    free(name);
    free(value);
#else
    ClackCStr k_c, v_c;
    if (clack_cstr_open(&k_c, key)) {
        if (clack_cstr_open(&v_c, val)) {
            setenv(k_c.p, v_c.p, 1);
            clack_cstr_close(&v_c);
        }
        clack_cstr_close(&k_c);
    }
#endif
}

ClackString clack_env_current_dir(void) {
#ifdef CLACK_OS_WINDOWS
    wchar_t *cwd = _wgetcwd(NULL, 0);
    ClackString s = win_utf8(cwd);
    free(cwd);
    return s;
#else
    for (size_t n = 256;; n = size_mul(n, 2)) {
        ClackString s = str_buffer(n);
        if (getcwd(s.data, n + 1)) { s.len = strlen(s.data); return s; }
        int e = errno;
        clack_str_drop(&s);
        if (e != ERANGE) return clack_str_new();
    }
#endif
}

static ClackString env_default(const char *key, const char *fallback) {
    ClackString k = clack_str_from_cstr(key), result;
    bool ok = clack_env_var(k, &result);
    clack_str_drop(&k);
    if (ok && result.len) return result;
    if (ok) clack_str_drop(&result);
    return clack_str_from_cstr(fallback);
}

ClackString clack_env_home_dir(void) {
#ifdef CLACK_OS_WINDOWS
    return env_default("USERPROFILE", "");
#else
    return env_default("HOME", "");
#endif
}

ClackString clack_env_temp_dir(void) {
#ifdef CLACK_OS_WINDOWS
    return env_default("TEMP", ".");
#else
    return env_default("TMPDIR", "/tmp");
#endif
}

ClackString clack_env_os(void) { return clack_str_from_cstr(CLACK_OS_NAME); }
ClackString clack_env_arch(void) { return clack_str_from_cstr(CLACK_ARCH_NAME); }

/* Child processes. Only the explicitly named shell entry point uses a shell. */
#ifndef CLACK_OS_WINDOWS
static int64_t exit_status(int status) {
    if (status == -1) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return -1;
}

static bool make_pipe(int ends[2]) {
    int fd[2];
    if (pipe(fd) < 0) return false;
    for (int i = 0; i < 2; ++i) {
        /* Even when a caller closed standard streams, neither dup2 nor
         * subsequent cleanup should overwrite one of our pipe endpoints. */
        if (fd[i] < 3) {
            int copy = fcntl(fd[i], F_DUPFD, 3);
            if (copy < 0) goto fail;
            close(fd[i]);
            fd[i] = copy;
        }
        if (fcntl(fd[i], F_SETFD, FD_CLOEXEC) < 0) goto fail;
    }
    ends[0] = fd[0]; ends[1] = fd[1];
    return true;
fail:
    close(fd[0]); close(fd[1]);
    return false;
}

/* Serialize pipe setup through fork: pipe + F_SETFD is not atomic on all
 * platforms. A concurrent launch must not inherit another child's writer.
 * No lock is held by the parent while commands execute. */
static atomic_flag launch_lock = ATOMIC_FLAG_INIT;

/* In the child, before exec: a signal that is ignored stays ignored through exec, and whoever started this program may have
 * ignored SIGPIPE. Commands count on it: in `yes | head -1` it is what ends `yes`. */
static void child_signals(void) { signal(SIGPIPE, SIG_DFL); }

/* system(), but for child_signals: as there, the parent ignores what the terminal sends to both while it waits, and the first
 * of several threads to come and the last to go change that. */
static atomic_flag shell_lock = ATOMIC_FLAG_INIT;
static int shells;
static struct sigaction shell_int, shell_quit;
static int run_shell(const char *cmd) {
    struct sigaction ignore = {0};
    sigset_t block, mask;
    int status = -1;
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    sigemptyset(&block);
    sigaddset(&block, SIGCHLD);
    while (atomic_flag_test_and_set(&shell_lock)) sched_yield();
    if (!shells++) {
        sigaction(SIGINT, &ignore, &shell_int);
        sigaction(SIGQUIT, &ignore, &shell_quit);
    }
    atomic_flag_clear(&shell_lock);
    sigprocmask(SIG_BLOCK, &block, &mask);
    pid_t child = fork();
    if (child == 0) {
        sigaction(SIGINT, &shell_int, NULL);
        sigaction(SIGQUIT, &shell_quit, NULL);
        sigprocmask(SIG_SETMASK, &mask, NULL);
        child_signals();
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        _exit(127);
    }
    if (child > 0) while (waitpid(child, &status, 0) < 0) if (errno != EINTR) { status = -1; break; }
    while (atomic_flag_test_and_set(&shell_lock)) sched_yield();
    if (!--shells) {
        sigaction(SIGINT, &shell_int, NULL);
        sigaction(SIGQUIT, &shell_quit, NULL);
    }
    atomic_flag_clear(&shell_lock);
    sigprocmask(SIG_SETMASK, &mask, NULL);
    return status;
}

static void run_child(ClackString program, ClackVec args, ClackString cwd,
                      int64_t timeout_ms, const ClackString *stdin_data, ClackCmdOutput *r) {
    ClackCStr prog_c, cwd_c;
    clack_cstr_open(&prog_c, program);
    clack_cstr_open(&cwd_c, cwd);
    ClackCStr arg_stack[16];
    ClackCStr *arg_cs = args.len <= 16 ? arg_stack : clack_alloc(size_mul(args.len, sizeof *arg_cs));
    char **argv = clack_calloc(size_add(args.len, 2), sizeof *argv);
    argv[0] = (char *)prog_c.p;
    for (size_t i = 0; i < args.len; ++i) {
        clack_cstr_open(&arg_cs[i], ((ClackString *)args.data)[i]);
        argv[i + 1] = (char *)arg_cs[i].p;
    }
    int pipes[4][2];
    int need_pipes = stdin_data ? 4 : 3;
    int made = 0;
    bool stoppable = clack_stoppable();
    bool timed = timeout_ms > 0 || stoppable;
    while (atomic_flag_test_and_set(&launch_lock)) sched_yield();
    while (made < need_pipes && make_pipe(pipes[made])) ++made;
    int64_t start = timed ? clack_time_monotonic_ns() : 0;
    pid_t child = made == need_pipes ? fork() : -1;
    if (child == 0) {
        /* Best-effort process group isolation: parent also calls setpgid(child, child)
         * after fork. On macOS XNU, concurrent setpgid(0, 0) can return EPERM when the
         * parent wins the race; never abort execv on a harmless setpgid EPERM. */
        if (timed) (void)setpgid(0, 0);
        child_signals();
        if ((!stdin_data || dup2(pipes[3][0], STDIN_FILENO) >= 0) &&
            dup2(pipes[0][1], STDOUT_FILENO) >= 0 && dup2(pipes[1][1], STDERR_FILENO) >= 0 &&
            (!cwd.len || chdir(cwd_c.p) == 0)) {
            /* No PATH search is needed for batch workers. Preserve execvp's
             * script fallback for executable files without a shebang. */
            if (argv[0][0] == '/') execv(argv[0], argv);
            if (argv[0][0] != '/' || errno == ENOEXEC) execvp(argv[0], argv);
        }
        int e = errno;
        while (write(pipes[2][1], &e, sizeof e) < 0 && errno == EINTR) {}
        _exit(127);
    }
    int saved = errno;
    atomic_flag_clear(&launch_lock);
    free(argv);
    for (size_t i = 0; i < args.len; ++i) clack_cstr_close(&arg_cs[i]);
    if (arg_cs != arg_stack) free(arg_cs);
    clack_cstr_close(&cwd_c);
    clack_cstr_close(&prog_c);
    for (int i = 0; i < made && i < 3; ++i) close(pipes[i][1]);
    if (made == 4) close(pipes[3][0]);
    if (child < 0) {
        for (int i = 0; i < made && i < 3; ++i) close(pipes[i][0]);
        if (made == 4) close(pipes[3][1]);
        clack_str_push_cstr(&r->stderr_str, strerror(saved));
        return;
    }
    int in_fd = -1;
    size_t in_off = 0;
    if (stdin_data) {
        if (stdin_data->len > 0) {
            in_fd = pipes[3][1];
            int fl = fcntl(in_fd, F_GETFL, 0);
            if (fl >= 0) (void)fcntl(in_fd, F_SETFL, fl | O_NONBLOCK);
        } else {
            close(pipes[3][1]);
        }
    }
    /* Set the group in both processes to cover a short deadline before exec.
     * The third pipe closes on exec; a written errno distinguishes launch
     * failure from a successful launch returning exit code 127. */
    if (timed) setpgid(child, child);
    struct pollfd fds[5];
    for (int i = 0; i < 3; ++i) fds[i] = (struct pollfd){pipes[i][0], POLLIN, 0};
    fds[3] = (struct pollfd){in_fd, POLLOUT, 0};
    fds[4] = (struct pollfd){stoppable ? clack_stop_ops->wake_fd() : -1, POLLIN, 0};
    int active = 3, launch_error = 0, status = 0;
    bool expired = false, captured = true;
    pid_t waited = 0;
    while (active || fds[3].fd >= 0 || timed) {
        int delay = -1;
        if (timed) {
            /* A command can close both streams before it exits. Don't let
             * the final waitpid block indefinitely in that case. */
            if (!active) {
                waited = waitpid(child, &status, WNOHANG);
                if (waited < 0 && errno == EINTR) continue;
                if (waited) break;
            }
            int64_t left = -1;
            if (timeout_ms > 0) {
                left = timeout_ms - (clack_time_monotonic_ns() - start) / 1000000;
                if (left <= 0) { expired = true; break; }
            }
            if (stoppable) {
                if (clack_stop_ops->giving_up()) { expired = true; break; }
                int64_t deadline = clack_stop_ops->left_ms();
                if (deadline >= 0 && (left < 0 || deadline < left)) left = deadline;
            }
            delay = left > INT_MAX ? INT_MAX : (int)left;
            if (!active && (delay < 0 || delay > 2)) delay = 2;
        }
        if (poll(fds, stoppable ? 5 : 4, delay) < 0) {
            if (errno == EINTR) continue;
            captured = false;
            break;
        }
        if (fds[3].fd >= 0 && fds[3].revents) {
            if (fds[3].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                close(fds[3].fd); fds[3].fd = -1;
            } else if (fds[3].revents & POLLOUT) {
                ssize_t w = write(fds[3].fd, stdin_data->data + in_off, stdin_data->len - in_off);
                if (w > 0) {
                    in_off += (size_t)w;
                    if (in_off >= stdin_data->len) { close(fds[3].fd); fds[3].fd = -1; }
                } else if (w < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
                    close(fds[3].fd); fds[3].fd = -1;
                }
            }
        }
        for (int i = 0; i < 3; ++i) {
            if (!fds[i].revents) continue;
            char buf[8192];
            ssize_t n = read(fds[i].fd, buf, sizeof buf);
            if (n < 0 && errno == EINTR) continue;
            if (n > 0 && i < 2) {
                clack_str_push_len(i ? &r->stderr_str : &r->stdout_str, buf, (size_t)n);
                continue;
            }
            if (n < 0) captured = false;
            if (i == 2 && n != 0) {
                if (n == (ssize_t)sizeof launch_error) memcpy(&launch_error, buf, sizeof launch_error);
                else launch_error = EIO;
            }
            close(fds[i].fd);
            fds[i].fd = -1;
            --active;
        }
    }
    if (expired || (active && !captured)) {
        if (timed && getpgid(child) == child) kill(-child, SIGKILL);
        kill(child, SIGKILL);
        if (expired) clack_str_push_cstr(&r->stderr_str, "\nprocess timeout exceeded");
    }
    for (int i = 0; i < 4; ++i) if (fds[i].fd >= 0) close(fds[i].fd);
    if (!waited) {
        do { waited = waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
    }
    if (launch_error) {
        clack_str_push_cstr(&r->stderr_str, strerror(launch_error));
    } else if (!expired && waited == child) {
        r->exit_code = exit_status(status);
        r->ok = captured && r->exit_code == 0;
    }
}
#endif

#ifdef CLACK_WASI
/* How a test ended that `clack test` ran (compiler/wasm.c), or, when it asks, a note that it is to be run. */
static bool clack_w_test_result(ClackVec args, ClackCmdOutput *r) {
    const char *dir = getenv("CLACK_TEST_RUNS");
    if (!dir || args.len != 2 || strcmp(((ClackString *)args.data)[0].data, "--clack-test-id")) return false;
    ClackString id = ((ClackString *)args.data)[1], none = {0};
    *r = (ClackCmdOutput){0, clack_str_new(), clack_str_new(), true};
    if (getenv("CLACK_TEST_ASK")) {
        ClackString path = clack_str_fmt("%s/ask", dir), line = clack_str_fmt("%.*s\n", (int)id.len, id.data);
        r->ok = clack_fs_append_str(path, line, &none);
        clack_str_drop(&path); clack_str_drop(&line);
        return true;
    }
    static const char *const parts[] = {"rc", "out", "err"};
    ClackString said[3] = {{0}};
    for (int i = 0; i < 3; ++i) {
        ClackString path = clack_str_fmt("%s/%.*s.%s", dir, (int)id.len, id.data, parts[i]);
        if (!clack_fs_read_to_string(path, &said[i], &none)) { said[i] = clack_str_new(); r->ok &= i != 0; clack_str_drop(&none); none = (ClackString){0}; }
        clack_str_drop(&path);
    }
    int64_t each[2] = {-1, 0};  /* how it ended, and the time it took, which is time that went by */
    const char *at = said[0].data;
    for (int i = 0; r->ok && i < 2; ++i, at += *at == ' ') for (each[i] = 0; digit(*at); ++at) each[i] = each[i] * 10 + (*at - '0');
    r->exit_code = each[0]; clack_w_ahead += each[1];
    clack_str_drop(&said[0]);
    r->stdout_str = said[1]; r->stderr_str = said[2];
    return true;
}
#endif
ClackCmdOutput clack_proc_run(ClackString program, ClackVec args, ClackString cwd) {
#ifdef CLACK_WASI
    ClackCmdOutput r;
    if (clack_w_test_result(args, &r)) return r;
#endif
    return clack_proc_run_timeout(program, args, cwd, 0);
}

ClackCmdOutput clack_proc_run_timeout(ClackString program, ClackVec args, ClackString cwd,
                                     int64_t timeout_ms) {
    ClackCmdOutput r = {-1, clack_str_new(), clack_str_new(), false};
    bool valid = path_ok(program) && os_string(cwd) && (!args.len || args.elem_size == sizeof(ClackString));
    for (size_t i = 0; valid && i < args.len; ++i) valid = os_string(((ClackString *)args.data)[i]);
    if (valid) run_child(program, args, cwd, timeout_ms, NULL, &r);
    else clack_str_push_cstr(&r.stderr_str, "invalid program, argument, or working directory");
    return r;
}

ClackCmdOutput clack_proc_run_timeout_stdin(ClackString program, ClackVec args, ClackString cwd,
                                           int64_t timeout_ms, ClackString stdin_data) {
    ClackCmdOutput r = {-1, clack_str_new(), clack_str_new(), false};
    bool valid = path_ok(program) && os_string(cwd) && (!args.len || args.elem_size == sizeof(ClackString));
    for (size_t i = 0; valid && i < args.len; ++i) valid = os_string(((ClackString *)args.data)[i]);
    if (valid) run_child(program, args, cwd, timeout_ms, &stdin_data, &r);
    else clack_str_push_cstr(&r.stderr_str, "invalid program, argument, or working directory");
    return r;
}

/* The same shell, but with what the command writes: each of its two outputs is a text. */
ClackCmdOutput clack_proc_sh(ClackString cmd) {
#ifdef CLACK_OS_WINDOWS
    ClackString argv[] = {cmd}, shell = CLACK_STR(CLACK_WIN_SHELL, sizeof CLACK_WIN_SHELL - 1);
#else
    ClackString argv[] = {CLACK_STR("-c", 2), cmd}, shell = CLACK_STR("/bin/sh", 7);
#endif
    size_t n = sizeof argv / sizeof *argv;
    return clack_proc_run(shell, (ClackVec){(uint8_t *)argv, n, n, sizeof *argv}, CLACK_STR("", 0));
}

int64_t clack_proc_shell(ClackString cmd) {
    if (!os_string(cmd)) return -1;
#ifdef CLACK_OS_WINDOWS
    wchar_t *line = win_wide(cmd);
    int rc = line ? _wsystem(line) : -1;
    free(line);
    return rc;
#else
    ClackCStr cs;
    if (!clack_cstr_open(&cs, cmd)) return -1;
    int64_t rc = exit_status(run_shell(cs.p));
    clack_cstr_close(&cs);
    return rc;
#endif
}

/* Clocks and math */
static int64_t time_units(int64_t secs, int64_t scale, int64_t fraction) {
    if (secs > (INT64_MAX - fraction) / scale) return INT64_MAX;
    if (secs < INT64_MIN / scale) return INT64_MIN;
    return secs * scale + fraction;
}

int64_t clack_time_unix_secs(void) { return (int64_t)time(NULL); }

int64_t clack_time_unix_ms(void) {
#ifdef CLACK_OS_WINDOWS
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    uint64_t ticks = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return (int64_t)(ticks / 10000) - INT64_C(11644473600000);
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts)) return -1;
    return time_units(ts.tv_sec, 1000, ts.tv_nsec / 1000000);
#endif
}

int64_t clack_time_monotonic_ns(void) {
#ifdef CLACK_OS_WINDOWS
    LARGE_INTEGER ticks, freq;
    if (!QueryPerformanceFrequency(&freq) || !QueryPerformanceCounter(&ticks) ||
        freq.QuadPart <= 0 || ticks.QuadPart < 0) return -1;
    int64_t rem = ticks.QuadPart % freq.QuadPart;
    int64_t ns = (int64_t)((double)rem * 1e9 / (double)freq.QuadPart);
    return time_units(ticks.QuadPart / freq.QuadPart, 1000000000, ns);
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return -1;
    return time_units(ts.tv_sec, 1000000000, ts.tv_nsec);
#endif
}

#ifdef CLACK_OS_WINDOWS
#define CLACK_WIN_POSIX  /* from here on the names are those of POSIX, and errno has the system's numbers */
#include "clack_win.h"
#endif
const ClackStopOps *clack_stop_ops = NULL;
int clack_test_locks = 0; volatile uint64_t *clack_test_waits = NULL;
_Thread_local ClackKept *clack_kept;
_Thread_local int clack_half_done;
_Thread_local int clack_panicking;

bool clack_wait_fd(int fd, bool for_write, int64_t timeout_ms) {
    bool stoppable = clack_stoppable();
    if (!stoppable && timeout_ms < 0) return true;
    int64_t start = clack_time_monotonic_ns();
    /* The first look does not wait: what is there already is taken even when the time is up. */
    for (int64_t left = 0;;) {
        if (stoppable && clack_stopped()) return false;
        struct pollfd p[2] = {{fd, (short)(for_write ? POLLOUT : POLLIN), 0},
                              {stoppable ? clack_stop_ops->wake_fd() : -1, POLLIN, 0}};
        int n = poll(p, 2, left > INT_MAX ? INT_MAX : (int)left);
        if (n < 0 && errno != EINTR) return true; /* let the call report it */
        if (n > 0 && p[0].revents) return true;
        left = -1;
        if (timeout_ms >= 0) {
            left = timeout_ms - (clack_time_monotonic_ns() - start) / 1000000;
            if (left <= 0) return false;
        }
        if (!stoppable) continue;
        if (clack_stop_ops->giving_up()) return false;
        int64_t deadline = clack_stop_ops->left_ms();
        if (deadline >= 0 && (left < 0 || deadline < left)) left = deadline;
    }
}

void clack_time_sleep_ms(int64_t ms) {
    if (ms > 0 && clack_stoppable()) { clack_stop_ops->nap(ms); return; }
    while (ms > 0) {
        int64_t part = ms > 86400000 ? 86400000 : ms;
#ifdef CLACK_OS_WINDOWS
        Sleep((DWORD)part);
#else
        struct timespec req = {(time_t)(part / 1000), (long)(part % 1000) * 1000000L};
        while (nanosleep(&req, &req) < 0 && errno == EINTR) {}
#endif
        ms -= part;
    }
}

double clack_math_clamp(double x, double lo, double hi) { return x < lo ? lo : x > hi ? hi : x; }

/* Regular expressions. A pattern becomes a Thompson NFA, and the NFA a DFA whose states are made when a text first needs them. Nothing
 * goes back, so the time grows with the length of the text and never faster:
 *  - is_match walks the text once.
 *  - Where a match begins and ends is tried from each place where one may begin. As soon as that reads more than a few times the text,
 *    the same pattern compiled in reverse marks every place where a match begins, in one walk from the end (RX_MARKED); and where even
 *    the longest match from each of those reads too much, the NFA itself finds all of the ends in one such walk (RX_ENDS).
 *  - captures runs a PikeVM over the one match that was found.
 * A match is the leftmost one, and of those the longest. Inside of it the groups go to the first way that fits, as `*` takes what it can.
 * What was compiled is kept for the next call by each thread: at most RX_KEPT patterns and RX_KEPT_BYTES, the oldest goes first.
 */
#define RX_PATTERN_LIMIT 16384u
#define RX_DEPTH_LIMIT 128u
#define RX_REPEAT_LIMIT 1000u
#define RX_STATE_LIMIT 200000u
#define RX_RANGE_LIMIT 800000u /* a repeated class holds its ranges once per copy */
#define RX_KEPT 32
#define RX_KEPT_BYTES ((size_t)4 << 20)
#define RX_CLASS_LIMIT 1024u /* more kinds of characters than this: the NFA is used as it is */
#define RX_NONE UINT32_MAX

typedef enum { RX_JUMP, RX_SPLIT, RX_BEGIN, RX_END, RX_SAVE, RX_CLASS, RX_ANY, RX_ACCEPT } RxOp;
typedef struct { uint32_t lo, hi; } RxRange;
typedef struct {
    uint8_t op;
    bool negate;
    uint32_t next, alt;
    uint32_t first, count; /* the ranges of a class; the slot of a save */
} RxState;
typedef struct { uint32_t start, end; } RxFrag;
typedef struct { uint32_t len, rare; char text[32]; } RxLiteral;
typedef struct {
    ClackString pattern;
    size_t pos;
    bool error, reverse, either;
    ClackVec states, ranges;
    uint32_t groups, saves;
    uint32_t single; /* the one character that the last atom is, or RX_NONE */
    int times;       /* of the last piece: 1 once, 2 at least once, 0 maybe not at all */
    RxLiteral run, prefix, need;
} RxCompiler;

static bool rx_take(RxCompiler *c, char token) {
    if (c->pos == c->pattern.len || c->pattern.data[c->pos] != token) return false;
    ++c->pos;
    return true;
}

static uint32_t rx_scalar(RxCompiler *c) {
    uint32_t cp;
    size_t n = utf8_read(c->pattern.data + c->pos, c->pattern.len - c->pos, &cp);
    if (!n) { c->error = true; return 0; }
    c->pos += n;
    return cp;
}

static uint32_t rx_state(RxCompiler *c, RxOp op) {
    RxState s = {(uint8_t)op, false, 0, 0, 0, 0};
    clack_vec_push_raw(&c->states, &s);
    return (uint32_t)(c->states.len - 1);
}

static RxState *rx_at(RxCompiler *c, uint32_t i) { return &((RxState *)(void *)c->states.data)[i]; }

static void rx_range(RxCompiler *c, uint32_t lo, uint32_t hi) {
    RxRange range = {lo, hi};
    if (hi < lo || c->ranges.len >= RX_RANGE_LIMIT) { c->error = true; return; }
    clack_vec_push_raw(&c->ranges, &range);
}

/* Parse a literal, or append a shorthand class and return a sentinel. */
static uint32_t rx_literal(RxCompiler *c) {
    if (!rx_take(c, '\\')) return rx_scalar(c);
    uint32_t ch = rx_scalar(c);
    switch (ch) {
    case 'n': return '\n';
    case 't': return '\t';
    case 'r': return '\r';
    case 'f': return '\f';
    case 'v': return '\v';
    case 'd': rx_range(c, '0', '9'); break;
    case 's': rx_range(c, '\t', '\r'); rx_range(c, ' ', ' '); break;
    case 'w':
        rx_range(c, '0', '9'); rx_range(c, 'A', 'Z');
        rx_range(c, '_', '_'); rx_range(c, 'a', 'z');
        break;
    default: return ch;
    }
    return RX_NONE;
}

static void rx_class(RxCompiler *c, uint32_t state) {
    uint32_t first = (uint32_t)c->ranges.len;
    bool negate = false;
    if (rx_take(c, '[')) {
        negate = rx_take(c, '^');
        while (!c->error && c->pos < c->pattern.len && c->pattern.data[c->pos] != ']') {
            uint32_t lo = rx_literal(c);
            if (lo == RX_NONE) continue;
            uint32_t hi = lo;
            if (c->pos + 1 < c->pattern.len && c->pattern.data[c->pos + 1] != ']' && rx_take(c, '-')) {
                hi = rx_literal(c);
                if (hi == RX_NONE) c->error = true;
            }
            rx_range(c, lo, hi);
        }
        if (!rx_take(c, ']') || c->ranges.len == first) c->error = true;
    } else {
        uint32_t ch = rx_literal(c);
        if (ch != RX_NONE) rx_range(c, ch, ch);
    }
    RxState *s = rx_at(c, state);
    s->negate = negate;
    s->first = first;
    s->count = (uint32_t)c->ranges.len - first;
    if (c->error || negate || s->count != 1) return;
    RxRange one = ((RxRange *)(void *)c->ranges.data)[first];
    /* U+FFFD also stands for a byte that is not UTF-8, so it says nothing about the bytes of the text. */
    if (one.lo == one.hi && one.lo != 0xfffd) c->single = one.lo;
}

static RxFrag rx_expr(RxCompiler *c, unsigned depth);

/* {n}, {n,} or {n,m} at the cursor. Anything else is left alone: a brace is then an ordinary character. */
static bool rx_counts(RxCompiler *c, size_t *lo, size_t *hi) {
    size_t i = c->pos, n[2] = {0, 0}, digits[2] = {0, 0};
    int part = 0;
    if (i >= c->pattern.len || c->pattern.data[i] != '{') return false;
    for (++i; i < c->pattern.len; ++i) {
        char ch = c->pattern.data[i];
        if (ch >= '0' && ch <= '9') { if (n[part] <= RX_REPEAT_LIMIT) n[part] = n[part] * 10 + (size_t)(ch - '0'); ++digits[part]; }
        else if (ch == ',' && !part && digits[0]) part = 1;
        else break;
    }
    if (i >= c->pattern.len || c->pattern.data[i] != '}' || !digits[0]) return false;
    c->pos = i + 1;
    *lo = n[0];
    *hi = !part ? n[0] : digits[1] ? n[1] : SIZE_MAX;
    if (*lo > RX_REPEAT_LIMIT || (*hi != SIZE_MAX && (*hi > RX_REPEAT_LIMIT || *hi < *lo))) c->error = true;
    return true;
}

/* One after the other, as the text is walked. */
static RxFrag rx_then(RxCompiler *c, RxFrag a, RxFrag b) {
    if (c->reverse) { RxFrag t = a; a = b; b = t; }
    rx_at(c, a.end)->next = b.start;
    return (RxFrag){a.start, b.end};
}

static RxFrag rx_atom(RxCompiler *c, unsigned depth) {
    RxFrag part;
    c->single = RX_NONE;
    if (rx_take(c, '(')) {
        uint32_t group = ++c->groups;
        part = rx_expr(c, depth + 1);
        if (!rx_take(c, ')')) c->error = true;
        if (!c->reverse) {
            uint32_t open = rx_state(c, RX_SAVE), close = rx_state(c, RX_SAVE), end = rx_state(c, RX_JUMP);
            c->saves += 3;
            rx_at(c, open)->first = group * 2;
            rx_at(c, open)->next = part.start;
            rx_at(c, close)->first = group * 2 + 1;
            rx_at(c, part.end)->next = close;
            rx_at(c, close)->next = end; /* others may lead to the end of a part, so it is never the save itself */
            part = (RxFrag){open, end};
        }
        c->single = RX_NONE;
    } else {
        char token = c->pattern.data[c->pos];
        if (token == '*' || token == '+' || token == '?') c->error = true;
        /* Walking from the end, the text begins at its end. */
        RxOp op = rx_take(c, '^') ? (c->reverse ? RX_END : RX_BEGIN) : rx_take(c, '$') ? (c->reverse ? RX_BEGIN : RX_END) : rx_take(c, '.') ? RX_ANY : RX_CLASS;
        part.start = rx_state(c, op);
        part.end = rx_state(c, RX_JUMP);
        rx_at(c, part.start)->next = part.end;
        if (op == RX_CLASS) rx_class(c, part.start);
    }
    return part;
}

/* Wraps a piece so it may match nothing (?), or any number of times (*). */
static RxFrag rx_optional(RxCompiler *c, RxFrag part, bool loop) {
    uint32_t split = rx_state(c, RX_SPLIT), end = rx_state(c, RX_JUMP);
    rx_at(c, split)->next = part.start;
    rx_at(c, split)->alt = end;
    rx_at(c, part.end)->next = loop ? split : end;
    return (RxFrag){split, end};
}

static RxFrag rx_piece(RxCompiler *c, unsigned depth) {
    size_t atom = c->pos, lo, hi;
    uint32_t groups = c->groups;
    RxFrag part = rx_atom(c, depth);
    int times = 1;
    if (!c->error && rx_counts(c, &lo, &hi)) {
        /* Compile the atom once per repetition: required copies, then optional ones or a loop. */
        size_t after = c->pos, copies = hi == SIZE_MAX ? lo + 1 : hi;
        uint32_t empty = rx_state(c, RX_JUMP), single = c->single, all_groups = c->groups;
        RxFrag all = {empty, empty};
        for (size_t i = 0; i < copies && !c->error; ++i) {
            if (i) { c->pos = atom; c->groups = groups; part = rx_atom(c, depth); }
            if (i >= lo) part = rx_optional(c, part, hi == SIZE_MAX);
            all = rx_then(c, all, part);
            if (c->states.len - c->saves > RX_STATE_LIMIT) c->error = true;
        }
        c->pos = after;
        c->groups = all_groups;
        c->single = single;
        c->times = lo ? 2 : 0;
        return all;
    }
    if (!c->error && c->pos < c->pattern.len) {
        char q = c->pattern.data[c->pos];
        if (q == '*' || q == '+' || q == '?') {
            ++c->pos;
            times = q == '+' ? 2 : 0;
            uint32_t start = part.start;
            part = rx_optional(c, part, q != '?');
            if (q == '+') part.start = start;
        }
    }
    c->times = times;
    return part;
}

static int rx_commonness(unsigned char b) {
    if (b == ' ' || b == 'e' || b == 't' || b == 'a' || b == 'o' || b == 'i' || b == 'n' || b == 's' || b == 'r') return 4;
    if ((b >= 'a' && b <= 'z') || b == '0' || b == '1' || b == '2' || b == '\n') return 3;
    return (b >= '0' && b <= '9') || b >= 128 || b == '-' || b == ':' || b == '.' || b == ',' || b == '/' || b == '"' ? 2 : 1;
}

/* What was read letter by letter is over: the first is how every match begins, the longest is somewhere in every match. */
static void rx_run_over(RxCompiler *c, bool first) {
    for (uint32_t i = 1; i < c->run.len; ++i)
        if (rx_commonness((unsigned char)c->run.text[i]) < rx_commonness((unsigned char)c->run.text[c->run.rare])) c->run.rare = i;
    if (first) c->prefix = c->run;
    if (c->run.len > c->need.len) c->need = c->run;
    c->run.len = c->run.rare = 0;
}

static RxFrag rx_seq(RxCompiler *c, unsigned depth) {
    uint32_t empty = rx_state(c, RX_JUMP);
    RxFrag seq = {empty, empty};
    bool first = true;
    while (!c->error && c->pos < c->pattern.len) {
        char ch = c->pattern.data[c->pos];
        if (ch == ')' || ch == '|') break;
        seq = rx_then(c, seq, rx_piece(c, depth));
        if (depth) continue;
        bool sure = c->single != RX_NONE && c->times;
        if (sure) {
            char bytes[4];
            size_t n = utf8_write(bytes, c->single);
            if (c->run.len + n <= sizeof c->run.text) { memcpy(c->run.text + c->run.len, bytes, n); c->run.len += (uint32_t)n; }
            else sure = false; /* what is there is enough */
        }
        if (!sure || c->times == 2) { rx_run_over(c, first); first = false; }
    }
    if (!depth) rx_run_over(c, first);
    return seq;
}

static RxFrag rx_expr(RxCompiler *c, unsigned depth) {
    if (depth > RX_DEPTH_LIMIT) c->error = true;
    RxFrag expr = rx_seq(c, depth);
    while (!c->error && rx_take(c, '|')) {
        if (!depth) c->either = true;
        RxFrag right = rx_seq(c, depth);
        uint32_t split = rx_state(c, RX_SPLIT);
        rx_at(c, split)->next = expr.start;
        rx_at(c, split)->alt = right.start;
        rx_at(c, right.end)->next = expr.end;
        expr.start = split;
    }
    return expr;
}

/* A state of the DFA is the row of `next` at its number, so that a step is one look. What else there is to say about a state is in the
 * bits above the row: a step that gives less than RX_SKIP, and not 0 for not known yet, needs no other look. */
#define RX_HIT 0x80000000u  /* a match is here */
#define RX_DEAD 0x40000000u /* there is none from here on */
#define RX_SKIP 0x20000000u /* nothing has begun: go on to where a match may begin */
#define RX_ROW (RX_SKIP - 1)
#define RX_ROWS 1023u
typedef struct { uint32_t at, len, value, hash; bool search, hit_at_end; } RxSet;
typedef struct {
    RxState *states;
    RxRange *ranges;
    uint32_t count, range_count, start;
    bool fast, skips, never; /* has a DFA; may leave out text; a match begins where the walk does, or nowhere */
    bool ready;              /* what follows is there, but for what a closure finds: rx_ready */
    uint8_t ascii[128];      /* the kind of a character: two of a kind are never told apart */
    uint32_t *kinds;         /* where each kind begins */
    uint32_t kind_count, shift;
    /* what a closure finds */
    uint32_t *mark, *stack, *list, *other, epoch, found;
    bool hit;
    /* the DFA */
    uint32_t *next, *pool, rows, room, most, pool_len, pool_room, forgot;
    RxSet *sets;
    uint16_t *slots; /* twice the room: the row of a hash */
    uint32_t begins[2][2];
    uint32_t *first, first_len; /* the states before anything was read */
    bool may_begin[256];
} RxProg;
typedef struct {
    char *pattern;
    size_t len, bytes;
    bool bad, used;
    uint32_t groups;
    RxLiteral prefix, need;
    RxProg fore, *back; /* the one in reverse: made when it is needed */
} Rx;

static bool rx_consumes(const RxProg *p, const RxState *s, uint32_t cp) {
    if (s->op == RX_ANY) return cp != '\n';
    if (s->op != RX_CLASS) return false;
    for (uint32_t i = 0; i < s->count; ++i) {
        RxRange r = p->ranges[s->first + i];
        if (cp >= r.lo && cp <= r.hi) return !s->negate;
    }
    return s->negate;
}

static void rx_next_epoch(RxProg *p) {
    if (!++p->epoch) { memset(p->mark, 0, p->count * sizeof *p->mark); p->epoch = 1; }
}

/* All states that are reached without a character. `end`: at the end of the text, where only a match counts. */
static void rx_close(RxProg *p, uint32_t state, bool begin, bool end) {
    uint32_t n = 0;
    p->stack[n++] = state; /* a split adds at most one that waits, once */
    while (n) {
        uint32_t i = p->stack[--n];
        if (p->mark[i] == p->epoch) continue;
        p->mark[i] = p->epoch;
        const RxState *s = &p->states[i];
        switch (s->op) {
        case RX_SPLIT: p->stack[n++] = s->alt; p->stack[n++] = s->next; break;
        case RX_BEGIN: if (begin) p->stack[n++] = s->next; break;
        case RX_ACCEPT: p->hit = true; break;
        case RX_JUMP: case RX_SAVE: p->stack[n++] = s->next; break;
        case RX_END: if (end) { p->stack[n++] = s->next; break; } /* fall through */
        default: if (!end) p->list[p->found++] = i;
        }
    }
}

static int rx_order(const void *a, const void *b) { uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return (x > y) - (x < y); }

static void rx_sort(RxProg *p) {
    uint32_t n = p->found;
    if (n > 16) qsort(p->list, n, sizeof *p->list, rx_order);
    else for (uint32_t i = 1; i < n; ++i) {
        uint32_t x = p->list[i], j = i;
        for (; j && p->list[j - 1] > x; --j) p->list[j] = p->list[j - 1];
        p->list[j] = x;
    }
}

static void rx_forget(RxProg *p) {
    if (p->slots) memset(p->slots, 0, (size_t)p->room * 2 * sizeof *p->slots);
    memset(p->begins, 0, sizeof p->begins);
    p->rows = 1; /* row 0 is no state */
    p->pool_len = 0;
    ++p->forgot;
}

static void rx_slot(RxProg *p, uint32_t h, uint32_t row) {
    while (p->slots[h & (p->room * 2 - 1)]) ++h;
    p->slots[h & (p->room * 2 - 1)] = (uint16_t)row;
}

/* The state of the DFA for what the closure found. */
static uint32_t rx_intern(RxProg *p, bool search, bool begin) {
    uint32_t n = p->found;
    bool hit = p->hit, at_end = hit;
    if (!hit) {
        rx_next_epoch(p);
        for (uint32_t i = 0; i < n; ++i) if (p->states[p->list[i]].op == RX_END) rx_close(p, p->states[p->list[i]].next, begin, true);
        at_end = p->hit;
    }
    rx_sort(p);
    uint32_t flags = hit ? RX_HIT : 0, h = 2166136261u ^ (search | (uint32_t)at_end << 1 | flags);
    for (uint32_t i = 0; i < n; ++i) h = (h ^ p->list[i]) * 16777619u;
    h ^= h >> 15;
    for (uint32_t slot = h; p->room; ++slot) {
        uint32_t row = p->slots[slot & (p->room * 2 - 1)];
        if (!row) break;
        const RxSet *s = &p->sets[row];
        if (s->hash == h && s->len == n && s->search == search && s->hit_at_end == at_end && (s->value & RX_HIT) == flags && !memcmp(p->pool + s->at, p->list, n * sizeof *p->list)) return s->value;
    }
    if (p->rows > p->most || (p->pool_len && p->pool_len + n > 65536)) rx_forget(p);
    if (p->rows >= p->room) {
        p->room = p->room ? p->room * 2 : 4;
        p->next = clack_realloc(p->next, ((size_t)p->room << p->shift) * sizeof *p->next);
        p->sets = clack_realloc(p->sets, p->room * sizeof *p->sets);
        free(p->slots);
        p->slots = clack_calloc((size_t)p->room * 2, sizeof *p->slots);
        for (uint32_t row = 1; row < p->rows; ++row) rx_slot(p, p->sets[row].hash, row);
    }
    if (p->pool_len + n > p->pool_room) {
        p->pool_room = p->pool_len + n > p->pool_room * 2 ? p->pool_len + n : p->pool_room * 2;
        p->pool = clack_realloc(p->pool, p->pool_room * sizeof *p->pool);
    }
    uint32_t row = p->rows++;
    rx_slot(p, h, row);
    memset(p->next + ((size_t)row << p->shift), 0, sizeof *p->next << p->shift);
    if (n) memcpy(p->pool + p->pool_len, p->list, n * sizeof *p->list);
    if (!n && !at_end && (!search || p->never)) flags |= RX_DEAD;
    if (search && p->skips && !at_end && n == p->first_len && !memcmp(p->list, p->first, n * sizeof *p->list)) flags |= RX_SKIP;
    p->sets[row] = (RxSet){p->pool_len, n, row << p->shift | flags, h, search, at_end};
    p->pool_len += n;
    return p->sets[row].value;
}

/* The first state. `search`: a match may begin later, too. `begin`: here is where the text begins. */
static uint32_t rx_begin(RxProg *p, bool search, bool begin) {
    if (p->begins[search][begin]) return p->begins[search][begin];
    rx_next_epoch(p);
    p->found = 0; p->hit = false;
    rx_close(p, p->start, begin, false);
    uint32_t value = rx_intern(p, search, begin);
    return p->begins[search][begin] = value;
}

static __attribute__((noinline)) uint32_t rx_step(RxProg *p, uint32_t row, uint32_t kind) {
    RxSet from = p->sets[row >> p->shift];
    uint32_t cp = p->kinds[kind];
    rx_next_epoch(p);
    p->found = 0; p->hit = false;
    for (uint32_t i = 0; i < from.len; ++i) {
        const RxState *s = &p->states[p->pool[from.at + i]];
        if (rx_consumes(p, s, cp)) rx_close(p, s->next, false, false);
    }
    if (from.search) rx_close(p, p->start, false, false);
    uint32_t had = p->forgot, value = rx_intern(p, from.search, false);
    if (p->forgot == had) p->next[row + kind] = value; /* else all were forgotten, this row too */
    return value;
}

static uint32_t rx_kind(const RxProg *p, uint32_t cp) {
    if (cp < 128) return p->ascii[cp];
    uint32_t lo = p->ascii[127], hi = p->kind_count;
    while (hi - lo > 1) { uint32_t mid = (lo + hi) / 2; if (p->kinds[mid] <= cp) lo = mid; else hi = mid; }
    return lo;
}

/* A character that is not ASCII, or one byte of what is no UTF-8: that counts as U+FFFD. */
static __attribute__((noinline)) uint32_t rx_wide(ClackString t, size_t at, size_t *n) {
    uint32_t cp;
    if ((*n = utf8_read(t.data + at, t.len - at, &cp))) return cp;
    *n = 1;
    return 0xfffd;
}
static __attribute__((noinline)) uint32_t rx_wide_before(ClackString t, size_t at, size_t *n) {
    size_t begin = at - 1;
    uint32_t cp;
    while (begin && at - begin < 4 && ((unsigned char)t.data[begin] & 0xc0) == 0x80) --begin;
    *n = at - begin;
    if (utf8_read(t.data + begin, *n, &cp) == *n) return cp;
    *n = 1;
    return 0xfffd;
}

static bool rx_cut(RxProg *p, uint32_t at) {
    uint32_t lo = 0, hi = p->kind_count;
    while (lo < hi) { uint32_t mid = (lo + hi) / 2; if (p->kinds[mid] < at) lo = mid + 1; else hi = mid; }
    if (lo < p->kind_count && p->kinds[lo] == at) return true;
    if (p->kind_count == RX_CLASS_LIMIT) return false;
    memmove(p->kinds + lo + 1, p->kinds + lo, (p->kind_count - lo) * sizeof *p->kinds);
    p->kinds[lo] = at;
    ++p->kind_count;
    return true;
}

static bool rx_compile(RxCompiler *c, RxProg *p, ClackString pattern, bool reverse) {
    *c = (RxCompiler){.pattern = pattern, .reverse = reverse, .states = clack_vec_with_cap(sizeof(RxState), pattern.len * 3 + 8), .ranges = clack_vec_new(sizeof(RxRange))};
    RxFrag expr = rx_expr(c, 0);
    if (c->error || c->pos != pattern.len) { clack_vec_drop(&c->states); clack_vec_drop(&c->ranges); return false; }
    rx_at(c, expr.end)->op = RX_ACCEPT;
    uint32_t count = p->count = (uint32_t)c->states.len;
    p->range_count = (uint32_t)c->ranges.len;
    p->states = clack_realloc(c->states.data, count * sizeof(RxState));
    p->ranges = clack_realloc(c->ranges.data, p->range_count * sizeof(RxRange));
    /* Leave out the states that only lead to the next. No circle has none but those: a loop has a split. */
    for (uint32_t i = 0; i < count; ++i) for (int alt = 0; alt < 2; ++alt) {
        uint32_t *link = alt ? &p->states[i].alt : &p->states[i].next, to = *link;
        if (p->states[i].op == RX_ACCEPT || (alt && p->states[i].op != RX_SPLIT)) continue;
        while (p->states[to].op == RX_JUMP) to = p->states[to].next;
        for (uint32_t at = *link, after; p->states[at].op == RX_JUMP; at = after) { after = p->states[at].next; p->states[at].next = to; }
        *link = to;
    }
    p->start = expr.start;
    while (p->states[p->start].op == RX_JUMP) p->start = p->states[p->start].next;
    return true;
}

static void rx_room(RxProg *p) {
    if (p->mark) return;
    p->mark = clack_calloc((size_t)p->count * 4 + 2, sizeof *p->mark); /* the others come behind it */
    p->stack = p->mark + p->count;
    p->list = p->stack + p->count + 2;
    p->other = p->list + p->count;
}
/* What a walk needs beside the NFA: made for the first text that gets that far. `prefix`: every match begins with a literal. */
static void rx_ready(RxProg *p, bool prefix, bool reverse) {
    if (p->ready) return;
    p->ready = true;
    rx_room(p);
    uint32_t kinds_here[RX_CLASS_LIMIT];
    p->kinds = kinds_here;
    p->kinds[0] = 0;
    p->kind_count = 1;
    p->fast = true;
    for (uint32_t i = 0; i < p->count && p->fast; ++i) if (p->states[i].op == RX_ANY) p->fast = rx_cut(p, '\n') && rx_cut(p, '\n' + 1);
    for (uint32_t i = 0; i < p->range_count && p->fast; ++i) p->fast = rx_cut(p, p->ranges[i].lo) && rx_cut(p, p->ranges[i].hi + 1);
    p->kinds = NULL;
    if (!p->fast) { p->kind_count = 0; return; }
    p->kinds = clack_alloc(p->kind_count * sizeof *p->kinds);
    memcpy(p->kinds, kinds_here, p->kind_count * sizeof *p->kinds);
    for (uint32_t kind = 0; kind < p->kind_count && p->kinds[kind] < 128; ++kind) memset(p->ascii + p->kinds[kind], (int)kind, 128 - p->kinds[kind]);
    while (1u << p->shift < p->kind_count) ++p->shift;
    p->most = 65536u >> p->shift;
    if (p->most > RX_ROWS) p->most = RX_ROWS;
    rx_forget(p);
    /* What can begin a match in the middle of the text. One that may be empty begins everywhere. */
    rx_next_epoch(p);
    p->found = 0; p->hit = false;
    rx_close(p, p->start, false, false);
    bool empty = p->hit;
    for (uint32_t i = 0; i < p->found; ++i) empty |= p->states[p->list[i]].op == RX_END;
    p->never = !p->found && !empty;
    if (p->found && !empty && !reverse) {
        p->first_len = p->found;
        rx_sort(p);
        p->first = clack_alloc(p->found * sizeof *p->first);
        memcpy(p->first, p->list, p->found * sizeof *p->first);
        bool wide = false, all = true;
        for (uint32_t kind = 0; kind < p->kind_count; ++kind) {
            uint32_t from = p->kinds[kind], to = kind + 1 == p->kind_count ? RX_NONE : p->kinds[kind + 1];
            bool may = false;
            for (uint32_t i = 0; i < p->first_len && !may; ++i) may = rx_consumes(p, &p->states[p->first[i]], from);
            if (from < 128) memset(p->may_begin + from, may, (to < 128 ? to : 128) - from);
            wide |= may && to > 128;
            all &= may;
        }
        memset(p->may_begin + 128, wide, 128);
        p->skips = prefix || !all;
    }
}

static void rx_prog_free(RxProg *p) {
    free(p->states); free(p->ranges); free(p->kinds); free(p->mark);
    free(p->next); free(p->pool); free(p->sets); free(p->slots); free(p->first);
}
static void rx_free(Rx *rx) {
    rx_prog_free(&rx->fore);
    if (rx->back) { rx_prog_free(rx->back); free(rx->back); }
    free(rx->pattern);
    free(rx);
}
static size_t rx_prog_bytes(const RxProg *p) {
    return p->count * (sizeof(RxState) + 4 * sizeof(uint32_t)) + p->range_count * sizeof(RxRange) + (p->kind_count + p->first_len + (size_t)p->pool_room) * sizeof(uint32_t)
        + ((size_t)p->room << p->shift) * sizeof(uint32_t) + p->room * sizeof(RxSet) + (size_t)p->room * 2 * sizeof(uint16_t);
}
static RxProg *rx_back(Rx *rx) {
    if (!rx->back) {
        RxCompiler c;
        rx->back = clack_calloc(1, sizeof *rx->back);
        rx_compile(&c, rx->back, CLACK_STR(rx->pattern, rx->len), true);
        rx_ready(rx->back, false, true);
    }
    return rx->back;
}

/* ---- What a thread keeps ---- */
typedef struct { Rx *of[RX_KEPT]; int count; size_t bytes; } RxCache; /* the last that was used comes first */
static _Thread_local RxCache *rx_cache;
static void rx_cache_end(void *of) {
    RxCache *cache = of;
    rx_cache = NULL;
    for (int i = 0; i < cache->count; ++i) rx_free(cache->of[i]);
    free(cache);
}
/* Released with its thread, whoever started that. */
#if defined(__wasm__)
static bool rx_cache_owned(RxCache *cache) { (void)cache; return true; } /* one thread, which ends with the program */
#elif defined(_WIN32)
static INIT_ONCE rx_cache_once = INIT_ONCE_STATIC_INIT;
static DWORD rx_cache_key = FLS_OUT_OF_INDEXES;
static VOID WINAPI rx_cache_ends(PVOID of) { if (of) rx_cache_end(of); }
static BOOL CALLBACK rx_cache_key_made(PINIT_ONCE once, PVOID with, PVOID *out) { (void)once; (void)with; (void)out; rx_cache_key = FlsAlloc(rx_cache_ends); return TRUE; }
static bool rx_cache_owned(RxCache *cache) {
    InitOnceExecuteOnce(&rx_cache_once, rx_cache_key_made, NULL, NULL);
    return rx_cache_key != FLS_OUT_OF_INDEXES && FlsSetValue(rx_cache_key, cache);
}
#else
#include <pthread.h>
static pthread_once_t rx_cache_once = PTHREAD_ONCE_INIT;
static pthread_key_t rx_cache_key;
static bool rx_cache_keyed;
static void rx_cache_key_made(void) { rx_cache_keyed = !pthread_key_create(&rx_cache_key, rx_cache_end); }
static bool rx_cache_owned(RxCache *cache) {
    pthread_once(&rx_cache_once, rx_cache_key_made);
    return rx_cache_keyed && !pthread_setspecific(rx_cache_key, cache);
}
#endif

static Rx *rx_open(ClackString pattern) {
    RxCache *cache = rx_cache;
    if (!cache) {
        cache = clack_calloc(1, sizeof *cache);
        if (rx_cache_owned(cache)) rx_cache = cache;
        else { free(cache); cache = NULL; }
    }
    for (int i = 0; cache && i < cache->count; ++i) {
        Rx *rx = cache->of[i];
        if (rx->len != pattern.len || (pattern.len && memcmp(rx->pattern, pattern.data, pattern.len))) continue;
        memmove(cache->of + 1, cache->of, (size_t)i * sizeof *cache->of);
        return cache->of[0] = rx;
    }
    Rx *rx = clack_calloc(1, sizeof *rx);
    rx->len = pattern.len;
    rx->pattern = clack_alloc(pattern.len);
    if (pattern.len) memcpy(rx->pattern, pattern.data, pattern.len);
    RxCompiler c;
    rx->bad = !rx_compile(&c, &rx->fore, pattern, false);
    rx->groups = c.groups;
    if (!c.either) { rx->prefix = c.prefix; rx->need = c.need; }
    if (!cache) return rx;
    if (cache->count == RX_KEPT) { Rx *last = cache->of[--cache->count]; cache->bytes -= last->bytes; rx_free(last); }
    memmove(cache->of + 1, cache->of, (size_t)cache->count++ * sizeof *cache->of);
    return cache->of[0] = rx;
}
/* After each use, as the DFA grows with the texts: what is too much goes, if need be this one. */
static void rx_close_use(Rx *rx) {
    RxCache *cache = rx_cache;
    if (!cache) { rx_free(rx); return; }
    rx->used = true;
    size_t bytes = sizeof *rx + rx->len + rx_prog_bytes(&rx->fore) + (rx->back ? sizeof *rx->back + rx_prog_bytes(rx->back) : 0);
    cache->bytes += bytes - rx->bytes;
    rx->bytes = bytes;
    while (cache->bytes > RX_KEPT_BYTES) { Rx *last = cache->of[--cache->count]; cache->bytes -= last->bytes; rx_free(last); }
}

/* ---- Walking a text ---- */
static size_t rx_find(const RxLiteral *l, ClackString t, size_t from) {
    if (t.len < l->len) return SIZE_MAX;
    for (size_t last = t.len - l->len; from <= last; ++from) {
        const char *p = memchr(t.data + from + l->rare, l->text[l->rare], last - from + 1);
        if (!p) break;
        from = (size_t)(p - t.data) - l->rare;
        if (!memcmp(t.data + from, l->text, l->len)) return from;
    }
    return SIZE_MAX;
}
/* The first place from `at` on where a match may begin: text.len when there is none. Only where no match is empty. */
static inline size_t rx_skip(const Rx *rx, ClackString t, size_t at) {
    if (rx->prefix.len) { size_t to = rx_find(&rx->prefix, t, at); return to == SIZE_MAX ? t.len : to; }
    const bool *may = rx->fore.may_begin;
    while (t.len - at >= 4) {
        if (may[(unsigned char)t.data[at]]) return at;
        if (may[(unsigned char)t.data[at + 1]]) return at + 1;
        if (may[(unsigned char)t.data[at + 2]]) return at + 2;
        if (may[(unsigned char)t.data[at + 3]]) return at + 3;
        at += 4;
    }
    while (at < t.len && !may[(unsigned char)t.data[at]]) ++at;
    return at;
}

/* Steps until something has to be looked at, or the text is over. */
static inline uint32_t rx_walk(RxProg *p, ClackString t, size_t *from, uint32_t s) {
    const uint32_t *next = p->next;
    size_t at = *from;
    s &= RX_ROW;
    while (at < t.len) {
        unsigned char b = (unsigned char)t.data[at];
        size_t n = 1;
        uint32_t kind = CLACK_LIKELY(b < 128) ? p->ascii[b] : rx_kind(p, rx_wide(t, at, &n)), to = next[s + kind];
        if (CLACK_UNLIKELY(!to)) { to = rx_step(p, s, kind); next = p->next; }
        at += n;
        s = to;
        if (to >= RX_SKIP) break;
    }
    *from = at;
    return s;
}
static inline bool rx_hit_at_end(const RxProg *p, uint32_t s) { return p->sets[(s & RX_ROW) >> p->shift].hit_at_end; }

/* A DFA only pays when it is used again. A pattern that is new does with its NFA for a text that is short: the longest match at `from`, or
 * with `search` whether one is anywhere from there on. */
#define RX_SHORT 48
static size_t rx_once(RxProg *p, ClackString t, size_t from, bool search, size_t *read) {
    size_t at = from, end = SIZE_MAX, n = 1;
    rx_room(p);
    rx_next_epoch(p);
    p->found = 0; p->hit = false;
    rx_close(p, p->start, !at, false);
    for (;; at += n) {
        if (p->hit) { end = at; if (search) break; }
        if (at == t.len || (!p->found && !search)) break;
        unsigned char b = (unsigned char)t.data[at];
        n = 1;
        uint32_t cp = b < 128 ? b : rx_wide(t, at, &n), had = p->found, *was = p->list;
        p->list = p->other; p->other = was;
        rx_next_epoch(p);
        p->found = 0; p->hit = false;
        for (uint32_t i = 0; i < had; ++i) if (rx_consumes(p, &p->states[was[i]], cp)) rx_close(p, p->states[was[i]].next, false, false);
        if (search) rx_close(p, p->start, false, false);
    }
    *read = at;
    if (at == t.len && !p->hit) {
        rx_next_epoch(p);
        for (uint32_t i = 0; i < p->found; ++i) if (p->states[p->list[i]].op == RX_END) rx_close(p, p->states[p->list[i]].next, !at, true);
        if (p->hit) end = at;
    }
    return end;
}

/* The longest match at `from`, or SIZE_MAX. `read`: how far it had to look. */
static size_t rx_longest(Rx *rx, ClackString t, size_t from, size_t *read) {
    RxProg *p = &rx->fore;
    if (!p->ready) return rx_once(p, t, from, false, read);
    size_t at = from, end = SIZE_MAX;
    uint32_t s = rx_begin(p, false, !from);
    for (;;) {
        if (s & RX_HIT) end = at;
        if (s & RX_DEAD) break;
        if (at == t.len) { if (rx_hit_at_end(p, s)) end = at; break; }
        s = rx_walk(p, t, &at, s);
    }
    *read = at;
    return end;
}

/* The NFA in reverse, from the end down to `least`: the longest match at every start, in `ends`. Threads that came first have later ends,
 * so the first one to reach a state is the one to keep. Without `ends`: whether there is a match. */
typedef struct { uint32_t state; size_t end; } RxThread;
static bool rx_ends(RxProg *p, ClackString t, size_t least, size_t *ends) {
    RxThread *now = clack_alloc(size_mul(p->count, sizeof *now)), *then = clack_alloc(size_mul(p->count, sizeof *then));
    size_t count = 0, at = t.len;
    bool any = false;
    rx_next_epoch(p);
    size_t best = SIZE_MAX;
    for (;;) {
        p->found = 0; p->hit = false;
        rx_close(p, p->start, at == t.len, !at);
        for (uint32_t i = 0; i < p->found; ++i) if (p->states[p->list[i]].op != RX_END) now[count++] = (RxThread){p->list[i], at};
        if (p->hit && best == SIZE_MAX) best = at;
        if (best != SIZE_MAX) { any = true; if (!ends) break; }
        if (ends) ends[at - least] = best;
        if (at == least) break;
        size_t n = 1;
        unsigned char b = (unsigned char)t.data[at - 1];
        uint32_t cp = b < 128 ? b : rx_wide_before(t, at, &n);
        at -= n;
        RxThread *swap = then; then = now; now = swap;
        size_t had = count;
        count = 0; best = SIZE_MAX;
        rx_next_epoch(p);
        for (size_t j = 0; j < had; ++j) {
            const RxState *s = &p->states[then[j].state];
            if (!rx_consumes(p, s, cp)) continue;
            p->found = 0; p->hit = false;
            rx_close(p, s->next, false, !at);
            for (uint32_t i = 0; i < p->found; ++i) if (p->states[p->list[i]].op != RX_END) now[count++] = (RxThread){p->list[i], then[j].end};
            if (p->hit && best == SIZE_MAX) best = then[j].end;
        }
    }
    free(now);
    free(then);
    return any;
}

static bool rx_any(Rx *rx, ClackString t) {
    RxProg *p = &rx->fore;
    if (rx->need.len && rx_find(&rx->need, t, 0) == SIZE_MAX) return false;
    size_t at = 0;
    if (!rx->used && t.len <= RX_SHORT) return rx_once(p, t, 0, true, &at) != SIZE_MAX;
    rx_ready(p, rx->prefix.len != 0, false);
    if (!p->fast) return rx_ends(rx_back(rx), t, 0, NULL);
    uint32_t s = rx_begin(p, true, true);
    for (;;) {
        if (s & RX_HIT) return true;
        if (s & RX_DEAD) return false;
        if (s & RX_SKIP) at = rx_skip(rx, t, at);
        if (at == t.len) return rx_hit_at_end(p, s);
        s = rx_walk(p, t, &at, s);
    }
}

/* Marks every place from `least` on where a match begins. */
static uint64_t *rx_marked(Rx *rx, ClackString t, size_t least) {
    RxProg *p = rx_back(rx);
    uint64_t *marks = clack_calloc((t.len - least) / 64 + 1, sizeof *marks);
    size_t at = t.len;
    for (uint32_t s = rx_begin(p, true, true);;) {
        if (s & RX_HIT || (!at && rx_hit_at_end(p, s))) marks[(at - least) / 64] |= UINT64_C(1) << (at - least) % 64;
        if (s & RX_DEAD || at == least) return marks;
        size_t n = 1;
        unsigned char b = (unsigned char)t.data[at - 1];
        uint32_t kind = b < 128 ? p->ascii[b] : rx_kind(p, rx_wide_before(t, at, &n)), row = s & RX_ROW;
        s = p->next[row + kind];
        if (CLACK_UNLIKELY(!s)) s = rx_step(p, row, kind);
        at -= n;
    }
}

/* One match after the other. */
typedef enum { RX_TRIED, RX_MARKED, RX_ENDS } RxHow;
typedef struct {
    Rx *rx;
    ClackString t;
    RxHow how;
    size_t at, last;    /* where to look from; the end of the match before */
    size_t need, spent; /* where the next literal is; what was read for nothing */
    size_t base;        /* where this way of looking began */
    uint64_t *marks;
    size_t *ends;
} RxScan;

static void rx_scan_ends(RxScan *x) {
    x->how = RX_ENDS;
    x->base = x->at;
    x->ends = clack_alloc(size_mul(size_add(x->t.len - x->at, 1), sizeof *x->ends));
    memset(x->ends, 0xff, (x->t.len - x->at + 1) * sizeof *x->ends);
    rx_ends(rx_back(x->rx), x->t, x->at, x->ends);
}
static void rx_scan_end(RxScan *x) { free(x->marks); free(x->ends); }
static size_t rx_further(ClackString t, size_t at) {
    size_t n = 1;
    if (at < t.len && (unsigned char)t.data[at] >= 128) rx_wide(t, at, &n);
    return at + n;
}

static bool rx_scan(RxScan *x, size_t *start, size_t *end) {
    Rx *rx = x->rx;
    ClackString t = x->t;
    bool once = !rx->used && t.len <= RX_SHORT;
    if (!rx->fore.ready && !once) {
        if (rx->need.len && rx_find(&rx->need, t, 0) == SIZE_MAX) return false;
        rx_ready(&rx->fore, rx->prefix.len != 0, false);
    }
    if (x->how == RX_TRIED && !once && !rx->fore.fast) rx_scan_ends(x);
    while (x->at <= t.len) {
        size_t at = x->at, to, read;
        if (x->how == RX_ENDS) {
            if ((to = x->ends[at - x->base]) == SIZE_MAX) { ++x->at; continue; }
        } else {
            size_t passed = at - x->base, left = t.len - at;
            if (x->how == RX_TRIED && !once && x->spent > 4 * passed + left + 256) {
                x->how = RX_MARKED;
                x->base = at; x->spent = 0;
                x->marks = rx_marked(rx, t, at);
            } else if (x->how == RX_MARKED && x->spent / 32 > passed + left / 4 + 128) { rx_scan_ends(x); continue; }
            if (rx->need.len && (!x->need || x->need - 1 < at)) { /* one more than the place: 0 is not known yet */
                if ((x->need = rx_find(&rx->need, t, at) + 1) == 0) return false;
            }
            if (x->how == RX_MARKED) {
                size_t bit = at - x->base, word = bit / 64, words = (t.len - x->base) / 64 + 1;
                uint64_t bits = x->marks[word] >> bit % 64 << bit % 64;
                while (!bits) { if (++word == words) return false; bits = x->marks[word]; }
                at = x->base + word * 64 + (size_t)__builtin_ctzll(bits);
            } else if (at) {
                if (rx->fore.never) return false;
                if (rx->fore.skips && (at = rx_skip(rx, t, at)) == t.len) return false;
            }
            to = rx_longest(rx, t, at, &read);
            x->spent += read - (to == SIZE_MAX ? at : to);
            if (to == SIZE_MAX) { x->at = rx_further(t, at); continue; }
        }
        if (to == at) {
            x->at = rx_further(t, at);
            if (at && at == x->last) continue; /* nothing, right behind a match */
        } else x->at = to;
        *start = at;
        *end = x->last = to;
        return true;
    }
    return false;
}

/* The groups of the match from..to. Each pass carries as many of them as fit in a fixed room: which way is taken does not depend on them. */
static void rx_groups(Rx *rx, ClackString t, size_t from, size_t to, size_t *slots) {
    RxProg *p = &rx->fore;
    rx_room(p);
    uint32_t live = 0;
    for (uint32_t i = 0; i < p->count; ++i) live += p->states[i].op == RX_CLASS || p->states[i].op == RX_ANY;
    uint32_t many = 65536 / (live + 1), width;
    many = !many ? 1 : many > rx->groups ? rx->groups : many;
    width = many * 2;
    typedef struct { uint32_t state; size_t old; } Todo; /* a state, or the slot to put back: then `state` has the top bit */
    Todo *todo = clack_alloc(((size_t)p->count * 2 + 2) * sizeof *todo);
    size_t *carried = clack_alloc(((size_t)live + 1) * 2 * width * sizeof *carried), *here = clack_alloc(width * sizeof *here);
    uint32_t *threads = clack_alloc(((size_t)live + 1) * 2 * sizeof *threads);
    for (uint32_t low = 1; low <= rx->groups; low += many) {
        size_t *now = carried, *then = carried + ((size_t)live + 1) * width;
        uint32_t *now_at = threads, *then_at = threads + live + 1, had = 0;
        size_t at = from, next = from;
        for (uint32_t cp = 0;; at = next) {
            uint32_t count = 0;
            bool over = false;
            rx_next_epoch(p);
            /* At the first place there is one thread, which has read nothing. */
            for (uint32_t j = 0; j < (at == from ? 1 : had) && !over; ++j) {
                uint32_t state = p->start;
                if (at != from) {
                    const RxState *s = &p->states[then_at[j]];
                    if (!rx_consumes(p, s, cp)) continue;
                    state = s->next;
                    memcpy(here, then + (size_t)j * width, width * sizeof *here);
                } else memset(here, 0xff, width * sizeof *here);
                uint32_t n = 0;
                todo[n++] = (Todo){state, 0};
                while (n && !over) {
                    Todo x = todo[--n];
                    if (x.state >> 31) { here[x.state & 0x7fffffff] = x.old; continue; }
                    if (p->mark[x.state] == p->epoch) continue;
                    p->mark[x.state] = p->epoch;
                    const RxState *s = &p->states[x.state];
                    switch (s->op) {
                    case RX_SPLIT: todo[n++] = (Todo){s->alt, 0}; todo[n++] = (Todo){s->next, 0}; break;
                    case RX_BEGIN: if (!at) todo[n++] = (Todo){s->next, 0}; break;
                    case RX_END: if (at == t.len) todo[n++] = (Todo){s->next, 0}; break;
                    case RX_SAVE:
                        if (s->first >= low * 2 && s->first - low * 2 < width) {
                            uint32_t slot = s->first - low * 2;
                            todo[n++] = (Todo){slot | 0x80000000u, here[slot]};
                            here[slot] = at;
                        }
                        todo[n++] = (Todo){s->next, 0};
                        break;
                    case RX_JUMP: todo[n++] = (Todo){s->next, 0}; break;
                    case RX_ACCEPT:
                        if (at != to) break;
                        for (uint32_t i = 0; i < width && low * 2 + i < (rx->groups + 1) * 2; ++i) slots[low * 2 + i] = here[i];
                        over = true;
                        break;
                    default:
                        now_at[count] = x.state;
                        memcpy(now + (size_t)count++ * width, here, width * sizeof *here);
                    }
                }
            }
            if (over || at == to) break;
            size_t n = 1;
            unsigned char b = (unsigned char)t.data[at];
            cp = b < 128 ? b : rx_wide(t, at, &n);
            next = at + n;
            size_t *swap = then; then = now; now = swap;
            uint32_t *swap_at = then_at; then_at = now_at; now_at = swap_at;
            had = count;
        }
    }
    free(todo); free(carried); free(here); free(threads);
}

bool clack_regex_is_match(ClackString pattern, ClackString text) {
    if (pattern.len > RX_PATTERN_LIMIT) return false;
    Rx *rx = rx_open(pattern);
    bool is = !rx->bad && rx_any(rx, text);
    rx_close_use(rx);
    return is;
}

static ClackString rx_part(ClackString t, size_t from, size_t to) { return from == to ? clack_str_new() : clack_str_from_len(t.data + from, to - from); }

bool clack_regex_find(ClackString pattern, ClackString text, ClackString *out) {
    *out = clack_str_new();
    if (pattern.len > RX_PATTERN_LIMIT) return false;
    Rx *rx = rx_open(pattern);
    RxScan x = {.rx = rx, .t = text};
    size_t from, to;
    bool is = !rx->bad && rx_scan(&x, &from, &to);
    if (is) *out = rx_part(text, from, to);
    rx_scan_end(&x);
    rx_close_use(rx);
    return is;
}

ClackVec clack_regex_find_all(ClackString pattern, ClackString text) {
    ClackVec all = clack_vec_new(sizeof(ClackString));
    if (pattern.len > RX_PATTERN_LIMIT) return all;
    Rx *rx = rx_open(pattern);
    RxScan x = {.rx = rx, .t = text};
    size_t from, to;
    while (!rx->bad && rx_scan(&x, &from, &to)) {
        ClackString one = rx_part(text, from, to);
        clack_vec_push_raw(&all, &one);
    }
    rx_scan_end(&x);
    rx_close_use(rx);
    return all;
}

bool clack_regex_captures(ClackString pattern, ClackString text, ClackVec *out) {
    *out = clack_vec_new(sizeof(ClackString));
    if (pattern.len > RX_PATTERN_LIMIT) return false;
    Rx *rx = rx_open(pattern);
    RxScan x = {.rx = rx, .t = text};
    size_t from, to;
    bool is = !rx->bad && rx_scan(&x, &from, &to);
    rx_scan_end(&x);
    if (is) {
        uint32_t count = rx->groups + 1;
        size_t *slots = clack_alloc((size_t)count * 2 * sizeof *slots);
        memset(slots, 0xff, (size_t)count * 2 * sizeof *slots);
        slots[0] = from; slots[1] = to;
        if (rx->groups) rx_groups(rx, text, from, to, slots);
        *out = clack_vec_with_cap(sizeof(ClackString), count);
        for (uint32_t i = 0; i < count; ++i) {
            ClackString one = slots[i * 2 + 1] == SIZE_MAX ? clack_str_new() : rx_part(text, slots[i * 2], slots[i * 2 + 1]);
            clack_vec_push_raw(out, &one);
        }
        free(slots);
    }
    rx_close_use(rx);
    return is;
}

ClackString clack_regex_replace_all(ClackString pattern, ClackString text, ClackString repl) {
    if (pattern.len > RX_PATTERN_LIMIT) return clack_str_clone(text);
    Rx *rx = rx_open(pattern);
    RxScan x = {.rx = rx, .t = text};
    size_t from, to, copied = 0;
    ClackString out;
    if (rx->bad || !rx_scan(&x, &from, &to)) out = clack_str_clone(text);
    else {
        out = str_buffer(size_add(text.len, repl.len));
        do {
            clack_str_push_len(&out, text.data + copied, from - copied);
            clack_str_push_str(&out, repl);
            copied = to;
        } while (rx_scan(&x, &from, &to));
        clack_str_push_len(&out, text.data + copied, text.len - copied);
    }
    rx_scan_end(&x);
    rx_close_use(rx);
    return out;
}

/* ---- Terminal (raw mode, window size, key input) ---- */
#ifndef _WIN32
#include <termios.h>
#include <sys/ioctl.h>

static struct termios g_clack_orig_termios;
static bool g_clack_raw_active = false;

static void clack_term_atexit_restore(void) {
    if (g_clack_raw_active) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_clack_orig_termios);
        g_clack_raw_active = false;
    }
}

bool clack_term_raw_enter(void) {
    if (g_clack_raw_active) return true;
    if (!isatty(STDIN_FILENO)) return false;
    if (tcgetattr(STDIN_FILENO, &g_clack_orig_termios) != 0) return false;
    struct termios raw = g_clack_orig_termios;
    raw.c_iflag &= (tcflag_t)~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_cflag |= (tcflag_t)(CS8);
    raw.c_lflag &= (tcflag_t)~(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) return false;
    static bool registered = false;
    if (!registered) {
        atexit(clack_term_atexit_restore);
        registered = true;
    }
    g_clack_raw_active = true;
    return true;
}

void clack_term_raw_exit(void) {
    if (!g_clack_raw_active) return;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_clack_orig_termios);
    g_clack_raw_active = false;
}

int64_t clack_term_cols(void) {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) return (int64_t)ws.ws_col;
    if (ioctl(STDIN_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) return (int64_t)ws.ws_col;
    return 80;
}

int64_t clack_term_rows(void) {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0) return (int64_t)ws.ws_row;
    if (ioctl(STDIN_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0) return (int64_t)ws.ws_row;
    return 24;
}

ClackString clack_term_read_key(int64_t timeout_ms) {
    struct pollfd pfd;
    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int t = timeout_ms < 0 ? -1 : (timeout_ms > 60000 ? 60000 : (int)timeout_ms);
    int r = poll(&pfd, 1, t);
    if (r <= 0 || !(pfd.revents & POLLIN)) return clack_str_new();
    char buf[16];
    ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
    if (n <= 0) return clack_str_new();
    return clack_str_from_len(buf, (size_t)n);
}

/* ---- Streaming Bidirectional Process Pipes ---- */
#define CLACK_MAX_PIPE_PROCS 64
typedef struct ClackPipeProc {
    bool used;
    pid_t pid;
    int stdin_fd;
    int stdout_fd;
    char *buf;
    size_t buf_len;
    size_t buf_cap;
    bool eof;
} ClackPipeProc;

static ClackPipeProc g_pipe_procs[CLACK_MAX_PIPE_PROCS];
static atomic_flag pipe_slots = ATOMIC_FLAG_INIT;

static ClackPipeProc *pipe_proc_get(int64_t handle) {
    if (handle < 1 || handle > CLACK_MAX_PIPE_PROCS) return NULL;
    ClackPipeProc *p = &g_pipe_procs[handle - 1];
    return p->used ? p : NULL;
}

static void pipe_slot_release(ClackPipeProc *p) {
    free(p->buf);
    while (atomic_flag_test_and_set(&pipe_slots)) sched_yield();
    memset(p, 0, sizeof(*p));
    p->stdin_fd = p->stdout_fd = -1;
    atomic_flag_clear(&pipe_slots);
}

int64_t clack_proc_pipe_spawn(ClackString program, ClackVec args, ClackString cwd) {
    if (!program.data || !program.len || (args.len && args.elem_size != sizeof(ClackString))) return -1;
    ClackCStr prog_c, cwd_c;
    if (!clack_cstr_open(&prog_c, program)) return -1;
    if (!clack_cstr_open(&cwd_c, cwd)) { clack_cstr_close(&prog_c); return -1; }
    size_t argc = args.len;
    ClackCStr arg_stack[16];
    ClackCStr *arg_cs = argc <= 16 ? arg_stack : clack_alloc(size_mul(argc, sizeof *arg_cs));
    ClackString *as = (ClackString *)args.data;
    size_t opened = 0;
    bool args_ok = true;
    for (; opened < argc; ++opened) {
        if (!clack_cstr_open(&arg_cs[opened], as[opened])) { args_ok = false; break; }
    }
    if (!args_ok) {
        for (size_t i = 0; i < opened; ++i) clack_cstr_close(&arg_cs[i]);
        if (arg_cs != arg_stack) free(arg_cs);
        clack_cstr_close(&cwd_c);
        clack_cstr_close(&prog_c);
        return -1;
    }
    int slot = -1;
    while (atomic_flag_test_and_set(&pipe_slots)) sched_yield();
    for (int i = 0; i < CLACK_MAX_PIPE_PROCS; ++i) {
        if (!g_pipe_procs[i].used) {
            memset(&g_pipe_procs[i], 0, sizeof g_pipe_procs[i]);
            g_pipe_procs[i].used = true;
            g_pipe_procs[i].stdin_fd = g_pipe_procs[i].stdout_fd = -1;
            slot = i;
            break;
        }
    }
    atomic_flag_clear(&pipe_slots);
    if (slot < 0) {
        for (size_t i = 0; i < argc; ++i) clack_cstr_close(&arg_cs[i]);
        if (arg_cs != arg_stack) free(arg_cs);
        clack_cstr_close(&cwd_c);
        clack_cstr_close(&prog_c);
        return -1;
    }
    int in_p[2], out_p[2];
    char **argv = (char **)calloc(argc + 2, sizeof(char *));
    if (!argv) {
        for (size_t i = 0; i < argc; ++i) clack_cstr_close(&arg_cs[i]);
        if (arg_cs != arg_stack) free(arg_cs);
        clack_cstr_close(&cwd_c);
        clack_cstr_close(&prog_c);
        pipe_slot_release(&g_pipe_procs[slot]);
        return -1;
    }
    argv[0] = (char *)prog_c.p;
    for (size_t i = 0; i < argc; ++i) argv[i + 1] = (char *)arg_cs[i].p;
    argv[argc + 1] = NULL;
    fflush(NULL);
    /* As in run_child: a program that is started meanwhile must not inherit these, or the end of the input never comes. */
    while (atomic_flag_test_and_set(&launch_lock)) sched_yield();
    bool in_made = make_pipe(in_p), made = in_made && make_pipe(out_p);
    if (!made) {
        atomic_flag_clear(&launch_lock);
        if (in_made) { close(in_p[0]); close(in_p[1]); }
        free(argv);
        for (size_t i = 0; i < argc; ++i) clack_cstr_close(&arg_cs[i]);
        if (arg_cs != arg_stack) free(arg_cs);
        clack_cstr_close(&cwd_c);
        clack_cstr_close(&prog_c);
        pipe_slot_release(&g_pipe_procs[slot]);
        return -1;
    }
    pid_t pid = fork();
    if (pid) atomic_flag_clear(&launch_lock);
    if (pid == 0) {
        setpgid(0, 0);
        child_signals();
        dup2(in_p[0], STDIN_FILENO);
        dup2(out_p[1], STDOUT_FILENO);
        close(in_p[0]); close(in_p[1]); close(out_p[0]); close(out_p[1]);
        if (cwd.len > 0) {
            if (chdir(cwd_c.p) != 0) _exit(126);
        }
        execvp(prog_c.p, argv);
        _exit(errno == ENOENT ? 127 : 126);
    }
    free(argv);
    for (size_t i = 0; i < argc; ++i) clack_cstr_close(&arg_cs[i]);
    if (arg_cs != arg_stack) free(arg_cs);
    clack_cstr_close(&cwd_c);
    clack_cstr_close(&prog_c);
    close(in_p[0]);
    close(out_p[1]);
    if (pid < 0) { close(in_p[1]); close(out_p[0]); pipe_slot_release(&g_pipe_procs[slot]); return -1; }
    fcntl(out_p[0], F_SETFL, fcntl(out_p[0], F_GETFL, 0) | O_NONBLOCK);
    ClackPipeProc *p = &g_pipe_procs[slot];
    p->pid = pid;
    p->stdin_fd = in_p[1];
    p->stdout_fd = out_p[0];
    return (int64_t)(slot + 1);
}

int64_t clack_proc_pipe_wait(int64_t handle) {
    ClackPipeProc *p = pipe_proc_get(handle);
    if (!p) return -1;
    if (p->stdin_fd >= 0) { close(p->stdin_fd); p->stdin_fd = -1; }
    if (p->stdout_fd >= 0) { close(p->stdout_fd); p->stdout_fd = -1; }
    int status = 0;
    bool stopped = false;
    if (clack_stoppable()) {
        pid_t done;
        while (!(done = waitpid(p->pid, &status, WNOHANG)) || (done < 0 && errno == EINTR)) {
            if (clack_stopped()) {
                stopped = true;
                if (p->pid > 0) {
                    if (getpgid(p->pid) == p->pid) kill(-p->pid, SIGKILL);
                    kill(p->pid, SIGKILL);
                    while (waitpid(p->pid, &status, 0) < 0 && errno == EINTR) {}
                }
                break;
            }
            clack_stop_ops->nap(5);
        }
    } else while (waitpid(p->pid, &status, 0) < 0 && errno == EINTR) {}
    pipe_slot_release(p);
    if (stopped) return -1;
    return WIFEXITED(status) ? (int64_t)WEXITSTATUS(status) : (WIFSIGNALED(status) ? (int64_t)(128 + WTERMSIG(status)) : -1);
}

void clack_proc_pipe_kill(int64_t handle) {
    ClackPipeProc *p = pipe_proc_get(handle);
    if (!p) return;
    if (p->pid > 0) { kill(-p->pid, SIGKILL); kill(p->pid, SIGKILL); }
    (void)clack_proc_pipe_wait(handle);
}
#endif

bool clack_proc_pipe_write(int64_t handle, ClackString data) {
    ClackPipeProc *p = pipe_proc_get(handle);
    if (!p || p->stdin_fd < 0) return false;
    size_t sent = 0;
    while (sent < data.len) {
        ssize_t n = write(p->stdin_fd, data.data + sent, data.len - sent);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        sent += (size_t)n;
    }
    return true;
}

bool clack_proc_pipe_read_line(int64_t handle, int64_t timeout_ms, ClackString *out) {
    *out = clack_str_new();
    ClackPipeProc *p = pipe_proc_get(handle);
    if (!p || p->stdout_fd < 0) return false;
    int64_t start = timeout_ms > 0 ? clack_time_monotonic_ns() : 0;
    for (;;) {
        if (p->buf_len > 0) {
            char *nl = (char *)memchr(p->buf, '\n', p->buf_len);
            if (nl) {
                if (!clack_claim()) return false;
                size_t line_len = (size_t)(nl - p->buf);
                size_t trim_len = (line_len > 0 && p->buf[line_len - 1] == '\r') ? line_len - 1 : line_len;
                clack_str_drop(out);
                *out = clack_str_from_len(p->buf, trim_len);
                size_t rem = p->buf_len - (line_len + 1);
                if (rem > 0) memmove(p->buf, nl + 1, rem);
                p->buf_len = rem;
                return true;
            }
            if (p->eof) {
                if (!clack_claim()) return false;
                clack_str_drop(out);
                *out = clack_str_from_len(p->buf, p->buf_len);
                p->buf_len = 0;
                return true;
            }
        } else if (p->eof) {
            return false;
        }
        int wait_ms = -1;
        if (timeout_ms == 0) wait_ms = 0;
        else if (timeout_ms > 0) {
            int64_t left = timeout_ms - (clack_time_monotonic_ns() - start) / 1000000LL;
            if (left <= 0) return false;
            wait_ms = left > INT_MAX ? INT_MAX : (int)left;
        }
        struct pollfd pfd;
        pfd.fd = p->stdout_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        if (clack_stoppable() && !clack_wait_fd(p->stdout_fd, false, wait_ms)) return false;
        int pr = poll(&pfd, 1, wait_ms);
        if (pr == 0) return false;
        if (pr < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        char tmp[4096];
        ssize_t n = read(p->stdout_fd, tmp, sizeof(tmp));
        if (n > 0) {
            if (p->buf_len + (size_t)n > p->buf_cap) {
                size_t ncap = p->buf_cap ? p->buf_cap * 2 : 8192;
                while (ncap < p->buf_len + (size_t)n) ncap *= 2;
                p->buf = (char *)clack_realloc(p->buf, ncap);
                p->buf_cap = ncap;
            }
            memcpy(p->buf + p->buf_len, tmp, (size_t)n);
            p->buf_len += (size_t)n;
        } else if (n == 0) {
            p->eof = true;
        } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            p->eof = true;
        }
    }
}

void clack_proc_pipe_close_stdin(int64_t handle) {
    ClackPipeProc *p = pipe_proc_get(handle);
    if (p && p->stdin_fd >= 0) { close(p->stdin_fd); p->stdin_fd = -1; }
}
#endif /* CLACK_SHA_ONLY */
#ifndef CLACK_SHA_ONLY
#include <stdatomic.h>
/* ---- a value of a `static`, made when it is first asked for: 0 not yet, 1 somebody is making it, 2 there, 3 poisoned ---- */
bool clack_once_first(int64_t *once) {
    _Atomic int64_t *o = (_Atomic int64_t *)once;
    int64_t s = atomic_load_explicit(o, memory_order_acquire);
    if (s == 2) return false;
    if (s == 3) clack_panic("LazyLock instance has previously been poisoned", __FILE__, __LINE__);
    for (;;) {
        int64_t none = 0;
        if (atomic_compare_exchange_strong(o, &none, 1)) return true;
        for (int tries = 0; ; ++tries) {
            s = atomic_load_explicit(o, memory_order_acquire);
            if (s == 2) return false;
            if (s == 3) clack_panic("LazyLock instance has previously been poisoned", __FILE__, __LINE__);
            if (s == 0) break;
#ifdef _WIN32
            Sleep(tries > 50);
#else
            if (tries < 50) sched_yield(); else nanosleep(&(struct timespec){0, 100000}, NULL);
#endif
        }
    }
}
typedef struct AtEnd { void (*end)(void *); void *of; struct AtEnd *next; } AtEnd;
static _Thread_local AtEnd *at_end, **at_end_last;
void clack_at_thread_end(void (*end)(void *), void *of) {  /* the first one made goes first */
    AtEnd *a = clack_alloc(sizeof *a);
    *a = (AtEnd){end, of, NULL};
    if (!at_end) at_end_last = &at_end;
    *at_end_last = a; at_end_last = &a->next;
}
void clack_thread_ends(void) {  /* releasing one may make another */
    for (AtEnd *a; (a = at_end); free(a)) { at_end = a->next; a->end(a->of); }
}
void clack_once_done(int64_t *once) { atomic_store_explicit((_Atomic int64_t *)once, 2, memory_order_release); }
void clack_once_poison(void *once) { atomic_store_explicit((_Atomic int64_t *)once, 3, memory_order_release); }
void clack_once_reset(int64_t *once) { atomic_store_explicit((_Atomic int64_t *)once, 0, memory_order_release); }
#endif
