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
#include <errno.h>
#include <stdatomic.h>
#include <time.h>

enum { EOF_EARLY = -100001, WROTE_NONE = -100002, HAS_NUL = -100004, BAD_ADDRESS = -100005, CUT_WITHOUT_WRITE = -100006, NO_HOST = -100007 };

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
        if (s[i] < 0x80) { ++i; continue; }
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
ClackString clack_std_pure_text(ClackVec *b) { return b->len ? text((const char *)b->data, b->len) : none(); }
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
uint64_t clack_std_pure_hash_num(uint64_t n) { return clack_hash_bytes(&n, sizeof n); }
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
static size_t digits(char *out, uint64_t whole, uint64_t part, unsigned width, int64_t most) {  /* whole.part, `width` digits after the point */
    char tail[24];
    if (most >= 0 && (uint64_t)most < width) {  /* the last one kept is rounded */
        uint64_t cut = 1;
        for (unsigned i = (unsigned)most; i < width; ++i) cut *= 10;
        uint64_t rest = part % cut;
        part /= cut;
        if (rest * 2 > cut || (rest * 2 == cut && (most ? part & 1 : whole & 1))) ++part;
        uint64_t limit = 1;
        for (int64_t i = 0; i < most; ++i) limit *= 10;
        if (part >= limit) { part -= limit; ++whole; }
        width = (unsigned)most;
    }
    int n = snprintf(out, 48, "%llu", (unsigned long long)whole);
    if (!width || (most < 0 && !part)) {
        if (most > 0) { out[n++] = '.'; for (int64_t i = 0; i < most && n < 60; ++i) out[n++] = '0'; }
        return (size_t)n;
    }
    snprintf(tail, sizeof tail, "%0*llu", (int)width, (unsigned long long)part);
    size_t t = strlen(tail);
    if (most < 0) while (t && tail[t - 1] == '0') --t;
    out[n++] = '.';
    memcpy(out + n, tail, t); n += (int)t;
    for (int64_t i = (int64_t)t; i < most && n < 60; ++i) out[n++] = '0';
    return (size_t)n;
}
static ClackString duration(uint64_t secs, uint32_t nanos, int64_t most) {
    char b[80]; size_t n; const char *unit;
    if (secs) { n = digits(b, secs, nanos, 9, most); unit = "s"; }
    else if (nanos >= 1000000) { n = digits(b, nanos / 1000000, nanos % 1000000, 6, most); unit = "ms"; }
    else if (nanos >= 1000) { n = digits(b, nanos / 1000, nanos % 1000, 3, most); unit = "\xC2\xB5s"; }
    else { n = digits(b, nanos, 0, 0, most); unit = "ns"; }
    memcpy(b + n, unit, strlen(unit) + 1);
    return clack_str_from_cstr(b);
}
ClackString clack_std_pure_duration(uint64_t secs, uint32_t nanos) { return duration(secs, nanos, -1); }
/* `{:.2?}` */
ClackString clack_std_pure_duration_as(uint64_t secs, uint32_t nanos, ClackString spec) {
    int64_t most = -1;
    for (size_t i = 0; i < spec.len; ++i) if (spec.data[i] == '.') { most = 0; while (++i < spec.len && spec.data[i] >= '0' && spec.data[i] <= '9') most = most * 10 + spec.data[i] - '0'; }
    return duration(secs, nanos, most > 20 ? 20 : most);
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
void clack_std_pure_append_text(ClackVec *out, ClackString s) { append(out, s.data, s.len); }
uint8_t clack_std_pure_byte(ClackString s, size_t i) { return i < s.len ? (uint8_t)s.data[i] : 0; }

/* ---- what several holders share ---- */
/* All that hold it strongly have one of the weak ones together. */
typedef struct { atomic_long strong, weak; } Count;
static Count *count_of(int64_t n) { return (Count *)(intptr_t)n; }
int64_t clack_std_count_new(void) {
    Count *c = clack_alloc(sizeof *c);
    atomic_init(&c->strong, 1); atomic_init(&c->weak, 1);
    return (int64_t)(intptr_t)c;
}
int64_t clack_std_count_is(int64_t n, int64_t weak) {
    long strong = atomic_load(&count_of(n)->strong);
    return !weak ? strong : atomic_load(&count_of(n)->weak) - (strong > 0);
}
void clack_std_count_add(int64_t n, int64_t weak) { atomic_fetch_add_explicit(weak ? &count_of(n)->weak : &count_of(n)->strong, 1, memory_order_relaxed); }
bool clack_std_count_up(int64_t n) {
    long was = atomic_load(&count_of(n)->strong);
    while (was) if (atomic_compare_exchange_weak(&count_of(n)->strong, &was, was + 1)) return true;
    return false;
}
/* True when it was the last strong one: what is held is to be released. */
bool clack_std_count_drop(int64_t n, int64_t weak) {
    Count *c = count_of(n);
    if (!weak && atomic_fetch_sub_explicit(&c->strong, 1, memory_order_acq_rel) != 1) return false;
    if (atomic_fetch_sub_explicit(&c->weak, 1, memory_order_acq_rel) == 1) clack_free(c);
    return !weak;
}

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
/* The bytes with a NUL after them. Those of a part of another text have none of their own. */
static char *path(ClackString s, char *room, size_t size) {
    char *to = s.len < size ? room : clack_alloc(s.len + 1);
    if (s.len) memcpy(to, s.data, s.len);
    to[s.len] = 0;
    return to;
}
#define PATH(name, s) char name##_room[1024]; if (has_nul(s)) return HAS_NUL; char *name = path(s, name##_room, sizeof name##_room)
#define DONE(name) do { int e_ = errno; if (name != name##_room) clack_free(name); errno = e_; } while (0)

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
typedef struct { atomic_long users; int fd; } Fd;
static Fd *fd_of(int64_t h) { return (Fd *)(intptr_t)h; }
int64_t clack_std_fd_wrap(int64_t fd) {
    Fd *f = clack_alloc(sizeof *f);
    atomic_init(&f->users, 1); f->fd = (int)fd;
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
static int64_t read_some(int fd, void *to, size_t n) { ssize_t r; AGAIN(r, read(fd, to, n > INT_MAX ? INT_MAX : n)); return r < 0 ? FAIL : r; }
static int64_t write_some(int fd, const void *from, size_t n) { ssize_t r; AGAIN(r, write(fd, from, n > INT_MAX ? INT_MAX : n)); return r < 0 ? FAIL : r; }
static int64_t write_all(int fd, const char *from, size_t n) {
    while (n) {
        int64_t r = write_some(fd, from, n);
        if (r <= 0) return r ? r : WROTE_NONE;
        from += r; n -= (size_t)r;
    }
    return 0;
}
/* Everything there is, or no more than `most`. */
static int64_t read_all(int fd, ClackVec *out, int64_t most) {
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
        int64_t r = read_some(fd, (char *)out->data + out->len, want);
        if (r < 0) return r;
        if (!r) break;
        out->len += (size_t)r;
        if (out->len - had >= 65536) room = out->len - had;
    }
    return (int64_t)(out->len - had);
}
int64_t clack_std_fd_read(int64_t h, ClackVec *b) { return read_some(fd_of(h)->fd, b->data, b->len); }
int64_t clack_std_fd_read_exact(int64_t h, ClackVec *b) {
    for (size_t at = 0; at < b->len;) {
        int64_t r = read_some(fd_of(h)->fd, (char *)b->data + at, b->len - at);
        if (r <= 0) return r ? r : EOF_EARLY;
        at += (size_t)r;
    }
    return 0;
}
int64_t clack_std_fd_read_all(int64_t h, ClackVec *out, int64_t most) { return read_all(fd_of(h)->fd, out, most); }
int64_t clack_std_fd_write(int64_t h, ClackVec *b) { return write_some(fd_of(h)->fd, (const char *)b->data, b->len); }
int64_t clack_std_fd_write_text(int64_t h, ClackString s) { return write_all(fd_of(h)->fd, s.data, s.len); }
int64_t clack_std_fd_write_all(int64_t h, ClackVec *b) { return write_all(fd_of(h)->fd, (const char *)b->data, b->len); }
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
int64_t clack_std_fd_set(int64_t h, int64_t what, int64_t a, int64_t b) {
    int r = 0, fd = fd_of(h)->fd;
    (void)b;
    if (what == 0) AGAIN(r, fchmod(fd, (mode_t)a));
    if (what == 1) AGAIN(r, ftruncate(fd, (off_t)a));
    if (what == 2) {
        int64_t s = a / 1000000000, ns = a % 1000000000;
        if (ns < 0) { ns += 1000000000; --s; }
        struct timespec t[2] = {{0, UTIME_OMIT}, {(time_t)s, (long)ns}};
        r = futimens(fd, t);
    }
    if (what == 3) AGAIN(r, flock(fd, a == 0 ? LOCK_EX : a == 1 ? LOCK_SH : LOCK_UN));
    return r < 0 ? FAIL : 0;
}

/* ---- a buffer before a file ---- */
typedef struct { atomic_long users; int64_t h; size_t room, from, to; uint8_t *data; } Buf;
int64_t clack_std_buf_keep(int64_t b);
void clack_std_buf_drop(int64_t h);
static Buf *buf_of(int64_t b) { return (Buf *)(intptr_t)b; }
/* Whoever reads the standard input shares one buffer: what one of them has read ahead is there for the next. */
static _Atomic(Buf *) input;
static int64_t buf_make(int64_t h, int64_t room);
int64_t clack_std_buf_new(int64_t h, int64_t room, bool writes) {
    (void)writes;
    if (fd_of(h)->fd) return buf_make(h, room);
    Buf *b = atomic_load(&input);
    if (!b) {
        Buf *mine = buf_of(buf_make(h, room));
        if (atomic_compare_exchange_strong(&input, &b, mine)) b = mine; else clack_std_buf_drop((int64_t)(intptr_t)mine);
    }
    return clack_std_buf_keep((int64_t)(intptr_t)b);
}
static int64_t buf_make(int64_t h, int64_t room) {
    Buf *b = clack_calloc(1, sizeof *b);
    atomic_init(&b->users, 1);
    b->h = clack_std_fd_keep(h); b->room = room > 0 ? (size_t)room : 8192; b->data = clack_alloc(b->room);
    return (int64_t)(intptr_t)b;
}
int64_t clack_std_buf_keep(int64_t b) { if (b) atomic_fetch_add_explicit(&buf_of(b)->users, 1, memory_order_relaxed); return b; }
void clack_std_buf_drop(int64_t h) {
    if (!h || atomic_fetch_sub_explicit(&buf_of(h)->users, 1, memory_order_acq_rel) != 1) return;
    clack_std_fd_drop(buf_of(h)->h);
    clack_free(buf_of(h)->data); clack_free(buf_of(h));
}
static int64_t more(Buf *b) {  /* 0 at the end */
    if (b->from < b->to) return 1;
    int64_t r = read_some(fd_of(b->h)->fd, b->data, b->room);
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
    int64_t r = read_all(fd_of(b->h)->fd, out, -1);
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
    int64_t r = read_all(fd, out, -1);
    close(fd);
    return r;
}
static int64_t whole_file(ClackString p, const char *from, size_t n) {
    PATH(at, p);
    int fd; AGAIN(fd, open(at, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666));
    DONE(at);
    if (fd < 0) return FAIL;
    int64_t r = write_all(fd, from, n);
    close(fd);
    return r;
}
int64_t clack_std_fs_write(ClackString p, ClackVec *b) { return whole_file(p, (const char *)b->data, b->len); }
int64_t clack_std_fs_write_text(ClackString p, ClackString s) { return whole_file(p, s.data, s.len); }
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
    PATH(at, p);
    size_t n = strlen(at);
    while (all && n > 1 && at[n - 1] == '/') at[--n] = 0;
    int64_t r = all ? make_all(at, (mode_t)mode) : mkdir(at, (mode_t)mode) < 0 ? FAIL : 0;
    DONE(at);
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
            char *b_ = clack_alloc(room);
            for (int64_t n; r >= 0 && (n = read_some(in, b_, room)) != 0;) {
                int64_t w = n < 0 ? n : write_all(out, b_, (size_t)n);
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
    char room[256], *name;
    ClackString out = none();
    *ok = false;
    if (has_nul(k)) return out;
    name = path(k, room, sizeof room);
    pthread_rwlock_rdlock(&env_lock);
    const char *v = getenv(name);
    if (v) { *ok = true; out = clack_str_from_cstr(v); }
    pthread_rwlock_unlock(&env_lock);
    if (name != room) clack_free(name);
    return out;
}
void clack_std_env_put(ClackString k, ClackString v, bool there) {
    if (!k.len || has_nul(k) || has_nul(v) || memchr(k.data, '=', k.len)) clack_panic("failed to set or remove an environment variable: Invalid argument", "std/env", 0);
    char a[256], b[1024], *name = path(k, a, sizeof a), *value = path(v, b, sizeof b);
    pthread_rwlock_wrlock(&env_lock);
    if (there) setenv(name, value, 1); else unsetenv(name);
    pthread_rwlock_unlock(&env_lock);
    if (name != a) clack_free(name);
    if (value != b) clack_free(value);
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

/* ---- processes ---- */
int64_t clack_std_proc_id(int64_t what) { return what == 2 ? errno : what ? getppid() : getpid(); }
void clack_std_proc_exit(int32_t code) { clack_io_flush(); exit(code); }
void clack_std_proc_abort(void) { abort(); }
typedef struct { atomic_long users; pid_t pid; bool done; int raw; } Proc;
static Proc *proc_of(int64_t h) { return (Proc *)(intptr_t)h; }
int64_t clack_std_proc_keep(int64_t h) { if (h) atomic_fetch_add_explicit(&proc_of(h)->users, 1, memory_order_relaxed); return h; }
void clack_std_proc_drop(int64_t h) { if (h && atomic_fetch_sub_explicit(&proc_of(h)->users, 1, memory_order_acq_rel) == 1) clack_free(proc_of(h)); }
int64_t clack_std_proc_pid(int64_t h) { return proc_of(h)->pid; }
int64_t clack_std_proc_wait(int64_t h, bool block, int64_t *raw) {
    Proc *p = proc_of(h);
    if (!p->done) {
        pid_t r; AGAIN(r, waitpid(p->pid, &p->raw, block ? 0 : WNOHANG));
        if (r < 0) return FAIL;
        if (!r) return 0;
        p->done = true;
    }
    *raw = p->raw;
    return 1;
}
int64_t clack_std_proc_kill(int64_t h) { Proc *p = proc_of(h); return p->done || !kill(p->pid, SIGKILL) ? 0 : FAIL; }

/* What the new process needs is made before the fork: after it, only calls that are safe there. */
typedef struct { char *program, *dir, **argv, **envp; int io[3]; int64_t group; } Plan;
static char *copied(ClackString s) { char *c = clack_alloc(s.len + 1); if (s.len) memcpy(c, s.data, s.len); c[s.len] = 0; return c; }
static ClackString at_text(ClackVec *v, size_t i) { return ((ClackString *)v->data)[i]; }
static bool plan(Plan *p, ClackString program, ClackVec *args, ClackVec *envs, ClackVec *how, ClackString dir) {
    int64_t *h = (int64_t *)(void *)how->data;
    bool bad = has_nul(program) || has_nul(dir);
    for (size_t i = 0; i < args->len; ++i) bad |= has_nul(at_text(args, i));
    for (size_t i = 0; i < envs->len; ++i) bad |= has_nul(at_text(envs, i));
    if (bad) return false;
    p->program = copied(program); p->dir = dir.len ? copied(dir) : NULL; p->group = h[6];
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
/* Never comes back when it goes well. */
static void become(Plan *p) {
    for (int i = 0; i < 3; ++i) if (p->io[i] >= 0 && p->io[i] < 3 && p->io[i] != i) { p->io[i] = fcntl(p->io[i], F_DUPFD_CLOEXEC, 3); if (p->io[i] < 0) return; }
    for (int i = 0; i < 3; ++i) {
        if (p->io[i] == i) { if (fcntl(i, F_SETFD, 0) < 0) return; }
        else if (p->io[i] >= 0) { int r; AGAIN(r, dup2(p->io[i], i)); if (r < 0) return; }
    }
    if (p->group >= 0 && setpgid(0, (pid_t)p->group) < 0) return;
    if (p->dir && chdir(p->dir) < 0) return;
    sigset_t open; sigemptyset(&open); pthread_sigmask(SIG_SETMASK, &open, NULL);
    signal(SIGPIPE, SIG_DFL);
    if (p->envp) environ = p->envp;
    execvp(p->program, p->argv);
}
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
int64_t clack_std_proc_spawn(ClackString program, ClackVec *args, ClackVec *envs, ClackVec *how, ClackString dir, ClackVec *out) {
    Plan p; int ours[3] = {-1, -1, -1}, theirs[3] = {-1, -1, -1}, said[2] = {-1, -1};
    if (!plan(&p, program, args, envs, how, dir)) return HAS_NUL;
    clack_io_flush();
    int64_t r = ways(&p, (int64_t *)(void *)how->data, ours, theirs);
    if (!r && make_pipe(said) < 0) r = FAIL;
    pid_t pid = -1;
    if (!r) {
        pthread_rwlock_rdlock(&env_lock);
        pid = fork();
        if (!pid) {
            become(&p);
            int e = errno;
            (void)!write(said[1], &e, sizeof e);
            _exit(127);
        }
        if (pid < 0) r = FAIL;
        pthread_rwlock_unlock(&env_lock);
    }
    if (said[1] >= 0) close(said[1]);
    if (!r) {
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
int64_t clack_std_proc_exec(ClackString program, ClackVec *args, ClackVec *envs, ClackVec *how, ClackString dir) {
    Plan p; int ours[3], theirs[3];
    if (!plan(&p, program, args, envs, how, dir)) return HAS_NUL;
    clack_io_flush();
    int64_t r = ways(&p, (int64_t *)(void *)how->data, ours, theirs);
    if (!r) { become(&p); r = FAIL; }
    return r;
}
/* Reads both to their ends at the same time, so that neither fills up while the other is waited for. */
int64_t clack_std_proc_both(int64_t a, ClackVec *x, int64_t b, ClackVec *y) {
    x->elem_size = y->elem_size = 1;
    if (!a || !b) return a ? read_all(fd_of(a)->fd, x, -1) : b ? read_all(fd_of(b)->fd, y, -1) : 0;
    struct pollfd p[2] = {{fd_of(a)->fd, POLLIN, 0}, {fd_of(b)->fd, POLLIN, 0}};
    ClackVec *to[2] = {x, y};
    while (p[0].fd >= 0 || p[1].fd >= 0) {
        int n; AGAIN(n, poll(p, 2, -1));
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
static int connect_within(int s, const struct sockaddr *to, socklen_t n, int64_t ms) {
    if (!ms) {
        if (!connect(s, to, n)) return 0;
        if (errno != EINTR) return -1;
    } else {
        fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
        if (connect(s, to, n) < 0 && errno != EINPROGRESS) return -1;
    }
    struct pollfd p = {s, POLLOUT, 0}; int r, e = 0; socklen_t size = sizeof e;
    AGAIN(r, poll(&p, 1, ms ? (int)ms : -1));
    if (r < 0) return -1;
    if (!r) { errno = ETIMEDOUT; return -1; }
    getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &size);
    if (ms) fcntl(s, F_SETFL, fcntl(s, F_GETFL) & ~O_NONBLOCK);
    if (e) { errno = e; return -1; }
    return 0;
}
/* what: 0 connect to host:port, 1 listen there, 2 connect to a path, 3 listen there */
int64_t clack_std_sock_open(ClackString at, int64_t port, int64_t what, int64_t ms) {
    (void)port;
    if (has_nul(at)) return what > 1 ? HAS_NUL : BAD_ADDRESS;
    if (what > 1) {
        struct sockaddr_un a = {.sun_family = AF_UNIX};
        if (at.len >= sizeof a.sun_path) return -(int64_t)ENAMETOOLONG;
        if (at.len) memcpy(a.sun_path, at.data, at.len);
        int s = new_socket(AF_UNIX);
        if (s < 0) return FAIL;
        int r = what == 2 ? connect_within(s, (struct sockaddr *)&a, sizeof a, 0) : bind(s, (struct sockaddr *)&a, sizeof a) < 0 ? -1 : listen(s, 128);
        if (r < 0) { int64_t e = FAIL; close(s); return e; }
        return clack_std_fd_wrap(s);
    }
    size_t colon = at.len;
    while (colon && at.data[colon - 1] != ':') --colon;
    if (!colon || at.len - colon > 5 || at.len == colon) return BAD_ADDRESS;
    char number[8], host[512]; size_t n = colon - 1;
    memcpy(number, at.data + colon, at.len - colon); number[at.len - colon] = 0;
    const char *from = at.data;
    if (n > 1 && *from == '[' && from[n - 1] == ']') { ++from; n -= 2; }
    if (n >= sizeof host) return BAD_ADDRESS;
    memcpy(host, from, n); host[n] = 0;
    struct addrinfo want = {.ai_socktype = SOCK_STREAM}, *all = NULL;
    if (getaddrinfo(host, number, &want, &all)) return NO_HOST;
    int64_t r = -(int64_t)ECONNREFUSED;
    for (struct addrinfo *a = all; a; a = a->ai_next) {
        int s = new_socket(a->ai_family), on = 1;
        if (s < 0) { r = FAIL; continue; }
        if (what == 1) setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
        if (!(what ? bind(s, a->ai_addr, a->ai_addrlen) < 0 || listen(s, 128) < 0 : connect_within(s, a->ai_addr, a->ai_addrlen, ms) < 0)) { r = clack_std_fd_wrap(s); break; }
        r = FAIL; close(s);
    }
    freeaddrinfo(all);
    return r;
}
static ClackString shown(const struct sockaddr_storage *a) {
    char host[INET6_ADDRSTRLEN] = "", b[INET6_ADDRSTRLEN + 16]; int port = 0;
    if (a->ss_family == AF_INET) { const struct sockaddr_in *v = (const void *)a; inet_ntop(AF_INET, &v->sin_addr, host, sizeof host); port = ntohs(v->sin_port); }
    else if (a->ss_family == AF_INET6) { const struct sockaddr_in6 *v = (const void *)a; inet_ntop(AF_INET6, &v->sin6_addr, host, sizeof host); port = ntohs(v->sin6_port); }
    else return none();
    snprintf(b, sizeof b, "%s:%d", host, port);
    return clack_str_from_cstr(b);
}
int64_t clack_std_sock_accept(int64_t h, ClackString *from) {
    struct sockaddr_storage a; socklen_t n = sizeof a; int s;
    AGAIN(s, accept(fd_of(h)->fd, (struct sockaddr *)&a, &n));
    if (s < 0) return FAIL;
    fcntl(s, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    int on = 1; setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
#ifdef __APPLE__
    fcntl(s, F_SETFL, fcntl(s, F_GETFL) & ~O_NONBLOCK);  /* here it takes that over from the listener; Rust sees the same, and says so */
#endif
    clack_str_drop(from); *from = n > sizeof(sa_family_t) ? shown(&a) : none();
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
ClackString clack_std_sock_name(int64_t h, bool peer, int64_t *e) {
    struct sockaddr_storage a; socklen_t n = sizeof a;
    *e = (peer ? getpeername(fd_of(h)->fd, (struct sockaddr *)&a, &n) : getsockname(fd_of(h)->fd, (struct sockaddr *)&a, &n)) < 0 ? FAIL : 0;
    return *e ? none() : shown(&a);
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
typedef struct { bool shared; union { pthread_mutex_t one; pthread_rwlock_t many; }; } Lock;
static Lock *lock_of(int64_t m) { return (Lock *)(intptr_t)m; }
int64_t clack_std_lock_new(bool shared) {
    Lock *l = clack_calloc(1, sizeof *l);
    l->shared = shared;
    must(shared ? pthread_rwlock_init(&l->many, NULL) : pthread_mutex_init(&l->one, NULL), "cannot make a lock");
    return (int64_t)(intptr_t)l;
}
bool clack_std_lock_take(int64_t m, int64_t alone, bool wait) {
    Lock *l = lock_of(m);
    int r = !l->shared ? (wait ? pthread_mutex_lock(&l->one) : pthread_mutex_trylock(&l->one))
          : alone ? (wait ? pthread_rwlock_wrlock(&l->many) : pthread_rwlock_trywrlock(&l->many))
          : (wait ? pthread_rwlock_rdlock(&l->many) : pthread_rwlock_tryrdlock(&l->many));
    if (!wait && (r == EBUSY || r == EDEADLK)) return false;
    must(r, "cannot take a lock");
    return true;
}
void clack_std_lock_give(int64_t m) { Lock *l = lock_of(m); must(l->shared ? pthread_rwlock_unlock(&l->many) : pthread_mutex_unlock(&l->one), "cannot give a lock back"); }
void clack_std_lock_drop(int64_t m) {
    Lock *l = lock_of(m);
    if (l->shared) pthread_rwlock_destroy(&l->many); else pthread_mutex_destroy(&l->one);
    clack_free(l);
}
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
    pthread_mutex_t *l = &lock_of(m)->one; int r;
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
    if (r == ETIMEDOUT) return false;
    must(r, "cannot wait for a condition");
    return true;
}
#endif /* !_WIN32 */
