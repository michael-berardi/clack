/*
 * What clack_std.cl needs of the system: files, processes, sockets, time and paths.
 * A function that can fail returns a number below zero: minus the number of the system's error, or one of the numbers below
 * -100000 that `failed` in clack_std.cl turns into the library's own errors.
 */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include "clack_rt.h"
#define free(p) clack_free(p)  /* what comes from clack_alloc is not always malloc's */
#include <errno.h>
#include <stdatomic.h>
#include <pthread.h>
#include <math.h>
#include <time.h>

enum { EOF_EARLY = -100001, WROTE_NONE = -100002, HAS_NUL = -100004, HAS_NUL_PATH = -100007, LONG_PATH = -100008, LATE = -100005, CUT_WITHOUT_WRITE = -100006, NO_HOST = -110000, EOF_IN_TASK = -100009 };

static ClackString text(const char *s, size_t n) { return clack_str_from_len(s, n); }
static ClackString none(void) { return clack_str_new(); }

/* ---- text ---- */
/* How long the character at s is, 0 when the bytes there are none; *bad then says how many of them go together. */
static size_t one_char(const uint8_t *s, size_t n, size_t *bad) {
    uint8_t c = s[0], lo = 0x80, hi = 0xBF;
    size_t need = c < 0x80 ? 0 : c >= 0xC2 && c <= 0xDF ? 1 : c >= 0xE0 && c <= 0xEF ? 2 : c >= 0xF0 && c <= 0xF4 ? 3 : 9;
    *bad = 1;
    if (!need) return 1;
    if (need == 9) return 0;
    if (c == 0xE0) lo = 0xA0;
    if (c == 0xED) hi = 0x9F;
    if (c == 0xF0) lo = 0x90;
    if (c == 0xF4) hi = 0x8F;
    for (size_t i = 1; i <= need; ++i) {
        if (i >= n || s[i] < lo || s[i] > hi) { *bad = i; return 0; }
        lo = 0x80; hi = 0xBF;
    }
    return need + 1;
}
static size_t valid_to(const uint8_t *s, size_t n) {
    size_t i = 0, bad;
    while (i < n) {
        if (s[i] < 0x80) {  /* mostly many in a row */
            ++i;
            while (n - i >= 64) { uint8_t any = 0; for (int k = 0; k < 64; ++k) any |= s[i + (size_t)k]; if (any >= 0x80) break; i += 64; }
            while (i < n && s[i] < 0x80 && (i % 16)) ++i;
            continue;
        }
        size_t k = one_char(s + i, n - i, &bad);
        if (!k) return i;
        i += k;
    }
    return n;
}
size_t clack_std_pure_utf8_to(ClackVec b) { return valid_to((const uint8_t *)b.data, b.len); }
/* How many bytes at `at` are not text; 0 where the list ends within a character. */
int64_t clack_std_pure_utf8_more(ClackVec b, size_t at) {
    const uint8_t *s = (const uint8_t *)b.data; size_t bad = 0;
    if (at >= b.len || one_char(s + at, b.len - at, &bad)) return 0;
    return s[at] >= 0xC2 && s[at] <= 0xF4 && at + bad == b.len ? 0 : (int64_t)bad;
}
bool clack_std_pure_utf8(ClackString s) { return valid_to((const uint8_t *)s.data, s.len) == s.len; }
ClackString clack_std_pure_utf8_lossy(ClackString s) {
    if (clack_std_pure_utf8(s)) return text(s.data, s.len);
    ClackString out = clack_str_with_cap(s.len + 16);
    for (size_t i = 0, bad; i < s.len;) {
        size_t k = one_char((const uint8_t *)s.data + i, s.len - i, &bad);
        if (k) clack_str_push_len(&out, s.data + i, k); else clack_str_push_len(&out, "\xEF\xBF\xBD", 3);
        i += k ? k : bad;
    }
    return out;
}
/* What C gave: a text that ends in a 0 is copied, and an address is looked at before anything is read or written there. */
size_t clack_std_ptr_at(size_t p) { if (!p) clack_panic("null pointer dereference occurred", __FILE__, __LINE__); return p; }
ClackString clack_std_ptr_text(size_t p) { const char *s = (const char *)(uintptr_t)clack_std_ptr_at(p); size_t n = strlen(s); return n ? text(s, n) : none(); }
void clack_std_ptr_copy(size_t from, size_t to, size_t n) { if (n) memcpy((void *)(uintptr_t)clack_std_ptr_at(to), (const void *)(uintptr_t)clack_std_ptr_at(from), n); }
ClackString clack_std_pure_text(ClackVec *b) { return b->len ? text((const char *)b->data, b->len) : none(); }
/* The bytes become the text, and the list is empty after it. A copy is only made of a few in much room. */
ClackString clack_std_pure_text_of(ClackVec *b) {
    if (!b->len) return none();
    if (!b->cap || b->cap > b->len * 2 + 64) return text((const char *)b->data, b->len);
    size_t cap = b->cap > b->len ? b->cap : b->len + 1;
    char *data = cap == b->cap ? (char *)b->data : clack_realloc(b->data, cap);
    ClackString s = {data, b->len, cap - 1};
    data[s.len] = 0;
    b->data = NULL; b->len = b->cap = 0;
    return s;
}
ClackString clack_std_c_text(size_t p) { const char *s = (const char *)p; return s && *s ? text(s, strlen(s)) : none(); }
ClackVec clack_std_pure_bytes(ClackString s) {
    ClackVec v = clack_vec_with_cap(1, s.len);
    if (s.len) memcpy(v.data, s.data, s.len);
    v.len = s.len;
    return v;
}
static void push_text(ClackVec *v, ClackString s) { clack_vec_push_raw(v, &s); }

/* ---- paths, as Rust takes them apart: `/`, no `.` inside, no empty part ---- */
typedef struct { const char *at; size_t len; } Part;
/* The part that begins at or after *i, or none. The first may be "/" or ".". */
static bool next_part(ClackString p, size_t *i, Part *out) {
    if (!*i && p.len && p.data[0] == '/') { *out = (Part){"/", 1}; *i = 1; return true; }
    while (*i < p.len) {
        size_t from = *i;
        while (*i < p.len && p.data[*i] != '/') ++*i;
        size_t n = *i - from;
        if (*i < p.len) ++*i;
        if (!n || (n == 1 && p.data[from] == '.' && from)) continue;
        *out = (Part){p.data + from, n};
        return true;
    }
    return false;
}
static size_t parts_of(ClackString p, Part **out) {
    size_t n = 0, cap = 0, i = 0;
    Part one, *v = NULL;
    while (next_part(p, &i, &one)) {
        if (n == cap) v = clack_realloc(v, (cap = cap ? cap * 2 : 8) * sizeof(*v));
        v[n++] = one;
    }
    *out = v;
    return n;
}
static bool same_part(Part a, Part b) { return a.len == b.len && !memcmp(a.at, b.at, a.len); }
static bool is_name(Part a) { return !(a.len == 1 && (*a.at == '/' || *a.at == '.')) && !(a.len == 2 && a.at[0] == '.' && a.at[1] == '.'); }
/* Where the text of the first n parts ends: what comes after it are only slashes and dots. */
static size_t end_of(ClackString p, Part *v, size_t n) {
    if (!n) return 0;
    if (n == 1 && *v[0].at == '/') return 1;
    return (size_t)(v[n - 1].at - p.data) + v[n - 1].len;
}
ClackString clack_std_pure_path_join(ClackString a, ClackString b) {
    if (b.len && b.data[0] == '/') return text(b.data, b.len);
    ClackString out = clack_str_with_cap(a.len + b.len + 1);
    clack_str_push_len(&out, a.data, a.len);
    if (a.len && a.data[a.len - 1] != '/') clack_str_push_char(&out, '/');
    clack_str_push_len(&out, b.data, b.len);
    return out;
}
static size_t last_dot(Part name) {  /* where the ending of a name begins; name.len without one */
    for (size_t i = name.len; i-- > 1;) if (name.at[i] == '.') return i;
    return name.len;
}
/* 0 the path it is in, 1 the last name, 2 that without its ending, 3 the ending */
ClackString clack_std_pure_path_part(ClackString p, int64_t which, bool *ok) {
    Part *v; size_t n = parts_of(p, &v);
    ClackString out = none();
    *ok = false;
    if (!which) {
        if (n && *v[n - 1].at != '/') { *ok = true; out = text(p.data, end_of(p, v, n - 1)); }
    } else if (n && is_name(v[n - 1])) {
        Part name = v[n - 1]; size_t dot = last_dot(name);
        *ok = which < 3 || dot < name.len;
        if (which == 1) out = text(name.at, name.len);
        if (which == 2) out = text(name.at, dot);
        if (which == 3 && *ok) out = text(name.at + dot + 1, name.len - dot - 1);
    }
    clack_free(v);
    return out;
}
int64_t clack_std_pure_path_cmp(ClackString a, ClackString b) {
    size_t i = 0, j = 0; Part x, y;
    for (;;) {
        bool p = next_part(a, &i, &x), q = next_part(b, &j, &y);
        if (!p || !q) return p ? 1 : q ? -1 : 0;
        /* a root comes before `.`, that before `..`, that before a name */
        int kx = is_name(x) ? 3 : *x.at == '/' ? 0 : x.len == 1 ? 1 : 2, ky = is_name(y) ? 3 : *y.at == '/' ? 0 : y.len == 1 ? 1 : 2;
        if (kx != ky) return kx < ky ? -1 : 1;
        int c = memcmp(x.at, y.at, x.len < y.len ? x.len : y.len);
        if (c || x.len != y.len) return c ? (c < 0 ? -1 : 1) : x.len < y.len ? -1 : 1;
    }
}
uint64_t clack_std_pure_path_hash(ClackString a) {
    uint64_t h = 0; size_t i = 0; Part x;
    while (next_part(a, &i, &x)) h = (h ^ clack_hash_bytes(x.at, x.len)) * UINT64_C(0x9e3779b97f4a7c15) + 1;
    return h;
}
uint64_t clack_std_pure_hash(ClackString s) { return clack_hash_bytes(s.data, s.len); }
uint64_t clack_std_pure_hash_num(uint64_t n) { return clack_hash_num(n); }
static size_t starts(ClackString p, ClackString with, bool *yes) {  /* where the rest begins */
    size_t i = 0, j = 0; Part x, y;
    for (;;) {
        size_t before = i;
        if (!next_part(with, &j, &y)) { *yes = true; return before; }
        if (!next_part(p, &i, &x) || !same_part(x, y)) { *yes = false; return 0; }
    }
}
bool clack_std_pure_path_starts(ClackString p, ClackString with) { bool yes; starts(p, with, &yes); return yes; }
ClackString clack_std_pure_path_strip(ClackString p, ClackString with, bool *ok) {
    size_t at = starts(p, with, ok), i = at; Part x;
    if (!*ok) return none();
    if (!at) return text(p.data, p.len);
    if (!next_part(p, &i, &x)) return none();
    size_t from = (size_t)(x.at - p.data);
    Part *v; size_t n = parts_of(p, &v), end = end_of(p, v, n);
    clack_free(v);
    return text(p.data + from, end - from);
}
bool clack_std_pure_path_ends(ClackString p, ClackString with) {
    Part *a, *b; size_t n = parts_of(p, &a), m = parts_of(with, &b);
    bool yes = m <= n;
    for (size_t i = 0; yes && i < m; ++i) yes = same_part(a[n - m + i], b[i]);
    clack_free(a); clack_free(b);
    return yes;
}
/* what: 0 another last name, 1 another ending */
ClackString clack_std_pure_path_with(ClackString p, ClackString name, int64_t what) {
    if (what && name.len && memchr(name.data, '/', name.len)) clack_panic("extension cannot contain path separators", "std::path", 0);
    Part *v; size_t n = parts_of(p, &v);
    bool named = n && is_name(v[n - 1]);
    ClackString out;
    if (!what) {
        ClackString up = {p.data, named ? end_of(p, v, n - 1) : p.len, 0};
        out = clack_std_pure_path_join(up, name);
    } else if (!named) out = text(p.data, p.len);
    else {
        size_t end = (size_t)(v[n - 1].at - p.data) + last_dot(v[n - 1]);
        out = clack_str_with_cap(end + name.len + 1);
        clack_str_push_len(&out, p.data, end);
        if (name.len) { clack_str_push_char(&out, '.'); clack_str_push_len(&out, name.data, name.len); }
    }
    clack_free(v);
    return out;
}
ClackVec clack_std_pure_path_components(ClackString p) {
    ClackVec out = clack_vec_new(sizeof(ClackString));
    size_t i = 0; Part x;
    while (next_part(p, &i, &x)) push_text(&out, text(x.at, x.len));
    return out;
}
ClackVec clack_std_pure_path_ancestors(ClackString p) {
    ClackVec out = clack_vec_new(sizeof(ClackString));
    Part *v; size_t n = parts_of(p, &v);
    push_text(&out, text(p.data, p.len));
    while (n && *v[n - 1].at != '/') push_text(&out, text(p.data, end_of(p, v, --n)));
    clack_free(v);
    return out;
}

/* ---- how things are shown ---- */
static void digits(ClackString *out, uint64_t whole, uint64_t part, unsigned width, int64_t most) {  /* whole.part, `width` digits after the point */
    char tail[24];
    bool carry = false;
    if (most >= 0 && (uint64_t)most < width) {  /* the last one kept is rounded */
        uint64_t cut = 1;
        for (unsigned i = (unsigned)most; i < width; ++i) cut *= 10;
        uint64_t rest = part % cut;
        part /= cut;
        if (rest * 2 > cut || (rest * 2 == cut && (most ? part & 1 : whole & 1))) ++part;
        uint64_t limit = 1;
        for (int64_t i = 0; i < most; ++i) limit *= 10;
        if (part >= limit) {
            part -= limit;
            if (whole == UINT64_MAX) carry = true;
            else ++whole;
        }
        width = (unsigned)most;
    }
    if (carry) clack_str_push_len(out, "18446744073709551616", 20);
    else clack_str_push_u64(out, whole);
    if (!width || (most < 0 && !part)) {
        if (most > 0) {
            clack_str_push_char(out, '.');
            for (int64_t i = 0; i < most; ++i) clack_str_push_char(out, '0');
        }
        return;
    }
    snprintf(tail, sizeof tail, "%0*llu", (int)width, (unsigned long long)part);
    size_t t = strlen(tail);
    if (most < 0) while (t && tail[t - 1] == '0') --t;
    clack_str_push_char(out, '.');
    clack_str_push_len(out, tail, t);
    for (int64_t i = (int64_t)t; i < most; ++i) clack_str_push_char(out, '0');
}
static ClackString duration(uint64_t secs, uint32_t nanos, int64_t most) {
    ClackString out = clack_str_new();
    const char *unit;
    if (secs) { digits(&out, secs, nanos, 9, most); unit = "s"; }
    else if (nanos >= 1000000) { digits(&out, nanos / 1000000, nanos % 1000000, 6, most); unit = "ms"; }
    else if (nanos >= 1000) { digits(&out, nanos / 1000, nanos % 1000, 3, most); unit = "\xC2\xB5s"; }
    else { digits(&out, nanos, 0, 0, most); unit = "ns"; }
    clack_str_push_cstr(&out, unit);
    return out;
}
ClackString clack_std_pure_duration(uint64_t secs, uint32_t nanos) { return duration(secs, nanos, -1); }
/* `{:.2?}`, `{:>10?}` */
ClackString clack_std_pure_duration_as(uint64_t secs, uint32_t nanos, ClackString spec) {
    char fill[8] = " "; char how = '<'; size_t width = 0, i = 0; int64_t most = -1;
    if (spec.len) {
        size_t c0 = 1; unsigned char b0 = (unsigned char)spec.data[0];
        if (b0 >= 0xF0) c0 = 4; else if (b0 >= 0xE0) c0 = 3; else if (b0 >= 0xC0) c0 = 2;
        if (c0 > spec.len) c0 = spec.len;
        if (c0 < spec.len && (spec.data[c0] == '<' || spec.data[c0] == '>' || spec.data[c0] == '^')) {
            if (c0 < sizeof fill) { memcpy(fill, spec.data, c0); fill[c0] = 0; }
            how = spec.data[c0]; i = c0 + 1;
        } else if (spec.data[0] == '<' || spec.data[0] == '>' || spec.data[0] == '^') {
            how = spec.data[0]; i = 1;
        }
        while (i < spec.len && (spec.data[i] == '+' || spec.data[i] == '-' || spec.data[i] == '#' || spec.data[i] == '0')) ++i;
        while (i < spec.len && spec.data[i] >= '0' && spec.data[i] <= '9') { if (width < 65536) width = width * 10 + (size_t)(spec.data[i] - '0'); ++i; }
        for (; i < spec.len; ++i) if (spec.data[i] == '.') { most = 0; while (++i < spec.len && spec.data[i] >= '0' && spec.data[i] <= '9') { if (most < 65536) most = most * 10 + spec.data[i] - '0'; } }
    }
    ClackString d = duration(secs, nanos, most > 65536 ? 65536 : most);
    if (!width) return d;
    ClackString out = clack_str_laid_out(d, fill, how, width, -1);
    clack_str_drop(&d);
    return out;
}

size_t clack_std_pure_until(ClackVec *from, size_t at, size_t to, uint8_t end, ClackVec *out) {
    uint8_t *start = from->data + at, *hit = memchr(start, end, to - at);
    size_t n = hit ? (size_t)(hit - start) + 1 : to - at;
    out->elem_size = 1; clack_vec_reserve(out, n);
    memcpy(out->data + out->len, start, n); out->len += n;
    return n;
}
static void append(ClackVec *out, const void *from, size_t n) {
    if (!n) return;
    out->elem_size = 1; clack_vec_reserve(out, n);
    memcpy(out->data + out->len, from, n); out->len += n;
}
void clack_std_pure_append(ClackVec *out, ClackVec *b) { append(out, b->data, b->len); }
/* A part of b, seen and not owned (Seen, clack_std.cl). */
static ClackVec see(const void *from, size_t n) { return (ClackVec){n ? (uint8_t *)(uintptr_t)from : NULL, n, 0, 1}; }
ClackVec clack_std_pure_see(ClackVec *b, size_t at, size_t to) { return see(to > at ? b->data + at : NULL, to - at); }
ClackVec clack_std_pure_see_text(ClackString s, size_t at) { return see(s.len > at ? s.data + at : NULL, s.len - at); }
void clack_std_pure_append_text(ClackVec *out, ClackString s) { append(out, s.data, s.len); }
uint8_t clack_std_pure_byte(ClackString s, size_t i) { return i < s.len ? (uint8_t)s.data[i] : 0; }

/* ---- atomic numbers: 64 bits, cut to the size of their type after each step ---- */
static _Atomic int64_t *atom_of(int64_t a) { return (_Atomic int64_t *)(intptr_t)a; }
int64_t clack_std_atom_new(int64_t n) { _Atomic int64_t *a = clack_alloc(sizeof *a); atomic_init(a, n); return (int64_t)(intptr_t)a; }
void clack_std_atom_drop(int64_t a) { clack_free((void *)(intptr_t)a); }
static int64_t cut_to(int64_t n, int64_t bits) {
    return bits == 64 ? n : bits == -32 ? (int64_t)(int32_t)n : (int64_t)((uint64_t)n & ((1ull << bits) - 1));
}
int64_t clack_std_atom_do(int64_t a, int64_t what, int64_t x, int64_t bits) {
    _Atomic int64_t *at = atom_of(a);
    switch (what) {
    case 0: return atomic_load(at);
    case 1: atomic_store(at, x); return 0;
    case 2: return atomic_exchange(at, x);
    case 3: if (bits == 64) return atomic_fetch_add(at, x); break;
    case 4: if (bits == 64) return atomic_fetch_sub(at, x); break;
    case 5: return atomic_fetch_and(at, x);
    case 6: return atomic_fetch_or(at, x);
    case 7: return atomic_fetch_xor(at, x);
    }
    int64_t was = atomic_load(at), to;
    do {
        to = what == 3 ? cut_to((int64_t)((uint64_t)was + (uint64_t)x), bits) : what == 4 ? cut_to((int64_t)((uint64_t)was - (uint64_t)x), bits)
           : what == 8 ? (was > x ? was : x) : what == 9 ? (was < x ? was : x)
           : what == 10 ? ((uint64_t)was > (uint64_t)x ? was : x) : ((uint64_t)was < (uint64_t)x ? was : x);
    } while (!atomic_compare_exchange_weak(at, &was, to));
    return was;
}
int64_t clack_std_atom_swap_if(int64_t a, int64_t x, int64_t y, bool *ok) { *ok = atomic_compare_exchange_strong(atom_of(a), &x, y); return x; }
void clack_std_atom_fence(void) { atomic_thread_fence(memory_order_seq_cst); }

#ifndef _WIN32
#include <dirent.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <poll.h>
#include <pthread.h>
#include <pwd.h>
#include <sched.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <copyfile.h>
#include <mach-o/dyld.h>
#endif
extern char **environ;

#define FAIL (-(int64_t)errno)
static bool has_nul(ClackString s) { return s.len && memchr(s.data, 0, s.len); }
#define PATH(name, s) ClackCStr name##_cs; if (!clack_cstr_open(&name##_cs, s)) return HAS_NUL; const char *name = name##_cs.p
#define DONE(name) clack_cstr_close(&name##_cs)

ClackString clack_std_pure_errno_text(int64_t code) {
    char b[256];
#ifdef __GLIBC__
    return clack_str_from_cstr(strerror_r((int)code, b, sizeof b));
#else
    if (strerror_r((int)code, b, sizeof b) && !*b) snprintf(b, sizeof b, "Unknown error: %d", (int)code);
    return clack_str_from_cstr(b);
#endif
}
/* The place of the kind in ErrorKind. */
int64_t clack_std_pure_errno_kind(int64_t code) {
    if (code == EAGAIN || code == EWOULDBLOCK) return 13;
    if (code == EACCES || code == EPERM) return 1;
    if (code == EOPNOTSUPP || code == ENOTSUP || code == ENOSYS) return 35;
    switch (code) {
    case ENOENT: return 0; case ECONNREFUSED: return 2; case ECONNRESET: return 3; case EHOSTUNREACH: return 4;
    case ENETUNREACH: return 5; case ECONNABORTED: return 6; case ENOTCONN: return 7; case EADDRINUSE: return 8;
    case EADDRNOTAVAIL: return 9; case ENETDOWN: return 10; case EPIPE: return 11; case EEXIST: return 12;
    case ENOTDIR: return 14; case EISDIR: return 15; case ENOTEMPTY: return 16; case EROFS: return 17; case ESTALE: return 18;
    case EINVAL: return 19; case ETIMEDOUT: return 21; case ENOSPC: return 23; case ESPIPE: return 24; case EDQUOT: return 25;
    case EFBIG: return 26; case EBUSY: return 27; case ETXTBSY: return 28; case EDEADLK: return 29; case EXDEV: return 30;
    case EMLINK: return 31; case ENAMETOOLONG: return 32; case E2BIG: return 33; case EINTR: return 34; case ENOMEM: return 37;
    case EINPROGRESS: return 38;
    default: return 99;
    }
}
static const char *signal_name(int s) {
    switch (s) {
    case SIGHUP: return " (SIGHUP)"; case SIGINT: return " (SIGINT)"; case SIGQUIT: return " (SIGQUIT)"; case SIGILL: return " (SIGILL)";
    case SIGTRAP: return " (SIGTRAP)"; case SIGABRT: return " (SIGABRT)"; case SIGBUS: return " (SIGBUS)"; case SIGFPE: return " (SIGFPE)";
    case SIGKILL: return " (SIGKILL)"; case SIGUSR1: return " (SIGUSR1)"; case SIGSEGV: return " (SIGSEGV)"; case SIGUSR2: return " (SIGUSR2)";
    case SIGPIPE: return " (SIGPIPE)"; case SIGALRM: return " (SIGALRM)"; case SIGTERM: return " (SIGTERM)"; case SIGCHLD: return " (SIGCHLD)";
    case SIGCONT: return " (SIGCONT)"; case SIGSTOP: return " (SIGSTOP)"; case SIGTSTP: return " (SIGTSTP)"; case SIGTTIN: return " (SIGTTIN)";
    case SIGTTOU: return " (SIGTTOU)"; case SIGXCPU: return " (SIGXCPU)"; case SIGXFSZ: return " (SIGXFSZ)"; case SIGSYS: return " (SIGSYS)";
    default: return "";
    }
}
ClackString clack_std_pure_status(int32_t raw) {
    char b[96];
    if (WIFEXITED(raw)) snprintf(b, sizeof b, "exit status: %d", WEXITSTATUS(raw));
    else if (WIFSIGNALED(raw)) snprintf(b, sizeof b, "signal: %d%s%s", WTERMSIG(raw), signal_name(WTERMSIG(raw)), raw & 128 ? " (core dumped)" : "");
    else snprintf(b, sizeof b, "unrecognised wait status: %d %#x", raw, (unsigned)raw);
    return clack_str_from_cstr(b);
}
ClackString clack_std_pure_os(int64_t which) { return clack_str_from_cstr(which == 1 ? CLACK_ARCH_NAME : which ? "unix" : CLACK_OS_NAME); }

/* ---- an open file, for as many values as there are ---- */
/* `waits`: it never blocks in the system, and is waited for here, as every socket of tokio::net is. */
typedef struct { atomic_long users; int fd; atomic_bool waits; } Fd;
static int64_t write_stopping(int fd, const void *from, size_t n);
static Fd *fd_of(int64_t h) { return (Fd *)(intptr_t)h; }
int64_t clack_std_fd_wrap(int64_t fd) {
    Fd *f = clack_alloc(sizeof *f);
    atomic_init(&f->users, 1); atomic_init(&f->waits, false); f->fd = (int)fd;
    return (int64_t)(intptr_t)f;
}
int64_t clack_std_fd_keep(int64_t h) { if (h) atomic_fetch_add_explicit(&fd_of(h)->users, 1, memory_order_relaxed); return h; }
void clack_std_fd_drop(int64_t h) {
    if (!h || atomic_fetch_sub_explicit(&fd_of(h)->users, 1, memory_order_acq_rel) != 1) return;
    if (fd_of(h)->fd > 2) close(fd_of(h)->fd);
    clack_free(fd_of(h));
}
int64_t clack_std_fd_raw(int64_t h) { return h ? fd_of(h)->fd : -1; }
int64_t clack_std_fd_take(int64_t h) { int fd = fd_of(h)->fd; fd_of(h)->fd = -1; return fd; }
static int64_t opened(int fd) { return fd < 0 ? FAIL : clack_std_fd_wrap(fd); }
int64_t clack_std_fd_dup(int64_t h) { return opened(fcntl(fd_of(h)->fd, F_DUPFD_CLOEXEC, 3)); }
#define AGAIN(r, call) do { r = (call); } while (r < 0 && errno == EINTR)
/* In a task that is stopped, or where the time is up, a wait for a pipe or a socket ends: what comes then is not looked at. */
static bool cut_short(void) { if (!clack_stoppable() || !clack_stop_ops->giving_up()) return false; errno = EINTR; return true; }
/* One that the program made nonblocking says at once that there is nothing; those of tokio::net wait after that, in wait_here(). */
static bool given_up(int fd) {
    if (!clack_stoppable()) return false;
    int f = fcntl(fd, F_GETFL); if (f >= 0 && (f & O_NONBLOCK)) return cut_short();
    if (clack_wait_fd(fd, false, -1)) return false;
    errno = EINTR; return true;
}
static int64_t read_some(int fd, void *to, size_t n) {
    if (given_up(fd)) return FAIL;
    ssize_t r; AGAIN(r, read(fd, to, n > INT_MAX ? INT_MAX : n)); return r < 0 ? FAIL : r; }
static int64_t write_some(int fd, const void *from, size_t n) {
    if (clack_stoppable()) return write_stopping(fd, from, n);
    ssize_t r; AGAIN(r, write(fd, from, n > INT_MAX ? INT_MAX : n)); return r < 0 ? FAIL : r; }
/* Whether to go on after a call that found nothing to do: only where the waiting is done here, and once there is something. */
static bool wait_here(Fd *f, bool write) {
    if ((errno != EAGAIN && errno != EWOULDBLOCK) || !atomic_load_explicit(&f->waits, memory_order_relaxed)) return false;
    if (clack_stoppable()) { if (clack_wait_fd(f->fd, write, -1)) return true; errno = EINTR; return false; }
    struct pollfd p = {f->fd, write ? POLLOUT : POLLIN, 0}; int r; AGAIN(r, poll(&p, 1, -1)); return r > 0;
}
static int64_t get(Fd *f, void *to, size_t n) { int64_t r; do r = read_some(f->fd, to, n); while (r < 0 && wait_here(f, false)); return r; }
static int64_t put(Fd *f, const void *from, size_t n) { int64_t r; do r = write_some(f->fd, from, n); while (r < 0 && wait_here(f, true)); return r; }
static int64_t write_all(Fd *f, const char *from, size_t n) {
    while (n) {
        int64_t r = put(f, from, n);
        if (r <= 0) return r ? r : WROTE_NONE;
        from += r; n -= (size_t)r;
    }
    return 0;
}
/* Everything there is, or no more than `most`. */
static int64_t read_all(Fd *f, ClackVec *out, int64_t most) {
    int fd = f->fd;
    size_t had = out->len, room = 8192;
    struct stat st;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0) {
        off_t at = lseek(fd, 0, SEEK_CUR);
        if (at >= 0 && at < st.st_size) room = (size_t)(st.st_size - at) + 1;
    }
    out->elem_size = 1;
    for (;;) {
        size_t want = room;
        if (most >= 0 && (int64_t)(out->len - had + want) > most) want = (size_t)(most - (int64_t)(out->len - had));
        if (!want) break;
        clack_vec_reserve(out, want);
        int64_t r = get(f, (char *)out->data + out->len, want);
        if (r < 0) return r;
        if (!r) break;
        out->len += (size_t)r;
        if (out->len - had >= 65536) room = out->len - had;
    }
    return (int64_t)(out->len - had);
}
int64_t clack_std_fd_read(int64_t h, ClackVec *b) { return get(fd_of(h), b->data, b->len); }
int64_t clack_std_fd_read_exact(int64_t h, ClackVec *b) {
    for (size_t at = 0; at < b->len;) {
        int64_t r = get(fd_of(h), (char *)b->data + at, b->len - at);
        if (r <= 0) return r ? r : atomic_load_explicit(&fd_of(h)->waits, memory_order_relaxed) ? EOF_IN_TASK : EOF_EARLY;
        at += (size_t)r;
    }
    return 0;
}
int64_t clack_std_fd_read_all(int64_t h, ClackVec *out, int64_t most) { return read_all(fd_of(h), out, most); }
int64_t clack_std_fd_write(int64_t h, ClackVec *b) { return put(fd_of(h), b->data, b->len); }
int64_t clack_std_fd_write_text(int64_t h, ClackString s) { return write_all(fd_of(h), s.data, s.len); }
int64_t clack_std_fd_write_all(int64_t h, ClackVec *b) { return write_all(fd_of(h), (const char *)b->data, b->len); }
/* what: 0 read some, 1 read exactly, 2 write all */
int64_t clack_std_fd_at(int64_t h, ClackVec *b, uint64_t at, int64_t what) {
    for (size_t done = 0;;) {
        if (done == b->len && what) return 0;
        ssize_t r;
        AGAIN(r, what == 2 ? pwrite(fd_of(h)->fd, (char *)b->data + done, b->len - done, (off_t)(at + done)) : pread(fd_of(h)->fd, (char *)b->data + done, b->len - done, (off_t)(at + done)));
        if (r < 0) return FAIL;
        if (!what) return r;
        if (!r) return what == 2 ? WROTE_NONE : EOF_EARLY;
        done += (size_t)r;
    }
}
int64_t clack_std_fd_seek(int64_t h, int64_t by, int64_t from) {
    off_t r = lseek(fd_of(h)->fd, (off_t)by, from == 0 ? SEEK_SET : from == 1 ? SEEK_CUR : SEEK_END);
    return r < 0 ? FAIL : r;
}
int64_t clack_std_fd_sync(int64_t h, int64_t what) {
    int r, fd = fd_of(h)->fd;
    (void)what;
#ifdef __APPLE__
    AGAIN(r, fcntl(fd, F_FULLFSYNC));
    if (r < 0 && (errno == ENOTSUP || errno == ENOTTY || errno == EINVAL)) AGAIN(r, fsync(fd));  /* a file system without it */
#else
    AGAIN(r, what ? fdatasync(fd) : fsync(fd));
#endif
    return r < 0 ? FAIL : 0;
}
static struct timespec at_ns(int64_t n) {
    int64_t s = n / 1000000000, ns = n % 1000000000;
    if (ns < 0) { ns += 1000000000; --s; }
    return (struct timespec){(time_t)s, (long)ns};
}
int64_t clack_std_fd_set(int64_t h, int64_t what, int64_t a, int64_t b) {
    int r = 0, fd = fd_of(h)->fd;
    if (what == 0) AGAIN(r, fchmod(fd, (mode_t)a));
    if (what == 1) AGAIN(r, ftruncate(fd, (off_t)a));
    if (what == 2 || (what >= 4 && what < 8)) {  /* 4 and more: 1 for the time of the change, a, and 2 for that of the last use, b */
        int sets = what == 2 ? 1 : (int)what - 4;
        struct timespec t[2] = {{0, UTIME_OMIT}, {0, UTIME_OMIT}};
        if (sets & 1) t[1] = at_ns(a);
        if (sets & 2) t[0] = at_ns(b);
        r = futimens(fd, t);
    }
    if (what == 3) AGAIN(r, flock(fd, a == 0 ? LOCK_EX : a == 1 ? LOCK_SH : LOCK_UN));
    return r < 0 ? FAIL : 0;
}

/* ---- a buffer before a file ---- */
typedef struct { atomic_long users; int64_t h; size_t room, from, to; uint8_t *data; bool shared; } Buf;
int64_t clack_std_buf_keep(int64_t b);
void clack_std_buf_drop(int64_t h);
static Buf *buf_of(int64_t b) { return (Buf *)(intptr_t)b; }
/* Whoever reads the standard input shares one buffer: what one of them has read ahead is there for the next. */
static _Atomic(Buf *) input;
static pthread_once_t input_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t input_lock;
static void input_lock_init(void) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&input_lock, &attr);
    pthread_mutexattr_destroy(&attr);
}
static int64_t buf_make(int64_t h, int64_t room);
int64_t clack_std_buf_new(int64_t h, int64_t room, bool writes) {
    (void)writes;
    if (fd_of(h)->fd) return buf_make(h, room);
    pthread_once(&input_once, input_lock_init);
    pthread_mutex_lock(&input_lock);
    Buf *b = atomic_load_explicit(&input, memory_order_relaxed);
    if (!b) {
        b = buf_of(buf_make(h, room));
        b->shared = true;
        atomic_store_explicit(&input, b, memory_order_relaxed);
    }
    atomic_fetch_add_explicit(&b->users, 1, memory_order_relaxed);
    return (int64_t)(intptr_t)b;
}
static int64_t buf_make(int64_t h, int64_t room) {
    Buf *b = clack_calloc(1, sizeof *b);
    atomic_init(&b->users, 1);
    b->h = clack_std_fd_keep(h); b->room = room > 0 ? (size_t)room : 8192; b->data = clack_alloc(b->room);
    return (int64_t)(intptr_t)b;
}
int64_t clack_std_buf_keep(int64_t b) {
    if (!b) return 0;
    if (buf_of(b)->shared) pthread_mutex_lock(&input_lock);
    atomic_fetch_add_explicit(&buf_of(b)->users, 1, memory_order_relaxed);
    return b;
}
void clack_std_buf_drop(int64_t h) {
    if (!h) return;
    Buf *b = buf_of(h);
    bool shared = b->shared;
    long prev = atomic_fetch_sub_explicit(&b->users, 1, memory_order_acq_rel);
    if (shared) pthread_mutex_unlock(&input_lock);
    if (prev != 1) return;
    clack_std_fd_drop(b->h);
    clack_free(b->data); clack_free(b);
}
static int64_t more(Buf *b) {  /* 0 at the end */
    if (b->from < b->to) return 1;
    int64_t r = get(fd_of(b->h), b->data, b->room);
    b->from = 0; b->to = r > 0 ? (size_t)r : 0;
    return r;
}
int64_t clack_std_buf_until(int64_t h, uint8_t end, ClackVec *out) {
    Buf *b = buf_of(h); size_t had = out->len;
    out->elem_size = 1;
    for (;;) {
        int64_t r = more(b);
        if (r < 0) return r;
        if (!r) break;
        uint8_t *from = b->data + b->from, *at = memchr(from, end, b->to - b->from);
        size_t n = at ? (size_t)(at - from) + 1 : b->to - b->from;
        clack_vec_reserve(out, n);
        memcpy((uint8_t *)out->data + out->len, from, n);
        out->len += n; b->from += n;
        if (at) break;
    }
    return (int64_t)(out->len - had);
}
int64_t clack_std_buf_see(int64_t h, ClackVec *out) {
    Buf *b = buf_of(h); int64_t r = more(b);
    if (r < 0) return r;
    *out = (ClackVec){b->data + b->from, b->to - b->from, 0, 1};
    return 0;
}
void clack_std_buf_skip(int64_t h, size_t n) { Buf *b = buf_of(h); b->from += n < b->to - b->from ? n : b->to - b->from; }
int64_t clack_std_buf_read(int64_t h, ClackVec *out) {
    Buf *b = buf_of(h); int64_t r = out->len ? more(b) : 0;
    if (r <= 0) return r;
    size_t n = b->to - b->from < out->len ? b->to - b->from : out->len;
    memcpy(out->data, b->data + b->from, n); b->from += n;
    return (int64_t)n;
}
int64_t clack_std_buf_read_exact(int64_t h, ClackVec *out) {
    for (size_t at = 0; at < out->len;) {
        ClackVec rest = *out; rest.data = out->data + at; rest.len -= at;
        int64_t r = clack_std_buf_read(h, &rest);
        if (r <= 0) return r ? r : EOF_EARLY;
        at += (size_t)r;
    }
    return 0;
}
int64_t clack_std_buf_read_all(int64_t h, ClackVec *out) {
    Buf *b = buf_of(h); size_t n = b->to - b->from;
    out->elem_size = 1;
    clack_vec_reserve(out, n);
    if (n) memcpy((char *)out->data + out->len, b->data + b->from, n);
    out->len += n; b->from = b->to = 0;
    int64_t r = read_all(fd_of(b->h), out, -1);
    return r < 0 ? r : r + (int64_t)n;
}
/* ---- files by their path ---- */
/* flags: 1 read, 2 write, 4 append, 8 empty it, 16 make it, 32 make it and it must be new; from bit 8 on, flags of the system */
int64_t clack_std_fs_open(ClackString p, int64_t how, int64_t mode) {
    PATH(at, p);
    int f = O_CLOEXEC | ((int)(how >> 8) & ~O_ACCMODE), fd;
    bool w = how & 2, a = how & 4;
    if (!(how & 7) || (!w && !a && how & 56) || (a && how & 8 && !(how & 32))) { DONE(at); return how & 7 && !(how & 2) ? CUT_WITHOUT_WRITE : how & 7 ? CUT_WITHOUT_WRITE : -(int64_t)EINVAL; }
    f |= how & 1 ? (w || a ? O_RDWR : O_RDONLY) : O_WRONLY;
    if (a) f |= O_APPEND;
    if (how & 32) f |= O_CREAT | O_EXCL;
    else { if (how & 16) f |= O_CREAT; if (how & 8) f |= O_TRUNC; }
    AGAIN(fd, open(at, f, (mode_t)mode));
    DONE(at);
    return opened(fd);
}
static int64_t stat_into(const struct stat *st, ClackVec *out) {
#ifdef __APPLE__
#define NS(x) st->st_##x##timespec
    int64_t born = (int64_t)st->st_birthtimespec.tv_sec, born_ns = st->st_birthtimespec.tv_nsec;
#else
#define NS(x) st->st_##x##tim
    int64_t born = -1, born_ns = 0;
#endif
    int64_t v[] = {st->st_mode, st->st_size, NS(m).tv_sec, NS(m).tv_nsec, NS(a).tv_sec, NS(a).tv_nsec, NS(c).tv_sec, NS(c).tv_nsec, born, born_ns,
        st->st_uid, st->st_gid, (int64_t)st->st_ino, (int64_t)st->st_dev, (int64_t)st->st_nlink, st->st_blocks, st->st_blksize, (int64_t)st->st_rdev};
    out->elem_size = sizeof(int64_t);
    for (size_t i = 0; i < sizeof v / sizeof *v; ++i) clack_vec_push_raw(out, &v[i]);
    return 0;
}
int64_t clack_std_fs_stat(ClackString p, bool follow, ClackVec *out) {
    PATH(at, p);
    struct stat st; int r = follow ? stat(at, &st) : lstat(at, &st);
    DONE(at);
    return r < 0 ? FAIL : stat_into(&st, out);
}
int64_t clack_std_fs_fstat(int64_t h, ClackVec *out) { struct stat st; return fstat(fd_of(h)->fd, &st) < 0 ? FAIL : stat_into(&st, out); }
int64_t clack_std_fs_read(ClackString p, ClackVec *out) {
    PATH(at, p);
    int fd; AGAIN(fd, open(at, O_RDONLY | O_CLOEXEC));
    DONE(at);
    if (fd < 0) return FAIL;
    Fd f = {.fd = fd}; int64_t r = read_all(&f, out, -1);
    close(fd);
    return r;
}
static int64_t whole_file(ClackString p, const char *from, size_t n) {
    PATH(at, p);
    int fd; AGAIN(fd, open(at, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666));
    DONE(at);
    if (fd < 0) return FAIL;
    Fd f = {.fd = fd}; int64_t r = write_all(&f, from, n);
    close(fd);
    return r;
}
int64_t clack_std_fs_write(ClackString p, ClackVec *b) { return whole_file(p, (const char *)b->data, b->len); }
static int64_t make_all(char *at, mode_t mode) {
    struct stat st;
    if (!*at || !mkdir(at, mode)) return 0;
    if (errno == ENOENT) {
        char *slash = strrchr(at, '/');
        while (slash && slash > at && slash[-1] == '/') --slash;
        if (!slash || slash == at) return FAIL;
        *slash = 0; int64_t r = make_all(at, mode); *slash = '/';
        if (r < 0) return r;
        if (!mkdir(at, mode)) return 0;
    }
    int e = errno;
    if (!stat(at, &st) && S_ISDIR(st.st_mode)) return 0;
    return -(int64_t)e;
}
int64_t clack_std_fs_mkdir(ClackString p, int64_t mode, bool all) {
    if (!all) {
        PATH(at, p);
        int64_t r = mkdir(at, (mode_t)mode) < 0 ? FAIL : 0;
        DONE(at);
        return r;
    }
    if (has_nul(p)) return HAS_NUL;
    while (p.len > 1 && p.data[p.len - 1] == '/') --p.len;
    p.cap = 0;
    ClackCStr at_cs;
    if (!clack_cstr_open(&at_cs, p)) return HAS_NUL;
    char *at = at_cs.heap ? at_cs.heap : at_cs.room;
    if (!p.len) at[0] = 0;
    int64_t r = make_all(at, (mode_t)mode);
    clack_cstr_close(&at_cs);
    return r;
}
/* Goes by the open directory, never by the path again: nobody can put a link in the way. */
static int64_t remove_in(int dir, const char *name) {
    int fd = openat(dir, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
        if (errno != ENOTDIR && errno != ELOOP) return FAIL;
        return unlinkat(dir, name, 0) < 0 && errno != ENOENT ? FAIL : 0;
    }
    DIR *d = fdopendir(fd);
    if (!d) { int64_t r = FAIL; close(fd); return r; }
    int64_t r = 0;
    for (bool found = true; found && !r;) {  /* what was removed may have moved the others */
        found = false; rewinddir(d);
        for (struct dirent *e; !r && (e = readdir(d));) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            found = true;
            bool folder = e->d_type == DT_DIR || e->d_type == DT_UNKNOWN;
            if (folder) r = remove_in(fd, e->d_name);
            else if (unlinkat(fd, e->d_name, 0) < 0 && errno != ENOENT) r = FAIL;
        }
    }
    closedir(d);
    if (!r && unlinkat(dir, name, AT_REMOVEDIR) < 0 && errno != ENOENT) r = FAIL;
    return r;
}
/* what: 0 a file, 1 an empty directory, 2 a directory with all in it */
int64_t clack_std_fs_remove(ClackString p, int64_t what) {
    PATH(at, p);
    struct stat st; int64_t r;
    if (what == 0) r = unlink(at) < 0 ? FAIL : 0;
    else if (what == 1) r = rmdir(at) < 0 ? FAIL : 0;
    else if (lstat(at, &st) < 0) r = FAIL;
    else if (S_ISLNK(st.st_mode)) r = unlink(at) < 0 ? FAIL : 0;
    else if (!S_ISDIR(st.st_mode)) r = -(int64_t)ENOTDIR;
    else r = remove_in(AT_FDCWD, at);
    DONE(at);
    return r;
}
int64_t clack_std_fs_two(ClackString a, ClackString b, int64_t what) {
    if (has_nul(b)) return HAS_NUL;
    PATH(x, a); PATH(y, b);
    int64_t r = (what == 0 ? rename(x, y) : what == 1 ? linkat(AT_FDCWD, x, AT_FDCWD, y, 0) : symlink(x, y)) < 0 ? FAIL : 0;
    DONE(x); DONE(y);
    return r;
}
int64_t clack_std_fs_copy(ClackString a, ClackString b) {
    if (has_nul(b)) return HAS_NUL;
    PATH(x, a); PATH(y, b);
    struct stat st; int64_t r = 0; int in, out = -1;
    AGAIN(in, open(x, O_RDONLY | O_CLOEXEC));
    if (in < 0 || fstat(in, &st) < 0) r = FAIL;
    else if (!S_ISREG(st.st_mode)) r = -(int64_t)EINVAL;
    else {
        AGAIN(out, open(y, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, st.st_mode & 07777));
        if (out < 0) r = FAIL;
        else {
            static const size_t room = 1 << 17;
            struct stat to;
            if (!fstat(out, &to) && S_ISREG(to.st_mode)) fchmod(out, st.st_mode & 07777);
            char *b_ = clack_alloc(room); Fd to_ = {.fd = out};
            for (int64_t n; r >= 0 && (n = read_some(in, b_, room)) != 0;) {
                int64_t w = n < 0 ? n : write_all(&to_, b_, (size_t)n);
                r = w < 0 ? w : r + n;
            }
            clack_free(b_);
            close(out);
        }
    }
    if (in >= 0) close(in);
    DONE(x); DONE(y);
    return r;
}
/* what: 0 where a link leads, 1 the real path */
static int64_t link_text(ClackString p, int64_t what, ClackString *out) {
    PATH(at, p);
    int64_t r = 0;
    if (what) {
        char *real = realpath(at, NULL);
        if (real) { *out = clack_str_from_cstr(real); free(real); } else r = FAIL;
    } else for (size_t room = 256;; room *= 2) {
        char *b = clack_alloc(room);
        ssize_t n = readlink(at, b, room);
        if (n < 0) r = FAIL; else if ((size_t)n < room) *out = text(b, (size_t)n);
        clack_free(b);
        if (n < 0 || (size_t)n < room) break;
    }
    DONE(at);
    return r;
}
ClackString clack_std_fs_link_text(ClackString p, int64_t what, int64_t *e) { ClackString out = none(); *e = link_text(p, what, &out); return out; }
int64_t clack_std_fs_chmod(ClackString p, int64_t mode) { PATH(at, p); int r; AGAIN(r, chmod(at, (mode_t)mode)); DONE(at); return r < 0 ? FAIL : 0; }
int64_t clack_std_fs_chown(ClackString p, int64_t uid, int64_t gid, bool follow) {
    PATH(at, p);
    int r = follow ? chown(at, (uid_t)uid, (gid_t)gid) : lchown(at, (uid_t)uid, (gid_t)gid);
    DONE(at);
    return r < 0 ? FAIL : 0;
}
static void push_number(ClackVec *v, int64_t n) { push_text(v, clack_str_from_i64(n)); }
static int64_t list(ClackString p, ClackVec *out) {
    PATH(at, p);
    DIR *d = opendir(at);
    DONE(at);
    if (!d) return FAIL;
    errno = 0;
    for (struct dirent *e; (e = readdir(d));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        push_text(out, clack_str_from_cstr(e->d_name));
        push_number(out, e->d_type == DT_UNKNOWN ? 0 : DTTOIF(e->d_type));
        push_number(out, (int64_t)e->d_ino);
    }
    int64_t r = errno ? FAIL : 0;
    closedir(d);
    return r;
}
/* For each: its name, its type, its number. */
ClackVec clack_std_fs_list(ClackString p, int64_t *e) { ClackVec out = clack_vec_new(sizeof(ClackString)); *e = list(p, &out); return out; }

/* ---- the environment ---- */
static pthread_rwlock_t env_lock = PTHREAD_RWLOCK_INITIALIZER;
ClackString clack_std_env_get(ClackString k, bool *ok) {
    ClackCStr name;
    ClackString out = none();
    *ok = false;
    if (!clack_cstr_open(&name, k)) return out;
    pthread_rwlock_rdlock(&env_lock);
    const char *v = getenv(name.p);
    if (v) { *ok = true; out = clack_str_from_cstr(v); }
    pthread_rwlock_unlock(&env_lock);
    clack_cstr_close(&name);
    return out;
}
void clack_std_env_put(ClackString k, ClackString v, bool there) {
    ClackCStr name, value;
    if (!k.len || memchr(k.data, '=', k.len) || !clack_cstr_open(&name, k)) clack_panic("failed to set or remove an environment variable: Invalid argument", "std/env", 0);
    if (!clack_cstr_open(&value, v)) { clack_cstr_close(&name); clack_panic("failed to set or remove an environment variable: Invalid argument", "std/env", 0); }
    pthread_rwlock_wrlock(&env_lock);
    if (there) setenv(name.p, value.p, 1); else unsetenv(name.p);
    pthread_rwlock_unlock(&env_lock);
    clack_cstr_close(&value);
    clack_cstr_close(&name);
}
ClackVec clack_std_env_all(void) {
    ClackVec out = clack_vec_new(sizeof(ClackString));
    pthread_rwlock_rdlock(&env_lock);
    for (char **e = environ; e && *e; ++e) {
        const char *eq = **e ? strchr(*e + 1, '=') : NULL;
        if (!eq) continue;
        push_text(&out, text(*e, (size_t)(eq - *e)));
        push_text(&out, clack_str_from_cstr(eq + 1));
    }
    pthread_rwlock_unlock(&env_lock);
    return out;
}
/* what: 0 where we are, 1 this program, 2 for temporary files, 3 home */
ClackString clack_std_env_dir(int64_t what, int64_t *e) {
    *e = 0;
    if (what == 0) {
        char *d = getcwd(NULL, 0);
        if (!d) { *e = FAIL; return none(); }
        ClackString s = clack_str_from_cstr(d); free(d);
        return s;
    }
    if (what == 1) {
#ifdef __APPLE__
        char b[4096]; uint32_t n = sizeof b;
        if (!_NSGetExecutablePath(b, &n)) return clack_str_from_cstr(b);
        *e = -(int64_t)ENAMETOOLONG;
#else
        char b[4096]; ssize_t n = readlink("/proc/self/exe", b, sizeof b);
        if (n >= 0) return text(b, (size_t)n);
        *e = FAIL;
#endif
        return none();
    }
    bool ok; ClackString v = clack_std_env_get(what == 2 ? CLACK_STR("TMPDIR", 6) : CLACK_STR("HOME", 4), &ok);
    if (ok) return v;
    if (what == 2) {
#ifdef __APPLE__
        char b[1024]; size_t n = confstr(_CS_DARWIN_USER_TEMP_DIR, b, sizeof b);
        if (n && n <= sizeof b) return clack_str_from_cstr(b);
#endif
        return clack_str_from_cstr("/tmp");
    }
    struct passwd pw, *found = NULL; char b[4096];
    if (!getpwuid_r(getuid(), &pw, b, sizeof b, &found) && found) return clack_str_from_cstr(pw.pw_dir);
    *e = -1;
    return none();
}
int64_t clack_std_env_chdir(ClackString p) { PATH(at, p); int r = chdir(at); DONE(at); return r < 0 ? FAIL : 0; }

/* ---- time ---- */
int64_t clack_std_time_now(int64_t what) {
    struct timespec t;
#ifdef __APPLE__
    clock_gettime(what ? CLOCK_UPTIME_RAW : CLOCK_REALTIME, &t);
#else
    clock_gettime(what ? CLOCK_MONOTONIC : CLOCK_REALTIME, &t);
#endif
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}
int64_t clack_std_time_wall(uint32_t *nanos) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    *nanos = (uint32_t)t.tv_nsec;
    return (int64_t)t.tv_sec;
}
void clack_std_time_sleep(uint64_t secs, uint32_t nanos) {
    while (secs || nanos) {
        time_t part = secs > 1000000000 ? 1000000000 : (time_t)secs;
        struct timespec t = {part, nanos};
        secs -= (uint64_t)part; nanos = 0;
        while (nanosleep(&t, &t) < 0 && errno == EINTR) {}
    }
}
int64_t clack_std_thread_cpus(void) { long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? n : 1; }
void clack_std_thread_yield(void) { sched_yield(); }
/* The name a debugger and `ps -M` show for this thread; the system keeps 15 or 63 bytes of it. */
void clack_std_thread_name(ClackString name) {
    char short_[16]; size_t n = name.len < sizeof(short_) - 1 ? name.len : sizeof(short_) - 1;
    if (n) memcpy(short_, name.data, n);
    short_[n] = 0;
#if defined(__APPLE__)
    pthread_setname_np(short_);
#elif defined(__linux__)
    pthread_setname_np(pthread_self(), short_);
#endif
}

/* ---- processes ---- */
int64_t clack_std_proc_id(int64_t what) { return what == 2 ? errno : what ? getppid() : getpid(); }
void clack_std_proc_exit(int32_t code) { clack_io_flush(); exit(code); }
void clack_std_proc_abort(void) { abort(); }
typedef struct { atomic_long users; pid_t pid; bool done, ends; int raw; } Proc;
static Proc *proc_of(int64_t h) { return (Proc *)(intptr_t)h; }
int64_t clack_std_proc_keep(int64_t h) { if (h) atomic_fetch_add_explicit(&proc_of(h)->users, 1, memory_order_relaxed); return h; }
void clack_std_proc_drop(int64_t h) {
    if (!h || atomic_fetch_sub_explicit(&proc_of(h)->users, 1, memory_order_acq_rel) != 1) return;
    Proc *p = proc_of(h);
    if (p->ends && !p->done && !kill(p->pid, SIGKILL)) { pid_t r; AGAIN(r, waitpid(p->pid, NULL, 0)); (void)r; }
    clack_free(p);
}
/* The program ends with the last one who holds it. */
void clack_std_proc_ends(int64_t h) { proc_of(h)->ends = true; }
int64_t clack_std_proc_pid(int64_t h) { return proc_of(h)->pid; }
int64_t clack_std_proc_wait(int64_t h, bool block, int64_t *raw) {
    Proc *p = proc_of(h);
    if (!p->done) {
        pid_t r; bool look = block && clack_stoppable();
        for (int64_t ms = 1;; ms = ms < 16 ? ms * 2 : 20) {
            AGAIN(r, waitpid(p->pid, &p->raw, block && !look ? 0 : WNOHANG));
            if (r || !look) break;
            if (cut_short()) return FAIL;
            clack_stop_ops->nap(ms);
        }
        if (r < 0) return FAIL;
        if (!r) return 0;
        p->done = true;
    }
    *raw = p->raw;
    return 1;
}
int64_t clack_std_proc_kill(int64_t h) { Proc *p = proc_of(h); return p->done || !kill(p->pid, SIGKILL) ? 0 : FAIL; }

/* What the new process needs is made before the fork: after it, only calls that are safe there. */
typedef struct { char *program, *dir, **argv, **envp; int io[3]; int64_t group, uid, gid; } Plan;
static char *copied(ClackString s) { char *c = clack_alloc(s.len + 1); if (s.len) memcpy(c, s.data, s.len); c[s.len] = 0; return c; }
static ClackString at_text(ClackVec *v, size_t i) { return ((ClackString *)v->data)[i]; }
static bool plan(Plan *p, ClackString program, ClackVec *args, ClackVec *envs, ClackVec *how, ClackString dir) {
    int64_t *h = (int64_t *)(void *)how->data;
    bool bad = has_nul(program) || has_nul(dir);
    for (size_t i = 0; i < args->len; ++i) bad |= has_nul(at_text(args, i));
    for (size_t i = 0; i < envs->len; ++i) bad |= has_nul(at_text(envs, i));
    if (bad) return false;
    p->program = copied(program); p->dir = dir.len ? copied(dir) : NULL; p->group = h[6]; p->uid = h[8]; p->gid = h[9];
    p->argv = clack_calloc(args->len + 1, sizeof(char *));
    for (size_t i = 0; i < args->len; ++i) p->argv[i] = copied(at_text(args, i));
    p->envp = NULL;
    if (envs->len || h[7]) {
        size_t n = 0, had = 0;
        pthread_rwlock_rdlock(&env_lock);
        while (!h[7] && environ && environ[had]) ++had;
        p->envp = clack_calloc(had + envs->len / 2 + 1, sizeof(char *));
        for (size_t i = 0; i < had; ++i) p->envp[n++] = copied((ClackString){environ[i], strlen(environ[i]), 0});
        pthread_rwlock_unlock(&env_lock);
        for (size_t i = 0; i + 1 < envs->len; i += 2) {
            ClackString k = at_text(envs, i), v = at_text(envs, i + 1);
            for (size_t j = 0; j < n; ++j) if (!strncmp(p->envp[j], k.data ? k.data : "", k.len) && p->envp[j][k.len] == '=') { clack_free(p->envp[j]); p->envp[j--] = p->envp[--n]; p->envp[n] = NULL; }
            if (!v.len) continue;  /* it is taken away; what is set begins with `=` */
            ClackString both = clack_str_concat(k, v); p->envp[n++] = copied(both); clack_str_drop(&both);
        }
    }
    return true;
}
static void plan_free(Plan *p) {
    for (char **a = p->argv; *a; ++a) clack_free(*a);
    for (char **a = p->envp; a && *a; ++a) clack_free(*a);
    clack_free(p->argv); clack_free(p->envp); clack_free(p->program); clack_free(p->dir);
}
/* All but the program itself; false with what is wrong in errno. */
static bool prepared(Plan *p) {
    for (int i = 0; i < 3; ++i) if (p->io[i] >= 0 && p->io[i] < 3 && p->io[i] != i) { p->io[i] = fcntl(p->io[i], F_DUPFD_CLOEXEC, 3); if (p->io[i] < 0) return false; }
    for (int i = 0; i < 3; ++i) {
        if (p->io[i] == i) { if (fcntl(i, F_SETFD, 0) < 0) return false; }
        else if (p->io[i] >= 0) { int r; AGAIN(r, dup2(p->io[i], i)); if (r < 0) return false; }
    }
    if (p->gid >= 0 && setgid((gid_t)p->gid) < 0) return false;
    if (p->uid >= 0) {
        if (!getuid() && p->gid < 0 && setgroups(0, NULL) < 0) return false;
        if (setuid((uid_t)p->uid) < 0) return false;
    }
    if (p->group >= 0 && setpgid(0, (pid_t)p->group) < 0) return false;
    if (p->dir && chdir(p->dir) < 0) return false;
    sigset_t open; sigemptyset(&open); pthread_sigmask(SIG_SETMASK, &open, NULL);
    signal(SIGPIPE, SIG_DFL);
    return true;
}
/* Never comes back when it goes well. */
static void run_it(Plan *p) { if (p->envp) environ = p->envp; execvp(p->program, p->argv); }
static void become(Plan *p) { if (prepared(p)) run_it(p); }
/* In the new process, between fork and exec, where `pre_exec` runs what it was given. */
static Plan forked; static int forked_said;
static int make_pipe(int v[2]) {
#ifdef __linux__
    return pipe2(v, O_CLOEXEC);
#else
    if (pipe(v) < 0) return -1;
    fcntl(v[0], F_SETFD, FD_CLOEXEC); fcntl(v[1], F_SETFD, FD_CLOEXEC);
    return 0;
#endif
}
static int64_t ways(Plan *p, int64_t *how, int ours[3], int theirs[3]) {
    for (int i = 0; i < 3; ++i) {
        ours[i] = theirs[i] = p->io[i] = -1;
        int64_t kind = how[2 * i];
        if (kind == 2) { p->io[i] = theirs[i] = open("/dev/null", (i ? O_WRONLY : O_RDONLY) | O_CLOEXEC); if (theirs[i] < 0) return FAIL; }
        if (kind == 3) {
            int v[2]; if (make_pipe(v) < 0) return FAIL;
            p->io[i] = theirs[i] = v[i ? 1 : 0]; ours[i] = v[i ? 0 : 1];
        }
        if (kind == 4) p->io[i] = fd_of(how[2 * i + 1])->fd;
    }
    return 0;
}
#ifdef __APPLE__
#include <spawn.h>
/* What needs nothing between fork and exec: fork copies the map of the whole memory and stops malloc for it, 10 ms and more in a
   big program; this does not. 0 or an errno; -1 when it takes a fork: another user, or a name that is looked up elsewhere. */
static int spawn_it(Plan *p, pid_t *pid) {
    bool path = strchr(p->program, '/') != NULL;
    if (p->uid >= 0 || p->gid >= 0 || (!path && p->envp) || (p->dir && path && *p->program != '/')) return -1;
    for (int i = 0; i < 3; ++i) if (p->io[i] >= 0 && p->io[i] < 3 && p->io[i] != i) return -1;
    posix_spawn_file_actions_t files; posix_spawnattr_t how; sigset_t none, usual; short flags = POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
    int e = posix_spawn_file_actions_init(&files);
    if (e) return e;
    if ((e = posix_spawnattr_init(&how))) { posix_spawn_file_actions_destroy(&files); return e; }
    for (int i = 0; i < 3 && !e; ++i) if (p->io[i] >= 0) e = p->io[i] == i ? posix_spawn_file_actions_addinherit_np(&files, i) : posix_spawn_file_actions_adddup2(&files, p->io[i], i);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"  /* the name without _np is only there from macOS 26 on */
    if (!e && p->dir) e = posix_spawn_file_actions_addchdir_np(&files, p->dir);
#pragma clang diagnostic pop
    if (!e && p->group >= 0) { flags |= POSIX_SPAWN_SETPGROUP; e = posix_spawnattr_setpgroup(&how, (pid_t)p->group); }
    sigemptyset(&none); sigemptyset(&usual); sigaddset(&usual, SIGPIPE);
    if (!e) e = posix_spawnattr_setsigmask(&how, &none);
    if (!e) e = posix_spawnattr_setsigdefault(&how, &usual);
    if (!e) e = posix_spawnattr_setflags(&how, flags);
    if (!e) { pthread_rwlock_rdlock(&env_lock); e = posix_spawnp(pid, p->program, &files, &how, p->argv, p->envp ? p->envp : environ); pthread_rwlock_unlock(&env_lock); }
    posix_spawnattr_destroy(&how); posix_spawn_file_actions_destroy(&files);
    return e;
}
#else
static int spawn_it(Plan *p, pid_t *pid) { (void)p; (void)pid; return -1; }
#endif
int64_t clack_std_proc_spawn(ClackString program, ClackVec *args, ClackVec *envs, ClackVec *how, ClackString dir, bool hold, ClackVec *out) {
    Plan p; int ours[3] = {-1, -1, -1}, theirs[3] = {-1, -1, -1}, said[2] = {-1, -1};
    if (!plan(&p, program, args, envs, how, dir)) return HAS_NUL;
    clack_io_flush();
    int64_t r = ways(&p, (int64_t *)(void *)how->data, ours, theirs);
    pid_t pid = -1; int none = !r && !hold ? spawn_it(&p, &pid) : -1;  /* what did not start, or -1: with a fork */
    if (none > 0) r = -(int64_t)none;
    if (none < 0 && !r && make_pipe(said) < 0) r = FAIL;
    if (none < 0 && !r) {
        pthread_rwlock_rdlock(&env_lock);
        pid = fork();
        if (!pid) {
            if (hold && prepared(&p)) { forked = p; forked_said = said[1]; return 0; }
            if (!hold) become(&p);
            int e = errno;
            (void)!write(said[1], &e, sizeof e);
            _exit(127);
        }
        if (pid < 0) r = FAIL;
        pthread_rwlock_unlock(&env_lock);
    }
    if (said[1] >= 0) close(said[1]);
    if (none < 0 && !r) {
        int e = 0; ssize_t n; AGAIN(n, read(said[0], &e, sizeof e));
        if (n == (ssize_t)sizeof e) { int raw; pid_t w; AGAIN(w, waitpid(pid, &raw, 0)); r = -(int64_t)e; }
    }
    if (said[0] >= 0) close(said[0]);
    for (int i = 0; i < 3; ++i) if (theirs[i] >= 0) close(theirs[i]);
    out->elem_size = sizeof(int64_t);
    for (int i = 0; i < 3; ++i) {
        if (r < 0) { if (ours[i] >= 0) close(ours[i]); continue; }
        int64_t h = ours[i] >= 0 ? clack_std_fd_wrap(ours[i]) : 0;
        clack_vec_push_raw(out, &h);
    }
    plan_free(&p);
    if (r < 0) return r;
    Proc *made = clack_calloc(1, sizeof *made);
    atomic_init(&made->users, 1); made->pid = pid;
    return (int64_t)(intptr_t)made;
}
/* The end of what `pre_exec` was given: with 0 the program starts, and else that is why it does not. */
void clack_std_proc_go(int64_t e) {
    int why = (int)e; if (!why) { run_it(&forked); why = errno; }
    (void)!write(forked_said, &why, sizeof why);
    _exit(127);
}
int64_t clack_std_proc_exec(ClackString program, ClackVec *args, ClackVec *envs, ClackVec *how, ClackString dir) {
    Plan p; int ours[3] = {-1, -1, -1}, theirs[3] = {-1, -1, -1};
    if (!plan(&p, program, args, envs, how, dir)) return HAS_NUL;
    clack_io_flush();
    int64_t r = ways(&p, (int64_t *)(void *)how->data, ours, theirs);
    if (!r) {
        if (p.envp) pthread_rwlock_wrlock(&env_lock);
        char **saved_env = environ;
        become(&p);
        r = FAIL;
        environ = saved_env;
        if (p.envp) pthread_rwlock_unlock(&env_lock);
    }
    for (int i = 0; i < 3; ++i) {
        if (theirs[i] >= 0) close(theirs[i]);
        if (ours[i] >= 0) close(ours[i]);
    }
    plan_free(&p);
    return r;
}
/* Reads both to their ends at the same time, so that neither fills up while the other is waited for. */
int64_t clack_std_proc_both(int64_t a, ClackVec *x, int64_t b, ClackVec *y) {
    x->elem_size = y->elem_size = 1;
    if (!a || !b) return a ? read_all(fd_of(a), x, -1) : b ? read_all(fd_of(b), y, -1) : 0;
    struct pollfd p[2] = {{fd_of(a)->fd, POLLIN, 0}, {fd_of(b)->fd, POLLIN, 0}};
    ClackVec *to[2] = {x, y};
    while (p[0].fd >= 0 || p[1].fd >= 0) {
        bool look = clack_stoppable();
        int n; AGAIN(n, poll(p, 2, look ? 20 : -1));
        if (look && cut_short()) return FAIL;
        if (n < 0) return FAIL;
        for (int i = 0; i < 2; ++i) {
            if (p[i].fd < 0 || !p[i].revents) continue;
            clack_vec_reserve(to[i], 65536);
            int64_t r = read_some(p[i].fd, (char *)to[i]->data + to[i]->len, 65536);
            if (r < 0) return r;
            if (!r) p[i].fd = -1;
            to[i]->len += (size_t)r;
        }
    }
    return 0;
}

/* ---- sockets ---- */
static int new_socket(int family) {
    int s = socket(family, SOCK_STREAM, 0);
    if (s < 0) return -1;
    fcntl(s, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    int on = 1; setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    return s;
}
/* In a task a write takes what there is room for, so that it can be stopped where nobody reads. macOS does not know MSG_DONTWAIT
 * for a write; there, as with a pipe, there is room for this much once the system says that there is some. */
static int64_t write_stopping(int fd, const void *from, size_t n) {
    struct stat st; bool full = !fstat(fd, &st) && (S_ISSOCK(st.st_mode) || S_ISFIFO(st.st_mode)); int flags = full ? fcntl(fd, F_GETFL) : 0;
    if (full && flags >= 0 && !(flags & O_NONBLOCK)) {
        if (!clack_wait_fd(fd, true, -1)) { errno = EINTR; return FAIL; }
        size_t room = PIPE_BUF;
#ifdef __APPLE__
        if (S_ISSOCK(st.st_mode)) { int low = 0; socklen_t size = sizeof low; room = !getsockopt(fd, SOL_SOCKET, SO_SNDLOWAT, &low, &size) && low > 0 ? (size_t)low : 1; }
#endif
        if (n > room) n = room;
    }
    ssize_t r; AGAIN(r, write(fd, from, n > INT_MAX ? INT_MAX : n)); return r < 0 ? FAIL : r;
}
static int connect_within(int s, const struct sockaddr *to, socklen_t n, int64_t ms) {
    bool stop = clack_stoppable(); int flags = fcntl(s, F_GETFL);
    int64_t now = ms > 0 ? clack_time_monotonic_ns() : 0;
    int64_t end = ms <= 0 ? 0 : ms > (INT64_MAX - now) / 1000000 ? INT64_MAX : now + ms * 1000000;
    if (!ms && !stop) {
        if (!connect(s, to, n)) return 0;
        if (errno != EINTR) return -1;
    } else {
        fcntl(s, F_SETFL, flags | O_NONBLOCK);
        if (connect(s, to, n) < 0 && errno != EINPROGRESS && errno != EINTR) return -1;
    }
    int r, e = 0; socklen_t size = sizeof e;
    if (stop) { errno = ETIMEDOUT; r = clack_wait_fd(s, true, ms ? ms : -1); if (!r) errno = clack_stop_ops->giving_up() ? EINTR : ETIMEDOUT; }
    else {
        struct pollfd p = {s, POLLOUT, 0};
        for (;;) {
            int wait = -1;
            if (ms > 0) {
                int64_t left = (end - clack_time_monotonic_ns() + 999999) / 1000000;
                if (left <= 0) { r = 0; break; }
                wait = left > INT_MAX ? INT_MAX : (int)left;
            }
            r = poll(&p, 1, wait);
            if (r >= 0 || errno != EINTR) break;
        }
        if (!r) errno = ETIMEDOUT;
    }
    if (r <= 0) return -1;
    getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &size);
    fcntl(s, F_SETFL, flags);
    if (e) { errno = e; return -1; }
    return 0;
}

/* An address of the network, as text and as numbers: 4 or 6, the two halves of its 128 bits, the port, the flow, the scope. */
static size_t v4_text(char *to, size_t room, uint32_t a) { return (size_t)snprintf(to, room, "%u.%u.%u.%u", a >> 24, a >> 16 & 255, a >> 8 & 255, a & 255); }
ClackString clack_std_pure_net_text(uint64_t hi, uint64_t lo) {
    char b[64]; size_t n = 0; unsigned part[8]; int from = 0, most = 0;
    if (!hi && lo >> 32 == 0xffff) { n = 7; memcpy(b, "::ffff:", 7); n += v4_text(b + 7, sizeof b - 7, (uint32_t)lo); return text(b, n); }
    for (int i = 0; i < 8; ++i) part[i] = (unsigned)((i < 4 ? hi >> (48 - 16 * i) : lo >> (112 - 16 * i)) & 65535);
    for (int i = 0; i < 8; ++i) { int k = i; while (k < 8 && !part[k]) ++k; if (k - i > most) { from = i; most = k - i; } }
    if (most < 2) from = 8;
    for (int i = 0; i < 8;) {
        if (i == from) { b[n++] = ':'; b[n++] = ':'; i += most; continue; }
        n += (size_t)snprintf(b + n, sizeof b - n, i && i != from + most ? ":%x" : "%x", part[i]); ++i;
    }
    return text(b, n);
}
typedef struct { const char *at, *end; } Reader;
static bool take(Reader *r, char c) { if (r->at == r->end || *r->at != c) return false; ++r->at; return true; }
/* A number up to `most` with no more than `digits` of them, if that is not 0. `zeros`: it may begin with one. */
static bool number(Reader *r, unsigned base, int digits, bool zeros, uint64_t most, uint64_t *out) {
    const char *from = r->at; uint64_t n = 0; int k = 0;
    for (; r->at < r->end; ++r->at, ++k) {
        char c = *r->at; unsigned d = c >= '0' && c <= '9' ? (unsigned)(c - '0') : c >= 'a' && c <= 'f' ? (unsigned)(c - 'a') + 10 : c >= 'A' && c <= 'F' ? (unsigned)(c - 'A') + 10 : 99;
        if (d >= base) break;
        n = n * base + d;
        if (n > most || (digits && k >= digits)) { r->at = from; return false; }
    }
    if (!k || (!zeros && k > 1 && *from == '0')) { r->at = from; return false; }
    *out = n; return true;
}
static bool read_v4(Reader *r, uint64_t *out) {
    Reader was = *r; uint64_t all = 0, n;
    for (int i = 0; i < 4; ++i) { if ((i && !take(r, '.')) || !number(r, 10, 3, false, 255, &n)) { *r = was; return false; } all = all << 8 | n; }
    *out = all; return true;
}
/* Up to `room` parts of an IPv6 address, the last two perhaps as an IPv4 one: how many there were. */
static int read_parts(Reader *r, unsigned *part, int room, bool *v4) {
    *v4 = false;
    for (int i = 0; i < room; ++i) {
        uint64_t n; Reader was = *r;
        if (i < room - 1) {
            if ((!i || take(r, ':')) && read_v4(r, &n)) { part[i] = (unsigned)(n >> 16); part[i + 1] = (unsigned)(n & 65535); *v4 = true; return i + 2; }
            *r = was;
        }
        if ((i && !take(r, ':')) || !number(r, 16, 4, true, 65535, &n)) { *r = was; return i; }
        part[i] = (unsigned)n;
    }
    return room;
}
static bool read_v6(Reader *r, int64_t *hi, int64_t *lo) {
    Reader was = *r; unsigned head[8] = {0}, tail[7] = {0}; bool v4;
    int n = read_parts(r, head, 8, &v4);
    if (n < 8) {
        if (v4 || !take(r, ':') || !take(r, ':')) { *r = was; return false; }
        int room = 8 - (n + 1), k = read_parts(r, tail, room, &v4);
        for (int i = 0; i < k; ++i) head[8 - k + i] = tail[i];
    }
    uint64_t h = 0, l = 0;
    for (int i = 0; i < 4; ++i) { h = h << 16 | head[i]; l = l << 16 | head[i + 4]; }
    *hi = (int64_t)h; *lo = (int64_t)l; return true;
}
static void put_numbers(ClackVec *out, const int64_t v[6]) { out->elem_size = sizeof(int64_t); for (int i = 0; i < 6; ++i) clack_vec_push_raw(out, &v[i]); }
/* what: 1 IPv4, 2 IPv6, 3 either, and 4 more with a port */
bool clack_std_pure_net_parse(ClackString s, int64_t what, ClackVec *out) {
    Reader r = {s.data, s.data + s.len}; int64_t v[6] = {0}; uint64_t n;
    if (!s.len) return false;
    if (what & 1 && read_v4(&r, &n)) {
        v[0] = 4; v[2] = (int64_t)n;
        if (!(what & 4) || (take(&r, ':') && number(&r, 10, 0, true, 65535, &n))) { v[3] = what & 4 ? (int64_t)n : 0; if (r.at == r.end) { put_numbers(out, v); return true; } }
    }
    r.at = s.data; v[3] = 0;
    if (!(what & 2) || (what & 4 && !take(&r, '[')) || !read_v6(&r, &v[1], &v[2])) return false;
    v[0] = 6;
    if (what & 4) {
        if (take(&r, '%')) { if (!number(&r, 10, 0, true, UINT32_MAX, &n)) return false; v[5] = (int64_t)n; }
        if (!take(&r, ']') || !take(&r, ':') || !number(&r, 10, 0, true, 65535, &n)) return false;
        v[3] = (int64_t)n;
    }
    if (r.at != r.end) return false;
    put_numbers(out, v); return true;
}
static uint64_t eight(const uint8_t *b) { uint64_t n = 0; for (int i = 0; i < 8; ++i) n = n << 8 | b[i]; return n; }
static void numbers_of(const struct sockaddr_storage *a, int64_t v[6]) {
    memset(v, 0, 6 * sizeof *v); v[0] = 4;
    if (a->ss_family == AF_INET) { const struct sockaddr_in *x = (const void *)a; v[2] = ntohl(x->sin_addr.s_addr); v[3] = ntohs(x->sin_port); }
    if (a->ss_family == AF_INET6) {
        const struct sockaddr_in6 *x = (const void *)a;
        v[0] = 6; v[1] = (int64_t)eight(x->sin6_addr.s6_addr); v[2] = (int64_t)eight(x->sin6_addr.s6_addr + 8);
        v[3] = ntohs(x->sin6_port); v[4] = x->sin6_flowinfo; v[5] = x->sin6_scope_id;
    }
}
static socklen_t address_of(const int64_t v[6], struct sockaddr_storage *a) {
    memset(a, 0, sizeof *a);
    if (v[0] == 4) { struct sockaddr_in *x = (void *)a; x->sin_family = AF_INET; x->sin_addr.s_addr = htonl((uint32_t)v[2]); x->sin_port = htons((uint16_t)v[3]); return sizeof *x; }
    struct sockaddr_in6 *x = (void *)a; x->sin6_family = AF_INET6; x->sin6_port = htons((uint16_t)v[3]); x->sin6_flowinfo = (uint32_t)v[4]; x->sin6_scope_id = (uint32_t)v[5];
    for (int i = 0; i < 16; ++i) x->sin6_addr.s6_addr[i] = (uint8_t)((uint64_t)v[i < 8 ? 1 : 2] >> (56 - 8 * (i & 7)));
    return sizeof *x;
}

/* The system cannot be told to stop looking for a name. In a task a thread of its own looks, and whoever is there last clears up. */
typedef struct { atomic_int users; int said[2]; char *host, port[8]; int r, e; struct addrinfo *all; } Look;
static void look_now(Look *l) { struct addrinfo want = {.ai_socktype = SOCK_STREAM}; l->r = getaddrinfo(l->host, l->port, &want, &l->all); l->e = errno; }
static void look_done(Look *l) {
    if (atomic_fetch_sub(&l->users, 1) != 1) return;
    if (l->all) freeaddrinfo(l->all);
    for (int i = 0; i < 2; ++i) if (l->said[i] >= 0) close(l->said[i]);
    clack_free(l->host); clack_free(l);
}
static void *look_there(void *x) { Look *l = x; look_now(l); (void)!write(l->said[1], "", 1); look_done(l); return NULL; }
static int make_pipe(int v[2]);
int64_t clack_std_sock_find(ClackString host, int64_t port, ClackVec *out) {
    if (has_nul(host)) return HAS_NUL;
    Look *l = clack_calloc(1, sizeof *l); pthread_t t; pthread_attr_t alone; bool there = false;
    atomic_init(&l->users, 1); l->said[0] = l->said[1] = -1;
    l->host = clack_alloc(host.len + 1); if (host.len) memcpy(l->host, host.data, host.len); l->host[host.len] = 0;
    snprintf(l->port, sizeof l->port, "%d", (int)port);
    if (clack_stoppable() && !make_pipe(l->said)) {
        atomic_store(&l->users, 2);
        pthread_attr_init(&alone); pthread_attr_setdetachstate(&alone, PTHREAD_CREATE_DETACHED);
        there = !pthread_create(&t, &alone, look_there, l);
        pthread_attr_destroy(&alone);
        if (!there) atomic_store(&l->users, 1);
        else if (!clack_wait_fd(l->said[0], false, -1)) { look_done(l); return -(int64_t)EINTR; }
        else { char c; ssize_t n; AGAIN(n, read(l->said[0], &c, 1)); }
    }
    if (!there) look_now(l);
    int64_t r = l->r == EAI_SYSTEM ? -(int64_t)l->e : l->r ? NO_HOST + (int64_t)l->r : 0;
    for (struct addrinfo *a = r ? NULL : l->all; a; a = a->ai_next) {
        struct sockaddr_storage to = {0}; int64_t v[6];
        if (a->ai_family != AF_INET && a->ai_family != AF_INET6) continue;
        memcpy(&to, a->ai_addr, a->ai_addrlen); numbers_of(&to, v); put_numbers(out, v);
    }
    look_done(l);
    return r;
}
ClackString clack_std_pure_net_why(int64_t code) { return clack_str_from_cstr(gai_strerror((int)(code - NO_HOST))); }
/* what: 0 connect, 1 listen */
int64_t clack_std_sock_open(ClackVec to, int64_t what, int64_t ms) {
    struct sockaddr_storage a; socklen_t n = address_of((const int64_t *)(const void *)to.data, &a);
    int s = new_socket(a.ss_family), on = 1;
    if (s < 0) return FAIL;
    if (what) setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    if (what ? bind(s, (struct sockaddr *)&a, n) < 0 || listen(s, 128) < 0 : connect_within(s, (struct sockaddr *)&a, n, ms) < 0) {
        int64_t e = FAIL; close(s); return ms && e == -(int64_t)ETIMEDOUT ? LATE : e;
    }
    return clack_std_fd_wrap(s);
}
int64_t clack_std_sock_path(ClackString at, int64_t what) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    if (has_nul(at)) return HAS_NUL_PATH;
    if (at.len >= sizeof a.sun_path) return LONG_PATH;
    if (at.len) memcpy(a.sun_path, at.data, at.len);
    int s = new_socket(AF_UNIX);
    if (s < 0) return FAIL;
    if (what ? bind(s, (struct sockaddr *)&a, sizeof a) < 0 || listen(s, 128) < 0 : connect_within(s, (struct sockaddr *)&a, sizeof a, 0) < 0) { int64_t e = FAIL; close(s); return e; }
    return clack_std_fd_wrap(s);
}
int64_t clack_std_sock_accept(int64_t h, ClackVec *from) {
    struct sockaddr_storage a; socklen_t n; int s, fd = fd_of(h)->fd; int64_t v[6];
    do { if (given_up(fd)) return FAIL; n = sizeof a; s = accept(fd, (struct sockaddr *)&a, &n); } while (s < 0 && (errno == EINTR || wait_here(fd_of(h), false)));
    if (s < 0) return FAIL;
    fcntl(s, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    int on = 1; setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
#ifdef __APPLE__
    fcntl(s, F_SETFL, fcntl(s, F_GETFL) & ~O_NONBLOCK);  /* here it takes that over from the listener; Rust sees the same, and says so */
#endif
    if (n <= sizeof(sa_family_t)) a.ss_family = AF_UNIX;
    numbers_of(&a, v); put_numbers(from, v);
    return clack_std_fd_wrap(s);
}
int64_t clack_std_sock_pair(int64_t *other) {
    int v[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, v) < 0) return FAIL;
    for (int i = 0; i < 2; ++i) {
        fcntl(v[i], F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
        int on = 1; setsockopt(v[i], SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    }
    *other = clack_std_fd_wrap(v[1]);
    return clack_std_fd_wrap(v[0]);
}
static int name_of(int64_t h, bool peer, struct sockaddr *a, socklen_t *n) { return peer ? getpeername(fd_of(h)->fd, a, n) : getsockname(fd_of(h)->fd, a, n); }
int64_t clack_std_sock_name(int64_t h, bool peer, ClackVec *out) {
    struct sockaddr_storage a; socklen_t n = sizeof a; int64_t v[6];
    if (name_of(h, peer, (struct sockaddr *)&a, &n) < 0) return FAIL;
    numbers_of(&a, v); put_numbers(out, v); return 0;
}
ClackString clack_std_sock_path_of(int64_t h, bool peer, int64_t *e) {
    struct sockaddr_un a; socklen_t n = sizeof a; memset(&a, 0, sizeof a);
    *e = name_of(h, peer, (struct sockaddr *)&a, &n) < 0 ? FAIL : 0;
    size_t most = n > offsetof(struct sockaddr_un, sun_path) ? n - offsetof(struct sockaddr_un, sun_path) : 0;
    return *e || !most ? none() : text(a.sun_path, strnlen(a.sun_path, most));
}
/* on: it is one of tokio::net from here on; otherwise what is left is a socket that says when it would block. */
int64_t clack_std_sock_task(int64_t h, bool on) {
    if (h > 0) { atomic_store(&fd_of(h)->waits, on); if (on) fcntl(fd_of(h)->fd, F_SETFL, fcntl(fd_of(h)->fd, F_GETFL) | O_NONBLOCK); }
    return h;
}
int64_t clack_std_sock_wait(int64_t h, bool write) {
    int fd = fd_of(h)->fd; struct pollfd p = {fd, write ? POLLOUT : POLLIN, 0}; int r;
    if (clack_stoppable()) { if (!clack_wait_fd(fd, write, -1)) { errno = EINTR; return FAIL; } return 0; }
    AGAIN(r, poll(&p, 1, -1)); return r < 0 ? FAIL : 0;
}
int64_t clack_std_sock_try(int64_t h, ClackVec *b, bool write) {
    ssize_t r;
    AGAIN(r, write ? send(fd_of(h)->fd, b->data, b->len, 0) : recv(fd_of(h)->fd, b->data, b->len, 0));
    return r < 0 ? FAIL : r;
}
/* Whose process is at the other end: user, group and, where the system says it, the process. */
int64_t clack_std_sock_who(int64_t h, ClackVec *out) {
    int64_t v[3] = {0, 0, -1}; int fd = fd_of(h)->fd;
#ifdef __linux__
    struct ucred c; socklen_t n = sizeof c;
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &c, &n) < 0) return FAIL;
    v[0] = c.uid; v[1] = c.gid; v[2] = c.pid;
#else
    uid_t u; gid_t g; if (getpeereid(fd, &u, &g) < 0) return FAIL;
    v[0] = u; v[1] = g;
#ifdef LOCAL_PEERPID
    pid_t p; socklen_t n = sizeof p; if (!getsockopt(fd, SOL_LOCAL, LOCAL_PEERPID, &p, &n)) v[2] = p;
#endif
#endif
    out->elem_size = sizeof(int64_t); for (int i = 0; i < 3; ++i) clack_vec_push_raw(out, &v[i]);
    return 0;
}
/* what: 0 how long a read waits, 1 a write, 2 not at all, 3 no delay, 4 the end of one way or both */
int64_t clack_std_sock_set(int64_t h, int64_t what, int64_t v) {
    int s = fd_of(h)->fd, r, on = v != 0;
    struct timeval t = {(time_t)(v / 1000), (suseconds_t)(v % 1000 * 1000)};
    if (what < 2) r = setsockopt(s, SOL_SOCKET, what ? SO_SNDTIMEO : SO_RCVTIMEO, &t, sizeof t);
    else if (what == 2) { int f = fcntl(s, F_GETFL); r = f < 0 ? -1 : fcntl(s, F_SETFL, on ? f | O_NONBLOCK : f & ~O_NONBLOCK); }
    else if (what == 3) r = setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
    else r = shutdown(s, v == 0 ? SHUT_RD : v == 1 ? SHUT_WR : SHUT_RDWR);
    return r < 0 ? FAIL : 0;
}

/* ---- locks ---- */
static void must(int r, const char *what) { if (r) { fprintf(stderr, "clack: %s: %s\n", what, strerror(r)); abort(); } }
/* A Mutex locks `one`, a RwLock `many`: only the first can be waited with. */
/* `alone`: who has it may change what is in it; `late`: it was taken after the panic; `bad`: a task panicked while it had it. */
typedef struct { bool shared, alone, late; atomic_bool bad; union { pthread_mutex_t one; pthread_rwlock_t many; }; } Lock;
static Lock *lock_of(int64_t m) { return (Lock *)(intptr_t)m; }
int64_t clack_std_lock_new(bool shared) {
    Lock *l = clack_calloc(1, sizeof *l);
    l->shared = shared;
    must(shared ? pthread_rwlock_init(&l->many, NULL) : pthread_mutex_init(&l->one, NULL), "cannot make a lock");
    return (int64_t)(intptr_t)l;
}
static void held(int64_t m, void (*give)(int64_t), bool taken) { const ClackStopOps *o = CLACK_STOP_OPS; if (o) o->holds(m, give, taken); }
void clack_std_lock_give(int64_t m);
bool clack_std_lock_take(int64_t m, int64_t alone, bool wait) {
    Lock *l = lock_of(m);
    int r = !l->shared ? (wait ? pthread_mutex_lock(&l->one) : pthread_mutex_trylock(&l->one))
          : alone ? (wait ? pthread_rwlock_wrlock(&l->many) : pthread_rwlock_trywrlock(&l->many))
          : (wait ? pthread_rwlock_rdlock(&l->many) : pthread_rwlock_tryrdlock(&l->many));
    if (!wait && (r == EBUSY || r == EDEADLK)) return false;
    must(r, "cannot take a lock");
    if (!l->shared || alone) { l->alone = true; l->late = clack_panicking != 0; }
    held(m, clack_std_lock_give, true);
    return true;
}
void clack_std_lock_give(int64_t m) {
    Lock *l = lock_of(m); held(m, NULL, false);
    if (l->alone) { if (clack_panicking && !l->late) atomic_store(&l->bad, true); l->alone = false; }
    must(l->shared ? pthread_rwlock_unlock(&l->many) : pthread_mutex_unlock(&l->one), "cannot give a lock back");
}
/* Whether a task panicked while it had this lock; `forget`: that is over. */
bool clack_std_lock_bad(int64_t m, bool forget) { Lock *l = lock_of(m); return forget ? atomic_exchange(&l->bad, false) : atomic_load(&l->bad); }
bool clack_std_panicking(void) { return clack_panicking != 0; }
void clack_std_lock_drop(int64_t m) {
    Lock *l = lock_of(m);
    if (l->shared) pthread_rwlock_destroy(&l->many); else pthread_mutex_destroy(&l->one);
    clack_free(l);
}
/* The locks of std::task: who waits for one can be stopped. n: how many read, or -1 for one who writes. */
typedef struct { pthread_mutex_t lock; pthread_cond_t ready; int64_t n; } Gate;
static Gate *gate_of(int64_t h) { return (Gate *)(intptr_t)h; }
int64_t clack_std_gate_new(void) {
    Gate *g = clack_calloc(1, sizeof *g);
    must(pthread_mutex_init(&g->lock, NULL), "cannot make a lock"); must(pthread_cond_init(&g->ready, NULL), "cannot make a condition");
    return (int64_t)(intptr_t)g;
}
void clack_std_gate_give(int64_t h);
bool clack_std_gate_take(int64_t h, bool alone, bool wait, bool stoppable) {
    Gate *g = gate_of(h); bool stop = wait && stoppable && clack_stoppable(), got = true, waited = false;
    if (stop) clack_stop_ops->watch(&g->lock, &g->ready);
    pthread_mutex_lock(&g->lock);
    if (stop && clack_stop_ops->stopped()) got = false;
    while (got && (alone ? g->n != 0 : g->n < 0)) {
        waited = true;
        if (!wait || (stop && !clack_stop_ops->cond_wait(&g->ready, &g->lock, 0))) { got = false; break; }
        if (!stop) pthread_cond_wait(&g->ready, &g->lock);
    }
    if (got && stop && (waited ? clack_stop_ops->giving_up() : clack_stop_ops->stopped())) got = false;
    if (got) g->n = alone ? -1 : g->n + 1;
    pthread_mutex_unlock(&g->lock);
    if (stop) clack_stop_ops->unwatch();
    if (got) held(h, clack_std_gate_give, true);
    return got;
}
void clack_std_gate_give(int64_t h) {
    if (!h) return;
    Gate *g = gate_of(h);
    held(h, NULL, false);
    pthread_mutex_lock(&g->lock); g->n = g->n < 0 ? 0 : g->n - 1; pthread_cond_broadcast(&g->ready); pthread_mutex_unlock(&g->lock);
}
void clack_std_gate_drop(int64_t h) { Gate *g = gate_of(h); pthread_cond_destroy(&g->ready); pthread_mutex_destroy(&g->lock); clack_free(g); }
static pthread_cond_t *cond_of(int64_t c) { return (pthread_cond_t *)(intptr_t)c; }
int64_t clack_std_cond_new(void) {
    pthread_cond_t *c = clack_calloc(1, sizeof *c);
    pthread_condattr_t how; pthread_condattr_init(&how);
#ifndef __APPLE__
    pthread_condattr_setclock(&how, CLOCK_MONOTONIC);
#endif
    must(pthread_cond_init(c, &how), "cannot make a condition"); pthread_condattr_destroy(&how);
    return (int64_t)(intptr_t)c;
}
void clack_std_cond_wake(int64_t c, bool all) { if (all) pthread_cond_broadcast(cond_of(c)); else pthread_cond_signal(cond_of(c)); }
void clack_std_cond_drop(int64_t c) { pthread_cond_destroy(cond_of(c)); clack_free(cond_of(c)); }
/* False when the time was over; below zero there is no end to it. */
bool clack_std_cond_wait(int64_t c, int64_t m, int64_t ns) {
    Lock *lk = lock_of(m); pthread_mutex_t *l = &lk->one; bool late = lk->late; lk->alone = false; int r;
    if (ns < 0) r = pthread_cond_wait(cond_of(c), l);
    else {
        struct timespec t = {(time_t)(ns / 1000000000), (long)(ns % 1000000000)};
#ifdef __APPLE__
        if (t.tv_sec > 1000000000) t.tv_sec = 1000000000;
        r = pthread_cond_timedwait_relative_np(cond_of(c), l, &t);
#else
        struct timespec now; clock_gettime(CLOCK_MONOTONIC, &now);
        if (t.tv_sec > 1000000000) t.tv_sec = 1000000000;
        t.tv_sec += now.tv_sec; t.tv_nsec += now.tv_nsec;
        if (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; ++t.tv_sec; }
        r = pthread_cond_timedwait(cond_of(c), l, &t);
#endif
    }
    lk->alone = true; lk->late = late;
    if (r == ETIMEDOUT) return false;
    must(r, "cannot wait for a condition");
    return true;
}
#endif /* !_WIN32 */

/* ---- characters: what clack_methods.cl needs ---- */
/* What `char` says of characters above ASCII, as in Rust 1.97 (Unicode (17, 0, 0)). Made by tests/trust/std_rust/gen_unicode.rs. */
static const uint32_t uni_alphabetic[][2] = {
    {0xaa,0xaa},{0xb5,0xb5},{0xba,0xba},{0xc0,0xd6},{0xd8,0xf6},{0xf8,0x2c1},{0x2c6,0x2d1},{0x2e0,0x2e4},
    {0x2ec,0x2ec},{0x2ee,0x2ee},{0x345,0x345},{0x363,0x374},{0x376,0x377},{0x37a,0x37d},{0x37f,0x37f},{0x386,0x386},
    {0x388,0x38a},{0x38c,0x38c},{0x38e,0x3a1},{0x3a3,0x3f5},{0x3f7,0x481},{0x48a,0x52f},{0x531,0x556},{0x559,0x559},
    {0x560,0x588},{0x5b0,0x5bd},{0x5bf,0x5bf},{0x5c1,0x5c2},{0x5c4,0x5c5},{0x5c7,0x5c7},{0x5d0,0x5ea},{0x5ef,0x5f2},
    {0x610,0x61a},{0x620,0x657},{0x659,0x65f},{0x66e,0x6d3},{0x6d5,0x6dc},{0x6e1,0x6e8},{0x6ed,0x6ef},{0x6fa,0x6fc},
    {0x6ff,0x6ff},{0x710,0x73f},{0x74d,0x7b1},{0x7ca,0x7ea},{0x7f4,0x7f5},{0x7fa,0x7fa},{0x800,0x817},{0x81a,0x82c},
    {0x840,0x858},{0x860,0x86a},{0x870,0x887},{0x889,0x88f},{0x897,0x897},{0x8a0,0x8c9},{0x8d4,0x8df},{0x8e3,0x8e9},
    {0x8f0,0x93b},{0x93d,0x94c},{0x94e,0x950},{0x955,0x963},{0x971,0x983},{0x985,0x98c},{0x98f,0x990},{0x993,0x9a8},
    {0x9aa,0x9b0},{0x9b2,0x9b2},{0x9b6,0x9b9},{0x9bd,0x9c4},{0x9c7,0x9c8},{0x9cb,0x9cc},{0x9ce,0x9ce},{0x9d7,0x9d7},
    {0x9dc,0x9dd},{0x9df,0x9e3},{0x9f0,0x9f1},{0x9fc,0x9fc},{0xa01,0xa03},{0xa05,0xa0a},{0xa0f,0xa10},{0xa13,0xa28},
    {0xa2a,0xa30},{0xa32,0xa33},{0xa35,0xa36},{0xa38,0xa39},{0xa3e,0xa42},{0xa47,0xa48},{0xa4b,0xa4c},{0xa51,0xa51},
    {0xa59,0xa5c},{0xa5e,0xa5e},{0xa70,0xa75},{0xa81,0xa83},{0xa85,0xa8d},{0xa8f,0xa91},{0xa93,0xaa8},{0xaaa,0xab0},
    {0xab2,0xab3},{0xab5,0xab9},{0xabd,0xac5},{0xac7,0xac9},{0xacb,0xacc},{0xad0,0xad0},{0xae0,0xae3},{0xaf9,0xafc},
    {0xb01,0xb03},{0xb05,0xb0c},{0xb0f,0xb10},{0xb13,0xb28},{0xb2a,0xb30},{0xb32,0xb33},{0xb35,0xb39},{0xb3d,0xb44},
    {0xb47,0xb48},{0xb4b,0xb4c},{0xb56,0xb57},{0xb5c,0xb5d},{0xb5f,0xb63},{0xb71,0xb71},{0xb82,0xb83},{0xb85,0xb8a},
    {0xb8e,0xb90},{0xb92,0xb95},{0xb99,0xb9a},{0xb9c,0xb9c},{0xb9e,0xb9f},{0xba3,0xba4},{0xba8,0xbaa},{0xbae,0xbb9},
    {0xbbe,0xbc2},{0xbc6,0xbc8},{0xbca,0xbcc},{0xbd0,0xbd0},{0xbd7,0xbd7},{0xc00,0xc0c},{0xc0e,0xc10},{0xc12,0xc28},
    {0xc2a,0xc39},{0xc3d,0xc44},{0xc46,0xc48},{0xc4a,0xc4c},{0xc55,0xc56},{0xc58,0xc5a},{0xc5c,0xc5d},{0xc60,0xc63},
    {0xc80,0xc83},{0xc85,0xc8c},{0xc8e,0xc90},{0xc92,0xca8},{0xcaa,0xcb3},{0xcb5,0xcb9},{0xcbd,0xcc4},{0xcc6,0xcc8},
    {0xcca,0xccc},{0xcd5,0xcd6},{0xcdc,0xcde},{0xce0,0xce3},{0xcf1,0xcf3},{0xd00,0xd0c},{0xd0e,0xd10},{0xd12,0xd3a},
    {0xd3d,0xd44},{0xd46,0xd48},{0xd4a,0xd4c},{0xd4e,0xd4e},{0xd54,0xd57},{0xd5f,0xd63},{0xd7a,0xd7f},{0xd81,0xd83},
    {0xd85,0xd96},{0xd9a,0xdb1},{0xdb3,0xdbb},{0xdbd,0xdbd},{0xdc0,0xdc6},{0xdcf,0xdd4},{0xdd6,0xdd6},{0xdd8,0xddf},
    {0xdf2,0xdf3},{0xe01,0xe3a},{0xe40,0xe46},{0xe4d,0xe4d},{0xe81,0xe82},{0xe84,0xe84},{0xe86,0xe8a},{0xe8c,0xea3},
    {0xea5,0xea5},{0xea7,0xeb9},{0xebb,0xebd},{0xec0,0xec4},{0xec6,0xec6},{0xecd,0xecd},{0xedc,0xedf},{0xf00,0xf00},
    {0xf40,0xf47},{0xf49,0xf6c},{0xf71,0xf83},{0xf88,0xf97},{0xf99,0xfbc},{0x1000,0x1036},{0x1038,0x1038},{0x103b,0x103f},
    {0x1050,0x108f},{0x109a,0x109d},{0x10a0,0x10c5},{0x10c7,0x10c7},{0x10cd,0x10cd},{0x10d0,0x10fa},{0x10fc,0x1248},{0x124a,0x124d},
    {0x1250,0x1256},{0x1258,0x1258},{0x125a,0x125d},{0x1260,0x1288},{0x128a,0x128d},{0x1290,0x12b0},{0x12b2,0x12b5},{0x12b8,0x12be},
    {0x12c0,0x12c0},{0x12c2,0x12c5},{0x12c8,0x12d6},{0x12d8,0x1310},{0x1312,0x1315},{0x1318,0x135a},{0x1380,0x138f},{0x13a0,0x13f5},
    {0x13f8,0x13fd},{0x1401,0x166c},{0x166f,0x167f},{0x1681,0x169a},{0x16a0,0x16ea},{0x16ee,0x16f8},{0x1700,0x1713},{0x171f,0x1733},
    {0x1740,0x1753},{0x1760,0x176c},{0x176e,0x1770},{0x1772,0x1773},{0x1780,0x17b3},{0x17b6,0x17c8},{0x17d7,0x17d7},{0x17dc,0x17dc},
    {0x1820,0x1878},{0x1880,0x18aa},{0x18b0,0x18f5},{0x1900,0x191e},{0x1920,0x192b},{0x1930,0x1938},{0x1950,0x196d},{0x1970,0x1974},
    {0x1980,0x19ab},{0x19b0,0x19c9},{0x1a00,0x1a1b},{0x1a20,0x1a5e},{0x1a61,0x1a74},{0x1aa7,0x1aa7},{0x1abf,0x1ac0},{0x1acc,0x1ace},
    {0x1b00,0x1b33},{0x1b35,0x1b43},{0x1b45,0x1b4c},{0x1b80,0x1ba9},{0x1bac,0x1baf},{0x1bba,0x1be5},{0x1be7,0x1bf1},{0x1c00,0x1c36},
    {0x1c4d,0x1c4f},{0x1c5a,0x1c7d},{0x1c80,0x1c8a},{0x1c90,0x1cba},{0x1cbd,0x1cbf},{0x1ce9,0x1cec},{0x1cee,0x1cf3},{0x1cf5,0x1cf6},
    {0x1cfa,0x1cfa},{0x1d00,0x1dbf},{0x1dd3,0x1df4},{0x1e00,0x1f15},{0x1f18,0x1f1d},{0x1f20,0x1f45},{0x1f48,0x1f4d},{0x1f50,0x1f57},
    {0x1f59,0x1f59},{0x1f5b,0x1f5b},{0x1f5d,0x1f5d},{0x1f5f,0x1f7d},{0x1f80,0x1fb4},{0x1fb6,0x1fbc},{0x1fbe,0x1fbe},{0x1fc2,0x1fc4},
    {0x1fc6,0x1fcc},{0x1fd0,0x1fd3},{0x1fd6,0x1fdb},{0x1fe0,0x1fec},{0x1ff2,0x1ff4},{0x1ff6,0x1ffc},{0x2071,0x2071},{0x207f,0x207f},
    {0x2090,0x209c},{0x2102,0x2102},{0x2107,0x2107},{0x210a,0x2113},{0x2115,0x2115},{0x2119,0x211d},{0x2124,0x2124},{0x2126,0x2126},
    {0x2128,0x2128},{0x212a,0x212d},{0x212f,0x2139},{0x213c,0x213f},{0x2145,0x2149},{0x214e,0x214e},{0x2160,0x2188},{0x24b6,0x24e9},
    {0x2c00,0x2ce4},{0x2ceb,0x2cee},{0x2cf2,0x2cf3},{0x2d00,0x2d25},{0x2d27,0x2d27},{0x2d2d,0x2d2d},{0x2d30,0x2d67},{0x2d6f,0x2d6f},
    {0x2d80,0x2d96},{0x2da0,0x2da6},{0x2da8,0x2dae},{0x2db0,0x2db6},{0x2db8,0x2dbe},{0x2dc0,0x2dc6},{0x2dc8,0x2dce},{0x2dd0,0x2dd6},
    {0x2dd8,0x2dde},{0x2de0,0x2dff},{0x2e2f,0x2e2f},{0x3005,0x3007},{0x3021,0x3029},{0x3031,0x3035},{0x3038,0x303c},{0x3041,0x3096},
    {0x309d,0x309f},{0x30a1,0x30fa},{0x30fc,0x30ff},{0x3105,0x312f},{0x3131,0x318e},{0x31a0,0x31bf},{0x31f0,0x31ff},{0x3400,0x4dbf},
    {0x4e00,0xa48c},{0xa4d0,0xa4fd},{0xa500,0xa60c},{0xa610,0xa61f},{0xa62a,0xa62b},{0xa640,0xa66e},{0xa674,0xa67b},{0xa67f,0xa6ef},
    {0xa717,0xa71f},{0xa722,0xa788},{0xa78b,0xa7dc},{0xa7f1,0xa805},{0xa807,0xa827},{0xa840,0xa873},{0xa880,0xa8c3},{0xa8c5,0xa8c5},
    {0xa8f2,0xa8f7},{0xa8fb,0xa8fb},{0xa8fd,0xa8ff},{0xa90a,0xa92a},{0xa930,0xa952},{0xa960,0xa97c},{0xa980,0xa9b2},{0xa9b4,0xa9bf},
    {0xa9cf,0xa9cf},{0xa9e0,0xa9ef},{0xa9fa,0xa9fe},{0xaa00,0xaa36},{0xaa40,0xaa4d},{0xaa60,0xaa76},{0xaa7a,0xaabe},{0xaac0,0xaac0},
    {0xaac2,0xaac2},{0xaadb,0xaadd},{0xaae0,0xaaef},{0xaaf2,0xaaf5},{0xab01,0xab06},{0xab09,0xab0e},{0xab11,0xab16},{0xab20,0xab26},
    {0xab28,0xab2e},{0xab30,0xab5a},{0xab5c,0xab69},{0xab70,0xabea},{0xac00,0xd7a3},{0xd7b0,0xd7c6},{0xd7cb,0xd7fb},{0xf900,0xfa6d},
    {0xfa70,0xfad9},{0xfb00,0xfb06},{0xfb13,0xfb17},{0xfb1d,0xfb28},{0xfb2a,0xfb36},{0xfb38,0xfb3c},{0xfb3e,0xfb3e},{0xfb40,0xfb41},
    {0xfb43,0xfb44},{0xfb46,0xfbb1},{0xfbd3,0xfd3d},{0xfd50,0xfd8f},{0xfd92,0xfdc7},{0xfdf0,0xfdfb},{0xfe70,0xfe74},{0xfe76,0xfefc},
    {0xff21,0xff3a},{0xff41,0xff5a},{0xff66,0xffbe},{0xffc2,0xffc7},{0xffca,0xffcf},{0xffd2,0xffd7},{0xffda,0xffdc},{0x10000,0x1000b},
    {0x1000d,0x10026},{0x10028,0x1003a},{0x1003c,0x1003d},{0x1003f,0x1004d},{0x10050,0x1005d},{0x10080,0x100fa},{0x10140,0x10174},{0x10280,0x1029c},
    {0x102a0,0x102d0},{0x10300,0x1031f},{0x1032d,0x1034a},{0x10350,0x1037a},{0x10380,0x1039d},{0x103a0,0x103c3},{0x103c8,0x103cf},{0x103d1,0x103d5},
    {0x10400,0x1049d},{0x104b0,0x104d3},{0x104d8,0x104fb},{0x10500,0x10527},{0x10530,0x10563},{0x10570,0x1057a},{0x1057c,0x1058a},{0x1058c,0x10592},
    {0x10594,0x10595},{0x10597,0x105a1},{0x105a3,0x105b1},{0x105b3,0x105b9},{0x105bb,0x105bc},{0x105c0,0x105f3},{0x10600,0x10736},{0x10740,0x10755},
    {0x10760,0x10767},{0x10780,0x10785},{0x10787,0x107b0},{0x107b2,0x107ba},{0x10800,0x10805},{0x10808,0x10808},{0x1080a,0x10835},{0x10837,0x10838},
    {0x1083c,0x1083c},{0x1083f,0x10855},{0x10860,0x10876},{0x10880,0x1089e},{0x108e0,0x108f2},{0x108f4,0x108f5},{0x10900,0x10915},{0x10920,0x10939},
    {0x10940,0x10959},{0x10980,0x109b7},{0x109be,0x109bf},{0x10a00,0x10a03},{0x10a05,0x10a06},{0x10a0c,0x10a13},{0x10a15,0x10a17},{0x10a19,0x10a35},
    {0x10a60,0x10a7c},{0x10a80,0x10a9c},{0x10ac0,0x10ac7},{0x10ac9,0x10ae4},{0x10b00,0x10b35},{0x10b40,0x10b55},{0x10b60,0x10b72},{0x10b80,0x10b91},
    {0x10c00,0x10c48},{0x10c80,0x10cb2},{0x10cc0,0x10cf2},{0x10d00,0x10d27},{0x10d4a,0x10d65},{0x10d69,0x10d69},{0x10d6f,0x10d85},{0x10e80,0x10ea9},
    {0x10eab,0x10eac},{0x10eb0,0x10eb1},{0x10ec2,0x10ec7},{0x10efa,0x10efc},{0x10f00,0x10f1c},{0x10f27,0x10f27},{0x10f30,0x10f45},{0x10f70,0x10f81},
    {0x10fb0,0x10fc4},{0x10fe0,0x10ff6},{0x11000,0x11045},{0x11071,0x11075},{0x11080,0x110b8},{0x110c2,0x110c2},{0x110d0,0x110e8},{0x11100,0x11132},
    {0x11144,0x11147},{0x11150,0x11172},{0x11176,0x11176},{0x11180,0x111bf},{0x111c1,0x111c4},{0x111ce,0x111cf},{0x111da,0x111da},{0x111dc,0x111dc},
    {0x11200,0x11211},{0x11213,0x11234},{0x11237,0x11237},{0x1123e,0x11241},{0x11280,0x11286},{0x11288,0x11288},{0x1128a,0x1128d},{0x1128f,0x1129d},
    {0x1129f,0x112a8},{0x112b0,0x112e8},{0x11300,0x11303},{0x11305,0x1130c},{0x1130f,0x11310},{0x11313,0x11328},{0x1132a,0x11330},{0x11332,0x11333},
    {0x11335,0x11339},{0x1133d,0x11344},{0x11347,0x11348},{0x1134b,0x1134c},{0x11350,0x11350},{0x11357,0x11357},{0x1135d,0x11363},{0x11380,0x11389},
    {0x1138b,0x1138b},{0x1138e,0x1138e},{0x11390,0x113b5},{0x113b7,0x113c0},{0x113c2,0x113c2},{0x113c5,0x113c5},{0x113c7,0x113ca},{0x113cc,0x113cd},
    {0x113d1,0x113d1},{0x113d3,0x113d3},{0x11400,0x11441},{0x11443,0x11445},{0x11447,0x1144a},{0x1145f,0x11461},{0x11480,0x114c1},{0x114c4,0x114c5},
    {0x114c7,0x114c7},{0x11580,0x115b5},{0x115b8,0x115be},{0x115d8,0x115dd},{0x11600,0x1163e},{0x11640,0x11640},{0x11644,0x11644},{0x11680,0x116b5},
    {0x116b8,0x116b8},{0x11700,0x1171a},{0x1171d,0x1172a},{0x11740,0x11746},{0x11800,0x11838},{0x118a0,0x118df},{0x118ff,0x11906},{0x11909,0x11909},
    {0x1190c,0x11913},{0x11915,0x11916},{0x11918,0x11935},{0x11937,0x11938},{0x1193b,0x1193c},{0x1193f,0x11942},{0x119a0,0x119a7},{0x119aa,0x119d7},
    {0x119da,0x119df},{0x119e1,0x119e1},{0x119e3,0x119e4},{0x11a00,0x11a32},{0x11a35,0x11a3e},{0x11a50,0x11a97},{0x11a9d,0x11a9d},{0x11ab0,0x11af8},
    {0x11b60,0x11b67},{0x11bc0,0x11be0},{0x11c00,0x11c08},{0x11c0a,0x11c36},{0x11c38,0x11c3e},{0x11c40,0x11c40},{0x11c72,0x11c8f},{0x11c92,0x11ca7},
    {0x11ca9,0x11cb6},{0x11d00,0x11d06},{0x11d08,0x11d09},{0x11d0b,0x11d36},{0x11d3a,0x11d3a},{0x11d3c,0x11d3d},{0x11d3f,0x11d41},{0x11d43,0x11d43},
    {0x11d46,0x11d47},{0x11d60,0x11d65},{0x11d67,0x11d68},{0x11d6a,0x11d8e},{0x11d90,0x11d91},{0x11d93,0x11d96},{0x11d98,0x11d98},{0x11db0,0x11ddb},
    {0x11ee0,0x11ef6},{0x11f00,0x11f10},{0x11f12,0x11f3a},{0x11f3e,0x11f40},{0x11fb0,0x11fb0},{0x12000,0x12399},{0x12400,0x1246e},{0x12480,0x12543},
    {0x12f90,0x12ff0},{0x13000,0x1342f},{0x13441,0x13446},{0x13460,0x143fa},{0x14400,0x14646},{0x16100,0x1612e},{0x16800,0x16a38},{0x16a40,0x16a5e},
    {0x16a70,0x16abe},{0x16ad0,0x16aed},{0x16b00,0x16b2f},{0x16b40,0x16b43},{0x16b63,0x16b77},{0x16b7d,0x16b8f},{0x16d40,0x16d6c},{0x16e40,0x16e7f},
    {0x16ea0,0x16eb8},{0x16ebb,0x16ed3},{0x16f00,0x16f4a},{0x16f4f,0x16f87},{0x16f8f,0x16f9f},{0x16fe0,0x16fe1},{0x16fe3,0x16fe3},{0x16ff0,0x16ff6},
    {0x17000,0x18cd5},{0x18cff,0x18d1e},{0x18d80,0x18df2},{0x1aff0,0x1aff3},{0x1aff5,0x1affb},{0x1affd,0x1affe},{0x1b000,0x1b122},{0x1b132,0x1b132},
    {0x1b150,0x1b152},{0x1b155,0x1b155},{0x1b164,0x1b167},{0x1b170,0x1b2fb},{0x1bc00,0x1bc6a},{0x1bc70,0x1bc7c},{0x1bc80,0x1bc88},{0x1bc90,0x1bc99},
    {0x1bc9e,0x1bc9e},{0x1d400,0x1d454},{0x1d456,0x1d49c},{0x1d49e,0x1d49f},{0x1d4a2,0x1d4a2},{0x1d4a5,0x1d4a6},{0x1d4a9,0x1d4ac},{0x1d4ae,0x1d4b9},
    {0x1d4bb,0x1d4bb},{0x1d4bd,0x1d4c3},{0x1d4c5,0x1d505},{0x1d507,0x1d50a},{0x1d50d,0x1d514},{0x1d516,0x1d51c},{0x1d51e,0x1d539},{0x1d53b,0x1d53e},
    {0x1d540,0x1d544},{0x1d546,0x1d546},{0x1d54a,0x1d550},{0x1d552,0x1d6a5},{0x1d6a8,0x1d6c0},{0x1d6c2,0x1d6da},{0x1d6dc,0x1d6fa},{0x1d6fc,0x1d714},
    {0x1d716,0x1d734},{0x1d736,0x1d74e},{0x1d750,0x1d76e},{0x1d770,0x1d788},{0x1d78a,0x1d7a8},{0x1d7aa,0x1d7c2},{0x1d7c4,0x1d7cb},{0x1df00,0x1df1e},
    {0x1df25,0x1df2a},{0x1e000,0x1e006},{0x1e008,0x1e018},{0x1e01b,0x1e021},{0x1e023,0x1e024},{0x1e026,0x1e02a},{0x1e030,0x1e06d},{0x1e08f,0x1e08f},
    {0x1e100,0x1e12c},{0x1e137,0x1e13d},{0x1e14e,0x1e14e},{0x1e290,0x1e2ad},{0x1e2c0,0x1e2eb},{0x1e4d0,0x1e4eb},{0x1e5d0,0x1e5ed},{0x1e5f0,0x1e5f0},
    {0x1e6c0,0x1e6de},{0x1e6e0,0x1e6f5},{0x1e6fe,0x1e6ff},{0x1e7e0,0x1e7e6},{0x1e7e8,0x1e7eb},{0x1e7ed,0x1e7ee},{0x1e7f0,0x1e7fe},{0x1e800,0x1e8c4},
    {0x1e900,0x1e943},{0x1e947,0x1e947},{0x1e94b,0x1e94b},{0x1ee00,0x1ee03},{0x1ee05,0x1ee1f},{0x1ee21,0x1ee22},{0x1ee24,0x1ee24},{0x1ee27,0x1ee27},
    {0x1ee29,0x1ee32},{0x1ee34,0x1ee37},{0x1ee39,0x1ee39},{0x1ee3b,0x1ee3b},{0x1ee42,0x1ee42},{0x1ee47,0x1ee47},{0x1ee49,0x1ee49},{0x1ee4b,0x1ee4b},
    {0x1ee4d,0x1ee4f},{0x1ee51,0x1ee52},{0x1ee54,0x1ee54},{0x1ee57,0x1ee57},{0x1ee59,0x1ee59},{0x1ee5b,0x1ee5b},{0x1ee5d,0x1ee5d},{0x1ee5f,0x1ee5f},
    {0x1ee61,0x1ee62},{0x1ee64,0x1ee64},{0x1ee67,0x1ee6a},{0x1ee6c,0x1ee72},{0x1ee74,0x1ee77},{0x1ee79,0x1ee7c},{0x1ee7e,0x1ee7e},{0x1ee80,0x1ee89},
    {0x1ee8b,0x1ee9b},{0x1eea1,0x1eea3},{0x1eea5,0x1eea9},{0x1eeab,0x1eebb},{0x1f130,0x1f149},{0x1f150,0x1f169},{0x1f170,0x1f189},{0x20000,0x2a6df},
    {0x2a700,0x2b81d},{0x2b820,0x2cead},{0x2ceb0,0x2ebe0},{0x2ebf0,0x2ee5d},{0x2f800,0x2fa1d},{0x30000,0x3134a},{0x31350,0x33479},
};
static const uint32_t uni_numeric[][2] = {
    {0xb2,0xb3},{0xb9,0xb9},{0xbc,0xbe},{0x660,0x669},{0x6f0,0x6f9},{0x7c0,0x7c9},{0x966,0x96f},{0x9e6,0x9ef},
    {0x9f4,0x9f9},{0xa66,0xa6f},{0xae6,0xaef},{0xb66,0xb6f},{0xb72,0xb77},{0xbe6,0xbf2},{0xc66,0xc6f},{0xc78,0xc7e},
    {0xce6,0xcef},{0xd58,0xd5e},{0xd66,0xd78},{0xde6,0xdef},{0xe50,0xe59},{0xed0,0xed9},{0xf20,0xf33},{0x1040,0x1049},
    {0x1090,0x1099},{0x1369,0x137c},{0x16ee,0x16f0},{0x17e0,0x17e9},{0x17f0,0x17f9},{0x1810,0x1819},{0x1946,0x194f},{0x19d0,0x19da},
    {0x1a80,0x1a89},{0x1a90,0x1a99},{0x1b50,0x1b59},{0x1bb0,0x1bb9},{0x1c40,0x1c49},{0x1c50,0x1c59},{0x2070,0x2070},{0x2074,0x2079},
    {0x2080,0x2089},{0x2150,0x2182},{0x2185,0x2189},{0x2460,0x249b},{0x24ea,0x24ff},{0x2776,0x2793},{0x2cfd,0x2cfd},{0x3007,0x3007},
    {0x3021,0x3029},{0x3038,0x303a},{0x3192,0x3195},{0x3220,0x3229},{0x3248,0x324f},{0x3251,0x325f},{0x3280,0x3289},{0x32b1,0x32bf},
    {0xa620,0xa629},{0xa6e6,0xa6ef},{0xa830,0xa835},{0xa8d0,0xa8d9},{0xa900,0xa909},{0xa9d0,0xa9d9},{0xa9f0,0xa9f9},{0xaa50,0xaa59},
    {0xabf0,0xabf9},{0xff10,0xff19},{0x10107,0x10133},{0x10140,0x10178},{0x1018a,0x1018b},{0x102e1,0x102fb},{0x10320,0x10323},{0x10341,0x10341},
    {0x1034a,0x1034a},{0x103d1,0x103d5},{0x104a0,0x104a9},{0x10858,0x1085f},{0x10879,0x1087f},{0x108a7,0x108af},{0x108fb,0x108ff},{0x10916,0x1091b},
    {0x109bc,0x109bd},{0x109c0,0x109cf},{0x109d2,0x109ff},{0x10a40,0x10a48},{0x10a7d,0x10a7e},{0x10a9d,0x10a9f},{0x10aeb,0x10aef},{0x10b58,0x10b5f},
    {0x10b78,0x10b7f},{0x10ba9,0x10baf},{0x10cfa,0x10cff},{0x10d30,0x10d39},{0x10d40,0x10d49},{0x10e60,0x10e7e},{0x10f1d,0x10f26},{0x10f51,0x10f54},
    {0x10fc5,0x10fcb},{0x11052,0x1106f},{0x110f0,0x110f9},{0x11136,0x1113f},{0x111d0,0x111d9},{0x111e1,0x111f4},{0x112f0,0x112f9},{0x11450,0x11459},
    {0x114d0,0x114d9},{0x11650,0x11659},{0x116c0,0x116c9},{0x116d0,0x116e3},{0x11730,0x1173b},{0x118e0,0x118f2},{0x11950,0x11959},{0x11bf0,0x11bf9},
    {0x11c50,0x11c6c},{0x11d50,0x11d59},{0x11da0,0x11da9},{0x11de0,0x11de9},{0x11f50,0x11f59},{0x11fc0,0x11fd4},{0x12400,0x1246e},{0x16130,0x16139},
    {0x16a60,0x16a69},{0x16ac0,0x16ac9},{0x16b50,0x16b59},{0x16b5b,0x16b61},{0x16d70,0x16d79},{0x16e80,0x16e96},{0x16ff4,0x16ff6},{0x1ccf0,0x1ccf9},
    {0x1d2c0,0x1d2d3},{0x1d2e0,0x1d2f3},{0x1d360,0x1d378},{0x1d7ce,0x1d7ff},{0x1e140,0x1e149},{0x1e2f0,0x1e2f9},{0x1e4f0,0x1e4f9},{0x1e5f1,0x1e5fa},
    {0x1e8c7,0x1e8cf},{0x1e950,0x1e959},{0x1ec71,0x1ecab},{0x1ecad,0x1ecaf},{0x1ecb1,0x1ecb4},{0x1ed01,0x1ed2d},{0x1ed2f,0x1ed3d},{0x1f100,0x1f10c},
    {0x1fbf0,0x1fbf9},
};
static const uint32_t uni_upper[][2] = {
    {0xc0,0xd6},{0xd8,0xde},{0x100,0x100},{0x102,0x102},{0x104,0x104},{0x106,0x106},{0x108,0x108},{0x10a,0x10a},
    {0x10c,0x10c},{0x10e,0x10e},{0x110,0x110},{0x112,0x112},{0x114,0x114},{0x116,0x116},{0x118,0x118},{0x11a,0x11a},
    {0x11c,0x11c},{0x11e,0x11e},{0x120,0x120},{0x122,0x122},{0x124,0x124},{0x126,0x126},{0x128,0x128},{0x12a,0x12a},
    {0x12c,0x12c},{0x12e,0x12e},{0x130,0x130},{0x132,0x132},{0x134,0x134},{0x136,0x136},{0x139,0x139},{0x13b,0x13b},
    {0x13d,0x13d},{0x13f,0x13f},{0x141,0x141},{0x143,0x143},{0x145,0x145},{0x147,0x147},{0x14a,0x14a},{0x14c,0x14c},
    {0x14e,0x14e},{0x150,0x150},{0x152,0x152},{0x154,0x154},{0x156,0x156},{0x158,0x158},{0x15a,0x15a},{0x15c,0x15c},
    {0x15e,0x15e},{0x160,0x160},{0x162,0x162},{0x164,0x164},{0x166,0x166},{0x168,0x168},{0x16a,0x16a},{0x16c,0x16c},
    {0x16e,0x16e},{0x170,0x170},{0x172,0x172},{0x174,0x174},{0x176,0x176},{0x178,0x179},{0x17b,0x17b},{0x17d,0x17d},
    {0x181,0x182},{0x184,0x184},{0x186,0x187},{0x189,0x18b},{0x18e,0x191},{0x193,0x194},{0x196,0x198},{0x19c,0x19d},
    {0x19f,0x1a0},{0x1a2,0x1a2},{0x1a4,0x1a4},{0x1a6,0x1a7},{0x1a9,0x1a9},{0x1ac,0x1ac},{0x1ae,0x1af},{0x1b1,0x1b3},
    {0x1b5,0x1b5},{0x1b7,0x1b8},{0x1bc,0x1bc},{0x1c4,0x1c4},{0x1c7,0x1c7},{0x1ca,0x1ca},{0x1cd,0x1cd},{0x1cf,0x1cf},
    {0x1d1,0x1d1},{0x1d3,0x1d3},{0x1d5,0x1d5},{0x1d7,0x1d7},{0x1d9,0x1d9},{0x1db,0x1db},{0x1de,0x1de},{0x1e0,0x1e0},
    {0x1e2,0x1e2},{0x1e4,0x1e4},{0x1e6,0x1e6},{0x1e8,0x1e8},{0x1ea,0x1ea},{0x1ec,0x1ec},{0x1ee,0x1ee},{0x1f1,0x1f1},
    {0x1f4,0x1f4},{0x1f6,0x1f8},{0x1fa,0x1fa},{0x1fc,0x1fc},{0x1fe,0x1fe},{0x200,0x200},{0x202,0x202},{0x204,0x204},
    {0x206,0x206},{0x208,0x208},{0x20a,0x20a},{0x20c,0x20c},{0x20e,0x20e},{0x210,0x210},{0x212,0x212},{0x214,0x214},
    {0x216,0x216},{0x218,0x218},{0x21a,0x21a},{0x21c,0x21c},{0x21e,0x21e},{0x220,0x220},{0x222,0x222},{0x224,0x224},
    {0x226,0x226},{0x228,0x228},{0x22a,0x22a},{0x22c,0x22c},{0x22e,0x22e},{0x230,0x230},{0x232,0x232},{0x23a,0x23b},
    {0x23d,0x23e},{0x241,0x241},{0x243,0x246},{0x248,0x248},{0x24a,0x24a},{0x24c,0x24c},{0x24e,0x24e},{0x370,0x370},
    {0x372,0x372},{0x376,0x376},{0x37f,0x37f},{0x386,0x386},{0x388,0x38a},{0x38c,0x38c},{0x38e,0x38f},{0x391,0x3a1},
    {0x3a3,0x3ab},{0x3cf,0x3cf},{0x3d2,0x3d4},{0x3d8,0x3d8},{0x3da,0x3da},{0x3dc,0x3dc},{0x3de,0x3de},{0x3e0,0x3e0},
    {0x3e2,0x3e2},{0x3e4,0x3e4},{0x3e6,0x3e6},{0x3e8,0x3e8},{0x3ea,0x3ea},{0x3ec,0x3ec},{0x3ee,0x3ee},{0x3f4,0x3f4},
    {0x3f7,0x3f7},{0x3f9,0x3fa},{0x3fd,0x42f},{0x460,0x460},{0x462,0x462},{0x464,0x464},{0x466,0x466},{0x468,0x468},
    {0x46a,0x46a},{0x46c,0x46c},{0x46e,0x46e},{0x470,0x470},{0x472,0x472},{0x474,0x474},{0x476,0x476},{0x478,0x478},
    {0x47a,0x47a},{0x47c,0x47c},{0x47e,0x47e},{0x480,0x480},{0x48a,0x48a},{0x48c,0x48c},{0x48e,0x48e},{0x490,0x490},
    {0x492,0x492},{0x494,0x494},{0x496,0x496},{0x498,0x498},{0x49a,0x49a},{0x49c,0x49c},{0x49e,0x49e},{0x4a0,0x4a0},
    {0x4a2,0x4a2},{0x4a4,0x4a4},{0x4a6,0x4a6},{0x4a8,0x4a8},{0x4aa,0x4aa},{0x4ac,0x4ac},{0x4ae,0x4ae},{0x4b0,0x4b0},
    {0x4b2,0x4b2},{0x4b4,0x4b4},{0x4b6,0x4b6},{0x4b8,0x4b8},{0x4ba,0x4ba},{0x4bc,0x4bc},{0x4be,0x4be},{0x4c0,0x4c1},
    {0x4c3,0x4c3},{0x4c5,0x4c5},{0x4c7,0x4c7},{0x4c9,0x4c9},{0x4cb,0x4cb},{0x4cd,0x4cd},{0x4d0,0x4d0},{0x4d2,0x4d2},
    {0x4d4,0x4d4},{0x4d6,0x4d6},{0x4d8,0x4d8},{0x4da,0x4da},{0x4dc,0x4dc},{0x4de,0x4de},{0x4e0,0x4e0},{0x4e2,0x4e2},
    {0x4e4,0x4e4},{0x4e6,0x4e6},{0x4e8,0x4e8},{0x4ea,0x4ea},{0x4ec,0x4ec},{0x4ee,0x4ee},{0x4f0,0x4f0},{0x4f2,0x4f2},
    {0x4f4,0x4f4},{0x4f6,0x4f6},{0x4f8,0x4f8},{0x4fa,0x4fa},{0x4fc,0x4fc},{0x4fe,0x4fe},{0x500,0x500},{0x502,0x502},
    {0x504,0x504},{0x506,0x506},{0x508,0x508},{0x50a,0x50a},{0x50c,0x50c},{0x50e,0x50e},{0x510,0x510},{0x512,0x512},
    {0x514,0x514},{0x516,0x516},{0x518,0x518},{0x51a,0x51a},{0x51c,0x51c},{0x51e,0x51e},{0x520,0x520},{0x522,0x522},
    {0x524,0x524},{0x526,0x526},{0x528,0x528},{0x52a,0x52a},{0x52c,0x52c},{0x52e,0x52e},{0x531,0x556},{0x10a0,0x10c5},
    {0x10c7,0x10c7},{0x10cd,0x10cd},{0x13a0,0x13f5},{0x1c89,0x1c89},{0x1c90,0x1cba},{0x1cbd,0x1cbf},{0x1e00,0x1e00},{0x1e02,0x1e02},
    {0x1e04,0x1e04},{0x1e06,0x1e06},{0x1e08,0x1e08},{0x1e0a,0x1e0a},{0x1e0c,0x1e0c},{0x1e0e,0x1e0e},{0x1e10,0x1e10},{0x1e12,0x1e12},
    {0x1e14,0x1e14},{0x1e16,0x1e16},{0x1e18,0x1e18},{0x1e1a,0x1e1a},{0x1e1c,0x1e1c},{0x1e1e,0x1e1e},{0x1e20,0x1e20},{0x1e22,0x1e22},
    {0x1e24,0x1e24},{0x1e26,0x1e26},{0x1e28,0x1e28},{0x1e2a,0x1e2a},{0x1e2c,0x1e2c},{0x1e2e,0x1e2e},{0x1e30,0x1e30},{0x1e32,0x1e32},
    {0x1e34,0x1e34},{0x1e36,0x1e36},{0x1e38,0x1e38},{0x1e3a,0x1e3a},{0x1e3c,0x1e3c},{0x1e3e,0x1e3e},{0x1e40,0x1e40},{0x1e42,0x1e42},
    {0x1e44,0x1e44},{0x1e46,0x1e46},{0x1e48,0x1e48},{0x1e4a,0x1e4a},{0x1e4c,0x1e4c},{0x1e4e,0x1e4e},{0x1e50,0x1e50},{0x1e52,0x1e52},
    {0x1e54,0x1e54},{0x1e56,0x1e56},{0x1e58,0x1e58},{0x1e5a,0x1e5a},{0x1e5c,0x1e5c},{0x1e5e,0x1e5e},{0x1e60,0x1e60},{0x1e62,0x1e62},
    {0x1e64,0x1e64},{0x1e66,0x1e66},{0x1e68,0x1e68},{0x1e6a,0x1e6a},{0x1e6c,0x1e6c},{0x1e6e,0x1e6e},{0x1e70,0x1e70},{0x1e72,0x1e72},
    {0x1e74,0x1e74},{0x1e76,0x1e76},{0x1e78,0x1e78},{0x1e7a,0x1e7a},{0x1e7c,0x1e7c},{0x1e7e,0x1e7e},{0x1e80,0x1e80},{0x1e82,0x1e82},
    {0x1e84,0x1e84},{0x1e86,0x1e86},{0x1e88,0x1e88},{0x1e8a,0x1e8a},{0x1e8c,0x1e8c},{0x1e8e,0x1e8e},{0x1e90,0x1e90},{0x1e92,0x1e92},
    {0x1e94,0x1e94},{0x1e9e,0x1e9e},{0x1ea0,0x1ea0},{0x1ea2,0x1ea2},{0x1ea4,0x1ea4},{0x1ea6,0x1ea6},{0x1ea8,0x1ea8},{0x1eaa,0x1eaa},
    {0x1eac,0x1eac},{0x1eae,0x1eae},{0x1eb0,0x1eb0},{0x1eb2,0x1eb2},{0x1eb4,0x1eb4},{0x1eb6,0x1eb6},{0x1eb8,0x1eb8},{0x1eba,0x1eba},
    {0x1ebc,0x1ebc},{0x1ebe,0x1ebe},{0x1ec0,0x1ec0},{0x1ec2,0x1ec2},{0x1ec4,0x1ec4},{0x1ec6,0x1ec6},{0x1ec8,0x1ec8},{0x1eca,0x1eca},
    {0x1ecc,0x1ecc},{0x1ece,0x1ece},{0x1ed0,0x1ed0},{0x1ed2,0x1ed2},{0x1ed4,0x1ed4},{0x1ed6,0x1ed6},{0x1ed8,0x1ed8},{0x1eda,0x1eda},
    {0x1edc,0x1edc},{0x1ede,0x1ede},{0x1ee0,0x1ee0},{0x1ee2,0x1ee2},{0x1ee4,0x1ee4},{0x1ee6,0x1ee6},{0x1ee8,0x1ee8},{0x1eea,0x1eea},
    {0x1eec,0x1eec},{0x1eee,0x1eee},{0x1ef0,0x1ef0},{0x1ef2,0x1ef2},{0x1ef4,0x1ef4},{0x1ef6,0x1ef6},{0x1ef8,0x1ef8},{0x1efa,0x1efa},
    {0x1efc,0x1efc},{0x1efe,0x1efe},{0x1f08,0x1f0f},{0x1f18,0x1f1d},{0x1f28,0x1f2f},{0x1f38,0x1f3f},{0x1f48,0x1f4d},{0x1f59,0x1f59},
    {0x1f5b,0x1f5b},{0x1f5d,0x1f5d},{0x1f5f,0x1f5f},{0x1f68,0x1f6f},{0x1fb8,0x1fbb},{0x1fc8,0x1fcb},{0x1fd8,0x1fdb},{0x1fe8,0x1fec},
    {0x1ff8,0x1ffb},{0x2102,0x2102},{0x2107,0x2107},{0x210b,0x210d},{0x2110,0x2112},{0x2115,0x2115},{0x2119,0x211d},{0x2124,0x2124},
    {0x2126,0x2126},{0x2128,0x2128},{0x212a,0x212d},{0x2130,0x2133},{0x213e,0x213f},{0x2145,0x2145},{0x2160,0x216f},{0x2183,0x2183},
    {0x24b6,0x24cf},{0x2c00,0x2c2f},{0x2c60,0x2c60},{0x2c62,0x2c64},{0x2c67,0x2c67},{0x2c69,0x2c69},{0x2c6b,0x2c6b},{0x2c6d,0x2c70},
    {0x2c72,0x2c72},{0x2c75,0x2c75},{0x2c7e,0x2c80},{0x2c82,0x2c82},{0x2c84,0x2c84},{0x2c86,0x2c86},{0x2c88,0x2c88},{0x2c8a,0x2c8a},
    {0x2c8c,0x2c8c},{0x2c8e,0x2c8e},{0x2c90,0x2c90},{0x2c92,0x2c92},{0x2c94,0x2c94},{0x2c96,0x2c96},{0x2c98,0x2c98},{0x2c9a,0x2c9a},
    {0x2c9c,0x2c9c},{0x2c9e,0x2c9e},{0x2ca0,0x2ca0},{0x2ca2,0x2ca2},{0x2ca4,0x2ca4},{0x2ca6,0x2ca6},{0x2ca8,0x2ca8},{0x2caa,0x2caa},
    {0x2cac,0x2cac},{0x2cae,0x2cae},{0x2cb0,0x2cb0},{0x2cb2,0x2cb2},{0x2cb4,0x2cb4},{0x2cb6,0x2cb6},{0x2cb8,0x2cb8},{0x2cba,0x2cba},
    {0x2cbc,0x2cbc},{0x2cbe,0x2cbe},{0x2cc0,0x2cc0},{0x2cc2,0x2cc2},{0x2cc4,0x2cc4},{0x2cc6,0x2cc6},{0x2cc8,0x2cc8},{0x2cca,0x2cca},
    {0x2ccc,0x2ccc},{0x2cce,0x2cce},{0x2cd0,0x2cd0},{0x2cd2,0x2cd2},{0x2cd4,0x2cd4},{0x2cd6,0x2cd6},{0x2cd8,0x2cd8},{0x2cda,0x2cda},
    {0x2cdc,0x2cdc},{0x2cde,0x2cde},{0x2ce0,0x2ce0},{0x2ce2,0x2ce2},{0x2ceb,0x2ceb},{0x2ced,0x2ced},{0x2cf2,0x2cf2},{0xa640,0xa640},
    {0xa642,0xa642},{0xa644,0xa644},{0xa646,0xa646},{0xa648,0xa648},{0xa64a,0xa64a},{0xa64c,0xa64c},{0xa64e,0xa64e},{0xa650,0xa650},
    {0xa652,0xa652},{0xa654,0xa654},{0xa656,0xa656},{0xa658,0xa658},{0xa65a,0xa65a},{0xa65c,0xa65c},{0xa65e,0xa65e},{0xa660,0xa660},
    {0xa662,0xa662},{0xa664,0xa664},{0xa666,0xa666},{0xa668,0xa668},{0xa66a,0xa66a},{0xa66c,0xa66c},{0xa680,0xa680},{0xa682,0xa682},
    {0xa684,0xa684},{0xa686,0xa686},{0xa688,0xa688},{0xa68a,0xa68a},{0xa68c,0xa68c},{0xa68e,0xa68e},{0xa690,0xa690},{0xa692,0xa692},
    {0xa694,0xa694},{0xa696,0xa696},{0xa698,0xa698},{0xa69a,0xa69a},{0xa722,0xa722},{0xa724,0xa724},{0xa726,0xa726},{0xa728,0xa728},
    {0xa72a,0xa72a},{0xa72c,0xa72c},{0xa72e,0xa72e},{0xa732,0xa732},{0xa734,0xa734},{0xa736,0xa736},{0xa738,0xa738},{0xa73a,0xa73a},
    {0xa73c,0xa73c},{0xa73e,0xa73e},{0xa740,0xa740},{0xa742,0xa742},{0xa744,0xa744},{0xa746,0xa746},{0xa748,0xa748},{0xa74a,0xa74a},
    {0xa74c,0xa74c},{0xa74e,0xa74e},{0xa750,0xa750},{0xa752,0xa752},{0xa754,0xa754},{0xa756,0xa756},{0xa758,0xa758},{0xa75a,0xa75a},
    {0xa75c,0xa75c},{0xa75e,0xa75e},{0xa760,0xa760},{0xa762,0xa762},{0xa764,0xa764},{0xa766,0xa766},{0xa768,0xa768},{0xa76a,0xa76a},
    {0xa76c,0xa76c},{0xa76e,0xa76e},{0xa779,0xa779},{0xa77b,0xa77b},{0xa77d,0xa77e},{0xa780,0xa780},{0xa782,0xa782},{0xa784,0xa784},
    {0xa786,0xa786},{0xa78b,0xa78b},{0xa78d,0xa78d},{0xa790,0xa790},{0xa792,0xa792},{0xa796,0xa796},{0xa798,0xa798},{0xa79a,0xa79a},
    {0xa79c,0xa79c},{0xa79e,0xa79e},{0xa7a0,0xa7a0},{0xa7a2,0xa7a2},{0xa7a4,0xa7a4},{0xa7a6,0xa7a6},{0xa7a8,0xa7a8},{0xa7aa,0xa7ae},
    {0xa7b0,0xa7b4},{0xa7b6,0xa7b6},{0xa7b8,0xa7b8},{0xa7ba,0xa7ba},{0xa7bc,0xa7bc},{0xa7be,0xa7be},{0xa7c0,0xa7c0},{0xa7c2,0xa7c2},
    {0xa7c4,0xa7c7},{0xa7c9,0xa7c9},{0xa7cb,0xa7cc},{0xa7ce,0xa7ce},{0xa7d0,0xa7d0},{0xa7d2,0xa7d2},{0xa7d4,0xa7d4},{0xa7d6,0xa7d6},
    {0xa7d8,0xa7d8},{0xa7da,0xa7da},{0xa7dc,0xa7dc},{0xa7f5,0xa7f5},{0xff21,0xff3a},{0x10400,0x10427},{0x104b0,0x104d3},{0x10570,0x1057a},
    {0x1057c,0x1058a},{0x1058c,0x10592},{0x10594,0x10595},{0x10c80,0x10cb2},{0x10d50,0x10d65},{0x118a0,0x118bf},{0x16e40,0x16e5f},{0x16ea0,0x16eb8},
    {0x1d400,0x1d419},{0x1d434,0x1d44d},{0x1d468,0x1d481},{0x1d49c,0x1d49c},{0x1d49e,0x1d49f},{0x1d4a2,0x1d4a2},{0x1d4a5,0x1d4a6},{0x1d4a9,0x1d4ac},
    {0x1d4ae,0x1d4b5},{0x1d4d0,0x1d4e9},{0x1d504,0x1d505},{0x1d507,0x1d50a},{0x1d50d,0x1d514},{0x1d516,0x1d51c},{0x1d538,0x1d539},{0x1d53b,0x1d53e},
    {0x1d540,0x1d544},{0x1d546,0x1d546},{0x1d54a,0x1d550},{0x1d56c,0x1d585},{0x1d5a0,0x1d5b9},{0x1d5d4,0x1d5ed},{0x1d608,0x1d621},{0x1d63c,0x1d655},
    {0x1d670,0x1d689},{0x1d6a8,0x1d6c0},{0x1d6e2,0x1d6fa},{0x1d71c,0x1d734},{0x1d756,0x1d76e},{0x1d790,0x1d7a8},{0x1d7ca,0x1d7ca},{0x1e900,0x1e921},
    {0x1f130,0x1f149},{0x1f150,0x1f169},{0x1f170,0x1f189},
};
static const uint32_t uni_lower[][2] = {
    {0xaa,0xaa},{0xb5,0xb5},{0xba,0xba},{0xdf,0xf6},{0xf8,0xff},{0x101,0x101},{0x103,0x103},{0x105,0x105},
    {0x107,0x107},{0x109,0x109},{0x10b,0x10b},{0x10d,0x10d},{0x10f,0x10f},{0x111,0x111},{0x113,0x113},{0x115,0x115},
    {0x117,0x117},{0x119,0x119},{0x11b,0x11b},{0x11d,0x11d},{0x11f,0x11f},{0x121,0x121},{0x123,0x123},{0x125,0x125},
    {0x127,0x127},{0x129,0x129},{0x12b,0x12b},{0x12d,0x12d},{0x12f,0x12f},{0x131,0x131},{0x133,0x133},{0x135,0x135},
    {0x137,0x138},{0x13a,0x13a},{0x13c,0x13c},{0x13e,0x13e},{0x140,0x140},{0x142,0x142},{0x144,0x144},{0x146,0x146},
    {0x148,0x149},{0x14b,0x14b},{0x14d,0x14d},{0x14f,0x14f},{0x151,0x151},{0x153,0x153},{0x155,0x155},{0x157,0x157},
    {0x159,0x159},{0x15b,0x15b},{0x15d,0x15d},{0x15f,0x15f},{0x161,0x161},{0x163,0x163},{0x165,0x165},{0x167,0x167},
    {0x169,0x169},{0x16b,0x16b},{0x16d,0x16d},{0x16f,0x16f},{0x171,0x171},{0x173,0x173},{0x175,0x175},{0x177,0x177},
    {0x17a,0x17a},{0x17c,0x17c},{0x17e,0x180},{0x183,0x183},{0x185,0x185},{0x188,0x188},{0x18c,0x18d},{0x192,0x192},
    {0x195,0x195},{0x199,0x19b},{0x19e,0x19e},{0x1a1,0x1a1},{0x1a3,0x1a3},{0x1a5,0x1a5},{0x1a8,0x1a8},{0x1aa,0x1ab},
    {0x1ad,0x1ad},{0x1b0,0x1b0},{0x1b4,0x1b4},{0x1b6,0x1b6},{0x1b9,0x1ba},{0x1bd,0x1bf},{0x1c6,0x1c6},{0x1c9,0x1c9},
    {0x1cc,0x1cc},{0x1ce,0x1ce},{0x1d0,0x1d0},{0x1d2,0x1d2},{0x1d4,0x1d4},{0x1d6,0x1d6},{0x1d8,0x1d8},{0x1da,0x1da},
    {0x1dc,0x1dd},{0x1df,0x1df},{0x1e1,0x1e1},{0x1e3,0x1e3},{0x1e5,0x1e5},{0x1e7,0x1e7},{0x1e9,0x1e9},{0x1eb,0x1eb},
    {0x1ed,0x1ed},{0x1ef,0x1f0},{0x1f3,0x1f3},{0x1f5,0x1f5},{0x1f9,0x1f9},{0x1fb,0x1fb},{0x1fd,0x1fd},{0x1ff,0x1ff},
    {0x201,0x201},{0x203,0x203},{0x205,0x205},{0x207,0x207},{0x209,0x209},{0x20b,0x20b},{0x20d,0x20d},{0x20f,0x20f},
    {0x211,0x211},{0x213,0x213},{0x215,0x215},{0x217,0x217},{0x219,0x219},{0x21b,0x21b},{0x21d,0x21d},{0x21f,0x21f},
    {0x221,0x221},{0x223,0x223},{0x225,0x225},{0x227,0x227},{0x229,0x229},{0x22b,0x22b},{0x22d,0x22d},{0x22f,0x22f},
    {0x231,0x231},{0x233,0x239},{0x23c,0x23c},{0x23f,0x240},{0x242,0x242},{0x247,0x247},{0x249,0x249},{0x24b,0x24b},
    {0x24d,0x24d},{0x24f,0x293},{0x296,0x2b8},{0x2c0,0x2c1},{0x2e0,0x2e4},{0x345,0x345},{0x371,0x371},{0x373,0x373},
    {0x377,0x377},{0x37a,0x37d},{0x390,0x390},{0x3ac,0x3ce},{0x3d0,0x3d1},{0x3d5,0x3d7},{0x3d9,0x3d9},{0x3db,0x3db},
    {0x3dd,0x3dd},{0x3df,0x3df},{0x3e1,0x3e1},{0x3e3,0x3e3},{0x3e5,0x3e5},{0x3e7,0x3e7},{0x3e9,0x3e9},{0x3eb,0x3eb},
    {0x3ed,0x3ed},{0x3ef,0x3f3},{0x3f5,0x3f5},{0x3f8,0x3f8},{0x3fb,0x3fc},{0x430,0x45f},{0x461,0x461},{0x463,0x463},
    {0x465,0x465},{0x467,0x467},{0x469,0x469},{0x46b,0x46b},{0x46d,0x46d},{0x46f,0x46f},{0x471,0x471},{0x473,0x473},
    {0x475,0x475},{0x477,0x477},{0x479,0x479},{0x47b,0x47b},{0x47d,0x47d},{0x47f,0x47f},{0x481,0x481},{0x48b,0x48b},
    {0x48d,0x48d},{0x48f,0x48f},{0x491,0x491},{0x493,0x493},{0x495,0x495},{0x497,0x497},{0x499,0x499},{0x49b,0x49b},
    {0x49d,0x49d},{0x49f,0x49f},{0x4a1,0x4a1},{0x4a3,0x4a3},{0x4a5,0x4a5},{0x4a7,0x4a7},{0x4a9,0x4a9},{0x4ab,0x4ab},
    {0x4ad,0x4ad},{0x4af,0x4af},{0x4b1,0x4b1},{0x4b3,0x4b3},{0x4b5,0x4b5},{0x4b7,0x4b7},{0x4b9,0x4b9},{0x4bb,0x4bb},
    {0x4bd,0x4bd},{0x4bf,0x4bf},{0x4c2,0x4c2},{0x4c4,0x4c4},{0x4c6,0x4c6},{0x4c8,0x4c8},{0x4ca,0x4ca},{0x4cc,0x4cc},
    {0x4ce,0x4cf},{0x4d1,0x4d1},{0x4d3,0x4d3},{0x4d5,0x4d5},{0x4d7,0x4d7},{0x4d9,0x4d9},{0x4db,0x4db},{0x4dd,0x4dd},
    {0x4df,0x4df},{0x4e1,0x4e1},{0x4e3,0x4e3},{0x4e5,0x4e5},{0x4e7,0x4e7},{0x4e9,0x4e9},{0x4eb,0x4eb},{0x4ed,0x4ed},
    {0x4ef,0x4ef},{0x4f1,0x4f1},{0x4f3,0x4f3},{0x4f5,0x4f5},{0x4f7,0x4f7},{0x4f9,0x4f9},{0x4fb,0x4fb},{0x4fd,0x4fd},
    {0x4ff,0x4ff},{0x501,0x501},{0x503,0x503},{0x505,0x505},{0x507,0x507},{0x509,0x509},{0x50b,0x50b},{0x50d,0x50d},
    {0x50f,0x50f},{0x511,0x511},{0x513,0x513},{0x515,0x515},{0x517,0x517},{0x519,0x519},{0x51b,0x51b},{0x51d,0x51d},
    {0x51f,0x51f},{0x521,0x521},{0x523,0x523},{0x525,0x525},{0x527,0x527},{0x529,0x529},{0x52b,0x52b},{0x52d,0x52d},
    {0x52f,0x52f},{0x560,0x588},{0x10d0,0x10fa},{0x10fc,0x10ff},{0x13f8,0x13fd},{0x1c80,0x1c88},{0x1c8a,0x1c8a},{0x1d00,0x1dbf},
    {0x1e01,0x1e01},{0x1e03,0x1e03},{0x1e05,0x1e05},{0x1e07,0x1e07},{0x1e09,0x1e09},{0x1e0b,0x1e0b},{0x1e0d,0x1e0d},{0x1e0f,0x1e0f},
    {0x1e11,0x1e11},{0x1e13,0x1e13},{0x1e15,0x1e15},{0x1e17,0x1e17},{0x1e19,0x1e19},{0x1e1b,0x1e1b},{0x1e1d,0x1e1d},{0x1e1f,0x1e1f},
    {0x1e21,0x1e21},{0x1e23,0x1e23},{0x1e25,0x1e25},{0x1e27,0x1e27},{0x1e29,0x1e29},{0x1e2b,0x1e2b},{0x1e2d,0x1e2d},{0x1e2f,0x1e2f},
    {0x1e31,0x1e31},{0x1e33,0x1e33},{0x1e35,0x1e35},{0x1e37,0x1e37},{0x1e39,0x1e39},{0x1e3b,0x1e3b},{0x1e3d,0x1e3d},{0x1e3f,0x1e3f},
    {0x1e41,0x1e41},{0x1e43,0x1e43},{0x1e45,0x1e45},{0x1e47,0x1e47},{0x1e49,0x1e49},{0x1e4b,0x1e4b},{0x1e4d,0x1e4d},{0x1e4f,0x1e4f},
    {0x1e51,0x1e51},{0x1e53,0x1e53},{0x1e55,0x1e55},{0x1e57,0x1e57},{0x1e59,0x1e59},{0x1e5b,0x1e5b},{0x1e5d,0x1e5d},{0x1e5f,0x1e5f},
    {0x1e61,0x1e61},{0x1e63,0x1e63},{0x1e65,0x1e65},{0x1e67,0x1e67},{0x1e69,0x1e69},{0x1e6b,0x1e6b},{0x1e6d,0x1e6d},{0x1e6f,0x1e6f},
    {0x1e71,0x1e71},{0x1e73,0x1e73},{0x1e75,0x1e75},{0x1e77,0x1e77},{0x1e79,0x1e79},{0x1e7b,0x1e7b},{0x1e7d,0x1e7d},{0x1e7f,0x1e7f},
    {0x1e81,0x1e81},{0x1e83,0x1e83},{0x1e85,0x1e85},{0x1e87,0x1e87},{0x1e89,0x1e89},{0x1e8b,0x1e8b},{0x1e8d,0x1e8d},{0x1e8f,0x1e8f},
    {0x1e91,0x1e91},{0x1e93,0x1e93},{0x1e95,0x1e9d},{0x1e9f,0x1e9f},{0x1ea1,0x1ea1},{0x1ea3,0x1ea3},{0x1ea5,0x1ea5},{0x1ea7,0x1ea7},
    {0x1ea9,0x1ea9},{0x1eab,0x1eab},{0x1ead,0x1ead},{0x1eaf,0x1eaf},{0x1eb1,0x1eb1},{0x1eb3,0x1eb3},{0x1eb5,0x1eb5},{0x1eb7,0x1eb7},
    {0x1eb9,0x1eb9},{0x1ebb,0x1ebb},{0x1ebd,0x1ebd},{0x1ebf,0x1ebf},{0x1ec1,0x1ec1},{0x1ec3,0x1ec3},{0x1ec5,0x1ec5},{0x1ec7,0x1ec7},
    {0x1ec9,0x1ec9},{0x1ecb,0x1ecb},{0x1ecd,0x1ecd},{0x1ecf,0x1ecf},{0x1ed1,0x1ed1},{0x1ed3,0x1ed3},{0x1ed5,0x1ed5},{0x1ed7,0x1ed7},
    {0x1ed9,0x1ed9},{0x1edb,0x1edb},{0x1edd,0x1edd},{0x1edf,0x1edf},{0x1ee1,0x1ee1},{0x1ee3,0x1ee3},{0x1ee5,0x1ee5},{0x1ee7,0x1ee7},
    {0x1ee9,0x1ee9},{0x1eeb,0x1eeb},{0x1eed,0x1eed},{0x1eef,0x1eef},{0x1ef1,0x1ef1},{0x1ef3,0x1ef3},{0x1ef5,0x1ef5},{0x1ef7,0x1ef7},
    {0x1ef9,0x1ef9},{0x1efb,0x1efb},{0x1efd,0x1efd},{0x1eff,0x1f07},{0x1f10,0x1f15},{0x1f20,0x1f27},{0x1f30,0x1f37},{0x1f40,0x1f45},
    {0x1f50,0x1f57},{0x1f60,0x1f67},{0x1f70,0x1f7d},{0x1f80,0x1f87},{0x1f90,0x1f97},{0x1fa0,0x1fa7},{0x1fb0,0x1fb4},{0x1fb6,0x1fb7},
    {0x1fbe,0x1fbe},{0x1fc2,0x1fc4},{0x1fc6,0x1fc7},{0x1fd0,0x1fd3},{0x1fd6,0x1fd7},{0x1fe0,0x1fe7},{0x1ff2,0x1ff4},{0x1ff6,0x1ff7},
    {0x2071,0x2071},{0x207f,0x207f},{0x2090,0x209c},{0x210a,0x210a},{0x210e,0x210f},{0x2113,0x2113},{0x212f,0x212f},{0x2134,0x2134},
    {0x2139,0x2139},{0x213c,0x213d},{0x2146,0x2149},{0x214e,0x214e},{0x2170,0x217f},{0x2184,0x2184},{0x24d0,0x24e9},{0x2c30,0x2c5f},
    {0x2c61,0x2c61},{0x2c65,0x2c66},{0x2c68,0x2c68},{0x2c6a,0x2c6a},{0x2c6c,0x2c6c},{0x2c71,0x2c71},{0x2c73,0x2c74},{0x2c76,0x2c7d},
    {0x2c81,0x2c81},{0x2c83,0x2c83},{0x2c85,0x2c85},{0x2c87,0x2c87},{0x2c89,0x2c89},{0x2c8b,0x2c8b},{0x2c8d,0x2c8d},{0x2c8f,0x2c8f},
    {0x2c91,0x2c91},{0x2c93,0x2c93},{0x2c95,0x2c95},{0x2c97,0x2c97},{0x2c99,0x2c99},{0x2c9b,0x2c9b},{0x2c9d,0x2c9d},{0x2c9f,0x2c9f},
    {0x2ca1,0x2ca1},{0x2ca3,0x2ca3},{0x2ca5,0x2ca5},{0x2ca7,0x2ca7},{0x2ca9,0x2ca9},{0x2cab,0x2cab},{0x2cad,0x2cad},{0x2caf,0x2caf},
    {0x2cb1,0x2cb1},{0x2cb3,0x2cb3},{0x2cb5,0x2cb5},{0x2cb7,0x2cb7},{0x2cb9,0x2cb9},{0x2cbb,0x2cbb},{0x2cbd,0x2cbd},{0x2cbf,0x2cbf},
    {0x2cc1,0x2cc1},{0x2cc3,0x2cc3},{0x2cc5,0x2cc5},{0x2cc7,0x2cc7},{0x2cc9,0x2cc9},{0x2ccb,0x2ccb},{0x2ccd,0x2ccd},{0x2ccf,0x2ccf},
    {0x2cd1,0x2cd1},{0x2cd3,0x2cd3},{0x2cd5,0x2cd5},{0x2cd7,0x2cd7},{0x2cd9,0x2cd9},{0x2cdb,0x2cdb},{0x2cdd,0x2cdd},{0x2cdf,0x2cdf},
    {0x2ce1,0x2ce1},{0x2ce3,0x2ce4},{0x2cec,0x2cec},{0x2cee,0x2cee},{0x2cf3,0x2cf3},{0x2d00,0x2d25},{0x2d27,0x2d27},{0x2d2d,0x2d2d},
    {0xa641,0xa641},{0xa643,0xa643},{0xa645,0xa645},{0xa647,0xa647},{0xa649,0xa649},{0xa64b,0xa64b},{0xa64d,0xa64d},{0xa64f,0xa64f},
    {0xa651,0xa651},{0xa653,0xa653},{0xa655,0xa655},{0xa657,0xa657},{0xa659,0xa659},{0xa65b,0xa65b},{0xa65d,0xa65d},{0xa65f,0xa65f},
    {0xa661,0xa661},{0xa663,0xa663},{0xa665,0xa665},{0xa667,0xa667},{0xa669,0xa669},{0xa66b,0xa66b},{0xa66d,0xa66d},{0xa681,0xa681},
    {0xa683,0xa683},{0xa685,0xa685},{0xa687,0xa687},{0xa689,0xa689},{0xa68b,0xa68b},{0xa68d,0xa68d},{0xa68f,0xa68f},{0xa691,0xa691},
    {0xa693,0xa693},{0xa695,0xa695},{0xa697,0xa697},{0xa699,0xa699},{0xa69b,0xa69d},{0xa723,0xa723},{0xa725,0xa725},{0xa727,0xa727},
    {0xa729,0xa729},{0xa72b,0xa72b},{0xa72d,0xa72d},{0xa72f,0xa731},{0xa733,0xa733},{0xa735,0xa735},{0xa737,0xa737},{0xa739,0xa739},
    {0xa73b,0xa73b},{0xa73d,0xa73d},{0xa73f,0xa73f},{0xa741,0xa741},{0xa743,0xa743},{0xa745,0xa745},{0xa747,0xa747},{0xa749,0xa749},
    {0xa74b,0xa74b},{0xa74d,0xa74d},{0xa74f,0xa74f},{0xa751,0xa751},{0xa753,0xa753},{0xa755,0xa755},{0xa757,0xa757},{0xa759,0xa759},
    {0xa75b,0xa75b},{0xa75d,0xa75d},{0xa75f,0xa75f},{0xa761,0xa761},{0xa763,0xa763},{0xa765,0xa765},{0xa767,0xa767},{0xa769,0xa769},
    {0xa76b,0xa76b},{0xa76d,0xa76d},{0xa76f,0xa778},{0xa77a,0xa77a},{0xa77c,0xa77c},{0xa77f,0xa77f},{0xa781,0xa781},{0xa783,0xa783},
    {0xa785,0xa785},{0xa787,0xa787},{0xa78c,0xa78c},{0xa78e,0xa78e},{0xa791,0xa791},{0xa793,0xa795},{0xa797,0xa797},{0xa799,0xa799},
    {0xa79b,0xa79b},{0xa79d,0xa79d},{0xa79f,0xa79f},{0xa7a1,0xa7a1},{0xa7a3,0xa7a3},{0xa7a5,0xa7a5},{0xa7a7,0xa7a7},{0xa7a9,0xa7a9},
    {0xa7af,0xa7af},{0xa7b5,0xa7b5},{0xa7b7,0xa7b7},{0xa7b9,0xa7b9},{0xa7bb,0xa7bb},{0xa7bd,0xa7bd},{0xa7bf,0xa7bf},{0xa7c1,0xa7c1},
    {0xa7c3,0xa7c3},{0xa7c8,0xa7c8},{0xa7ca,0xa7ca},{0xa7cd,0xa7cd},{0xa7cf,0xa7cf},{0xa7d1,0xa7d1},{0xa7d3,0xa7d3},{0xa7d5,0xa7d5},
    {0xa7d7,0xa7d7},{0xa7d9,0xa7d9},{0xa7db,0xa7db},{0xa7f1,0xa7f4},{0xa7f6,0xa7f6},{0xa7f8,0xa7fa},{0xab30,0xab5a},{0xab5c,0xab69},
    {0xab70,0xabbf},{0xfb00,0xfb06},{0xfb13,0xfb17},{0xff41,0xff5a},{0x10428,0x1044f},{0x104d8,0x104fb},{0x10597,0x105a1},{0x105a3,0x105b1},
    {0x105b3,0x105b9},{0x105bb,0x105bc},{0x10780,0x10780},{0x10783,0x10785},{0x10787,0x107b0},{0x107b2,0x107ba},{0x10cc0,0x10cf2},{0x10d70,0x10d85},
    {0x118c0,0x118df},{0x16e60,0x16e7f},{0x16ebb,0x16ed3},{0x1d41a,0x1d433},{0x1d44e,0x1d454},{0x1d456,0x1d467},{0x1d482,0x1d49b},{0x1d4b6,0x1d4b9},
    {0x1d4bb,0x1d4bb},{0x1d4bd,0x1d4c3},{0x1d4c5,0x1d4cf},{0x1d4ea,0x1d503},{0x1d51e,0x1d537},{0x1d552,0x1d56b},{0x1d586,0x1d59f},{0x1d5ba,0x1d5d3},
    {0x1d5ee,0x1d607},{0x1d622,0x1d63b},{0x1d656,0x1d66f},{0x1d68a,0x1d6a5},{0x1d6c2,0x1d6da},{0x1d6dc,0x1d6e1},{0x1d6fc,0x1d714},{0x1d716,0x1d71b},
    {0x1d736,0x1d74e},{0x1d750,0x1d755},{0x1d770,0x1d788},{0x1d78a,0x1d78f},{0x1d7aa,0x1d7c2},{0x1d7c4,0x1d7c9},{0x1d7cb,0x1d7cb},{0x1df00,0x1df09},
    {0x1df0b,0x1df1e},{0x1df25,0x1df2a},{0x1e030,0x1e06d},{0x1e922,0x1e943},
};
static const uint32_t uni_space[][2] = {
    {0x85,0x85},{0xa0,0xa0},{0x1680,0x1680},{0x2000,0x200a},{0x2028,0x2029},{0x202f,0x202f},{0x205f,0x205f},{0x3000,0x3000},
};
static const struct { uint32_t from, to; int32_t by; uint32_t step; } uni_to_lower[] = {
    {0xc0,0xd6,32,1},{0xd8,0xde,32,1},{0x100,0x12e,1,2},{0x132,0x136,1,2},{0x139,0x147,1,2},
    {0x14a,0x176,1,2},{0x178,0x178,-121,1},{0x179,0x17d,1,2},{0x181,0x181,210,1},{0x182,0x184,1,2},
    {0x186,0x186,206,1},{0x187,0x187,1,1},{0x189,0x18a,205,1},{0x18b,0x18b,1,1},{0x18e,0x18e,79,1},
    {0x18f,0x18f,202,1},{0x190,0x190,203,1},{0x191,0x191,1,1},{0x193,0x193,205,1},{0x194,0x194,207,1},
    {0x196,0x196,211,1},{0x197,0x197,209,1},{0x198,0x198,1,1},{0x19c,0x19c,211,1},{0x19d,0x19d,213,1},
    {0x19f,0x19f,214,1},{0x1a0,0x1a4,1,2},{0x1a6,0x1a6,218,1},{0x1a7,0x1a7,1,1},{0x1a9,0x1a9,218,1},
    {0x1ac,0x1ac,1,1},{0x1ae,0x1ae,218,1},{0x1af,0x1af,1,1},{0x1b1,0x1b2,217,1},{0x1b3,0x1b5,1,2},
    {0x1b7,0x1b7,219,1},{0x1b8,0x1b8,1,1},{0x1bc,0x1bc,1,1},{0x1c4,0x1c4,2,1},{0x1c5,0x1c5,1,1},
    {0x1c7,0x1c7,2,1},{0x1c8,0x1c8,1,1},{0x1ca,0x1ca,2,1},{0x1cb,0x1db,1,2},{0x1de,0x1ee,1,2},
    {0x1f1,0x1f1,2,1},{0x1f2,0x1f4,1,2},{0x1f6,0x1f6,-97,1},{0x1f7,0x1f7,-56,1},{0x1f8,0x21e,1,2},
    {0x220,0x220,-130,1},{0x222,0x232,1,2},{0x23a,0x23a,10795,1},{0x23b,0x23b,1,1},{0x23d,0x23d,-163,1},
    {0x23e,0x23e,10792,1},{0x241,0x241,1,1},{0x243,0x243,-195,1},{0x244,0x244,69,1},{0x245,0x245,71,1},
    {0x246,0x24e,1,2},{0x370,0x372,1,2},{0x376,0x376,1,1},{0x37f,0x37f,116,1},{0x386,0x386,38,1},
    {0x388,0x38a,37,1},{0x38c,0x38c,64,1},{0x38e,0x38f,63,1},{0x391,0x3a1,32,1},{0x3a3,0x3ab,32,1},
    {0x3cf,0x3cf,8,1},{0x3d8,0x3ee,1,2},{0x3f4,0x3f4,-60,1},{0x3f7,0x3f7,1,1},{0x3f9,0x3f9,-7,1},
    {0x3fa,0x3fa,1,1},{0x3fd,0x3ff,-130,1},{0x400,0x40f,80,1},{0x410,0x42f,32,1},{0x460,0x480,1,2},
    {0x48a,0x4be,1,2},{0x4c0,0x4c0,15,1},{0x4c1,0x4cd,1,2},{0x4d0,0x52e,1,2},{0x531,0x556,48,1},
    {0x10a0,0x10c5,7264,1},{0x10c7,0x10c7,7264,1},{0x10cd,0x10cd,7264,1},{0x13a0,0x13ef,38864,1},{0x13f0,0x13f5,8,1},
    {0x1c89,0x1c89,1,1},{0x1c90,0x1cba,-3008,1},{0x1cbd,0x1cbf,-3008,1},{0x1e00,0x1e94,1,2},{0x1e9e,0x1e9e,-7615,1},
    {0x1ea0,0x1efe,1,2},{0x1f08,0x1f0f,-8,1},{0x1f18,0x1f1d,-8,1},{0x1f28,0x1f2f,-8,1},{0x1f38,0x1f3f,-8,1},
    {0x1f48,0x1f4d,-8,1},{0x1f59,0x1f5f,-8,2},{0x1f68,0x1f6f,-8,1},{0x1f88,0x1f8f,-8,1},{0x1f98,0x1f9f,-8,1},
    {0x1fa8,0x1faf,-8,1},{0x1fb8,0x1fb9,-8,1},{0x1fba,0x1fbb,-74,1},{0x1fbc,0x1fbc,-9,1},{0x1fc8,0x1fcb,-86,1},
    {0x1fcc,0x1fcc,-9,1},{0x1fd8,0x1fd9,-8,1},{0x1fda,0x1fdb,-100,1},{0x1fe8,0x1fe9,-8,1},{0x1fea,0x1feb,-112,1},
    {0x1fec,0x1fec,-7,1},{0x1ff8,0x1ff9,-128,1},{0x1ffa,0x1ffb,-126,1},{0x1ffc,0x1ffc,-9,1},{0x2126,0x2126,-7517,1},
    {0x212a,0x212a,-8383,1},{0x212b,0x212b,-8262,1},{0x2132,0x2132,28,1},{0x2160,0x216f,16,1},{0x2183,0x2183,1,1},
    {0x24b6,0x24cf,26,1},{0x2c00,0x2c2f,48,1},{0x2c60,0x2c60,1,1},{0x2c62,0x2c62,-10743,1},{0x2c63,0x2c63,-3814,1},
    {0x2c64,0x2c64,-10727,1},{0x2c67,0x2c6b,1,2},{0x2c6d,0x2c6d,-10780,1},{0x2c6e,0x2c6e,-10749,1},{0x2c6f,0x2c6f,-10783,1},
    {0x2c70,0x2c70,-10782,1},{0x2c72,0x2c72,1,1},{0x2c75,0x2c75,1,1},{0x2c7e,0x2c7f,-10815,1},{0x2c80,0x2ce2,1,2},
    {0x2ceb,0x2ced,1,2},{0x2cf2,0x2cf2,1,1},{0xa640,0xa66c,1,2},{0xa680,0xa69a,1,2},{0xa722,0xa72e,1,2},
    {0xa732,0xa76e,1,2},{0xa779,0xa77b,1,2},{0xa77d,0xa77d,-35332,1},{0xa77e,0xa786,1,2},{0xa78b,0xa78b,1,1},
    {0xa78d,0xa78d,-42280,1},{0xa790,0xa792,1,2},{0xa796,0xa7a8,1,2},{0xa7aa,0xa7aa,-42308,1},{0xa7ab,0xa7ab,-42319,1},
    {0xa7ac,0xa7ac,-42315,1},{0xa7ad,0xa7ad,-42305,1},{0xa7ae,0xa7ae,-42308,1},{0xa7b0,0xa7b0,-42258,1},{0xa7b1,0xa7b1,-42282,1},
    {0xa7b2,0xa7b2,-42261,1},{0xa7b3,0xa7b3,928,1},{0xa7b4,0xa7c2,1,2},{0xa7c4,0xa7c4,-48,1},{0xa7c5,0xa7c5,-42307,1},
    {0xa7c6,0xa7c6,-35384,1},{0xa7c7,0xa7c9,1,2},{0xa7cb,0xa7cb,-42343,1},{0xa7cc,0xa7da,1,2},{0xa7dc,0xa7dc,-42561,1},
    {0xa7f5,0xa7f5,1,1},{0xff21,0xff3a,32,1},{0x10400,0x10427,40,1},{0x104b0,0x104d3,40,1},{0x10570,0x1057a,39,1},
    {0x1057c,0x1058a,39,1},{0x1058c,0x10592,39,1},{0x10594,0x10595,39,1},{0x10c80,0x10cb2,64,1},{0x10d50,0x10d65,32,1},
    {0x118a0,0x118bf,32,1},{0x16e40,0x16e5f,32,1},{0x16ea0,0x16eb8,27,1},{0x1e900,0x1e921,34,1},
};
static const uint32_t uni_to_lower_long[][4] = {
    {0x130,0x69,0x307,0x0},
};
static const struct { uint32_t from, to; int32_t by; uint32_t step; } uni_to_upper[] = {
    {0xb5,0xb5,743,1},{0xe0,0xf6,-32,1},{0xf8,0xfe,-32,1},{0xff,0xff,121,1},{0x101,0x12f,-1,2},
    {0x131,0x131,-232,1},{0x133,0x137,-1,2},{0x13a,0x148,-1,2},{0x14b,0x177,-1,2},{0x17a,0x17e,-1,2},
    {0x17f,0x17f,-300,1},{0x180,0x180,195,1},{0x183,0x185,-1,2},{0x188,0x188,-1,1},{0x18c,0x18c,-1,1},
    {0x192,0x192,-1,1},{0x195,0x195,97,1},{0x199,0x199,-1,1},{0x19a,0x19a,163,1},{0x19b,0x19b,42561,1},
    {0x19e,0x19e,130,1},{0x1a1,0x1a5,-1,2},{0x1a8,0x1a8,-1,1},{0x1ad,0x1ad,-1,1},{0x1b0,0x1b0,-1,1},
    {0x1b4,0x1b6,-1,2},{0x1b9,0x1b9,-1,1},{0x1bd,0x1bd,-1,1},{0x1bf,0x1bf,56,1},{0x1c5,0x1c5,-1,1},
    {0x1c6,0x1c6,-2,1},{0x1c8,0x1c8,-1,1},{0x1c9,0x1c9,-2,1},{0x1cb,0x1cb,-1,1},{0x1cc,0x1cc,-2,1},
    {0x1ce,0x1dc,-1,2},{0x1dd,0x1dd,-79,1},{0x1df,0x1ef,-1,2},{0x1f2,0x1f2,-1,1},{0x1f3,0x1f3,-2,1},
    {0x1f5,0x1f5,-1,1},{0x1f9,0x21f,-1,2},{0x223,0x233,-1,2},{0x23c,0x23c,-1,1},{0x23f,0x240,10815,1},
    {0x242,0x242,-1,1},{0x247,0x24f,-1,2},{0x250,0x250,10783,1},{0x251,0x251,10780,1},{0x252,0x252,10782,1},
    {0x253,0x253,-210,1},{0x254,0x254,-206,1},{0x256,0x257,-205,1},{0x259,0x259,-202,1},{0x25b,0x25b,-203,1},
    {0x25c,0x25c,42319,1},{0x260,0x260,-205,1},{0x261,0x261,42315,1},{0x263,0x263,-207,1},{0x264,0x264,42343,1},
    {0x265,0x265,42280,1},{0x266,0x266,42308,1},{0x268,0x268,-209,1},{0x269,0x269,-211,1},{0x26a,0x26a,42308,1},
    {0x26b,0x26b,10743,1},{0x26c,0x26c,42305,1},{0x26f,0x26f,-211,1},{0x271,0x271,10749,1},{0x272,0x272,-213,1},
    {0x275,0x275,-214,1},{0x27d,0x27d,10727,1},{0x280,0x280,-218,1},{0x282,0x282,42307,1},{0x283,0x283,-218,1},
    {0x287,0x287,42282,1},{0x288,0x288,-218,1},{0x289,0x289,-69,1},{0x28a,0x28b,-217,1},{0x28c,0x28c,-71,1},
    {0x292,0x292,-219,1},{0x29d,0x29d,42261,1},{0x29e,0x29e,42258,1},{0x345,0x345,84,1},{0x371,0x373,-1,2},
    {0x377,0x377,-1,1},{0x37b,0x37d,130,1},{0x3ac,0x3ac,-38,1},{0x3ad,0x3af,-37,1},{0x3b1,0x3c1,-32,1},
    {0x3c2,0x3c2,-31,1},{0x3c3,0x3cb,-32,1},{0x3cc,0x3cc,-64,1},{0x3cd,0x3ce,-63,1},{0x3d0,0x3d0,-62,1},
    {0x3d1,0x3d1,-57,1},{0x3d5,0x3d5,-47,1},{0x3d6,0x3d6,-54,1},{0x3d7,0x3d7,-8,1},{0x3d9,0x3ef,-1,2},
    {0x3f0,0x3f0,-86,1},{0x3f1,0x3f1,-80,1},{0x3f2,0x3f2,7,1},{0x3f3,0x3f3,-116,1},{0x3f5,0x3f5,-96,1},
    {0x3f8,0x3f8,-1,1},{0x3fb,0x3fb,-1,1},{0x430,0x44f,-32,1},{0x450,0x45f,-80,1},{0x461,0x481,-1,2},
    {0x48b,0x4bf,-1,2},{0x4c2,0x4ce,-1,2},{0x4cf,0x4cf,-15,1},{0x4d1,0x52f,-1,2},{0x561,0x586,-48,1},
    {0x10d0,0x10fa,3008,1},{0x10fd,0x10ff,3008,1},{0x13f8,0x13fd,-8,1},{0x1c80,0x1c80,-6254,1},{0x1c81,0x1c81,-6253,1},
    {0x1c82,0x1c82,-6244,1},{0x1c83,0x1c84,-6242,1},{0x1c85,0x1c85,-6243,1},{0x1c86,0x1c86,-6236,1},{0x1c87,0x1c87,-6181,1},
    {0x1c88,0x1c88,35266,1},{0x1c8a,0x1c8a,-1,1},{0x1d79,0x1d79,35332,1},{0x1d7d,0x1d7d,3814,1},{0x1d8e,0x1d8e,35384,1},
    {0x1e01,0x1e95,-1,2},{0x1e9b,0x1e9b,-59,1},{0x1ea1,0x1eff,-1,2},{0x1f00,0x1f07,8,1},{0x1f10,0x1f15,8,1},
    {0x1f20,0x1f27,8,1},{0x1f30,0x1f37,8,1},{0x1f40,0x1f45,8,1},{0x1f51,0x1f57,8,2},{0x1f60,0x1f67,8,1},
    {0x1f70,0x1f71,74,1},{0x1f72,0x1f75,86,1},{0x1f76,0x1f77,100,1},{0x1f78,0x1f79,128,1},{0x1f7a,0x1f7b,112,1},
    {0x1f7c,0x1f7d,126,1},{0x1fb0,0x1fb1,8,1},{0x1fbe,0x1fbe,-7205,1},{0x1fd0,0x1fd1,8,1},{0x1fe0,0x1fe1,8,1},
    {0x1fe5,0x1fe5,7,1},{0x214e,0x214e,-28,1},{0x2170,0x217f,-16,1},{0x2184,0x2184,-1,1},{0x24d0,0x24e9,-26,1},
    {0x2c30,0x2c5f,-48,1},{0x2c61,0x2c61,-1,1},{0x2c65,0x2c65,-10795,1},{0x2c66,0x2c66,-10792,1},{0x2c68,0x2c6c,-1,2},
    {0x2c73,0x2c73,-1,1},{0x2c76,0x2c76,-1,1},{0x2c81,0x2ce3,-1,2},{0x2cec,0x2cee,-1,2},{0x2cf3,0x2cf3,-1,1},
    {0x2d00,0x2d25,-7264,1},{0x2d27,0x2d27,-7264,1},{0x2d2d,0x2d2d,-7264,1},{0xa641,0xa66d,-1,2},{0xa681,0xa69b,-1,2},
    {0xa723,0xa72f,-1,2},{0xa733,0xa76f,-1,2},{0xa77a,0xa77c,-1,2},{0xa77f,0xa787,-1,2},{0xa78c,0xa78c,-1,1},
    {0xa791,0xa793,-1,2},{0xa794,0xa794,48,1},{0xa797,0xa7a9,-1,2},{0xa7b5,0xa7c3,-1,2},{0xa7c8,0xa7ca,-1,2},
    {0xa7cd,0xa7db,-1,2},{0xa7f6,0xa7f6,-1,1},{0xab53,0xab53,-928,1},{0xab70,0xabbf,-38864,1},{0xff41,0xff5a,-32,1},
    {0x10428,0x1044f,-40,1},{0x104d8,0x104fb,-40,1},{0x10597,0x105a1,-39,1},{0x105a3,0x105b1,-39,1},{0x105b3,0x105b9,-39,1},
    {0x105bb,0x105bc,-39,1},{0x10cc0,0x10cf2,-64,1},{0x10d70,0x10d85,-32,1},{0x118c0,0x118df,-32,1},{0x16e60,0x16e7f,-32,1},
    {0x16ebb,0x16ed3,-27,1},{0x1e922,0x1e943,-34,1},
};
static const uint32_t uni_to_upper_long[][4] = {
    {0xdf,0x53,0x53,0x0},{0x149,0x2bc,0x4e,0x0},{0x1f0,0x4a,0x30c,0x0},{0x390,0x399,0x308,0x301},{0x3b0,0x3a5,0x308,0x301},
    {0x587,0x535,0x552,0x0},{0x1e96,0x48,0x331,0x0},{0x1e97,0x54,0x308,0x0},{0x1e98,0x57,0x30a,0x0},{0x1e99,0x59,0x30a,0x0},
    {0x1e9a,0x41,0x2be,0x0},{0x1f50,0x3a5,0x313,0x0},{0x1f52,0x3a5,0x313,0x300},{0x1f54,0x3a5,0x313,0x301},{0x1f56,0x3a5,0x313,0x342},
    {0x1f80,0x1f08,0x399,0x0},{0x1f81,0x1f09,0x399,0x0},{0x1f82,0x1f0a,0x399,0x0},{0x1f83,0x1f0b,0x399,0x0},{0x1f84,0x1f0c,0x399,0x0},
    {0x1f85,0x1f0d,0x399,0x0},{0x1f86,0x1f0e,0x399,0x0},{0x1f87,0x1f0f,0x399,0x0},{0x1f88,0x1f08,0x399,0x0},{0x1f89,0x1f09,0x399,0x0},
    {0x1f8a,0x1f0a,0x399,0x0},{0x1f8b,0x1f0b,0x399,0x0},{0x1f8c,0x1f0c,0x399,0x0},{0x1f8d,0x1f0d,0x399,0x0},{0x1f8e,0x1f0e,0x399,0x0},
    {0x1f8f,0x1f0f,0x399,0x0},{0x1f90,0x1f28,0x399,0x0},{0x1f91,0x1f29,0x399,0x0},{0x1f92,0x1f2a,0x399,0x0},{0x1f93,0x1f2b,0x399,0x0},
    {0x1f94,0x1f2c,0x399,0x0},{0x1f95,0x1f2d,0x399,0x0},{0x1f96,0x1f2e,0x399,0x0},{0x1f97,0x1f2f,0x399,0x0},{0x1f98,0x1f28,0x399,0x0},
    {0x1f99,0x1f29,0x399,0x0},{0x1f9a,0x1f2a,0x399,0x0},{0x1f9b,0x1f2b,0x399,0x0},{0x1f9c,0x1f2c,0x399,0x0},{0x1f9d,0x1f2d,0x399,0x0},
    {0x1f9e,0x1f2e,0x399,0x0},{0x1f9f,0x1f2f,0x399,0x0},{0x1fa0,0x1f68,0x399,0x0},{0x1fa1,0x1f69,0x399,0x0},{0x1fa2,0x1f6a,0x399,0x0},
    {0x1fa3,0x1f6b,0x399,0x0},{0x1fa4,0x1f6c,0x399,0x0},{0x1fa5,0x1f6d,0x399,0x0},{0x1fa6,0x1f6e,0x399,0x0},{0x1fa7,0x1f6f,0x399,0x0},
    {0x1fa8,0x1f68,0x399,0x0},{0x1fa9,0x1f69,0x399,0x0},{0x1faa,0x1f6a,0x399,0x0},{0x1fab,0x1f6b,0x399,0x0},{0x1fac,0x1f6c,0x399,0x0},
    {0x1fad,0x1f6d,0x399,0x0},{0x1fae,0x1f6e,0x399,0x0},{0x1faf,0x1f6f,0x399,0x0},{0x1fb2,0x1fba,0x399,0x0},{0x1fb3,0x391,0x399,0x0},
    {0x1fb4,0x386,0x399,0x0},{0x1fb6,0x391,0x342,0x0},{0x1fb7,0x391,0x342,0x399},{0x1fbc,0x391,0x399,0x0},{0x1fc2,0x1fca,0x399,0x0},
    {0x1fc3,0x397,0x399,0x0},{0x1fc4,0x389,0x399,0x0},{0x1fc6,0x397,0x342,0x0},{0x1fc7,0x397,0x342,0x399},{0x1fcc,0x397,0x399,0x0},
    {0x1fd2,0x399,0x308,0x300},{0x1fd3,0x399,0x308,0x301},{0x1fd6,0x399,0x342,0x0},{0x1fd7,0x399,0x308,0x342},{0x1fe2,0x3a5,0x308,0x300},
    {0x1fe3,0x3a5,0x308,0x301},{0x1fe4,0x3a1,0x313,0x0},{0x1fe6,0x3a5,0x342,0x0},{0x1fe7,0x3a5,0x308,0x342},{0x1ff2,0x1ffa,0x399,0x0},
    {0x1ff3,0x3a9,0x399,0x0},{0x1ff4,0x38f,0x399,0x0},{0x1ff6,0x3a9,0x342,0x0},{0x1ff7,0x3a9,0x342,0x399},{0x1ffc,0x3a9,0x399,0x0},
    {0xfb00,0x46,0x46,0x0},{0xfb01,0x46,0x49,0x0},{0xfb02,0x46,0x4c,0x0},{0xfb03,0x46,0x46,0x49},{0xfb04,0x46,0x46,0x4c},
    {0xfb05,0x53,0x54,0x0},{0xfb06,0x53,0x54,0x0},{0xfb13,0x544,0x546,0x0},{0xfb14,0x544,0x535,0x0},{0xfb15,0x544,0x53b,0x0},
    {0xfb16,0x54e,0x546,0x0},{0xfb17,0x544,0x53d,0x0},
};

/* 149 ranges */
static const uint32_t uni_cased[][2] = {
    {0xaa,0xaa},{0xb5,0xb5},{0xba,0xba},{0xc0,0xd6},{0xd8,0xf6},{0xf8,0x1ba},{0x1bc,0x1bf},{0x1c4,0x293},
    {0x296,0x2af},{0x370,0x373},{0x376,0x377},{0x37b,0x37d},{0x37f,0x37f},{0x386,0x386},{0x388,0x38a},{0x38c,0x38c},
    {0x38e,0x3a1},{0x3a3,0x3f5},{0x3f7,0x481},{0x48a,0x52f},{0x531,0x556},{0x560,0x588},{0x10a0,0x10c5},{0x10c7,0x10c7},
    {0x10cd,0x10cd},{0x10d0,0x10fa},{0x10fd,0x10ff},{0x13a0,0x13f5},{0x13f8,0x13fd},{0x1c80,0x1c8a},{0x1c90,0x1cba},{0x1cbd,0x1cbf},
    {0x1d00,0x1d2b},{0x1d6b,0x1d77},{0x1d79,0x1d9a},{0x1e00,0x1f15},{0x1f18,0x1f1d},{0x1f20,0x1f45},{0x1f48,0x1f4d},{0x1f50,0x1f57},
    {0x1f59,0x1f59},{0x1f5b,0x1f5b},{0x1f5d,0x1f5d},{0x1f5f,0x1f7d},{0x1f80,0x1fb4},{0x1fb6,0x1fbc},{0x1fbe,0x1fbe},{0x1fc2,0x1fc4},
    {0x1fc6,0x1fcc},{0x1fd0,0x1fd3},{0x1fd6,0x1fdb},{0x1fe0,0x1fec},{0x1ff2,0x1ff4},{0x1ff6,0x1ffc},{0x2102,0x2102},{0x2107,0x2107},
    {0x210a,0x2113},{0x2115,0x2115},{0x2119,0x211d},{0x2124,0x2124},{0x2126,0x2126},{0x2128,0x2128},{0x212a,0x212d},{0x212f,0x2134},
    {0x2139,0x2139},{0x213c,0x213f},{0x2145,0x2149},{0x214e,0x214e},{0x2160,0x217f},{0x2183,0x2184},{0x24b6,0x24e9},{0x2c00,0x2c7b},
    {0x2c7e,0x2ce4},{0x2ceb,0x2cee},{0x2cf2,0x2cf3},{0x2d00,0x2d25},{0x2d27,0x2d27},{0x2d2d,0x2d2d},{0xa640,0xa66d},{0xa680,0xa69b},
    {0xa722,0xa76f},{0xa771,0xa787},{0xa78b,0xa78e},{0xa790,0xa7dc},{0xa7f5,0xa7f6},{0xa7fa,0xa7fa},{0xab30,0xab5a},{0xab60,0xab68},
    {0xab70,0xabbf},{0xfb00,0xfb06},{0xfb13,0xfb17},{0xff21,0xff3a},{0xff41,0xff5a},{0x10400,0x1044f},{0x104b0,0x104d3},{0x104d8,0x104fb},
    {0x10570,0x1057a},{0x1057c,0x1058a},{0x1058c,0x10592},{0x10594,0x10595},{0x10597,0x105a1},{0x105a3,0x105b1},{0x105b3,0x105b9},{0x105bb,0x105bc},
    {0x10c80,0x10cb2},{0x10cc0,0x10cf2},{0x10d50,0x10d65},{0x10d70,0x10d85},{0x118a0,0x118df},{0x16e40,0x16e7f},{0x16ea0,0x16eb8},{0x16ebb,0x16ed3},
    {0x1d400,0x1d454},{0x1d456,0x1d49c},{0x1d49e,0x1d49f},{0x1d4a2,0x1d4a2},{0x1d4a5,0x1d4a6},{0x1d4a9,0x1d4ac},{0x1d4ae,0x1d4b9},{0x1d4bb,0x1d4bb},
    {0x1d4bd,0x1d4c3},{0x1d4c5,0x1d505},{0x1d507,0x1d50a},{0x1d50d,0x1d514},{0x1d516,0x1d51c},{0x1d51e,0x1d539},{0x1d53b,0x1d53e},{0x1d540,0x1d544},
    {0x1d546,0x1d546},{0x1d54a,0x1d550},{0x1d552,0x1d6a5},{0x1d6a8,0x1d6c0},{0x1d6c2,0x1d6da},{0x1d6dc,0x1d6fa},{0x1d6fc,0x1d714},{0x1d716,0x1d734},
    {0x1d736,0x1d74e},{0x1d750,0x1d76e},{0x1d770,0x1d788},{0x1d78a,0x1d7a8},{0x1d7aa,0x1d7c2},{0x1d7c4,0x1d7cb},{0x1df00,0x1df09},{0x1df0b,0x1df1e},
    {0x1df25,0x1df2a},{0x1e900,0x1e943},{0x1f130,0x1f149},{0x1f150,0x1f169},{0x1f170,0x1f189},
};
/* 459 ranges */
static const uint32_t uni_case_ignorable[][2] = {
    {0xa8,0xa8},{0xad,0xad},{0xaf,0xaf},{0xb4,0xb4},{0xb7,0xb8},{0x2b0,0x36f},{0x374,0x375},{0x37a,0x37a},
    {0x384,0x385},{0x387,0x387},{0x483,0x489},{0x559,0x559},{0x55f,0x55f},{0x591,0x5bd},{0x5bf,0x5bf},{0x5c1,0x5c2},
    {0x5c4,0x5c5},{0x5c7,0x5c7},{0x5f4,0x5f4},{0x600,0x605},{0x610,0x61a},{0x61c,0x61c},{0x640,0x640},{0x64b,0x65f},
    {0x670,0x670},{0x6d6,0x6dd},{0x6df,0x6e8},{0x6ea,0x6ed},{0x70f,0x70f},{0x711,0x711},{0x730,0x74a},{0x7a6,0x7b0},
    {0x7eb,0x7f5},{0x7fa,0x7fa},{0x7fd,0x7fd},{0x816,0x82d},{0x859,0x85b},{0x888,0x888},{0x890,0x891},{0x897,0x89f},
    {0x8c9,0x902},{0x93a,0x93a},{0x93c,0x93c},{0x941,0x948},{0x94d,0x94d},{0x951,0x957},{0x962,0x963},{0x971,0x971},
    {0x981,0x981},{0x9bc,0x9bc},{0x9c1,0x9c4},{0x9cd,0x9cd},{0x9e2,0x9e3},{0x9fe,0x9fe},{0xa01,0xa02},{0xa3c,0xa3c},
    {0xa41,0xa42},{0xa47,0xa48},{0xa4b,0xa4d},{0xa51,0xa51},{0xa70,0xa71},{0xa75,0xa75},{0xa81,0xa82},{0xabc,0xabc},
    {0xac1,0xac5},{0xac7,0xac8},{0xacd,0xacd},{0xae2,0xae3},{0xafa,0xaff},{0xb01,0xb01},{0xb3c,0xb3c},{0xb3f,0xb3f},
    {0xb41,0xb44},{0xb4d,0xb4d},{0xb55,0xb56},{0xb62,0xb63},{0xb82,0xb82},{0xbc0,0xbc0},{0xbcd,0xbcd},{0xc00,0xc00},
    {0xc04,0xc04},{0xc3c,0xc3c},{0xc3e,0xc40},{0xc46,0xc48},{0xc4a,0xc4d},{0xc55,0xc56},{0xc62,0xc63},{0xc81,0xc81},
    {0xcbc,0xcbc},{0xcbf,0xcbf},{0xcc6,0xcc6},{0xccc,0xccd},{0xce2,0xce3},{0xd00,0xd01},{0xd3b,0xd3c},{0xd41,0xd44},
    {0xd4d,0xd4d},{0xd62,0xd63},{0xd81,0xd81},{0xdca,0xdca},{0xdd2,0xdd4},{0xdd6,0xdd6},{0xe31,0xe31},{0xe34,0xe3a},
    {0xe46,0xe4e},{0xeb1,0xeb1},{0xeb4,0xebc},{0xec6,0xec6},{0xec8,0xece},{0xf18,0xf19},{0xf35,0xf35},{0xf37,0xf37},
    {0xf39,0xf39},{0xf71,0xf7e},{0xf80,0xf84},{0xf86,0xf87},{0xf8d,0xf97},{0xf99,0xfbc},{0xfc6,0xfc6},{0x102d,0x1030},
    {0x1032,0x1037},{0x1039,0x103a},{0x103d,0x103e},{0x1058,0x1059},{0x105e,0x1060},{0x1071,0x1074},{0x1082,0x1082},{0x1085,0x1086},
    {0x108d,0x108d},{0x109d,0x109d},{0x10fc,0x10fc},{0x135d,0x135f},{0x1712,0x1714},{0x1732,0x1733},{0x1752,0x1753},{0x1772,0x1773},
    {0x17b4,0x17b5},{0x17b7,0x17bd},{0x17c6,0x17c6},{0x17c9,0x17d3},{0x17d7,0x17d7},{0x17dd,0x17dd},{0x180b,0x180f},{0x1843,0x1843},
    {0x1885,0x1886},{0x18a9,0x18a9},{0x1920,0x1922},{0x1927,0x1928},{0x1932,0x1932},{0x1939,0x193b},{0x1a17,0x1a18},{0x1a1b,0x1a1b},
    {0x1a56,0x1a56},{0x1a58,0x1a5e},{0x1a60,0x1a60},{0x1a62,0x1a62},{0x1a65,0x1a6c},{0x1a73,0x1a7c},{0x1a7f,0x1a7f},{0x1aa7,0x1aa7},
    {0x1ab0,0x1add},{0x1ae0,0x1aeb},{0x1b00,0x1b03},{0x1b34,0x1b34},{0x1b36,0x1b3a},{0x1b3c,0x1b3c},{0x1b42,0x1b42},{0x1b6b,0x1b73},
    {0x1b80,0x1b81},{0x1ba2,0x1ba5},{0x1ba8,0x1ba9},{0x1bab,0x1bad},{0x1be6,0x1be6},{0x1be8,0x1be9},{0x1bed,0x1bed},{0x1bef,0x1bf1},
    {0x1c2c,0x1c33},{0x1c36,0x1c37},{0x1c78,0x1c7d},{0x1cd0,0x1cd2},{0x1cd4,0x1ce0},{0x1ce2,0x1ce8},{0x1ced,0x1ced},{0x1cf4,0x1cf4},
    {0x1cf8,0x1cf9},{0x1d2c,0x1d6a},{0x1d78,0x1d78},{0x1d9b,0x1dff},{0x1fbd,0x1fbd},{0x1fbf,0x1fc1},{0x1fcd,0x1fcf},{0x1fdd,0x1fdf},
    {0x1fed,0x1fef},{0x1ffd,0x1ffe},{0x200b,0x200f},{0x2018,0x2019},{0x2024,0x2024},{0x2027,0x2027},{0x202a,0x202e},{0x2060,0x2064},
    {0x2066,0x206f},{0x2071,0x2071},{0x207f,0x207f},{0x2090,0x209c},{0x20d0,0x20f0},{0x2c7c,0x2c7d},{0x2cef,0x2cf1},{0x2d6f,0x2d6f},
    {0x2d7f,0x2d7f},{0x2de0,0x2dff},{0x2e2f,0x2e2f},{0x3005,0x3005},{0x302a,0x302d},{0x3031,0x3035},{0x303b,0x303b},{0x3099,0x309e},
    {0x30fc,0x30fe},{0xa015,0xa015},{0xa4f8,0xa4fd},{0xa60c,0xa60c},{0xa66f,0xa672},{0xa674,0xa67d},{0xa67f,0xa67f},{0xa69c,0xa69f},
    {0xa6f0,0xa6f1},{0xa700,0xa721},{0xa770,0xa770},{0xa788,0xa78a},{0xa7f1,0xa7f4},{0xa7f8,0xa7f9},{0xa802,0xa802},{0xa806,0xa806},
    {0xa80b,0xa80b},{0xa825,0xa826},{0xa82c,0xa82c},{0xa8c4,0xa8c5},{0xa8e0,0xa8f1},{0xa8ff,0xa8ff},{0xa926,0xa92d},{0xa947,0xa951},
    {0xa980,0xa982},{0xa9b3,0xa9b3},{0xa9b6,0xa9b9},{0xa9bc,0xa9bd},{0xa9cf,0xa9cf},{0xa9e5,0xa9e6},{0xaa29,0xaa2e},{0xaa31,0xaa32},
    {0xaa35,0xaa36},{0xaa43,0xaa43},{0xaa4c,0xaa4c},{0xaa70,0xaa70},{0xaa7c,0xaa7c},{0xaab0,0xaab0},{0xaab2,0xaab4},{0xaab7,0xaab8},
    {0xaabe,0xaabf},{0xaac1,0xaac1},{0xaadd,0xaadd},{0xaaec,0xaaed},{0xaaf3,0xaaf4},{0xaaf6,0xaaf6},{0xab5b,0xab5f},{0xab69,0xab6b},
    {0xabe5,0xabe5},{0xabe8,0xabe8},{0xabed,0xabed},{0xfb1e,0xfb1e},{0xfbb2,0xfbc2},{0xfe00,0xfe0f},{0xfe13,0xfe13},{0xfe20,0xfe2f},
    {0xfe52,0xfe52},{0xfe55,0xfe55},{0xfeff,0xfeff},{0xff07,0xff07},{0xff0e,0xff0e},{0xff1a,0xff1a},{0xff3e,0xff3e},{0xff40,0xff40},
    {0xff70,0xff70},{0xff9e,0xff9f},{0xffe3,0xffe3},{0xfff9,0xfffb},{0x101fd,0x101fd},{0x102e0,0x102e0},{0x10376,0x1037a},{0x10780,0x10785},
    {0x10787,0x107b0},{0x107b2,0x107ba},{0x10a01,0x10a03},{0x10a05,0x10a06},{0x10a0c,0x10a0f},{0x10a38,0x10a3a},{0x10a3f,0x10a3f},{0x10ae5,0x10ae6},
    {0x10d24,0x10d27},{0x10d4e,0x10d4e},{0x10d69,0x10d6d},{0x10d6f,0x10d6f},{0x10eab,0x10eac},{0x10ec5,0x10ec5},{0x10efa,0x10eff},{0x10f46,0x10f50},
    {0x10f82,0x10f85},{0x11001,0x11001},{0x11038,0x11046},{0x11070,0x11070},{0x11073,0x11074},{0x1107f,0x11081},{0x110b3,0x110b6},{0x110b9,0x110ba},
    {0x110bd,0x110bd},{0x110c2,0x110c2},{0x110cd,0x110cd},{0x11100,0x11102},{0x11127,0x1112b},{0x1112d,0x11134},{0x11173,0x11173},{0x11180,0x11181},
    {0x111b6,0x111be},{0x111c9,0x111cc},{0x111cf,0x111cf},{0x1122f,0x11231},{0x11234,0x11234},{0x11236,0x11237},{0x1123e,0x1123e},{0x11241,0x11241},
    {0x112df,0x112df},{0x112e3,0x112ea},{0x11300,0x11301},{0x1133b,0x1133c},{0x11340,0x11340},{0x11366,0x1136c},{0x11370,0x11374},{0x113bb,0x113c0},
    {0x113ce,0x113ce},{0x113d0,0x113d0},{0x113d2,0x113d2},{0x113e1,0x113e2},{0x11438,0x1143f},{0x11442,0x11444},{0x11446,0x11446},{0x1145e,0x1145e},
    {0x114b3,0x114b8},{0x114ba,0x114ba},{0x114bf,0x114c0},{0x114c2,0x114c3},{0x115b2,0x115b5},{0x115bc,0x115bd},{0x115bf,0x115c0},{0x115dc,0x115dd},
    {0x11633,0x1163a},{0x1163d,0x1163d},{0x1163f,0x11640},{0x116ab,0x116ab},{0x116ad,0x116ad},{0x116b0,0x116b5},{0x116b7,0x116b7},{0x1171d,0x1171d},
    {0x1171f,0x1171f},{0x11722,0x11725},{0x11727,0x1172b},{0x1182f,0x11837},{0x11839,0x1183a},{0x1193b,0x1193c},{0x1193e,0x1193e},{0x11943,0x11943},
    {0x119d4,0x119d7},{0x119da,0x119db},{0x119e0,0x119e0},{0x11a01,0x11a0a},{0x11a33,0x11a38},{0x11a3b,0x11a3e},{0x11a47,0x11a47},{0x11a51,0x11a56},
    {0x11a59,0x11a5b},{0x11a8a,0x11a96},{0x11a98,0x11a99},{0x11b60,0x11b60},{0x11b62,0x11b64},{0x11b66,0x11b66},{0x11c30,0x11c36},{0x11c38,0x11c3d},
    {0x11c3f,0x11c3f},{0x11c92,0x11ca7},{0x11caa,0x11cb0},{0x11cb2,0x11cb3},{0x11cb5,0x11cb6},{0x11d31,0x11d36},{0x11d3a,0x11d3a},{0x11d3c,0x11d3d},
    {0x11d3f,0x11d45},{0x11d47,0x11d47},{0x11d90,0x11d91},{0x11d95,0x11d95},{0x11d97,0x11d97},{0x11dd9,0x11dd9},{0x11ef3,0x11ef4},{0x11f00,0x11f01},
    {0x11f36,0x11f3a},{0x11f40,0x11f40},{0x11f42,0x11f42},{0x11f5a,0x11f5a},{0x13430,0x13440},{0x13447,0x13455},{0x1611e,0x16129},{0x1612d,0x1612f},
    {0x16af0,0x16af4},{0x16b30,0x16b36},{0x16b40,0x16b43},{0x16d40,0x16d42},{0x16d6b,0x16d6c},{0x16f4f,0x16f4f},{0x16f8f,0x16f9f},{0x16fe0,0x16fe1},
    {0x16fe3,0x16fe4},{0x16ff2,0x16ff3},{0x1aff0,0x1aff3},{0x1aff5,0x1affb},{0x1affd,0x1affe},{0x1bc9d,0x1bc9e},{0x1bca0,0x1bca3},{0x1cf00,0x1cf2d},
    {0x1cf30,0x1cf46},{0x1d167,0x1d169},{0x1d173,0x1d182},{0x1d185,0x1d18b},{0x1d1aa,0x1d1ad},{0x1d242,0x1d244},{0x1da00,0x1da36},{0x1da3b,0x1da6c},
    {0x1da75,0x1da75},{0x1da84,0x1da84},{0x1da9b,0x1da9f},{0x1daa1,0x1daaf},{0x1e000,0x1e006},{0x1e008,0x1e018},{0x1e01b,0x1e021},{0x1e023,0x1e024},
    {0x1e026,0x1e02a},{0x1e030,0x1e06d},{0x1e08f,0x1e08f},{0x1e130,0x1e13d},{0x1e2ae,0x1e2ae},{0x1e2ec,0x1e2ef},{0x1e4eb,0x1e4ef},{0x1e5ee,0x1e5ef},
    {0x1e6e3,0x1e6e3},{0x1e6e6,0x1e6e6},{0x1e6ee,0x1e6ef},{0x1e6f5,0x1e6f5},{0x1e6ff,0x1e6ff},{0x1e8d0,0x1e8d6},{0x1e944,0x1e94b},{0x1f3fb,0x1f3ff},
    {0xe0001,0xe0001},{0xe0020,0xe007f},{0xe0100,0xe01ef},
};

static bool in_ranges(const uint32_t (*r)[2], size_t n, uint32_t c) {
    size_t from = 0, to = n;
    while (from < to) { size_t mid = (from + to) / 2; if (c < r[mid][0]) to = mid; else if (c > r[mid][1]) from = mid + 1; else return true; }
    return false;
}
#define IN(t, c) in_ranges(t, sizeof(t) / sizeof(*t), c)
/* 1 a letter, 2 a number, 3 and 4 upper and lower case, 10 white space, 11 white space of ASCII */
bool clack_std_pure_char_is(uint32_t c, int64_t what) {
    bool upper = c >= 'A' && c <= 'Z', lower = c >= 'a' && c <= 'z';
    if (what == 11) return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
    if (c < 128) return what == 1 ? upper || lower : what == 2 ? c >= '0' && c <= '9' : what == 3 ? upper : what == 4 ? lower : c == ' ' || (c >= 9 && c <= 13);
    switch (what) {
    case 1: return IN(uni_alphabetic, c);
    case 2: return IN(uni_numeric, c);
    case 3: return IN(uni_upper, c);
    case 4: return IN(uni_lower, c);
    default: return IN(uni_space, c);
    }
}
static size_t put_char(char *to, uint32_t c) {
    if (c < 0x80) { to[0] = (char)c; return 1; }
    if (c < 0x800) { to[0] = (char)(0xC0 | c >> 6); to[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { to[0] = (char)(0xE0 | c >> 12); to[1] = (char)(0x80 | (c >> 6 & 63)); to[2] = (char)(0x80 | (c & 63)); return 3; }
    to[0] = (char)(0xF0 | c >> 18); to[1] = (char)(0x80 | (c >> 12 & 63)); to[2] = (char)(0x80 | (c >> 6 & 63)); to[3] = (char)(0x80 | (c & 63)); return 4;
}
/* The character in the other case, as text: some become two or three. */
static size_t cased(char *to, uint32_t c, bool upper) {
    if (c < 128) { *to = (char)(upper ? c >= 'a' && c <= 'z' ? c - 32 : c : c >= 'A' && c <= 'Z' ? c + 32 : c); return 1; }
#define CASED(t, more) do { \
        size_t from = 0, last = sizeof(t) / sizeof(*t); \
        while (from < last) { size_t mid = (from + last) / 2; if (c < t[mid].from) last = mid; else if (c > t[mid].to) from = mid + 1; else return put_char(to, (c - t[mid].from) % t[mid].step ? c : (uint32_t)((int32_t)c + t[mid].by)); } \
        for (size_t i = 0; i < sizeof(more) / sizeof(*more); i++) if (more[i][0] == c) { size_t n = 0; for (int k = 1; k < 4 && more[i][k]; k++) n += put_char(to + n, more[i][k]); return n; } \
    } while (0)
    if (upper) CASED(uni_to_upper, uni_to_upper_long); else CASED(uni_to_lower, uni_to_lower_long);
    return put_char(to, c);
}
ClackString clack_std_pure_char_case(uint32_t c, bool upper) { char b[16]; return text(b, cased(b, c, upper)); }
static uint32_t char_in(ClackString s, size_t at, size_t *len) {
    const uint8_t *p = (const uint8_t *)s.data + at; size_t left = s.len - at, bad, n = one_char(p, left, &bad);
    if (!n) { *len = 1; return 0xFFFD; }
    *len = n;
    return n == 1 ? p[0] : n == 2 ? (uint32_t)(p[0] & 31) << 6 | (p[1] & 63) : n == 3 ? (uint32_t)(p[0] & 15) << 12 | (uint32_t)(p[1] & 63) << 6 | (p[2] & 63) : (uint32_t)(p[0] & 7) << 18 | (uint32_t)(p[1] & 63) << 12 | (uint32_t)(p[2] & 63) << 6 | (p[3] & 63);
}
static size_t start_of(ClackString s, size_t to) { size_t at = to - 1; while (at && to - at < 4 && ((uint8_t)s.data[at] & 0xC0) == 0x80) at--; return at; }
uint32_t clack_std_pure_char_at(ClackString s, size_t at, size_t *len) { if (at >= s.len) clack_panic("cannot remove a char from the end of a string", "std::string", 0); return char_in(s, at, len); }
uint32_t clack_std_pure_char_before(ClackString s, size_t at, size_t *len) { size_t from = start_of(s, at); uint32_t c = char_in(s, from, len); *len = at - from; return c; }
uint32_t clack_std_pure_char_of(uint32_t n) { return n; }
static bool is_case_ignorable(uint32_t c) {
    if (c < 128) return c == '\'' || c == '.' || c == ':' || c == '^' || c == '`';
    return IN(uni_case_ignorable, c);
}
static bool is_cased(uint32_t c) {
    if (c < 128) return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    return IN(uni_cased, c);
}
/* `to_lowercase`: a sigma at the end of a word becomes the other small sigma. */
ClackString clack_std_pure_case(ClackString s, bool upper) {
    ClackString out = clack_str_with_cap(s.len);
    for (size_t at = 0, n; at < s.len; at += n) {
        uint32_t c = char_in(s, at, &n); char b[16]; size_t k = cased(b, c, upper);
        if (c == 0x3A3 && !upper) {
            bool before = false, after = false; size_t len;
            for (size_t i = at; i;) { size_t from = start_of(s, i); uint32_t x = char_in(s, from, &len); i = from; if (is_case_ignorable(x)) continue; before = is_cased(x); break; }
            for (size_t i = at + n; i < s.len; i += len) { uint32_t x = char_in(s, i, &len); if (is_case_ignorable(x)) continue; after = is_cased(x); break; }
            if (before && !after) k = put_char(b, 0x3C2);
        }
        clack_str_push_len(&out, b, k);
    }
    return out;
}
ClackString clack_std_pure_ascii(ClackString s, bool upper) { return upper ? clack_str_to_upper(s) : clack_str_to_lower(s); }
size_t clack_std_pure_room(ClackString s) { return s.cap > s.len ? s.cap : s.len; }
ClackString clack_std_pure_kept(ClackString s) { ClackString all = clack_str_clone(s); all.cap = 0; return all; }  /* nobody frees it: it is there for good */
bool clack_std_pure_same_ascii(ClackString a, ClackString b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; i++) { char x = a.data[i], y = b.data[i]; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return false; }
    return true;
}
/* The first and the last place of `what`, or of any character of it where it is a set. An empty text is found before every character. */
static bool in_set(ClackString s, size_t at, size_t n, ClackString set) {
    for (size_t i = 0, k; i < set.len; i += k) { char_in(set, i, &k); if (k == n && !memcmp(set.data + i, s.data + at, n)) return true; }
    return false;
}
int64_t clack_std_pure_find(ClackString s, ClackString what, bool set, size_t from, size_t *len) {
    if (set) { for (size_t at = from, n; at < s.len; at += n) { char_in(s, at, &n); if (in_set(s, at, n, what)) { *len = n; return (int64_t)at; } } return -1; }
    *len = what.len;
    if (!what.len) return from <= s.len ? (int64_t)from : -1;
    if (from > s.len || s.len - from < what.len) return -1;
    for (const char *p = s.data + from, *end = s.data + s.len; (size_t)(end - p) >= what.len; p++) {
        p = memchr(p, what.data[0], (size_t)(end - p) - what.len + 1);
        if (!p) break;
        if (!memcmp(p, what.data, what.len)) return p - s.data;
    }
    return -1;
}
int64_t clack_std_pure_rfind(ClackString s, ClackString what, bool set, size_t to, size_t *len) {
    if (set) { while (to) { size_t at = start_of(s, to); if (in_set(s, at, to - at, what)) { *len = to - at; return (int64_t)at; } to = at; } return -1; }
    *len = what.len;
    for (size_t at = to; at >= what.len; at--) { if (!memcmp(s.data + at - what.len, what.data, what.len)) return (int64_t)(at - what.len); if (!at) break; }
    return -1;
}
/* Any of several characters: where the first is (0), whether it is at the start (1) or at the end (2), where the last is (3); -1 for nowhere. */
static bool one_of(uint32_t c, ClackVec set) { for (size_t i = 0; i < set.len; i++) if (((const uint32_t *)set.data)[i] == c) return true; return false; }
int64_t clack_std_pure_find_set(ClackString s, ClackVec set, int how) {
    size_t n;
    if (how < 2) { for (size_t at = 0; at < s.len; at += n) { if (one_of(char_in(s, at, &n), set)) return (int64_t)at; if (how) break; } return -1; }
    for (size_t to = s.len; to;) { size_t at = start_of(s, to); if (one_of(char_in(s, at, &n), set)) return (int64_t)at; if (how == 2) break; to = at; }
    return -1;
}
ClackVec clack_std_pure_split_set(ClackString s, ClackVec set, bool view) {
    ClackVec out = clack_vec_new(sizeof(ClackString)); size_t from = 0, n;
    for (size_t at = 0; at <= s.len; at += n) {
        n = 1;
        if (at < s.len && !one_of(char_in(s, at, &n), set)) continue;
        ClackString part = view ? clack_str_part(s, from, at) : clack_str_slice(s, from, at); clack_vec_push_raw(&out, &part); from = at + n;
    }
    return out;
}
uint64_t clack_std_pure_bits(double x) { uint64_t n; memcpy(&n, &x, 8); return n; }
uint32_t clack_std_pure_bits32(float x) { uint32_t n; memcpy(&n, &x, 4); return n; }
double clack_std_pure_of_bits(uint64_t n) { double x; memcpy(&x, &n, 8); return x; }
float clack_std_pure_of_bits32(uint32_t n) { float x; memcpy(&x, &n, 4); return x; }
static float math32(float x, float y, int64_t what) {
    switch (what) {
    case 0: return sqrtf(x); case 1: return log10f(x); case 2: return log2f(x); case 3: return log1pf(x); case 4: return expm1f(x); case 5: return exp2f(x);
    case 6: return cbrtf(x); case 7: return asinf(x); case 8: return acosf(x); case 9: return atanf(x); case 10: return sinhf(x); case 11: return coshf(x);
    case 12: return tanhf(x); case 13: return atan2f(x, y); case 14: return hypotf(x, y); default: return x * y;
    }
}
/* what: which one, and 32 more for that of an f32. */
double clack_std_pure_math(double x, double y, int64_t what) {
    if (what >= 32) return math32((float)x, (float)y, what - 32);
    switch (what) {
    case 0: return sqrt(x); case 1: return log10(x); case 2: return log2(x); case 3: return log1p(x); case 4: return expm1(x); case 5: return exp2(x);
    case 6: return cbrt(x); case 7: return asin(x); case 8: return acos(x); case 9: return atan(x); case 10: return sinh(x); case 11: return cosh(x);
    case 12: return tanh(x); case 13: return atan2(x, y); case 14: return hypot(x, y); default: return x * y;
    }
}
double clack_std_pure_fma(double x, double y, double z) { return fma(x, y, z); }
float clack_std_pure_fma32(float x, float y, float z) { return fmaf(x, y, z); }
