/*
 * Clack Standard Library Runtime Header (Portable C11: macOS / Linux / Windows)
 * Copyright 2026 Pareto Cybernetics — Apache-2.0
 */
#ifndef CLACK_RT_H
#define CLACK_RT_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>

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
  #define CLACK_OS_NAME "linux"
#endif

#if defined(__aarch64__) || defined(_M_ARM64)
  #define CLACK_ARCH_NAME "aarch64"
#elif defined(__x86_64__) || defined(_M_X64)
  #define CLACK_ARCH_NAME "x86_64"
#else
  #define CLACK_ARCH_NAME "unknown"
#endif

/* ---- Panic & Traps (Zero Undefined Behavior) ---- */
#if defined(__GNUC__) || defined(__clang__)
  #define CLACK_NORETURN __attribute__((noreturn))
  #define CLACK_LIKELY(x) __builtin_expect(!!(x), 1)
  #define CLACK_UNLIKELY(x) __builtin_expect(!!(x), 0)
#elif defined(_MSC_VER)
  #define CLACK_NORETURN __declspec(noreturn)
  #define CLACK_LIKELY(x) (x)
  #define CLACK_UNLIKELY(x) (x)
#else
  #define CLACK_NORETURN
  #define CLACK_LIKELY(x) (x)
  #define CLACK_UNLIKELY(x) (x)
#endif

CLACK_NORETURN void clack_panic(const char *msg, const char *file, int line);
CLACK_NORETURN void clack_panic_fmt(const char *file, int line, const char *fmt, ...);
void clack_assert_cond(bool cond, const char *msg, const char *file, int line);

static inline size_t clack_bounds_check(size_t idx, size_t len, const char *file, int line) {
    if (CLACK_UNLIKELY(idx >= len)) {
        clack_panic_fmt(file, line, "index out of bounds: index %zu >= length %zu", idx, len);
    }
    return idx;
}

/* ---- Checked Zero-UB Arithmetic ---- */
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
static inline int64_t clack_div_i64(int64_t a, int64_t b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("division by zero", file, line);
    if (CLACK_UNLIKELY(a == INT64_MIN && b == -1)) clack_panic("integer overflow in i64 division", file, line);
    return a / b;
}
static inline int64_t clack_mod_i64(int64_t a, int64_t b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("remainder by zero", file, line);
    if (CLACK_UNLIKELY(a == INT64_MIN && b == -1)) return 0;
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
static inline uint64_t clack_div_u64(uint64_t a, uint64_t b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("division by zero", file, line);
    return a / b;
}
static inline uint64_t clack_mod_u64(uint64_t a, uint64_t b, const char *file, int line) {
    if (CLACK_UNLIKELY(b == 0)) clack_panic("remainder by zero", file, line);
    return a % b;
}

/* Wrapping two's-complement helpers (always well-defined) */
static inline int64_t clack_wrap_add_i64(int64_t a, int64_t b) { return (int64_t)((uint64_t)a + (uint64_t)b); }
static inline int64_t clack_wrap_sub_i64(int64_t a, int64_t b) { return (int64_t)((uint64_t)a - (uint64_t)b); }
static inline int64_t clack_wrap_mul_i64(int64_t a, int64_t b) { return (int64_t)((uint64_t)a * (uint64_t)b); }

/* ---- Memory Allocation (OOM-safe) ---- */
void *clack_alloc(size_t n);
void *clack_calloc(size_t count, size_t size);
void *clack_realloc(void *ptr, size_t n);
void clack_free(void *ptr);

/* ---- Strings (Owned UTF-8, always NUL-terminated) ---- */
typedef struct ClackString {
    char *data;
    size_t len;
    size_t cap;
} ClackString;

typedef struct ClackStr {
    const char *ptr;
    size_t len;
} ClackStr;

ClackString clack_str_new(void);
ClackString clack_str_from_cstr(const char *s);
ClackString clack_str_from_len(const char *s, size_t len);
ClackString clack_str_clone(ClackString s);
void clack_str_drop(ClackString *s);
void clack_str_push_char(ClackString *s, char c);
void clack_str_push_cstr(ClackString *s, const char *cstr);
void clack_str_push_len(ClackString *s, const char *p, size_t len);
void clack_str_push_str(ClackString *s, ClackString other);
ClackString clack_str_concat(ClackString a, ClackString b);
bool clack_str_eq(ClackString a, ClackString b);
int clack_str_cmp(ClackString a, ClackString b);
bool clack_str_contains(ClackString s, ClackString needle);
bool clack_str_starts_with(ClackString s, ClackString prefix);
bool clack_str_ends_with(ClackString s, ClackString suffix);
ClackString clack_str_trim(ClackString s);
ClackString clack_str_to_lower(ClackString s);
ClackString clack_str_to_upper(ClackString s);
ClackString clack_str_replace(ClackString s, ClackString from, ClackString to);
ClackString clack_str_slice(ClackString s, size_t start, size_t end);
int64_t clack_str_find(ClackString s, ClackString needle);
int64_t clack_str_rfind(ClackString s, ClackString needle);
ClackString clack_str_from_i64(int64_t v);
ClackString clack_str_from_u64(uint64_t v);
ClackString clack_str_from_f64(double v);
ClackString clack_str_from_bool(bool v);
bool clack_str_parse_i64(ClackString s, int64_t *out);
bool clack_str_parse_f64(ClackString s, double *out);
ClackString clack_str_fmt(const char *fmt, ...);
ClackString clack_str_nfc(ClackString s);

/* ---- Generic Dynamic Vector ---- */
typedef struct ClackVec {
    uint8_t *data;
    size_t len;
    size_t cap;
    size_t elem_size;
} ClackVec;

ClackVec clack_vec_new(size_t elem_size);
ClackVec clack_vec_with_cap(size_t elem_size, size_t cap);
void clack_vec_reserve(ClackVec *v, size_t additional);
void clack_vec_push_raw(ClackVec *v, const void *elem);
bool clack_vec_pop_raw(ClackVec *v, void *out);
void *clack_vec_get_raw(ClackVec *v, size_t idx, const char *file, int line);
void clack_vec_set_raw(ClackVec *v, size_t idx, const void *elem, const char *file, int line);
void clack_vec_clear(ClackVec *v);
void clack_vec_drop(ClackVec *v);
ClackVec clack_vec_clone_raw(ClackVec v);

/* String splitting & joining */
ClackVec clack_str_split(ClackString s, ClackString delim);
ClackVec clack_str_lines(ClackString s);
ClackString clack_str_join(ClackVec parts, ClackString sep);
ClackVec clack_str_to_bytes(ClackString s);

/* ---- Ordered Deterministic String-Keyed Map ---- */
typedef struct ClackMapEntry {
    ClackString key;
    void *val;
} ClackMapEntry;

typedef struct ClackMap {
    ClackMapEntry *entries;
    size_t len;
    size_t cap;
    size_t val_size;
    size_t *index;     /* lazy open-addressed SipHash-2-4 bucket table (entry idx + 1; 0 = empty) */
    size_t index_cap;  /* power of two; 0 for small maps (<= 16 entries) */
} ClackMap;

ClackMap clack_map_new(size_t val_size);
void clack_map_set_raw(ClackMap *m, ClackString key, const void *val);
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

typedef struct ClackJsonPair {
    ClackString key;
    ClackJson *val;
} ClackJsonPair;

struct ClackJson {
    ClackJsonKind kind;
    union {
        bool b;
        int64_t i;
        double f;
        ClackString s;
        struct { ClackJson **items; size_t len; size_t cap; } arr;
        struct { ClackJsonPair *pairs; size_t len; size_t cap; } obj;
    } u;
    ClackJsonArena *arena; /* private; NULL for individually allocated nodes */
};

/* Set/push take ownership of an independent root. Getters return borrowed
 * children; clone them before transferring ownership to another container. */
ClackJson *clack_json_null(void);
ClackJson *clack_json_bool(bool b);
ClackJson *clack_json_int(int64_t i);
ClackJson *clack_json_float(double f);
ClackJson *clack_json_str(ClackString s);
ClackJson *clack_json_array(void);
ClackJson *clack_json_object(void);
void clack_json_array_push(ClackJson *arr, ClackJson *item);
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

bool clack_fs_read_to_string(ClackString path, ClackString *out, ClackString *err_out);
bool clack_fs_read_bytes(ClackString path, ClackVec *out, ClackString *err_out);
bool clack_fs_write_str(ClackString path, ClackString content, ClackString *err_out);
bool clack_fs_write_atomic(ClackString path, ClackString content, ClackString *err_out);
bool clack_fs_append_str(ClackString path, ClackString content, ClackString *err_out);
bool clack_fs_exists(ClackString path);
bool clack_fs_is_dir(ClackString path);
bool clack_fs_is_file(ClackString path);
bool clack_fs_create_dir_all(ClackString path, ClackString *err_out);
bool clack_fs_remove_file(ClackString path, ClackString *err_out);
bool clack_fs_remove_dir_all(ClackString path, ClackString *err_out);
ClackVec clack_fs_read_dir(ClackString path, bool *ok_out);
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

ClackCmdOutput clack_proc_run(ClackString program, ClackVec args, ClackString cwd);
ClackCmdOutput clack_proc_run_timeout(ClackString program, ClackVec args, ClackString cwd, int64_t timeout_ms);
ClackString clack_proc_run_batch(ClackString cmds_json, int64_t max_parallel);
int64_t clack_proc_shell(ClackString cmd);

/* ---- HTTP / TLS / SSE ---- */
typedef struct ClackHttpResponse {
    int64_t status;
    ClackString body;
    ClackString headers_json;
    ClackString error;
    bool ok; /* Transport success, including HTTP 4xx and 5xx. */
} ClackHttpResponse;

ClackHttpResponse clack_http_request(ClackString method, ClackString url,
                                     ClackString headers_json, ClackString body,
                                     int64_t timeout_ms);
ClackHttpResponse clack_http_get(ClackString url);
ClackHttpResponse clack_http_post_json(ClackString url, ClackString headers_json, ClackString body);
int64_t clack_http_sse_open(ClackString method, ClackString url,
                            ClackString headers_json, ClackString body,
                            int64_t timeout_ms);
bool clack_http_sse_next(int64_t handle, ClackString *out);
int64_t clack_http_sse_status(int64_t handle);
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
bool clack_thread_set_affinity(int64_t core_id);
int64_t clack_atomic_new(int64_t init);
int64_t clack_atomic_load(int64_t id, int64_t order);
void clack_atomic_store(int64_t id, int64_t val, int64_t order);
int64_t clack_atomic_fetch_add(int64_t id, int64_t delta, int64_t order);
bool clack_atomic_cas(int64_t id, int64_t expected, int64_t desired, int64_t order);
void clack_atomic_drop(int64_t id);
int64_t clack_mutex_new(void);
void clack_mutex_lock(int64_t id);
void clack_mutex_unlock(int64_t id);
void clack_mutex_drop(int64_t id);
int64_t clack_chan_new(void);
bool clack_chan_send(int64_t id, ClackString msg);
bool clack_chan_recv(int64_t id, ClackString *out);
bool clack_chan_try_recv(int64_t id, ClackString *out);
void clack_chan_close(int64_t id);
void clack_chan_drop(int64_t id);

/* ---- Time ---- */
int64_t clack_time_unix_secs(void);
int64_t clack_time_unix_ms(void);
int64_t clack_time_monotonic_ns(void);
void clack_time_sleep_ms(int64_t ms);

/* ---- Math ---- */
double clack_math_clamp(double x, double lo, double hi);

/* ---- Regex (Linear-time NFA Matcher) ---- */
bool clack_regex_is_match(ClackString pattern, ClackString text);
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

#ifdef __cplusplus
}
#endif
#endif /* CLACK_RT_H */
