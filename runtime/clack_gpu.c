/* Clack demand-linked Metal GPU acceleration runtime with automatic CPU fallback. Apache-2.0
 *
 * Pure C11 using dlopen + objc_msgSend on macOS: emits no Objective-C metadata sections,
 * keeps Clack's built-in Mach-O linker working with libSystem-only link dependencies, and
 * compiles to zero-overhead CPU-fallback stubs on Linux, Windows, and WebAssembly. */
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
#define free(p) clack_free(p)
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GPU_REQUIRE(c, msg) do { if (CLACK_UNLIKELY(!(c))) clack_panic((msg), __FILE__, __LINE__); } while (0)

/* Per-thread diagnostics: which device handled the last op, and the last GPU error. */
static _Thread_local char g_tls_last_dev[8] = "";
static _Thread_local char g_tls_last_err[512] = "";

static void set_last_dev(const char *d) {
    if (!d) d = "";
    snprintf(g_tls_last_dev, sizeof(g_tls_last_dev), "%s", d);
}

static void set_last_err(const char *msg) {
    if (!msg) msg = "";
    snprintf(g_tls_last_err, sizeof(g_tls_last_err), "%s", msg);
}

/* CLACK_GPU env policy: 0 = auto (default), 1 = force on, -1 = force off */
static int gpu_env_mode(void) {
    const char *v = getenv("CLACK_GPU");
    if (!v || !*v) return 0;
    if (!strcmp(v, "off") || !strcmp(v, "0") || !strcmp(v, "false") || !strcmp(v, "cpu")) return -1;
    if (!strcmp(v, "on") || !strcmp(v, "1") || !strcmp(v, "true") || !strcmp(v, "gpu")) return 1;
    return 0;
}

static bool validate_matmul_dims(ClackVec a, ClackVec b, int64_t m, int64_t k, int64_t n,
                                 size_t *M_out, size_t *K_out, size_t *N_out, ClackString *err_out) {
    if (a.len && a.elem_size != sizeof(float)) {
        if (err_out) *err_out = clack_str_from_cstr("gpu::matmul_f32 requires Vec<f32> for left matrix");
        return false;
    }
    if (b.len && b.elem_size != sizeof(float)) {
        if (err_out) *err_out = clack_str_from_cstr("gpu::matmul_f32 requires Vec<f32> for right matrix");
        return false;
    }
    if (m < 0 || k < 0 || n < 0) {
        if (err_out) *err_out = clack_str_from_cstr("gpu::matmul_f32 dimensions must be non-negative");
        return false;
    }
    size_t M = (size_t)m, K = (size_t)k, N = (size_t)n;
    if ((K && M > SIZE_MAX / K) || (N && K > SIZE_MAX / N) || (N && M > SIZE_MAX / N) ||
        (M * N > SIZE_MAX / sizeof(float)) || (M * K > SIZE_MAX / sizeof(float)) || (K * N > SIZE_MAX / sizeof(float))) {
        if (err_out) *err_out = clack_str_from_cstr("gpu::matmul_f32 size overflow");
        return false;
    }
    if (a.len < M * K || b.len < K * N) {
        if (err_out) *err_out = clack_str_from_cstr("gpu::matmul_f32 dimension mismatch");
        return false;
    }
    *M_out = M; *K_out = K; *N_out = N;
    return true;
}

ClackString clack_gpu_last_device(void) {
    return clack_str_from_cstr(g_tls_last_dev);
}

ClackString clack_gpu_last_error(void) {
    return clack_str_from_cstr(g_tls_last_err);
}

#if defined(__APPLE__) && !defined(__wasm__) && !defined(CLACK_WASI)

#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>

typedef void *ClackId;
typedef void *ClackSel;
typedef void *ClackClass;
typedef struct { size_t width, height, depth; } ClackMTLSize;

/* MPSDataTypeFloat32 = MPSDataTypeFloatBit (0x10000000) | 32 */
#define CLACK_MPS_F32 0x10000020u
/* MTLResourceStorageModeShared = 0 */
#define CLACK_MTL_SHARED 0u
/* Max size for pooled staging buffers (128 MiB each) */
#define CLACK_GPU_STAGE_MAX (128u * 1024u * 1024u)

static void *(*g_msg)(void) = NULL;
static ClackSel (*g_sel)(const char *) = NULL;
static ClackClass (*g_cls)(const char *) = NULL;
static void *(*g_pool_push)(void) = NULL;
static void (*g_pool_pop)(void *) = NULL;

#define MSG(R, ...) ((R (*)(__VA_ARGS__))g_msg)
#define SEL_OF(s) (g_sel(s))

static pthread_once_t g_metal_once = PTHREAD_ONCE_INIT;
static _Atomic bool g_metal_ready = false;
static _Atomic bool g_metal_inited = false;
static _Atomic int64_t g_metal_pid = 0;
static ClackId g_dev = NULL;
static ClackId g_queue = NULL;
static char g_dev_name[128] = "";
static char g_why_not[128] = "not initialized";

static pthread_once_t g_mps_once = PTHREAD_ONCE_INIT;
static bool g_mps_ready = false;
static ClackClass g_mps_desc_cls = NULL;
static ClackClass g_mps_mat_cls = NULL;
static ClackClass g_mps_mul_cls = NULL;

/* Cached selectors */
static ClackSel s_alloc, s_retain, s_release, s_utf8, s_str_utf8, s_loc_desc;
static ClackSel s_new_queue, s_new_buf_len, s_new_buf_bytes, s_contents;
static ClackSel s_cmd_buf, s_comp_enc, s_set_pso, s_set_buf, s_set_bytes;
static ClackSel s_dispatch_threads, s_end_enc, s_commit, s_wait_done, s_status, s_error;
static ClackSel s_new_lib_src, s_new_fn, s_new_pso, s_max_tpg;
static ClackSel s_mps_desc, s_mps_init_mat, s_mps_init_mul, s_mps_encode;

static ClackId make_nsstr(const char *s) {
    ClackClass c = g_cls("NSString");
    return c ? MSG(ClackId, ClackClass, ClackSel, const char *)(c, s_str_utf8, s ? s : "") : NULL;
}

static void capture_nserror(ClackId err, const char *fallback) {
    if (err && s_loc_desc && s_utf8) {
        ClackId desc = MSG(ClackId, ClackId, ClackSel)(err, s_loc_desc);
        if (desc) {
            const char *utf8 = MSG(const char *, ClackId, ClackSel)(desc, s_utf8);
            if (utf8 && *utf8) { set_last_err(utf8); return; }
        }
    }
    set_last_err(fallback ? fallback : "Metal GPU operation failed");
}

static void metal_init_once(void) {
    g_metal_inited = true;
    g_metal_pid = getpid();
    void *libobjc = dlopen("/usr/lib/libobjc.A.dylib", RTLD_LAZY);
    if (!libobjc) { snprintf(g_why_not, sizeof(g_why_not), "libobjc unavailable"); return; }
    dlopen("/System/Library/Frameworks/Foundation.framework/Foundation", RTLD_LAZY);
    void *metal = dlopen("/System/Library/Frameworks/Metal.framework/Metal", RTLD_LAZY);
    if (!metal) { snprintf(g_why_not, sizeof(g_why_not), "Metal.framework unavailable"); return; }

    g_msg = (void *(*)(void))dlsym(libobjc, "objc_msgSend");
    g_sel = (ClackSel (*)(const char *))dlsym(libobjc, "sel_registerName");
    g_cls = (ClackClass (*)(const char *))dlsym(libobjc, "objc_getClass");
    g_pool_push = (void *(*)(void))dlsym(libobjc, "objc_autoreleasePoolPush");
    g_pool_pop = (void (*)(void *))dlsym(libobjc, "objc_autoreleasePoolPop");
    ClackId (*create_dev)(void) = (ClackId (*)(void))dlsym(metal, "MTLCreateSystemDefaultDevice");
    if (!g_msg || !g_sel || !g_cls || !g_pool_push || !g_pool_pop || !create_dev) {
        snprintf(g_why_not, sizeof(g_why_not), "Metal runtime symbols missing");
        return;
    }

    s_alloc = SEL_OF("alloc");
    s_retain = SEL_OF("retain");
    s_release = SEL_OF("release");
    s_utf8 = SEL_OF("UTF8String");
    s_str_utf8 = SEL_OF("stringWithUTF8String:");
    s_loc_desc = SEL_OF("localizedDescription");
    s_new_queue = SEL_OF("newCommandQueue");
    s_new_buf_len = SEL_OF("newBufferWithLength:options:");
    s_new_buf_bytes = SEL_OF("newBufferWithBytes:length:options:");
    s_contents = SEL_OF("contents");
    s_cmd_buf = SEL_OF("commandBuffer");
    s_comp_enc = SEL_OF("computeCommandEncoder");
    s_set_pso = SEL_OF("setComputePipelineState:");
    s_set_buf = SEL_OF("setBuffer:offset:atIndex:");
    s_set_bytes = SEL_OF("setBytes:length:atIndex:");
    s_dispatch_threads = SEL_OF("dispatchThreads:threadsPerThreadgroup:");
    s_end_enc = SEL_OF("endEncoding");
    s_commit = SEL_OF("commit");
    s_wait_done = SEL_OF("waitUntilCompleted");
    s_status = SEL_OF("status");
    s_error = SEL_OF("error");
    s_new_lib_src = SEL_OF("newLibraryWithSource:options:error:");
    s_new_fn = SEL_OF("newFunctionWithName:");
    s_new_pso = SEL_OF("newComputePipelineStateWithFunction:error:");
    s_max_tpg = SEL_OF("maxTotalThreadsPerThreadgroup");

    void *pool = g_pool_push();
    g_dev = create_dev();
    if (!g_dev) {
        g_pool_pop(pool);
        snprintf(g_why_not, sizeof(g_why_not), "no Metal device");
        return;
    }
    g_queue = MSG(ClackId, ClackId, ClackSel)(g_dev, s_new_queue);
    if (!g_queue) {
        MSG(void, ClackId, ClackSel)(g_dev, s_release);
        g_dev = NULL;
        g_pool_pop(pool);
        snprintf(g_why_not, sizeof(g_why_not), "failed to create Metal command queue");
        return;
    }
    ClackId nstr = MSG(ClackId, ClackId, ClackSel)(g_dev, SEL_OF("name"));
    if (nstr) {
        const char *u = MSG(const char *, ClackId, ClackSel)(nstr, s_utf8);
        if (u) snprintf(g_dev_name, sizeof(g_dev_name), "%s", u);
    }
    g_pool_pop(pool);
    g_why_not[0] = '\0';
    g_metal_ready = true;
}

static bool ensure_metal(const char **why_out) {
    if (gpu_env_mode() < 0) {
        if (why_out) *why_out = "CLACK_GPU=off";
        return false;
    }
    pthread_once(&g_metal_once, metal_init_once);
    if (!g_metal_ready) {
        if (why_out) *why_out = g_why_not;
        return false;
    }
    if (getpid() != g_metal_pid) {
        if (why_out) *why_out = "Metal unavailable in forked child";
        return false;
    }
    if (why_out) *why_out = "";
    return true;
}

static void mps_init_once(void) {
    void *mps = dlopen("/System/Library/Frameworks/MetalPerformanceShaders.framework/MetalPerformanceShaders", RTLD_LAZY);
    if (!mps) return;
    g_mps_desc_cls = g_cls("MPSMatrixDescriptor");
    g_mps_mat_cls = g_cls("MPSMatrix");
    g_mps_mul_cls = g_cls("MPSMatrixMultiplication");
    s_mps_desc = SEL_OF("matrixDescriptorWithRows:columns:rowBytes:dataType:");
    s_mps_init_mat = SEL_OF("initWithBuffer:descriptor:");
    s_mps_init_mul = SEL_OF("initWithDevice:transposeLeft:transposeRight:resultRows:resultColumns:interiorColumns:alpha:beta:");
    s_mps_encode = SEL_OF("encodeToCommandBuffer:leftMatrix:rightMatrix:resultMatrix:");
    g_mps_ready = g_mps_desc_cls && g_mps_mat_cls && g_mps_mul_cls;
}

static bool ensure_mps(const char **why_out) {
    if (!ensure_metal(why_out)) return false;
    pthread_once(&g_mps_once, mps_init_once);
    if (!g_mps_ready) {
        if (why_out) *why_out = "MetalPerformanceShaders unavailable";
        return false;
    }
    return true;
}

/* ---- Handle tables for resident GPU buffers and compiled MSL kernels ---- */

#define GPU_MAX_SLOTS 4096

typedef struct {
    ClackId obj;
    size_t len;
    uint32_t gen;
    bool active;
} GpuBufSlot;

typedef struct {
    ClackId pso;
    size_t max_tpg;
    uint32_t gen;
    bool active;
} GpuKernelSlot;

static GpuBufSlot g_bufs[GPU_MAX_SLOTS];
static GpuKernelSlot g_kernels[GPU_MAX_SLOTS];
static pthread_mutex_t g_tbl_mu = PTHREAD_MUTEX_INITIALIZER;

static int64_t pack_handle(uint32_t gen, uint32_t idx) {
    return (int64_t)(((uint64_t)gen << 20) | (uint64_t)(idx + 1u));
}

static bool unpack_handle(int64_t h, uint32_t *gen_out, uint32_t *idx_out) {
    if (h <= 0) return false;
    uint64_t u = (uint64_t)h;
    uint32_t idx1 = (uint32_t)(u & 0xFFFFFu);
    if (idx1 == 0 || idx1 > GPU_MAX_SLOTS) return false;
    *idx_out = idx1 - 1u;
    *gen_out = (uint32_t)(u >> 20);
    return true;
}

/* Pooled staging buffers for Vec<f32> GEMM (eliminates per-call VM mapping overhead). */
static pthread_mutex_t g_stage_mu = PTHREAD_MUTEX_INITIALIZER;
static ClackId g_stage[3] = {NULL, NULL, NULL};
static size_t g_stage_cap[3] = {0, 0, 0};

static bool get_stage_buf(int slot, size_t need, ClackId *buf_out, bool *owned_out) {
    if (need <= CLACK_GPU_STAGE_MAX) {
        if (!g_stage[slot] || g_stage_cap[slot] < need) {
            size_t alloc_len = need < 4096u ? 4096u : need;
            ClackId nb = MSG(ClackId, ClackId, ClackSel, size_t, size_t)(g_dev, s_new_buf_len, alloc_len, CLACK_MTL_SHARED);
            if (!nb) return false;
            if (g_stage[slot]) MSG(void, ClackId, ClackSel)(g_stage[slot], s_release);
            g_stage[slot] = nb;
            g_stage_cap[slot] = alloc_len;
        }
        *buf_out = g_stage[slot];
        *owned_out = false;
        return true;
    }
    ClackId nb = MSG(ClackId, ClackId, ClackSel, size_t, size_t)(g_dev, s_new_buf_len, need, CLACK_MTL_SHARED);
    if (!nb) return false;
    *buf_out = nb;
    *owned_out = true;
    return true;
}

static bool mps_gemm_buffers(ClackId ba, ClackId bb, ClackId bc, size_t M, size_t K, size_t N) {
    void *pool = g_pool_push();
    ClackId da = MSG(ClackId, ClackClass, ClackSel, size_t, size_t, size_t, uint32_t)(
        g_mps_desc_cls, s_mps_desc, M, K, K * sizeof(float), CLACK_MPS_F32);
    ClackId db = MSG(ClackId, ClackClass, ClackSel, size_t, size_t, size_t, uint32_t)(
        g_mps_desc_cls, s_mps_desc, K, N, N * sizeof(float), CLACK_MPS_F32);
    ClackId dc = MSG(ClackId, ClackClass, ClackSel, size_t, size_t, size_t, uint32_t)(
        g_mps_desc_cls, s_mps_desc, M, N, N * sizeof(float), CLACK_MPS_F32);
    ClackId ma = da ? MSG(ClackId, ClackId, ClackSel, ClackId, ClackId)(
        MSG(ClackId, ClackClass, ClackSel)(g_mps_mat_cls, s_alloc), s_mps_init_mat, ba, da) : NULL;
    ClackId mb = db ? MSG(ClackId, ClackId, ClackSel, ClackId, ClackId)(
        MSG(ClackId, ClackClass, ClackSel)(g_mps_mat_cls, s_alloc), s_mps_init_mat, bb, db) : NULL;
    ClackId mc = dc ? MSG(ClackId, ClackId, ClackSel, ClackId, ClackId)(
        MSG(ClackId, ClackClass, ClackSel)(g_mps_mat_cls, s_alloc), s_mps_init_mat, bc, dc) : NULL;
    ClackId mmul = (ma && mb && mc) ? MSG(ClackId, ClackId, ClackSel, ClackId, uint8_t, uint8_t, size_t, size_t, size_t, double, double)(
        MSG(ClackId, ClackClass, ClackSel)(g_mps_mul_cls, s_alloc), s_mps_init_mul, g_dev, 0, 0, M, N, K, 1.0, 0.0) : NULL;
    bool ok = false;
    if (mmul) {
        ClackId cb = MSG(ClackId, ClackId, ClackSel)(g_queue, s_cmd_buf);
        if (cb) {
            MSG(void, ClackId, ClackSel, ClackId, ClackId, ClackId, ClackId)(mmul, s_mps_encode, cb, ma, mb, mc);
            MSG(void, ClackId, ClackSel)(cb, s_commit);
            MSG(void, ClackId, ClackSel)(cb, s_wait_done);
            unsigned long st = MSG(unsigned long, ClackId, ClackSel)(cb, s_status);
            if (st == 5ul) {
                ClackId err = MSG(ClackId, ClackId, ClackSel)(cb, s_error);
                capture_nserror(err, "Metal MPS matmul execution error");
            } else {
                ok = true;
            }
        } else {
            set_last_err("failed to create Metal command buffer");
        }
    } else {
        set_last_err("failed to allocate MPSMatrixMultiplication objects");
    }
    if (mmul) MSG(void, ClackId, ClackSel)(mmul, s_release);
    if (mc) MSG(void, ClackId, ClackSel)(mc, s_release);
    if (mb) MSG(void, ClackId, ClackSel)(mb, s_release);
    if (ma) MSG(void, ClackId, ClackSel)(ma, s_release);
    g_pool_pop(pool);
    return ok;
}

static bool gpu_matmul_vec_impl(const float *A, const float *B, float *C, size_t M, size_t K, size_t N) {
    const char *why = NULL;
    if (!ensure_mps(&why)) { set_last_err(why); return false; }
    size_t ba_bytes = M * K * sizeof(float);
    size_t bb_bytes = K * N * sizeof(float);
    size_t bc_bytes = M * N * sizeof(float);

    pthread_mutex_lock(&g_stage_mu);
    ClackId ba = NULL, bb = NULL, bc = NULL;
    bool own_a = false, own_b = false, own_c = false;
    bool ok = get_stage_buf(0, ba_bytes, &ba, &own_a) &&
              get_stage_buf(1, bb_bytes, &bb, &own_b) &&
              get_stage_buf(2, bc_bytes, &bc, &own_c);
    if (ok) {
        void *pa = MSG(void *, ClackId, ClackSel)(ba, s_contents);
        void *pb = MSG(void *, ClackId, ClackSel)(bb, s_contents);
        void *pc = MSG(void *, ClackId, ClackSel)(bc, s_contents);
        if (pa && pb && pc) {
            memcpy(pa, A, ba_bytes);
            memcpy(pb, B, bb_bytes);
            ok = mps_gemm_buffers(ba, bb, bc, M, K, N);
            if (ok) memcpy(C, pc, bc_bytes);
        } else {
            ok = false;
            set_last_err("Metal buffer contents unavailable");
        }
    } else {
        set_last_err("failed to allocate Metal staging buffers");
    }
    if (own_a && ba) MSG(void, ClackId, ClackSel)(ba, s_release);
    if (own_b && bb) MSG(void, ClackId, ClackSel)(bb, s_release);
    if (own_c && bc) MSG(void, ClackId, ClackSel)(bc, s_release);
    pthread_mutex_unlock(&g_stage_mu);
    return ok;
}

/* Cost model based on Apple Silicon benchmarks (Accelerate CPU vs pooled MPS):
 * - Warm: MPS + pooled copy beats Accelerate starting around 2.2e9 MACs (n~1300; 2.6x at 2048, 5.2x at 4096).
 * - Cold: Metal init takes ~25-40ms, so first-call auto triggers only when MACs >= 16e9 (n>=2520; saves >60ms at 4096).
 * - CLACK_GPU=on: prefers GPU for any non-trivial matrix (MACs >= 65536). */
static bool should_use_gpu_for_matmul(size_t M, size_t K, size_t N) {
    int env = gpu_env_mode();
    if (env < 0) return false;
    double macs = (double)M * (double)K * (double)N;
    if (env > 0) return macs >= 65536.0;
    if (atomic_load_explicit(&g_metal_inited, memory_order_acquire) && atomic_load_explicit(&g_metal_ready, memory_order_acquire) && (int64_t)getpid() == atomic_load_explicit(&g_metal_pid, memory_order_relaxed)) {
        return macs >= 2.2e9;
    }
    return macs >= 1.6e10;
}

bool clack_gpu_available(void) {
    const char *why = NULL;
    return ensure_metal(&why);
}

ClackString clack_gpu_device_name(void) {
    const char *why = NULL;
    if (!ensure_metal(&why)) return clack_str_new();
    return clack_str_from_cstr(g_dev_name);
}

ClackString clack_gpu_why_not(void) {
    const char *why = NULL;
    if (ensure_metal(&why)) return clack_str_new();
    return clack_str_from_cstr(why ? why : "Metal unavailable");
}

ClackVec clack_gpu_matmul_f32(ClackVec a, ClackVec b, int64_t m, int64_t k, int64_t n) {
    GPU_REQUIRE(!a.len || a.elem_size == sizeof(float), "gpu::matmul_f32 requires Vec<f32>");
    GPU_REQUIRE(!b.len || b.elem_size == sizeof(float), "gpu::matmul_f32 requires Vec<f32>");
    if (m <= 0 || k <= 0 || n <= 0) { set_last_dev("cpu"); return clack_vec_new(sizeof(float)); }
    size_t M = (size_t)m, K = (size_t)k, N = (size_t)n;
    GPU_REQUIRE(M <= SIZE_MAX / K && K <= SIZE_MAX / N && M <= SIZE_MAX / N, "gpu::matmul_f32 size overflow");
    GPU_REQUIRE(M * N <= SIZE_MAX / sizeof(float) && M * K <= SIZE_MAX / sizeof(float) && K * N <= SIZE_MAX / sizeof(float), "gpu::matmul_f32 size overflow");
    if (a.len < M * K || b.len < K * N) clack_panic("gpu::matmul_f32 dimension mismatch", __FILE__, __LINE__);

    if (should_use_gpu_for_matmul(M, K, N)) {
        ClackVec out = clack_vec_with_cap(sizeof(float), M * N);
        out.len = M * N;
        if (gpu_matmul_vec_impl((const float *)a.data, (const float *)b.data, (float *)out.data, M, K, N)) {
            set_last_dev("gpu");
            set_last_err("");
            return out;
        }
        clack_vec_drop(&out);
    }
    set_last_dev("cpu");
    return clack_ml_matmul_f32(a, b, m, k, n);
}

bool clack_gpu_matmul_f32_on(ClackVec a, ClackVec b, int64_t m, int64_t k, int64_t n,
                             ClackString mode, ClackVec *out, ClackString *err_out) {
    size_t M = 0, K = 0, N = 0;
    if (!validate_matmul_dims(a, b, m, k, n, &M, &K, &N, err_out)) return false;

    bool want_gpu = mode.len == 3 && !memcmp(mode.data, "gpu", 3);
    bool want_cpu = mode.len == 3 && !memcmp(mode.data, "cpu", 3);
    bool want_auto = mode.len == 4 && !memcmp(mode.data, "auto", 4);
    if (!want_gpu && !want_cpu && !want_auto) {
        if (err_out) *err_out = clack_str_from_cstr("gpu::matmul_f32_on mode must be \"auto\", \"gpu\", or \"cpu\"");
        return false;
    }

    if (M == 0 || K == 0 || N == 0) {
        if (want_gpu) {
            const char *why = NULL;
            if (!ensure_mps(&why)) {
                if (err_out) *err_out = clack_str_fmt("Metal GPU unavailable: %s", why ? why : "unknown");
                return false;
            }
            set_last_dev("gpu");
        } else {
            set_last_dev("cpu");
        }
        if (out) *out = clack_vec_new(sizeof(float));
        return true;
    }

    if (want_cpu) {
        set_last_dev("cpu");
        if (out) *out = clack_ml_matmul_f32(a, b, m, k, n);
        return true;
    }

    if (want_gpu) {
        const char *why = NULL;
        if (!ensure_mps(&why)) {
            if (err_out) *err_out = clack_str_fmt("Metal GPU unavailable: %s", why ? why : "unknown");
            return false;
        }
        ClackVec res = clack_vec_with_cap(sizeof(float), M * N);
        res.len = M * N;
        if (!gpu_matmul_vec_impl((const float *)a.data, (const float *)b.data, (float *)res.data, M, K, N)) {
            clack_vec_drop(&res);
            if (err_out) *err_out = clack_str_from_cstr(g_tls_last_err[0] ? g_tls_last_err : "Metal GPU matmul failed");
            return false;
        }
        set_last_dev("gpu");
        set_last_err("");
        if (out) *out = res; else clack_vec_drop(&res);
        return true;
    }

    /* Auto mode: GPU if cost model wins, clean CPU fallback otherwise. */
    ClackVec res = clack_gpu_matmul_f32(a, b, m, k, n);
    if (out) *out = res; else clack_vec_drop(&res);
    return true;
}

/* ---- Resident Unified-Memory GPU Buffers ---- */

static int64_t alloc_buf_slot(ClackId mtl_buf, size_t byte_len) {
    pthread_mutex_lock(&g_tbl_mu);
    for (uint32_t i = 0; i < GPU_MAX_SLOTS; ++i) {
        if (!g_bufs[i].active) {
            g_bufs[i].gen = (g_bufs[i].gen + 1u) & 0x7FFFFFFFu;
            if (g_bufs[i].gen == 0) g_bufs[i].gen = 1u;
            g_bufs[i].obj = mtl_buf;
            g_bufs[i].len = byte_len;
            g_bufs[i].active = true;
            int64_t h = pack_handle(g_bufs[i].gen, i);
            pthread_mutex_unlock(&g_tbl_mu);
            return h;
        }
    }
    pthread_mutex_unlock(&g_tbl_mu);
    MSG(void, ClackId, ClackSel)(mtl_buf, s_release);
    set_last_err("too many open GPU buffers (max 4096)");
    return 0;
}

static bool lookup_buf_locked(int64_t h, ClackId *obj_out, size_t *len_out) {
    uint32_t gen = 0, idx = 0;
    if (!unpack_handle(h, &gen, &idx)) return false;
    if (!g_bufs[idx].active || g_bufs[idx].gen != gen) return false;
    if (obj_out) *obj_out = g_bufs[idx].obj;
    if (len_out) *len_out = g_bufs[idx].len;
    return true;
}

int64_t clack_gpu_buf_new(int64_t byte_len) {
    const char *why = NULL;
    if (!ensure_metal(&why)) { set_last_err(why); return 0; }
    if (byte_len <= 0) { set_last_err("gpu::buf_new requires byte_len > 0"); return 0; }
    void *pool = g_pool_push();
    ClackId b = MSG(ClackId, ClackId, ClackSel, size_t, size_t)(g_dev, s_new_buf_len, (size_t)byte_len, CLACK_MTL_SHARED);
    g_pool_pop(pool);
    if (!b) { set_last_err("failed to allocate Metal buffer"); return 0; }
    set_last_err("");
    return alloc_buf_slot(b, (size_t)byte_len);
}

static int64_t gpu_buf_from_raw(ClackVec data, size_t elem, const char *who) {
    GPU_REQUIRE(!data.len || data.elem_size == elem, who);
    const char *why = NULL;
    if (!ensure_metal(&why)) { set_last_err(why); return 0; }
    if (!data.len || data.len > SIZE_MAX / elem) { set_last_err(who); return 0; }
    size_t bytes = data.len * elem;
    void *pool = g_pool_push();
    ClackId buf = MSG(ClackId, ClackId, ClackSel, const void *, unsigned long, unsigned long)(
        g_dev, s_new_buf_bytes, data.data, (unsigned long)bytes, 0UL);
    g_pool_pop(pool);
    if (!buf) { set_last_err("Metal buffer upload failed"); return 0; }
    return alloc_buf_slot(buf, bytes);
}

int64_t clack_gpu_buf_from_f32(ClackVec data) { return gpu_buf_from_raw(data, sizeof(float), "gpu::buf_from_f32"); }
int64_t clack_gpu_buf_from_bytes(ClackVec data) { return gpu_buf_from_raw(data, 1, "gpu::buf_from_bytes"); }

int64_t clack_gpu_buf_len(int64_t handle) {
    size_t len = 0;
    pthread_mutex_lock(&g_tbl_mu);
    bool ok = lookup_buf_locked(handle, NULL, &len);
    pthread_mutex_unlock(&g_tbl_mu);
    return ok ? (int64_t)len : 0;
}

static ClackVec gpu_buf_read_raw(int64_t handle, int64_t count, size_t elem) {
    ClackVec out = clack_vec_new(elem);
    const char *why = NULL;
    if (!ensure_metal(&why)) { set_last_err(why); return out; }
    if (count <= 0) return out;
    ClackId obj = NULL; size_t len = 0;
    pthread_mutex_lock(&g_tbl_mu);
    bool ok = lookup_buf_locked(handle, &obj, &len);
    if (ok) MSG(ClackId, ClackId, ClackSel)(obj, s_retain);
    pthread_mutex_unlock(&g_tbl_mu);
    if (ok) {
        size_t max_n = len / elem;
        size_t n = (size_t)count < max_n ? (size_t)count : max_n;
        void *ptr = MSG(void *, ClackId, ClackSel)(obj, s_contents);
        if (ptr && n) {
            clack_vec_drop(&out);
            out = clack_vec_with_cap(elem, n);
            out.len = n;
            memcpy(out.data, ptr, n * elem);
        }
        MSG(void, ClackId, ClackSel)(obj, s_release);
    } else {
        set_last_err("invalid GPU buffer handle");
    }
    return out;
}

static bool gpu_buf_write_raw(int64_t handle, ClackVec data, size_t elem, const char *who) {
    GPU_REQUIRE(!data.len || data.elem_size == elem, who);
    const char *why = NULL;
    if (!ensure_metal(&why)) { set_last_err(why); return false; }
    if (data.len > SIZE_MAX / elem) { set_last_err("gpu buffer size overflow"); return false; }
    size_t bytes = data.len * elem;
    ClackId obj = NULL; size_t len = 0;
    pthread_mutex_lock(&g_tbl_mu);
    bool ok = lookup_buf_locked(handle, &obj, &len);
    if (ok) MSG(ClackId, ClackId, ClackSel)(obj, s_retain);
    pthread_mutex_unlock(&g_tbl_mu);
    if (!ok) { set_last_err("invalid GPU buffer handle"); return false; }
    if (bytes > len) { ok = false; set_last_err("gpu buffer write exceeds length"); }
    else if (bytes) {
        void *ptr = MSG(void *, ClackId, ClackSel)(obj, s_contents);
        if (ptr) memcpy(ptr, data.data, bytes);
        else { ok = false; set_last_err("Metal buffer contents unavailable"); }
    }
    MSG(void, ClackId, ClackSel)(obj, s_release);
    return ok;
}

ClackVec clack_gpu_buf_read_f32(int64_t handle, int64_t count) { return gpu_buf_read_raw(handle, count, sizeof(float)); }
bool clack_gpu_buf_write_f32(int64_t handle, ClackVec data) { return gpu_buf_write_raw(handle, data, sizeof(float), "gpu::buf_write_f32"); }
ClackVec clack_gpu_buf_read_bytes(int64_t handle, int64_t count) { return gpu_buf_read_raw(handle, count, 1); }
bool clack_gpu_buf_write_bytes(int64_t handle, ClackVec data) { return gpu_buf_write_raw(handle, data, 1, "gpu::buf_write_bytes"); }

void clack_gpu_buf_free(int64_t handle) {
    const char *why = NULL;
    if (!ensure_metal(&why)) return;
    uint32_t gen = 0, idx = 0;
    if (!unpack_handle(handle, &gen, &idx)) return;
    ClackId obj = NULL;
    pthread_mutex_lock(&g_tbl_mu);
    if (g_bufs[idx].active && g_bufs[idx].gen == gen) {
        obj = g_bufs[idx].obj;
        g_bufs[idx].obj = NULL;
        g_bufs[idx].len = 0;
        g_bufs[idx].active = false;
    }
    pthread_mutex_unlock(&g_tbl_mu);
    if (obj) {
        void *pool = g_pool_push();
        MSG(void, ClackId, ClackSel)(obj, s_release);
        g_pool_pop(pool);
    }
}

bool clack_gpu_matmul_buf_f32(int64_t a_buf, int64_t b_buf, int64_t c_buf, int64_t m, int64_t k, int64_t n) {
    const char *why = NULL;
    if (!ensure_mps(&why)) { set_last_err(why); return false; }
    if (m <= 0 || k <= 0 || n <= 0) { set_last_err("gpu::matmul_buf_f32 requires positive dimensions"); return false; }
    size_t M = (size_t)m, K = (size_t)k, N = (size_t)n;
    if (M > SIZE_MAX / K || K > SIZE_MAX / N || M > SIZE_MAX / N ||
        M * K > SIZE_MAX / sizeof(float) || K * N > SIZE_MAX / sizeof(float) || M * N > SIZE_MAX / sizeof(float)) {
        set_last_err("gpu::matmul_buf_f32 size overflow");
        return false;
    }
    ClackId ba = NULL, bb = NULL, bc = NULL;
    size_t la = 0, lb = 0, lc = 0;
    pthread_mutex_lock(&g_tbl_mu);
    bool ok = lookup_buf_locked(a_buf, &ba, &la) &&
              lookup_buf_locked(b_buf, &bb, &lb) &&
              lookup_buf_locked(c_buf, &bc, &lc);
    if (ok) {
        MSG(ClackId, ClackId, ClackSel)(ba, s_retain);
        MSG(ClackId, ClackId, ClackSel)(bb, s_retain);
        MSG(ClackId, ClackId, ClackSel)(bc, s_retain);
    }
    pthread_mutex_unlock(&g_tbl_mu);
    if (!ok) { set_last_err("invalid GPU buffer handle in matmul_buf_f32"); return false; }
    bool ran = false;
    if (la < M * K * sizeof(float) || lb < K * N * sizeof(float) || lc < M * N * sizeof(float)) {
        set_last_err("GPU buffer too small for matmul_buf_f32 dimensions");
    } else {
        ran = mps_gemm_buffers(ba, bb, bc, M, K, N);
        if (ran) { set_last_dev("gpu"); set_last_err(""); }
    }
    MSG(void, ClackId, ClackSel)(ba, s_release);
    MSG(void, ClackId, ClackSel)(bb, s_release);
    MSG(void, ClackId, ClackSel)(bc, s_release);
    return ran;
}

/* ---- Custom Metal Shading Language (MSL) Compute Kernels ---- */

int64_t clack_gpu_kernel_compile(ClackString source, ClackString fn_name) {
    const char *why = NULL;
    if (!ensure_metal(&why)) { set_last_err(why); return 0; }
    if (!source.len || !fn_name.len) { set_last_err("gpu::kernel_compile requires non-empty source and function name"); return 0; }
    ClackCStr src_c, fn_c;
    clack_cstr_open(&src_c, source);
    clack_cstr_open(&fn_c, fn_name);
    void *pool = g_pool_push();
    ClackId err = NULL;
    ClackId lib = MSG(ClackId, ClackId, ClackSel, ClackId, ClackId, ClackId *)(
        g_dev, s_new_lib_src, make_nsstr(src_c.p), NULL, &err);
    ClackId pso = NULL;
    size_t max_tpg = 256;
    if (!lib) {
        capture_nserror(err, "Metal shader compilation failed");
    } else {
        ClackId fn = MSG(ClackId, ClackId, ClackSel, ClackId)(lib, s_new_fn, make_nsstr(fn_c.p));
        if (!fn) {
            set_last_err("Metal kernel function not found in shader source");
        } else {
            err = NULL;
            pso = MSG(ClackId, ClackId, ClackSel, ClackId, ClackId *)(g_dev, s_new_pso, fn, &err);
            if (!pso) {
                capture_nserror(err, "failed to create Metal compute pipeline state");
            } else {
                max_tpg = MSG(size_t, ClackId, ClackSel)(pso, s_max_tpg);
                if (max_tpg == 0) max_tpg = 256;
            }
            MSG(void, ClackId, ClackSel)(fn, s_release);
        }
        MSG(void, ClackId, ClackSel)(lib, s_release);
    }
    g_pool_pop(pool);
    clack_cstr_close(&fn_c);
    clack_cstr_close(&src_c);
    if (!pso) return 0;

    pthread_mutex_lock(&g_tbl_mu);
    for (uint32_t i = 0; i < GPU_MAX_SLOTS; ++i) {
        if (!g_kernels[i].active) {
            g_kernels[i].gen = (g_kernels[i].gen + 1u) & 0x7FFFFFFFu;
            if (g_kernels[i].gen == 0) g_kernels[i].gen = 1u;
            g_kernels[i].pso = pso;
            g_kernels[i].max_tpg = max_tpg;
            g_kernels[i].active = true;
            int64_t h = pack_handle(g_kernels[i].gen, i);
            pthread_mutex_unlock(&g_tbl_mu);
            set_last_err("");
            return h;
        }
    }
    pthread_mutex_unlock(&g_tbl_mu);
    MSG(void, ClackId, ClackSel)(pso, s_release);
    set_last_err("too many compiled GPU kernels (max 4096)");
    return 0;
}

static bool dispatch_kernel_grid(int64_t kernel, ClackVec buffers, ClackVec params,
                                 size_t gx, size_t gy, size_t tx, size_t ty) {
    const char *why = NULL;
    if (!ensure_metal(&why)) { set_last_err(why); return false; }
    GPU_REQUIRE(!buffers.len || buffers.elem_size == sizeof(int64_t), "gpu::kernel_dispatch buffers must be Vec<i64>");
    GPU_REQUIRE(!params.len || params.elem_size == 1, "gpu::kernel_dispatch params must be Vec<u8>");
    if (gx == 0 || gy == 0) return true;
    if (buffers.len > 30) { set_last_err("gpu::kernel_dispatch supports at most 30 buffers"); return false; }
    if (params.len > 4096) { set_last_err("gpu::kernel_dispatch params must be <= 4096 bytes"); return false; }

    uint32_t gen = 0, idx = 0;
    if (!unpack_handle(kernel, &gen, &idx)) { set_last_err("invalid GPU kernel handle"); return false; }

    ClackId pso = NULL;
    size_t max_tpg = 256;
    ClackId bufs[30];
    size_t retained = 0;
    pthread_mutex_lock(&g_tbl_mu);
    bool ok = g_kernels[idx].active && g_kernels[idx].gen == gen;
    if (ok) {
        pso = g_kernels[idx].pso;
        max_tpg = g_kernels[idx].max_tpg;
        const int64_t *hs = (const int64_t *)buffers.data;
        for (size_t i = 0; i < buffers.len; ++i) {
            if (!lookup_buf_locked(hs[i], &bufs[i], NULL)) { ok = false; break; }
        }
        if (ok) {
            MSG(ClackId, ClackId, ClackSel)(pso, s_retain);
            for (size_t i = 0; i < buffers.len; ++i) {
                MSG(ClackId, ClackId, ClackSel)(bufs[i], s_retain);
                retained = i + 1;
            }
        } else {
            set_last_err("invalid GPU buffer handle in kernel_dispatch");
        }
    } else {
        set_last_err("invalid GPU kernel handle");
    }
    pthread_mutex_unlock(&g_tbl_mu);
    if (!ok) return false;

    while (tx * ty > max_tpg && ty > 1) ty >>= 1;
    while (tx * ty > max_tpg && tx > 1) tx >>= 1;
    if (tx > gx) tx = gx;
    if (ty > gy) ty = gy;
    if (tx == 0) tx = 1;
    if (ty == 0) ty = 1;

    void *pool = g_pool_push();
    ClackId cb = MSG(ClackId, ClackId, ClackSel)(g_queue, s_cmd_buf);
    bool ran = false;
    if (cb) {
        ClackId enc = MSG(ClackId, ClackId, ClackSel)(cb, s_comp_enc);
        if (enc) {
            MSG(void, ClackId, ClackSel, ClackId)(enc, s_set_pso, pso);
            for (size_t i = 0; i < retained; ++i) {
                MSG(void, ClackId, ClackSel, ClackId, size_t, size_t)(enc, s_set_buf, bufs[i], 0, i);
            }
            if (params.len) {
                MSG(void, ClackId, ClackSel, const void *, size_t, size_t)(enc, s_set_bytes, params.data, params.len, retained);
            }
            ClackMTLSize grid = {gx, gy, 1};
            ClackMTLSize tpg = {tx, ty, 1};
            MSG(void, ClackId, ClackSel, ClackMTLSize, ClackMTLSize)(enc, s_dispatch_threads, grid, tpg);
            MSG(void, ClackId, ClackSel)(enc, s_end_enc);
            MSG(void, ClackId, ClackSel)(cb, s_commit);
            MSG(void, ClackId, ClackSel)(cb, s_wait_done);
            unsigned long st = MSG(unsigned long, ClackId, ClackSel)(cb, s_status);
            if (st == 5ul) {
                ClackId err = MSG(ClackId, ClackId, ClackSel)(cb, s_error);
                capture_nserror(err, "Metal compute kernel execution failed");
            } else {
                ran = true;
                set_last_dev("gpu");
                set_last_err("");
            }
        } else {
            set_last_err("failed to create Metal compute command encoder");
        }
    } else {
        set_last_err("failed to create Metal command buffer");
    }
    for (size_t i = 0; i < retained; ++i) MSG(void, ClackId, ClackSel)(bufs[i], s_release);
    MSG(void, ClackId, ClackSel)(pso, s_release);
    g_pool_pop(pool);
    return ran;
}

bool clack_gpu_kernel_dispatch(int64_t kernel, ClackVec buffers, ClackVec params, int64_t threads) {
    if (threads < 0) { set_last_err("gpu::kernel_dispatch threads must be non-negative"); return false; }
    return dispatch_kernel_grid(kernel, buffers, params, (size_t)threads, 1, 256, 1);
}

bool clack_gpu_kernel_dispatch_2d(int64_t kernel, ClackVec buffers, ClackVec params, int64_t width, int64_t height) {
    if (width < 0 || height < 0) { set_last_err("gpu::kernel_dispatch_2d dimensions must be non-negative"); return false; }
    return dispatch_kernel_grid(kernel, buffers, params, (size_t)width, (size_t)height, 16, 16);
}

void clack_gpu_kernel_free(int64_t kernel) {
    const char *why = NULL;
    if (!ensure_metal(&why)) return;
    uint32_t gen = 0, idx = 0;
    if (!unpack_handle(kernel, &gen, &idx)) return;
    ClackId pso = NULL;
    pthread_mutex_lock(&g_tbl_mu);
    if (g_kernels[idx].active && g_kernels[idx].gen == gen) {
        pso = g_kernels[idx].pso;
        g_kernels[idx].pso = NULL;
        g_kernels[idx].active = false;
    }
    pthread_mutex_unlock(&g_tbl_mu);
    if (pso) {
        void *pool = g_pool_push();
        MSG(void, ClackId, ClackSel)(pso, s_release);
        g_pool_pop(pool);
    }
}

#else /* Non-macOS / WebAssembly: clean CPU fallback stubs */

static const char *stub_reason(void) {
    if (gpu_env_mode() < 0) return "CLACK_GPU=off";
#if defined(__wasm__) || defined(CLACK_WASI)
    return "Metal GPU unavailable on WebAssembly";
#else
    return "Metal GPU requires macOS";
#endif
}

bool clack_gpu_available(void) { return false; }
ClackString clack_gpu_device_name(void) { return clack_str_new(); }
ClackString clack_gpu_why_not(void) { return clack_str_from_cstr(stub_reason()); }

ClackVec clack_gpu_matmul_f32(ClackVec a, ClackVec b, int64_t m, int64_t k, int64_t n) {
    set_last_dev("cpu");
    return clack_ml_matmul_f32(a, b, m, k, n);
}

bool clack_gpu_matmul_f32_on(ClackVec a, ClackVec b, int64_t m, int64_t k, int64_t n,
                             ClackString mode, ClackVec *out, ClackString *err_out) {
    size_t M = 0, K = 0, N = 0;
    if (!validate_matmul_dims(a, b, m, k, n, &M, &K, &N, err_out)) return false;
    bool want_gpu = mode.len == 3 && !memcmp(mode.data, "gpu", 3);
    bool want_cpu = mode.len == 3 && !memcmp(mode.data, "cpu", 3);
    bool want_auto = mode.len == 4 && !memcmp(mode.data, "auto", 4);
    if (!want_gpu && !want_cpu && !want_auto) {
        if (err_out) *err_out = clack_str_from_cstr("gpu::matmul_f32_on mode must be \"auto\", \"gpu\", or \"cpu\"");
        return false;
    }
    if (want_gpu) {
        if (err_out) *err_out = clack_str_fmt("Metal GPU unavailable: %s", stub_reason());
        return false;
    }
    set_last_dev("cpu");
    if (M == 0 || K == 0 || N == 0) {
        if (out) *out = clack_vec_new(sizeof(float));
        return true;
    }
    ClackVec res = clack_ml_matmul_f32(a, b, m, k, n);
    if (out) *out = res; else clack_vec_drop(&res);
    return true;
}

int64_t clack_gpu_buf_new(int64_t byte_len) { (void)byte_len; set_last_err(stub_reason()); return 0; }
int64_t clack_gpu_buf_from_f32(ClackVec data) { (void)data; set_last_err(stub_reason()); return 0; }
int64_t clack_gpu_buf_from_bytes(ClackVec data) { (void)data; set_last_err(stub_reason()); return 0; }
int64_t clack_gpu_buf_len(int64_t handle) { (void)handle; return 0; }
ClackVec clack_gpu_buf_read_f32(int64_t handle, int64_t count) { (void)handle; (void)count; set_last_err(stub_reason()); return clack_vec_new(sizeof(float)); }
bool clack_gpu_buf_write_f32(int64_t handle, ClackVec data) { (void)handle; (void)data; set_last_err(stub_reason()); return false; }
ClackVec clack_gpu_buf_read_bytes(int64_t handle, int64_t count) { (void)handle; (void)count; set_last_err(stub_reason()); return clack_vec_new(1); }
bool clack_gpu_buf_write_bytes(int64_t handle, ClackVec data) { (void)handle; (void)data; set_last_err(stub_reason()); return false; }
void clack_gpu_buf_free(int64_t handle) { (void)handle; }
bool clack_gpu_matmul_buf_f32(int64_t a, int64_t b, int64_t c, int64_t m, int64_t k, int64_t n) {
    (void)a; (void)b; (void)c; (void)m; (void)k; (void)n; set_last_err(stub_reason()); return false;
}
int64_t clack_gpu_kernel_compile(ClackString source, ClackString fn_name) { (void)source; (void)fn_name; set_last_err(stub_reason()); return 0; }
bool clack_gpu_kernel_dispatch(int64_t k, ClackVec b, ClackVec p, int64_t t) { (void)k; (void)b; (void)p; (void)t; set_last_err(stub_reason()); return false; }
bool clack_gpu_kernel_dispatch_2d(int64_t k, ClackVec b, ClackVec p, int64_t w, int64_t h) { (void)k; (void)b; (void)p; (void)w; (void)h; set_last_err(stub_reason()); return false; }
void clack_gpu_kernel_free(int64_t k) { (void)k; }

#endif
