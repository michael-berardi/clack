/* Clack Stage 0: which tests can have another result than last time.
 *
 * The generated C is all that the C compiler gets to see, so what a test does depends on nothing but the C it can reach, the runtime, the C
 * compiler and its options. This file takes the C apart into its functions, types and variables, follows every name from the function of a
 * test on, and makes one hash of all that was found. An edit of a constant, a macro, a generic function, a trait, a package or a file that
 * `include_str!` reads changes that C, and nothing has to know how.
 *
 * Only names that are known to depend on nothing else may be reached besides: the list is below. Any other name, a file, the clock, a C
 * function, a thread, means that the test runs every time. A part that is not understood counts for every test. */
#include "clack.h"
#include <ctype.h>

typedef struct { const char *name; size_t len; int first; } Name;           /* a name that the C defines */
typedef struct { size_t from, to; int name, next, order; bool body; } Part;  /* a piece of it at the top level; `next`: another one of that name */
typedef struct { uint8_t hash[32]; int *refs; int ref_count, ref_cap; const char *reaches; bool changes, ready, has_body; } Node;
typedef struct TestIndex {
    Arena *a; const char *c; size_t len; const SourceSet *ss;
    Part *parts; int part_count, part_cap;
    Name *names; Node *nodes; int name_count, name_cap;
    int *slots; int slot_cap;
    StrBuf always;                    /* the parts without a name, and what they reach */
    int *roots; int root_count;
} Index;

static bool word(char c) { return isalnum((unsigned char)c) || c == '_'; }
static bool is(const char *s, size_t n, const char *what) { return strlen(what) == n && !strncmp(s, what, n); }
static bool begins(const char *s, size_t n, const char *what) { size_t k = strlen(what); return n >= k && !strncmp(s, what, k); }
/* Past a text, a character or a comment at i; i itself where there is none. */
static size_t over(const char *c, size_t i, size_t end) {
    if (c[i] == '"' || c[i] == '\'') { char q = c[i++]; while (i < end && c[i] != q) i += c[i] == '\\' ? 2 : 1; return i < end ? i + 1 : end; }
    if (c[i] == '/' && i + 1 < end && c[i + 1] == '*') { for (i += 2; i + 1 < end && !(c[i] == '*' && c[i + 1] == '/');) ++i; return i + 2 < end ? i + 2 : end; }
    if (c[i] == '/' && i + 1 < end && c[i + 1] == '/') { while (i < end && c[i] != '\n') ++i; return i; }
    return i;
}
static uint32_t hashed(const char *s, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; ++i) h = (h ^ (uint8_t)s[i]) * 16777619u; return h ^ h >> 15; }
static int find(const Index *x, const char *s, size_t n) {
    if (!x->slot_cap) return -1;
    for (int at = (int)(hashed(s, n) & (uint32_t)(x->slot_cap - 1)); x->slots[at]; at = (at + 1) & (x->slot_cap - 1)) { const Name *k = &x->names[x->slots[at] - 1]; if (k->len == n && !strncmp(k->name, s, n)) return x->slots[at] - 1; }
    return -1;
}
#define GROW(v, n, cap) do { if ((n) == (cap)) { void *g_ = arena_alloc(x->a, sizeof(*(v)) * (size_t)((cap) = (cap) ? 2 * (cap) : 256)); if (n) memcpy(g_, v, sizeof(*(v)) * (size_t)(n)); v = g_; } } while (0)
static int named(Index *x, const char *s, size_t n) {
    int at = find(x, s, n);
    if (at >= 0) return at;
    if (x->name_count * 2 >= x->slot_cap) {
        x->slot_cap = x->slot_cap ? 2 * x->slot_cap : 1024; x->slots = arena_alloc(x->a, sizeof(int) * (size_t)x->slot_cap); memset(x->slots, 0, sizeof(int) * (size_t)x->slot_cap);
        for (int i = 0; i < x->name_count; ++i) { int k = (int)(hashed(x->names[i].name, x->names[i].len) & (uint32_t)(x->slot_cap - 1)); while (x->slots[k]) k = (k + 1) & (x->slot_cap - 1); x->slots[k] = i + 1; }
    }
    GROW(x->names, x->name_count, x->name_cap);
    x->names[x->name_count] = (Name){s, n, -1};
    int k = (int)(hashed(s, n) & (uint32_t)(x->slot_cap - 1)); while (x->slots[k]) k = (k + 1) & (x->slot_cap - 1);
    return (x->slots[k] = ++x->name_count) - 1;
}

/* The name that a part defines: of a struct the one after `struct`, of a function the one before its parameters, of a variable the one before
 * `=`, `[` or `;`. Nothing where it has another form, or is made by a macro. */
static bool defines(const char *c, size_t from, size_t to, size_t *at, size_t *n) {
    size_t i = from, last = 0, last_n = 0; bool type = false;
    while (i < to) {
        size_t next = over(c, i, to);
        if (next != i) { i = next; continue; }
        if (word(c[i])) {
            size_t k = i; while (k < to && word(c[k])) ++k;
            if (is(c + i, k - i, "__attribute__") || is(c + i, k - i, "__asm__")) {
                int deep = 0; while (k < to && c[k] != '(') ++k;
                do { size_t s = over(c, k, to); if (s != k) { k = s; continue; } deep += (c[k] == '(') - (c[k] == ')'); ++k; } while (k < to && deep);
                i = k; continue;
            }
            if (is(c + i, k - i, "struct") || is(c + i, k - i, "union") || is(c + i, k - i, "enum")) type = true;
            last = i; last_n = k - i; i = k; continue;
        }
        if (strchr("({=[;", c[i])) break;
        ++i;
    }
    if (!last_n || i >= to || isdigit((unsigned char)c[last]) || begins(c + last, last_n, "CLACK_")) return false;
    if (c[i] == '{' && !type) return false;
    if (c[i] == '(' && i + 1 < to) { size_t k = i + 1; while (k < to && isspace((unsigned char)c[k])) ++k; if (c[k] == '*') return false; }  /* a pointer to a function */
    *at = last; *n = last_n; return true;
}
static void take_apart(Index *x) {
    const char *c = x->c; size_t i = 0;
    while (i < x->len) {
        if (isspace((unsigned char)c[i])) { ++i; continue; }
        size_t from = i, name, n; bool body = false;
        if (c[i] == '/' && over(c, i, x->len) != i) { i = over(c, i, x->len); continue; }
        if (c[i] == '#') {
            while (i < x->len && c[i] != '\n') i += c[i] == '\\' && i + 1 < x->len ? 2 : 1;
            if (strncmp(c + from, "#line", 5)) { sb_push_len(&x->always, c + from, i - from); sb_push_char(&x->always, '\n'); }
            continue;
        }
        int deep = 0; bool call = false, set = false;
        for (; i < x->len; ++i) {
            size_t next = over(c, i, x->len);
            if (next != i) { i = next - 1; continue; }
            if (c[i] == '#' && c[i - 1] == '\n') { while (i < x->len && c[i] != '\n') ++i; continue; }
            if (!deep && c[i] == '(') call = true;
            if (!deep && c[i] == '=') set = true;
            if (c[i] == '(' || c[i] == '{' || c[i] == '[') { body |= !deep && c[i] == '{'; ++deep; }
            if (c[i] == ')' || c[i] == '}' || c[i] == ']') { if (!--deep && c[i] == '}' && call && !set) { ++i; break; } }
            if (!deep && c[i] == ';') { body |= set; ++i; break; }
        }
        GROW(x->parts, x->part_count, x->part_cap);
        Part *p = &x->parts[x->part_count]; *p = (Part){.from = from, .to = i, .name = -1, .next = -1, .body = body || !strncmp(c + from, "typedef ", 8) || !strncmp(c + from, "static ", 7)};
        if (defines(c, from, i, &name, &n)) {
            p->name = named(x, c + name, n); int *end = &x->names[p->name].first;
            while (*end >= 0) end = &x->parts[*end].next;
            *end = x->part_count;
        }
        ++x->part_count;
    }
}

/* ---- What a test may use of the runtime and of C ---- */
static bool in_list(const char *s, size_t n, const char *const *list) { for (int i = 0; list[i]; ++i) { size_t k = strlen(list[i]); if (list[i][k - 1] == '*' ? n >= k - 1 && !strncmp(s, list[i], k - 1) : n == k && !strncmp(s, list[i], k)) return true; } return false; }
/* The result only depends on the arguments, or it is only printed. A `*` at the end stands for any more letters. */
static bool depends_on_nothing(const char *s, size_t n) {
    static const char *const of[] = {"clack_str_*", "clack_bytes_text", "clack_vec_*", "clack_map_*", "clack_json_*", "clack_jr_*", "clack_jw_*", "clack_share_*", "clack_regex_*", "clack_sha256_final", "clack_sha256_hex", "clack_sha256_init", "clack_sha256_str", "clack_sha256_update", "clack_hex_*", "clack_base64_*",
        "clack_path_extension", "clack_path_file_name", "clack_path_join", "clack_path_parent", "clack_path_stem", "clack_add_*", "clack_sub_*", "clack_mul_*", "clack_div_*", "clack_mod_*", "clack_neg_*", "clack_shl_*", "clack_shr_*",
        "clack_pow_*", "clack_powi", "clack_powif", "clack_wrap_*", "clack_math_*", "clack_f32_wide", "clack_total_cmp", "clack_panic", "clack_panic_fmt", "clack_panic_index", "clack_panicking", "clack_assert_cond", "clack_fail_*", "clack_panic_*", "clack_bounds_check", "clack_bounds_shifted", "clack_array",
        "clack_alloc", "clack_calloc", "clack_realloc", "clack_free", "clack_room", "clack_fatal", "clack_io_print", "clack_io_println", "clack_io_eprint", "clack_io_eprintln", "clack_io_flush", "clack_std_pure_*", "clack_std_panicking",
        "clack_keep", "clack_let_go", "clack_rt_early", "clack_kept", "clack_half_done", "clack_once_*", "clack_draw*", "clack_i128", "clack_u128", "clack_cstr_*", "clack_hash_bytes", "clack_hash_num", "clack_cut", "clack_cut_*", "clack_need_*", "clack_put_*", "clack_bits_*", "clack_c_str", "clack_w_doubles", "clack_heap_is_watched", "clack_in_runs", "clack_env_os", "clack_env_arch", "clack_library_*",
        "CLACK_APART", "CLACK_NORETURN", "CLACK_ON_*", "CLACK_CHECKED", "CLACK_IN_RUNS", "CLACK_MAP_*", "CLACK_STR", "CLACK_OWN", "CLACK_SMALL", "CLACK_INTO", "CLACK_PART", "CLACK_COPY", "CLACK_LIKELY", "CLACK_UNLIKELY", "CLACK_JSON_*", "CLACK_BLACK_BOX", "CLACK_LENT", "CLACK_ONCE", "CLACK_SHARE", "CLACK_WIDE", "CLACK_W_DOUBLES", "CLACK_MATH*", "CLACK_RESTRICT", NULL};
    return in_list(s, n, of);
}
/* It gives another answer each time, but leaves everything as it was. */
static bool only_looks(const char *s, size_t n) {
    static const char *const of[] = {"clack_time_*", "clack_std_time_*", "clack_thread_*", "clack_task_*", "clack_mutex_*", "clack_chan_*", "clack_sync_*", "clack_atomic_*", "clack_std_atom_*", "clack_std_lock_*", "clack_std_cond_*", "clack_std_seat_*", "clack_std_gate_*",
        "clack_std_bell_*", "clack_std_thread_*", "clack_std_task_*", "clack_claim", "clack_stop*", "clack_at_thread_end", "clack_env_var", "clack_env_args", "clack_env_current_dir", "clack_env_home_dir", "clack_env_temp_dir", "clack_std_env_get", "clack_std_env_all", "clack_std_env_dir",
        "clack_gpu_*", "clack_ml_*", "clack_float_*", "clack_std_proc_id", "CLACK_DONE", "CLACK_PERMITS", "CLACK_WATCH", "CLACK_QUEUE", "CLACK_BROADCAST", NULL};
    return in_list(s, n, of);
}
static bool plain_c(const char *s, size_t n) {
    static const char *const of[] = {"if", "for", "while", "switch", "return", "sizeof", "do", "else", "case", "goto", "__asm__", "__attribute__", "__typeof__", "_Static_assert", "offsetof", "free", "abort", "memcpy", "memmove", "memset", "memcmp", "memchr", "strlen", "strcmp", "strncmp",
        "isnan", "isinf", "isfinite", "signbit", "NAN", "INFINITY", "fabs*", "sqrt*", "floor*", "ceil*", "round*", "trunc*", "rint*", "nearbyint*", "fmod*", "fma", "fmaf", "fmin*", "fmax*", "copysign*", "exp", "expf", "exp2*", "expm1*", "log", "logf", "log2*", "log10*", "log1p*",
        "sin", "sinf", "sinh*", "cos", "cosf", "cosh*", "tan", "tanf", "tanh*", "asin*", "acos*", "atan*", "asinh*", "acosh*", "atanh*", "pow", "powf", "cbrt*", "hypot*", "erf*", "lgamma*", "tgamma*", "remainder*", "ldexp*", "__builtin_*", "INT8_C", "INT16_C", "INT32_C", "INT64_C", "UINT8_C", "UINT16_C", "UINT32_C", "UINT64_C",
        "defined", "void", "bool", "char", "int", "float", "double", "size_t", "int8_t", "int16_t", "int32_t", "int64_t", "uint8_t", "uint16_t", "uint32_t", "uint64_t", NULL};  /* types: `void (*)(void *)` */
    return in_list(s, n, of) && !(is(s, n, "__builtin_readcyclecounter") || is(s, n, "__builtin_return_address") || is(s, n, "__builtin_frame_address"));
}
/* Names that are not called and still are something outside of the program. */
static bool outside(const char *s, size_t n) {
    static const char *const of[] = {"errno", "environ", "stdin", "__TIME__", "__DATE__", "__TIMESTAMP__", "__COUNTER__", NULL};
    return in_list(s, n, of);
}

/* A place in the source that only a panic prints: `"main.cl", 12`. The lines above a function are none of its business. */
static bool source_name(const Index *x, size_t from, size_t to) {
    size_t n = to - from - 2;
    for (int i = 0; i < x->ss->count; ++i) { const char *p = x->ss->files[i].path; size_t k = strlen(p); if (k >= n && !strncmp(p + k - n, x->c + from + 1, n) && (k == n || p[k - n - 1] == '/' || p[k - n - 1] == '\\')) return true; }
    return false;
}
static void refer(Index *x, Node *node, int to) { GROW(node->refs, node->ref_count, node->ref_cap); node->refs[node->ref_count++] = to; }
/* A map finds its place by hashes that are other ones in each run of a program; in what order it holds what is in it does not depend on them. */
static bool hashes_for_a_map(const Index *x, const Node *node) {
    if (!x->nodes || node < x->nodes || node >= x->nodes + x->name_count) return false;
    const Name *own = &x->names[node - x->nodes];
    for (size_t i = 0; i + 9 <= own->len; ++i) if (!strncmp(own->name + i, "hash_of__", 9)) return true;
    return false;
}
static void read_part(Index *x, Node *node, const Part *p, StrBuf *out) {
    const char *c = x->c; char before = 0, before2 = 0;
    for (size_t i = p->from; i < p->to;) {
        if (isspace((unsigned char)c[i])) { ++i; continue; }
        if (c[i] == '#' && c[i - 1] == '\n') { size_t from = i; while (i < p->to && c[i] != '\n') ++i; if (strncmp(c + from, "#line", 5)) sb_push_len(out, c + from, i - from); continue; }
        size_t next = over(c, i, p->to);
        if (next != i) {
            if (c[i] != '/') {
                sb_push_len(out, c + i, next - i);
                if (c[i] == '"' && c[next] == ',' && c[next + 1] == ' ' && isdigit((unsigned char)c[next + 2]) && source_name(x, i, next)) { sb_push_char(out, ','); for (next += 2; isdigit((unsigned char)c[next]);) ++next; }
                before2 = before; before = '"';
            }
            i = next; continue;
        }
        if (!word(c[i])) { before2 = before; before = c[i]; sb_push_char(out, c[i++]); continue; }
        size_t k = i; while (k < p->to && word(c[k])) ++k;
        size_t n = k - i; const char *s = c + i; i = k;
        bool member = before == '.' || (before == '>' && before2 == '-'); before2 = before; before = 'a';
        sb_push_char(out, ' ');
        if (member || isdigit((unsigned char)*s)) { sb_push_len(out, s, n); continue; }
        int to = find(x, s, n);
        if (to >= 0) {
            sb_push_char(out, '\1'); refer(x, node, to);
            if (!node->reaches && begins(s, n, "DefaultHasher") && n > 8 && !strncmp(s + n - 8, "__finish", 8) && !hashes_for_a_map(x, node)) node->reaches = "a hash, which is another one in each run";
            continue;
        }
        sb_push_len(out, s, n);
        while (k < p->to && isspace((unsigned char)c[k])) ++k;
        bool called = c[k] == '(', theirs = begins(s, n, "clack_") || begins(s, n, "CLACK_") || begins(s, n, "__");
        if (!(called || theirs || outside(s, n)) || depends_on_nothing(s, n) || (called && plain_c(s, n)) || (!called && (is(s, n, "__attribute__") || is(s, n, "__asm__") || is(s, n, "__extension__") || is(s, n, "__restrict") || is(s, n, "__int128") || is(s, n, "__inline__") || is(s, n, "__unused__") || is(s, n, "__noinline__")))) continue;
        if (begins(s, n, "cl_") && !called) continue;
        if (called && x->ss && n == 1) { node->reaches = node->reaches ? node->reaches : arena_strndup(x->a, s, n); node->changes = true; continue; }
        bool looks = only_looks(s, n);
        if (!node->reaches || (!looks && !node->changes)) node->reaches = arena_strndup(x->a, s, n);
        node->changes |= !looks;
    }
}
static Node *ready(Index *x, int name) {
    Node *n = &x->nodes[name];
    if (n->ready) return n;
    n->ready = true;
    StrBuf b = {0};
    for (int i = x->names[name].first; i >= 0; i = x->parts[i].next) n->has_body |= x->parts[i].body;
    const Name *own = &x->names[name];
    if (!n->has_body) {  /* only declared: it is somewhere else */
        sb_push_len(&b, own->name, own->len);
        if (!depends_on_nothing(own->name, own->len) && !(plain_c(own->name, own->len))) { n->reaches = arena_strndup(x->a, own->name, own->len); n->changes = !only_looks(own->name, own->len); }
    }
    for (int i = own->first; i >= 0; i = x->parts[i].next) { read_part(x, n, &x->parts[i], &b); sb_push_char(&b, '\n'); }
    clack_sha256_raw((const uint8_t *)(b.data ? b.data : ""), b.len, n->hash);
    sb_free(&b);
    return n;
}

/* ---- One test ---- */
typedef struct { StrBuf seen; int *place, *stack; int found; } Walk;
static void reach(Index *x, Walk *w, ClackTest *t, int root) {
    int depth = 0;
    if (!w->place[root]) { w->place[root] = ++w->found; w->stack[depth++] = root; }
    while (depth) {
        Node *n = ready(x, w->stack[--depth]);
        sb_push_len(&w->seen, (const char *)n->hash, 32);
        if (n->reaches && (!t->reaches || (n->changes && !t->changes))) t->reaches = n->reaches;
        t->changes |= n->changes;
        for (int i = 0; i < n->ref_count; ++i) {
            int to = n->refs[i];
            if (!w->place[to]) { w->place[to] = ++w->found; w->stack[depth++] = to; }
            sb_push_len(&w->seen, (const char *)&w->place[to], sizeof(int));
        }
    }
}
/* The numbers and texts in the functions of the program itself that a test reaches. */
static void words_of(Index *x, const Walk *w, ClackTest *t) {
    enum { MOST = 64, LONGEST = 47 };
    t->words = arena_alloc(x->a, sizeof(*t->words) * MOST); t->texts = arena_alloc(x->a, sizeof(*t->texts) * 32);
    const char *c = x->c;
    for (int i = 0; i < x->name_count; ++i) {
        const Name *own = &x->names[i];
        if (!w->place[i] || begins(own->name, own->len, "cl_") || !x->nodes[i].has_body || strstr(arena_strndup(x->a, own->name, own->len), "__std")) continue;
        for (int k = own->first; k >= 0; k = x->parts[k].next) for (size_t at = x->parts[k].from; at < x->parts[k].to;) {
            size_t to = x->parts[k].to, next;
            if (c[at] == '#' && c[at - 1] == '\n') { while (at < to && c[at] != '\n') ++at; continue; }
            if (word(c[at])) {
                size_t e = at; while (e < to && word(c[e])) ++e;
                if (is(c + at, e - at, "CLACK_STR") && c[e] == '(' && c[e + 1] == '"') {
                    next = over(c, e + 1, to);
                    if (next - e - 3 > 0 && next - e - 3 <= LONGEST * 4 && t->text_count < 32) {
                        StrBuf b = {0};
                        for (size_t q = e + 2; q < next - 1; ++q) {
                            unsigned char one = (unsigned char)c[q];
                            if (one == '\\') { ++q; if (c[q] >= '0' && c[q] <= '7') { one = 0; for (int d = 0; d < 3 && c[q] >= '0' && c[q] <= '7'; ++d) one = (unsigned char)(one * 8 + c[q++] - '0'); --q; } else one = c[q] == 'n' ? '\n' : (unsigned char)c[q]; }
                            sb_printf(&b, "%02x", one);
                        }
                        bool had = !b.len || b.len > 2 * LONGEST; for (int q = 0; q < t->text_count && !had; ++q) had = !strcmp(t->texts[q], b.data);
                        if (!had) t->texts[t->text_count++] = arena_strdup(x->a, b.data);
                        sb_free(&b);
                    }
                    at = next; continue;
                }
                if (isdigit((unsigned char)c[at]) && c[e] != '.') {
                    char *end; unsigned long long v = strtoull(c + at, &end, 0);
                    bool had = v < 20 || (*end && !strchr("uUlL", *end) && word(*end)); for (int q = 0; q < t->word_count && !had; ++q) had = t->words[q] == (int64_t)v;
                    if (!had && t->word_count < MOST) t->words[t->word_count++] = (int64_t)v;
                }
                at = e; continue;
            }
            next = over(c, at, to);
            if (next != at && c[at] == '"' && c[next] == ',') { for (++next; next < to && (c[next] == ' ' || isdigit((unsigned char)c[next]));) ++next; }  /* where a panic is */
            at = next == at ? at + 1 : next;
        }
    }
}

void clack_test_keys(Arena *a, const char *c, size_t len, ClackTests *tests, const SourceSet *ss, const char *salt) {
    Index *x = tests->index = arena_alloc(a, sizeof(*x));
    *x = (Index){.a = a, .c = c, .len = len, .ss = ss};
    take_apart(x);
    x->nodes = arena_alloc(a, sizeof(Node) * (size_t)(x->name_count + 1)); memset(x->nodes, 0, sizeof(Node) * (size_t)(x->name_count + 1));
    /* What has no name counts for every test, with all that it reaches. */
    Node loose = {0};
    for (int i = 0; i < x->part_count; ++i) if (x->parts[i].name < 0) read_part(x, &loose, &x->parts[i], &x->always);
    for (int i = 0; i < x->name_count; ++i) if (begins(x->names[i].name, x->names[i].len, "clack_start")) refer(x, &loose, i);  /* runs before each test */
    Walk w = {.place = arena_alloc(a, sizeof(int) * (size_t)(x->name_count + 1)), .stack = arena_alloc(a, sizeof(int) * (size_t)(x->name_count + 1))};
    for (int i = 0; i < tests->n; ++i) {
        ClackTest *t = &tests->v[i];
        int root = t->entry ? find(x, t->entry, strlen(t->entry)) : -1;
        if (root < 0) { t->reaches = t->entry ? "an unknown part" : NULL; continue; }
        memset(w.place, 0, sizeof(int) * (size_t)(x->name_count + 1)); w.found = 0; w.seen.len = 0;
        sb_push_str(&w.seen, salt); sb_push_len(&w.seen, x->always.data ? x->always.data : "", x->always.len);
        t->reaches = loose.reaches; t->changes = loose.changes;
        reach(x, &w, t, root);
        for (int k = 0; k < loose.ref_count; ++k) reach(x, &w, t, loose.refs[k]);
        sb_printf(&w.seen, "%s %d%d", t->name, t->ignored, t->alone);
        if (!t->reaches) clack_sha256_hex_buf((const uint8_t *)w.seen.data, w.seen.len, t->key);
        if (t->panics_with) for (int k = 0; !t->reaches && k < 1; ++k) {  /* the text it waits for can have a line in it */
            char both[129]; clack_sha256_hex_buf((const uint8_t *)c, len, both + 64); memcpy(both, t->key, 64); clack_sha256_hex_buf((const uint8_t *)both, 128, t->key);
        }
        if (t->given) words_of(x, &w, t);
    }
    sb_free(&w.seen); sb_free(&x->always);
}

/* ---- Only what some of the tests need ---- */
static bool runs_by_itself(const Index *x, const Part *p) {
    const char *c = x->c + p->from, *with = "__attribute__((";
    size_t n = p->to - p->from, k = strlen(with);
    return n > k + 11 && !strncmp(c, with, k) && (!strncmp(c + k, "constructor", 11) || !strncmp(c + k, "destructor", 10));
}
/* A function that a C file of the project can call: nothing says that it is the program's own. */
static bool called_from_c(const Index *x, const Part *p) {
    static const char *const own[] = {"static ", "CLACK_OWN ", "CLACK_SMALL ", "CLACK_COPY ", "CLACK_PART ", "typedef ", "extern "};
    if (!p->body || x->c[p->to - 1] != '}') return false;
    for (size_t i = 0; i < sizeof(own) / sizeof(*own); ++i) if (begins(x->c + p->from, p->to - p->from, own[i])) return false;
    return true;
}
bool clack_test_slice(ClackTests *tests, const bool *run, bool with_c, StrBuf *out) {
    Index *x = tests->index;
    int table = x ? find(x, "cl_table", 8) : -1, first = x ? find(x, "main", 4) : -1, depth = 0;
    if (table < 0 || first < 0) return false;
    bool *kept = arena_alloc(x->a, (size_t)x->name_count), *left_out = arena_alloc(x->a, (size_t)x->name_count);
    int *stack = arena_alloc(x->a, sizeof(int) * (size_t)(x->name_count + 1));
    memset(kept, 0, (size_t)x->name_count); memset(left_out, 0, (size_t)x->name_count);
    for (int i = 0; i < tests->n; ++i) if (!run[i]) {
        int entry = tests->v[i].entry ? find(x, tests->v[i].entry, strlen(tests->v[i].entry)) : -1;
        if (entry < 0) return false;
        left_out[entry] = true;
    }
    for (int i = 0; i < tests->n; ++i) if (run[i]) { int entry = tests->v[i].entry ? find(x, tests->v[i].entry, strlen(tests->v[i].entry)) : -1; if (entry < 0) return false; left_out[entry] = false; }
#define KEEP(i) do { int k_ = (i); if (!kept[k_] && !left_out[k_]) { kept[k_] = true; stack[depth++] = k_; } } while (0)
    KEEP(first);
    Node loose = {0}; StrBuf not_needed = {0};
    for (int i = 0; i < x->part_count; ++i) {
        if (x->parts[i].name < 0) read_part(x, &loose, &x->parts[i], &not_needed);
        else if (runs_by_itself(x, &x->parts[i]) || (with_c && called_from_c(x, &x->parts[i]))) KEEP(x->parts[i].name);
    }
    sb_free(&not_needed);
    for (int i = 0; i < loose.ref_count; ++i) KEEP(loose.refs[i]);
    for (size_t i = 0, end; i < x->len; i = end + 1) {  /* a macro names what it stands for, and all macros stay */
        for (end = i; end < x->len && x->c[end] != '\n'; ++end) {}
        if (x->c[i] != '#' || !strncmp(x->c + i, "#line", 5)) continue;
        for (size_t k = i, n; k < end; k += n ? n : 1) {
            for (n = 0; k + n < end && word(x->c[k + n]); ++n) {}
            int name = n ? find(x, x->c + k, n) : -1;
            if (name >= 0) KEEP(name);
        }
    }
    while (depth) { const Node *n = ready(x, stack[--depth]); for (int i = 0; i < n->ref_count; ++i) KEEP(n->refs[i]); }
#undef KEEP
    size_t left = 0, most = x->len / 2, line = 0, line_len = 0, at = 0;
    for (int i = 0; i < x->part_count; ++i) if (x->parts[i].name < 0 || kept[x->parts[i].name]) left += x->parts[i].to - x->parts[i].from;
    if (left > most) return false;
    const char *c = x->c;
    for (int i = 0; i <= x->part_count; ++i) {
        size_t to = i < x->part_count ? x->parts[i].from : x->len;
        while (at < to) {  /* between two parts: lines for the preprocessor and comments. Of `#line` only the last before a part that stays */
            size_t from = at;
            if (c[at] == '#') {
                while (at < to && c[at] != '\n') at += c[at] == '\\' && at + 1 < to ? 2 : 1;
                if (!strncmp(c + from, "#line", 5)) { line = from; line_len = at - from; }
                else { sb_push_char(out, '\n'); sb_push_len(out, c + from, at - from); sb_push_char(out, '\n'); }
                continue;
            }
            size_t next = over(c, at, to);
            at = next == at ? at + 1 : next;
        }
        if (i == x->part_count) break;
        const Part *p = &x->parts[i];
        at = p->to;
        if (p->name >= 0 && !kept[p->name]) continue;
        sb_push_char(out, '\n');
        if (line_len) { sb_push_len(out, c + line, line_len); sb_push_char(out, '\n'); line_len = 0; }
        if (p->name != table) { sb_push_len(out, c + p->from, p->to - p->from); continue; }
        for (size_t k = p->from; k < p->to;) {
            size_t next = over(c, k, p->to), n = 0;
            if (next != k) { sb_push_len(out, c + k, next - k); k = next; continue; }
            while (k + n < p->to && word(c[k + n])) ++n;
            int name = n ? find(x, c + k, n) : -1;
            if (name >= 0 && left_out[name]) sb_push_str(out, "0"); else sb_push_len(out, c + k, n ? n : 1);
            k += n ? n : 1;
        }
    }
    sb_push_char(out, '\n');
    return true;
}
