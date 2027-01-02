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
/* A list is lent as a pointer. By value it is the same only where the machine passes it as one (arm64, Windows), not on Linux on x86-64. */
size_t clack_std_pure_utf8_to(ClackVec *b) { return valid_to((const uint8_t *)b->data, b->len); }
/* How many bytes at `at` are not text; 0 where the list ends within a character. */
int64_t clack_std_pure_utf8_more(ClackVec *b, size_t at) {
    const uint8_t *s = (const uint8_t *)b->data; size_t bad = 0;
    if (at >= b->len || one_char(s + at, b->len - at, &bad)) return 0;
    return s[at] >= 0xC2 && s[at] <= 0xF4 && at + bad == b->len ? 0 : (int64_t)bad;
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

/* ---- paths, as Rust takes them apart: `/`, no `.` inside, no empty part; on Windows `\` too, and what a path begins with there ---- */
enum { LEAD, ROOT, HERE, UP, NAME };  /* in the order in which they sort */
typedef struct { const char *at; size_t len; int kind; size_t from, end; } Part;  /* from, end: where it is in the path */
#ifdef _WIN32
#define SEP "\\"
static bool is_sep(char c) { return c == '/' || c == '\\'; }
static size_t name_to(ClackString p, size_t i, bool verbatim) { while (i < p.len && (verbatim ? p.data[i] != '\\' : !is_sep(p.data[i]))) ++i; return i; }
static bool is_letter(char c) { return (c | 32) >= 'a' && (c | 32) <= 'z'; }
/* How long the prefix is: `C:`, `\\server\share`, `\\.\COM1`, `\\?\C:`, `\\?\UNC\server\share`, `\\?\name`. drive: it is one of the first kind. */
static size_t lead_of(ClackString p, bool *verbatim, bool *drive) {
    const char *s = p.data; size_t n = p.len, i, k;
    *verbatim = n >= 4 && !memcmp(s, "\\\\?\\", 4); *drive = false;
    if (*verbatim) {
        if (n >= 8 && !memcmp(s + 4, "UNC\\", 4)) { i = name_to(p, 8, true); k = i < n ? name_to(p, i + 1, true) : i; return k > i + 1 ? k : i; }
        if (n >= 6 && s[5] == ':' && is_letter(s[4]) && (n == 6 || s[6] == '\\')) return 6;
        return name_to(p, 4, true);
    }
    if (n >= 2 && is_sep(s[0]) && is_sep(s[1])) {
        if (n >= 4 && s[2] == '.' && is_sep(s[3])) return name_to(p, 4, false);
        i = name_to(p, 2, false); k = i < n ? name_to(p, i + 1, false) : i;
        return i > 2 && k > i + 1 ? k : 0;
    }
    *drive = n >= 2 && s[1] == ':' && is_letter(s[0]);
    return *drive ? 2 : 0;
}
#else
#define SEP "/"
static inline bool is_sep(char c) { return c == '/'; }
static inline size_t lead_of(ClackString p, bool *verbatim, bool *drive) { (void)p; *verbatim = *drive = false; return 0; }
#endif
/* The part that begins at or after *i, or none. */
static bool next_part(ClackString p, size_t *i, Part *out) {
    bool verbatim, drive; size_t lead = lead_of(p, &verbatim, &drive);
    if (lead && !*i) { *out = (Part){p.data, lead, LEAD, 0, lead}; *i = lead; return true; }
    if (*i == lead && lead < p.len && is_sep(p.data[lead])) { *out = (Part){SEP, 1, ROOT, lead, lead + 1}; *i = lead + 1; return true; }
    if (lead && *i == p.len && lead == p.len && !drive && !verbatim) { *out = (Part){SEP, 1, ROOT, lead, lead}; ++*i; return true; }  /* `\\server\share` is a root by itself */
    while (*i < p.len) {
        size_t from = *i;
        while (*i < p.len && !(verbatim ? p.data[*i] == '\\' : is_sep(p.data[*i]))) ++*i;
        size_t n = *i - from, end = *i;
        if (*i < p.len) ++*i;
        bool dot = n && p.data[from] == '.';
        if (!n || (n == 1 && dot && from != lead && !verbatim)) continue;
        *out = (Part){p.data + from, n, n == 1 && dot ? HERE : n == 2 && dot && p.data[from + 1] == '.' ? UP : NAME, from, end};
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
static int part_cmp(Part a, Part b) {
    if (a.kind != b.kind) return a.kind < b.kind ? -1 : 1;
#ifdef _WIN32
    if (a.kind == LEAD) {  /* the letter of a drive may be written either way, and so may the separators */
        for (size_t i = 0; i < a.len && i < b.len; ++i) {
            char x = is_sep(a.at[i]) ? '\\' : a.at[i], y = is_sep(b.at[i]) ? '\\' : b.at[i];
            if (i + 1 < a.len && i + 1 < b.len && a.at[i + 1] == ':' && b.at[i + 1] == ':') { x &= ~32; y &= ~32; }
            if (x != y) return (uint8_t)x < (uint8_t)y ? -1 : 1;
        }
        return a.len == b.len ? 0 : a.len < b.len ? -1 : 1;
    }
#endif
    int c = a.kind == NAME ? memcmp(a.at, b.at, a.len < b.len ? a.len : b.len) : 0;
    return c ? (c < 0 ? -1 : 1) : a.len == b.len ? 0 : a.len < b.len ? -1 : 1;
}
static bool same_part(Part a, Part b) { return a.len == b.len && !part_cmp(a, b); }
static bool is_name(Part a) { return a.kind == NAME; }
/* Where the text of the first n parts ends: what comes after it are only slashes and dots. */
static size_t end_of(Part *v, size_t n) { return n ? v[n - 1].end : 0; }
/* 0 nothing, 1 a root, 2 a prefix, 3 a prefix and a root */
int64_t clack_std_pure_path_root(ClackString p) {
    size_t i = 0; Part x; int64_t is = 0;
    while (next_part(p, &i, &x) && x.kind <= ROOT) is |= x.kind == LEAD ? 2 : 1;
#ifdef _WIN32
    bool verbatim, drive; if (lead_of(p, &verbatim, &drive) && !drive) is |= 1;
#endif
    return is;
}
#ifdef _WIN32
/* After `\\?\` the system takes a path as it is: `.` and `..` are worked out here. */
static ClackString join_verbatim(ClackString a, ClackString b) {
    Part *v, x; size_t n = parts_of(a, &v), i = 0, room = b.len + 1;
    v = clack_realloc(v, (n + room) * sizeof *v);
    while (next_part(b, &i, &x)) {
        if (x.kind == ROOT) { n = 1; v[n++] = x; }
        else if (x.kind == UP) { if (n && v[n - 1].kind == NAME) --n; }
        else if (x.kind != HERE) v[n++] = x;
    }
    ClackString out = clack_str_new(); bool sep = false;
    for (size_t k = 0; k < n; ++k) {
        if (sep && v[k].kind != ROOT) clack_str_push_char(&out, '\\');
        clack_str_push_len(&out, v[k].at, v[k].len);
        sep = v[k].kind != ROOT;
    }
    clack_free(v);
    return out;
}
#endif
ClackString clack_std_pure_path_join(ClackString a, ClackString b) {
    bool verbatim, drive;
#ifdef _WIN32
    if (lead_of(b, &verbatim, &drive)) return text(b.data, b.len);
    size_t lead = lead_of(a, &verbatim, &drive);
    if (verbatim && b.len) return join_verbatim(a, b);
    if (b.len && is_sep(b.data[0])) a.len = lead;  /* `\\windows` stays on the same drive */
    bool sep = a.len && !is_sep(a.data[a.len - 1]) && !(drive && lead == a.len) && !(b.len && is_sep(b.data[0]));
#else
    (void)verbatim; (void)drive;
    if (b.len && b.data[0] == '/') return text(b.data, b.len);
    bool sep = a.len && a.data[a.len - 1] != '/';
#endif
    ClackString out = clack_str_with_cap(a.len + b.len + 1);
    clack_str_push_len(&out, a.data, a.len);
    if (sep) clack_str_push_char(&out, *SEP);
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
        if (n && v[n - 1].kind > ROOT) { *ok = true; out = text(p.data, end_of(v, n - 1)); }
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
    /* Paths that are sorted mostly begin alike: what comes before the last `/` they share is passed over, as in Rust. */
    bool verbatim, drive; size_t less = a.len < b.len ? a.len : b.len, same = 0;
    if (lead_of(a, &verbatim, &drive) || lead_of(b, &verbatim, &drive)) less = 0;
    for (uint64_t u, v; same + 8 <= less; same += 8) { memcpy(&u, a.data + same, 8); memcpy(&v, b.data + same, 8); if (u != v) break; }
    while (same < less && a.data[same] == b.data[same]) same++;
    if (same == a.len && same == b.len) return 0;
    while (same && !is_sep(a.data[same - 1])) same--;
    i = j = same;
    for (;;) {
        bool p = next_part(a, &i, &x), q = next_part(b, &j, &y);
        if (!p || !q) return p ? 1 : q ? -1 : 0;
        int c = part_cmp(x, y);
        if (c) return c;
    }
}
uint64_t clack_std_pure_path_hash(ClackString a) {
    uint64_t h = 0; size_t i = 0; Part x;
    while (next_part(a, &i, &x)) if (x.kind != LEAD) h = (h ^ clack_hash_bytes(x.at, x.len)) * UINT64_C(0x9e3779b97f4a7c15) + 1;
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
    size_t from = x.from;
    Part *v; size_t n = parts_of(p, &v), end = end_of(v, n);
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
    for (size_t i = 0; what && i < name.len; ++i) if (is_sep(name.data[i])) clack_panic("extension cannot contain path separators", "std::path", 0);
    Part *v; size_t n = parts_of(p, &v);
    bool named = n && is_name(v[n - 1]);
    ClackString out;
    if (!what) {
        ClackString up = {p.data, named ? end_of(v, n - 1) : p.len, 0};
        out = clack_std_pure_path_join(up, name);
    } else if (!named) out = text(p.data, p.len);
    else {
        size_t end = v[n - 1].from + last_dot(v[n - 1]);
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
    while (n && v[n - 1].kind > ROOT) push_text(&out, text(p.data, end_of(v, --n)));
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
/* A load releases nothing and a store acquires nothing: then it is the part that there is. */
static inline __attribute__((always_inline)) int64_t atom_with(_Atomic int64_t *at, int64_t what, int64_t x, int64_t bits, memory_order o, memory_order loads, memory_order stores) {
    switch (what) {
    case 0: return atomic_load_explicit(at, loads);
    case 1: atomic_store_explicit(at, x, stores); return 0;
    case 2: return atomic_exchange_explicit(at, x, o);
    case 3: if (bits == 64) return atomic_fetch_add_explicit(at, x, o); break;
    case 4: if (bits == 64) return atomic_fetch_sub_explicit(at, x, o); break;
    case 5: return atomic_fetch_and_explicit(at, x, o);
    case 6: return atomic_fetch_or_explicit(at, x, o);
    case 7: return atomic_fetch_xor_explicit(at, x, o);
    }
    int64_t was = atomic_load_explicit(at, memory_order_relaxed), to;  /* what counts is the exchange that succeeds */
    do {
        to = what == 3 ? cut_to((int64_t)((uint64_t)was + (uint64_t)x), bits) : what == 4 ? cut_to((int64_t)((uint64_t)was - (uint64_t)x), bits)
           : what == 8 ? (was > x ? was : x) : what == 9 ? (was < x ? was : x)
           : what == 10 ? ((uint64_t)was > (uint64_t)x ? was : x) : ((uint64_t)was < (uint64_t)x ? was : x);
    } while (!atomic_compare_exchange_weak_explicit(at, &was, to, o, memory_order_relaxed));
    return was;
}
/* `how`: the number of bits, for the strictest order. Or 65536, the place of the order in AtomicOrdering times 256, and the lowest byte of
 * the number of bits: `(o as i64) << 8 | 65600` for 64 of them. */
int64_t clack_std_atom_do(int64_t a, int64_t what, int64_t x, int64_t how) {
    _Atomic int64_t *at = atom_of(a);
    if (CLACK_LIKELY(how < 65536)) return atom_with(at, what, x, how, memory_order_seq_cst, memory_order_seq_cst, memory_order_seq_cst);
    int64_t bits = (int8_t)(how & 255);
    switch (how >> 8 & 255) {
    case 0: return atom_with(at, what, x, bits, memory_order_relaxed, memory_order_relaxed, memory_order_relaxed);
    case 1: case 2: case 3: return atom_with(at, what, x, bits, memory_order_acq_rel, memory_order_acquire, memory_order_release);  /* never less than what is asked for */
    default: return atom_with(at, what, x, bits, memory_order_seq_cst, memory_order_seq_cst, memory_order_seq_cst);
    }
}
int64_t clack_std_atom_swap_if(int64_t a, int64_t x, int64_t y, bool *ok) { *ok = atomic_compare_exchange_strong(atom_of(a), &x, y); return x; }
void clack_std_atom_fence(void) { atomic_thread_fence(memory_order_seq_cst); }

#ifdef _WIN32
#define CLACK_WIN_POSIX
#include "clack_win.h"
#else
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
#include <sys/clonefile.h>
#elif defined(__linux__)
#include <sys/ioctl.h>
#endif
extern char **environ;
#endif

#define FAIL (-(int64_t)errno)
static bool has_nul(ClackString s) { return s.len && memchr(s.data, 0, s.len); }
#ifndef _WIN32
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

#endif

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
#ifdef _WIN32
    LARGE_INTEGER size, zero = {0}, now;
    if (!win_is_socket(fd) && GetFileType(win_handle(fd)) == FILE_TYPE_DISK && GetFileSizeEx(win_handle(fd), &size) &&
        SetFilePointerEx(win_handle(fd), zero, &now, FILE_CURRENT) && now.QuadPart < size.QuadPart) room = (size_t)(size.QuadPart - now.QuadPart) + 1;
#else
    struct stat st;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0) {
        off_t at = lseek(fd, 0, SEEK_CUR);
        if (at >= 0 && at < st.st_size) room = (size_t)(st.st_size - at) + 1;
    }
#endif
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
#ifdef _WIN32
#define PWRITE(fd, b, n, at) win_at(fd, b, n, (int64_t)(at), true)
#define PREAD(fd, b, n, at) win_at(fd, b, n, (int64_t)(at), false)
#else
#define PWRITE(fd, b, n, at) pwrite(fd, b, n, (off_t)(at))
#define PREAD(fd, b, n, at) pread(fd, b, n, (off_t)(at))
#endif
/* what: 0 read some, 1 read exactly, 2 write all */
int64_t clack_std_fd_at(int64_t h, ClackVec *b, uint64_t at, int64_t what) {
    for (size_t done = 0;;) {
        if (done == b->len && what) return 0;
        ssize_t r;
        AGAIN(r, what == 2 ? PWRITE(fd_of(h)->fd, (char *)b->data + done, b->len - done, at + done) : PREAD(fd_of(h)->fd, (char *)b->data + done, b->len - done, at + done));
        if (r < 0) return FAIL;
        if (!what) return r;
        if (!r) return what == 2 ? WROTE_NONE : EOF_EARLY;
        done += (size_t)r;
    }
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
#ifdef _WIN32
#include "clack_win_std.h"
#else
static int64_t opened(int fd) { return fd < 0 ? FAIL : clack_std_fd_wrap(fd); }
int64_t clack_std_fd_dup(int64_t h) { return opened(fcntl(fd_of(h)->fd, F_DUPFD_CLOEXEC, 3)); }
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
    if (what == 3) AGAIN(r, flock(fd, (a == 0 ? LOCK_EX : a == 1 ? LOCK_SH : LOCK_UN) | (b ? LOCK_NB : 0)));
    return r < 0 ? FAIL : 0;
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
/* A copy shares its blocks with the original until one of them changes, where the file system can do that (APFS; Btrfs, XFS). */
int64_t clack_std_fs_copy(ClackString a, ClackString b) {
    if (has_nul(b)) return HAS_NUL;
    PATH(x, a); PATH(y, b);
    struct stat st; int64_t r = 0; int in, out = -1;
    AGAIN(in, open(x, O_RDONLY | O_CLOEXEC));
    if (in < 0 || fstat(in, &st) < 0) r = FAIL;
    else if (!S_ISREG(st.st_mode)) r = -(int64_t)EINVAL;
#ifdef __APPLE__
    else if (!fclonefileat(in, AT_FDCWD, y, 0)) r = st.st_size;  /* only a new file; any failure leaves the copy below */
#endif
    else {
        AGAIN(out, open(y, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, st.st_mode & 07777));
        if (out < 0) r = FAIL;
        else {
            static const size_t room = 1 << 17;
            struct stat to;
            if (!fstat(out, &to) && S_ISREG(to.st_mode)) fchmod(out, st.st_mode & 07777);
            bool shared = false;
#ifdef __linux__
            shared = st.st_size > 0 && !ioctl(out, _IOW(0x94, 9, int), in);  /* FICLONE */
            if (shared) r = st.st_size;
#endif
            char *b_ = clack_alloc(room); Fd to_ = {.fd = out};
            for (int64_t n; !shared && r >= 0 && (n = read_some(in, b_, room)) != 0;) {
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

#endif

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
#ifdef _WIN32
    if (win_is_socket(fd) && win_waits(fd) && !clack_wait_fd(fd, true, -1)) { errno = EINTR; return FAIL; }
#else
    struct stat st; bool full = !fstat(fd, &st) && (S_ISSOCK(st.st_mode) || S_ISFIFO(st.st_mode)); int flags = full ? fcntl(fd, F_GETFL) : 0;
    if (full && flags >= 0 && !(flags & O_NONBLOCK)) {
        if (!clack_wait_fd(fd, true, -1)) { errno = EINTR; return FAIL; }
        size_t room = PIPE_BUF;
#ifdef __APPLE__
        if (S_ISSOCK(st.st_mode)) { int low = 0; socklen_t size = sizeof low; room = !getsockopt(fd, SOL_SOCKET, SO_SNDLOWAT, &low, &size) && low > 0 ? (size_t)low : 1; }
#endif
        if (n > room) n = room;
    }
#endif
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
#ifdef _WIN32
#define make_pipe(v) win_pair(v)
#else
static int make_pipe(int v[2]);
#endif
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
#ifdef _WIN32
    int64_t r = -(int64_t)l->r;  /* a number of the system like any other */
#else
    int64_t r = l->r == EAI_SYSTEM ? -(int64_t)l->e : l->r ? NO_HOST + (int64_t)l->r : 0;
#endif
    for (struct addrinfo *a = r ? NULL : l->all; a; a = a->ai_next) {
        struct sockaddr_storage to = {0}; int64_t v[6];
        if (a->ai_family != AF_INET && a->ai_family != AF_INET6) continue;
        memcpy(&to, a->ai_addr, a->ai_addrlen); numbers_of(&to, v); put_numbers(out, v);
    }
    look_done(l);
    return r;
}
#ifdef _WIN32
ClackString clack_std_pure_net_why(int64_t code) { return win_why((DWORD)-code); }
#else
ClackString clack_std_pure_net_why(int64_t code) { return clack_str_from_cstr(gai_strerror((int)(code - NO_HOST))); }
#endif
/* what: 0 connect, 1 listen */
int64_t clack_std_sock_open(ClackVec *to, int64_t what, int64_t ms) {
    struct sockaddr_storage a; socklen_t n = address_of((const int64_t *)(const void *)to->data, &a);
    int s = new_socket(a.ss_family), on = 1;
    if (s < 0) return FAIL;
#ifndef _WIN32  /* there it would let another program take the port over */
    if (what) setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
#endif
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
    if ((size_t)n <= sizeof a.ss_family) a.ss_family = AF_UNIX;
    numbers_of(&a, v); put_numbers(from, v);
    return clack_std_fd_wrap(s);
}
int64_t clack_std_sock_pair(int64_t *other) {
    int v[2];
#ifdef _WIN32
    if (win_pair(v)) return FAIL;
#else
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, v) < 0) return FAIL;
    for (int i = 0; i < 2; ++i) {
        fcntl(v[i], F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
        int on = 1; setsockopt(v[i], SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    }
#endif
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
    size_t most = (size_t)n > offsetof(struct sockaddr_un, sun_path) ? (size_t)n - offsetof(struct sockaddr_un, sun_path) : 0;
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
#elif defined(_WIN32)
    (void)fd; return -(int64_t)WSAEOPNOTSUPP;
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
#ifdef _WIN32
    DWORD t = v > UINT32_MAX - 1 ? INFINITE : (DWORD)v;
#else
    struct timeval t = {(time_t)(v / 1000), (suseconds_t)(v % 1000 * 1000)};
#endif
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
/* `static TURN: Mutex<()>` has nothing in it: it keeps apart what is outside of the program, such as a file. Tests run side by side, each in a
 * process of its own, so while one has such a lock (`id` is not 0) no other gets it: it has the byte of that number in the file
 * `clack_test_locks`, which the system frees when the process ends. n: how many here read. */
typedef struct { int64_t id; int n; } Outside;
static void outside_take(Outside *o, bool alone);
static void outside_give(Outside *o);
static bool outside_try(Outside *o, bool alone);
typedef struct { bool shared, alone, late; atomic_bool bad; Outside out; union { pthread_mutex_t one; pthread_rwlock_t many; }; } Lock;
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
    if (l->out.id) {
        if (wait) outside_take(&l->out, !l->shared || alone);
        else if (!outside_try(&l->out, !l->shared || alone)) { must(l->shared ? pthread_rwlock_unlock(&l->many) : pthread_mutex_unlock(&l->one), "cannot give a lock back"); return false; }
    }
    if (!l->shared || alone) { l->alone = true; l->late = clack_panicking != 0; }
    held(m, clack_std_lock_give, true);
    return true;
}
void clack_std_lock_give(int64_t m) {
    Lock *l = lock_of(m); held(m, NULL, false);
    if (l->alone) { if (clack_panicking && !l->late) atomic_store(&l->bad, true); l->alone = false; }
    if (l->out.id) outside_give(&l->out);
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
typedef struct { pthread_mutex_t lock; pthread_cond_t ready; int64_t n; Outside out; } Gate;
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
    if (got && g->out.id) {
        if (wait) outside_take(&g->out, alone);
        else if (!outside_try(&g->out, alone)) { pthread_mutex_lock(&g->lock); g->n = g->n < 0 ? 0 : g->n - 1; pthread_cond_broadcast(&g->ready); pthread_mutex_unlock(&g->lock); got = false; }
    }
    if (got) held(h, clack_std_gate_give, true);
    return got;
}
void clack_std_gate_give(int64_t h) {
    if (!h) return;
    Gate *g = gate_of(h);
    held(h, NULL, false);
    if (g->out.id) outside_give(&g->out);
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
void clack_std_lock_outside(int64_t m, int64_t id) { lock_of(m)->out.id = id; }
void clack_std_gate_outside(int64_t h, int64_t id) { gate_of(h)->out.id = id; }
static pthread_mutex_t outsides = PTHREAD_MUTEX_INITIALIZER;
enum { LET_GO, TO_READ, TO_CHANGE };
static bool outside_set(const Outside *o, int kind) {
#if !defined(__wasm__) && !defined(_WIN32)  /* there a test has no such file */
    struct flock f = {.l_type = kind == LET_GO ? F_UNLCK : kind == TO_READ ? F_RDLCK : F_WRLCK, .l_whence = SEEK_SET, .l_start = (off_t)o->id, .l_len = 1}; int r;
    AGAIN(r, fcntl(clack_test_locks, F_SETLK, &f));
    return r >= 0 || (errno != EACCES && errno != EAGAIN);  /* the test has closed the file: then it is alone with its lock */
#else
    (void)o; (void)kind; return true;
#endif
}
static bool outside_try(Outside *o, bool alone) {
    if (clack_test_locks < 0) return true;
    pthread_mutex_lock(&outsides);
    bool got = o->n > 0 || outside_set(o, alone ? TO_CHANGE : TO_READ);
    if (got) ++o->n;
    pthread_mutex_unlock(&outsides);
    return got;
}
/* The system could wait by itself, but it takes two threads of a process for one, and then sees a deadlock where there is none. */
static void outside_take(Outside *o, bool alone) {
    for (long ns = 100000; !outside_try(o, alone); ns = ns < 4000000 ? ns * 2 : ns) {
        if (clack_test_waits) ++*clack_test_waits;
        nanosleep(&(struct timespec){0, ns}, NULL);
    }
}
static void outside_give(Outside *o) {
    if (clack_test_locks < 0) return;
    pthread_mutex_lock(&outsides);
    if (o->n > 0 && !--o->n) outside_set(o, LET_GO);
    pthread_mutex_unlock(&outsides);
}
/* False when the time was over; below zero there is no end to it. */
bool clack_std_cond_wait(int64_t c, int64_t m, int64_t ns) {
    Lock *lk = lock_of(m); pthread_mutex_t *l = &lk->one; bool late = lk->late; lk->alone = false; int r;
    if (lk->out.id) outside_give(&lk->out);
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
    if (lk->out.id) outside_take(&lk->out, true);
    lk->alone = true; lk->late = late;
#ifdef _WIN32
    if (r == LATE_THREADS) return false;
#else
    if (r == ETIMEDOUT) return false;
#endif
    must(r, "cannot wait for a condition");
    return true;
}

/* ---- characters: what clack_methods.cl needs ---- */
/* What `char` says of characters above ASCII, as in Rust 1.97 (Unicode (17, 0, 0)). Made by tests/trust/std_rust/gen_unicode.rs. */
/* 759 ranges */
static const uint32_t uni_alphabetic_at[] = {
    0,1517586,1849378,2805812,3119172,3663956,4286564,4673652,5064836,5161108,5327012,5410996,
    5605572,5761236,5908708,6052084,6148356,6375700,6496548,6703412,6936900,7086420,7274852,7676276,
    7866756,8520084,9597349,9828789,10465733,12165590,12511718,13347318,14055942,14793238,15186470,16433720,
    16656968,17039960,17381992,19354233,23822987,24033947,25475756,40764094,87524049,88486625,88998641,89524993,
    89733905,131298084,131732276,133688134,134243158,135588711,136229751,137141128,138064793,138529705,139056057,139572169,
    140284889,141906922,142349306,143236106,143584282,143979562,144286778,144462922,144602202,145110122,146125947,147346572,
    147768476,148360364,149243068,149562572,149873884,153756911,189988102,192152856,192920872,227122491,233100621,245749086,
    246021486,246984063,251198864,251954593,254774708,256257479,259081688,259155432,259196408,259282440,355927580,
};
static const uint8_t uni_alphabetic[] = {
    170,1,1,10,1,4,1,5,23,1,31,1,202,3,4,12,14,5,7,1,1,1,86,1,29,18,1,2,2,4,1,1,6,1,1,3,1,1,1,20,
    1,83,1,139,1,8,166,1,1,38,2,1,6,41,39,14,1,1,1,2,1,2,1,1,8,27,4,4,29,11,5,56,1,7,14,102,1,8,4,8,
    4,3,10,3,2,1,16,48,13,101,24,33,9,2,4,1,5,24,2,19,19,25,7,11,5,24,1,7,7,1,8,42,10,12,3,7,6,76,1,16,
    1,3,4,15,13,19,1,8,2,2,2,22,1,7,1,1,3,4,3,8,2,2,2,2,1,1,8,1,4,2,1,5,12,2,10,1,4,3,1,6,
    4,2,2,22,1,7,1,2,1,2,1,2,4,5,4,2,2,2,4,1,7,4,1,1,17,6,11,3,1,9,1,3,1,22,1,7,1,2,1,5,
    3,9,1,3,1,2,3,1,15,4,21,4,4,3,1,8,2,2,2,22,1,7,1,2,1,5,3,8,2,2,2,2,9,2,4,2,1,5,13,1,
    16,2,1,6,3,3,1,4,3,2,1,1,1,2,3,2,3,3,3,12,4,5,3,3,1,3,3,1,6,1,40,13,1,3,1,23,1,16,3,8,
    1,3,1,3,8,2,1,3,1,2,2,4,28,4,1,8,1,3,1,23,1,10,1,5,3,8,1,3,1,3,8,2,5,3,1,4,13,3,12,13,
    1,3,1,41,2,8,1,3,1,3,1,1,5,4,7,5,22,6,1,3,1,18,3,24,1,9,1,1,2,7,8,6,1,1,1,8,18,2,13,58,
    5,7,6,1,51,2,1,1,1,5,1,24,1,1,1,19,1,3,2,5,1,1,6,1,14,4,32,1,63,8,1,36,4,19,4,16,1,36,67,55,
    1,1,2,5,16,64,10,4,2,38,1,1,5,1,2,43,1,205,2,1,4,2,7,1,1,1,4,2,41,1,4,2,33,1,4,2,7,1,1,1,
    4,2,15,1,57,1,4,2,67,37,16,16,86,2,6,3,236,4,2,17,1,26,5,75,3,11,7,20,11,21,12,20,12,13,1,3,1,2,12,52,
    2,19,14,1,4,1,67,89,7,43,5,70,10,31,1,12,4,9,23,30,2,5,11,44,4,26,54,28,4,63,2,20,50,1,23,2,11,3,49,52,
    1,15,1,8,51,42,2,4,10,44,1,11,14,55,22,3,10,36,2,11,5,43,2,3,41,4,1,6,1,2,3,1,5,192,1,19,34,11,150,2,
    2,6,2,38,2,6,2,8,1,1,1,1,1,1,1,31,2,53,1,7,1,1,3,3,1,7,3,4,2,6,4,13,5,3,1,7,116,1,13,1,
    16,13,101,1,4,1,2,10,1,1,3,5,6,1,1,1,1,1,1,4,1,11,2,4,5,5,4,1,17,41,173,6,52,150,14,229,1,6,4,3,
    2,12,38,1,1,5,1,2,56,7,1,16,23,9,7,1,7,1,7,1,7,1,7,1,7,1,7,1,7,1,32,47,1,213,3,3,25,9,7,5,
    2,5,4,86,6,3,1,90,1,4,5,43,1,94,17,32,48,16,128,4,192,51,64,141,173,1,67,46,2,141,2,3,16,10,2,20,47,5,8,3,
    113,39,9,2,103,2,82,20,21,1,33,24,52,12,68,1,1,44,6,3,1,1,3,10,33,5,35,13,29,3,51,1,12,15,1,16,16,10,5,1,
    55,9,14,18,23,3,69,1,1,1,1,24,3,2,16,2,4,11,6,2,6,2,6,9,7,1,7,1,43,1,14,6,123,21,164,87,12,23,4,49,
    132,66,238,2,2,106,38,7,12,5,5,12,1,13,1,5,1,1,1,2,1,2,1,108,33,235,2,18,64,2,54,40,12,116,5,1,135,1,36,26,
    6,26,11,89,3,6,2,6,2,6,2,3,35,12,1,26,1,19,1,2,1,15,2,14,34,123,69,53,139,2,29,3,49,47,32,13,30,5,43,5,
    30,2,36,4,8,1,5,42,158,1,18,36,4,36,4,40,8,52,12,11,1,15,1,7,1,2,1,11,1,15,1,7,1,2,3,52,12,183,2,9,
    22,10,8,24,6,1,42,1,9,69,6,2,1,1,44,1,2,3,1,2,23,10,23,9,31,65,19,1,2,10,22,10,26,6,26,38,56,6,2,64,
    4,1,2,5,8,1,3,1,29,42,29,3,29,35,8,1,28,27,54,10,22,10,19,13,18,110,73,55,51,13,51,13,40,34,28,3,1,5,23,250,
    1,42,1,2,3,2,16,6,50,3,3,29,10,1,8,22,42,18,46,21,27,23,9,70,43,5,10,57,9,1,13,25,23,51,17,4,8,35,3,1,
    9,64,1,4,9,2,10,1,1,1,35,18,1,34,2,1,6,4,62,7,1,1,1,4,1,15,1,10,7,57,23,4,1,8,2,2,2,22,1,7,
    1,2,1,5,3,8,2,2,2,2,3,1,6,1,5,7,28,10,1,1,2,1,1,38,1,10,1,1,2,1,1,4,1,2,3,1,1,1,44,66,
    1,3,1,4,20,3,30,66,2,2,1,1,184,1,54,2,7,25,6,34,63,1,1,3,1,59,54,2,1,71,27,2,14,21,7,185,1,57,103,64,
    31,8,2,1,2,8,1,2,1,30,1,2,2,2,2,4,93,8,2,46,2,6,1,1,1,2,27,51,2,10,17,72,5,1,18,73,103,8,88,33,
    31,9,1,45,1,7,1,1,49,30,2,22,1,14,73,7,1,2,1,44,3,1,1,2,1,3,1,1,2,2,24,6,1,2,1,37,1,2,1,4,
    1,1,23,44,132,2,23,9,17,1,41,3,3,111,1,79,154,7,102,111,17,196,1,204,20,97,15,176,8,17,6,25,155,31,5,199,4,185,53,47,
    209,13,185,4,7,31,17,79,17,30,18,48,16,4,31,21,5,19,176,3,45,211,1,64,32,25,2,25,44,75,4,57,7,17,64,2,1,1,12,7,
    9,214,57,41,32,97,115,253,67,4,1,7,1,2,1,163,2,15,1,29,3,2,1,14,4,8,140,3,132,18,107,5,13,3,9,7,10,4,1,225,
    46,85,1,71,1,2,2,1,2,2,2,4,1,12,1,1,1,7,1,65,1,4,2,8,1,7,1,28,1,4,1,5,1,1,3,7,1,212,2,2,
    25,1,25,1,31,1,25,1,31,1,25,1,31,1,25,1,31,1,25,1,8,180,14,31,6,6,213,1,7,1,17,2,7,1,2,1,5,5,62,33,
    1,112,45,10,7,16,1,193,2,30,18,44,228,3,28,228,1,30,2,1,207,1,31,1,22,8,2,224,1,7,1,4,1,2,1,15,1,197,1,59,
    68,3,1,3,1,180,9,4,1,27,1,2,1,1,2,1,1,10,1,4,1,1,1,1,6,1,4,1,1,1,1,1,1,3,1,2,1,1,2,1,
    1,1,1,1,1,1,1,1,1,2,1,1,2,4,1,7,1,4,1,4,1,1,1,10,1,17,5,3,1,5,1,17,244,4,26,6,26,6,26,246,
    28,224,205,2,32,158,34,2,142,45,2,177,58,15,238,4,162,19,158,4,226,11,203,38,5,170,66,133,151,115,
};
/* 145 ranges */
static const uint32_t uni_numeric_at[] = {
    0,5210133,6551589,8540214,13555787,17027167,25182324,26607750,89313436,135925937,138993860,140181717,
    142256360,144888061,148885776,185192740,241684795,254794065,260598117,
};
static const uint8_t uni_numeric[] = {
    178,1,2,5,1,2,3,161,11,10,134,1,10,198,1,10,156,3,10,118,10,4,6,108,10,118,10,118,10,2,6,110,13,115,10,8,7,103,10,104,
    7,7,19,109,10,96,10,118,10,70,20,140,2,10,70,10,207,5,20,241,6,3,239,1,10,6,10,22,10,172,2,10,128,1,11,165,1,10,6,10,
    182,1,10,86,10,134,1,10,6,10,150,8,1,3,6,6,10,198,1,51,2,5,214,5,60,78,22,246,4,30,233,10,1,137,6,1,25,9,14,3,
    215,2,4,138,1,10,30,8,1,15,32,10,39,15,224,230,1,10,188,1,10,192,2,6,154,1,10,38,10,198,1,10,22,10,86,10,150,3,10,150,
    166,1,10,237,3,45,12,57,17,2,213,2,27,36,4,29,1,8,1,134,1,5,202,1,10,174,7,8,25,7,39,9,75,5,22,6,160,1,2,2,
    16,2,46,64,9,52,2,30,3,75,5,104,8,24,8,41,7,202,2,6,48,10,6,10,150,2,31,158,1,10,42,4,112,7,134,1,30,128,1,10,
    60,10,144,1,10,7,20,251,1,10,214,2,10,118,10,246,2,10,102,10,6,20,76,12,164,3,19,93,10,150,5,10,86,29,227,1,10,70,10,54,
    10,230,2,10,102,21,171,8,111,193,121,10,166,18,10,86,10,134,1,10,1,7,142,4,10,134,2,23,221,2,3,249,185,1,10,198,11,20,12,20,
    108,25,213,8,50,192,18,10,166,3,10,246,3,10,247,1,10,204,5,9,128,1,10,151,6,59,1,3,1,4,76,45,1,15,194,7,13,227,21,10,
    133,136,120,
};
/* 659 ranges */
static const uint32_t uni_upper_at[] = {
    0,546833,579617,612401,647233,682065,714849,747633,782465,848017,893089,950449,
    985281,1020113,1059041,1091825,1124609,1171729,1804578,1904946,2033986,2074962,2312546,2345330,
    2394498,2427282,2460066,2494898,2529730,2562514,2595298,2628082,2660866,2693650,8794659,15735350,
    15768134,15800918,15833702,15866486,15899270,15932054,15964838,15997622,16030406,16079574,16112358,16145142,
    16177926,16210710,16243494,16438070,16739142,17378135,17572711,23300985,23354249,23387033,23419817,23452601,
    23485385,23518169,87165931,87198715,87231499,87301147,87333931,87641148,87678028,87710812,87743596,87776380,
    87829644,87874716,87915692,87956668,87997644,137092321,192269558,245722376,246021400,246592808,256447801,
};
static const uint8_t uni_upper[] = {
    192,1,23,1,7,33,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,2,1,1,1,1,3,2,1,1,1,2,1,3,2,4,1,2,1,3,3,2,1,2,1,1,1,1,1,2,1,1,2,1,1,2,1,
    3,1,1,1,2,3,1,7,1,2,1,2,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,2,1,2,1,1,3,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,7,2,1,2,2,1,1,4,1,
    1,1,1,1,1,1,1,161,2,1,1,1,3,1,8,1,6,1,1,3,1,1,1,2,1,17,1,9,35,1,2,3,3,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,5,1,2,1,1,2,2,51,48,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,9,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,1,1,1,1,1,1,
    1,1,1,1,1,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,38,201,22,38,1,1,5,1,210,5,86,147,17,1,6,43,2,
    3,192,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,9,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,9,8,8,6,10,8,8,8,8,6,11,1,1,1,1,1,1,1,8,8,72,4,12,4,12,4,12,5,11,4,
    134,2,1,4,1,3,3,2,3,2,1,3,5,6,1,1,1,1,1,1,4,2,4,10,2,5,1,26,16,19,1,178,6,26,176,14,48,48,1,1,
    3,2,1,1,1,1,1,1,4,1,1,2,1,8,3,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,8,1,1,1,4,1,205,
    242,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,19,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,135,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,3,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,10,1,1,1,1,2,1,1,
    1,1,1,1,1,1,4,1,1,1,2,1,1,1,3,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,5,1,5,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,4,1,1,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,24,1,171,174,1,26,
    197,9,40,136,1,36,156,1,11,1,15,1,7,1,2,234,13,51,157,1,22,186,22,32,128,171,1,32,64,25,199,202,1,26,26,26,26,26,26,1,
    1,2,2,1,2,2,2,4,1,8,26,26,26,2,1,4,2,8,1,7,27,2,1,4,1,5,1,1,3,7,27,26,26,26,26,26,26,26,26,26,
    26,26,30,25,33,25,33,25,33,25,33,25,33,1,181,34,34,142,16,26,6,26,6,26,245,156,120,
};
/* 676 ranges */
static const uint32_t uni_lower_at[] = {
    0,536593,569377,602161,634945,669777,704609,737393,770177,825489,876705,938161,
    972993,1007825,1048801,1081585,1114369,1147153,1204513,1810737,2023745,2056529,2302305,2335089,
    2384257,2417041,2449825,2482609,2517441,2552273,2585057,2617841,2650625,2683409,2716193,15598133,
    15761989,15794773,15827557,15860341,15893125,15925909,15958693,15991477,16024261,16073429,16106213,16138997,
    16171781,16204565,16237349,16397109,16630597,16761685,17410917,23266167,23327623,23364503,23397287,23430071,
    23462855,23495639,23528423,23688183,87196681,87229465,87299113,87331897,87639114,87675994,87708778,87741562,
    87774346,87827610,87872682,87905466,87954634,87995610,89871595,137204993,141309203,245749032,246326584,246998344,
    251155801,
};
static const uint8_t uni_lower[] = {
    170,1,1,10,1,4,1,36,24,1,8,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,2,1,1,1,1,3,2,1,1,1,2,1,3,2,4,1,2,1,3,3,2,1,2,1,1,1,1,1,2,1,1,
    2,1,1,2,1,3,1,1,1,2,2,2,3,6,1,2,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,2,2,1,1,1,3,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,7,2,1,2,
    2,1,1,4,1,1,1,1,1,1,1,1,69,2,35,7,2,30,5,96,1,43,1,1,1,3,1,2,4,18,1,27,35,1,2,3,3,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,5,1,1,2,1,2,2,51,48,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,9,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,1,1,
    1,1,1,1,1,1,1,1,1,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,48,41,199,22,43,1,4,248,5,6,130,17,9,
    1,1,117,192,1,65,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,9,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,9,8,6,10,8,8,8,8,6,10,8,8,8,8,14,2,8,8,8,8,8,8,5,1,2,6,1,3,
    3,1,2,8,4,2,2,8,8,10,3,1,2,121,1,13,1,16,13,109,1,3,2,3,1,27,1,4,1,4,1,2,2,8,4,4,1,33,16,4,
    1,203,6,26,198,14,48,1,1,3,2,1,1,1,1,1,1,4,1,1,2,1,8,3,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,2,7,1,1,1,4,1,12,38,1,1,5,1,147,242,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,19,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,3,133,1,1,1,1,1,1,1,1,1,1,1,1,1,3,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,10,1,1,1,1,2,1,1,1,1,1,1,1,1,1,4,1,1,1,2,1,1,3,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,5,1,5,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,4,1,1,1,2,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,21,4,1,1,1,3,181,6,43,1,14,6,80,192,158,1,7,12,5,169,8,26,205,9,40,136,1,36,155,1,11,1,
    15,1,7,1,2,195,3,1,2,3,1,42,1,9,133,10,51,125,22,186,22,32,128,171,1,32,59,25,198,202,1,26,26,7,1,18,26,26,26,4,
    1,1,1,7,1,11,26,26,26,26,26,26,26,26,26,26,26,26,26,26,26,26,26,28,28,25,1,6,26,25,1,6,26,25,1,6,26,25,1,6,
    26,25,1,6,1,1,180,14,10,1,20,6,6,133,2,62,180,17,34,187,173,120,
};
/* 8 ranges */
static const uint32_t uni_space_at[] = {
    0,
};
static const uint8_t uni_space[] = {
    133,1,1,26,1,223,43,1,255,18,11,29,2,5,1,47,1,160,31,1,254,159,127,
};
/* From `from` on, `rest` characters more, each `step`th: the other case is `by` further. */
typedef struct { uint32_t from : 21, rest : 11; int32_t by : 24, step : 8; } CaseRow;
static const CaseRow uni_to_lower[] = {
    {0xc0,22,32,1},{0xd8,6,32,1},{0x100,46,1,2},{0x132,4,1,2},{0x139,14,1,2},{0x14a,44,1,2},{0x178,0,-121,1},{0x179,4,1,2},
    {0x181,0,210,1},{0x182,2,1,2},{0x186,0,206,1},{0x187,0,1,1},{0x189,1,205,1},{0x18b,0,1,1},{0x18e,0,79,1},{0x18f,0,202,1},
    {0x190,0,203,1},{0x191,0,1,1},{0x193,0,205,1},{0x194,0,207,1},{0x196,0,211,1},{0x197,0,209,1},{0x198,0,1,1},{0x19c,0,211,1},
    {0x19d,0,213,1},{0x19f,0,214,1},{0x1a0,4,1,2},{0x1a6,0,218,1},{0x1a7,0,1,1},{0x1a9,0,218,1},{0x1ac,0,1,1},{0x1ae,0,218,1},
    {0x1af,0,1,1},{0x1b1,1,217,1},{0x1b3,2,1,2},{0x1b7,0,219,1},{0x1b8,0,1,1},{0x1bc,0,1,1},{0x1c4,0,2,1},{0x1c5,0,1,1},
    {0x1c7,0,2,1},{0x1c8,0,1,1},{0x1ca,0,2,1},{0x1cb,16,1,2},{0x1de,16,1,2},{0x1f1,0,2,1},{0x1f2,2,1,2},{0x1f6,0,-97,1},
    {0x1f7,0,-56,1},{0x1f8,38,1,2},{0x220,0,-130,1},{0x222,16,1,2},{0x23a,0,10795,1},{0x23b,0,1,1},{0x23d,0,-163,1},{0x23e,0,10792,1},
    {0x241,0,1,1},{0x243,0,-195,1},{0x244,0,69,1},{0x245,0,71,1},{0x246,8,1,2},{0x370,2,1,2},{0x376,0,1,1},{0x37f,0,116,1},
    {0x386,0,38,1},{0x388,2,37,1},{0x38c,0,64,1},{0x38e,1,63,1},{0x391,16,32,1},{0x3a3,8,32,1},{0x3cf,0,8,1},{0x3d8,22,1,2},
    {0x3f4,0,-60,1},{0x3f7,0,1,1},{0x3f9,0,-7,1},{0x3fa,0,1,1},{0x3fd,2,-130,1},{0x400,15,80,1},{0x410,31,32,1},{0x460,32,1,2},
    {0x48a,52,1,2},{0x4c0,0,15,1},{0x4c1,12,1,2},{0x4d0,94,1,2},{0x531,37,48,1},{0x10a0,37,7264,1},{0x10c7,0,7264,1},{0x10cd,0,7264,1},
    {0x13a0,79,38864,1},{0x13f0,5,8,1},{0x1c89,0,1,1},{0x1c90,42,-3008,1},{0x1cbd,2,-3008,1},{0x1e00,148,1,2},{0x1e9e,0,-7615,1},{0x1ea0,94,1,2},
    {0x1f08,7,-8,1},{0x1f18,5,-8,1},{0x1f28,7,-8,1},{0x1f38,7,-8,1},{0x1f48,5,-8,1},{0x1f59,6,-8,2},{0x1f68,7,-8,1},{0x1f88,7,-8,1},
    {0x1f98,7,-8,1},{0x1fa8,7,-8,1},{0x1fb8,1,-8,1},{0x1fba,1,-74,1},{0x1fbc,0,-9,1},{0x1fc8,3,-86,1},{0x1fcc,0,-9,1},{0x1fd8,1,-8,1},
    {0x1fda,1,-100,1},{0x1fe8,1,-8,1},{0x1fea,1,-112,1},{0x1fec,0,-7,1},{0x1ff8,1,-128,1},{0x1ffa,1,-126,1},{0x1ffc,0,-9,1},{0x2126,0,-7517,1},
    {0x212a,0,-8383,1},{0x212b,0,-8262,1},{0x2132,0,28,1},{0x2160,15,16,1},{0x2183,0,1,1},{0x24b6,25,26,1},{0x2c00,47,48,1},{0x2c60,0,1,1},
    {0x2c62,0,-10743,1},{0x2c63,0,-3814,1},{0x2c64,0,-10727,1},{0x2c67,4,1,2},{0x2c6d,0,-10780,1},{0x2c6e,0,-10749,1},{0x2c6f,0,-10783,1},{0x2c70,0,-10782,1},
    {0x2c72,0,1,1},{0x2c75,0,1,1},{0x2c7e,1,-10815,1},{0x2c80,98,1,2},{0x2ceb,2,1,2},{0x2cf2,0,1,1},{0xa640,44,1,2},{0xa680,26,1,2},
    {0xa722,12,1,2},{0xa732,60,1,2},{0xa779,2,1,2},{0xa77d,0,-35332,1},{0xa77e,8,1,2},{0xa78b,0,1,1},{0xa78d,0,-42280,1},{0xa790,2,1,2},
    {0xa796,18,1,2},{0xa7aa,0,-42308,1},{0xa7ab,0,-42319,1},{0xa7ac,0,-42315,1},{0xa7ad,0,-42305,1},{0xa7ae,0,-42308,1},{0xa7b0,0,-42258,1},{0xa7b1,0,-42282,1},
    {0xa7b2,0,-42261,1},{0xa7b3,0,928,1},{0xa7b4,14,1,2},{0xa7c4,0,-48,1},{0xa7c5,0,-42307,1},{0xa7c6,0,-35384,1},{0xa7c7,2,1,2},{0xa7cb,0,-42343,1},
    {0xa7cc,14,1,2},{0xa7dc,0,-42561,1},{0xa7f5,0,1,1},{0xff21,25,32,1},{0x10400,39,40,1},{0x104b0,35,40,1},{0x10570,10,39,1},{0x1057c,14,39,1},
    {0x1058c,6,39,1},{0x10594,1,39,1},{0x10c80,50,64,1},{0x10d50,21,32,1},{0x118a0,31,32,1},{0x16e40,31,32,1},{0x16ea0,24,27,1},{0x1e900,33,34,1},
};
static const uint16_t uni_to_lower_long[][4] = {
    {0x130,0x69,0x307,0x0},
};
static const CaseRow uni_to_upper[] = {
    {0xb5,0,743,1},{0xe0,22,-32,1},{0xf8,6,-32,1},{0xff,0,121,1},{0x101,46,-1,2},{0x131,0,-232,1},{0x133,4,-1,2},{0x13a,14,-1,2},
    {0x14b,44,-1,2},{0x17a,4,-1,2},{0x17f,0,-300,1},{0x180,0,195,1},{0x183,2,-1,2},{0x188,0,-1,1},{0x18c,0,-1,1},{0x192,0,-1,1},
    {0x195,0,97,1},{0x199,0,-1,1},{0x19a,0,163,1},{0x19b,0,42561,1},{0x19e,0,130,1},{0x1a1,4,-1,2},{0x1a8,0,-1,1},{0x1ad,0,-1,1},
    {0x1b0,0,-1,1},{0x1b4,2,-1,2},{0x1b9,0,-1,1},{0x1bd,0,-1,1},{0x1bf,0,56,1},{0x1c5,0,-1,1},{0x1c6,0,-2,1},{0x1c8,0,-1,1},
    {0x1c9,0,-2,1},{0x1cb,0,-1,1},{0x1cc,0,-2,1},{0x1ce,14,-1,2},{0x1dd,0,-79,1},{0x1df,16,-1,2},{0x1f2,0,-1,1},{0x1f3,0,-2,1},
    {0x1f5,0,-1,1},{0x1f9,38,-1,2},{0x223,16,-1,2},{0x23c,0,-1,1},{0x23f,1,10815,1},{0x242,0,-1,1},{0x247,8,-1,2},{0x250,0,10783,1},
    {0x251,0,10780,1},{0x252,0,10782,1},{0x253,0,-210,1},{0x254,0,-206,1},{0x256,1,-205,1},{0x259,0,-202,1},{0x25b,0,-203,1},{0x25c,0,42319,1},
    {0x260,0,-205,1},{0x261,0,42315,1},{0x263,0,-207,1},{0x264,0,42343,1},{0x265,0,42280,1},{0x266,0,42308,1},{0x268,0,-209,1},{0x269,0,-211,1},
    {0x26a,0,42308,1},{0x26b,0,10743,1},{0x26c,0,42305,1},{0x26f,0,-211,1},{0x271,0,10749,1},{0x272,0,-213,1},{0x275,0,-214,1},{0x27d,0,10727,1},
    {0x280,0,-218,1},{0x282,0,42307,1},{0x283,0,-218,1},{0x287,0,42282,1},{0x288,0,-218,1},{0x289,0,-69,1},{0x28a,1,-217,1},{0x28c,0,-71,1},
    {0x292,0,-219,1},{0x29d,0,42261,1},{0x29e,0,42258,1},{0x345,0,84,1},{0x371,2,-1,2},{0x377,0,-1,1},{0x37b,2,130,1},{0x3ac,0,-38,1},
    {0x3ad,2,-37,1},{0x3b1,16,-32,1},{0x3c2,0,-31,1},{0x3c3,8,-32,1},{0x3cc,0,-64,1},{0x3cd,1,-63,1},{0x3d0,0,-62,1},{0x3d1,0,-57,1},
    {0x3d5,0,-47,1},{0x3d6,0,-54,1},{0x3d7,0,-8,1},{0x3d9,22,-1,2},{0x3f0,0,-86,1},{0x3f1,0,-80,1},{0x3f2,0,7,1},{0x3f3,0,-116,1},
    {0x3f5,0,-96,1},{0x3f8,0,-1,1},{0x3fb,0,-1,1},{0x430,31,-32,1},{0x450,15,-80,1},{0x461,32,-1,2},{0x48b,52,-1,2},{0x4c2,12,-1,2},
    {0x4cf,0,-15,1},{0x4d1,94,-1,2},{0x561,37,-48,1},{0x10d0,42,3008,1},{0x10fd,2,3008,1},{0x13f8,5,-8,1},{0x1c80,0,-6254,1},{0x1c81,0,-6253,1},
    {0x1c82,0,-6244,1},{0x1c83,1,-6242,1},{0x1c85,0,-6243,1},{0x1c86,0,-6236,1},{0x1c87,0,-6181,1},{0x1c88,0,35266,1},{0x1c8a,0,-1,1},{0x1d79,0,35332,1},
    {0x1d7d,0,3814,1},{0x1d8e,0,35384,1},{0x1e01,148,-1,2},{0x1e9b,0,-59,1},{0x1ea1,94,-1,2},{0x1f00,7,8,1},{0x1f10,5,8,1},{0x1f20,7,8,1},
    {0x1f30,7,8,1},{0x1f40,5,8,1},{0x1f51,6,8,2},{0x1f60,7,8,1},{0x1f70,1,74,1},{0x1f72,3,86,1},{0x1f76,1,100,1},{0x1f78,1,128,1},
    {0x1f7a,1,112,1},{0x1f7c,1,126,1},{0x1fb0,1,8,1},{0x1fbe,0,-7205,1},{0x1fd0,1,8,1},{0x1fe0,1,8,1},{0x1fe5,0,7,1},{0x214e,0,-28,1},
    {0x2170,15,-16,1},{0x2184,0,-1,1},{0x24d0,25,-26,1},{0x2c30,47,-48,1},{0x2c61,0,-1,1},{0x2c65,0,-10795,1},{0x2c66,0,-10792,1},{0x2c68,4,-1,2},
    {0x2c73,0,-1,1},{0x2c76,0,-1,1},{0x2c81,98,-1,2},{0x2cec,2,-1,2},{0x2cf3,0,-1,1},{0x2d00,37,-7264,1},{0x2d27,0,-7264,1},{0x2d2d,0,-7264,1},
    {0xa641,44,-1,2},{0xa681,26,-1,2},{0xa723,12,-1,2},{0xa733,60,-1,2},{0xa77a,2,-1,2},{0xa77f,8,-1,2},{0xa78c,0,-1,1},{0xa791,2,-1,2},
    {0xa794,0,48,1},{0xa797,18,-1,2},{0xa7b5,14,-1,2},{0xa7c8,2,-1,2},{0xa7cd,14,-1,2},{0xa7f6,0,-1,1},{0xab53,0,-928,1},{0xab70,79,-38864,1},
    {0xff41,25,-32,1},{0x10428,39,-40,1},{0x104d8,35,-40,1},{0x10597,10,-39,1},{0x105a3,14,-39,1},{0x105b3,6,-39,1},{0x105bb,1,-39,1},{0x10cc0,50,-64,1},
    {0x10d70,21,-32,1},{0x118c0,31,-32,1},{0x16e60,31,-32,1},{0x16ebb,24,-27,1},{0x1e922,33,-34,1},
};
static const uint16_t uni_to_upper_long[][4] = {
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
static const uint32_t uni_cased_at[] = {
    0,1351699,1861668,8798263,15073353,16433242,16656490,17318011,17410187,23322781,87351471,89868481,
    136831189,137226469,192323833,245752075,246032667,247048492,251197757,
};
static const uint8_t uni_cased[] = {
    170,1,1,10,1,4,1,5,23,1,31,1,195,1,1,4,4,208,1,2,26,192,1,4,2,2,3,3,1,1,6,1,1,3,1,1,1,20,1,83,
    1,139,1,8,166,1,1,38,9,41,151,22,38,1,1,5,1,2,43,2,3,160,5,86,2,6,130,17,11,5,43,2,3,64,44,63,13,1,34,101,
    150,2,2,6,2,38,2,6,2,8,1,1,1,1,1,1,1,31,2,53,1,7,1,1,3,3,1,7,3,4,2,6,4,13,5,3,1,7,133,2,
    1,4,1,2,10,1,1,3,5,6,1,1,1,1,1,1,4,1,6,4,1,2,4,5,5,4,1,17,32,3,2,177,6,52,150,14,124,2,103,6,
    4,3,2,12,38,1,1,5,1,146,242,1,46,18,28,134,1,78,1,23,3,4,1,77,24,2,3,1,181,6,43,5,9,7,80,192,158,1,7,12,
    5,137,8,26,6,26,165,9,80,96,36,4,36,116,11,1,15,1,7,1,2,1,11,1,15,1,7,1,2,195,13,51,13,51,93,22,10,22,154,22,
    64,224,170,1,64,32,25,2,25,172,202,1,85,1,71,1,2,2,1,2,2,2,4,1,12,1,1,1,7,1,65,1,4,2,8,1,7,1,28,1,
    4,1,5,1,1,3,7,1,212,2,2,25,1,25,1,31,1,25,1,31,1,25,1,31,1,25,1,31,1,25,1,8,180,14,10,1,20,6,6,213,
    19,68,236,15,26,6,26,6,26,245,156,120,
};
/* 459 ranges */
static const uint32_t uni_case_ignorable_at[] = {
    0,1824787,3020837,3342389,4032581,4522069,4952165,5367925,5630085,5898389,6293669,6557877,
    6957253,7461077,7979237,8489205,8665349,12296471,12722471,13689144,13975880,14393688,14651752,15182200,
    16712073,16984473,23822762,25491899,87359951,88095199,88773104,89233920,89508368,89874976,133268020,133827141,
    138162777,139934315,142248573,142989965,143397533,143790765,144575166,144898766,145683167,146338543,147464961,148028178,
    149025572,149549876,150475589,185172823,192877418,242840445,248736656,251734945,254772149,262144968,
};
static const uint8_t uni_case_ignorable[] = {
    168,1,1,4,1,1,1,4,1,2,2,247,3,192,1,4,2,4,1,9,2,1,1,251,1,7,207,1,1,5,1,49,45,1,1,1,2,1,2,1,
    1,44,1,11,6,10,11,1,1,35,1,10,21,16,1,101,8,1,10,1,4,33,1,1,1,30,27,91,11,58,11,4,1,2,1,24,24,43,3,44,
    1,7,2,5,9,41,58,55,1,1,1,4,8,4,1,3,7,10,2,13,1,15,1,58,1,4,4,8,1,20,2,26,1,2,2,57,1,4,2,4,
    2,2,3,3,1,30,2,3,1,11,2,57,1,4,5,1,2,4,1,20,2,22,6,1,1,58,1,2,1,1,4,8,1,7,2,11,2,30,1,61,
    1,12,1,50,1,3,1,55,1,1,3,5,3,1,4,7,2,11,2,29,1,58,1,2,1,6,1,5,2,20,2,28,2,57,2,4,4,8,1,20,
    2,29,1,72,1,7,3,1,1,90,1,2,7,11,9,98,1,2,9,9,1,1,7,73,2,27,1,1,1,1,1,55,14,1,5,1,2,5,11,1,
    36,9,1,102,4,1,6,1,2,2,2,25,2,4,3,16,4,13,1,2,2,6,1,15,1,94,1,224,4,3,178,7,3,29,2,30,2,30,2,64,
    2,1,7,8,1,2,11,3,1,5,1,45,5,51,1,65,2,34,1,118,3,4,2,9,1,6,3,219,1,2,2,1,58,1,1,7,1,1,1,1,
    2,8,6,10,2,1,39,1,8,46,2,12,20,4,48,1,1,5,1,1,5,1,40,9,12,2,32,4,2,2,1,3,56,1,1,2,3,1,1,3,
    58,8,2,2,64,6,82,3,1,13,1,7,4,1,6,1,3,2,50,63,13,1,34,101,189,3,1,1,3,11,3,13,3,13,3,13,2,12,5,8,
    2,10,1,2,1,2,5,49,5,1,10,1,1,13,1,16,13,51,33,139,23,2,113,3,125,1,15,1,96,32,47,1,213,3,1,36,4,3,5,5,
    1,93,6,93,3,150,222,1,1,226,9,6,142,2,1,98,4,1,10,1,1,28,4,80,2,14,34,78,1,23,3,102,4,3,2,8,1,3,1,4,
    1,25,2,5,1,151,1,2,26,18,13,1,38,8,25,11,46,3,48,1,2,4,2,2,17,1,21,2,66,6,2,2,2,2,12,1,8,1,35,1,
    11,1,51,1,1,3,2,2,5,2,1,1,27,1,14,2,5,2,1,1,100,5,9,3,121,1,2,1,4,1,176,158,1,1,147,1,17,189,4,16,
    3,1,12,16,34,1,2,1,169,1,1,7,1,6,1,11,1,35,1,1,1,47,1,45,2,67,1,21,3,129,4,1,226,1,1,149,1,5,133,8,
    6,1,42,1,9,198,4,3,1,2,5,4,40,3,4,1,165,1,2,189,4,4,38,1,26,5,1,1,187,2,2,24,1,52,6,70,11,49,4,123,
    1,54,15,41,1,2,2,10,3,49,4,2,2,2,1,4,1,10,1,50,3,36,5,1,8,62,1,12,2,52,9,10,4,2,1,95,3,2,1,1,
    2,6,1,2,1,157,1,1,3,8,21,2,57,2,3,1,37,7,3,5,70,6,13,1,1,1,1,1,14,2,85,8,2,3,1,1,23,1,84,6,
    1,1,4,2,1,2,238,1,4,6,2,1,2,27,2,85,8,2,1,1,2,106,1,1,1,2,6,1,1,101,1,1,1,2,4,1,5,131,2,9,
    1,2,128,2,2,1,1,4,1,144,1,4,2,2,4,1,32,10,40,6,2,4,8,1,9,6,2,3,46,13,1,2,198,1,1,1,3,1,1,201,
    1,7,1,6,1,1,82,22,2,7,1,2,1,2,122,6,3,1,1,2,1,7,1,1,72,2,3,1,1,1,65,1,153,2,2,11,2,52,5,5,
    1,1,1,23,1,213,41,17,6,15,200,89,12,3,3,192,19,5,59,7,9,4,252,3,3,40,2,226,3,1,63,17,64,2,1,2,13,2,252,127,
    4,1,7,1,2,158,25,2,1,4,220,36,46,2,23,160,4,3,9,16,2,7,30,4,148,1,3,187,15,55,4,50,8,1,14,1,22,5,1,15,
    208,10,7,1,17,2,7,1,2,1,5,5,62,33,1,160,1,14,240,2,1,61,4,251,3,5,254,1,2,243,1,1,2,1,7,2,5,1,9,1,
    208,3,7,109,8,175,21,5,129,152,48,1,30,96,128,1,240,1,143,252,71,
};

#undef IN
#define IN(t, c) CLACK_IN_RUNS(t, c)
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
        while (from < last) { size_t mid = (from + last) / 2; if (c < t[mid].from) last = mid; else if (c > t[mid].from + t[mid].rest) from = mid + 1; else if ((c - t[mid].from) % (uint32_t)t[mid].step) break; else return put_char(to, (uint32_t)((int32_t)c + t[mid].by)); } \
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
