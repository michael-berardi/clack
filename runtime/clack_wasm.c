/* Clack for WebAssembly: the part of the C library that the runtime uses, for a machine with nothing under it.
 *
 * Compiled with the program and cut down with it: what a program does not come to is not in its module. With CLACK_WASI the system is that
 * of WASI (preview 1); without it there is none, and what asks for a file or a clock gets an error. The compiler refuses such programs
 * before that (compiler/wasm.c).
 *
 * The approximations in "numbers" (exp, expm1, log, log1p, sin, cos, asin, atan, erf) have the coefficients of FDLIBM:
 *   Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved. Developed at SunSoft, a Sun Microsystems, Inc. business.
 *   Permission to use, copy, modify, and distribute this software is freely granted, provided that this notice is preserved. */
#include "clack_wasm.h"
#ifdef __wasm_simd128__
#include <wasm_simd128.h>
#endif
typedef unsigned long word;  /* an address, or a size that fits into the memory */
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#define LIKELY(x) __builtin_expect(!!(x), 1)
#define SMALL_CODE __attribute__((minsize))
#define ALONE __attribute__((noinline))

int errno;

/* ---- memory ---- */
#define LOAD(t, p) ({ t v_; __builtin_memcpy(&v_, (p), sizeof v_); v_; })
#define STORE(t, p, v) do { t v_ = (v); __builtin_memcpy((p), &v_, sizeof v_); } while (0)
/* Up to 32 bytes by two reads that may overlap, before anything is written: that is right for any order of the two places. The machine's
 * own copy is a call out of the module, which takes as long as copying a hundred bytes. */
static inline __attribute__((always_inline)) bool copy_short(uint8_t *to, const uint8_t *from, word n) {
    if (n > 32) return false;
    if (n >= 16) {
        typedef struct { uint64_t a, b; } Two;
        Two x = LOAD(Two, from), y = LOAD(Two, from + n - 16);
        STORE(Two, to, x); STORE(Two, to + n - 16, y);
    } else if (n >= 8) {
        uint64_t x = LOAD(uint64_t, from), y = LOAD(uint64_t, from + n - 8);
        STORE(uint64_t, to, x); STORE(uint64_t, to + n - 8, y);
    } else if (n >= 4) {
        uint32_t x = LOAD(uint32_t, from), y = LOAD(uint32_t, from + n - 4);
        STORE(uint32_t, to, x); STORE(uint32_t, to + n - 4, y);
    } else if (n) {
        uint8_t x = from[0], y = from[n >> 1], z = from[n - 1];
        to[0] = x; to[n >> 1] = y; to[n - 1] = z;
    }
    return true;
}
void *clack_w_copy(void *to, const void *from, word n) { if (!copy_short(to, from, n)) __builtin_memmove(to, from, n); return to; }
void *clack_w_move(void *to, const void *from, word n) { return clack_w_copy(to, from, n); }
void *clack_w_fill(void *to, int c, word n) { __builtin_memset(to, c, n); return to; }
int clack_w_compare(const void *a_, const void *b_, word n) {
    const uint8_t *a = a_, *b = b_;
#ifdef __wasm_simd128__
    for (; n >= 16; a += 16, b += 16, n -= 16) {
        unsigned other = wasm_i8x16_bitmask(wasm_i8x16_ne(wasm_v128_load(a), wasm_v128_load(b)));
        if (other) { int i = __builtin_ctz(other); return a[i] < b[i] ? -1 : 1; }
    }
#endif
    for (; n >= 8; a += 8, b += 8, n -= 8) {
        uint64_t x = LOAD(uint64_t, a), y = LOAD(uint64_t, b);
        if (x != y) { x = __builtin_bswap64(x); y = __builtin_bswap64(y); return x < y ? -1 : 1; }
    }
    for (; n; ++a, ++b, --n) if (*a != *b) return *a < *b ? -1 : 1;
    return 0;
}
void *clack_w_find(const void *s, int c, word n) {
    const uint8_t *p = s;
#ifdef __wasm_simd128__
    for (v128_t all = wasm_i8x16_splat((int8_t)c); n >= 16; p += 16, n -= 16) {
        unsigned found = wasm_i8x16_bitmask(wasm_i8x16_eq(wasm_v128_load(p), all));
        if (found) return (void *)(p + __builtin_ctz(found));
    }
#endif
    for (; n; ++p, --n) if (*p == (uint8_t)c) return (void *)p;
    return NULL;
}
/* The C compiler makes calls of these by itself, with the names and the sizes of C. */
#undef memcpy
#undef memmove
#undef memset
#undef memcmp
#undef strlen
#undef memchr
__attribute__((no_builtin)) void *memmove(void *to_, const void *from_, word n) {
    uint8_t *to = to_; const uint8_t *from = from_;
#ifdef __wasm_bulk_memory__
    __asm__("local.get %0\nlocal.get %1\nlocal.get %2\nmemory.copy 0, 0" : : "r"(to), "r"(from), "r"(n) : "memory");
#else
    if (to <= from) for (word i = 0; i < n; ++i) to[i] = from[i];
    else while (n--) to[n] = from[n];
#endif
    return to_;
}
void *memcpy(void *to, const void *from, word n) { return memmove(to, from, n); }
__attribute__((no_builtin)) void *memset(void *to_, int c, word n) {
#ifdef __wasm_bulk_memory__
    __asm__("local.get %0\nlocal.get %1\nlocal.get %2\nmemory.fill 0" : : "r"(to_), "r"(c), "r"(n) : "memory");
#else
    for (uint8_t *to = to_; n--; ) *to++ = (uint8_t)c;
#endif
    return to_;
}
__attribute__((no_builtin)) int memcmp(const void *a, const void *b, word n) { return clack_w_compare(a, b, n); }
__attribute__((no_builtin)) word strlen(const char *s) { const char *p = s; while (*p) ++p; return (word)(p - s); }
__attribute__((no_builtin)) void *memchr(const void *s, int c, word n) { return clack_w_find(s, c, n); }
size_t clack_w_length(const char *s) { return (size_t)strlen(s); }
#define strlen(s) clack_w_length(s)
#define memcpy(d, s, n) (CLACK_W_SMALL(n) ? __builtin_memcpy(d, s, (unsigned long)(n)) : clack_w_copy(d, s, (unsigned long)(n)))
#define memmove(d, s, n) clack_w_move(d, s, (unsigned long)(n))
#define memset(d, c, n) __builtin_memset(d, c, (unsigned long)(n))

size_t clack_w_nlength(const char *s, size_t n) { size_t i = 0; while (i < n && s[i]) ++i; return i; }
size_t clack_w_span(const char *s, const char *of, bool in) {
    size_t n = 0;
    for (; s[n]; ++n) {
        const char *p = of;
        while (*p && *p != s[n]) ++p;
        if (!*p == in) break;
    }
    return n;
}
int clack_w_ncompare(const char *a, const char *b, size_t n) {
    for (; n; ++a, ++b, --n) if (*a != *b || !*a) return (uint8_t)*a - (uint8_t)*b;
    return 0;
}
static int small(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int clack_w_ncompare_any_case(const char *a, const char *b, size_t n) {
    for (; n; ++a, ++b, --n) if (small(*a) != small(*b) || !*a) return small((uint8_t)*a) - small((uint8_t)*b);
    return 0;
}
char *strchr(const char *s, int c) { for (;; ++s) { if (*s == (char)c) return (char *)s; if (!*s) return NULL; } }
char *strrchr(const char *s, int c) { const char *at = NULL; do if (*s == (char)c) at = s; while (*s++); return (char *)at; }
char *strpbrk(const char *s, const char *of) { s += strcspn(s, of); return *s ? (char *)s : NULL; }
char *strstr(const char *s, const char *of) {
    size_t n = strlen(of);
    for (; ; ++s) { if (!strncmp(s, of, n)) return (char *)s; if (!*s) return NULL; }
}

/* ---- the heap ----
 * Blocks one after another, each with the size of itself and the block before it in the 8 bytes in front of what it holds, which begins
 * at a multiple of 16. Free ones are in lists by size (sixteen bytes apart up to 512, then four to a power of two), and a bit says which
 * lists have any, so that both ways take the same short time whatever there is. Two free ones never lie side by side. What nothing was
 * ever put into is behind `top`, and more is asked of the machine when that is used up. */
typedef struct Block { uint32_t size; struct Block *before; struct Block *next, **at; } Block;  /* the last two only in a free one */
enum { FREE = 1, HEAD = 8, STEP = 16, BINS = 128 };
extern char __heap_base[];
static Block *bins[BINS];
static uint32_t has[BINS / 32];
static Block *top, *last;             /* where the free room begins, and the block before it */
static word end, touched;             /* where the memory ends, and up to where something was ever written */
static inline word size_of(const Block *b) { return b->size & ~(word)FREE; }
static inline Block *after(Block *b) { return (Block *)((char *)b + size_of(b)); }
static inline unsigned bin_of(word size) {
    if (size <= 512) return (unsigned)(size / STEP) - 1;
    unsigned log = 31u - (unsigned)__builtin_clzl(size);
    return 32 + (log - 9) * 4 + ((size >> (log - 2)) & 3);
}
static inline void put(Block *b, word size) {
    unsigned i = bin_of(size);
    b->size = (uint32_t)size | FREE;
    after(b)->before = b;
    b->next = bins[i]; b->at = &bins[i];
    if (b->next) b->next->at = &b->next;
    bins[i] = b; has[i / 32] |= 1u << i % 32;
}
static inline void take(Block *b) {
    *b->at = b->next;
    if (b->next) b->next->at = b->at;
    else if (b->at >= bins && b->at < bins + BINS) { unsigned i = (unsigned)(b->at - bins); has[i / 32] &= ~(1u << i % 32); }
}
/* Room behind `top` for a block of this size, and the head of the next. */
static ALONE bool more(word size) {
    if (!top) {
        top = (Block *)((((word)__heap_base + HEAD + 15) & ~15ul) - HEAD);
        touched = (word)top; end = __builtin_wasm_memory_size(0) * 65536ul;
        if (end - (word)top >= size + 2 * HEAD && end > (word)top) return true;
    }
    word want = size + 2 * HEAD, room = end - (word)top;  /* the last page may end at 4 GiB, where `end` is 0: the subtraction still holds */
    if (size > 0xfffe0000ul) return false;
    word need = want > room ? (want - room + 65535) / 65536 : 0, spare = (end - (word)__heap_base) / 65536 / 8;
    if (!need) return true;
    if (spare > 256) spare = 256;
    word was = __builtin_wasm_memory_grow(0, need + spare);
    if (was == (word)-1) { spare = 0; was = __builtin_wasm_memory_grow(0, need); }
    if (was == (word)-1) return false;
    if (was * 65536ul != end) {  /* somebody else took memory in between: what is left before it is lost, and the heap goes on behind it */
        Block *b = top; b->size = 0; b->before = last;  /* never free, so nothing is joined across it */
        last = b; top = (Block *)(was * 65536ul + HEAD); touched = (word)top; end = (was + need + spare) * 65536ul;
        return more(size);
    }
    end = (was + need + spare) * 65536ul;
    return true;
}
/* A block of `size` out of one that is as large or larger; the rest goes back. */
static inline void *cut(Block *b, word size) {
    word rest = size_of(b) - size;
    b->size = (uint32_t)size;
    Block *r = after(b);
    r->before = b;
    if (rest) put(r, rest);
    return (char *)b + HEAD;
}
void *clack_w_malloc(size_t n) {
    if (UNLIKELY(n > 0xfffd0000ull)) { errno = ENOMEM; return NULL; }
    word size = ((word)n + HEAD + STEP - 1) & ~(word)(STEP - 1);
    unsigned i = bin_of(size);
    if (i >= 32) {  /* in its own list may also be some that are too small */
        for (Block *b = bins[i]; b; b = b->next) if (size_of(b) >= size) { take(b); return cut(b, size); }
        ++i;
    }
    unsigned w = i / 32;
    uint32_t bits = w < BINS / 32 ? has[w] & ~0u << i % 32 : 0;
    while (!bits && ++w < BINS / 32) bits = has[w];
    if (bits) {
        Block *b = bins[w * 32 + (unsigned)__builtin_ctz(bits)];
        take(b);
        return cut(b, size);
    }
    if (UNLIKELY(!top || end - (word)top < size + 2 * HEAD)) if (!more(size)) { errno = ENOMEM; return NULL; }
    Block *b = top;
    b->size = (uint32_t)size; b->before = last;
    last = b; top = after(b);
    if ((word)top > touched) touched = (word)top;
    return (char *)b + HEAD;
}
void clack_w_free(void *p) {
    if (!p) return;
    Block *b = (Block *)((char *)p - HEAD), *n = after(b), *before = b->before;
    word size = size_of(b);
    if (before && before->size & FREE) { take(before); size += size_of(before); b = before; }
    if (n == top) { top = b; last = b->before; return; }
    if (n->size & FREE) { take(n); size += size_of(n); }
    put(b, size);
}
void *clack_w_calloc(size_t count, size_t size) {
    size_t n = count * size;
    if (count > UINT32_MAX || size > UINT32_MAX) { errno = ENOMEM; return NULL; }
    word clean = touched;
    char *p = clack_w_malloc(n);
    if (!p) return NULL;
    word from = (word)p, dirty = clean > from ? clean - from : 0;  /* what nobody has written to is zero */
    __builtin_memset(p, 0, dirty < n ? dirty : (word)n);
    return p;
}
void *clack_w_realloc(void *p, size_t n) {
    if (!p) return clack_w_malloc(n);
    Block *b = (Block *)((char *)p - HEAD), *x = after(b);
    word had = size_of(b), size;
    if (n > 0xfffd0000ull) { errno = ENOMEM; return NULL; }
    size = ((word)n + HEAD + STEP - 1) & ~(word)(STEP - 1);
    if (size <= had) {
        if (had - size < 1024 || had - size < had / 2) return p;
    } else if (x == top) {
        if (end - (word)b < size + 2 * HEAD) { if (!more(size - had) || x != top) goto move; }
        b->size = (uint32_t)size; top = after(b);
        if ((word)top > touched) touched = (word)top;
        return p;
    } else if (x->size & FREE && had + size_of(x) >= size) {
        take(x);
        b->size = (uint32_t)(had + size_of(x));
        return cut(b, size);
    }
move:;
    void *to = clack_w_malloc(n);
    if (!to) return NULL;
    word keep = had - HEAD < n ? had - HEAD : (word)n;
    clack_w_copy(to, p, keep);
    clack_w_free(p);
    return to;
}

/* Heap sort goes back and forth in the memory, but needs none of its own and has no bad case. */
static void swap(char *a, char *b, word n) { for (; n; ++a, ++b, --n) { char t = *a; *a = *b; *b = t; } }
void SMALL_CODE clack_w_sort(void *v_, size_t n_, size_t width, int (*order)(const void *, const void *)) {
    char *v = v_; word n = (word)n_, w = (word)width;
    if (n < 2) return;
    for (word i = n / 2, m = n; ; ) {
        if (i) --i; else { if (!--m) return; swap(v, v + m * w, w); }
        for (word at = i, child; (child = 2 * at + 1) < m; at = child) {
            if (child + 1 < m && order(v + child * w, v + (child + 1) * w) < 0) ++child;
            if (order(v + at * w, v + child * w) >= 0) break;
            swap(v + at * w, v + child * w, w);
        }
    }
}

/* ---- arithmetic with 128 bits, by the names that the C compiler gives it ---- */
typedef __int128 i128; typedef unsigned __int128 u128;
typedef union { u128 all; struct { uint64_t lo, hi; } half; } Wide;
static inline u128 wide(uint64_t hi, uint64_t lo) { Wide w; w.half.lo = lo; w.half.hi = hi; return w.all; }
static inline uint64_t lo_of(u128 x) { return ((Wide){.all = x}).half.lo; }
static inline uint64_t hi_of(u128 x) { return ((Wide){.all = x}).half.hi; }
static inline u128 product(uint64_t a, uint64_t b) {
    uint64_t al = (uint32_t)a, ah = a >> 32, bl = (uint32_t)b, bh = b >> 32;
    uint64_t ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh, mid = (ll >> 32) + (uint32_t)lh + (uint32_t)hl;
    return wide(hh + (lh >> 32) + (hl >> 32) + (mid >> 32), mid << 32 | (uint32_t)ll);
}
i128 __multi3(i128 a, i128 b) {
    u128 r = product(lo_of((u128)a), lo_of((u128)b));
    return (i128)wide(hi_of(r) + lo_of((u128)a) * hi_of((u128)b) + hi_of((u128)a) * lo_of((u128)b), lo_of(r));
}
i128 __ashlti3(i128 a, int n) { uint64_t l = lo_of((u128)a), h = hi_of((u128)a); return (i128)(n & 64 ? wide(l << (n & 63), 0) : n ? wide(h << n | l >> (64 - n), l << n) : (u128)a); }
i128 __lshrti3(i128 a, int n) { uint64_t l = lo_of((u128)a), h = hi_of((u128)a); return (i128)(n & 64 ? wide(0, h >> (n & 63)) : n ? wide(h >> n, l >> n | h << (64 - n)) : (u128)a); }
i128 __ashrti3(i128 a, int n) {
    uint64_t l = lo_of((u128)a), h = hi_of((u128)a); int64_t s = (int64_t)h;
    return (i128)(n & 64 ? wide((uint64_t)(s >> 63), (uint64_t)(s >> (n & 63))) : n ? wide((uint64_t)(s >> n), l >> n | h << (64 - n)) : (u128)a);
}
static u128 SMALL_CODE divide(u128 a, u128 b, u128 *rest) {
    u128 q = 0;
    if (!hi_of(a) && !hi_of(b)) { uint64_t x = lo_of(a), y = lo_of(b); if (!y) __builtin_trap(); *rest = x % y; return x / y; }
    if (!b) __builtin_trap();
    int by = (hi_of(b) ? __builtin_clzll(hi_of(b)) : 64 + __builtin_clzll(lo_of(b))) - (hi_of(a) ? __builtin_clzll(hi_of(a)) : 64 + __builtin_clzll(lo_of(a)));
    if (by >= 0) for (b <<= by; by >= 0; --by, b >>= 1) { q <<= 1; if (a >= b) { a -= b; q |= 1; } }
    *rest = a;
    return q;
}
u128 __udivti3(u128 a, u128 b) { u128 r; return divide(a, b, &r); }
u128 __umodti3(u128 a, u128 b) { u128 r; divide(a, b, &r); return r; }
i128 __divti3(i128 a, i128 b) { u128 r, q = divide(a < 0 ? -(u128)a : (u128)a, b < 0 ? -(u128)b : (u128)b, &r); return (i128)((a < 0) != (b < 0) ? -q : q); }
i128 __modti3(i128 a, i128 b) { u128 r; divide(a < 0 ? -(u128)a : (u128)a, b < 0 ? -(u128)b : (u128)b, &r); return (i128)(a < 0 ? -r : r); }
i128 __muloti4(i128 a, i128 b, int *over) {
    i128 r = (i128)((u128)a * (u128)b);
    *over = a && ((a == -1 && b == (i128)((u128)1 << 127)) || (a != -1 && r / a != b));
    return r;
}
/* Rounded to the nearest, to the even one in the middle. */
static double SMALL_CODE from_wide(u128 x, int keep) {
    int n = hi_of(x) ? 128 - __builtin_clzll(hi_of(x)) : lo_of(x) ? 64 - __builtin_clzll(lo_of(x)) : 0, by = n - keep;
    if (by <= 0) return (double)lo_of(x);
    uint64_t m = lo_of(x >> by); u128 rest = x & (((u128)1 << by) - 1), half = (u128)1 << (by - 1);
    m += rest > half || (rest == half && m & 1);
    return ldexp((double)m, by);
}
double __floatuntidf(u128 x) { return from_wide(x, 53); }
double __floattidf(i128 x) { return x < 0 ? -from_wide(-(u128)x, 53) : from_wide((u128)x, 53); }
float __floatuntisf(u128 x) { return (float)from_wide(x, 24); }
float __floattisf(i128 x) { return (float)(x < 0 ? -from_wide(-(u128)x, 24) : from_wide((u128)x, 24)); }
u128 __fixunsdfti(double x) {
    if (!(x >= 1)) return 0;
    if (x >= 0x1p128) return ~(u128)0;
    uint64_t hi = (uint64_t)(x * 0x1p-64);
    return wide(hi, (uint64_t)(x - (double)hi * 0x1p64));
}
i128 __fixdfti(double x) {
    if (x >= 0x1p127) return (i128)(~(u128)0 >> 1);
    if (x <= -0x1p127) return (i128)((u128)1 << 127);
    return x < 0 ? -(i128)__fixunsdfti(-x) : (i128)__fixunsdfti(x);
}
u128 __fixunssfti(float x) { return __fixunsdfti(x); }
i128 __fixsfti(float x) { return __fixdfti(x); }

/* ---- numbers in decimal ----
 * All digits of m * 2^e, up to 770 of them, which are its exact value; the point is after the first *point. */
enum { ALL_DIGITS = 800 };
static int SMALL_CODE every_digit(uint64_t m, int e, char *out, int *point) {
    uint32_t v[90];  /* nine digits each, the lowest first */
    int n = 0, zeros = 0, len = 0;
    if (!m) { out[0] = '0'; *point = 1; return 1; }
    while (e < 0 && !(m & 1)) { m >>= 1; ++e; }
    for (; m; m /= 1000000000) v[n++] = (uint32_t)(m % 1000000000);
    if (e < 0) zeros = -e;  /* m / 2^k is m * 5^k / 10^k */
    for (int left = e < 0 ? -e : e; left;) {
        int by = e < 0 ? (left > 13 ? 13 : left) : (left > 29 ? 29 : left);
        uint32_t times = 1; uint64_t carry = 0;
        if (e < 0) for (int i = 0; i < by; ++i) times *= 5; else times <<= by;
        for (int i = 0; i < n; ++i) { carry += (uint64_t)v[i] * times; v[i] = (uint32_t)(carry % 1000000000); carry /= 1000000000; }
        for (; carry; carry /= 1000000000) v[n++] = (uint32_t)(carry % 1000000000);
        left -= by;
    }
    for (int i = n; i--;) {
        uint32_t x = v[i], place = 100000000;
        for (; place; place /= 10) { int d = (int)(x / place % 10); if (len || d) out[len++] = (char)('0' + d); }
    }
    *point = len - zeros;
    while (len > 1 && out[len - 1] == '0') --len;
    return len;
}
/* The number with 64 bits of precision and an error of a few of the last; whether it can be known by that is asked by the callers. */
typedef struct { uint64_t m; int e; } Rough;
static Rough times(Rough a, Rough b) {
    u128 p = product(a.m, b.m); uint64_t hi = hi_of(p);
    if (hi >> 63) return (Rough){hi + (lo_of(p) >> 63), a.e + b.e + 64};
    return (Rough){hi << 1 | lo_of(p) >> 63, a.e + b.e + 63};
}
static Rough normal(uint64_t m, int e) { int by = __builtin_clzll(m); return (Rough){m << by, e - by}; }
static Rough SMALL_CODE times_ten_to(Rough x, int e) {
    static const Rough up[] = {{0x8e1bc9bf04000000ull, -10}, {0x9dc5ada82b70b59eull, 43}, {0xc2781f49ffcfa6d5ull, 149}, {0x93ba47c980e98ce0ull, 362}, {0xaa7eebfb9df9de8eull, 787}},
        down[] = {{0xe69594bec44de15bull, -117}, {0xcfb11ead453994baull, -170}, {0xa87fea27a539e9a5ull, -276}, {0xddd0467c64bce4a1ull, -489}, {0xc0314325637a193aull, -914}};
    int big = e >> 4, one = e & 15;  /* e = 16 * big + one */
    uint64_t five = 1;
    for (int i = 0; i < one; ++i) five *= 5;
    if (one) x = times(x, normal(five, one));
    const Rough *by = big < 0 ? down : up;
    for (unsigned n = (unsigned)(big < 0 ? -big : big), i = 0; n; n >>= 1, ++i) if (n & 1) x = times(x, by[i]);
    return x;
}

static double SMALL_CODE read_number(const char *s, char **stop, int keep, int lowest, int highest) {
    const char *p = s, *first, *after_all = s;
    while (*p == ' ' || (*p >= '\t' && *p <= '\r')) ++p;
    bool minus = *p == '-', any = false, dot = false, more_digits = false;
    if (*p == '-' || *p == '+') ++p;
    if (small(p[0]) == 'i' && small(p[1]) == 'n' && small(p[2]) == 'f') { if (stop) *stop = (char *)p + (strncasecmp(p, "infinity", 8) ? 3 : 8); return minus ? -HUGE_VAL : HUGE_VAL; }
    if (small(p[0]) == 'n' && small(p[1]) == 'a' && small(p[2]) == 'n') { if (stop) *stop = (char *)p + 3; return __builtin_nan(""); }
    uint64_t m = 0; int count = 0, e = 0;
    first = NULL;
    for (;; ++p) {
        if (*p == '.' && !dot) { dot = true; continue; }
        if (*p < '0' || *p > '9') break;
        any = true; after_all = p + 1;
        if (*p != '0' && !first) first = p;
        if (first && count < 19) { m = m * 10 + (uint64_t)(*p - '0'); ++count; e -= dot; }
        else if (first) { more_digits |= *p != '0'; e += !dot; }
        else e -= dot;
    }
    if (dot && any && p[-1] == '.') after_all = p;
    if (stop) *stop = (char *)(any ? after_all : s);
    if (!any) return 0;
    if (small(*p) == 'e') {
        const char *q = p + 1; bool less = *q == '-'; int x = 0;
        if (*q == '-' || *q == '+') ++q;
        if (*q >= '0' && *q <= '9') {
            for (; *q >= '0' && *q <= '9'; ++q) if (x < 100000) x = x * 10 + *q - '0';
            e += less ? -x : x;
            if (stop) *stop = (char *)q;
        }
    }
    if (!m) return minus ? -0.0 : 0.0;
    if (keep == 53 && !more_digits && m >> 53 == 0 && e >= -22 && e <= 22) {  /* both numbers are exact, so one step rounds right */
        double ten = 1; for (int i = 0; i < (e < 0 ? -e : e); ++i) ten *= 10;
        double r = e < 0 ? (double)m / ten : (double)m * ten;
        return minus ? -r : r;
    }
    if (e > 310) { errno = ERANGE; return minus ? -HUGE_VAL : HUGE_VAL; }
    if (e < -365) { errno = ERANGE; return minus ? -0.0 : 0.0; }
    Rough x = times_ten_to(normal(m, 0), e);
    int drop = 64 - keep;
    if (x.e + drop < lowest) drop = lowest - x.e;
    uint64_t r, rest, half;
    if (drop > 64) { r = 0; rest = 0; half = 1; }
    else { r = drop == 64 ? 0 : x.m >> drop; rest = drop == 64 ? x.m : x.m & ((1ull << drop) - 1); half = 1ull << (drop - 1); }
    uint64_t off = rest > half ? rest - half : half - rest;
    if (drop <= 64 && off <= 64) {  /* too near to the middle between two: the digits of the middle itself say on which side it is */
        char digits[ALL_DIGITS]; int point, len = every_digit(2 * r + 1, x.e + drop - 1, digits, &point), i = 0, cmp = 0;
        const char *q = first; int at = e + count;  /* both are 0.ddd * 10^at */
        cmp = at < point ? -1 : at > point;
        for (; !cmp && (q < after_all || i < len); ) {
            if (q < after_all && *q == '.') { ++q; continue; }
            int a = q < after_all ? *q++ : '0', b = i < len ? digits[i] : '0'; ++i;
            cmp = (a > b) - (a < b);
        }
        r += cmp > 0 || (!cmp && r & 1);
    } else r += rest > half;
    int exp = x.e + drop;
    if (r >> keep) { r >>= 1; ++exp; }
    if (r && (64 - __builtin_clzll(r)) + exp > highest) { errno = ERANGE; return minus ? -HUGE_VAL : HUGE_VAL; }
    double v = ldexp((double)r, exp);
    return minus ? -v : v;
}
double strtod(const char *s, char **stop) { return read_number(s, stop, 53, -1074, 1024); }
float strtof(const char *s, char **stop) { return (float)read_number(s, stop, 24, -149, 128); }
long strtol(const char *s, char **stop, int base) {
    const char *p = s; long n = 0; bool minus, any = false;
    (void)base;  /* the runtime reads decimal numbers only */
    while (*p == ' ' || (*p >= '\t' && *p <= '\r')) ++p;
    minus = *p == '-';
    if (*p == '-' || *p == '+') ++p;
    for (; *p >= '0' && *p <= '9'; ++p, any = true) {
        int d = *p - '0';
        if (n < (LONG_MIN + d) / 10) { n = LONG_MIN; errno = ERANGE; } else n = n * 10 - d;
    }
    if (stop) *stop = (char *)(any ? p : s);
    return minus ? n : n == LONG_MIN ? LONG_MAX : -n;
}
int atoi(const char *s) { return (int)strtol(s, NULL, 10); }
long long atoll(const char *s) { bool minus = *s == '-'; long long n = (long long)strtoull(s + minus, NULL, 10); return minus ? -n : n; }
/* Decimal, and with base 0 also 0x. */
unsigned long long strtoull(const char *s, char **stop, int base) {
    const char *p = s; unsigned long long n = 0; bool any = false, hex;
    while (*p == ' ' || (*p >= '\t' && *p <= '\r')) ++p;
    hex = !base && *p == '0' && (p[1] | 32) == 'x';
    if (hex) p += 2;
    for (;; ++p, any = true) {
        unsigned char c = (unsigned char)*p; unsigned d = c - '0' < 10u ? c - '0' : hex && (c | 32) - 'a' < 6u ? (c | 32) - 'a' + 10u : 99;
        if (d == 99) break;
        if (n > (UINT64_MAX - d) / (hex ? 16 : 10)) { n = UINT64_MAX; errno = ERANGE; } else n = n * (hex ? 16 : 10) + d;
    }
    if (stop) *stop = (char *)(any ? p : s);
    return n;
}

/* Where text with a format goes: into a buffer, as much as fits, or to a file. */
typedef struct { char *to; size_t room, len; FILE *f; } Out;
static void put_out(Out *o, const char *s, size_t n) {
    if (o->f) clack_w_fwrite(s, 1, n, o->f);
    else if (o->len < o->room) { size_t fits = o->room - o->len; clack_w_copy(o->to + o->len, s, (word)(n < fits ? n : fits)); }
    o->len += n;
}
static void fill_out(Out *o, char c, int n) { while (n-- > 0) put_out(o, &c, 1); }
typedef struct { bool left, plus, space, form, zeros; int width, most; char kind; } How;
/* sign or prefix, zeros, digits, more zeros; the last for what %e and %f end with */
static void SMALL_CODE lay(Out *o, const How *h, const char *head, int zeros, const char *body, int len) {
    int before = (int)strlen(head), pad = h->width - before - zeros - len;
    if (!h->left && !h->zeros) fill_out(o, ' ', pad);
    put_out(o, head, (size_t)before);
    if (!h->left && h->zeros) fill_out(o, '0', pad);
    fill_out(o, '0', zeros);
    put_out(o, body, (size_t)len);
    if (h->left) fill_out(o, ' ', pad);
}
typedef void (*WriteDouble)(Out *o, const How *h, double v);
static int SMALL_CODE format(Out *o, const char *s, va_list args, WriteDouble write_double) {
    va_list a; va_copy(a, args);
    for (; *s; ++s) {
        size_t plain = strcspn(s, "%");
        put_out(o, s, plain);
        s += plain;
        if (!*s) break;
        How h = {.most = -1};
        for (++s; ; ++s) {
            if (*s == '-') h.left = true; else if (*s == '+') h.plus = true; else if (*s == ' ') h.space = true;
            else if (*s == '#') h.form = true; else if (*s == '0') h.zeros = true; else break;
        }
        if (*s == '*') { h.width = va_arg(a, int); if (h.width < 0) { h.left = true; h.width = -h.width; } ++s; }
        else for (; *s >= '0' && *s <= '9'; ++s) h.width = h.width * 10 + *s - '0';
        if (*s == '.') {
            h.most = 0;
            if (*++s == '*') { h.most = va_arg(a, int); ++s; }
            else for (; *s >= '0' && *s <= '9'; ++s) h.most = h.most * 10 + *s - '0';
        }
        int size = 4;
        for (;; ++s) {
            if (*s == 'l') size = size == 5 ? 8 : 5;       /* long has 32 bits here, long long has 64 */
            else if (*s == 'z' || *s == 't' || *s == 'j') size = 8;
            else if (*s == 'h') size = size == 2 ? 1 : 2;
            else break;
        }
        char c = h.kind = *s, text[72], head[4] = "";
        if (c == '%') { put_out(o, "%", 1); continue; }
        if (c == 'c') { text[0] = (char)va_arg(a, int); h.zeros = false; lay(o, &h, "", 0, text, 1); continue; }
        if (c == 's') {
            const char *t = va_arg(a, const char *);
            if (!t) t = "(null)";
            h.zeros = false;
            lay(o, &h, "", 0, t, (int)clack_w_nlength(t, h.most < 0 ? SIZE_MAX : (size_t)h.most));
            continue;
        }
        bool with_sign = c == 'd' || c == 'i';
        if (with_sign || c == 'u' || c == 'x' || c == 'X' || c == 'o' || c == 'p') {
            uint64_t v = c == 'p' ? (uint64_t)(word)va_arg(a, void *) : size == 8 ? va_arg(a, uint64_t) : with_sign ? (uint64_t)(int64_t)va_arg(a, int) : va_arg(a, unsigned);
            if (size == 2) v = with_sign ? (uint64_t)(int64_t)(int16_t)v : (uint16_t)v;
            if (size == 1) v = with_sign ? (uint64_t)(int64_t)(int8_t)v : (uint8_t)v;
            bool minus = with_sign && (int64_t)v < 0;
            if (minus) v = -v;
            if (with_sign) { if (minus || h.plus || h.space) head[0] = minus ? '-' : h.plus ? '+' : ' '; head[1] = 0; }
            else if ((h.form && v && c != 'o' && c != 'u') || c == 'p') { head[0] = '0'; head[1] = c == 'X' ? 'X' : 'x'; head[2] = 0; }
            unsigned base = c == 'o' ? 8 : with_sign || c == 'u' ? 10 : 16;
            char *end_ = text + sizeof text, *at = end_;
            for (; v; v /= base) *--at = (c == 'X' ? "0123456789ABCDEF" : "0123456789abcdef")[v % base];
            int len = (int)(end_ - at), least = h.most < 0 ? 1 : h.most;
            if (h.form && c == 'o' && least <= len) least = len + 1;
            if (h.most >= 0) h.zeros = false;
            lay(o, &h, head, least > len ? least - len : 0, at, len);
            continue;
        }
        if (!write_double || !strchr("eEfFgG", c)) { clack_w_fputs("clack: a format that the runtime does not have: ", stderr); clack_w_fputc(c, stderr); clack_w_fputc('\n', stderr); abort(); }
        write_double(o, &h, va_arg(a, double));
    }
    va_end(a);
    return o->len > INT_MAX ? -1 : (int)o->len;
}
static void SMALL_CODE with_point(Out *o, const How *how, double v) {
    How h = *how;
    char digits[ALL_DIGITS + 8], tail[8], head[2] = "";
    bool big = h.kind < 'a', minus = signbit(v);
    char kind = h.kind | 32;
    if (minus || h.plus || h.space) head[0] = minus ? '-' : h.plus ? '+' : ' ';
    if (!isfinite(v)) { h.zeros = false; lay(o, &h, head, 0, isnan(v) ? big ? "NAN" : "nan" : big ? "INF" : "inf", 3); return; }
    int most = h.most < 0 ? 6 : h.most, e = 0, point, len;
    uint64_t bits = LOAD(uint64_t, &v) & ~(1ull << 63), m = bits & ((1ull << 52) - 1);
    e = (int)(bits >> 52); if (e) m |= 1ull << 52; else e = 1;
    len = every_digit(m, e - 1075, digits + 1, &point);
    digits[0] = '0';
    char *d = digits + 1;
    if (kind == 'g' && !most) most = 1;
    /* how many digits stay */
    int stay = kind == 'f' ? point + most : kind == 'e' ? most + 1 : most;
    if (stay < len) {
        bool up = false;
        if (stay >= 0) up = d[stay] > '5' || (d[stay] == '5' && (len > stay + 1 || (stay && (d[stay - 1] - '0') & 1)));
        len = stay > 0 ? stay : 0;
        if (up) {
            int i = len;
            while (i && d[i - 1] == '9') --i;
            len = i;
            if (i) ++d[i - 1]; else { d[0] = '1'; len = 1; ++point; }
        }
    }
    if (!m || !len) { d[0] = '0'; len = m ? 0 : 1; if (!m) point = 1; else if (!len) { point = 1; d[0] = '0'; len = 1; } }
    int x = point - 1;
    bool strip = false;
    if (kind == 'g') {
        strip = !h.form;
        if (x < -4 || x >= most) { kind = 'e'; --most; } else { kind = 'f'; most -= x + 1; }
        if (strip) { while (len > 1 && d[len - 1] == '0') --len; int have = kind == 'e' ? len - 1 : len > point ? len - point : 0; if (most > have) most = have; }
    }
    int whole = kind == 'e' ? 1 : point > 0 ? point : 1, after_ = most, tail_len = 0;
    if (kind == 'e') {
        int n = x < 0 ? -x : x;
        tail[tail_len++] = big ? 'E' : 'e'; tail[tail_len++] = x < 0 ? '-' : '+';
        if (n > 99) tail[tail_len++] = (char)('0' + n / 100);
        tail[tail_len++] = (char)('0' + n / 10 % 10); tail[tail_len++] = (char)('0' + n % 10);
    }
    int total = whole + (after_ > 0 || h.form) + after_ + tail_len + (head[0] != 0), pad = h.width - total;
    if (!h.left && !h.zeros) fill_out(o, ' ', pad);
    put_out(o, head, head[0] != 0);
    if (!h.left && h.zeros) fill_out(o, '0', pad);
    int from = kind == 'e' ? 0 : point - whole;  /* the first digit to write; those before the first there is are 0 */
    for (int i = 0; i < whole + after_; ++i) {
        if (i == whole) put_out(o, ".", 1);
        int at = from + i;
        put_out(o, at >= 0 && at < len ? &d[at] : "0", 1);
    }
    if (!after_ && h.form) put_out(o, ".", 1);
    put_out(o, tail, (size_t)tail_len);
    if (h.left) fill_out(o, ' ', pad);
}
static int into(char *to, size_t room, const char *how, va_list args, WriteDouble d) {
    Out o = {.to = to, .room = room ? room - 1 : 0};
    int n = format(&o, how, args, d);
    if (room) to[o.len < room - 1 ? o.len : room - 1] = 0;
    return n;
}
static WriteDouble doubles;
void clack_w_doubles(void) { doubles = with_point; }
int clack_w_vsnprintf(char *to, size_t room, const char *how, va_list args) { return into(to, room, how, args, doubles); }
int clack_w_snprintf(char *to, size_t room, const char *how, ...) { va_list a; va_start(a, how); int n = into(to, room, how, a, NULL); va_end(a); return n; }
int clack_w_snprintf_double(char *to, size_t room, const char *how, ...) { va_list a; va_start(a, how); int n = into(to, room, how, a, with_point); va_end(a); return n; }
int clack_w_vfprintf(FILE *f, const char *how, va_list args) { Out o = {.f = f}; return format(&o, how, args, doubles); }
int clack_w_fprintf(FILE *f, const char *how, ...) { va_list a; va_start(a, how); int n = clack_w_vfprintf(f, how, a); va_end(a); return n; }

/* ---- files as the C library has them ---- */
static char out_room[1024], err_room[256];
FILE clack_w_in = {.fd = 0}, clack_w_out = {.fd = 1, .writes = true, .data = out_room, .room = sizeof out_room}, clack_w_err = {.fd = 2, .writes = true, .data = err_room, .room = sizeof err_room};
#ifdef CLACK_WASI
static bool all_written(int fd, const char *s, word n) {
    while (n) { ssize_t w = write(fd, s, n); if (w <= 0) return false; s += w; n -= (word)w; }
    return true;
}
int fflush(FILE *f) {
    if (!f) return fflush(stdout) | fflush(stderr);
    if (!f->writes || !f->to) return 0;
    word n = f->to; f->to = 0;
    if (all_written(f->fd, f->data, n)) return 0;
    f->failed = true;
    return EOF;
}
static bool by_lines;  /* what a person sees comes line by line; into a file or a pipe it goes in one piece */
static bool looked;
size_t clack_w_fwrite(const void *from, size_t size, size_t n, FILE *f) {
    const char *s = from; word all = (word)(size * n);
    if (!all) return 0;
    if (!f->room) { f->room = 8192; f->data = clack_w_malloc(f->room); f->mine = true; if (!f->data) { f->room = 0; f->failed = true; return 0; } }
    if (f == stdout && !looked) { looked = true; by_lines = isatty(1); }
    if (all >= f->room - f->to) {
        if (fflush(f)) return 0;
        if (all >= f->room) { if (all_written(f->fd, s, all)) return n; f->failed = true; return 0; }
    }
    clack_w_copy(f->data + f->to, s, all);
    f->to += all;
    if ((f == stderr || (f == stdout && by_lines)) && clack_w_find(s, '\n', all) && fflush(f)) return 0;
    return n;
}
static bool refill(FILE *f) {
    if (f->ended) return false;
    if (!f->room) { f->room = 8192; f->data = clack_w_malloc(f->room); f->mine = true; if (!f->data) { f->room = 0; f->failed = true; return false; } }
    if (f == stdin) fflush(stdout);
    ssize_t n = read(f->fd, f->data, f->room);
    f->at = 0; f->to = n > 0 ? (word)n : 0;
    if (n < 0) f->failed = true; else if (!n) f->ended = true;
    return n > 0;
}
size_t clack_w_fread(void *to, size_t size, size_t n, FILE *f) {
    word all = (word)(size * n), got = 0;
    while (got < all) {
        word there = f->to - f->at, want = all - got;
        if (!there && want >= 8192) {  /* straight to where it is wanted */
            if (f->ended) break;
            ssize_t r = read(f->fd, (char *)to + got, want);
            if (r <= 0) { if (r < 0) f->failed = true; else f->ended = true; break; }
            got += (word)r;
            continue;
        }
        if (!there) { if (!refill(f)) break; continue; }
        if (there > want) there = want;
        clack_w_copy((char *)to + got, f->data + f->at, there);
        f->at += there; got += there;
    }
    return size ? got / (word)size : 0;
}
int clack_w_fgetc(FILE *f) { return f->at < f->to || refill(f) ? (uint8_t)f->data[f->at++] : EOF; }
static FILE *file_of(int fd, bool writes) {
    FILE *f = clack_w_calloc(1, sizeof *f);
    if (!f) return NULL;
    f->fd = fd; f->writes = writes;
    return f;
}
FILE *fdopen(int fd, const char *how) { return file_of(fd, *how != 'r'); }
FILE *fopen(const char *path, const char *how) {
    int fd = open(path, *how == 'r' ? O_RDONLY : O_WRONLY | O_CREAT | (*how == 'a' ? O_APPEND : O_TRUNC), 0666);
    return fd < 0 ? NULL : file_of(fd, *how != 'r');
}
int fclose(FILE *f) {
    int bad = fflush(f) | (f->failed ? EOF : 0) | close(f->fd);
    if (f->mine) clack_w_free(f->data);
    if (f != stdin && f != stdout && f != stderr) clack_w_free(f);
    return bad ? EOF : 0;
}
#else
/* Without a system the last thing that was said is kept, for the host to ask for after a trap: `clack_message` gives its address. */
static char said[512];
static word said_len;
int fflush(FILE *f) { (void)f; return 0; }
size_t clack_w_fwrite(const void *from, size_t size, size_t n, FILE *f) {
    word all = (word)(size * n), fits = sizeof said - 1 - said_len;
    if (f != stderr) return n;
    if (all < fits) fits = all;
    clack_w_copy(said + said_len, from, fits);
    said_len += fits;
    return n;
}
__attribute__((export_name("clack_message"))) const char *clack_w_message(void) { said[said_len] = 0; said_len = 0; return said; }
size_t clack_w_fread(void *to, size_t size, size_t n, FILE *f) { (void)to; (void)size; (void)n; f->ended = true; return 0; }
int clack_w_fgetc(FILE *f) { f->ended = true; return EOF; }
FILE *fdopen(int fd, const char *how) { (void)fd; (void)how; errno = ENOSYS; return NULL; }
FILE *fopen(const char *path, const char *how) { (void)path; return fdopen(-1, how); }
int fclose(FILE *f) { (void)f; return EOF; }
#endif
int clack_w_fputs(const char *s, FILE *f) { word n = (word)strlen(s); return clack_w_fwrite(s, 1, n, f) == n ? 0 : EOF; }
int clack_w_fputc(int c, FILE *f) { char one = (char)c; return clack_w_fwrite(&one, 1, 1, f) ? (uint8_t)one : EOF; }
int feof(FILE *f) { return f->ended && f->at == f->to; }
int ferror(FILE *f) { return f->failed; }
void clearerr(FILE *f) { f->failed = f->ended = false; }
int fileno(FILE *f) { return f->fd; }

/* ---- the end ---- */
static void (*at_exit[32])(void);
static int at_exits;
int atexit(void (*f)(void)) { if (at_exits == 32) return -1; at_exit[at_exits++] = f; return 0; }
void abort(void) { fflush(NULL); __builtin_trap(); }
void clack_w_panicked(const char *message) {
    clack_w_fputs("fatal: a task panicked, and in WebAssembly that ends the program: ", stderr); clack_w_fputs(message, stderr); clack_w_fputc('\n', stderr);
    abort();
}

/* ---- threads: one after another, see clack_wasm.h ---- */
typedef struct Thread { struct Thread *next; void *(*run)(void *); void *of, *result; pthread_t id; bool over, runs, detached; } Thread;
static Thread *threads;  /* all that nobody has joined, the oldest first */
_Thread_local void *clack_w_values[8];
static __attribute__((used, section("clack_own"))) volatile char clack_w_own_anchor;
static void (*value_ends[8])(void *);
static int keys;
int clack_w_self = 1;
extern char __start_clack_own[], __stop_clack_own[];
int pthread_key_create(pthread_key_t *k, void (*end)(void *)) { if (keys == 8) return EAGAIN; value_ends[keys] = end; *k = keys++; return 0; }
int pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*f)(void *), void *of) {
    static int last = 1;
    Thread *n = clack_w_calloc(1, sizeof *n), **at = &threads;
    if (!n) return EAGAIN;
    n->run = f; n->of = of; n->id = *t = ++last; n->detached = a && *a;
    while (*at) at = &(*at)->next;
    *at = n;
    return 0;
}
static void forget(Thread *t) { Thread **at = &threads; while (*at != t) at = &(*at)->next; *at = t->next; clack_w_free(t); }
static void run_thread(Thread *t) {
    (void)clack_w_own_anchor;
    word n = (word)(__stop_clack_own - __start_clack_own); int me = clack_w_self;
    char *kept = clack_w_malloc(n);
    if (!kept) { clack_w_fputs("fatal: out of memory\n", stderr); abort(); }
    clack_w_copy(kept, __start_clack_own, n); clack_w_fill(__start_clack_own, 0, n);
    clack_w_self = t->id; t->runs = true;
    t->result = t->run(t->of);
    for (int i = 0; i < keys; ++i) { void *v = clack_w_values[i]; clack_w_values[i] = NULL; if (v && value_ends[i]) value_ends[i](v); }
    clack_w_copy(__start_clack_own, kept, n); clack_w_free(kept);
    clack_w_self = me; t->over = true;
    if (t->detached) forget(t);
}
bool clack_w_others(void) { for (Thread *t = threads; t; t = t->next) if (!t->runs) { run_thread(t); return true; } return false; }
ClackWasmUntil *clack_w_limits;
void clack_w_side_by_side(void) {
    clack_w_fputs("fatal: two threads of this program sleep or wait side by side, and here one has to go on before the other is over. A WebAssembly module has "
                  "one thread, and runs the others one after another; run this natively\n", stderr);
    abort();
}
void clack_w_in_time(int64_t until) { for (ClackWasmUntil *l = clack_w_limits; l; l = l->up) if (l->until < until) clack_w_side_by_side(); }
bool clack_w_queued(void) { for (Thread *t = threads; t; t = t->next) if (!t->runs) return true; return false; }
void clack_w_wait(void) {
    if (clack_w_others()) return;
    clack_w_fputs("fatal: this waits for another thread that cannot go on: a WebAssembly module has one thread, and runs the others one after another\n", stderr);
    abort();
}
int pthread_join(pthread_t id, void **r) {
    for (Thread *t = threads; t; t = t->next) if (t->id == id) {
        if (!t->runs) run_thread(t);
        while (!t->over) clack_w_wait();
        if (r) *r = t->result;
        forget(t);
        return 0;
    }
    return ESRCH;
}
int pthread_detach(pthread_t id) { for (Thread *t = threads; t; t = t->next) if (t->id == id) { if (t->over) forget(t); else t->detached = true; return 0; } return ESRCH; }

/* ---- the system ---- */
static const struct { uint8_t code; const char *text; } errors[] = {
    {E2BIG, "Argument list too long"}, {EACCES, "Permission denied"}, {EAGAIN, "Resource temporarily unavailable"}, {EBADF, "Bad file descriptor"}, {EBUSY, "Resource busy"},
    {EDEADLK, "Resource deadlock avoided"}, {EDOM, "Numerical argument out of domain"}, {EDQUOT, "Disc quota exceeded"}, {EEXIST, "File exists"}, {EFAULT, "Bad address"}, {EFBIG, "File too large"},
    {EILSEQ, "Illegal byte sequence"}, {EINTR, "Interrupted system call"}, {EINVAL, "Invalid argument"}, {EIO, "Input/output error"}, {EISDIR, "Is a directory"}, {ELOOP, "Too many levels of symbolic links"},
    {EMFILE, "Too many open files"}, {EMLINK, "Too many links"}, {ENAMETOOLONG, "File name too long"}, {ENFILE, "Too many open files in system"}, {ENODEV, "Operation not supported by device"},
    {ENOENT, "No such file or directory"}, {ENOMEM, "Cannot allocate memory"}, {ENOSPC, "No space left on device"}, {ENOSYS, "Function not implemented"}, {ENOTDIR, "Not a directory"},
    {ENOTEMPTY, "Directory not empty"}, {ENOTSUP, "Operation not supported"}, {ENOTTY, "Inappropriate ioctl for device"}, {ENXIO, "Device not configured"}, {EOVERFLOW, "Value too large to be stored in data type"},
    {EPERM, "Operation not permitted"}, {EPIPE, "Broken pipe"}, {ERANGE, "Result too large"}, {EROFS, "Read-only file system"}, {ESPIPE, "Illegal seek"}, {ETIMEDOUT, "Operation timed out"},
    {EXDEV, "Cross-device link"}, {ENOTCAPABLE, "The host does not let this module do that"},
};
char *strerror(int e) {
    static char other[32];
    for (word i = 0; i < sizeof errors / sizeof *errors; ++i) if (errors[i].code == e) return (char *)errors[i].text;
    snprintf(other, sizeof other, "Unknown error: %d", e);
    return other;
}
int strerror_r(int e, char *to, size_t n) { snprintf(to, n, "%s", strerror(e)); return 0; }

#ifdef CLACK_WASI
#define WASI(ret, name, ...) __attribute__((import_module("wasi_snapshot_preview1"), import_name(#name))) ret wasi_##name(__VA_ARGS__);
typedef struct { const void *data; word len; } Piece;
typedef struct { uint8_t type; uint16_t flags; uint64_t rights, passed_on; } FdStat;
typedef struct { uint64_t dev, ino; uint8_t type; uint64_t links, size, used, changed, status; } FileStat;
typedef struct { uint8_t kind; word len; } Given;
typedef struct { uint64_t cookie, ino; uint32_t len; uint8_t type; } Entry;
WASI(int, args_sizes_get, word *n, word *bytes) WASI(int, args_get, char **v, char *bytes)
WASI(int, environ_sizes_get, word *n, word *bytes) WASI(int, environ_get, char **v, char *bytes)
WASI(int, clock_time_get, int which, uint64_t exact, uint64_t *t) WASI(int, random_get, void *to, word n)
WASI(int, fd_close, int fd) WASI(int, fd_datasync, int fd) WASI(int, fd_sync, int fd) WASI(int, fd_fdstat_get, int fd, FdStat *st) WASI(int, fd_fdstat_set_flags, int fd, int flags)
WASI(int, fd_filestat_get, int fd, FileStat *st) WASI(int, fd_filestat_set_size, int fd, uint64_t n) WASI(int, fd_filestat_set_times, int fd, uint64_t used, uint64_t changed, int which)
WASI(int, fd_pread, int fd, const Piece *p, word n, uint64_t at, word *got) WASI(int, fd_pwrite, int fd, const Piece *p, word n, uint64_t at, word *got)
WASI(int, fd_read, int fd, const Piece *p, word n, word *got) WASI(int, fd_write, int fd, const Piece *p, word n, word *got)
WASI(int, fd_prestat_get, int fd, Given *g) WASI(int, fd_prestat_dir_name, int fd, char *to, word n)
WASI(int, fd_readdir, int fd, void *to, word n, uint64_t cookie, word *got) WASI(int, fd_seek, int fd, int64_t by, int from, uint64_t *at)
WASI(int, path_create_directory, int fd, const char *p, word n) WASI(int, path_filestat_get, int fd, int how, const char *p, word n, FileStat *st)
WASI(int, path_link, int a, int how, const char *p, word n, int b, const char *q, word m) WASI(int, path_open, int fd, int how, const char *p, word n, int flags, uint64_t rights, uint64_t passed_on, int fdflags, int *out)
WASI(int, path_readlink, int fd, const char *p, word n, char *to, word m, word *got) WASI(int, path_remove_directory, int fd, const char *p, word n)
WASI(int, path_rename, int a, const char *p, word n, int b, const char *q, word m) WASI(int, path_symlink, const char *to, word m, int fd, const char *p, word n)
WASI(int, path_unlink_file, int fd, const char *p, word n) WASI(int, poll_oneoff, const void *in, void *out, word n, word *got) WASI(int, sched_yield, void)
WASI(_Noreturn void, proc_exit, int code)
static int done(int e) { if (!e) return 0; errno = e; return -1; }

void _exit(int code) { wasi_proc_exit(code); }
void exit(int code) { while (at_exits) at_exit[--at_exits](); fflush(NULL); wasi_proc_exit(code); }

int64_t clack_w_ahead;
int clock_gettime(clockid_t which, struct timespec *t) {
    uint64_t ns; int e = wasi_clock_time_get(which, 1, &ns);
    if (e) return done(e);
    if (which == CLOCK_MONOTONIC) ns += (uint64_t)clack_w_ahead;
    t->tv_sec = (time_t)(ns / 1000000000); t->tv_nsec = (long)(ns % 1000000000);
    return 0;
}
time_t time(time_t *t) { struct timespec now = {0, 0}; clock_gettime(CLOCK_REALTIME, &now); if (t) *t = now.tv_sec; return now.tv_sec; }
/* What poll_oneoff takes: the clock, or a file that can be read or written. */
typedef struct { uint64_t user; uint8_t tag; union { struct { uint32_t id; uint64_t until, exact; uint16_t absolute; } clock; int fd; } of; } Wish;
typedef struct { uint64_t user; uint16_t error; uint8_t tag; uint64_t bytes; uint16_t flags; } Event;
static int sleep_ns(uint64_t ns) {
    Wish w = {.tag = 0, .of.clock = {CLOCK_MONOTONIC, ns, 1, 0}}; Event ev; word got;
    return done(wasi_poll_oneoff(&w, &ev, 1, &got));
}
static int64_t mono_ns(void) { struct timespec now = {0, 0}; clock_gettime(CLOCK_MONOTONIC, &now); return now.tv_sec * 1000000000 + now.tv_nsec; }
int nanosleep(const struct timespec *t, struct timespec *left) {
    int64_t ns = t->tv_sec > INT64_MAX / 2000000000 ? INT64_MAX / 2 : t->tv_sec * 1000000000 + t->tv_nsec;
    if (left) *left = (struct timespec){0, 0};  /* often the same place as `t` */
    if (!threads) return sleep_ns((uint64_t)ns);
    int64_t until = mono_ns() + ns;
    ClackWasmUntil mine = {until + 5000000, clack_w_limits};
    clack_w_limits = &mine;
    while (clack_w_others()) { }
    clack_w_limits = mine.up;
    clack_w_in_time(until);
    ns = until - mono_ns();
    return ns > 0 ? sleep_ns((uint64_t)ns) : 0;
}
int clack_w_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *until) {
    struct timespec now; (void)c;
    pthread_mutex_unlock(m);
    if (clack_w_others()) return pthread_mutex_lock(m);
    clock_gettime(CLOCK_REALTIME, &now);
    int64_t ns = (until->tv_sec - now.tv_sec) * 1000000000 + (until->tv_nsec - now.tv_nsec);
    if (ns > 0) sleep_ns((uint64_t)ns);
    pthread_mutex_lock(m);
    return ETIMEDOUT;
}
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *until) {
    struct timespec now;
    if (!threads) return clack_w_timedwait(c, m, until);
    clock_gettime(CLOCK_REALTIME, &now);
    ClackWasmUntil mine = {mono_ns() + (until->tv_sec - now.tv_sec) * 1000000000 + (until->tv_nsec - now.tv_nsec), clack_w_limits};
    if (!clack_w_queued()) clack_w_in_time(mine.until);
    clack_w_limits = &mine;
    int r = clack_w_timedwait(c, m, until);
    clack_w_limits = mine.up;
    return r;
}
int poll(struct pollfd *p, size_t n, int ms) {
    Wish w[9]; Event ev[9]; word many = 0, got = 0; int found = 0;
    for (size_t i = 0; i < n && many < 8; ++i) { p[i].revents = 0; if (p[i].fd >= 0) w[many++] = (Wish){.user = i, .tag = p[i].events & POLLOUT ? 2 : 1, .of.fd = p[i].fd}; }
    if (ms >= 0) w[many++] = (Wish){.user = 99, .tag = 0, .of.clock = {CLOCK_MONOTONIC, (uint64_t)ms * 1000000, 1, 0}};
    if (!many) { clack_w_wait(); errno = EINTR; return -1; }
    int e = wasi_poll_oneoff(w, ev, many, &got);
    if (e) return done(e);
    for (word i = 0; i < got; ++i) if (ev[i].user != 99) { p[ev[i].user].revents |= ev[i].error ? POLLERR : p[ev[i].user].events; ++found; }
    return found;
}
int sched_yield(void) { return clack_w_others() ? 0 : done(wasi_sched_yield()); }
ssize_t getrandom(void *to, size_t n, unsigned how) { (void)how; return done(wasi_random_get(to, (word)n)) ? -1 : (ssize_t)n; }

ssize_t read(int fd, void *to, size_t n) { Piece p = {to, (word)(n > INT_MAX ? INT_MAX : n)}; word got; return done(wasi_fd_read(fd, &p, 1, &got)) ? -1 : (ssize_t)got; }
/* The process of one test: what it says on its error stream goes into a file, to be told from what it prints. */
void clack_w_test_begins(const char *id) {
    const char *dir = getenv("CLACK_TEST_RUNS"); char path[PATH_MAX];
    if (!dir || snprintf(path, sizeof path, "%s/%s.err", dir, id) >= (int)sizeof path) return;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) clack_w_err.fd = fd;
}
ssize_t write(int fd, const void *from, size_t n) { if (fd == 2) fd = clack_w_err.fd; Piece p = {from, (word)(n > INT_MAX ? INT_MAX : n)}; word got; return done(wasi_fd_write(fd, &p, 1, &got)) ? -1 : (ssize_t)got; }
ssize_t pread(int fd, void *to, size_t n, off_t at) { Piece p = {to, (word)(n > INT_MAX ? INT_MAX : n)}; word got; return done(wasi_fd_pread(fd, &p, 1, (uint64_t)at, &got)) ? -1 : (ssize_t)got; }
ssize_t pwrite(int fd, const void *from, size_t n, off_t at) { Piece p = {from, (word)(n > INT_MAX ? INT_MAX : n)}; word got; return done(wasi_fd_pwrite(fd, &p, 1, (uint64_t)at, &got)) ? -1 : (ssize_t)got; }
off_t lseek(int fd, off_t by, int from) { uint64_t at; return done(wasi_fd_seek(fd, by, from, &at)) ? -1 : (off_t)at; }
int close(int fd) { return done(wasi_fd_close(fd)); }
int fsync(int fd) { return done(wasi_fd_sync(fd)); }
int fdatasync(int fd) { return done(wasi_fd_datasync(fd)); }
int ftruncate(int fd, off_t n) { return done(wasi_fd_filestat_set_size(fd, (uint64_t)n)); }
int isatty(int fd) {
    FdStat st; int e = wasi_fd_fdstat_get(fd, &st);
    if (e) return done(e) + 1;
    if (st.type == 2 && !(st.rights & (1ull << 2 | 1ull << 5))) return 1;  /* a character device that cannot seek */
    errno = ENOTTY;
    return 0;
}
int fcntl(int fd, int what, ...) {
    if (what == F_GETFL) { FdStat st; int e = wasi_fd_fdstat_get(fd, &st); return e ? done(e) : (st.flags & 1 ? O_APPEND : 0) | (st.flags & 4 ? O_NONBLOCK : 0); }
    if (what == F_GETFD || what == F_SETFD) return 0;
    errno = ENOSYS;
    return -1;
}

/* ---- paths ----
 * The host gives some folders and the names they go by. A path belongs to the one whose name it begins with, the longest there is; "." and "/"
 * are where the program starts. What stands behind that name is for the host, who never lets it lead out of the folder. */
static struct { char *name; int fd; } *given;
static int givens = -1;
static char here[PATH_MAX];  /* the current folder, without the "/" in front */
static const char *bare(const char *p) {
    for (;;) { if (*p == '/') ++p; else if (p[0] == '.' && (p[1] == '/' || !p[1])) p += p[1] ? 2 : 1; else return p; }
}
static void ask_for_folders(void) {
    int n = 0; Given g; bool all = false;
    while (!wasi_fd_prestat_get(3 + n, &g)) ++n;
    given = clack_w_calloc((size_t)n + 1, sizeof *given);
    givens = given ? n : 0;
    for (int i = 0; i < givens; ++i) {
        given[i].fd = 3 + i;
        if (wasi_fd_prestat_get(3 + i, &g) || !(given[i].name = clack_w_calloc(1, (size_t)g.len + 1)) || wasi_fd_prestat_dir_name(3 + i, given[i].name, g.len)) given[i].fd = -1;
        else { word len = (word)strlen(given[i].name); while (len && given[i].name[len - 1] == '/') given[i].name[--len] = 0; if (g.len && !len) all = true; }
    }
    /* With the whole tree of the host, the program is where it was started, as everywhere. */
    const char *pwd = all && !*here ? getenv("PWD") : NULL;
    if (pwd && *pwd == '/' && strlen(pwd) < sizeof here && chdir(pwd)) *here = 0;
}
static int owner(const char *full, const char **rest) {
    word best = 0; int fd = -1;
    for (int i = 0; i < givens; ++i) {
        if (given[i].fd < 0) continue;
        const char *name = bare(given[i].name); word n = (word)strlen(name);
        if (strncmp(full, name, n) || (n && full[n] && full[n] != '/') || (fd >= 0 && n < best)) continue;
        best = n; fd = given[i].fd; *rest = full + n + (n && full[n] == '/');
    }
    return fd;
}
/* "a/../b" is "b", and there is nothing above the first folder. */
static void without_dots(char *p) {
    char *to = p, *from = p;
    while (*from) {
        char *next = from; while (*next && *next != '/') ++next;
        word n = (word)(next - from);
        if (n == 2 && from[0] == '.' && from[1] == '.') { while (to > p && to[-1] == '/') --to; while (to > p && to[-1] != '/') --to; }
        else if (n && !(n == 1 && *from == '.')) { __builtin_memmove(to, from, n); to += n; if (*next) *to++ = '/'; }
        from = *next ? next + 1 : next;
    }
    if (to > p && to[-1] == '/') --to;
    *to = 0;
}
typedef struct { int fd; const char *path; word len; char room[PATH_MAX]; } Place;
static bool find_place(int dir, const char *path, Place *at) {
    if (!*path) { errno = ENOENT; return false; }
    if (dir != AT_FDCWD && *path != '/') { at->fd = dir; at->path = path; at->len = (word)strlen(path); return true; }
    if (givens < 0) ask_for_folders();
    const char *own = bare(path);
    word n = *path == '/' ? 0 : (word)strlen(here), m = (word)strlen(own);
    if (n + m + 2 > PATH_MAX) { errno = ENAMETOOLONG; return false; }
    __builtin_memcpy(at->room, here, n);
    if (n) at->room[n++] = '/';
    __builtin_memcpy(at->room + n, own, m + 1);
    at->fd = owner(at->room, &at->path);
    if (at->fd < 0 || !strncmp(at->path, "..", 2)) { without_dots(at->room); at->fd = owner(at->room, &at->path); }
    if (at->fd < 0) { errno = givens ? ENOENT : ENOTCAPABLE; return false; }
    if (!*at->path) at->path = ".";
    at->len = (word)strlen(at->path);
    return true;
}
#define AT(place, dir, path) Place place; if (!find_place(dir, path, &place)) return -1
static int open_at(int dir, const char *path, int flags) {
    int how = flags & O_ACCMODE, fd, out = 0;
    uint64_t rights = 0;
    AT(p, dir, path);
    if (how != O_WRONLY) rights |= 1ull << 1 | 1ull << 14;                               /* read, list */
    if (how != O_RDONLY) rights |= 1ull << 0 | 1ull << 6 | 1ull << 8 | 1ull << 22;       /* write, allocate, set the size */
    rights |= 1ull << 2 | 1ull << 3 | 1ull << 4 | 1ull << 5 | 1ull << 21 | 1ull << 23 | 1ull << 27;
    if (flags & O_CREAT) out |= 1;
    if (flags & O_DIRECTORY) { out |= 2; rights |= 1ull << 9 | 1ull << 10 | 1ull << 13 | 1ull << 15 | 1ull << 18 | 1ull << 19 | 1ull << 20 | 1ull << 25 | 1ull << 26; }
    if (flags & O_EXCL) out |= 4;
    if (flags & O_TRUNC) out |= 8;
    FdStat st;
    if (!wasi_fd_fdstat_get(p.fd, &st)) rights &= st.passed_on;
    int e = wasi_path_open(p.fd, !(flags & O_NOFOLLOW), p.path, p.len, out, rights, flags & O_DIRECTORY ? st.passed_on : rights, (flags & O_APPEND ? 1 : 0) | (flags & O_NONBLOCK ? 4 : 0), &fd);
    return e ? done(e) : fd;
}
int open(const char *path, int flags, ...) { return open_at(AT_FDCWD, path, flags); }
int openat(int dir, const char *path, int flags, ...) { return open_at(dir, path, flags); }
static int stat_of(const FileStat *f, struct stat *st) {
    static const mode_t kinds[] = {0, S_IFBLK, S_IFCHR, S_IFDIR, S_IFREG, S_IFSOCK, S_IFSOCK, S_IFLNK};
#define NS(t) {(time_t)((t) / 1000000000), (long)((t) % 1000000000)}
    *st = (struct stat){.st_dev = f->dev, .st_ino = f->ino, .st_nlink = f->links, .st_size = (off_t)f->size, .st_blocks = (blkcnt_t)((f->size + 511) / 512), .st_blksize = 4096,
        .st_mode = (f->type < 8 ? kinds[f->type] : 0) | (f->type == 3 ? 0755 : 0644), .st_atim = NS(f->used), .st_mtim = NS(f->changed), .st_ctim = NS(f->status)};
    return 0;
}
int fstat(int fd, struct stat *st) { FileStat f; int e = wasi_fd_filestat_get(fd, &f); return e ? done(e) : stat_of(&f, st); }
int fstatat(int dir, const char *path, struct stat *st, int how) { AT(p, dir, path); FileStat f; int e = wasi_path_filestat_get(p.fd, !(how & AT_SYMLINK_NOFOLLOW), p.path, p.len, &f); return e ? done(e) : stat_of(&f, st); }
int stat(const char *path, struct stat *st) { return fstatat(AT_FDCWD, path, st, 0); }
int lstat(const char *path, struct stat *st) { return fstatat(AT_FDCWD, path, st, AT_SYMLINK_NOFOLLOW); }
int futimens(int fd, const struct timespec t[2]) {
    int which = (t[0].tv_nsec == UTIME_OMIT ? 0 : 1) | (t[1].tv_nsec == UTIME_OMIT ? 0 : 4);
    return done(wasi_fd_filestat_set_times(fd, (uint64_t)t[0].tv_sec * 1000000000 + (uint64_t)t[0].tv_nsec, (uint64_t)t[1].tv_sec * 1000000000 + (uint64_t)t[1].tv_nsec, which));
}
int mkdir(const char *path, mode_t mode) { (void)mode; AT(p, AT_FDCWD, path); return done(wasi_path_create_directory(p.fd, p.path, p.len)); }
int unlinkat(int dir, const char *path, int how) { AT(p, dir, path); return done(how & AT_REMOVEDIR ? wasi_path_remove_directory(p.fd, p.path, p.len) : wasi_path_unlink_file(p.fd, p.path, p.len)); }
int rmdir(const char *path) { return unlinkat(AT_FDCWD, path, AT_REMOVEDIR); }
int unlink(const char *path) { return unlinkat(AT_FDCWD, path, 0); }
int rename(const char *from, const char *to) { AT(a, AT_FDCWD, from); AT(b, AT_FDCWD, to); return done(wasi_path_rename(a.fd, a.path, a.len, b.fd, b.path, b.len)); }
int linkat(int x, const char *from, int y, const char *to, int how) { AT(a, x, from); AT(b, y, to); return done(wasi_path_link(a.fd, how != 0, a.path, a.len, b.fd, b.path, b.len)); }
int symlink(const char *to, const char *path) { AT(p, AT_FDCWD, path); return done(wasi_path_symlink(to, (word)strlen(to), p.fd, p.path, p.len)); }
ssize_t readlink(const char *path, char *to, size_t n) { AT(p, AT_FDCWD, path); word got; int e = wasi_path_readlink(p.fd, p.path, p.len, to, (word)n, &got); return e ? done(e) : (ssize_t)got; }
int chdir(const char *path) {
    struct stat st; AT(p, AT_FDCWD, path);
    if (stat(path, &st)) return -1;
    if (!S_ISDIR(st.st_mode)) { errno = ENOTDIR; return -1; }
    without_dots(p.room);
    __builtin_memcpy(here, p.room, (word)strlen(p.room) + 1);
    return 0;
}
char *getcwd(char *to, size_t n) {
    word len = (word)strlen(here) + 2;
    if (!to && !(to = clack_w_malloc(n = len))) return NULL;
    if (n < len) { errno = ERANGE; return NULL; }
    to[0] = '/';
    __builtin_memcpy(to + 1, here, len - 1);
    return to;
}
/* Links on the way are followed one after another, up to 40 of them. */
char *realpath(const char *path, char *to) {
    char at[PATH_MAX], link[PATH_MAX]; struct stat st;
    if (stat(path, &st)) return NULL;
    char *cwd = *path == '/' ? NULL : getcwd(NULL, 0);
    snprintf(at, sizeof at, "%s/%s", cwd ? cwd : "", path);
    clack_w_free(cwd);
    for (int links = 0; ; ) {
        word i = 0; bool again = false;
        while (at[i] == '/') __builtin_memmove(at, at + 1, (word)strlen(at));
        for (;;) {
            while (at[i] && at[i] != '/') ++i;
            char kept = at[i], full[PATH_MAX]; at[i] = 0;
            snprintf(full, sizeof full, "/%s", at);
            ssize_t n = at[0] ? readlink(full, link, sizeof link - 1) : -1;
            at[i] = kept;
            if (n > 0) {
                if (++links > 40) { errno = ELOOP; return NULL; }
                link[n] = 0;
                word from = i; while (from && at[from - 1] != '/') --from;
                snprintf(full, sizeof full, "%.*s%s%s", *link == '/' ? 0 : (int)from, at, link, at + i);
                __builtin_memcpy(at, full, sizeof at);
                again = true;
                break;
            }
            if (!at[i]) break;
            ++i;
        }
        if (!again) break;
    }
    without_dots(at);
    word len = (word)strlen(at);
    if (!to && !(to = clack_w_malloc(len + 2))) return NULL;
    to[0] = '/';
    __builtin_memcpy(to + 1, at, len + 1);
    return to;
}
int mkostemp(char *path, int flags) {
    word n = (word)strlen(path);
    if (n < 6) { errno = EINVAL; return -1; }
    for (int tries = 0; tries < 100; ++tries) {
        uint64_t r = 0;
        if (getrandom(&r, sizeof r, 0) < 0) return -1;
        for (word i = n - 6; i < n; ++i, r /= 36) path[i] = "abcdefghijklmnopqrstuvwxyz0123456789"[r % 36];
        int fd = open_at(AT_FDCWD, path, O_RDWR | O_CREAT | O_EXCL | flags);
        if (fd >= 0 || errno != EEXIST) return fd;
    }
    return -1;
}
struct ClackDir { int fd; uint64_t cookie; word at, to; bool ended; struct dirent now; char room[4096]; };
DIR *fdopendir(int fd) { DIR *d = clack_w_malloc(sizeof *d); if (d) { d->fd = fd; d->cookie = 0; d->at = d->to = 0; d->ended = false; } return d; }
DIR *opendir(const char *path) { int fd = open_at(AT_FDCWD, path, O_RDONLY | O_DIRECTORY); DIR *d = fd < 0 ? NULL : fdopendir(fd); if (!d && fd >= 0) close(fd); return d; }
struct dirent *readdir(DIR *d) {
    static const uint8_t kinds[] = {DT_UNKNOWN, DT_BLK, DT_CHR, DT_DIR, DT_REG, DT_SOCK, DT_SOCK, DT_LNK};
    for (;;) {
        Entry e; word left = d->to - d->at;
        if (left >= 24) __builtin_memcpy(&e, d->room + d->at, sizeof e);
        if (left < 24 || left < 24 + e.len) {  /* one that did not fit whole is asked for again */
            if (d->ended) return NULL;
            int bad = wasi_fd_readdir(d->fd, d->room, sizeof d->room, d->cookie, &d->to);
            if (bad) { errno = bad; return NULL; }
            d->at = 0; d->ended = d->to < sizeof d->room;
            if (!d->to) return NULL;
            continue;
        }
        d->cookie = e.cookie;
        const char *name = d->room + d->at + 24;
        d->at += 24 + e.len;
        if (e.len > 255) continue;
        d->now.d_ino = e.ino; d->now.d_type = e.type < 8 ? kinds[e.type] : DT_UNKNOWN;
        __builtin_memcpy(d->now.d_name, name, e.len); d->now.d_name[e.len] = 0;
        return &d->now;
    }
}
void rewinddir(DIR *d) { d->cookie = 0; d->at = d->to = 0; d->ended = false; }
int closedir(DIR *d) { int r = close(d->fd); clack_w_free(d); return r; }

/* ---- the environment, and the start ---- */
char **environ;
static bool asked_environ;
static word environs;
static void ask_for_environ(void) {
    word n, bytes; char *text;
    if (asked_environ) return;
    asked_environ = true;
    if (wasi_environ_sizes_get(&n, &bytes) || !(environ = clack_w_calloc((size_t)n + 1, sizeof *environ)) || !(text = clack_w_malloc((size_t)bytes + 1)) || (n && wasi_environ_get(environ, text))) n = 0;
    environs = n;
    if (environ) environ[n] = NULL;
}
static char **entry(const char *name, word n) {
    ask_for_environ();
    for (char **e = environ; e && *e; ++e) if (!strncmp(*e, name, n) && (*e)[n] == '=') return e;
    return NULL;
}
char *getenv(const char *name) { word n = (word)strlen(name); char **e = entry(name, n); return e ? *e + n + 1 : NULL; }
int setenv(const char *name, const char *value, int over) {
    word n = (word)strlen(name), m = (word)strlen(value); char **e = entry(name, n);
    if (!n || strchr(name, '=')) { errno = EINVAL; return -1; }
    if (e && !over) return 0;
    char *text = clack_w_malloc((size_t)n + m + 2);
    if (!text) return -1;
    snprintf(text, (size_t)n + m + 2, "%s=%s", name, value);
    if (e) { *e = text; return 0; }
    char **all = clack_w_malloc(((size_t)environs + 2) * sizeof *all);  /* the old list stays: somebody may be reading it */
    if (!all) return -1;
    if (environs) clack_w_copy(all, environ, environs * sizeof *all);
    all[environs++] = text; all[environs] = NULL;
    environ = all;
    return 0;
}
int unsetenv(const char *name) {
    char **e = entry(name, (word)strlen(name));
    if (e) { do e[0] = e[1]; while (*e++); --environs; }
    return 0;
}
#else
/* Without a system. The runtime comes to some of these on the way to something else, and takes the error for an answer. */
void _exit(int code) { (void)code; __builtin_trap(); }
void exit(int code) { _exit(code); }
#define NONE(ret, name, args) ret name args { errno = ENOSYS; return (ret)-1; }
int clock_gettime(clockid_t which, struct timespec *t) { (void)which; *t = (struct timespec){0, 0}; errno = ENOSYS; return -1; }
time_t time(time_t *t) { if (t) *t = 0; return 0; }
int nanosleep(const struct timespec *t, struct timespec *left) { (void)t; (void)left; errno = ENOSYS; return -1; }
int clack_w_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *until) { return pthread_cond_timedwait(c, m, until); }
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *until) { (void)c; (void)until; pthread_mutex_unlock(m); bool some = clack_w_others(); pthread_mutex_lock(m); return some ? 0 : ETIMEDOUT; }
int sched_yield(void) { clack_w_others(); return 0; }
char **environ;
char *getenv(const char *name) { (void)name; return NULL; }
int fcntl(int fd, int what, ...) { (void)fd; (void)what; errno = ENOSYS; return -1; }
int open(const char *path, int flags, ...) { (void)path; (void)flags; errno = ENOSYS; return -1; }
int openat(int dir, const char *path, int flags, ...) { (void)dir; (void)path; (void)flags; errno = ENOSYS; return -1; }
/* The seed of the maps' hashes: the host may write 16 bytes to `clack_seed` before the first call, as the generated loader does. */
__attribute__((export_name("clack_seed"))) uint64_t *clack_w_seed(void) { static uint64_t seed[2]; return seed; }
ssize_t getrandom(void *to, size_t n, unsigned how) { (void)how; if (n != 16) { errno = ENOSYS; return -1; } __builtin_memcpy(to, clack_w_seed(), 16); return 16; }
NONE(int, poll, (struct pollfd *p, size_t n, int ms)) NONE(ssize_t, read, (int fd, void *to, size_t n)) NONE(ssize_t, write, (int fd, const void *from, size_t n))
NONE(ssize_t, pread, (int fd, void *to, size_t n, off_t at)) NONE(ssize_t, pwrite, (int fd, const void *from, size_t n, off_t at)) NONE(off_t, lseek, (int fd, off_t by, int from))
NONE(int, close, (int fd)) NONE(int, fsync, (int fd)) NONE(int, fdatasync, (int fd)) NONE(int, ftruncate, (int fd, off_t n)) NONE(int, fstat, (int fd, struct stat *st))
NONE(int, fstatat, (int dir, const char *path, struct stat *st, int how)) NONE(int, stat, (const char *path, struct stat *st)) NONE(int, lstat, (const char *path, struct stat *st))
NONE(int, futimens, (int fd, const struct timespec t[2])) NONE(int, mkdir, (const char *path, mode_t mode)) NONE(int, unlinkat, (int dir, const char *path, int how)) NONE(int, rmdir, (const char *path))
NONE(int, unlink, (const char *path)) NONE(int, rename, (const char *from, const char *to)) NONE(int, linkat, (int x, const char *from, int y, const char *to, int how)) NONE(int, symlink, (const char *to, const char *path))
NONE(ssize_t, readlink, (const char *path, char *to, size_t n)) NONE(int, chdir, (const char *path)) NONE(int, mkostemp, (char *path, int flags)) NONE(int, closedir, (DIR *d)) NONE(int, setenv, (const char *n, const char *v, int over)) NONE(int, unsetenv, (const char *n))
int isatty(int fd) { (void)fd; return 0; }
char *getcwd(char *to, size_t n) { (void)to; (void)n; errno = ENOSYS; return NULL; }
char *realpath(const char *path, char *to) { (void)path; (void)to; errno = ENOSYS; return NULL; }
DIR *fdopendir(int fd) { (void)fd; errno = ENOSYS; return NULL; }
DIR *opendir(const char *path) { (void)path; errno = ENOSYS; return NULL; }
struct dirent *readdir(DIR *d) { (void)d; return NULL; }
void rewinddir(DIR *d) { (void)d; }
#endif

/* ---- numbers ----
 * WebAssembly has the root, the absolute value and rounding to whole numbers as instructions, and the C compiler takes those. The functions
 * of `float` are worked out with `double` and rounded once at the end. */
static inline double with_bits(uint64_t b) { return LOAD(double, &b); }
double sqrt(double x) { return __builtin_sqrt(x); }
double fabs(double x) { return __builtin_fabs(x); }
double floor(double x) { return __builtin_floor(x); }
double ceil(double x) { return __builtin_ceil(x); }
double trunc(double x) { return __builtin_trunc(x); }
double rint(double x) { return __builtin_rint(x); }
double nearbyint(double x) { return rint(x); }
float sqrtf(float x) { return __builtin_sqrtf(x); }
float fabsf(float x) { return __builtin_fabsf(x); }
float floorf(float x) { return __builtin_floorf(x); }
float ceilf(float x) { return __builtin_ceilf(x); }
float truncf(float x) { return __builtin_truncf(x); }
float rintf(float x) { return __builtin_rintf(x); }
float nearbyintf(float x) { return rintf(x); }
double copysign(double x, double y) { return __builtin_copysign(x, y); }
float copysignf(float x, float y) { return __builtin_copysignf(x, y); }
double round(double x) { double t = trunc(x); return fabs(x - t) >= 0.5 ? t + copysign(1, x) : copysign(t, x); }
float roundf(float x) { float t = truncf(x); return fabsf(x - t) >= 0.5f ? t + copysignf(1, x) : copysignf(t, x); }
double fmin(double x, double y) { return isnan(x) ? y : isnan(y) ? x : __builtin_wasm_min_f64(x, y); }
double fmax(double x, double y) { return isnan(x) ? y : isnan(y) ? x : __builtin_wasm_max_f64(x, y); }
float fminf(float x, float y) { return isnan(x) ? y : isnan(y) ? x : __builtin_wasm_min_f32(x, y); }
float fmaxf(float x, float y) { return isnan(x) ? y : isnan(y) ? x : __builtin_wasm_max_f32(x, y); }
double ldexp(double x, int n) {
    if (n > 1023) { x *= 0x1p1023; n -= 1023; if (n > 1023) { x *= 0x1p1023; n -= 1023; if (n > 1023) n = 1023; } }
    else if (n < -1022) { x *= 0x1p-969; n += 969; if (n < -1022) { x *= 0x1p-969; n += 969; if (n < -1022) n = -1022; } }  /* 53 less than there is room for, so that it is rounded once */
    return x * with_bits((uint64_t)(0x3ff + n) << 52);
}
float ldexpf(float x, int n) { return (float)ldexp(x, n); }
double frexp(double x, int *e) {
    uint64_t b = LOAD(uint64_t, &x); int have = (int)(b >> 52 & 0x7ff);
    if (!have) { if (x == 0) { *e = 0; return x; } x = frexp(x * 0x1p64, e); *e -= 64; return x; }
    if (have == 0x7ff) return x;
    *e = have - 0x3fe;
    return with_bits((b & ~(0x7ffull << 52)) | 0x3feull << 52);
}
double SMALL_CODE fmod(double x, double y) {
    uint64_t a = LOAD(uint64_t, &x), b = LOAD(uint64_t, &y), sign = a & 1ull << 63;
    int i = (int)(a >> 52 & 0x7ff), j = (int)(b >> 52 & 0x7ff);
    a &= ~(1ull << 63); b &= ~(1ull << 63);
    if (!b || isnan(y) || i == 0x7ff) return (x * y) / (x * y);
    if (a < b) return x;
    uint64_t m = a & ((1ull << 52) - 1), n = b & ((1ull << 52) - 1);
    if (i) m |= 1ull << 52; else i = 1;
    if (j) n |= 1ull << 52; else j = 1;
    m %= n;
    for (int by; i > j; i -= by) { by = i - j < 11 ? i - j : 11; m = (m << by) % n; }  /* n has 53 bits, so there is room for 11 more */
    if (!m) return with_bits(sign);
    int by = __builtin_clzll(m) - 11;
    if (by < i) { m <<= by; i -= by; m = (m & ((1ull << 52) - 1)) | (uint64_t)i << 52; } else m <<= i - 1;
    return with_bits(m | sign);
}
float fmodf(float x, float y) { return (float)fmod(x, y); }

/* Two doubles whose sum is the number: `lo` is what `hi` was rounded by. */
typedef struct { double hi, lo; } Two;
static inline Two sum(double a, double b) { double s = a + b, t = s - a; return (Two){s, (a - (s - t)) + (b - t)}; }
static inline Two quick(double a, double b) { double s = a + b; return (Two){s, b - (s - a)}; }  /* |a| >= |b| */
static inline Two twice(double a, double b) {
    double p = a * b, c = 0x1.0000002p27 * a, d = 0x1.0000002p27 * b, ah = c - (c - a), al = a - ah, bh = d - (d - b), bl = b - bh;
    return (Two){p, ((ah * bh - p) + ah * bl + al * bh) + al * bl};
}
static inline Two times_two(Two a, Two b) { Two p = twice(a.hi, b.hi); return quick(p.hi, p.lo + (a.hi * b.lo + a.lo * b.hi)); }
static inline Two plus_two(Two a, Two b) { Two s = sum(a.hi, b.hi), t = sum(a.lo, b.lo); s = quick(s.hi, s.lo + t.hi); return quick(s.hi, s.lo + t.lo); }

static const double LN2_HI = 6.93147180369123816490e-01, LN2_LO = 1.90821492927058770002e-10;
/* exp(x + more), where `more` is far smaller than x */
static double exp_of(double x, double more_) {
    if (isnan(x)) return x;
    if (x > 709.782712893383973096) return HUGE_VAL;
    if (x < -745.133219101941108420) return 0;
    double k = 0, hi = x, lo = 0;
    if (fabs(x) > 0.34657359027997264) { k = rint(x * 1.44269504088896338700e+00); hi = x - k * LN2_HI; lo = k * LN2_LO; }
    lo -= more_;
    double r = hi - lo, t = r * r;
    double c = r - t * (1.66666666666666019037e-01 + t * (-2.77777777770155933842e-03 + t * (6.61375632143793436117e-05 + t * (-1.65339022054652515390e-06 + t * 4.13813679705723846039e-08))));
    return ldexp(1 + (r * c / (2 - c) - lo + hi), (int)k);
}
double exp(double x) { return exp_of(x, 0); }
double expm1(double x) {
    if (isnan(x) || fabs(x) < 0x1p-54) return x;
    if (x > 709.782712893383973096) return HUGE_VAL;
    if (x < -56) return -1;
    double k = 0, c = 0;
    if (fabs(x) > 0.34657359027997264) {
        k = rint(x * 1.44269504088896338700e+00);
        double hi = x - k * LN2_HI, lo = k * LN2_LO;
        x = hi - lo; c = (hi - x) - lo;
    }
    double h = 0.5 * x, z = x * h;
    double r = 1 + z * (-3.33333333333331316428e-02 + z * (1.58730158725481460165e-03 + z * (-7.93650757867487942473e-05 + z * (4.00821782732936239552e-06 + z * -2.01099218183624371326e-07))));
    double t = 3 - r * h, e = z * ((r - t) / (6 - x * t));
    if (k == 0) return x - (x * e - z);
    e = x * (e - c) - c; e -= z;
    if (k == -1) return 0.5 * (x - e) - 0.5;
    if (k == 1) return x < -0.25 ? -2 * (e - (x + 0.5)) : 1 + 2 * (x - e);
    if (k < 0 || k > 56) return ldexp(1 - (e - x), (int)k) - 1;
    double less = ldexp(1, (int)-k);
    return ldexp(k < 20 ? (1 - less) - (e - x) : x - (e + less) + 1, (int)k);
}
/* x is 2^k * m with m from 0.7 to 1.4; gives m */
static double part(double x, int *k) { double m = frexp(x, k); if (m < 0.70710678118654752440) { m *= 2; --*k; } return m; }
static inline double log_rest(double z) {  /* z = s * s */
    double w = z * z;
    return w * (3.999999999940941908e-01 + w * (2.222219843214978396e-01 + w * 1.531383769920937332e-01)) + z * (6.666666666666735130e-01 + w * (2.857142874366239149e-01 + w * (1.818357216161805012e-01 + w * 1.479819860511658591e-01)));
}
static bool no_log(double x, double *r) { if (x > 0 && x < HUGE_VAL) return false; *r = x == 0 ? -HUGE_VAL : x < 0 ? NAN : x; return true; }
double log(double x) {
    double r; int k;
    if (no_log(x, &r)) return r;
    double f = part(x, &k) - 1, s = f / (2 + f), h = 0.5 * f * f;
    return k * LN2_HI - ((h - (s * (h + log_rest(s * s)) + k * LN2_LO)) - f);
}
double log1p(double x) {
    double r; int k;
    if (x == 0 || isnan(x) || fabs(x) < 0x1p-54) return x;
    if (no_log(1 + x, &r)) return x == -1 || x > 0 || x < -1 ? r : x;
    double f = x, c = 0;
    if (x < 0.41421356237309504880 && x > -0.29289321881345247560) k = 0;
    else { double u = 1 + x; c = u - x > 1 ? 1 - (u - x) : x - (u - 1); f = part(u, &k); c = fabs(x) < 0x1p54 ? c / u : 0; f -= 1; }
    double h = 0.5 * f * f, s = f / (2 + f);
    if (k == 0) return f - (h - s * (h + log_rest(s * s)));
    return k * LN2_HI - ((h - (s * (h + log_rest(s * s)) + (k * LN2_LO + c))) - f);
}
/* The logarithm with twice the digits, of x > 0: 2 * (s + s^3/3 + s^5/5 ..) for s = (m - 1) / (m + 1). */
static Two log_two(double x) {
    int k; double m = part(x, &k), f = m - 1;
    Two d = sum(m, 1), s; s.hi = f / d.hi;
    Two back = twice(s.hi, d.hi); s.lo = ((f - back.hi) - back.lo - s.hi * d.lo) / d.hi;
    s = quick(s.hi, s.lo);
    Two z = times_two(s, s), third = times_two(times_two(s, z), (Two){0x1.5555555555555p-1, 0x1.5555555555555p-55});
    double w = z.hi, tail = 0;
    for (int n = 25; n >= 5; n -= 2) tail = tail * w + 2.0 / n;
    tail *= w * w * s.hi;
    Two r = plus_two((Two){2 * s.hi, 2 * s.lo}, plus_two(third, (Two){tail, 0}));
    return plus_two(times_two((Two){k, 0}, (Two){0x1.62e42fefa39efp-1, 0x1.abc9e3b39803fp-56}), r);
}
double log2(double x) {
    double r; int k;
    if (no_log(x, &r)) return r;
    if (frexp(x, &k) == 0.5) return k - 1;
    return times_two(log_two(x), (Two){0x1.71547652b82fep+0, 0x1.777d0ffda0d24p-56}).hi;
}
double log10(double x) { double r; if (no_log(x, &r)) return r; return times_two(log_two(x), (Two){0x1.bcb7b1526e50ep-2, 0x1.95355baaafad3p-57}).hi; }
double exp2(double x) {
    if (isnan(x)) return x;
    if (x >= 1024) return HUGE_VAL;
    if (x < -1080) return 0;
    double k = rint(x);
    Two t = times_two((Two){x - k, 0}, (Two){0x1.62e42fefa39efp-1, 0x1.abc9e3b39803fp-56});
    return ldexp(exp_of(t.hi, t.lo), (int)k);
}
double pow(double x, double y) {
    if (y == 0 || x == 1) return 1;
    if (isnan(x) || isnan(y)) return x + y;
    bool whole = trunc(y) == y, odd = whole && fabs(y) < 0x1p53 && ((int64_t)y & 1);
    double a = fabs(x), sign = signbit(x) && odd ? -1 : 1;
    if (isinf(y)) return a == 1 ? 1 : (a > 1) == (y > 0) ? HUGE_VAL : 0;
    if (a == 0 || isinf(a)) return sign * ((a == 0) == (y > 0) ? 0 : HUGE_VAL);
    if (x < 0 && !whole) return NAN;
    if (a == 1) return sign;
    if (fabs(y) > 0x1p65) return sign * ((a > 1) == (y > 0) ? HUGE_VAL : 0);
    Two t = times_two(log_two(a), (Two){y, 0});
    if (t.hi > 710 || t.hi < -746) return sign * (t.hi > 0 ? HUGE_VAL : 0);
    return sign * exp_of(t.hi, t.lo);
}
double sinh(double x) {
    double a = fabs(x), h = x < 0 ? -0.5 : 0.5;
    if (a < 0x1p-26 || !isfinite(x)) return x;
    if (a < 22) { double t = expm1(a); return a < 1 ? h * (2 * t - t * t / (t + 1)) : h * (t + t / (t + 1)); }
    if (a < 709) return h * exp(a);
    double w = exp(0.5 * a);
    return h * w * w;
}
double cosh(double x) {
    double a = fabs(x);
    if (a < 0.34657359027997264) { double t = expm1(a), w = 1 + t; return 1 + t * t / (w + w); }
    if (a < 22) { double t = exp(a); return 0.5 * t + 0.5 / t; }
    if (a < 709) return 0.5 * exp(a);
    double w = exp(0.5 * a);
    return isnan(x) ? x : 0.5 * w * w;
}
double tanh(double x) {
    double a = fabs(x), z;
    if (isnan(x) || a < 0x1p-28) return x;
    if (a >= 22) z = 1;
    else if (a >= 1) z = 1 - 2 / (expm1(2 * a) + 2);
    else { double t = expm1(-2 * a); z = -t / (t + 2); }
    return copysign(z, x);
}
double cbrt(double x) {
    if (x == 0 || !isfinite(x)) return x;
    int e; double m = frexp(fabs(x), &e);
    int third = (e + 1200) / 3 - 400; m = ldexp(m, e - 3 * third);  /* 0.5 <= m < 4 */
    double r = 0.6 + 0.4 * m - 0.04 * m * m;
    for (int i = 0; i < 4; ++i) { double c = r * r * r; r *= (c + 2 * m) / (2 * c + m); }
    Two sq = twice(r, r), cube = times_two(sq, (Two){r, 0});  /* one more step, from an exact cube */
    r -= ((cube.hi - m) + cube.lo) / (3 * sq.hi);
    return copysign(ldexp(r, third), x);
}
double hypot(double x, double y) {
    x = fabs(x); y = fabs(y);
    if (isinf(x) || isinf(y)) return HUGE_VAL;
    if (isnan(x) || isnan(y)) return x + y;
    if (x < y) { double t = x; x = y; y = t; }
    if (y == 0 || x / y > 0x1p60) return x + y;
    double by = 1;
    if (x > 0x1p510) { by = 0x1p700; x *= 0x1p-700; y *= 0x1p-700; } else if (y < 0x1p-450) { by = 0x1p-700; x *= 0x1p700; y *= 0x1p700; }
    Two s = plus_two(twice(x, x), twice(y, y));
    double r = sqrt(s.hi); Two back = twice(r, r);
    return by * (r + ((s.hi - back.hi) - back.lo + s.lo) / (2 * r));
}

/* x less so many quarters of a turn that what is left is at most an eighth. */
static int SMALL_CODE far_turn(double x, Two *left) {  /* for a large x: by as much of 2/pi as matters for it */
    static const uint64_t two_by_pi[] = {0, 0xa2f9836e4e441529ull,0xfc2757d1f534ddc0ull,0xdb6295993c439041ull,0xfe5163abdebbc561ull,0xb7246e3a424dd2e0ull,0x06492eea09d1921cull,0xfe1deb1cb129a73eull,0xe88235f52ebb4484ull,0xe99c7026b45f7e41ull,
        0x3991d639835339f4ull,0x9c845f8bbdf9283bull,0x1ff897ffde05980full,0xef2f118b5a0a6d1full,0x6d367ecf27cb09b7ull,0x4f463f669e5fea2dull,0x7527bac7ebe5f17bull,0x3d0739f78a5292eaull,0x6bfb5fb11f8d5d08ull,0x56033046fc7b6babull,0xf0cfbc209af4361dull};
    uint64_t b = LOAD(uint64_t, &x), m = (b & ((1ull << 52) - 1)) | 1ull << 52, w[4], r[4];
    int e = (int)(b >> 52 & 0x7ff) - 1075;  /* x = m * 2^e; what 2/pi has before the bit e - 2 only adds whole turns */
    int from = e + 62, word_ = from / 64, bit = from % 64;
    for (int i = 0; i < 4; ++i) w[i] = bit ? two_by_pi[word_ + i] << bit | two_by_pi[word_ + i + 1] >> (64 - bit) : two_by_pi[word_ + i];
    /* w has the point 64 - e - from.. bits behind its beginning: m * w, of which the top two bits of the last 256 are the quarter */
    u128 c = 0;
    for (int i = 3; i >= 0; --i) { u128 p = product(m, w[i]) + c; r[i] = lo_of(p); c = hi_of(p); }
    int n = (int)(r[0] >> 62);
    uint64_t hi = r[0] << 2 | r[1] >> 62, mid = r[1] << 2 | r[2] >> 62;
    bool minus = hi >> 63;
    if (minus) { ++n; hi = ~hi; mid = ~mid; }
    int by = hi ? __builtin_clzll(hi) : 64;
    if (by == 64) { hi = mid; mid = 0; } else if (by) { hi = hi << by | mid >> (64 - by); mid <<= by; }
    Two f = quick(ldexp((double)(hi >> 11), 11 - 64 - by), ldexp((double)((hi & 0x7ff) << 53 | mid >> 11), -64 - 64 + 11 - by));
    f = times_two(f, (Two){0x1.921fb54442d18p+0, 0x1.1a62633145c07p-54});
    *left = minus ? (Two){-f.hi, -f.lo} : f;
    return n & 3;
}
static int turn(double x, Two *left) {
    if (fabs(x) <= 0.78539816339744830962) { *left = (Two){x, 0}; return 0; }
    if (fabs(x) < 0x1p20) {
        double n = rint(x * 6.36619772367581382433e-01);
        Two r = sum(x - n * 0x1.921fb544p+0, -n * 0x1.0b4611a6p-34);
        Two s = sum(r.hi, -n * 0x1.3198a2ep-69);
        *left = quick(s.hi, s.lo + r.lo - n * 0x1.b839a252049c1p-104);
        return (int)n & 3;
    }
    int n = far_turn(fabs(x), left);
    if (x < 0) { left->hi = -left->hi; left->lo = -left->lo; n = -n & 3; }
    return n;
}
static double sin_of(Two a) {
    double x = a.hi, z = x * x, v = z * x;
    double r = 8.33333333332248946124e-03 + z * (-1.98412698298579493134e-04 + z * (2.75573137070700676789e-06 + z * (-2.50507602534068634195e-08 + z * 1.58969099521155010221e-10)));
    return x - ((z * (0.5 * a.lo - v * r) - a.lo) - v * -1.66666666666666324348e-01);
}
static double cos_of(Two a) {
    double x = a.hi, z = x * x, h = 0.5 * z, w = 1 - h;
    double r = z * (4.16666666666666019037e-02 + z * (-1.38888888888741095749e-03 + z * (2.48015872894767294178e-05 + z * (-2.75573143513906633035e-07 + z * (2.08757232129817482790e-09 + z * -1.13596475577881948265e-11)))));
    return w + (((1 - w) - h) + (z * r - x * a.lo));
}
double sin(double x) {
    Two r; if (!isfinite(x)) return x - x;
    if (fabs(x) < 0x1p-27) return x;
    int n = turn(x, &r); double v = n & 1 ? cos_of(r) : sin_of(r);
    return n & 2 ? -v : v;
}
double cos(double x) {
    Two r; if (!isfinite(x)) return x - x;
    int n = turn(x, &r); double v = n & 1 ? sin_of(r) : cos_of(r);
    return (n + 1) & 2 ? -v : v;
}
double tan(double x) {
    /* (tan(x) - x) / x^3 as a polynomial of x^2, fitted at the nodes of Chebyshev up to 0.6744 */
    static const double T[] = {0.33333333333333331, 0.13333333333333378, 0.053968253968190716, 0.021869488539699413, 0.0088632354265178806, 0.0035921298380793797, 0.0014558141187137523,
        0.00059018154951671236, 0.00023831733292937519, 9.9902470881713795e-05, 3.1664547809409888e-05, 2.8956624674313763e-05, -7.5273550436668748e-06, 1.0499883660759831e-05};
    Two a; if (!isfinite(x)) return x - x;
    if (fabs(x) < 0x1p-27) return x;
    bool odd = turn(x, &a) & 1, minus = a.hi < 0, big = fabs(a.hi) >= 0.67434;
    double y = minus ? -a.hi : a.hi, lo = minus ? -a.lo : a.lo;
    if (big) { y = (7.85398163397448278999e-01 - y) + (3.06161699786838301793e-17 - lo); lo = 0; }
    double z = y * y, w = z * z, s = z * y;
    double r = T[1] + w * (T[3] + w * (T[5] + w * (T[7] + w * (T[9] + w * (T[11] + w * T[13]))))), v = z * (T[2] + w * (T[4] + w * (T[6] + w * (T[8] + w * (T[10] + w * T[12])))));
    r = lo + z * (s * (r + v) + lo) + s * T[0]; w = y + r;
    if (big) { double t = odd ? -1 : 1; v = t - 2 * (y + (r - w * w / (w + t))); return minus ? -v : v; }
    if (odd) {  /* -1 / (y + r), with what w was rounded by */
        double cut_ = with_bits(LOAD(uint64_t, &w) & ~0xffffffffull), rest = r - (cut_ - y), q = -1 / w, short_ = with_bits(LOAD(uint64_t, &q) & ~0xffffffffull);
        w = short_ + q * (1 + short_ * cut_ + short_ * rest);
    }
    return minus ? -w : w;
}
static double atan_near(double x, double hi, double lo, bool moved) {  /* |x| < 7/16 */
    double z = x * x, w = z * z;
    double a = z * (3.33333333333329318027e-01 + w * (1.42857142725034663711e-01 + w * (9.09088713343650656196e-02 + w * (6.66107313738753120669e-02 + w * (4.97687799461593236017e-02 + w * 1.62858201153657823623e-02)))));
    double b = w * (-1.99999999998764832476e-01 + w * (-1.11111104054623557880e-01 + w * (-7.69187620504482999495e-02 + w * (-5.83357013379057348645e-02 + w * -3.65315727442169155270e-02))));
    return moved ? hi - ((x * (a + b) - lo) - x) : x - x * (a + b);
}
double atan(double x) {
    double a = fabs(x), r;
    if (isnan(x) || a < 0x1p-27) return x;
    if (a < 0.4375) return atan_near(x, 0, 0, false);
    if (a >= 0x1p66) r = 1.57079632679489655800e+00;
    else if (a < 0.6875) r = atan_near((2 * a - 1) / (2 + a), 4.63647609000806093515e-01, 2.26987774529616870924e-17, true);
    else if (a < 1.1875) r = atan_near((a - 1) / (a + 1), 7.85398163397448278999e-01, 3.06161699786838301793e-17, true);
    else if (a < 2.4375) r = atan_near((a - 1.5) / (1 + 1.5 * a), 9.82793723247329054082e-01, 1.39033110312309984516e-17, true);
    else r = atan_near(-1 / a, 1.57079632679489655800e+00, 6.12323399573676603587e-17, true);
    return copysign(r, x);
}
double atan2(double y, double x) {
    const double pi = 3.1415926535897931160E+00, pi_lo = 1.2246467991473531772E-16;
    if (isnan(x) || isnan(y)) return x + y;
    double r, a = fabs(y), b = fabs(x);
    if (a == 0) r = signbit(x) ? pi : 0;
    else if (b == 0) r = pi / 2;
    else if (isinf(b)) r = isinf(a) ? x > 0 ? pi / 4 : 3 * pi / 4 : x > 0 ? 0 : pi;
    else if (isinf(a) || a / b > 0x1p64) r = pi / 2;
    else { double z = x < 0 && a / b < 0x1p-64 ? 0 : atan(a / b); r = x > 0 ? z : pi - (z - pi_lo); }
    return copysign(r, y);
}
static double arc_rest(double z) {
    double p = z * (1.66666666666666657415e-01 + z * (-3.25565818622400915405e-01 + z * (2.01212532134862925881e-01 + z * (-4.00555345006794114027e-02 + z * (7.91534994289814532176e-04 + z * 3.47933107596021167570e-05)))));
    return p / (1 + z * (-2.40339491173441421878e+00 + z * (2.02094576023350569471e+00 + z * (-6.88283971605453293030e-01 + z * 7.70381505559019352791e-02))));
}
static const double HALF_PI = 1.57079632679489655800e+00, HALF_PI_LO = 6.12323399573676603587e-17;
double asin(double x) {
    double a = fabs(x);
    if (a >= 1) return a == 1 ? x * HALF_PI : NAN;
    if (isnan(x)) return x;
    if (a < 0.5) return a < 0x1p-26 ? x : x + x * arc_rest(x * x);
    double z = (1 - a) * 0.5, s = sqrt(z), r = arc_rest(z);
    if (a >= 0.975) z = HALF_PI - (2 * (s + s * r) - HALF_PI_LO);
    else {
        double f = with_bits(LOAD(uint64_t, &s) & ~0xffffffffull), c = (z - f * f) / (s + f);
        z = 0.5 * HALF_PI - (2 * s * r - (HALF_PI_LO - 2 * c) - (0.5 * HALF_PI - 2 * f));
    }
    return copysign(z, x);
}
double acos(double x) {
    double a = fabs(x);
    if (a >= 1) return x == 1 ? 0 : x == -1 ? 2 * HALF_PI : NAN;
    if (isnan(x)) return x;
    if (a < 0.5) return a < 0x1p-57 ? HALF_PI : HALF_PI - (x - (HALF_PI_LO - x * arc_rest(x * x)));
    double z = (1 - a) * 0.5, s = sqrt(z);
    if (x < 0) return 2 * (HALF_PI - (s + (arc_rest(z) * s - HALF_PI_LO)));
    double f = with_bits(LOAD(uint64_t, &s) & ~0xffffffffull), c = (z - f * f) / (s + f);
    return 2 * (f + (arc_rest(z) * s + c));
}

static double poly(double x, const double *c, int n) { double r = c[--n]; while (n) r = r * x + c[--n]; return r; }
/* erfc(a) for a from 0.84375 on; `whole` is what is left of it when a is below 1.25 */
static double erfc_of(double a, bool near_) {
    static const double pa[] = {-2.36211856075265944077e-03, 4.14856118683748331666e-01, -3.72207876035701323847e-01, 3.18346619901161753674e-01, -1.10894694282396677476e-01, 3.54783043256182359371e-02, -2.16637559486879084300e-03},
        qa[] = {1, 1.06420880400844228286e-01, 5.40397917702171048937e-01, 7.18286544141962662868e-02, 1.26171219808761642112e-01, 1.36370839120290507362e-02, 1.19844998467991074170e-02},
        ra[] = {-9.86494403484714822705e-03, -6.93858572707181764372e-01, -1.05586262253232909814e+01, -6.23753324503260060396e+01, -1.62396669462573470355e+02, -1.84605092906711035994e+02, -8.12874355063065934246e+01, -9.81432934416914548592e+00},
        sa[] = {1, 1.96512716674392571292e+01, 1.37657754143519042600e+02, 4.34565877475229228821e+02, 6.45387271733267880336e+02, 4.29008140027567833386e+02, 1.08635005541779435134e+02, 6.57024977031928170135e+00, -6.04244152148580987438e-02},
        rb[] = {-9.86494292470009928597e-03, -7.99283237680523006574e-01, -1.77579549177547519889e+01, -1.60636384855821916062e+02, -6.37566443368389627722e+02, -1.02509513161107724954e+03, -4.83519191608651397019e+02},
        sb[] = {1, 3.03380607434824582924e+01, 3.25792512996573918826e+02, 1.53672958608443695994e+03, 3.19985821950859553908e+03, 2.55305040643316442583e+03, 4.74528541206955367215e+02, -2.24409524465858183362e+01};
    if (near_) { double s = a - 1; return poly(s, pa, 7) / poly(s, qa, 7); }
    double s = 1 / (a * a), q = a < 1 / 0.35 ? poly(s, ra, 8) / poly(s, sa, 9) : poly(s, rb, 7) / poly(s, sb, 8), z = with_bits(LOAD(uint64_t, &a) & ~0xffffffffull);
    return exp(-z * z - 0.5625) * exp((z - a) * (z + a) + q) / a;
}
static double erf_near(double x) {  /* erf(x) = x + x * this below 0.84375 */
    static const double pp[] = {1.28379167095512558561e-01, -3.25042107247001499370e-01, -2.84817495755985104766e-02, -5.77027029648944159157e-03, -2.37630166566501626084e-05},
        qq[] = {1, 3.97917223959155352819e-01, 6.50222499887672944485e-02, 5.08130628187576562776e-03, 1.32494738004321644526e-04, -3.96022827877536812320e-06};
    double z = x * x;
    return poly(z, pp, 5) / poly(z, qq, 6);
}
static const double ERX = 8.45062911510467529297e-01;
double erf(double x) {
    double a = fabs(x);
    if (isnan(x)) return x;
    if (a < 0.84375) return x + x * erf_near(x);
    return copysign(a < 1.25 ? ERX + erfc_of(a, true) : a < 6 ? 1 - erfc_of(a, false) : 1, x);
}
double erfc(double x) {
    double a = fabs(x);
    if (isnan(x)) return x;
    if (a < 0.84375) return x < 0.25 ? 1 - (x + x * erf_near(x)) : 0.5 - (x - 0.5 + x * erf_near(x));
    if (a < 1.25) { double r = erfc_of(a, true); return x < 0 ? 1 + ERX + r : 1 - ERX - r; }
    if (a >= 28) return x < 0 ? 2 : 0;
    return x < 0 ? a < 6 ? 2 - erfc_of(a, false) : 2 : erfc_of(a, false);
}

/* x * y + z, rounded once: the product is exact in 106 bits, and all that falls off while the two are brought together is one bit that says so. */
double SMALL_CODE fma(double x, double y, double z) {
    uint64_t a = LOAD(uint64_t, &x), b = LOAD(uint64_t, &y), c = LOAD(uint64_t, &z);
    int ea = (int)(a >> 52 & 0x7ff), eb = (int)(b >> 52 & 0x7ff), ec = (int)(c >> 52 & 0x7ff);
    if (ea == 0x7ff || eb == 0x7ff || ec == 0x7ff || x == 0 || y == 0) return ec == 0x7ff && ea != 0x7ff && eb != 0x7ff ? z : x * y + z;
    if (z == 0) { if (ea + eb > 1100 && ea + eb < 2900) { Two p = twice(x, y); if (p.lo == 0) return p.hi + z; } }
    bool minus = (a ^ b) >> 63, zminus = c >> 63;
    uint64_t ma = a & ((1ull << 52) - 1), mb = b & ((1ull << 52) - 1), mc = c & ((1ull << 52) - 1);
    if (ea) ma |= 1ull << 52; else ea = 1;
    if (eb) mb |= 1ull << 52; else eb = 1;
    if (ec) mc |= 1ull << 52; else ec = 1;
    u128 p = product(ma, mb), q = mc; int ep = ea + eb - 2150, eq = ec - 1075;
    /* both with their first bit at 125 */
    int s = hi_of(p) ? __builtin_clzll(hi_of(p)) - 2 : 62 + __builtin_clzll(lo_of(p)); p <<= s; ep -= s;
    if (mc) { s = 62 + __builtin_clzll(mc); q <<= s; eq -= s; } else eq = ep;
    if (ep < eq || (ep == eq && p < q)) { u128 t = p; p = q; q = t; int u = ep; ep = eq; eq = u; bool v = minus; minus = zminus; zminus = v; }
    int d = ep - eq;
    if (d) { if (d > 127) q = q != 0; else { bool lost = (q & (((u128)1 << d) - 1)) != 0; q >>= d; q |= lost; } }
    u128 r = minus == zminus ? p + q : p - q;
    if (!r) return x * y + z;
    s = hi_of(r) ? __builtin_clzll(hi_of(r)) : 64 + __builtin_clzll(lo_of(r)); r <<= s; ep -= s;
    int drop = 128 - 53;
    if (ep + drop < -1074) drop = -1074 - ep;
    double v = 0;
    if (drop < 128) {
        uint64_t m = lo_of(r >> drop); u128 rest = r & (((u128)1 << drop) - 1), half = (u128)1 << (drop - 1);
        m += rest > half || (rest == half && (m & 1));
        v = ldexp((double)m, ep + drop);
    } else if (drop == 128 && r > (u128)1 << 127) v = 0x1p-1074;
    return minus ? -v : v;
}
float fmaf(float x, float y, float z) {  /* the product is exact in a double; where the sum is in the middle of two floats, what was lost decides */
    double p = (double)x * y; Two s = sum(p, z); uint64_t b = LOAD(uint64_t, &s.hi);
    if (s.lo != 0 && isfinite(s.hi) && (b & 0x1fffffff) == 0x10000000) s.hi = with_bits((s.lo > 0) == (s.hi > 0) ? b + 1 : b - 1);
    return (float)s.hi;
}
#define SINGLE(n) float n##f(float x) { return (float)n(x); }
SINGLE(sin) SINGLE(cos) SINGLE(tan) SINGLE(asin) SINGLE(acos) SINGLE(atan) SINGLE(sinh) SINGLE(cosh) SINGLE(tanh) SINGLE(exp) SINGLE(exp2) SINGLE(expm1)
SINGLE(log) SINGLE(log2) SINGLE(log10) SINGLE(log1p) SINGLE(erf) SINGLE(erfc) SINGLE(cbrt)
float atan2f(float y, float x) { return (float)atan2(y, x); }
float powf(float x, float y) { return (float)pow(x, y); }
double nextafter(double x, double to) {
    if (x != x || to != to) return x + to;
    if (x == to) return to;
    uint64_t b;
    if (!x) { b = 1; memcpy(&x, &b, 8); return to > 0 ? x : -x; }
    memcpy(&b, &x, 8);
    b += (x < to) == (x > 0) ? 1 : UINT64_MAX;
    memcpy(&x, &b, 8);
    return x;
}
float hypotf(float x, float y) { return (float)sqrt((double)x * x + (double)y * y); }

/* ---- the functions of C that a program may declare itself, by what it calls them (compiler/wasm_glue.h) ---- */
#define C_FN(ret, name, args, does) ret clack_c_##name args { does; }
C_FN(uint64_t, strlen, (const char *s), return strlen(s))
C_FN(void *, memchr, (const void *s, int c, uint64_t n), return clack_w_find(s, c, (word)n))
C_FN(int, memcmp, (const void *a, const void *b, uint64_t n), return clack_w_compare(a, b, (word)n))
C_FN(void *, memcpy, (void *a, const void *b, uint64_t n), return clack_w_copy(a, b, (word)n))
C_FN(void *, memmove, (void *a, const void *b, uint64_t n), return clack_w_move(a, b, (word)n))
C_FN(void *, memset, (void *a, int c, uint64_t n), return clack_w_fill(a, c, (word)n))
C_FN(void *, malloc, (uint64_t n), return clack_w_malloc(n))
C_FN(void *, calloc, (uint64_t n, uint64_t size), return clack_w_calloc(n, size))
C_FN(void *, realloc, (void *p, uint64_t n), return clack_w_realloc(p, n))
C_FN(void, free, (void *p), clack_w_free(p))
C_FN(int, abs, (int n), return n < 0 ? -n : n)

/* ---- what the program shows its host ----
 * compiler/wasm_glue.h makes a function for each that is exported, and one for each of the host's; these are what they have in common.
 * A text or a list is an address and a length. What the program gives away is the host's then: it calls `clack_free`. */
#include "clack_rt.h"
__attribute__((export_name("clack_alloc"))) void *clack_w_host_alloc(word n) { return clack_w_malloc(n ? n : 1); }
__attribute__((export_name("clack_free"))) void clack_w_host_free(void *p, word n) { (void)n; clack_w_free(p); }
static bool valid_utf8(const uint8_t *s, word n) {
    for (word i = 0; i < n; ) {
#ifdef __wasm_simd128__
        while (n - i >= 16 && !wasm_i8x16_bitmask(wasm_v128_load(s + i))) i += 16;
#endif
        while (n - i >= 8 && !(LOAD(uint64_t, s + i) & 0x8080808080808080ull)) i += 8;
        if (i == n) break;
        uint8_t c = s[i++];
        if (c < 0x80) continue;
        int more = c >= 0xc2 && c < 0xe0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : c >= 0xf0 && c < 0xf5 ? 3 : 0;
        if (!more || (word)more > n - i) return false;
        uint8_t d = s[i];
        if ((c == 0xe0 && d < 0xa0) || (c == 0xed && d > 0x9f) || (c == 0xf0 && d < 0x90) || (c == 0xf4 && d > 0x8f)) return false;
        while (more--) if ((s[i++] & 0xc0) != 0x80) return false;
    }
    return true;
}
static _Noreturn void bad_host(const char *f, const char *what) { clack_w_fputs("fatal: ", stderr); clack_w_fputs(f, stderr); clack_w_fputs(": ", stderr); clack_w_fputs(what, stderr); clack_w_fputc('\n', stderr); abort(); }
static void inside(uint32_t p, uint64_t n, const char *f) { if (p + n > (uint64_t)__builtin_wasm_memory_size(0) << 16) bad_host(f, "the host gave an address outside of the module's memory"); }
ClackString clack_w_text(uint32_t p, uint32_t n, const char *f) {
    inside(p, n, f);
    if (!valid_utf8((const uint8_t *)(word)p, n)) bad_host(f, "the host gave a text that is not UTF-8");
    return (ClackString){.data = n ? (char *)(word)p : (char *)"", .len = n, .cap = 0};
}
ClackVec clack_w_list(uint32_t p, uint32_t n, size_t size, const char *f) { inside(p, n * size, f); return (ClackVec){.data = (uint8_t *)(word)p, .len = n, .cap = n, .elem_size = size}; }
uint32_t clack_w_char(uint32_t c, const char *f) { if (c > 0x10ffff || (c >= 0xd800 && c < 0xe000)) bad_host(f, "the host gave a number that is no character"); return c; }
static uint64_t give(const void *data, size_t n, size_t size, bool own) {
    if (!n) { if (own) clack_w_free((void *)data); return 0; }
    if (n > UINT32_MAX) abort();
    void *p = (void *)data;
    if (!own) { p = clack_w_malloc(n * size); if (!p) bad_host("clack", "out of memory"); clack_w_copy(p, data, (word)(n * size)); }
    return (uint64_t)n << 32 | (uint32_t)(word)p;
}
uint64_t clack_w_give_text(ClackString s, bool own) { return give(s.cap || s.len ? s.data : NULL, s.len, 1, own && s.cap); }
uint64_t clack_w_give_list(ClackVec v, size_t size, bool own) { return give(v.data, v.len, size, own); }
ClackString clack_w_text_in(uint64_t both, const char *f) { uint32_t p = (uint32_t)both, n = (uint32_t)(both >> 32); ClackString s = clack_w_text(p, n, f); if (n) s.cap = n; else clack_w_free((void *)(word)p); return s; }
ClackVec clack_w_list_in(uint64_t both, size_t size, const char *f) { uint32_t p = (uint32_t)both, n = (uint32_t)(both >> 32); if (!n) { clack_w_free((void *)(word)p); p = 0; } return clack_w_list(p, n, size, f); }
#ifdef CLACK_WASI
extern void __wasm_call_ctors(void);
void clack_w_run(int (*program)(int, char **)) {
    word n = 0, bytes = 0; char **argv, *text; static char *none[] = {NULL};
    __wasm_call_ctors();
    if (wasi_args_sizes_get(&n, &bytes) || !(argv = clack_w_calloc((size_t)n + 1, sizeof *argv)) || !(text = clack_w_malloc((size_t)bytes + 1)) || wasi_args_get(argv, text)) { n = 0; argv = none; }
    int code = program((int)n, argv);
    while (at_exits) at_exit[--at_exits]();
    fflush(NULL);
    if (code) wasi_proc_exit(code);
}
#endif
