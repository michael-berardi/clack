/*
 * Clack Standard Library Runtime Header (Portable C11: macOS / Linux / Windows)
 * Copyright 2026 Pareto Cybernetics — Apache-2.0
 */
#ifndef CLACK_RT_H
#define CLACK_RT_H

#if defined(CLACK_LEAN) && defined(__GNUC__)
/* The program that Clack generates needs only these few names of the C library. The system's own headers for them are a hundred
 * times longer than most programs, and reading them would take longer than compiling one. */
typedef __INT8_TYPE__ int8_t; typedef __INT16_TYPE__ int16_t; typedef __INT32_TYPE__ int32_t; typedef __INT64_TYPE__ int64_t;
typedef __UINT8_TYPE__ uint8_t; typedef __UINT16_TYPE__ uint16_t; typedef __UINT32_TYPE__ uint32_t; typedef __UINT64_TYPE__ uint64_t;
typedef __SIZE_TYPE__ size_t; typedef __INTPTR_TYPE__ intptr_t; typedef __UINTPTR_TYPE__ uintptr_t;
#define INT8_MAX __INT8_MAX__
#define INT8_MIN (-INT8_MAX - 1)
#define INT16_MAX __INT16_MAX__
#define INT16_MIN (-INT16_MAX - 1)
#define INT32_MAX __INT32_MAX__
#define INT32_MIN (-INT32_MAX - 1)
#define INT64_MAX __INT64_MAX__
#define INT64_MIN (-INT64_MAX - 1)
#define UINT8_MAX __UINT8_MAX__
#define UINT16_MAX __UINT16_MAX__
#define UINT32_MAX __UINT32_MAX__
#define UINT64_MAX __UINT64_MAX__
#define SIZE_MAX __SIZE_MAX__
#if __INT64_MAX__ == __LONG_MAX__ && !defined(__APPLE__)
#define INT64_C(n) n##L
#define UINT64_C(n) n##UL
#else
#define INT64_C(n) n##LL
#define UINT64_C(n) n##ULL
#endif
#define bool _Bool
#define true 1
#define false 0
#define NULL ((void *)0)
#define NAN __builtin_nanf("")
#define INFINITY __builtin_inff()
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
void free(void *);
void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
int memcmp(const void *, const void *, size_t);
size_t strlen(const char *);
int strcmp(const char *, const char *);
int atoi(const char *);
char *getenv(const char *);
int printf(const char *, ...);
__attribute__((noreturn)) void exit(int);
#define CLACK_MATH1(n) double n(double); float n##f(float);
#define CLACK_MATH2(n) double n(double, double); float n##f(float, float);
CLACK_MATH1(sin) CLACK_MATH1(cos) CLACK_MATH1(tan) CLACK_MATH1(asin) CLACK_MATH1(acos) CLACK_MATH1(atan) CLACK_MATH1(sinh)
CLACK_MATH1(cosh) CLACK_MATH1(tanh) CLACK_MATH1(exp) CLACK_MATH1(exp2) CLACK_MATH1(expm1) CLACK_MATH1(log) CLACK_MATH1(log2)
CLACK_MATH1(log10) CLACK_MATH1(log1p) CLACK_MATH1(erf) CLACK_MATH1(erfc) CLACK_MATH1(sqrt) CLACK_MATH1(cbrt) CLACK_MATH1(floor)
CLACK_MATH1(ceil) CLACK_MATH1(round) CLACK_MATH1(trunc) CLACK_MATH1(fabs) CLACK_MATH2(atan2) CLACK_MATH2(pow) CLACK_MATH2(hypot)
CLACK_MATH2(copysign) CLACK_MATH2(fmin) CLACK_MATH2(fmax) CLACK_MATH2(fmod)
double fma(double, double, double); float fmaf(float, float, float);
#else
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#endif
/* x.powi(n) as Rust has it: by squares, and not C's pow, which may give another last bit. */
static inline double clack_powi(double x, int64_t n) { double r = 1; for (bool less = n < 0;; x *= x) { if (n % 2) r *= x; if (!(n /= 2)) return less ? 1 / r : r; } }
static inline float clack_powif(float x, int64_t n) { float r = 1; for (bool less = n < 0;; x *= x) { if (n % 2) r *= x; if (!(n /= 2)) return less ? 1 / r : r; } }

#ifdef _WIN32
#define CLACK_EXPORT __declspec(dllexport)
#else
#define CLACK_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Platform Detection ---- */
#if defined(_WIN32) || defined(_WIN64)
  #define CLACK_OS_WINDOWS 1
  #define CLACK_OS_NAME "windows"
#elif defined(__APPLE__)
  #define CLACK_OS_MACOS 1
  #define CLACK_OS_NAME "macos"
#else
  #define CLACK_OS_LINUX 1
  #ifndef CLACK_OS_NAME
  #define CLACK_OS_NAME "linux"
  #endif
#endif

#if defined(__aarch64__) || defined(_M_ARM64)
  #define CLACK_ARCH_NAME "aarch64"
#elif defined(__x86_64__) || defined(_M_X64)
  #define CLACK_ARCH_NAME "x86_64"
#elif defined(__wasm__)
  #define CLACK_ARCH_NAME "wasm32"
#else
  #define CLACK_ARCH_NAME "unknown"
#endif

/* ---- Panic & Traps (Zero Undefined Behavior) ---- */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L && !defined(__cplusplus)
  #define CLACK_RESTRICT restrict
#elif defined(_MSC_VER)
  #define CLACK_RESTRICT __restrict
#else
  #define CLACK_RESTRICT
#endif
#if defined(__GNUC__) || defined(__clang__)
  #define CLACK_NORETURN __attribute__((noreturn, cold))
  #define CLACK_LIKELY(x) __builtin_expect(!!(x), 1)
  #define CLACK_UNLIKELY(x) __builtin_expect(!!(x), 0)
  #define CLACK_INTO static inline __attribute__((always_inline))
  #define CLACK_SMALL inline __attribute__((always_inline))
#elif defined(_MSC_VER)
  #define CLACK_NORETURN __declspec(noreturn)
  #define CLACK_INTO static __forceinline
  #define CLACK_SMALL __forceinline
  #define CLACK_LIKELY(x) (x)
  #define CLACK_UNLIKELY(x) (x)
#else
  #define CLACK_NORETURN
  #define CLACK_INTO static inline
  #define CLACK_SMALL inline
  #define CLACK_LIKELY(x) (x)
  #define CLACK_UNLIKELY(x) (x)
#endif
#if defined(__clang__)
  #pragma clang diagnostic ignored "-Wduplicate-decl-specifier" /* CLACK_COPY CLACK_SMALL: both say inline */
#endif
/* A function of the program: seen in this file only or, where a long program is compiled in parts, by the other parts too. */
#ifndef CLACK_OWN
  #define CLACK_OWN static
#endif
#if defined(__GNUC__) || defined(__clang__)
  #define CLACK_PART __attribute__((visibility("hidden")))
  #define CLACK_COPY extern inline __attribute__((gnu_inline))  /* to be put into its callers; the function itself is in another part */
#endif

CLACK_NORETURN void clack_panic(const char *msg, const char *file, int line);
CLACK_NORETURN void clack_panic_fmt(const char *file, int line, const char *fmt, ...);
CLACK_NORETURN void clack_panic_len(const char *msg, size_t n, const char *file, int line);
CLACK_NORETURN void clack_panic_none(const char *file, int line);
CLACK_NORETURN void clack_panic_unit(const char *what, size_t n, const char *file, int line);  /* `what: ()` */
/* What `unwrap` and `unwrap_err` say, and how long that is. */
#define CLACK_ON_ERR "called `Result::unwrap()` on an `Err` value", 43
#define CLACK_ON_OK "called `Result::unwrap_err()` on an `Ok` value", 46
#define CLACK_ON_TRY "operator `?` on an `Err` value", 30
#if defined(__GNUC__) || defined(__clang__)
  #define CLACK_APART static __attribute__((cold, noinline))  /* only for a panic: never in the way of its callers */
#else
  #define CLACK_APART static
#endif
static inline void clack_assert_cond(bool cond, const char *msg, const char *file, int line) {
    if (CLACK_UNLIKELY(!cond)) clack_panic(msg, file, line);
}
CLACK_NORETURN void clack_fatal(const char *msg); /* not a panic: the program ends, whichever task this is in */
CLACK_NORETURN void clack_panic_index(size_t idx, size_t len, const char *file, int line);

static inline size_t clack_bounds_check(size_t idx, size_t len, const char *file, int line) {
    if (CLACK_UNLIKELY(idx >= len)) {
        clack_panic_index(idx, len, file, line);
    }
    return idx;
}

/* The same for `x >> 34` and the like. clang would turn that being below 1000 into x >> 37 being below 125, one step more in every round, since x >> 34 is
 * needed anyway. It is not told where the number comes from. */
static inline size_t clack_bounds_shifted(size_t idx, size_t len, const char *file, int line) {
#if defined(__clang__) && defined(__OPTIMIZE__) && (defined(__aarch64__) || defined(__x86_64__))
    __asm__("" : "+r"(idx));
#endif
    return clack_bounds_check(idx, len, file, line);
}

/* ---- Bits of a number: how many are set, and how many are not above the highest and below the lowest that is (64 when none is) ---- */
#if defined(__GNUC__) || defined(__clang__)
static inline uint32_t clack_bits_ones(uint64_t x) { return (uint32_t)__builtin_popcountll(x); }
static inline uint32_t clack_bits_above(uint64_t x) { return x ? (uint32_t)__builtin_clzll(x) : 64; }
static inline uint32_t clack_bits_below(uint64_t x) { return x ? (uint32_t)__builtin_ctzll(x) : 64; }
#else
static inline uint32_t clack_bits_ones(uint64_t x) { uint32_t n = 0; for (; x; x &= x - 1) ++n; return n; }
static inline uint32_t clack_bits_above(uint64_t x) { uint32_t n = 64; for (; x; x >>= 1) --n; return n; }
static inline uint32_t clack_bits_below(uint64_t x) { return x ? clack_bits_ones((x & (~x + 1)) - 1) : 64; }
#endif

/* ---- Checked Zero-UB Arithmetic ---- */
#if defined(__GNUC__) || defined(__clang__)
#define CLACK_CHECKED(name, T, op, what) \
static inline T name(T a, T b, const char *file, int line) { \
    T r; \
    if (CLACK_UNLIKELY(op(a, b, &r))) clack_panic(what, file, line); \
    return r; \
}
CLACK_CHECKED(clack_add_i64, int64_t, __builtin_add_overflow, "integer overflow in i64 addition")
CLACK_CHECKED(clack_sub_i64, int64_t, __builtin_sub_overflow, "integer overflow in i64 subtraction")
CLACK_CHECKED(clack_mul_i64, int64_t, __builtin_mul_overflow, "integer overflow in i64 multiplication")
CLACK_CHECKED(clack_add_u64, uint64_t, __builtin_add_overflow, "integer overflow in u64 addition")
CLACK_CHECKED(clack_sub_u64, uint64_t, __builtin_sub_overflow, "integer underflow in u64 subtraction")
CLACK_CHECKED(clack_mul_u64, uint64_t, __builtin_mul_overflow, "integer overflow in u64 multiplication")
#undef CLACK_CHECKED
#else
static inline int64_t clack_add_i64(int64_t a, int64_t b, const char *file, int line) {
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    uint64_t ur = ua + ub;
    int64_t r = (int64_t)ur;
    if (CLACK_UNLIKELY(((a ^ r) & (b ^ r)) < 0)) {
        clack_panic("integer overflow in i64 addition", file, line);
    }
    return r;
}
static inline int64_t clack_sub_i64(int64_t a, int64_t b, const char *file, int line) {
    uint64_t ur = (uint64_t)a - (uint64_t)b;
    int64_t r = (int64_t)ur;
    if (CLACK_UNLIKELY(((a ^ b) & (a ^ r)) < 0)) {
        clack_panic("integer overflow in i64 subtraction", file, line);
    }
    return r;
}
static inline int64_t clack_mul_i64(int64_t a, int64_t b, const char *file, int line) {
    if (a == 0 || b == 0) return 0;
    bool neg = (a < 0) != (b < 0);
    uint64_t ua = a < 0 ? (uint64_t)(-(a + 1)) + 1ULL : (uint64_t)a;
    uint64_t ub = b < 0 ? (uint64_t)(-(b + 1)) + 1ULL : (uint64_t)b;
    uint64_t lim = neg ? ((uint64_t)INT64_MAX + 1ULL) : (uint64_t)INT64_MAX;
    if (CLACK_UNLIKELY(ua > lim / ub)) {
        clack_panic("integer overflow in i64 multiplication", file, line);
    }
    uint64_t prod = ua * ub;
    return neg ? (int64_t)(~prod + 1ULL) : (int64_t)prod;
}
static inline uint64_t clack_add_u64(uint64_t a, uint64_t b, const char *file, int line) {
    if (CLACK_UNLIKELY(b > UINT64_MAX - a)) clack_panic("integer overflow in u64 addition", file, line);
    return a + b;
}
static inline uint64_t clack_sub_u64(uint64_t a, uint64_t b, const char *file, int line) {
    if (CLACK_UNLIKELY(b > a)) clack_panic("integer underflow in u64 subtraction", file, line);
    return a - b;
}
static inline uint64_t clack_mul_u64(uint64_t a, uint64_t b, const char *file, int line) {
    if (a != 0 && CLACK_UNLIKELY(b > UINT64_MAX / a)) clack_panic("integer overflow in u64 multiplication", file, line);
    return a * b;
}
#endif
static inline int64_t clack_div_i64(int64_t a, int64_t b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("division by zero", file, line);
    if (CLACK_UNLIKELY(a == INT64_MIN && b == -1)) clack_panic("integer overflow in i64 division", file, line);
    return a / b;
}
static inline int64_t clack_mod_i64(int64_t a, int64_t b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("remainder by zero", file, line);
    if (CLACK_UNLIKELY(a == INT64_MIN && b == -1)) clack_panic("integer overflow in i64 remainder", file, line);
    return a % b;
}
static inline int64_t clack_neg_i64(int64_t a, const char *file, int line) {
    if (CLACK_UNLIKELY(a == INT64_MIN)) clack_panic("integer overflow in i64 negation", file, line);
    return -a;
}
static inline int64_t clack_shl_i64(int64_t a, int64_t s, const char *file, int line) {
    if (CLACK_UNLIKELY(s < 0 || s >= 64)) clack_panic("shift out of range", file, line);
    return (int64_t)((uint64_t)a << (unsigned)s);
}
static inline int64_t clack_shr_i64(int64_t a, int64_t s, const char *file, int line) {
    if (CLACK_UNLIKELY(s < 0 || s >= 64)) clack_panic("shift out of range", file, line);
    return a >> (unsigned)s;
}
static inline uint64_t clack_div_u64(uint64_t a, uint64_t b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("division by zero", file, line);
    return a / b;
}
static inline uint64_t clack_mod_u64(uint64_t a, uint64_t b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("remainder by zero", file, line);
    return a % b;
}

/* i128 and u128, where the C compiler has them */
#if defined(__SIZEOF_INT128__)
__extension__ typedef __int128 clack_i128;
__extension__ typedef unsigned __int128 clack_u128;
#define UINT128_MAX (~(clack_u128)0)
#define INT128_MAX ((clack_i128)(UINT128_MAX >> 1))
#define INT128_MIN (-INT128_MAX - 1)
#define CLACK_WIDE(name, type, op, what) \
static inline type name(type a, type b, const char *file, int line) { \
    type r; \
    if (CLACK_UNLIKELY(op(a, b, &r))) clack_panic(what, file, line); \
    return r; \
}
CLACK_WIDE(clack_add_i128, clack_i128, __builtin_add_overflow, "integer overflow in i128 addition")
CLACK_WIDE(clack_sub_i128, clack_i128, __builtin_sub_overflow, "integer overflow in i128 subtraction")
/* clang calls a function for this that gcc's library, which Linux links, does not have: by the sizes, then the sign. */
static inline bool clack_mul_over_i128(clack_i128 a, clack_i128 b, clack_i128 *r) {
#if defined(__clang__) && !defined(__APPLE__)
    clack_u128 x = a < 0 ? -(clack_u128)a : (clack_u128)a, y = b < 0 ? -(clack_u128)b : (clack_u128)b, m;
    bool below = (a < 0) != (b < 0), over = __builtin_mul_overflow(x, y, &m);
    *r = (clack_i128)(below ? -m : m);
    return over || m > (clack_u128)INT128_MAX + below;
#else
    return __builtin_mul_overflow(a, b, r);
#endif
}
CLACK_WIDE(clack_mul_i128, clack_i128, clack_mul_over_i128, "integer overflow in i128 multiplication")
CLACK_WIDE(clack_add_u128, clack_u128, __builtin_add_overflow, "integer overflow in u128 addition")
CLACK_WIDE(clack_sub_u128, clack_u128, __builtin_sub_overflow, "integer underflow in u128 subtraction")
CLACK_WIDE(clack_mul_u128, clack_u128, __builtin_mul_overflow, "integer overflow in u128 multiplication")
#undef CLACK_WIDE
static inline clack_i128 clack_div_i128(clack_i128 a, clack_i128 b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("division by zero", file, line);
    if (CLACK_UNLIKELY(a == INT128_MIN && b == -1)) clack_panic("integer overflow in i128 division", file, line);
    return a / b;
}
static inline clack_i128 clack_mod_i128(clack_i128 a, clack_i128 b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("remainder by zero", file, line);
    if (CLACK_UNLIKELY(a == INT128_MIN && b == -1)) clack_panic("integer overflow in i128 remainder", file, line);
    return a % b;
}
static inline clack_u128 clack_div_u128(clack_u128 a, clack_u128 b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("division by zero", file, line);
    return a / b;
}
static inline clack_u128 clack_mod_u128(clack_u128 a, clack_u128 b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("remainder by zero", file, line);
    return a % b;
}
clack_i128 clack_pow_i128(clack_i128 a, uint64_t n, const char *file, int line);
clack_u128 clack_pow_u128(clack_u128 a, uint64_t n, const char *file, int line);
#endif

int64_t clack_pow_i64(int64_t a, uint64_t n, const char *file, int line);
uint64_t clack_pow_u64(uint64_t a, uint64_t n, const char *file, int line);

/* Wrapping two's-complement helpers (always well-defined) */
static inline int64_t clack_wrap_add_i64(int64_t a, int64_t b) { return (int64_t)((uint64_t)a + (uint64_t)b); }
static inline int64_t clack_wrap_sub_i64(int64_t a, int64_t b) { return (int64_t)((uint64_t)a - (uint64_t)b); }
static inline int64_t clack_wrap_mul_i64(int64_t a, int64_t b) { return (int64_t)((uint64_t)a * (uint64_t)b); }

/* A pointer that a function of the runtime only uses while it runs: the C compiler may keep what it points to in registers. */
#if defined(__clang__)
  #define CLACK_LENT __attribute__((noescape))
#else
  #define CLACK_LENT
#endif

/* ---- Memory Allocation (OOM-safe) ---- */
typedef struct ClackRoom { void *data; size_t cap; } ClackRoom;
ClackRoom clack_room(void *data, size_t cap, size_t need, size_t width);  /* room for `need` elements, and some to spare */
void *clack_array(size_t count, size_t width);
void *clack_alloc(size_t n);
void *clack_calloc(size_t count, size_t size);
void *clack_realloc(void *ptr, size_t n);
void clack_free(void *ptr);  /* also what malloc gave */

/* ---- What several holders share ----
 * An `Arc` is a pointer to the value; the counts are before it, in the same block. All that hold it strongly have one of the weak ones together. */
#ifndef __cplusplus
typedef struct ClackShare { int64_t strong, weak; } ClackShare;
#define CLACK_SHARE(at) ((ClackShare *)(void *)((char *)(at) - sizeof(ClackShare)))
#define CLACK_SHARE_ALONE INT64_MAX  /* `weak`, while somebody looks whether he is the only one */
static inline void *clack_share_new(size_t n) {
    ClackShare *c = clack_alloc(sizeof *c + n);
    c->strong = c->weak = 1;
    return c + 1;
}
static inline void clack_share_more(void *at) { __atomic_fetch_add(&CLACK_SHARE(at)->strong, 1, __ATOMIC_RELAXED); }
/* One more that does not keep the value. */
static inline void clack_share_seen(void *at) {
    int64_t was = __atomic_load_n(&CLACK_SHARE(at)->weak, __ATOMIC_RELAXED);
    for (;;) {
        if (was == CLACK_SHARE_ALONE) was = __atomic_load_n(&CLACK_SHARE(at)->weak, __ATOMIC_RELAXED);
        else if (__atomic_compare_exchange_n(&CLACK_SHARE(at)->weak, &was, was + 1, true, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return;
    }
}
static inline void clack_share_unseen(void *at) { if (__atomic_fetch_sub(&CLACK_SHARE(at)->weak, 1, __ATOMIC_ACQ_REL) == 1) clack_free(CLACK_SHARE(at)); }
/* True when it was the last that keeps the value: that is to be released, and then clack_share_unseen. */
static inline bool clack_share_less(void *at) { return __atomic_fetch_sub(&CLACK_SHARE(at)->strong, 1, __ATOMIC_ACQ_REL) == 1; }
/* The value is taken out, if nobody else keeps it. */
static inline bool clack_share_take(void *at) { int64_t one = 1; return __atomic_compare_exchange_n(&CLACK_SHARE(at)->strong, &one, 0, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED); }
/* A strong one more, where there still is one. */
static inline bool clack_share_up(void *at) {
    int64_t was = __atomic_load_n(&CLACK_SHARE(at)->strong, __ATOMIC_RELAXED);
    while (was) if (__atomic_compare_exchange_n(&CLACK_SHARE(at)->strong, &was, was + 1, true, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return true;
    return false;
}
static inline size_t clack_share_strong(void *at) { return (size_t)__atomic_load_n(&CLACK_SHARE(at)->strong, __ATOMIC_RELAXED); }
static inline size_t clack_share_weak(void *at) {
    int64_t weak = __atomic_load_n(&CLACK_SHARE(at)->weak, __ATOMIC_RELAXED);
    return weak == CLACK_SHARE_ALONE ? 0 : (size_t)(weak - (clack_share_strong(at) > 0));
}
/* Whether this holder is the only one, strong or weak. Nobody becomes a weak one while it is looked at. */
static inline bool clack_share_sole(void *at) {
    int64_t one = 1;
    if (!__atomic_compare_exchange_n(&CLACK_SHARE(at)->weak, &one, CLACK_SHARE_ALONE, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return false;
    bool sole = __atomic_load_n(&CLACK_SHARE(at)->strong, __ATOMIC_ACQUIRE) == 1;
    __atomic_store_n(&CLACK_SHARE(at)->weak, 1, __ATOMIC_RELEASE);
    return sole;
}
#endif

/* ---- Strings (UTF-8, always NUL-terminated) ----
 * `cap` says who has the bytes: 0 for text that is part of the program (or, for a moment, of something else), which is never freed
 * or written to; anything else is a buffer of its own from malloc, with room for `cap` bytes and the NUL. */
typedef struct ClackString {
    char *data;
    size_t len;
    size_t cap;
} ClackString;

typedef struct ClackStr {
    const char *ptr;
    size_t len;
} ClackStr;

#define CLACK_STR(text, n) ((ClackString){(char *)(text), (n), 0})
static inline ClackString clack_str_new(void) { return CLACK_STR("", 0); }
ClackString clack_str_with_cap(size_t cap);
/* For the messages of a panic: `what: `, and the first lines of a comparison that failed. The last takes the text and stops. */
ClackString clack_fail_with(const char *what, size_t n);
ClackString clack_fail_sides(const char *op, const char *msg, size_t n);
CLACK_NORETURN void clack_panic_sides(const char *op, const char *msg, size_t n, const char *file, int line);  /* without the values */
CLACK_NORETURN void clack_panic_text(ClackString text, const char *file, int line);
ClackString clack_str_from_cstr(const char *s);
void clack_at_thread_end(void (*end)(void *), void *of);  /* the value of a thread_local! is released with its thread */
void clack_thread_ends(void);
bool clack_once_first(int64_t *once);  /* true for the one that is to make the value; every other one waits for it */
void clack_once_done(int64_t *once);
void clack_once_poison(void *once);
void clack_once_reset(int64_t *once);
ClackString clack_str_from_len(const char *s, size_t len);
ClackString clack_str_clone(ClackString s);
/* A NUL-ended text for C. Short slices stay on the stack; an owned text already ends with a NUL that may be read. */
typedef struct ClackCStr {
    const char *p;
    char *heap;
    char room[512];
} ClackCStr;
void clack_cstr_free(char *p);
void clack_cstr_close_ptr(void *p);
bool clack_cstr_open(ClackCStr *c, ClackString s);
static inline void clack_cstr_close(ClackCStr *c) {
    if (c->heap) { clack_cstr_free(c->heap); c->heap = NULL; }
}
/* What C takes for a text: its bytes and the NUL. A NUL inside would cut it short there, so it is refused. */
CLACK_NORETURN void clack_panic(const char *msg, const char *file, int line);
static inline const char *clack_c_str(ClackCStr *c, ClackString s, const char *file, int line) {
    if (!clack_cstr_open(c, s)) clack_panic("a text with a NUL byte cannot be passed to C", file, line);
    return c->p;
}
static inline void clack_str_drop(ClackString *s) {
    if (s->cap) clack_free(s->data);
    s->data = NULL;
    s->len = s->cap = 0;
}
/* Each text has an address, also an empty one: an `Option<String>` is None where there is none (compiler/shared.h). */
static inline ClackString clack_str_some(ClackString s) { return CLACK_UNLIKELY(!s.data) ? CLACK_STR("", 0) : s; }
/* An `Option<String>` whose text was put there first: whether it counts. */
static inline void clack_str_there(ClackString *s, bool is) { if (!is) clack_str_drop(s); else *s = clack_str_some(*s); }
/* The common case is done in place. A string that has to move is given to the runtime and comes back as a value: its address is not
 * known outside of the function that has it. */
ClackString clack_str_pushed(ClackString s, const char *p, size_t len);
static inline void clack_str_push_len(ClackString *s, const char *p, size_t len) {
    if (!len) return;
    size_t n = s->len + len;
    /* n - 1: an empty text that nothing was put into yet has no room, not even for its end. */
    if (CLACK_UNLIKELY(n - 1 >= s->cap || n < len)) { *s = clack_str_pushed(*s, p, len); return; }
    memcpy(s->data + s->len, p, len);
    s->data[n] = 0;
    s->len = n;
}
static inline void clack_str_push_char(ClackString *s, char c) {
    if (CLACK_UNLIKELY(s->len >= s->cap)) { *s = clack_str_pushed(*s, &c, 1); return; }
    s->data[s->len++] = c;
    s->data[s->len] = 0;
}
ClackString clack_str_pushed_rune(ClackString s, uint32_t c);
static inline void clack_str_push_rune(ClackString *s, uint32_t c) {
    if (CLACK_LIKELY(c < 128)) clack_str_push_char(s, (char)c);
    else *s = clack_str_pushed_rune(*s, c);
}
ClackString clack_str_from_char(uint32_t c);
static inline void clack_str_push_str(ClackString *s, ClackString other) { clack_str_push_len(s, other.data, other.len); }
void clack_str_push_further_in(ClackString *s, ClackString text);
void clack_str_own(CLACK_LENT ClackString *s);
/* The room stays. Text of the program (no room of its own) is not written to. */
static inline void clack_str_clear(ClackString *s) {
    if (s->cap) { s->len = 0; s->data[0] = 0; } else *s = clack_str_new();
}
void clack_str_push_cstr(CLACK_LENT ClackString *s, const char *cstr);
void clack_str_push_i64(CLACK_LENT ClackString *s, int64_t v);
void clack_str_push_u64(CLACK_LENT ClackString *s, uint64_t v);
void clack_str_push_f64(CLACK_LENT ClackString *s, double v);
/* Room for n more bytes, and where they go: what is written there counts once clack_str_ends says where it ends. */
ClackString clack_str_roomy(ClackString s, size_t n);
static inline char *clack_str_more(ClackString *s, size_t n) {
    if (CLACK_UNLIKELY(!s->cap || s->cap - s->len < n)) *s = clack_str_roomy(*s, n);
    return s->data + s->len;
}
static inline void clack_str_ends(ClackString *s, char *at) { *at = 0; s->len = (size_t)(at - s->data); }
char *clack_put_i64(char *to, int64_t v);  /* where it ends; there is room for 21 bytes, more than it may be */
char *clack_put_u64(char *to, uint64_t v);
static inline size_t clack_need_u64(uint64_t v) { return v < UINT64_C(100000000000000) ? 14 : 20; }  /* enough for one of these */
static inline size_t clack_need_i64(int64_t v) { return (uint64_t)v < UINT64_C(100000000000000) ? 14 : 21; }
ClackString clack_str_concat(ClackString a, ClackString b);
static inline bool clack_str_eq(ClackString a, ClackString b) {
    return a.len == b.len && (!a.len || !memcmp(a.data, b.data, a.len));
}
/* The order of `total_cmp`: -NaN, -infinity, .. -0.0, 0.0, .. infinity, NaN. */
static inline int clack_total_cmp(double a, double b) {
    int64_t x, y;
    memcpy(&x, &a, sizeof x); memcpy(&y, &b, sizeof y);
    x ^= (int64_t)((uint64_t)(x >> 63) >> 1); y ^= (int64_t)((uint64_t)(y >> 63) >> 1);
    return (x > y) - (x < y);
}
int clack_str_cmp_rest(ClackString a, ClackString b);
static inline int clack_str_cmp(ClackString a, ClackString b) {
#if defined(__clang__) || defined(__GNUC__)
    if (a.len >= 8 && b.len >= 8) {  /* mostly the first eight bytes already say it */
        uint64_t x, y;
        memcpy(&x, a.data, 8); memcpy(&y, b.data, 8);
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        x = __builtin_bswap64(x); y = __builtin_bswap64(y);
#endif
        if (__builtin_expect(x != y, 1)) return x < y ? -1 : 1;
    }
#endif
    return clack_str_cmp_rest(a, b);
}
bool clack_str_contains(ClackString s, ClackString needle);
bool clack_str_starts_with(ClackString s, ClackString prefix);
bool clack_str_ends_with(ClackString s, ClackString suffix);
ClackString clack_str_with_capacity(size_t n);
ClackString clack_str_trim(ClackString s);
ClackString clack_str_trim_start(ClackString s);
ClackString clack_str_trim_end(ClackString s);
/* A part of a text: the bytes stay where they are, and nobody frees them here. There is no zero behind it unless there was one. */
static inline ClackString clack_str_part(ClackString s, size_t from, size_t to) { return CLACK_STR(s.data ? s.data + from : "", to - from); }
ClackString clack_str_trimmed(ClackString s);
ClackString clack_str_trimmed_start(ClackString s);
ClackString clack_str_trimmed_end(ClackString s);
/* `for part in s.split(..)` and `for line in s.lines()`: one part after the other, without a list. The cuts are looked for 64 bytes at a
 * time, and `found` has a bit for each that is left of them. */
typedef struct ClackCut { const char *at, *block, *end; uint64_t found; ClackString by; bool lines, over; } ClackCut;
ClackCut clack_cut(ClackString s, ClackString by);
ClackCut clack_cut_lines(ClackString s);
bool clack_cut_further(ClackCut *c, ClackString *part);
static inline bool clack_cut_next(ClackCut *c, ClackString *part) {
#ifdef __GNUC__
    if (CLACK_LIKELY(c->found)) {
        const char *to = c->block + __builtin_ctzll(c->found), *from = c->at;
        c->found &= c->found - 1; c->at = to + 1;
        *part = CLACK_STR((char *)from, (size_t)(to - from) - (c->lines && to > from && to[-1] == '\r'));
        return true;
    }
#endif
    return clack_cut_further(c, part);
}
struct ClackVec clack_str_split_parts(ClackString s, ClackString delim);
struct ClackVec clack_str_lines_parts(ClackString s);
ClackString clack_str_zero(ClackString s);  /* as it is when there is a zero behind it, else a copy */
void clack_str_fix_utf8(ClackString *s);
ClackString clack_str_to_lower(ClackString s);
ClackString clack_str_to_upper(ClackString s);
ClackString clack_str_replace(ClackString s, ClackString from, ClackString to);
ClackString clack_str_slice(ClackString s, size_t start, size_t end);
/* Whether a character begins or ends there. */
static inline bool clack_str_edge(ClackString s, size_t i) { return i <= s.len && (!i || i == s.len || ((unsigned char)s.data[i] & 0xC0) != 0x80); }
int64_t clack_str_find(ClackString s, ClackString needle);
int64_t clack_str_rfind(ClackString s, ClackString needle);
ClackString clack_str_from_i64(int64_t v);
ClackString clack_str_from_u64(uint64_t v);
#if defined(__SIZEOF_INT128__)
ClackString clack_str_from_i128(clack_i128 v);
ClackString clack_str_from_u128(clack_u128 v);
ClackString clack_str_int_as_wide(clack_u128 v, bool negative, char as, bool plus, bool prefix, bool zeros, const char *fill, char how, size_t width);
#endif
ClackString clack_str_from_f64(double v);
ClackString clack_str_from_f32(float v);
ClackString clack_str_debug_f64(double v);
double clack_f32_wide(float v);
ClackString clack_str_from_bool(bool v);
ClackString clack_str_quoted(ClackString s);
ClackString clack_str_quoted_char(uint32_t c);
bool clack_in_runs(const uint32_t *at, size_t n, const uint8_t *runs, uint32_t c);
#define CLACK_IN_RUNS(t, c) clack_in_runs(t##_at, sizeof t##_at / sizeof *t##_at, t, c)
ClackString clack_str_escape_debug(ClackString s);
/* What stands after the colon in `{:*>+#08.2x}`. `how` is one of < ^ > or 0, `as` one of d x X o b. */
ClackString clack_str_laid_out(ClackString s, const char *fill, char how, size_t width, int64_t most);
ClackString clack_str_int_as(uint64_t v, bool negative, char as, bool plus, bool prefix, bool zeros, const char *fill, char how, size_t width);
ClackString clack_str_exp_as(double v, bool single, char as, int64_t digits, bool plus, bool zeros, const char *fill, char how, size_t width);
ClackString clack_str_f64_as(double v, int64_t digits, bool plus, bool zeros, const char *fill, char how, size_t width);
struct ClackVec clack_str_chars(ClackString s);
bool clack_str_parse_i64(ClackString s, int64_t *out);
bool clack_str_parse_f64(ClackString s, double *out);
bool clack_str_parse_f32(ClackString s, float *out);
ClackString clack_str_fmt(const char *fmt, ...);
#ifdef CLACK_W_DOUBLES  /* clack_wasm.h: what writes a number with a point is only in a module that needs it */
#define clack_str_fmt(...) (CLACK_W_DOUBLES(__VA_ARGS__) ? clack_w_doubles() : (void)0, clack_str_fmt(__VA_ARGS__))
#endif
ClackString clack_str_nfc(ClackString s);

/* ---- Generic Dynamic Vector ---- */
typedef struct ClackVec {
    uint8_t *data;
    size_t len;
    size_t cap;
    size_t elem_size;
} ClackVec;

static inline ClackVec clack_vec_new(size_t elem_size) {
    ClackVec v = {NULL, 0, 0, elem_size};
    return v;
}
static inline ClackVec clack_vec_with_cap(size_t elem_size, size_t cap) {
    ClackVec v = {NULL, 0, cap, elem_size};
    if (cap) v.data = (uint8_t *)clack_array(cap, elem_size);
    return v;
}
static inline void clack_vec_reserve(ClackVec *v, size_t additional) {
    size_t need = v->len + additional;
    if (need < additional) need = (size_t)-1;
    if (need > v->cap) {
        ClackRoom r = clack_room(v->data, v->cap, need, v->elem_size);
        v->data = (uint8_t *)r.data; v->cap = r.cap;
    }
}
static inline void clack_vec_grow(ClackVec *v, size_t elem_size) {  /* room for at least one more */
    ClackRoom r = clack_room(v->data, v->cap, v->len + 1, elem_size);
    v->data = (uint8_t *)r.data; v->cap = r.cap; v->elem_size = elem_size;
}
void clack_vec_push_raw(CLACK_LENT ClackVec *v, const void *elem);
bool clack_vec_pop_raw(CLACK_LENT ClackVec *v, void *out);
void *clack_vec_get_raw(ClackVec *v, size_t idx, const char *file, int line);
void clack_vec_set_raw(CLACK_LENT ClackVec *v, size_t idx, const void *elem, const char *file, int line);
static inline void clack_vec_clear(ClackVec *v) { v->len = 0; }
#if defined(__SIZEOF_INT128__)
void clack_vec_sort_wide(CLACK_LENT ClackVec *v, bool with_sign);
#endif
void clack_vec_sort_num(CLACK_LENT ClackVec *v, int kind);  /* 0 unsigned, 1 signed, 2 floating */
uint64_t clack_hash_bytes(const void *p, size_t n);  /* the same within one run of the program only */
void clack_vec_sort_str(CLACK_LENT ClackVec *v);
void clack_vec_reverse(CLACK_LENT ClackVec *v);
void clack_vec_append(CLACK_LENT ClackVec *v, CLACK_LENT ClackVec *from);
static inline void clack_vec_drop(ClackVec *v) {
    if (v->data) clack_free(v->data);
    v->data = NULL;
    v->len = v->cap = 0;
}
ClackVec clack_vec_clone_raw(ClackVec v);

/* String splitting & joining */
ClackVec clack_str_split(ClackString s, ClackString delim);
ClackVec clack_str_lines(ClackString s);
/* The same in one block of memory: the list, then the text. The strings are not to be taken out, and nothing is to be added. */
ClackVec clack_str_split_packed(ClackString s, ClackString delim);
ClackVec clack_str_lines_packed(ClackString s);
ClackString clack_str_join(ClackVec parts, ClackString sep);
ClackVec clack_str_to_bytes(ClackString s);

/* ---- Ordered Deterministic String-Keyed Map ---- */
typedef struct ClackMapEntry {
    ClackString key;   /* data is NULL where an entry was removed; `cap` is what was worked out from the key, to find it by, or 0 */
    uint64_t here[3];  /* the value, and the key after it, where both are small; else they are in a block of their own, in the same way */
} ClackMapEntry;
/* The value of an entry, which stands before the key. */
#define CLACK_MAP_VAL(entry, type) ((type *)(void *)((entry)->key.data - ((sizeof(type) + 7) & ~(size_t)7)))

typedef struct ClackMap {
    ClackMapEntry *few;      /* the first CLACK_MAP_FEW entries, in the order in which they were added */
    ClackMapEntry **more;    /* and all others: each part has room for twice as many as the one before, and none ever moves */
    size_t len;              /* how many there are */
    size_t cap;
    size_t val_size;
    uint64_t *index;   /* five words for eight slots: a byte of each one's hash, 0 for an empty one; then 4 bytes for each, its entry */
    size_t index_cap;  /* how many slots, a power of two; 0 for small maps */
    size_t used;       /* how far the entries go, with those removed */
    bool sorted;       /* its keys stay in order: a JSON object */
    bool dirty;        /* sorted map has entries added out of order */
    bool apart;        /* an entry has, or had, a block of its own */
    size_t gone;       /* slots that are neither empty nor in use */
} ClackMap;

#define CLACK_MAP_FEW 8
static inline ClackMapEntry *clack_map_entry(const ClackMap *m, size_t i) {
    if (i < CLACK_MAP_FEW) return m->few + i;
    unsigned part = 60 - (unsigned)__builtin_clzll(i);  /* 8..15 are in part 0, 16..31 in part 1 */
    return m->more[part] + (i - ((size_t)CLACK_MAP_FEW << part));
}
uint64_t clack_hash_num(uint64_t n);
ClackMap clack_map_new(size_t val_size);
void clack_map_set_raw(ClackMap *m, ClackString key, const void *val);
void *clack_map_add_raw(ClackMap *m, ClackString key, const void *val);  /* a key that is not in it; where the value is now */
void *clack_map_get_raw(ClackMap *m, ClackString key);
bool clack_map_contains(ClackMap *m, ClackString key);
bool clack_map_remove(ClackMap *m, ClackString key);
ClackVec clack_map_keys(ClackMap *m);
void clack_map_drop(ClackMap *m);

/* ---- RFC 8259 & RFC 8785 Canonical JSON ---- */
typedef enum ClackJsonKind {
    CLACK_JSON_NULL = 0,
    CLACK_JSON_BOOL = 1,
    CLACK_JSON_INT = 2,
    CLACK_JSON_FLOAT = 3,
    CLACK_JSON_STR = 4,
    CLACK_JSON_ARRAY = 5,
    CLACK_JSON_OBJECT = 6
} ClackJsonKind;

typedef struct ClackJson ClackJson;
typedef struct ClackJsonArena ClackJsonArena;

typedef union ClackJsonData { bool b; int64_t i; double f; const char *text; void *block; } ClackJsonData;
struct ClackJson {  /* what the rest of it means: see clack_rt.c. Others read `kind`, `len` and, of a bool or a number, `u` */
    uint64_t kind : 3, alone : 1, loose : 1, root : 1, flat : 1, plain : 1, name : 24, len : 32;
    ClackJsonData u;
};
ClackString clack_json_text(const ClackJson *v);          /* of a text; it lasts as long as v */
ClackString clack_json_key(const ClackJson *v, size_t i); /* the name of the i-th value in an object */
ClackJson *clack_json_at(const ClackJson *v, size_t i);   /* the i-th value in a list or an object that has that many */

/* Set/push take ownership of an independent root. Getters return borrowed
 * children; clone them before transferring ownership to another container. A clone of a large part of what was read or cloned shares it until
 * one of the two changes. */
ClackJson *clack_json_null(void);
ClackJson *clack_json_bool(bool b);
ClackJson *clack_json_int(int64_t i);
ClackJson *clack_json_float(double f);
ClackJson *clack_json_str(ClackString s);
ClackJson *clack_json_array(void);
ClackJson *clack_json_object(void);
void clack_json_array_push(ClackJson *arr, ClackJson *item);
struct ClackVec clack_json_keys(const ClackJson *v);
void clack_json_array_set(ClackJson *arr, size_t idx, ClackJson *item);
void clack_json_object_set(ClackJson *obj, ClackString key, ClackJson *val);
ClackJson *clack_json_object_get(ClackJson *obj, ClackString key);
bool clack_json_object_has(ClackJson *obj, ClackString key);
bool clack_json_object_remove(ClackJson *obj, ClackString key);
size_t clack_json_len(ClackJson *v);
ClackJson *clack_json_array_get(ClackJson *arr, size_t idx);
ClackJson *clack_json_clone(const ClackJson *v);
bool clack_json_eq(const ClackJson *a, const ClackJson *b);
void clack_json_free(ClackJson *v);

/* Parse RFC 8259 JSON; returns NULL on error and fills err_out if non-NULL */
ClackJson *clack_json_parse(ClackString input, ClackString *err_out);
/* Compact JSON */
ClackString clack_json_stringify(const ClackJson *v);
/* Pretty JSON (2-space indent) */
ClackString clack_json_stringify_pretty(const ClackJson *v);
/* Canonical deterministic JSON (sorted object keys, no whitespace, RFC 8785 compatible) */
ClackString clack_json_stringify_canonical(const ClackJson *v);

/* ---- Typed JSON (serde) ---- */
typedef struct ClackJsonOut {
    char *data, *to, *end;  /* `to`: where the next byte goes; behind `end` is room for CLACK_JSON_BEHIND more */
    unsigned depth;
    bool pretty;
    bool wide;      /* a f32 is written as the f64 it is: what `to_value` keeps; and what no Value holds is refused */
    bool fresh;     /* nothing yet since the last `[` or `{` */
    ClackString error;  /* what went wrong, mostly as an `impl Serialize` of the program says */
} ClackJsonOut;
enum { CLACK_JSON_BEHIND = 32 };
static inline size_t clack_jw_len(const ClackJsonOut *o) { return o->data ? (size_t)(o->to - o->data) : 0; }
void clack_jw_more(ClackJsonOut *o, size_t n);
static inline char *clack_jw_room(ClackJsonOut *o, size_t n) {
    if (CLACK_UNLIKELY(!o->data || (size_t)(o->end - o->to) < n)) clack_jw_more(o, n);
    return o->to;
}
static inline void clack_jw_raw(ClackJsonOut *o, const char *s, size_t n) {
    char *to = clack_jw_room(o, n);
    if (n) memcpy(to, s, n);
    o->to = to + n;
}
void clack_jw_lines(ClackJsonOut *o, const char *s, size_t n);
static inline void clack_jw_open(ClackJsonOut *o, char c) { *clack_jw_room(o, 1) = c; ++o->to; ++o->depth; o->fresh = true; }
static inline void clack_jw_item(ClackJsonOut *o) {
    if (CLACK_UNLIKELY(o->pretty)) { clack_jw_lines(o, ",", 1); return; }
    *clack_jw_room(o, 1) = ',';
    o->to += !o->fresh; o->fresh = false;
}
static inline void clack_jw_close(ClackJsonOut *o, char c) {
    if (CLACK_UNLIKELY(o->pretty)) { clack_jw_lines(o, &c, 1); return; }
    *clack_jw_room(o, 1) = c; ++o->to;
    --o->depth; o->fresh = false;
}
/* A name that is known, in quotes, with the brace or the comma before it and the colon: `{"a":` or `,"a":`. */
static inline void clack_jw_name(ClackJsonOut *o, const char *s, size_t n) {
    if (CLACK_UNLIKELY(o->pretty)) { clack_jw_lines(o, s, n); return; }
    clack_jw_raw(o, s, n);
    o->depth += *s == '{';
}
void clack_jw_key(ClackJsonOut *o, ClackString key);
void clack_jw_str(ClackJsonOut *o, ClackString s);
void clack_jw_char(ClackJsonOut *o, uint32_t c);
void clack_jw_i64(ClackJsonOut *o, int64_t v);
void clack_jw_u64(ClackJsonOut *o, uint64_t v);
void clack_jw_wide(ClackJsonOut *o, clack_u128 v, bool with_sign);
void clack_jw_f64(ClackJsonOut *o, double v);
void clack_jw_f32(ClackJsonOut *o, float v);
ClackMapEntry **clack_jw_sorted(const ClackMap *m);
ClackVec clack_map_order(const ClackMap *m);
ClackString clack_jw_done(ClackJsonOut *o);
void clack_map_sort(ClackMap *m);
ClackString clack_json_step(ClackString *path, size_t *at);

typedef struct ClackJsonIn {
    const char *s;
    size_t n, pos;
    unsigned depth;
    bool fresh, list;       /* nothing yet since the last bracket; what is around is a list */
    bool parts;             /* it was put aside, or is no text of a user: errors have no place in it */
    char kind;              /* of the error: 's' syntax, 'e' the end came too soon, 'd' data; 0 while there is none */
    ClackString error;
    size_t line, column, key_end;
    char *scratch;
    size_t scratch_len, scratch_cap;
} ClackJsonIn;
bool clack_jr_error(ClackJsonIn *in, ClackString msg);
bool clack_jr_unexpected(ClackJsonIn *in, const char *expected);
bool clack_jr_null(ClackJsonIn *in);
bool clack_jr_unit(ClackJsonIn *in, const char *expected);
char clack_jr_kind(ClackJsonIn *in);
bool clack_jr_bool(ClackJsonIn *in, bool *out);
bool clack_jr_i64(ClackJsonIn *in, int64_t *out, int64_t low, int64_t high, const char *type);
bool clack_jr_i128(ClackJsonIn *in, clack_i128 *out);
bool clack_jr_u128(ClackJsonIn *in, clack_u128 *out);
bool clack_jr_u64(ClackJsonIn *in, uint64_t *out, uint64_t high, const char *type);
bool clack_jr_wide(ClackJsonIn *in, clack_u128 *out, bool with_sign, const char *type);
bool clack_jr_f64(ClackJsonIn *in, double *out, const char *type);
char clack_jr_any_number(ClackJsonIn *in, uint64_t *u, double *f);
bool clack_jr_text(ClackJsonIn *in, ClackString *out, const char *expected);
bool clack_jr_str(ClackJsonIn *in, ClackString *out);
bool clack_jr_char(ClackJsonIn *in, uint32_t *out);
bool clack_jr_open(ClackJsonIn *in, char c, const char *expected);
bool clack_jr_more(ClackJsonIn *in);
/* Whether there is one more in the list. At its end this goes past the bracket. */
static inline bool clack_jr_next(ClackJsonIn *in) {
    if (in->fresh || in->n - in->pos < 2 || in->s[in->pos] != ',' || (unsigned char)in->s[in->pos + 1] <= ' ' || in->s[in->pos + 1] == ']') return clack_jr_more(in);
    ++in->pos; in->list = true;
    return true;
}
bool clack_jr_key(ClackJsonIn *in, ClackString *key);
/* Whether the next key is this one, `"a":`, written without an escape; then past it. If not, clack_jr_key finds out what there is. */
static inline bool clack_jr_guess(ClackJsonIn *in, const char *key, size_t n) {
    size_t at = in->pos;
    if (in->n - at < n + 2) return false;
    if (!in->fresh) { if (in->s[at] != ',') return false; ++at; at += in->s[at] == ' '; }
    if (memcmp(in->s + at, key, n)) return false;
    in->pos = at + n; in->key_end = in->pos - 1;
    in->fresh = in->list = false;
    return true;
}
bool clack_jr_skip(ClackJsonIn *in);
bool clack_jr_aside(ClackJsonIn *in, ClackString *out);
bool clack_jr_end(ClackJsonIn *in);
bool clack_jr_missing(ClackJsonIn *in, const char *field);
bool clack_jr_twice(ClackJsonIn *in, const char *field);
bool clack_jr_length(ClackJsonIn *in, size_t n, const char *expected);
bool clack_jr_unknown(ClackJsonIn *in, const char *what, ClackString name, const char *known);
ClackJsonIn clack_jr_part(ClackString s);
bool clack_jr_outside(ClackJsonIn *in, ClackString msg);
ClackJsonIn clack_jr_here(const ClackJsonIn *in, ClackString body);
bool clack_jr_joined(ClackJsonIn *in, ClackJsonIn *part, bool ok, bool outside);
void clack_jr_free(ClackJsonIn *in);
bool clack_jr_long(ClackJsonIn *in);
bool clack_jr_no_enum(ClackJsonIn *in);
bool clack_jr_variant(ClackJsonIn *in, ClackString *name);
bool clack_jr_colon(ClackJsonIn *in);
bool clack_jr_end_of_enum(ClackJsonIn *in);
bool clack_jr_tagged(ClackJsonIn *in, ClackString object, const char *tag, const char *content, ClackString *name, ClackString *body, ClackJsonOut *rest);
void clack_jr_without(ClackJsonOut *object, const ClackString *keys, int count);
void clack_jw_spliced(ClackJsonOut *o, ClackJsonOut *from);
ClackString clack_jr_said(ClackJsonIn *in);
void clack_jr_custom(ClackJsonIn *in, ClackString msg, size_t line, size_t column);

/* ---- FIPS 180-4 SHA-256 ---- */
typedef struct ClackSha256Ctx {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t buf[64];
    size_t buflen;
} ClackSha256Ctx;

void clack_sha256_init(ClackSha256Ctx *ctx);
void clack_sha256_update(ClackSha256Ctx *ctx, const uint8_t *data, size_t len);
void clack_sha256_final(ClackSha256Ctx *ctx, uint8_t out[32]);
ClackString clack_sha256_hex(const uint8_t *data, size_t len);
ClackString clack_sha256_str(ClackString s);
ClackString clack_sha256_file(ClackString path, bool *ok_out);

/* ---- Hex & Base64 (RFC 4648) ---- */
ClackString clack_hex_encode(const uint8_t *data, size_t len);
ClackVec clack_hex_decode(ClackString hex, bool *ok_out);
ClackString clack_base64_encode(const uint8_t *data, size_t len);
ClackVec clack_base64_decode(ClackString b64, bool *ok_out);

/* ---- I/O, Filesystem & Path ---- */
ClackString clack_io_read_stdin(void);
void clack_io_print(ClackString s);
void clack_io_println(ClackString s);
void clack_io_eprint(ClackString s);
void clack_io_eprintln(ClackString s);
void clack_io_flush(void);
bool clack_io_read_line(ClackString *out);
bool clack_io_is_tty(void);
bool clack_io_stdout_is_tty(void);
bool clack_io_stderr_is_tty(void);

bool clack_fs_read_to_string(ClackString path, ClackString *out, ClackString *err_out);
bool clack_fs_read_bytes(ClackString path, ClackVec *out, ClackString *err_out);
bool clack_fs_read_range(ClackString path, int64_t offset, int64_t max_bytes, ClackVec *out, ClackString *err_out);
bool clack_fs_write_str(ClackString path, ClackString content, ClackString *err_out);
bool clack_fs_write_atomic(ClackString path, ClackString content, ClackString *err_out);
bool clack_fs_replace_once(ClackString path, ClackString old_text, ClackString new_text, ClackString *err_out);
bool clack_fs_append_str(ClackString path, ClackString content, ClackString *err_out);
bool clack_fs_exists(ClackString path);
bool clack_fs_is_dir(ClackString path);
bool clack_fs_is_file(ClackString path);
bool clack_fs_is_symlink(ClackString path);
bool clack_fs_create_dir_all(ClackString path, ClackString *err_out);
bool clack_fs_remove_file(ClackString path, ClackString *err_out);
bool clack_fs_remove_dir_all(ClackString path, ClackString *err_out);
ClackVec clack_fs_read_dir(ClackString path, bool *ok_out);
bool clack_fs_walk(ClackString path, ClackVec *out, ClackString *err_out);
ClackString clack_fs_failed(const char *what, ClackString path);
static inline ClackString clack_bytes_text(ClackVec v) { return (ClackString){(char *)v.data, v.len, 0}; }
bool clack_fs_copy_file(ClackString src, ClackString dst, ClackString *err_out);
bool clack_fs_rename(ClackString src, ClackString dst, ClackString *err_out);
int64_t clack_fs_file_size(ClackString path);
ClackString clack_fs_canonicalize(ClackString path);

ClackString clack_path_join(ClackString a, ClackString b);
ClackString clack_path_parent(ClackString p);
ClackString clack_path_file_name(ClackString p);
ClackString clack_path_extension(ClackString p);
ClackString clack_path_stem(ClackString p);

/* ---- Environment & Process ---- */
void clack_rt_init(int argc, char **argv);
extern bool clack_heap_system;
/* The program may be built with a sanitizer though this library is not: it has to see every block. */
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define CLACK_WATCHED 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer) || __has_feature(memory_sanitizer)
#define CLACK_WATCHED 1
#endif
#endif
#ifdef CLACK_WATCHED
__attribute__((constructor)) static void clack_heap_is_watched(void) { clack_heap_system = true; }
#endif
void clack_rt_early(int argc, char **argv);  /* what clack_rt_init does, before main */
ClackVec clack_env_args(void);
bool clack_env_var(ClackString key, ClackString *out);
void clack_env_set_var(ClackString key, ClackString val);
ClackString clack_env_current_dir(void);
ClackString clack_env_home_dir(void);
ClackString clack_env_temp_dir(void);
ClackString clack_env_os(void);
ClackString clack_env_arch(void);

typedef struct ClackCmdOutput {
    int64_t exit_code;
    ClackString stdout_str;
    ClackString stderr_str;
    bool ok;
} ClackCmdOutput;

/* The arguments of a test program are those of Rust's: names to look for, --exact, --skip, --ignored, --include-ignored, --list, --nocapture. */
typedef struct { int argc; char **argv; bool json, exact, loud, list, only_ignored, also_ignored, bad, seeded; uint64_t cases, seed, fuzz, threads; const char *replay, *plan; } ClackTestArgs;
ClackTestArgs clack_test_args(int argc, char **argv);
/* 0: not asked for; 1: to be run; 2: only named, as it is marked #[ignore]. */
int clack_test_takes(const ClackTestArgs *asked, const char *path, bool ignored);
/* Tests and benchmarks (clack_check.c). A test with parameters gets them from a ClackDraw. A knob is a number whose range `requires` limits: one
 * of the parameters, or the length of one; a limit says that the sum of some of them, each times `by`, is at most `most`. */
typedef struct ClackDraw ClackDraw;
typedef struct { clack_i128 lo, hi; } ClackKnob;
typedef struct { int n, knob[4]; int by[4]; clack_i128 most; bool real; double fmost; } ClackLimit;
typedef struct { const char *name; int (*run)(ClackDraw *); const char *panics; bool ignored, given, alone, simulated; uint32_t shape; const ClackKnob *knobs; int knob_count; const ClackLimit *limits; int limit_count; } ClackCase;
typedef struct { int64_t lo, hi, count, plan; uint32_t from; int knob; } ClackList;
typedef struct { const char *name; void (*run)(uint64_t); } ClackBench;
/* For a test program with simulated tests (clack_sim.c): whether it was asked for more than one ordinary run, and which test a token is for. */
extern bool clack_check_sim_asked; extern bool (*clack_check_sim_takes)(const char *name);
int clack_check_main(int argc, char **argv, const ClackCase *cases, int count);
int clack_bench_main(int argc, char **argv, const ClackBench *benches, int count);
uint64_t clack_draw(ClackDraw *d, uint64_t most, uint64_t easy);  /* 0 to most; up to `easy` where the value is already deep */
void clack_draw_in(ClackDraw *d);
void clack_draw_out(ClackDraw *d);
clack_i128 clack_draw_int(ClackDraw *d, clack_i128 lo, clack_i128 hi, int knob);
clack_u128 clack_draw_u128(ClackDraw *d);
double clack_draw_float(ClackDraw *d, bool single, int knob);
uint32_t clack_draw_char(ClackDraw *d);
ClackString clack_draw_text(ClackDraw *d, int knob);
struct ClackJson *clack_draw_json(ClackDraw *d);
ClackList clack_draw_list(ClackDraw *d, int knob, int64_t fixed);
bool clack_draw_more(ClackDraw *d, ClackList *l);
bool clack_draw_admit(ClackDraw *d, bool (*admits)(void **), void **args);
bool clack_draw_shows(ClackDraw *d);
void clack_draw_say(const char *name, ClackString shown);
#if defined(__GNUC__) || defined(__clang__)
  #define CLACK_BLACK_BOX(p) __asm__ volatile("" : : "r"(p) : "memory")  /* the C compiler cannot know what happens to it here */
#else
  #define CLACK_BLACK_BOX(p) do { static void *volatile cl_seen; cl_seen = (void *)(p); } while (0)
#endif
ClackCmdOutput clack_proc_run(ClackString program, ClackVec args, ClackString cwd);
ClackCmdOutput clack_proc_run_timeout(ClackString program, ClackVec args, ClackString cwd, int64_t timeout_ms);
ClackCmdOutput clack_proc_run_timeout_stdin(ClackString program, ClackVec args, ClackString cwd, int64_t timeout_ms, ClackString stdin_data);
ClackString clack_proc_run_batch(ClackString cmds_json, int64_t max_parallel);
int64_t clack_proc_shell(ClackString cmd);
ClackCmdOutput clack_proc_sh(ClackString cmd);

/* ---- HTTP / TLS / SSE ---- */
typedef struct ClackHttpResponse {
    int64_t status;
    ClackString body;
    ClackString headers_json;
    ClackString error;
    bool ok; /* Transport success, including HTTP 4xx and 5xx. */
    /* "", "status", "timeout", "connect", "tls", "redirect", "protocol", "too_large", "cancelled", "invalid" or "other". */
    ClackString error_kind;
} ClackHttpResponse;

ClackHttpResponse clack_http_send(ClackString method, ClackString url, ClackString headers_json,
                                  ClackString body, ClackString options_json);

ClackHttpResponse clack_http_request(ClackString method, ClackString url,
                                     ClackString headers_json, ClackString body,
                                     int64_t timeout_ms);
ClackHttpResponse clack_http_get(ClackString url);
ClackHttpResponse clack_http_post_json(ClackString url, ClackString headers_json, ClackString body);
int64_t clack_http_sse_open(ClackString method, ClackString url,
                            ClackString headers_json, ClackString body,
                            int64_t timeout_ms);
bool clack_http_sse_next(int64_t handle, ClackString *out);
bool clack_http_sse_next_event(int64_t handle, ClackString *out_event, ClackString *out_data);
bool clack_http_sse_next_data(int64_t handle, ClackString *out_data);
int64_t clack_http_sse_status(int64_t handle);
ClackString clack_http_sse_headers(int64_t handle);
ClackString clack_http_sse_error(int64_t handle);
void clack_http_sse_close(int64_t handle);

/* ---- TCP & Unix sockets ---- */
int64_t clack_net_tcp_connect(ClackString host, int64_t port, int64_t timeout_ms);
int64_t clack_net_tcp_listen(ClackString host, int64_t port);
int64_t clack_net_tcp_accept(int64_t listener_fd);
int64_t clack_net_unix_connect(ClackString path);
int64_t clack_net_unix_listen(ClackString path);
ClackString clack_net_read(int64_t fd, int64_t max_bytes);
int64_t clack_net_write(int64_t fd, ClackString data);
void clack_net_close(int64_t fd);

/* ---- Threading & synchronization ---- */
typedef int64_t (*ClackThreadFn)(int64_t arg);
int64_t clack_thread_spawn(ClackThreadFn fn, int64_t arg);
int64_t clack_thread_join(int64_t handle);
int64_t clack_thread_available_parallelism(void);

/* ---- Tasks and waiting points (std::task) ----
 * A task is a thread of its own with a small stack. It is stopped only where it waits: the runtime's waiting calls ask
 * clack_stop_ops whether to give up, and compiled code asks after each `.await`. */
typedef struct ClackStopOps {
    bool (*stoppable)(void);   /* whether this thread is a task or has a deadline */
    bool (*stopped)(void);     /* whether it was aborted, or a wait was cut short by the deadline */
    bool (*giving_up)(void);   /* asked before it would block: stopped, or the deadline has passed */
    int (*wake_fd)(void);      /* readable once the task was aborted; -1 where only a deadline can stop */
    int64_t (*left_ms)(void);  /* until the deadline; -1 without one */
    int (*claim)(void);        /* asked before something is taken that is there: 1 yes, 0 no, 2 ask again after `turn` */
    void (*turn)(void);        /* another arm of the same select! is in the middle of something; without a lock held */
    void (*nap)(int64_t ms);
    void (*watch)(void *mutex, void *cond);     /* before locking the mutex */
    void (*unwatch)(void);                      /* after unlocking it */
    bool (*cond_wait)(void *cond, void *mutex, int64_t until_ns); /* false when stopped; until: monotonic, 0 for no end */
    void (*panicked)(char *message);            /* ends the task that panics, and has the message from now on; comes back where there is none */
    void (*holds)(int64_t lock, void (*give)(int64_t), bool taken);  /* a lock that is given back when the task that has it panics */
} ClackStopOps;
extern const ClackStopOps *clack_stop_ops;
#ifndef __cplusplus
/* What a function has at hand that has a `drop`, in a program with tasks: where a task panics, it runs for each, the newest first. */
typedef struct ClackKept { struct ClackKept *up; void *at; void (*end)(void *); } ClackKept;
extern _Thread_local ClackKept *clack_kept;
extern _Thread_local int clack_panicking;  /* this task has panicked, and drops what it holds */
extern _Thread_local int clack_half_done;  /* a `drop` of the program runs, or a list is being sorted: what it works on is not touched after a panic */
/* `list`: where this thread has it, which a function looks up once; NULL where it did not. What is made last goes first, so letting go of
 * one lets go of all that came after it. */
static inline void clack_keep(ClackKept **list, ClackKept *k, void *at, void (*end)(void *)) {
    if (!list) list = &clack_kept;
    *k = (ClackKept){*list, at, end};
    *list = k;
}
static inline void clack_let_go(ClackKept **list, ClackKept *k) { *(list ? list : &clack_kept) = k->up; }
#endif
#if defined(__GNUC__) || defined(__clang__)
#define CLACK_STOP_OPS __atomic_load_n(&clack_stop_ops, __ATOMIC_ACQUIRE)
#else
#define CLACK_STOP_OPS clack_stop_ops
#endif
static inline bool clack_stoppable(void) { const ClackStopOps *o = CLACK_STOP_OPS; return o && o->stoppable(); }
static inline bool clack_stopped(void) { const ClackStopOps *o = CLACK_STOP_OPS; return CLACK_UNLIKELY(o != NULL) && o->stopped(); }
/* For callers without a lock. */
static inline bool clack_claim(void) {
    const ClackStopOps *o = CLACK_STOP_OPS;
    int may = 1;
    while (o && (may = o->claim()) == 2) o->turn();
    return may != 0;
}
/* Waits until fd can be used. False when stopped, or after timeout_ms (-1: no limit). fd -1 only waits. */
bool clack_wait_fd(int fd, bool for_write, int64_t timeout_ms);

typedef struct ClackTaskState ClackTaskState;
typedef struct ClackTask { ClackTaskState *p; } ClackTask;
/* What the runtime has to know of a type that it keeps values of. */
typedef struct ClackOps {
    size_t size;
    void (*drop)(void *value);
    void (*own)(void *value, bool mine);  /* the ends of channels in it go to this thread, or to none; NULL where there can be none */
    void (*clone)(void *to, const void *from);
} ClackOps;
typedef void (*ClackTaskRun)(void *env, void *result);  /* result NULL: it never starts, only release env */
ClackTask clack_task_spawn(ClackTaskRun run, const ClackOps *result, void *env);
ClackTask clack_task_clone(ClackTask t);
void clack_task_drop(ClackTask t);
/* 0: the result was moved to out. 1: it was aborted. 2: the result was taken before. 3: the caller was stopped. 4: it panicked. */
int clack_task_join(ClackTask t, void *out, size_t size);
ClackString clack_task_error(ClackTask t, int why);
/* For join! and select!: an arm that panicked panics here, once all arms are over (`last`). */
void clack_task_output(ClackTask t, void *out, size_t size, bool last);
void clack_task_abort(ClackTask t);
void clack_task_stop(ClackTask t); /* abort, and wait until it has ended */
bool clack_task_is_finished(ClackTask t);
void clack_task_deadline_push(int64_t ms);
bool clack_task_deadline_pop(void);
void clack_task_yield(void);
void clack_task_select_begin(bool in_order);
int64_t clack_task_select_wait(void);

/* ---- Channels of values and semaphores ----
 * An end is one hold on a channel: a sender, a receiver, a semaphore or a permit of one. It is held by one thread at a time; what a
 * task still holds when it panics is released, so that nobody waits for it. A value that is sent or received changes its owner. */
typedef struct ClackEnd ClackEnd;
typedef enum { CLACK_QUEUE, CLACK_ONCE, CLACK_BROADCAST, CLACK_WATCH, CLACK_PERMITS } ClackSyncKind;
typedef enum { CLACK_DONE, CLACK_CLOSED, CLACK_NOT_NOW, CLACK_CUT, CLACK_LAGGED } ClackSyncResult;
/* room: -1 for no limit. first: what a watch holds at the start. */
ClackEnd *clack_sync_open(ClackSyncKind kind, int64_t room, const ClackOps *ops, void *first, ClackEnd **receiver);
ClackEnd *clack_sync_clone(ClackEnd *e);
ClackEnd *clack_sync_subscribe(ClackEnd *e);
void clack_sync_drop(ClackEnd *e);
void clack_sync_own(ClackEnd *e, bool mine);
uint64_t clack_str_number_after(ClackString s, size_t at);  /* 3 of `channel lagged by 3` */
void clack_sync_close(ClackEnd *e);
bool clack_sync_is_closed(ClackEnd *e);
int64_t clack_sync_count(ClackEnd *e, int what);  /* 0: values or permits there, 1: senders, 2: receivers, 3: room */
/* ms: -1 waits, 0 does not. The value stays the caller's unless this is CLACK_DONE. */
int clack_sync_send(ClackEnd *e, void *value, int64_t ms);
int clack_sync_recv(ClackEnd *e, void *out, int64_t ms, uint64_t *lagged);
int clack_sync_changed(ClackEnd *e);              /* watch: until there is a value not seen; a sender: until no one listens */
bool clack_sync_unseen(ClackEnd *e);
void clack_sync_look(ClackEnd *e, void *out, bool seen);
int clack_sync_acquire(ClackEnd *e, int64_t permits, int64_t ms, ClackEnd **permit);
void clack_sync_permits(ClackEnd *e, int64_t more);  /* of a permit: 0 forgets it */
ClackEnd *clack_sync_static(const char *name, int64_t permits);
ClackString clack_sync_error(ClackEnd *e, int why, uint64_t lagged);
bool clack_thread_set_affinity(int64_t core_id);
int64_t clack_atomic_new(int64_t init);
int64_t clack_atomic_load(int64_t id, int64_t order);
void clack_atomic_store(int64_t id, int64_t val, int64_t order);
int64_t clack_atomic_fetch_add(int64_t id, int64_t delta, int64_t order);
bool clack_atomic_cas(int64_t id, int64_t expected, int64_t desired, int64_t order);
void clack_atomic_drop(int64_t id);
extern int clack_test_locks;                      /* the file whose bytes are the locks that tests in other processes see, or -1 */
extern volatile uint64_t *clack_test_waits;       /* counts on while a test waits for one, so that nobody takes it for one that hangs */
int64_t clack_mutex_new(void);
void clack_mutex_lock(int64_t id);
void clack_mutex_unlock(int64_t id);
void clack_mutex_drop(int64_t id);
int64_t clack_chan_new(void);
bool clack_chan_send(int64_t id, ClackString msg);
bool clack_chan_recv(int64_t id, ClackString *out);
bool clack_chan_try_recv(int64_t id, ClackString *out);
bool clack_chan_recv_timeout(int64_t id, int64_t ms, ClackString *out);
void clack_chan_close(int64_t id);
void clack_chan_drop(int64_t id);

/* ---- Time ---- */
int64_t clack_time_unix_secs(void);
int64_t clack_time_unix_ms(void);
int64_t clack_time_monotonic_ns(void);
void clack_time_sleep_ms(int64_t ms);

/* ---- Math ---- */
double clack_math_clamp(double x, double lo, double hi);

/* ---- Regex (linear time, no backtracking; the leftmost-longest match) ---- */
bool clack_regex_is_match(ClackString pattern, ClackString text);
bool clack_regex_find(ClackString pattern, ClackString text, ClackString *out);
ClackVec clack_regex_find_all(ClackString pattern, ClackString text);
bool clack_regex_captures(ClackString pattern, ClackString text, ClackVec *out); /* the whole match, then each group */
ClackString clack_regex_replace_all(ClackString pattern, ClackString text, ClackString repl);


/* ---- Terminal (raw mode, size, key input) ---- */
bool clack_term_raw_enter(void);
void clack_term_raw_exit(void);
int64_t clack_term_cols(void);
int64_t clack_term_rows(void);
ClackString clack_term_read_key(int64_t timeout_ms);

/* ---- Streaming Bidirectional Process Pipes ---- */
int64_t clack_proc_pipe_spawn(ClackString program, ClackVec args, ClackString cwd);
bool clack_proc_pipe_write(int64_t handle, ClackString data);
bool clack_proc_pipe_read_line(int64_t handle, int64_t timeout_ms, ClackString *out);
void clack_proc_pipe_close_stdin(int64_t handle);
int64_t clack_proc_pipe_wait(int64_t handle);
void clack_proc_pipe_kill(int64_t handle);

/* ---- Demand-linked ML, SIMD, FP-state, zero-copy mmap & IPC ---- */
bool clack_float_set_flush_denormals(bool enable);
bool clack_float_get_flush_denormals(void);
float clack_ml_f16_to_f32(uint16_t h);
uint16_t clack_ml_f32_to_f16(float x);
float clack_ml_bf16_to_f32(uint16_t b);
uint16_t clack_ml_f32_to_bf16(float x);
float clack_ml_fp8_e4m3_to_f32(uint8_t v);
uint8_t clack_ml_f32_to_fp8_e4m3(float x);
float clack_ml_fp8_e5m2_to_f32(uint8_t v);
uint8_t clack_ml_f32_to_fp8_e5m2(float x);
float clack_ml_dot_f32(ClackVec a, ClackVec b);
double clack_ml_dot_f64(ClackVec a, ClackVec b);
int64_t clack_ml_dot_i8(ClackVec a, ClackVec b);
float clack_ml_dot_q8_f32(ClackVec w, float scale, ClackVec x);
ClackVec clack_ml_dequant_i8_f32(ClackVec q, float scale, float zero_point);
ClackVec clack_ml_dequant_q4_f32(ClackVec packed, float scale);
ClackVec clack_ml_matmul_f32(ClackVec a, ClackVec b, int64_t m, int64_t k, int64_t n);
ClackVec clack_ml_softmax_f32(ClackVec x);
ClackVec clack_ml_rmsnorm_f32(ClackVec x, ClackVec weight, float eps);
ClackVec clack_ml_gelu_f32(ClackVec x);
ClackVec clack_ml_silu_f32(ClackVec x);
ClackVec clack_ml_bytes_to_f32(ClackVec bytes);
ClackVec clack_ml_f32_to_bytes(ClackVec vals);
int64_t clack_fs_mmap_open(ClackString path);
int64_t clack_fs_mmap_len(int64_t handle);
ClackVec clack_fs_mmap_read_bytes(int64_t handle, int64_t offset, int64_t len);
ClackVec clack_fs_mmap_read_f32(int64_t handle, int64_t byte_offset, int64_t count);
ClackVec clack_fs_mmap_read_f16_as_f32(int64_t handle, int64_t byte_offset, int64_t count);
ClackVec clack_fs_mmap_read_bf16_as_f32(int64_t handle, int64_t byte_offset, int64_t count);
bool clack_fs_mmap_advise(int64_t handle, int64_t mode);
bool clack_fs_mmap_lock(int64_t handle);
void clack_fs_mmap_close(int64_t handle);
int64_t clack_ipc_shm_create(ClackString name, int64_t size_bytes);
int64_t clack_ipc_shm_open(ClackString name);
bool clack_ipc_shm_write(int64_t handle, int64_t offset, ClackVec data);
ClackVec clack_ipc_shm_read(int64_t handle, int64_t offset, int64_t len);
void clack_ipc_shm_close(int64_t handle);
bool clack_ipc_shm_unlink(ClackString name);

/* ---- Demand-linked Metal GPU acceleration with CPU fallback ---- */
bool clack_gpu_available(void);
ClackString clack_gpu_device_name(void);
ClackString clack_gpu_why_not(void);
ClackString clack_gpu_last_device(void);
ClackString clack_gpu_last_error(void);
ClackVec clack_gpu_matmul_f32(ClackVec a, ClackVec b, int64_t m, int64_t k, int64_t n);
bool clack_gpu_matmul_f32_on(ClackVec a, ClackVec b, int64_t m, int64_t k, int64_t n, ClackString mode, ClackVec *out, ClackString *err_out);
int64_t clack_gpu_buf_new(int64_t byte_len);
int64_t clack_gpu_buf_from_f32(ClackVec data);
int64_t clack_gpu_buf_from_bytes(ClackVec data);
int64_t clack_gpu_buf_len(int64_t handle);
ClackVec clack_gpu_buf_read_f32(int64_t handle, int64_t count);
bool clack_gpu_buf_write_f32(int64_t handle, ClackVec data);
ClackVec clack_gpu_buf_read_bytes(int64_t handle, int64_t count);
bool clack_gpu_buf_write_bytes(int64_t handle, ClackVec data);
void clack_gpu_buf_free(int64_t handle);
bool clack_gpu_matmul_buf_f32(int64_t a_buf, int64_t b_buf, int64_t c_buf, int64_t m, int64_t k, int64_t n);
int64_t clack_gpu_kernel_compile(ClackString source, ClackString fn_name);
bool clack_gpu_kernel_dispatch(int64_t kernel, ClackVec buffers, ClackVec params, int64_t threads);
bool clack_gpu_kernel_dispatch_2d(int64_t kernel, ClackVec buffers, ClackVec params, int64_t width, int64_t height);
void clack_gpu_kernel_free(int64_t kernel);

#ifdef __cplusplus
}
#endif
#endif /* CLACK_RT_H */
