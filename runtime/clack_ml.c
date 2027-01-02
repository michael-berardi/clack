/* Clack demand-linked ML, SIMD, FP-state, zero-copy mmap & IPC runtime. Apache-2.0 */
#ifndef _WIN32
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif
#endif
#include "clack_rt.h"
#define free(p) clack_free(p)  /* what comes from clack_alloc is not always malloc's */
#include <math.h>
#include <string.h>

#define ML_REQUIRE(c, msg) do { if (CLACK_UNLIKELY(!(c))) clack_panic((msg), __FILE__, __LINE__); } while (0)

#if defined(__aarch64__) || defined(_M_ARM64)
#include <arm_neon.h>
#define CLACK_ML_NEON 1
#endif
#if (defined(__x86_64__) || defined(_M_X64)) && (defined(__SSE__) || defined(_MSC_VER))
#include <immintrin.h>
#define CLACK_ML_X86 1
#endif

#include <pthread.h>
#ifndef CLACK_OS_WINDOWS
#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__APPLE__) && !defined(__wasm__) && !defined(CLACK_WASI)
#include <dlfcn.h>
#include <limits.h>
typedef void (*ClackSgemmFn)(int, int, int, int, int, int, float, const float *, int, const float *, int, float, float *, int);
static pthread_once_t g_accel_once = PTHREAD_ONCE_INIT;
static ClackSgemmFn g_accel_sgemm = NULL;
static void accel_init_once(void) {
    void *h = dlopen("/System/Library/Frameworks/Accelerate.framework/Accelerate", RTLD_LAZY);
    if (h) g_accel_sgemm = (ClackSgemmFn)dlsym(h, "cblas_sgemm");
}
#endif
#else
#include "clack_win.h"
#endif

/* =========================================================================
 * 1. Hardware Floating-Point Denormal Control (MXCSR FTZ/DAZ, ARM64 FPCR FZ)
 * ========================================================================= */

bool clack_float_set_flush_denormals(bool enable) {
#if defined(CLACK_ML_X86)
    unsigned int mxcsr = _mm_getcsr();
    /* Bit 15 = FTZ (0x8000), Bit 6 = DAZ (0x0040) */
    if (enable) mxcsr |= 0x8040u;
    else mxcsr &= ~0x8040u;
    _mm_setcsr(mxcsr);
    return true;
#elif defined(__aarch64__) && (defined(__clang__) || defined(__GNUC__))
    uint64_t fpcr = 0;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
    /* Bit 24 = FZ (flush-to-zero) */
    if (enable) fpcr |= (UINT64_C(1) << 24);
    else fpcr &= ~(UINT64_C(1) << 24);
    __asm__ __volatile__("msr fpcr, %0" : : "r"(fpcr));
    return true;
#else
    (void)enable;
    return false;
#endif
}

bool clack_float_get_flush_denormals(void) {
#if defined(CLACK_ML_X86)
    unsigned int mxcsr = _mm_getcsr();
    return (mxcsr & 0x8040u) == 0x8040u;
#elif defined(__aarch64__) && (defined(__clang__) || defined(__GNUC__))
    uint64_t fpcr = 0;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
    return (fpcr & (UINT64_C(1) << 24)) != 0;
#else
    return false;
#endif
}

/* =========================================================================
 * 2. Sub-32-bit ML Formats: IEEE-754 f16, Google bf16, OCP FP8 (E4M3 / E5M2)
 * ========================================================================= */

static inline uint32_t f32_to_bits(float x) { uint32_t u; memcpy(&u, &x, 4); return u; }
static inline float bits_to_f32(uint32_t u) { float x; memcpy(&x, &u, 4); return x; }

float clack_ml_f16_to_f32(uint16_t h) {
    uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
    uint32_t exp  = (h >> 10) & 0x1fu;
    uint32_t mant = h & 0x03ffu;
    if (exp == 0) {
        if (mant == 0) return bits_to_f32(sign);
        /* Subnormal f16 -> normal f32 */
        float v = ldexpf((float)mant, -24);
        return sign ? -v : v;
    }
    if (exp == 31) {
        return bits_to_f32(sign | 0x7f800000u | (mant << 13));
    }
    uint32_t f_exp = (exp + 112u) << 23;
    return bits_to_f32(sign | f_exp | (mant << 13));
}

uint16_t clack_ml_f32_to_f16(float x) {
    uint32_t u = f32_to_bits(x);
    uint16_t sign = (uint16_t)((u >> 16) & 0x8000u);
    int32_t  exp  = (int32_t)((u >> 23) & 0xffu) - 127;
    uint32_t mant = u & 0x007fffffu;
    if (exp == 128) {
        if (mant == 0) return (uint16_t)(sign | 0x7c00u);
        return (uint16_t)(sign | 0x7e00u | (uint16_t)(mant >> 13));
    }
    if (exp > 15) return (uint16_t)(sign | 0x7c00u);
    if (exp < -14) {
        if (exp < -25) return sign;
        mant |= 0x00800000u;
        int shift = -14 - exp + 13;
        uint32_t half = 1u << (shift - 1);
        uint32_t rounded = (mant + half - 1u + ((mant >> shift) & 1u)) >> shift;
        return (uint16_t)(sign | (uint16_t)rounded);
    }
    uint32_t rounded = mant + 0x00000fffu + ((mant >> 13) & 1u);
    if (rounded & 0x00800000u) {
        rounded = 0;
        ++exp;
        if (exp > 15) return (uint16_t)(sign | 0x7c00u);
    }
    return (uint16_t)(sign | (uint16_t)((exp + 15) << 10) | (uint16_t)(rounded >> 13));
}

float clack_ml_bf16_to_f32(uint16_t b) {
    return bits_to_f32((uint32_t)b << 16);
}

uint16_t clack_ml_f32_to_bf16(float x) {
    uint32_t u = f32_to_bits(x);
    if ((u & 0x7fffffffu) > 0x7f800000u) return (uint16_t)((u >> 16) | 0x0040u); /* quiet NaN */
    uint32_t lsb = (u >> 16) & 1u;
    u += 0x7fffu + lsb; /* round to nearest even */
    return (uint16_t)(u >> 16);
}

/* OCP FP8 E4M3FN (bias 7, no infinities, 0x7F/0xFF = NaN, max = 448.0) */
float clack_ml_fp8_e4m3_to_f32(uint8_t v) {
    uint32_t sign = (uint32_t)(v & 0x80u) << 24;
    uint32_t exp  = (v >> 3) & 0x0fu;
    uint32_t mant = v & 0x07u;
    if (exp == 15 && mant == 7) return bits_to_f32(sign | 0x7fc00000u);
    if (exp == 0) {
        if (mant == 0) return bits_to_f32(sign);
        float f = ldexpf((float)mant, -9);
        return sign ? -f : f;
    }
    return bits_to_f32(sign | ((exp + 120u) << 23) | (mant << 20));
}

uint8_t clack_ml_f32_to_fp8_e4m3(float x) {
    uint32_t u = f32_to_bits(x);
    uint8_t sign = (uint8_t)((u >> 24) & 0x80u);
    if (isnan(x)) return (uint8_t)(sign | 0x7fu);
    float ax = fabsf(x);
    if (ax >= 448.0f) return (uint8_t)(sign | 0x7eu); /* saturate to max finite 448 */
    if (ax < ldexpf(1.0f, -9) * 0.5f) return sign;
    int32_t exp = (int32_t)((u >> 23) & 0xffu) - 127;
    uint32_t mant = u & 0x007fffffu;
    if (exp < -6) {
        uint32_t m = (uint32_t)lroundf(ldexpf(ax, 9));
        if (m >= 8u) return (uint8_t)(sign | 0x08u);
        return (uint8_t)(sign | (uint8_t)m);
    }
    uint32_t rounded = mant + 0x0007ffffu + ((mant >> 20) & 1u);
    if (rounded & 0x00800000u) {
        rounded = 0;
        ++exp;
    }
    int32_t e = exp + 7;
    uint8_t m = (uint8_t)(rounded >> 20);
    if (e > 15 || (e == 15 && m >= 7)) return (uint8_t)(sign | 0x7eu);
    return (uint8_t)(sign | (uint8_t)(e << 3) | m);
}

/* OCP FP8 E5M2 (bias 15, IEEE-style inf/NaN, max finite = 57344.0) */
float clack_ml_fp8_e5m2_to_f32(uint8_t v) {
    uint32_t sign = (uint32_t)(v & 0x80u) << 24;
    uint32_t exp  = (v >> 2) & 0x1fu;
    uint32_t mant = v & 0x03u;
    if (exp == 0) {
        if (mant == 0) return bits_to_f32(sign);
        float f = ldexpf((float)mant, -16);
        return sign ? -f : f;
    }
    if (exp == 31) return bits_to_f32(sign | 0x7f800000u | (mant << 21));
    return bits_to_f32(sign | ((exp + 112u) << 23) | (mant << 21));
}

uint8_t clack_ml_f32_to_fp8_e5m2(float x) {
    uint32_t u = f32_to_bits(x);
    uint8_t sign = (uint8_t)((u >> 24) & 0x80u);
    int32_t exp = (int32_t)((u >> 23) & 0xffu) - 127;
    uint32_t mant = u & 0x007fffffu;
    if (exp == 128) {
        if (mant == 0) return (uint8_t)(sign | 0x7cu);
        return (uint8_t)(sign | 0x7eu | (uint8_t)((mant >> 21) & 1u));
    }
    if (exp > 15) return (uint8_t)(sign | 0x7cu);
    if (exp < -14) {
        if (exp < -17) return sign;
        uint32_t m = (uint32_t)lroundf(ldexpf(fabsf(x), 16));
        if (m >= 4u) return (uint8_t)(sign | 0x04u);
        return (uint8_t)(sign | (uint8_t)m);
    }
    uint32_t rounded = mant + 0x000fffffu + ((mant >> 21) & 1u);
    if (rounded & 0x00800000u) {
        rounded = 0;
        ++exp;
        if (exp > 15) return (uint8_t)(sign | 0x7cu);
    }
    return (uint8_t)(sign | (uint8_t)((exp + 15) << 2) | (uint8_t)(rounded >> 21));
}

/* =========================================================================
 * 3. SIMD-Accelerated Vector & Neural-Network Kernels
 * ========================================================================= */

float clack_ml_dot_f32(ClackVec a, ClackVec b) {
    ML_REQUIRE(!a.len || a.elem_size == sizeof(float), "dot_f32 requires Vec<f32>");
    ML_REQUIRE(!b.len || b.elem_size == sizeof(float), "dot_f32 requires Vec<f32>");
    size_t n = a.len < b.len ? a.len : b.len;
    if (!n) return 0.0f;
    const float *pa = (const float *)a.data;
    const float *pb = (const float *)b.data;
    size_t i = 0;
#if defined(CLACK_ML_NEON)
    float32x4_t acc0 = vdupq_n_f32(0.0f), acc1 = vdupq_n_f32(0.0f);
    float32x4_t acc2 = vdupq_n_f32(0.0f), acc3 = vdupq_n_f32(0.0f);
    for (; i + 16 <= n; i += 16) {
        acc0 = vfmaq_f32(acc0, vld1q_f32(pa + i),      vld1q_f32(pb + i));
        acc1 = vfmaq_f32(acc1, vld1q_f32(pa + i + 4),  vld1q_f32(pb + i + 4));
        acc2 = vfmaq_f32(acc2, vld1q_f32(pa + i + 8),  vld1q_f32(pb + i + 8));
        acc3 = vfmaq_f32(acc3, vld1q_f32(pa + i + 12), vld1q_f32(pb + i + 12));
    }
    acc0 = vaddq_f32(vaddq_f32(acc0, acc1), vaddq_f32(acc2, acc3));
    for (; i + 4 <= n; i += 4) acc0 = vfmaq_f32(acc0, vld1q_f32(pa + i), vld1q_f32(pb + i));
    float sum = vaddvq_f32(acc0);
#elif defined(CLACK_ML_X86) && defined(__AVX2__)
    __m256 acc0 = _mm256_setzero_ps(), acc1 = _mm256_setzero_ps();
    for (; i + 16 <= n; i += 16) {
        __m256 a0 = _mm256_loadu_ps(pa + i),     b0 = _mm256_loadu_ps(pb + i);
        __m256 a1 = _mm256_loadu_ps(pa + i + 8), b1 = _mm256_loadu_ps(pb + i + 8);
#ifdef __FMA__
        acc0 = _mm256_fmadd_ps(a0, b0, acc0);
        acc1 = _mm256_fmadd_ps(a1, b1, acc1);
#else
        acc0 = _mm256_add_ps(acc0, _mm256_mul_ps(a0, b0));
        acc1 = _mm256_add_ps(acc1, _mm256_mul_ps(a1, b1));
#endif
    }
    acc0 = _mm256_add_ps(acc0, acc1);
    float tmp[8];
    _mm256_storeu_ps(tmp, acc0);
    float sum = (tmp[0] + tmp[1]) + (tmp[2] + tmp[3]) + (tmp[4] + tmp[5]) + (tmp[6] + tmp[7]);
#else
    float sum = 0.0f;
#endif
    for (; i < n; ++i) sum += pa[i] * pb[i];
    return sum;
}

double clack_ml_dot_f64(ClackVec a, ClackVec b) {
    ML_REQUIRE(!a.len || a.elem_size == sizeof(double), "dot_f64 requires Vec<f64>");
    ML_REQUIRE(!b.len || b.elem_size == sizeof(double), "dot_f64 requires Vec<f64>");
    size_t n = a.len < b.len ? a.len : b.len;
    if (!n) return 0.0;
    const double *pa = (const double *)a.data;
    const double *pb = (const double *)b.data;
    size_t i = 0;
#if defined(CLACK_ML_NEON)
    float64x2_t acc0 = vdupq_n_f64(0.0), acc1 = vdupq_n_f64(0.0);
    for (; i + 4 <= n; i += 4) {
        acc0 = vfmaq_f64(acc0, vld1q_f64(pa + i),     vld1q_f64(pb + i));
        acc1 = vfmaq_f64(acc1, vld1q_f64(pa + i + 2), vld1q_f64(pb + i + 2));
    }
    double sum = vaddvq_f64(vaddq_f64(acc0, acc1));
#else
    double sum = 0.0;
#endif
    for (; i < n; ++i) sum += pa[i] * pb[i];
    return sum;
}

int64_t clack_ml_dot_i8(ClackVec a, ClackVec b) {
    ML_REQUIRE(!a.len || a.elem_size == sizeof(int8_t), "dot_i8 requires Vec<i8>");
    ML_REQUIRE(!b.len || b.elem_size == sizeof(int8_t), "dot_i8 requires Vec<i8>");
    size_t n = a.len < b.len ? a.len : b.len;
    if (!n) return 0;
    const int8_t *pa = (const int8_t *)a.data;
    const int8_t *pb = (const int8_t *)b.data;
    int64_t total = 0;
    size_t i = 0;
#if defined(CLACK_ML_NEON)
#if defined(__ARM_FEATURE_DOTPROD)
    /* Process in 16384-element chunks so int32x4_t never overflows. */
    while (i + 16 <= n) {
        size_t chunk_end = i + 16384;
        if (chunk_end > n) chunk_end = n;
        int32x4_t acc0 = vdupq_n_s32(0), acc1 = vdupq_n_s32(0);
        for (; i + 32 <= chunk_end; i += 32) {
            acc0 = vdotq_s32(acc0, vld1q_s8(pa + i),      vld1q_s8(pb + i));
            acc1 = vdotq_s32(acc1, vld1q_s8(pa + i + 16), vld1q_s8(pb + i + 16));
        }
        for (; i + 16 <= chunk_end; i += 16)
            acc0 = vdotq_s32(acc0, vld1q_s8(pa + i), vld1q_s8(pb + i));
        int32x4_t s = vaddq_s32(acc0, acc1);
        total += (int64_t)vgetq_lane_s32(s, 0) + (int64_t)vgetq_lane_s32(s, 1) +
                 (int64_t)vgetq_lane_s32(s, 2) + (int64_t)vgetq_lane_s32(s, 3);
    }
#else
    while (i + 16 <= n) {
        size_t chunk_end = i + 8192;
        if (chunk_end > n) chunk_end = n;
        int32x4_t acc = vdupq_n_s32(0);
        for (; i + 16 <= chunk_end; i += 16) {
            int8x16_t va = vld1q_s8(pa + i), vb = vld1q_s8(pb + i);
            int16x8_t lo = vmull_s8(vget_low_s8(va), vget_low_s8(vb));
            int16x8_t hi = vmull_s8(vget_high_s8(va), vget_high_s8(vb));
            acc = vpadalq_s16(acc, lo);
            acc = vpadalq_s16(acc, hi);
        }
        total += (int64_t)vgetq_lane_s32(acc, 0) + (int64_t)vgetq_lane_s32(acc, 1) +
                 (int64_t)vgetq_lane_s32(acc, 2) + (int64_t)vgetq_lane_s32(acc, 3);
    }
#endif
#elif defined(CLACK_ML_X86) && defined(__AVX2__)
    while (i + 16 <= n) {
        size_t chunk_end = i + 8192;
        if (chunk_end > n) chunk_end = n;
        __m256i acc = _mm256_setzero_si256();
        for (; i + 16 <= chunk_end; i += 16) {
            __m256i va = _mm256_cvtepi8_epi16(_mm_loadu_si128((const __m128i *)(pa + i)));
            __m256i vb = _mm256_cvtepi8_epi16(_mm_loadu_si128((const __m128i *)(pb + i)));
            acc = _mm256_add_epi32(acc, _mm256_madd_epi16(va, vb));
        }
        int32_t tmp[8];
        _mm256_storeu_si256((__m256i *)tmp, acc);
        for (int k = 0; k < 8; ++k) total += tmp[k];
    }
#endif
    for (; i < n; ++i) total += (int64_t)pa[i] * (int64_t)pb[i];
    return total;
}

float clack_ml_dot_q8_f32(ClackVec w, float scale, ClackVec x) {
    ML_REQUIRE(!w.len || w.elem_size == sizeof(int8_t), "dot_q8_f32 requires Vec<i8> weights");
    ML_REQUIRE(!x.len || x.elem_size == sizeof(float), "dot_q8_f32 requires Vec<f32> input");
    size_t n = w.len < x.len ? w.len : x.len;
    if (!n) return 0.0f;
    const int8_t *pw = (const int8_t *)w.data;
    const float  *px = (const float *)x.data;
    size_t i = 0;
#if defined(CLACK_ML_NEON)
    float32x4_t acc0 = vdupq_n_f32(0.0f), acc1 = vdupq_n_f32(0.0f);
    for (; i + 8 <= n; i += 8) {
        int16x8_t w16 = vmovl_s8(vld1_s8(pw + i));
        float32x4_t wf0 = vcvtq_f32_s32(vmovl_s16(vget_low_s16(w16)));
        float32x4_t wf1 = vcvtq_f32_s32(vmovl_s16(vget_high_s16(w16)));
        acc0 = vfmaq_f32(acc0, wf0, vld1q_f32(px + i));
        acc1 = vfmaq_f32(acc1, wf1, vld1q_f32(px + i + 4));
    }
    float sum = vaddvq_f32(vaddq_f32(acc0, acc1));
#elif defined(CLACK_ML_X86) && defined(__AVX2__)
    __m256 acc = _mm256_setzero_ps();
    for (; i + 8 <= n; i += 8) {
        __m256i wi = _mm256_cvtepi8_epi32(_mm_loadl_epi64((const __m128i *)(pw + i)));
        __m256 wf = _mm256_cvtepi32_ps(wi);
        __m256 xv = _mm256_loadu_ps(px + i);
#ifdef __FMA__
        acc = _mm256_fmadd_ps(wf, xv, acc);
#else
        acc = _mm256_add_ps(acc, _mm256_mul_ps(wf, xv));
#endif
    }
    float tmp[8];
    _mm256_storeu_ps(tmp, acc);
    float sum = (tmp[0] + tmp[1]) + (tmp[2] + tmp[3]) + (tmp[4] + tmp[5]) + (tmp[6] + tmp[7]);
#else
    float sum = 0.0f;
#endif
    for (; i < n; ++i) sum += (float)pw[i] * px[i];
    return sum * scale;
}

ClackVec clack_ml_dequant_i8_f32(ClackVec q, float scale, float zero_point) {
    ML_REQUIRE(!q.len || q.elem_size == sizeof(int8_t), "dequant_i8_f32 requires Vec<i8>");
    size_t n = q.len;
    ClackVec out = clack_vec_with_cap(sizeof(float), n);
    out.len = n;
    const int8_t *src = (const int8_t *)q.data;
    float *dst = (float *)out.data;
    size_t i = 0;
#if defined(CLACK_ML_NEON)
    float32x4_t vs = vdupq_n_f32(scale);
    float32x4_t vz = vdupq_n_f32(zero_point);
    for (; i + 8 <= n; i += 8) {
        int16x8_t w16 = vmovl_s8(vld1_s8(src + i));
        float32x4_t f0 = vmulq_f32(vsubq_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(w16))), vz), vs);
        float32x4_t f1 = vmulq_f32(vsubq_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(w16))), vz), vs);
        vst1q_f32(dst + i, f0);
        vst1q_f32(dst + i + 4, f1);
    }
#elif defined(CLACK_ML_X86) && defined(__AVX2__)
    __m256 vs = _mm256_set1_ps(scale);
    __m256 vz = _mm256_set1_ps(zero_point);
    for (; i + 8 <= n; i += 8) {
        __m256 wf = _mm256_cvtepi32_ps(_mm256_cvtepi8_epi32(_mm_loadl_epi64((const __m128i *)(src + i))));
        _mm256_storeu_ps(dst + i, _mm256_mul_ps(_mm256_sub_ps(wf, vz), vs));
    }
#endif
    for (; i < n; ++i) dst[i] = ((float)src[i] - zero_point) * scale;
    return out;
}

/* Packed 4-bit symmetric quantization (low nibble first, biased by -8). */
ClackVec clack_ml_dequant_q4_f32(ClackVec packed, float scale) {
    ML_REQUIRE(!packed.len || packed.elem_size == sizeof(uint8_t), "dequant_q4_f32 requires Vec<u8>");
    size_t bytes = packed.len;
    ML_REQUIRE(bytes <= SIZE_MAX / 2, "dequant_q4_f32 size overflow");
    size_t n = bytes * 2;
    ClackVec out = clack_vec_with_cap(sizeof(float), n);
    out.len = n;
    const uint8_t *src = (const uint8_t *)packed.data;
    float *dst = (float *)out.data;
    for (size_t i = 0; i < bytes; ++i) {
        uint8_t b = src[i];
        dst[2 * i]     = (float)((int)(b & 0x0fu) - 8) * scale;
        dst[2 * i + 1] = (float)((int)(b >> 4) - 8) * scale;
    }
    return out;
}

ClackVec clack_ml_matmul_f32(ClackVec a, ClackVec b, int64_t m, int64_t k, int64_t n) {
    ML_REQUIRE(!a.len || a.elem_size == sizeof(float), "matmul_f32 requires Vec<f32>");
    ML_REQUIRE(!b.len || b.elem_size == sizeof(float), "matmul_f32 requires Vec<f32>");
    if (m <= 0 || k <= 0 || n <= 0) return clack_vec_new(sizeof(float));
    size_t M = (size_t)m, K = (size_t)k, N = (size_t)n;
    ML_REQUIRE(M <= SIZE_MAX / K && K <= SIZE_MAX / N && M <= SIZE_MAX / N, "matmul_f32 size overflow");
    ML_REQUIRE(M * N <= SIZE_MAX / sizeof(float), "matmul_f32 output overflow");
    if (a.len < M * K || b.len < K * N)
        clack_panic("matmul_f32 dimension mismatch", __FILE__, __LINE__);
    ClackVec out = clack_vec_with_cap(sizeof(float), M * N);
    out.len = M * N;
    float *C = (float *)out.data;
    memset(C, 0, M * N * sizeof(float));
    const float *A = (const float *)a.data;
    const float *B = (const float *)b.data;
#if defined(__APPLE__) && !defined(__wasm__) && !defined(CLACK_WASI)
    if (M <= (size_t)INT_MAX && K <= (size_t)INT_MAX && N <= (size_t)INT_MAX && (double)M * (double)K * (double)N >= 4096.0) {
        pthread_once(&g_accel_once, accel_init_once);
        if (g_accel_sgemm) {
            /* CblasRowMajor=101, CblasNoTrans=111 */
            g_accel_sgemm(101, 111, 111, (int)M, (int)N, (int)K, 1.0f, A, (int)K, B, (int)N, 0.0f, C, (int)N);
            return out;
        }
    }
#endif
    /* Cache-friendly i-p-j order with inner SIMD FMA across j. */
    for (size_t i = 0; i < M; ++i) {
        float *ci = C + i * N;
        const float *ai = A + i * K;
        for (size_t p = 0; p < K; ++p) {
            float aip = ai[p];
            const float *bp = B + p * N;
            size_t j = 0;
#if defined(CLACK_ML_NEON)
            float32x4_t va = vdupq_n_f32(aip);
            for (; j + 8 <= N; j += 8) {
                vst1q_f32(ci + j,     vfmaq_f32(vld1q_f32(ci + j),     va, vld1q_f32(bp + j)));
                vst1q_f32(ci + j + 4, vfmaq_f32(vld1q_f32(ci + j + 4), va, vld1q_f32(bp + j + 4)));
            }
            for (; j + 4 <= N; j += 4)
                vst1q_f32(ci + j, vfmaq_f32(vld1q_f32(ci + j), va, vld1q_f32(bp + j)));
#elif defined(CLACK_ML_X86) && defined(__AVX2__)
            __m256 va = _mm256_set1_ps(aip);
            for (; j + 8 <= N; j += 8) {
                __m256 c0 = _mm256_loadu_ps(ci + j);
                __m256 b0 = _mm256_loadu_ps(bp + j);
#ifdef __FMA__
                _mm256_storeu_ps(ci + j, _mm256_fmadd_ps(va, b0, c0));
#else
                _mm256_storeu_ps(ci + j, _mm256_add_ps(c0, _mm256_mul_ps(va, b0)));
#endif
            }
#endif
            for (; j < N; ++j) ci[j] += aip * bp[j];
        }
    }
    return out;
}

ClackVec clack_ml_softmax_f32(ClackVec x) {
    ML_REQUIRE(!x.len || x.elem_size == sizeof(float), "softmax_f32 requires Vec<f32>");
    size_t n = x.len;
    ClackVec out = clack_vec_with_cap(sizeof(float), n);
    out.len = n;
    if (!n) return out;
    const float *src = (const float *)x.data;
    float *dst = (float *)out.data;
    float mx = src[0];
    for (size_t i = 1; i < n; ++i) if (src[i] > mx) mx = src[i];
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        float e = expf(src[i] - mx);
        dst[i] = e;
        sum += (double)e;
    }
    float inv = sum > 0.0 ? (float)(1.0 / sum) : 0.0f;
    for (size_t i = 0; i < n; ++i) dst[i] *= inv;
    return out;
}

ClackVec clack_ml_rmsnorm_f32(ClackVec x, ClackVec weight, float eps) {
    ML_REQUIRE(!x.len || x.elem_size == sizeof(float), "rmsnorm_f32 requires Vec<f32>");
    ML_REQUIRE(!weight.len || weight.elem_size == sizeof(float), "rmsnorm_f32 requires Vec<f32> weight");
    size_t n = x.len;
    if (weight.len < n) clack_panic("rmsnorm_f32 weight length mismatch", __FILE__, __LINE__);
    ClackVec out = clack_vec_with_cap(sizeof(float), n);
    out.len = n;
    if (!n) return out;
    const float *px = (const float *)x.data;
    const float *pw = (const float *)weight.data;
    float *dst = (float *)out.data;
    float ss = clack_ml_dot_f32(x, x);
    float inv_rms = 1.0f / sqrtf(ss / (float)n + eps);
    for (size_t i = 0; i < n; ++i) dst[i] = px[i] * inv_rms * pw[i];
    return out;
}

ClackVec clack_ml_gelu_f32(ClackVec x) {
    ML_REQUIRE(!x.len || x.elem_size == sizeof(float), "gelu_f32 requires Vec<f32>");
    size_t n = x.len;
    ClackVec out = clack_vec_with_cap(sizeof(float), n);
    out.len = n;
    const float *src = (const float *)x.data;
    float *dst = (float *)out.data;
    const float inv_sqrt2 = 0.7071067811865475244f;
    for (size_t i = 0; i < n; ++i) {
        float v = src[i];
        dst[i] = 0.5f * v * (1.0f + erff(v * inv_sqrt2));
    }
    return out;
}

ClackVec clack_ml_silu_f32(ClackVec x) {
    ML_REQUIRE(!x.len || x.elem_size == sizeof(float), "silu_f32 requires Vec<f32>");
    size_t n = x.len;
    ClackVec out = clack_vec_with_cap(sizeof(float), n);
    out.len = n;
    const float *src = (const float *)x.data;
    float *dst = (float *)out.data;
    for (size_t i = 0; i < n; ++i) {
        float v = src[i];
        dst[i] = v / (1.0f + expf(-v));
    }
    return out;
}

ClackVec clack_ml_bytes_to_f32(ClackVec bytes) {
    ML_REQUIRE(!bytes.len || bytes.elem_size == sizeof(uint8_t), "bytes_to_f32 requires Vec<u8>");
    size_t n = bytes.len / 4;
    ClackVec out = clack_vec_with_cap(sizeof(float), n);
    out.len = n;
    if (n) memcpy(out.data, bytes.data, n * 4);
    return out;
}

ClackVec clack_ml_f32_to_bytes(ClackVec vals) {
    ML_REQUIRE(!vals.len || vals.elem_size == sizeof(float), "f32_to_bytes requires Vec<f32>");
    ML_REQUIRE(vals.len <= SIZE_MAX / 4, "f32_to_bytes size overflow");
    size_t n = vals.len * 4;
    ClackVec out = clack_vec_with_cap(1, n);
    out.len = n;
    if (n) memcpy(out.data, vals.data, n);
    return out;
}

/* =========================================================================
 * 4. Zero-Copy Read-Only File Mapping (Single VMA for >64 GiB Weights)
 * ========================================================================= */

#define CLACK_MAX_MMAPS 256

typedef struct {
    bool active;
    bool closing;
    size_t refs;
    const uint8_t *base;
    size_t len;
#ifdef CLACK_OS_WINDOWS
    HANDLE file_h;
    HANDLE map_h;
#else
    int fd;
#endif
} ClackMmapSlot;

static ClackMmapSlot g_mmaps[CLACK_MAX_MMAPS];
static pthread_mutex_t g_mmap_mu = PTHREAD_MUTEX_INITIALIZER;

int64_t clack_fs_mmap_open(ClackString path) {
    ClackCStr path_c;
    if (!path.len || !clack_cstr_open(&path_c, path)) return -1;
#ifdef CLACK_OS_WINDOWS
    clack_cstr_close(&path_c);
    wchar_t *name = win_path(path);
    HANDLE fh = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    clack_free(name);
    if (fh == INVALID_HANDLE_VALUE) return -1;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(fh, &sz) || sz.QuadPart <= 0) { CloseHandle(fh); return -1; }
    HANDLE mh = CreateFileMappingA(fh, NULL, PAGE_READONLY, 0, 0, NULL);
    if (!mh) { CloseHandle(fh); return -1; }
    void *view = MapViewOfFile(mh, FILE_MAP_READ, 0, 0, 0);
    if (!view) { CloseHandle(mh); CloseHandle(fh); return -1; }
    pthread_mutex_lock(&g_mmap_mu);
    for (int i = 0; i < CLACK_MAX_MMAPS; ++i) {
        if (!g_mmaps[i].active) {
            g_mmaps[i] = (ClackMmapSlot){true, false, 0, (const uint8_t *)view, (size_t)sz.QuadPart, fh, mh};
            pthread_mutex_unlock(&g_mmap_mu);
            return (int64_t)(i + 1);
        }
    }
    pthread_mutex_unlock(&g_mmap_mu);
    UnmapViewOfFile(view); CloseHandle(mh); CloseHandle(fh);
    return -1;
#else
    int fd = open(path_c.p, O_RDONLY);
    clack_cstr_close(&path_c);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= 0) { close(fd); return -1; }
    size_t len = (size_t)st.st_size;
    void *base = mmap(NULL, len, PROT_READ, MAP_PRIVATE, fd, 0);
    if (base == MAP_FAILED) { close(fd); return -1; }
    pthread_mutex_lock(&g_mmap_mu);
    int slot = -1;
    for (int i = 0; i < CLACK_MAX_MMAPS; ++i) {
        if (!g_mmaps[i].active) {
            g_mmaps[i] = (ClackMmapSlot){true, false, 0, (const uint8_t *)base, len, fd};
            slot = i;
            break;
        }
    }
    pthread_mutex_unlock(&g_mmap_mu);
    if (slot < 0) { munmap(base, len); close(fd); return -1; }
    return (int64_t)(slot + 1);
#endif
}

static void mmap_destroy_unlocked(ClackMmapSlot s) {
    if (!s.active) return;
#ifdef CLACK_OS_WINDOWS
    UnmapViewOfFile(s.base);
    CloseHandle(s.map_h);
    CloseHandle(s.file_h);
#else
    munmap((void *)s.base, s.len);
    close(s.fd);
#endif
}

static bool mmap_acquire(int64_t handle, const uint8_t **base_out, size_t *len_out) {
    if (handle < 1 || handle > CLACK_MAX_MMAPS) return false;
    pthread_mutex_lock(&g_mmap_mu);
    ClackMmapSlot *s = &g_mmaps[handle - 1];
    bool ok = s->active && !s->closing;
    if (ok) { ++s->refs; *base_out = s->base; *len_out = s->len; }
    pthread_mutex_unlock(&g_mmap_mu);
    return ok;
}

static void mmap_release(int64_t handle) {
    if (handle < 1 || handle > CLACK_MAX_MMAPS) return;
    ClackMmapSlot dead = {0};
    pthread_mutex_lock(&g_mmap_mu);
    ClackMmapSlot *s = &g_mmaps[handle - 1];
    if (s->active && s->refs > 0 && --s->refs == 0 && s->closing) {
        dead = *s;
        *s = (ClackMmapSlot){0};
    }
    pthread_mutex_unlock(&g_mmap_mu);
    mmap_destroy_unlocked(dead);
}

int64_t clack_fs_mmap_len(int64_t handle) {
    const uint8_t *base = NULL; size_t len = 0;
    if (!mmap_acquire(handle, &base, &len)) return -1;
    mmap_release(handle);
    return (int64_t)len;
}

ClackVec clack_fs_mmap_read_bytes(int64_t handle, int64_t offset, int64_t len) {
    const uint8_t *base = NULL; size_t total = 0;
    if (offset < 0 || len <= 0 || !mmap_acquire(handle, &base, &total)) return clack_vec_new(1);
    size_t off = (size_t)offset, n = (size_t)len;
    if (off > total || n > total - off) {
        mmap_release(handle);
        clack_panic("mmap_read_bytes out of bounds", __FILE__, __LINE__);
    }
    ClackVec out = clack_vec_with_cap(1, n);
    out.len = n;
    memcpy(out.data, base + off, n);
    mmap_release(handle);
    return out;
}

ClackVec clack_fs_mmap_read_f32(int64_t handle, int64_t byte_offset, int64_t count) {
    const uint8_t *base = NULL; size_t total = 0;
    if (byte_offset < 0 || count <= 0 || !mmap_acquire(handle, &base, &total)) return clack_vec_new(sizeof(float));
    size_t off = (size_t)byte_offset, n = (size_t)count;
    if (n > SIZE_MAX / 4 || off > total || n * 4 > total - off) {
        mmap_release(handle);
        clack_panic("mmap_read_f32 out of bounds", __FILE__, __LINE__);
    }
    ClackVec out = clack_vec_with_cap(sizeof(float), n);
    out.len = n;
    memcpy(out.data, base + off, n * 4);
    mmap_release(handle);
    return out;
}

ClackVec clack_fs_mmap_read_f16_as_f32(int64_t handle, int64_t byte_offset, int64_t count) {
    const uint8_t *base = NULL; size_t total = 0;
    if (byte_offset < 0 || count <= 0 || !mmap_acquire(handle, &base, &total)) return clack_vec_new(sizeof(float));
    size_t off = (size_t)byte_offset, n = (size_t)count;
    if (n > SIZE_MAX / 2 || off > total || n * 2 > total - off) {
        mmap_release(handle);
        clack_panic("mmap_read_f16_as_f32 out of bounds", __FILE__, __LINE__);
    }
    ClackVec out = clack_vec_with_cap(sizeof(float), n);
    out.len = n;
    float *dst = (float *)out.data;
    const uint8_t *p = base + off;
    for (size_t i = 0; i < n; ++i) {
        uint16_t h;
        memcpy(&h, p + i * 2, 2);
        dst[i] = clack_ml_f16_to_f32(h);
    }
    mmap_release(handle);
    return out;
}

ClackVec clack_fs_mmap_read_bf16_as_f32(int64_t handle, int64_t byte_offset, int64_t count) {
    const uint8_t *base = NULL; size_t total = 0;
    if (byte_offset < 0 || count <= 0 || !mmap_acquire(handle, &base, &total)) return clack_vec_new(sizeof(float));
    size_t off = (size_t)byte_offset, n = (size_t)count;
    if (n > SIZE_MAX / 2 || off > total || n * 2 > total - off) {
        mmap_release(handle);
        clack_panic("mmap_read_bf16_as_f32 out of bounds", __FILE__, __LINE__);
    }
    ClackVec out = clack_vec_with_cap(sizeof(float), n);
    out.len = n;
    float *dst = (float *)out.data;
    const uint8_t *p = base + off;
    for (size_t i = 0; i < n; ++i) {
        uint16_t b;
        memcpy(&b, p + i * 2, 2);
        dst[i] = clack_ml_bf16_to_f32(b);
    }
    mmap_release(handle);
    return out;
}

/* mode: 0=normal, 1=sequential, 2=random, 3=willneed, 4=dontneed */
bool clack_fs_mmap_advise(int64_t handle, int64_t mode) {
    const uint8_t *base = NULL; size_t len = 0;
    if (!mmap_acquire(handle, &base, &len)) return false;
#ifdef CLACK_OS_WINDOWS
    (void)mode;
    bool ok = true;
#else
    int adv = MADV_NORMAL;
    if (mode == 1) adv = MADV_SEQUENTIAL;
    else if (mode == 2) adv = MADV_RANDOM;
    else if (mode == 3) adv = MADV_WILLNEED;
    else if (mode == 4) adv = MADV_DONTNEED;
    bool ok = madvise((void *)base, len, adv) == 0;
#endif
    mmap_release(handle);
    return ok;
}

bool clack_fs_mmap_lock(int64_t handle) {
    const uint8_t *base = NULL; size_t len = 0;
    if (!mmap_acquire(handle, &base, &len)) return false;
#ifdef CLACK_OS_WINDOWS
    bool ok = VirtualLock((void *)base, len) != 0;
#else
    bool ok = mlock(base, len) == 0;
#endif
    mmap_release(handle);
    return ok;
}

void clack_fs_mmap_close(int64_t handle) {
    if (handle < 1 || handle > CLACK_MAX_MMAPS) return;
    ClackMmapSlot dead = {0};
    pthread_mutex_lock(&g_mmap_mu);
    ClackMmapSlot *s = &g_mmaps[handle - 1];
    if (s->active) {
        s->closing = true;
        if (s->refs == 0) {
            dead = *s;
            *s = (ClackMmapSlot){0};
        }
    }
    pthread_mutex_unlock(&g_mmap_mu);
    mmap_destroy_unlocked(dead);
}

/* =========================================================================
 * 5. Shared-Memory IPC (Multiprocess DataLoaders & Tensor Rings)
 * ========================================================================= */

#define CLACK_MAX_SHM 128

typedef struct {
    bool active;
    uint8_t *base;
    size_t len;
#ifdef CLACK_OS_WINDOWS
    HANDLE map_h;
#else
    int fd;
#endif
} ClackShmSlot;

static ClackShmSlot g_shms[CLACK_MAX_SHM];
static pthread_mutex_t g_shm_mu = PTHREAD_MUTEX_INITIALIZER;

static int64_t shm_open_impl(ClackString name, int64_t size_bytes, bool create) {
    if (!name.data || !name.len || memchr(name.data, 0, name.len)) return -1;
    if (create && size_bytes <= 0) return -1;
#ifdef CLACK_OS_WINDOWS
    ClackCStr name_c;
    if (!clack_cstr_open(&name_c, name)) return -1;
    HANDLE mh = create
        ? CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE,
                             (DWORD)((uint64_t)size_bytes >> 32), (DWORD)(size_bytes & 0xffffffffu), name_c.p)
        : OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, name_c.p);
    clack_cstr_close(&name_c);
    if (!mh) return -1;
    void *view = MapViewOfFile(mh, FILE_MAP_ALL_ACCESS, 0, 0, create ? (SIZE_T)size_bytes : 0);
    if (!view) { CloseHandle(mh); return -1; }
    MEMORY_BASIC_INFORMATION mbi;
    size_t len = create ? (size_t)size_bytes : (VirtualQuery(view, &mbi, sizeof mbi) ? mbi.RegionSize : 0);
    pthread_mutex_lock(&g_shm_mu);
    for (int i = 0; i < CLACK_MAX_SHM; ++i) {
        if (!g_shms[i].active) {
            g_shms[i] = (ClackShmSlot){true, (uint8_t *)view, len, mh};
            pthread_mutex_unlock(&g_shm_mu);
            return (int64_t)(i + 1);
        }
    }
    pthread_mutex_unlock(&g_shm_mu);
    UnmapViewOfFile(view); CloseHandle(mh);
    return -1;
#else
    /* Ensure leading '/' for POSIX shm_open */
    char nbuf[256];
    if (name.data[0] == '/') {
        if (name.len >= sizeof(nbuf)) return -1;
        memcpy(nbuf, name.data, name.len);
        nbuf[name.len] = 0;
    } else {
        if (name.len + 2 >= sizeof(nbuf)) return -1;
        nbuf[0] = '/';
        memcpy(nbuf + 1, name.data, name.len);
        nbuf[name.len + 1] = 0;
    }
    int flags = create ? (O_CREAT | O_RDWR) : O_RDWR;
    int fd = shm_open(nbuf, flags, 0600);
    if (fd < 0) return -1;
    size_t len = 0;
    if (create) {
        if (ftruncate(fd, (off_t)size_bytes) != 0) { close(fd); return -1; }
        len = (size_t)size_bytes;
    } else {
        struct stat st;
        if (fstat(fd, &st) != 0 || st.st_size <= 0) { close(fd); return -1; }
        len = (size_t)st.st_size;
    }
    void *base = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (base == MAP_FAILED) { close(fd); return -1; }
    pthread_mutex_lock(&g_shm_mu);
    int slot = -1;
    for (int i = 0; i < CLACK_MAX_SHM; ++i) {
        if (!g_shms[i].active) {
            g_shms[i] = (ClackShmSlot){true, (uint8_t *)base, len, fd};
            slot = i;
            break;
        }
    }
    pthread_mutex_unlock(&g_shm_mu);
    if (slot < 0) { munmap(base, len); close(fd); return -1; }
    return (int64_t)(slot + 1);
#endif
}

int64_t clack_ipc_shm_create(ClackString name, int64_t size_bytes) {
    return shm_open_impl(name, size_bytes, true);
}

int64_t clack_ipc_shm_open(ClackString name) {
    return shm_open_impl(name, 0, false);
}

bool clack_ipc_shm_write(int64_t handle, int64_t offset, ClackVec data) {
    if (handle < 1 || handle > CLACK_MAX_SHM || offset < 0) return false;
    pthread_mutex_lock(&g_shm_mu);
    ClackShmSlot *s = &g_shms[handle - 1];
    bool ok = s->active && (size_t)offset <= s->len && data.len <= s->len - (size_t)offset;
    if (ok && data.len) memcpy(s->base + offset, data.data, data.len);
    pthread_mutex_unlock(&g_shm_mu);
    return ok;
}

ClackVec clack_ipc_shm_read(int64_t handle, int64_t offset, int64_t len) {
    if (handle < 1 || handle > CLACK_MAX_SHM || offset < 0 || len <= 0) return clack_vec_new(1);
    pthread_mutex_lock(&g_shm_mu);
    ClackShmSlot *s = &g_shms[handle - 1];
    bool ok = s->active && (size_t)offset <= s->len && (size_t)len <= s->len - (size_t)offset;
    ClackVec out = ok ? clack_vec_with_cap(1, (size_t)len) : clack_vec_new(1);
    if (ok) {
        out.len = (size_t)len;
        memcpy(out.data, s->base + offset, (size_t)len);
    }
    pthread_mutex_unlock(&g_shm_mu);
    return out;
}

void clack_ipc_shm_close(int64_t handle) {
    if (handle < 1 || handle > CLACK_MAX_SHM) return;
#ifdef CLACK_OS_WINDOWS
    pthread_mutex_lock(&g_shm_mu);
    ClackShmSlot s = g_shms[handle - 1];
    g_shms[handle - 1] = (ClackShmSlot){0};
    pthread_mutex_unlock(&g_shm_mu);
    if (!s.active) return;
    UnmapViewOfFile(s.base);
    CloseHandle(s.map_h);
#else
    pthread_mutex_lock(&g_shm_mu);
    ClackShmSlot s = g_shms[handle - 1];
    g_shms[handle - 1] = (ClackShmSlot){0};
    pthread_mutex_unlock(&g_shm_mu);
    if (!s.active) return;
    munmap(s.base, s.len);
    close(s.fd);
#endif
}

bool clack_ipc_shm_unlink(ClackString name) {
    if (!name.data || !name.len || memchr(name.data, 0, name.len)) return false;
#ifdef CLACK_OS_WINDOWS
    return true;
#else
    char nbuf[256];
    if (name.data[0] == '/') {
        if (name.len >= sizeof(nbuf)) return false;
        memcpy(nbuf, name.data, name.len);
        nbuf[name.len] = 0;
    } else {
        if (name.len + 2 >= sizeof(nbuf)) return false;
        nbuf[0] = '/';
        memcpy(nbuf + 1, name.data, name.len);
        nbuf[name.len + 1] = 0;
    }
    return shm_unlink(nbuf) == 0;
#endif
}
