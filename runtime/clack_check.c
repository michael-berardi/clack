/* Clack runtime: what a test or benchmark program runs its tests with. Linked into nothing else.
 *
 * A test without parameters runs in a process of its own. A test with parameters runs many times on made input. Every value it gets is
 * made of choices, small numbers with an upper bound, and these are written to a tape in memory that two processes share: the one that
 * runs the cases, one after another, and the one that watches it. When a case panics, traps, hangs or ends its process, the tape is still
 * there. The same choices make the same input again, and smaller choices a smaller one, whatever the types are. */
#ifndef _WIN32
#define _DARWIN_C_SOURCE 1
#define _GNU_SOURCE 1
#endif
#include "clack_rt.h"
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/* Where a process can be started from itself; elsewhere each test is a program of its own (Windows) or an instance (WebAssembly, compiler/wasm.c). */
#if !defined(CLACK_OS_WINDOWS) && !defined(__wasm__)
#define CLACK_FORKS 1
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

enum { TAPE = 8192, SPANS = 4096, KNOBS = 64, WORDS = 96, TEXTS = 32, TEXT_CAP = 48, DEFAULT_CASES = 256, TRIES = 100 };
enum { SEARCH, SHRINK, PROBE, FINAL };              /* what a worker does; PROBE is FINAL without a word */
enum { MAKE, ADMIT, RUN };                          /* how far a case is */
enum { WENT_WELL, WENT_WRONG, NOT_ADMITTED };       /* how it ended */

typedef struct { uint32_t from, to; } Span;
typedef struct { uint32_t n, spans; uint64_t v[TAPE], most[TAPE]; Span span[SPANS]; } Tape;
typedef struct {
    int id, mode;
    volatile int phase;
    volatile uint64_t tick;                         /* cases begun, by which the watcher sees that it goes on */
    uint64_t seed, cases, case_no, tried, accepted;
    int64_t until;                                  /* --fuzz: when to stop; 0 without it */
    bool listing, listed;                           /* there are so few inputs that each is tried once; the first one was */
    bool done, too_few, ended;                      /* ended: the case came to its end by itself */
    int status;
    bool panics;                                    /* #[should_panic] */
    bool jump, again;                               /* jump: a case that panics is left, and the process goes on; again: the last case once more */
    volatile int sig;                               /* the signal that ended the worker */
    char first[512];                                /* where the failure is that is made smaller */
    Tape now, best;
    uint32_t want_n; uint64_t want[TAPE];           /* the choices to follow */
    struct { int pass; uint32_t at, size; uint64_t low; bool better, begun; } cut;
    uint64_t tries, steps;
    int64_t words[WORDS]; int word_count;           /* numbers and texts that the test's own code has in it */
    char texts[TEXTS][TEXT_CAP]; int text_count;
} Shared;
struct ClackDraw {
    Shared *s;
    const ClackCase *of;
    bool follow, dry, shows;
    uint32_t at;
    int depth, size, plain;                         /* plain: 0 to 3, one of the first cases, with the same kind of value everywhere */
    uint64_t rng;
    clack_i128 lo[KNOBS], hi[KNOBS]; double flo[KNOBS], fhi[KNOBS];
    clack_i128 lately[8]; int lately_n;
};

static uint64_t mix(uint64_t x) { x += UINT64_C(0x9e3779b97f4a7c15); x = (x ^ x >> 30) * UINT64_C(0xbf58476d1ce4e5b9); x = (x ^ x >> 27) * UINT64_C(0x94d049bb133111eb); return x ^ x >> 31; }
static uint64_t dice(ClackDraw *d) { d->rng += UINT64_C(0x9e3779b97f4a7c15); return mix(d->rng); }
static uint64_t below(ClackDraw *d, uint64_t n) { return n ? dice(d) % n : 0; }

/* ---- Choices ---- */
static uint64_t choose(ClackDraw *d, uint64_t most, uint64_t hint) {
    Tape *t = &d->s->now;
    if (!most || d->at >= TAPE) return 0;           /* nothing to choose; and a full tape makes the smallest input that is left */
    uint64_t v = d->follow ? d->at < d->s->want_n ? d->s->want[d->at] : 0 : hint;
    if (v > most) v = most;
    t->v[d->at] = v; t->most[d->at] = most; t->n = ++d->at;
    return v;
}
uint64_t clack_draw(ClackDraw *d, uint64_t most, uint64_t easy) {
    uint64_t hint;
    if (d->depth > 100) most = easy;                /* a tree ends before the stack does */
    if (d->plain >= 0) hint = d->plain == 0 || d->depth > 3 ? 0 : d->plain == 2 ? most : most ? 1 : 0;
    else hint = d->depth > 3 + d->size / 8 || (d->depth > 2 && below(d, 3)) ? below(d, easy + 1) : below(d, most + 1);
    return choose(d, most, hint);
}
void clack_draw_in(ClackDraw *d) { ++d->depth; }
void clack_draw_out(ClackDraw *d) { --d->depth; }

/* ---- What `requires` says ----
 * The limits of a test are sums, `x - y <= 3`. From them follows what each number can still be, once others are known. This only aims:
 * whether an input is admitted is always asked of `requires` itself. */
static clack_i128 floor_div(clack_i128 a, clack_i128 b) { clack_i128 q = a / b; return a % b && (a < 0) != (b < 0) ? q - 1 : q; }
static void narrow(ClackDraw *d) {
    const ClackCase *c = d->of;
    for (int round = 0, more = 1; more && round < 12; ++round) {
        more = 0;
        for (int i = 0; i < c->limit_count; ++i) {
            const ClackLimit *l = &c->limits[i];
            for (int k = 0; k < l->n; ++k) {
                int x = l->knob[k];
                if (l->real) {
                    double rest = l->fmost;
                    for (int j = 0; j < l->n; ++j) if (j != k) rest -= l->by[j] > 0 ? l->by[j] * d->flo[l->knob[j]] : l->by[j] * d->fhi[l->knob[j]];
                    if (isnan(rest) || isinf(rest)) continue;
                    double end = rest / l->by[k];
                    if (l->by[k] > 0 && end < d->fhi[x]) { d->fhi[x] = l->n > 1 ? nextafter(end, INFINITY) : end; more = 1; }
                    if (l->by[k] < 0 && end > d->flo[x]) { d->flo[x] = l->n > 1 ? nextafter(end, -INFINITY) : end; more = 1; }
                    continue;
                }
                clack_i128 rest = l->most;
                for (int j = 0; j < l->n; ++j) if (j != k) rest -= l->by[j] * (l->by[j] > 0 ? d->lo[l->knob[j]] : d->hi[l->knob[j]]);
                if (l->by[k] > 0) { clack_i128 end = floor_div(rest, l->by[k]); if (end < d->hi[x]) { d->hi[x] = end; more = 1; } }
                else { clack_i128 end = -floor_div(rest, -l->by[k]); if (end > d->lo[x]) { d->lo[x] = end; more = 1; } }
            }
        }
    }
}
static void settle(ClackDraw *d, int knob, clack_i128 v) { if (knob >= 0) { d->lo[knob] = d->hi[knob] = v; narrow(d); } }

/* ---- Numbers ---- */
static clack_i128 aim(ClackDraw *d, clack_i128 lo, clack_i128 hi, clack_i128 origin) {
    clack_u128 room = (clack_u128)hi - (clack_u128)lo;
    if (d->plain >= 0) return d->plain == 0 ? origin : d->plain == 2 ? hi : d->plain == 3 ? lo : origin < hi ? origin + 1 : hi;
    clack_i128 v = origin; uint64_t r = below(d, 18), small = below(d, (uint64_t)d->size + 3);
    if (r < 4) v = lo == origin || (hi != origin && r < 2) ? (clack_i128)((clack_u128)origin + small) : (clack_i128)((clack_u128)origin - small);
    else if (r == 4) v = lo;
    else if (r == 5) v = hi;
    else if (r == 6) v = small & 1 ? lo + 1 : hi - 1;
    else if (r < 9 && d->s->word_count) v = (clack_i128)d->s->words[below(d, (uint64_t)d->s->word_count)] + (clack_i128)below(d, 3) - 1;
    else if (r < 11 && d->lately_n) v = d->lately[below(d, (uint64_t)(d->lately_n < 8 ? d->lately_n : 8))] + (r == 10 ? (clack_i128)below(d, 3) - 1 : 0);
    else {
        int bits = 0; for (clack_u128 x = room; x; x >>= 1) ++bits;
        clack_u128 any = (clack_u128)dice(d) << 64 | dice(d); int keep = r < 16 ? 1 + (int)below(d, (uint64_t)bits) : bits;
        if (keep < 128) any &= ((clack_u128)1 << keep) - 1;
        if (r < 13) any = keep < 128 ? ((clack_u128)1 << (keep - 1)) + below(d, 3) - 1 : any;
        if (any > room) any = room ? any % room : 0;
        v = r < 16 && lo < origin && dice(d) & 1 ? (clack_i128)((clack_u128)origin - any) : r < 16 ? (clack_i128)((clack_u128)origin + any) : (clack_i128)((clack_u128)lo + any);
    }
    return v < lo ? lo : v > hi ? hi : v;
}
static uint64_t wide_part(ClackDraw *d, clack_u128 most, clack_u128 hint, clack_u128 *out) {
    uint64_t high = choose(d, (uint64_t)(most >> 64), (uint64_t)(hint >> 64));
    uint64_t low = choose(d, high == (uint64_t)(most >> 64) ? (uint64_t)most : UINT64_MAX, (uint64_t)hint);
    *out = (clack_u128)high << 64 | low;
    return low;
}
/* The choices are the distance from the simplest value in there, which is 0 where that is one, and on which side of it. */
clack_i128 clack_draw_int(ClackDraw *d, clack_i128 lo, clack_i128 hi, int knob) {
    if (knob >= 0) {
        if (d->lo[knob] > lo) lo = d->lo[knob];
        if (d->hi[knob] < hi) hi = d->hi[knob];
        if (lo > hi) hi = lo = hi > lo ? lo : hi;   /* no such number: `requires` will say so */
    }
    clack_i128 origin = lo > 0 ? lo : hi < 0 ? hi : 0, want = d->follow ? 0 : aim(d, lo, hi, origin), v;
    bool minus = origin > lo && (origin == hi || choose(d, 1, want < origin));
    clack_u128 far;
    if (minus) { wide_part(d, (clack_u128)origin - (clack_u128)lo - (origin != hi), want < origin ? (clack_u128)origin - (clack_u128)want - (origin != hi) : 0, &far); v = (clack_i128)((clack_u128)origin - far - (origin != hi)); }
    else { wide_part(d, (clack_u128)hi - (clack_u128)origin, want > origin ? (clack_u128)want - (clack_u128)origin : 0, &far); v = (clack_i128)((clack_u128)origin + far); }
    d->lately[d->lately_n++ & 7] = v;
    settle(d, knob, v);
    return v;
}
clack_u128 clack_draw_u128(ClackDraw *d) {
    clack_u128 v, hint = d->plain >= 0 ? d->plain == 2 ? ~(clack_u128)0 : (clack_u128)(d->plain == 1) : ((clack_u128)dice(d) << 64 | dice(d)) >> below(d, 128);
    wide_part(d, ~(clack_u128)0, hint, &v);
    return v;
}
double clack_draw_float(ClackDraw *d, bool single, int knob) {
    static const double odd[] = {-0.0, 0.5, 0.1, 1.5, 1e-9, 1e9, 1e300, 1e-300, 4.9406564584124654e-324, 2.2250738585072014e-308, 1.7976931348623157e308, 2.2204460492503131e-16,
        9007199254740992.0, 9007199254740993.0, 16777216.0, 16777217.0, 3.4028234663852886e38, 1.1754943508222875e-38, 1e39, INFINITY, NAN};
    double lo = knob >= 0 ? d->flo[knob] : -INFINITY, hi = knob >= 0 ? d->fhi[knob] : INFINITY, v = 0;
    int kinds = 3, plain = d->plain;
    uint64_t kind = choose(d, (uint64_t)kinds, plain >= 0 ? plain > 1 ? 2 : 0 : below(d, 8) < 3 ? 0 : 1 + below(d, 3)), key = 0;
    bool minus = choose(d, 1, plain >= 0 ? plain == 3 : dice(d) & 1);
    if (kind == 0) key = choose(d, single ? 1u << 24 : UINT64_C(1) << 53, plain >= 0 ? (uint64_t)(plain == 1) : below(d, 4) ? below(d, (uint64_t)d->size * 4 + 4) : dice(d) >> (11 + below(d, 50))), v = (double)key;
    else if (kind == 1) { key = choose(d, 99999999, below(d, UINT64_C(1) << (1 + below(d, 26)))); double by = 10; for (uint64_t i = choose(d, 8, below(d, 4)); i; --i) by *= 10; v = (double)key / by; }
    else if (kind == 2) { uint64_t last = sizeof(odd) / sizeof(*odd) - 1; key = choose(d, last, plain >= 0 ? last - 1 - (uint64_t)(plain == 3 ? 0 : 0) : below(d, last + 1)); v = odd[key]; }
    else if (single) { uint32_t b = (uint32_t)(key = choose(d, UINT32_MAX, dice(d) >> 32)); float f; memcpy(&f, &b, 4); v = f; }
    else { key = choose(d, UINT64_MAX, dice(d)); memcpy(&v, &key, 8); }
    if (minus) v = -v;
    if (single) v = (double)(float)v;
    if (knob >= 0 && !(v >= lo && v <= hi) && lo <= hi) {   /* what falls outside is put inside, by the same choices */
        double size = isfinite(v) ? fabs(v) : 1;
        if (isfinite(lo) && isfinite(hi)) v = key % 7 == 0 ? lo : key % 7 == 1 ? hi : lo + (hi - lo) * ((double)(key % 1000) / 1000);
        else v = isfinite(lo) ? lo + size : hi - size;
        if (single) v = (double)(float)v;
    }
    if (knob >= 0) { d->flo[knob] = d->fhi[knob] = v; narrow(d); }
    return v;
}

/* ---- Characters and texts ---- */
static const char usual[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_.,:;/\\\"'()[]{}<>=+*&|!?#$%@^~`\t\n\r";
static uint32_t char_of(uint64_t i) {
    enum { FEW = sizeof usual - 1 };
    if (i < FEW) return (unsigned char)usual[i];
    if (i < 128) { uint32_t c = 128; for (uint64_t left = i - FEW + 1; left;) { --c; if (!c || !memchr(usual, (int)c, FEW)) --left; } return c; }
    return (uint32_t)(i < 0xD800 ? i : i + 0x800);
}
static uint64_t place_of(uint32_t c) {
    if (c < 128) { for (uint64_t i = 0; i < 128; ++i) if (char_of(i) == c) return i; }
    return c < 0xD800 ? c : c < 0xE000 ? 0 : c - 0x800;
}
static uint64_t some_char(ClackDraw *d) {
    static const uint32_t odd[] = {0, 0x7f, 0x80, 0xa0, 0xdf, 0xe9, 0x130, 0x131, 0x301, 0x3a3, 0x5d0, 0x200d, 0x202e, 0x2028, 0x6f22, 0xac00, 0xfeff, 0xfffd, 0xffff, 0x1f600, 0x1f468, 0x10ffff};
    if (d->plain >= 0) return d->plain == 2 ? 0x10F7FF : d->plain == 3 ? 127 : 0;
    uint64_t r = below(d, 20);
    return r < 13 ? below(d, r < 8 ? 26 : sizeof usual - 1) : r < 16 ? below(d, 128) : r < 19 ? place_of(odd[below(d, sizeof odd / sizeof *odd)]) : below(d, 0x10F800);
}
uint32_t clack_draw_char(ClackDraw *d) { return char_of(choose(d, 0x10F7FF, d->follow ? 0 : some_char(d))); }

ClackList clack_draw_list(ClackDraw *d, int knob, int64_t fixed) {
    ClackList l = {.lo = 0, .hi = INT64_MAX, .knob = knob};
    if (fixed >= 0) l.lo = l.hi = fixed;
    else if (knob >= 0) { if (d->lo[knob] > 0) l.lo = d->lo[knob] > INT32_MAX ? INT32_MAX : (int64_t)d->lo[knob]; if (d->hi[knob] < l.hi) l.hi = d->hi[knob] < 0 ? 0 : (int64_t)d->hi[knob]; if (l.lo > l.hi) l.lo = l.hi; }
    if (l.lo > 200000 && fixed < 0) l.lo = 200000;  /* `requires` will not admit it, and says so */
    if (!d->follow) {
        int64_t most = d->size >> (d->depth > 4 ? 4 : d->depth); if (most < 1) most = 1;
        uint64_t r = below(d, 12);
        l.plan = d->plain >= 0 ? d->plain == 0 ? 0 : d->plain == 1 ? 1 : 2 : r == 0 ? 0 : r == 1 ? 1 : (int64_t)below(d, (uint64_t)most + 1);
        if (d->plain < 0 && r == 2 && l.hi <= 256) l.plan = l.hi;
        if (l.lo > 0 && d->plain < 0 && r > 3) l.plan += l.lo;
        if (d->depth > 8) l.plan = 0;
    }
    ++d->depth;
    return l;
}
static void close_span(ClackDraw *d, ClackList *l) {
    Tape *t = &d->s->now;
    if (l->count && t->spans < SPANS && d->at > l->from) t->span[t->spans++] = (Span){l->from, d->at};
}
bool clack_draw_more(ClackDraw *d, ClackList *l) {
    close_span(d, l);
    l->from = d->at;
    bool more = l->count < l->lo || (l->count < l->hi && choose(d, 1, l->count < l->plan));
    if (more) ++l->count;
    else { --d->depth; settle(d, l->knob, l->count); }
    return more;
}
ClackString clack_draw_text(ClackDraw *d, int knob) {
    ClackString s = clack_str_new();
    const char *word = !d->follow && d->plain < 0 && d->s->text_count && !below(d, 5) ? d->s->texts[below(d, (uint64_t)d->s->text_count)] : NULL;
    ClackList l = clack_draw_list(d, -1, -1);
    if (knob >= 0) { l.lo = d->lo[knob] > 0 ? d->lo[knob] > 200000 ? 200000 : (int64_t)d->lo[knob] : 0; l.hi = d->hi[knob] < 0 ? 0 : d->hi[knob] > INT64_MAX ? INT64_MAX : (int64_t)d->hi[knob]; if (l.plan < l.lo) l.plan = l.lo; }
    if (word) l.plan = (int64_t)strlen(word) + (below(d, 4) ? 0 : (int64_t)below(d, 3));
    /* A length is one in bytes, and a character has up to four of them. */
    for (;;) {
        close_span(d, &l); l.from = d->at;
        l.count = (int64_t)s.len;
        if (!(l.count < l.lo || (l.count < l.hi && choose(d, 1, l.count < l.plan)))) break;
        uint64_t hint = d->follow ? 0 : word && *word ? *(const unsigned char *)word < 128 ? place_of((unsigned char)*word) : 0 : some_char(d);
        if (word && *word) ++word;
        clack_str_push_rune(&s, char_of(choose(d, l.hi - l.count < 4 ? 127 : 0x10F7FF, hint)));
        l.count = 1;
    }
    --d->depth;
    settle(d, knob, (clack_i128)s.len);
    return s;
}

struct ClackJson *clack_draw_json(ClackDraw *d) {
    uint64_t kind = clack_draw(d, 6, 3);
    if (kind == 0) return clack_json_null();
    if (kind == 1) return clack_json_bool(clack_draw(d, 1, 1) != 0);
    if (kind == 2) return clack_json_int((int64_t)clack_draw_int(d, INT64_MIN, INT64_MAX, -1));
    if (kind == 3) return clack_json_str(clack_draw_text(d, -1));
    if (kind == 4) { double v = clack_draw_float(d, false, -1); return clack_json_float(isfinite(v) ? v : 0.5); }
    ClackJson *all = kind == 5 ? clack_json_array() : clack_json_object();
    ClackList l = clack_draw_list(d, -1, -1);
    while (clack_draw_more(d, &l)) {
        if (kind == 5) { clack_json_array_push(all, clack_draw_json(d)); continue; }
        ClackString key = clack_draw_text(d, -1); clack_json_object_set(all, key, clack_draw_json(d)); clack_str_drop(&key);
    }
    return all;
}

/* ---- One case ---- */
#ifdef CLACK_FORKS
static sigjmp_buf refused, fallen;
static Shared *watched;
static pthread_t own_thread;
/* A process that crashes is written down by the system, which takes longer than all the rest: this one says itself what happened, and ends. */
static void on_signal(int sig) {
    if (pthread_equal(pthread_self(), own_thread)) {
        if (watched->phase == ADMIT) siglongjmp(refused, 1);
        if (watched->jump) siglongjmp(fallen, sig);
    }
    watched->sig = sig;
    _exit(134);
}
#endif
bool clack_draw_admit(ClackDraw *d, bool (*admits)(void **), void **args) {
    Shared *s = d->s;
    if (d->dry) return false;
    bool ok = true;
    s->phase = ADMIT;
#ifdef CLACK_FORKS
    if (admits) ok = !sigsetjmp(refused, 0) && admits(args);  /* a `requires` that cannot be worked out is not met */
#else
    if (admits) ok = admits(args);
#endif
    s->phase = ok ? RUN : MAKE;
    if (ok) ++s->accepted;
    return ok;
}
bool clack_draw_shows(ClackDraw *d) { return d->shows; }
void clack_draw_say(const char *name, ClackString shown) {
    size_t n = shown.len > 4000 ? 4000 : shown.len;
    printf("    %s = %.*s%s\n", name, (int)n, shown.data ? shown.data : "", n < shown.len ? " .." : "");
    fflush(stdout);
}
/* `clack test` leaves the function of a test out that is not to be run (clack_test_slice). */
static void not_in_here(const ClackCase *c) { fprintf(stderr, "error: this program was built without the test %s\n", c->name); exit(2); }
static int one(Shared *s, const ClackCase *c, bool follow, bool dry) {
    ClackDraw d = {.s = s, .of = c, .follow = follow, .dry = dry, .shows = s->mode == FINAL};
    uint64_t span = s->cases < 32 ? 32 : s->until ? 1024 : s->cases;
    d.plain = s->case_no < 4 ? (int)s->case_no : -1;
    d.size = 2 + (int)((s->case_no % span) * (s->until ? 62 : 38) / span);
    d.rng = mix(s->seed ^ mix(s->case_no + 1));
    s->now.n = s->now.spans = 0; s->phase = MAKE; s->ended = false; ++s->tick;
    for (int i = 0; i < c->knob_count; ++i) { d.lo[i] = c->knobs[i].lo; d.hi[i] = c->knobs[i].hi; d.flo[i] = -INFINITY; d.fhi[i] = INFINITY; }
    if (c->limit_count) narrow(&d);
    if (!c->run) not_in_here(c);
    int r = c->run(&d);
    s->phase = MAKE;
    return r;
}
/* The next one in order after what is on the tape; false when that was the last. */
static bool step(Shared *s) {
    uint32_t n = s->now.n;
    while (n && s->now.v[n - 1] == s->now.most[n - 1]) --n;
    if (!n) return false;
    memcpy(s->want, s->now.v, sizeof(uint64_t) * n); ++s->want[n - 1]; s->want_n = n;
    return true;
}
static bool countable(Shared *s, const ClackCase *c) {
    s->want_n = 0;
    for (uint64_t i = 0; i <= s->cases; ++i) {
        one(s, c, true, true);
        for (uint32_t k = 0; k < s->now.n; ++k) if (s->now.most[k] >= s->cases) return false;
        if (!step(s)) return true;
    }
    return false;
}

/* ---- Making a failure smaller ----
 * `best` is a tape that fails. Each candidate has fewer choices, or lower ones. The place in this search is in shared memory, too: a candidate
 * that fails as well ends the process, and the next process goes on from there. */
static bool shorter(const Tape *a, const Tape *b) {
    if (a->n != b->n) return a->n < b->n;
    for (uint32_t i = 0; i < a->n; ++i) if (a->v[i] != b->v[i]) return a->v[i] < b->v[i];
    return false;
}
static void without(Shared *s, uint32_t from, uint32_t to) {
    const Tape *b = &s->best;
    memcpy(s->want, b->v, sizeof(uint64_t) * from); memcpy(s->want + from, b->v + to, sizeof(uint64_t) * (b->n - to)); s->want_n = b->n - (to - from);
}
static bool candidate(Shared *s) {
    Tape *b = &s->best;
    for (;;) {
        uint32_t i = s->cut.at;
        switch (s->cut.pass) {
        case 0:  /* leave out one element of a list, the last ones first */
            if (i >= b->spans) break;
            s->cut.at++; { Span x = b->span[b->spans - 1 - i]; if (x.to > b->n) continue; without(s, x.from, x.to); } return true;
        case 1:  /* leave out some choices in a row */
            if (!s->cut.size) s->cut.size = b->n > 64 ? b->n / 2 : 8;
            if (i + s->cut.size > b->n) { if (s->cut.size > 1) { s->cut.size /= 2; s->cut.at = 0; continue; } break; }
            without(s, i, i + s->cut.size); s->cut.at += s->cut.size > 8 ? s->cut.size / 2 : 1; return true;
        case 2:  /* make what one element is made of as simple as can be */
            if (i >= b->spans) break;
            s->cut.at++; { Span x = b->span[i]; if (x.to > b->n) continue; memcpy(s->want, b->v, sizeof(uint64_t) * b->n); s->want_n = b->n; bool any = false;
                for (uint32_t k = x.from + 1; k < x.to; ++k) { any |= s->want[k] != 0; s->want[k] = 0; } if (!any) continue; } return true;
        case 3: case 4: {  /* lower one choice, by halves; then all that are the same at once */
            bool all = s->cut.pass == 4;
            if (i >= b->n) break;
            uint64_t v = b->v[i];
            bool first = true; for (uint32_t k = 0; all && k < i; ++k) first &= b->v[k] != v;
            bool twin = !all; for (uint32_t k = i + 1; all && k < b->n; ++k) twin |= b->v[k] == v;
            if (!v || !first || !twin || (s->cut.begun && s->cut.low >= v)) { s->cut.at++; s->cut.begun = false; continue; }
            uint64_t to = 0;
            if (!s->cut.begun) { s->cut.begun = true; s->cut.low = 0; }
            else to = s->cut.low + (v - s->cut.low) / 2;
            s->cut.low = to + 1;                    /* if it fails with this, v is that from now on, and nothing is left between */
            memcpy(s->want, b->v, sizeof(uint64_t) * b->n); s->want_n = b->n;
            for (uint32_t k = i; k < (all ? b->n : i + 1); ++k) if (b->v[k] == v) s->want[k] = to;
            return true; }
        case 5: case 6: {  /* give what one number has to a later one, for sums; exchange two, for order */
            uint32_t next = i + 1 + s->cut.size;
            if (i + 1 >= b->n) break;
            if (next >= b->n || s->cut.size > 6) { s->cut.at++; s->cut.size = 0; continue; }
            s->cut.size++;
            uint64_t x = b->v[i], y = b->v[next];
            if (!x || b->most[i] != b->most[next] || b->most[i] < 2) continue;
            if (s->cut.pass == 6 && x <= y) continue;
            memcpy(s->want, b->v, sizeof(uint64_t) * b->n); s->want_n = b->n;
            if (s->cut.pass == 6) { s->want[i] = y; s->want[next] = x; }
            else { uint64_t room = b->most[next] - y, moved = x < room ? x : room; if (!moved) continue; s->want[i] = x - moved; s->want[next] = y + moved; }
            return true; }
        case 7: {  /* a float that is 1e300, or any bits (clack_draw_float): a whole number instead, the lowest power of two that fails */
            if (i + 2 >= b->n) break;
            if (b->most[i] != 3 || b->most[i + 1] != 1 || b->v[i] < 2 || s->cut.size > 53) { s->cut.at++; s->cut.size = 0; continue; }
            memcpy(s->want, b->v, sizeof(uint64_t) * b->n); s->want_n = b->n;
            s->want[i] = 0; s->want[i + 2] = UINT64_C(1) << s->cut.size++;
            return true; }
        default:
            if (!s->cut.better) return false;
            s->cut.better = false; s->cut.pass = -1;
        }
        s->cut.pass++; s->cut.at = s->cut.size = 0; s->cut.begun = false; s->cut.low = 0;
    }
}
static void adopt(Shared *s) {
    while (s->now.n && !s->now.v[s->now.n - 1]) --s->now.n;  /* past the end every choice is 0 */
    if (s->mode == SHRINK && !shorter(&s->now, &s->best)) return;
    uint32_t was = s->best.n;
    s->best.n = s->now.n; s->best.spans = s->now.spans;
    memcpy(s->best.v, s->now.v, sizeof(uint64_t) * s->now.n); memcpy(s->best.most, s->now.most, sizeof(uint64_t) * s->now.n); memcpy(s->best.span, s->now.span, sizeof(Span) * s->now.spans);
    if (s->mode != SHRINK) return;
    ++s->steps; s->cut.better = true;
    if (s->cut.pass == 0 && s->cut.at) --s->cut.at;
    if (s->cut.pass == 1 && s->best.n < was && s->cut.at) --s->cut.at;
    if (s->cut.pass == 3 || s->cut.pass == 4) { s->cut.begun = s->best.n == was; if (s->cut.begun && s->cut.low) --s->cut.low; if (!s->cut.low) s->cut.begun = false; }
}

/* ---- Tokens: a tape as a word ---- */
static const char digits64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static ClackString token_of(const Tape *t, uint32_t shape) {
    ClackVec b = clack_vec_new(1);
#define BYTE(x) do { uint8_t b_ = (uint8_t)(x); clack_vec_push_raw(&b, &b_); } while (0)
    BYTE(shape); BYTE(shape >> 8); BYTE(shape >> 16);
    for (uint32_t i = 0; i < t->n; ++i) { uint64_t v = t->v[i]; while (v > 127) { BYTE(v | 128); v >>= 7; } BYTE(v); }
#undef BYTE
    ClackString s = clack_str_from_cstr("c1");
    for (size_t i = 0; i < b.len; i += 3) {
        uint32_t x = (uint32_t)b.data[i] << 16 | (i + 1 < b.len ? (uint32_t)b.data[i + 1] << 8 : 0) | (i + 2 < b.len ? b.data[i + 2] : 0);
        for (size_t k = 0; k < (b.len - i > 2 ? 4 : b.len - i + 1); ++k) clack_str_push_char(&s, digits64[x >> (18 - 6 * k) & 63]);
    }
    clack_vec_drop(&b);
    return s;
}
/* NULL, or what is wrong with it. */
static const char *read_token(Shared *s, const char *text, uint32_t shape) {
    static const char bad[] = "this is not a token that `clack test` printed";
    if (strncmp(text, "c1", 2)) return bad;
    uint32_t held = 0, seen = 0, n = 0; int bits = 0, shift = 0; uint64_t v = 0;
    for (text += 2; *text; ++text) {
        const char *at = strchr(digits64, *text);
        if (!at) return bad;
        held = held << 6 | (uint32_t)(at - digits64); bits += 6;
        if (bits < 8) continue;
        bits -= 8;
        uint32_t byte = held >> bits & 255;
        if (n < 3) { seen |= byte << (8 * n++); if (n == 3 && seen != (shape & 0xffffff)) return "this token is for other parameters: those of the test have changed since, or it is another test's"; continue; }
        v |= (uint64_t)(byte & 127) << shift; shift += 7;
        if (byte & 128) { if (shift > 63) return bad; continue; }
        if (s->want_n == TAPE) return bad;
        s->want[s->want_n++] = v; v = 0; shift = 0;
    }
    return n < 3 || shift ? bad : NULL;
}

/* ---- Arguments ---- */
/* The next argument from *at on: 'n' a name to look for, 's' a name to leave out, 'o' an option, 0 at the end. */
static char next_arg(const ClackTestArgs *t, int *at, const char **value) {
    static const char *const with_value[] = {"--test-threads", "--color", "--format", "--logfile", "--shuffle-seed", "-Z", "--cases", "--seed", "--fuzz", "--replay", "--clack-plan", "--clack-locks"};
    if (*at >= t->argc) return 0;
    const char *a = *value = t->argv[(*at)++];
    if (!strncmp(a, "--skip=", 7)) { *value = a + 7; return 's'; }
    if (!strcmp(a, "--skip") && *at < t->argc) { *value = t->argv[(*at)++]; return 's'; }
    if (a[0] != '-') return 'n';
    for (size_t i = 0; i < sizeof with_value / sizeof *with_value; ++i) if (!strcmp(a, with_value[i]) && *at < t->argc) { ++*at; break; }
    return 'o';
}
/* The value of `--name V` or `--name=V`; NULL when this is another option. */
static const char *value_of(const ClackTestArgs *t, int next, const char *a, const char *name) {
    size_t n = strlen(name);
    return strncmp(a, name, n) ? NULL : a[n] == '=' ? a + n + 1 : a[n] ? NULL : next <= t->argc && t->argv[next - 1] != a ? t->argv[next - 1] : "";
}
static bool number(const char *text, uint64_t *out) {
    char *end; errno = 0;
    unsigned long long v = strtoull(text, &end, 0);
    if (!*text || *text == '-' || *end || errno) return false;
    *out = v; return true;
}
ClackTestArgs clack_test_args(int argc, char **argv) {
    static const char *const no_matter[] = {"--color", "--format", "--logfile", "--shuffle", "--shuffle-seed", "--quiet", "--test", "--report-time", "-q", "-Z", "--"};
    ClackTestArgs t = {.argc = argc, .argv = argv};
    const char *a, *v;
    int at = 1;
    for (char kind; (kind = next_arg(&t, &at, &a));) {
        if (kind != 'o') continue;
        uint64_t *into = NULL;
        if (!strcmp(a, "--json")) t.json = true;
        else if (!strcmp(a, "--exact")) t.exact = true;
        else if (!strcmp(a, "--nocapture") || !strcmp(a, "--no-capture") || !strcmp(a, "--show-output")) t.loud = true;
        else if (!strcmp(a, "--list")) t.list = true;
        else if (!strcmp(a, "--ignored")) t.only_ignored = true;
        else if (!strcmp(a, "--include-ignored")) t.also_ignored = true;
        else if ((v = value_of(&t, at, a, "--replay"))) t.replay = v;
        else if ((v = value_of(&t, at, a, "--clack-plan"))) t.plan = v;
        else if ((v = value_of(&t, at, a, "--clack-locks"))) clack_test_locks = atoi(v);
        else if ((v = value_of(&t, at, a, "--cases"))) into = &t.cases;
        else if ((v = value_of(&t, at, a, "--fuzz"))) into = &t.fuzz;
        else if ((v = value_of(&t, at, a, "--test-threads"))) into = &t.threads;
        else if ((v = value_of(&t, at, a, "--seed"))) { into = &t.seed; t.seeded = true; }
        else {
            bool known = false;
            size_t len = strcspn(a, "=");
            for (size_t i = 0; i < sizeof no_matter / sizeof *no_matter; ++i) known |= strlen(no_matter[i]) == len && !strncmp(a, no_matter[i], len);
            if (known) continue;
            bool sim = !strncmp(a, "--schedules", 11) || !strncmp(a, "--preemptions", 13) || !strncmp(a, "--limit", 7);
            fprintf(stderr, sim ? "error: %s is for tests marked #[test(simulated)], and this program has none\n" : "error: a test program has no option %s\n", a);
            t.bad = true;
        }
        if (into && (!number(v, into) || (!*into && into != &t.seed))) { fprintf(stderr, "error: %.*s needs a number%s\n", (int)strcspn(a, "="), a, into == &t.seed ? "" : " from 1 on"); t.bad = true; }
    }
    return t;
}
int clack_test_takes(const ClackTestArgs *t, const char *path, bool ignored) {
    const char *a;
    int at = 1;
    bool named = false, found = false;
    for (char kind; (kind = next_arg(t, &at, &a));) {
        if (kind == 'o') continue;
        bool same = t->exact ? !strcmp(path, a) : strstr(path, a) != NULL;
        if (kind == 's' && same) return 0;
        if (kind == 'n') { named = true; found |= same; }
    }
    if ((named && !found) || (t->only_ignored && !ignored)) return 0;
    return ignored && !t->only_ignored && !t->also_ignored ? 2 : 1;
}

/* ---- What `clack test` says of each test ----
 * A file with a line for each thing it knows: `again COMMAND`, how the program was started; `same I CASES`, test I has not changed since it
 * passed; `skip I WHY`; `proved I`; `word I NUMBER` and `text I HEX`, what is in the code of the test. */
typedef struct { char *text; const char *again; const char **skip; int64_t *same; bool *proved; int n; } Plan;
static Plan read_plan(const char *path, int n) {
    Plan p = {.again = NULL, .n = n};
    p.skip = clack_calloc((size_t)n + 1, sizeof *p.skip); p.same = clack_calloc((size_t)n + 1, sizeof *p.same); p.proved = clack_calloc((size_t)n + 1, sizeof *p.proved);
    for (int i = 0; i < n; ++i) p.same[i] = -1;
#ifdef CLACK_FORKS
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) return p;
    fseek(f, 0, SEEK_END); long size = ftell(f); rewind(f);
    p.text = clack_calloc((size_t)(size < 0 ? 0 : size) + 1, 1);
    size_t got = fread(p.text, 1, (size_t)(size < 0 ? 0 : size), f); p.text[got] = 0; fclose(f);
    for (char *l = p.text; *l;) {
        char *end = strchr(l, '\n'), *rest; if (end) *end = 0;
        if (!strncmp(l, "again ", 6)) p.again = l + 6;
        else if (!strncmp(l, "same ", 5) || !strncmp(l, "skip ", 5)) { long i = strtol(l + 5, &rest, 10); if (i >= 0 && i < n) { if (l[1] == 'a') p.same[i] = strtoll(rest, NULL, 10); else p.skip[i] = rest + (*rest == ' '); } }
        else if (!strncmp(l, "proved ", 7)) { long i = strtol(l + 7, &rest, 10); if (i >= 0 && i < n) p.proved[i] = true; }
        if (!end) break;
        l = end + 1;
    }
#else
    (void)path;
#endif
    return p;
}
#ifdef CLACK_FORKS
static void read_words(Shared *s, const char *path, int id) {
    FILE *f = path ? fopen(path, "rb") : NULL;
    char line[512];
    while (f && fgets(line, sizeof line, f)) {
        bool text = !strncmp(line, "text ", 5); char *rest;
        if ((!text && strncmp(line, "word ", 5)) || strtol(line + 5, &rest, 10) != id) continue;
        if (!text) { if (s->word_count < WORDS) s->words[s->word_count++] = (int64_t)strtoull(rest, NULL, 10); continue; }
        if (s->text_count == TEXTS) continue;
        char *out = s->texts[s->text_count++]; int n = 0;
        for (rest += *rest == ' '; n < TEXT_CAP - 1; ++n) { unsigned b; if (sscanf(rest + 2 * n, "%2x", &b) != 1 || !b) break; out[n] = (char)b; }
    }
    if (f) fclose(f);
}

/* ---- The two processes of a test with parameters ---- */
#define NOTE "\001clack "  /* begins the last line of what a test prints: it is for the runner */
static int err_file = -1;                           /* what the cases write to stderr */
static int tape_file = -1;
/* After a fork the frameworks of a Mac refuse to work, and with them curl: then the program is started again instead. */
static bool must_start(void) {
#ifdef __APPLE__
    return dlsym(RTLD_DEFAULT, "CFRunLoopGetCurrent") != NULL;
#else
    return false;
#endif
}
static int scratch_file(void) {
    const char *dir = getenv("TMPDIR"); char path[PATH_MAX];
    if (snprintf(path, sizeof path, "%s/clack-test.XXXXXX", dir && *dir ? dir : "/tmp") >= (int)sizeof path) return -1;
    int fd = mkstemp(path);
    if (fd >= 0) unlink(path);
    return fd;
}
typedef struct { bool died, hung; int sig, code; } End;
/* The place of a panic, or another word for how a case ended: what makes two failures the same. */
static void read_err(char *out, size_t cap) {
    ssize_t n = pread(err_file, out, cap - 1, 0);
    out[n < 0 ? 0 : n] = 0;
}
static void place(const Shared *s, End e, char *out, size_t cap) {
    char err[8192]; read_err(err, sizeof err);
    char *at = strstr(err, ": panic: ");
    if (e.hung) snprintf(out, cap, "hung");
    else if (s->ended) snprintf(out, cap, s->panics ? "no panic" : "returned %d", s->status);
    else if (at) { *at = 0; char *line = strrchr(err, '\n'); snprintf(out, cap, "%s", line ? line + 1 : err); }
    else snprintf(out, cap, "signal %d code %d", e.sig, e.code);
}
static bool is_wrong(const Shared *s, const ClackCase *c, End e) {
    if (!e.died) return false;
    if (!s->panics) return true;
    if (s->ended || e.hung || e.code) return true;
    char err[8192]; read_err(err, sizeof err);
    return *c->panics && !strstr(err, c->panics);
}
static void work(Shared *s, const ClackCase *c) {
    pid_t parent = getppid();
    int last_signals[] = {SIGABRT, SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGTRAP};
    clack_test_waits = &s->tick; if (clack_test_locks >= 0) fcntl(clack_test_locks, F_SETFD, FD_CLOEXEC);
    watched = s; own_thread = pthread_self();
    for (size_t i = 0; i < sizeof last_signals / sizeof *last_signals; ++i) { struct sigaction a = {0}; a.sa_handler = on_signal; a.sa_flags = SA_NODEFER; sigaction(last_signals[i], &a, NULL); }
    if (s->mode != FINAL) {
        int none = open("/dev/null", O_WRONLY);
        if (none >= 0) { dup2(none, 1); close(none); }
        dup2(err_file, 2);
        setenv("CLACK_BACKTRACE", "0", 1);
    }
    for (;;) {
        bool follow = s->mode != SEARCH;
        if (s->mode == SEARCH) {
            if (!s->listed && !s->until) {          /* the first process finds out whether there are only a few inputs */
                s->listed = true;
                if (countable(s, c)) { s->listing = true; s->want_n = 0; s->now.n = 0; }
                s->case_no = 0;
            } else if (s->listing && s->again) { memcpy(s->want, s->now.v, sizeof(uint64_t) * s->now.n); s->want_n = s->now.n; }
            else if (s->listing && s->tried && !step(s)) { s->done = true; break; }
            s->again = false;
            if (s->until ? clack_time_monotonic_ns() >= s->until : !s->listing && s->accepted >= s->cases) { s->done = true; break; }
            if (!s->until && s->tried >= s->cases * TRIES) { s->done = s->too_few = true; break; }
            follow = s->listing;
        } else if (s->mode == SHRINK) {
            if (s->tries++ >= 20000 || clack_time_monotonic_ns() >= s->until || !candidate(s)) { s->done = true; break; }
        }
        struct stat st;
        if (s->mode != FINAL && !fstat(err_file, &st) && st.st_size && ftruncate(err_file, 0)) break;
        ++s->tried;
        int sig = s->jump ? sigsetjmp(fallen, 0) : 0;
        if (sig) {
            End e = {.died = true, .sig = sig};
            clack_kept = NULL; clack_half_done = clack_panicking = 0;
            s->phase = MAKE;
            if (s->mode == SHRINK) { char now[512]; if (is_wrong(s, c, e)) { place(s, e, now, sizeof now); if (!strcmp(now, s->first)) adopt(s); } continue; }
            if (is_wrong(s, c, e)) { s->sig = sig; _exit(134); }
            ++s->case_no; continue;
        }
        int r = one(s, c, follow, false);
        if (s->mode == SEARCH) ++s->case_no;
        if (r == NOT_ADMITTED) { if (s->mode >= PROBE) { s->done = true; break; } continue; }
        s->ended = true; s->status = r;
        if (r != WENT_WELL || s->panics) { fflush(NULL); _exit(r ? r & 255 : 0); }
        if (s->mode >= PROBE) { s->done = true; break; }
        if (getppid() != parent) _exit(0);          /* nobody waits for it any more */
    }
    fflush(NULL);
    _exit(0);
}
/* Runs a worker until it ends. `limit`: how long one case may take. */
static End watch(Shared *s, const ClackCase *c, char *self, int64_t limit) {
    End e = {.died = true};
    int gone[2];
    s->done = false; s->sig = 0;
    fflush(NULL);
    if (pipe(gone)) { fprintf(stderr, "clack: no pipe for a test: %s\n", strerror(errno)); exit(1); }
    fcntl(gone[0], F_SETFD, FD_CLOEXEC);
    pid_t pid = fork();
    if (pid < 0) { fprintf(stderr, "clack: cannot start a process for a test: %s\n", strerror(errno)); exit(1); }
    if (!pid) {
        close(gone[0]);
        if (must_start()) {
            char id[16], tape[16], err[16], locks[16];
            snprintf(id, sizeof id, "%d", s->id); snprintf(tape, sizeof tape, "%d", tape_file); snprintf(err, sizeof err, "%d", err_file); snprintf(locks, sizeof locks, "%d", clack_test_locks);
            char *args[] = {self, "--clack-worker", id, tape, err, locks, NULL};
            fcntl(gone[1], F_SETFD, FD_CLOEXEC);    /* it says no more than that it began; what follows is seen by asking */
            execvp(self, args); _exit(127);
        }
        fcntl(gone[1], F_SETFD, FD_CLOEXEC);
        work(s, c);
    }
    close(gone[1]);
    uint64_t seen = s->tick; int64_t since = clack_time_monotonic_ns(); int how = 0, wait = 200;
    struct pollfd p = {gone[0], POLLIN, 0};
    for (bool open = true;;) {
        if (poll(&p, open ? 1 : 0, open ? wait : 2) > 0) open = false;
        pid_t got = waitpid(pid, &how, open ? WNOHANG : WNOHANG);
        if (got == pid || (got < 0 && errno != EINTR)) break;
        int64_t now = clack_time_monotonic_ns();
        if (s->tick != seen) { seen = s->tick; since = now; }
        else if (now - since > limit) { kill(pid, SIGKILL); while (waitpid(pid, &how, 0) < 0 && errno == EINTR) {} e.hung = true; break; }
    }
    close(gone[0]);
    e.sig = s->sig ? s->sig : WIFSIGNALED(how) ? WTERMSIG(how) : 0; e.code = WIFEXITED(how) && !e.sig ? WEXITSTATUS(how) : 0;
    e.died = e.hung || e.sig || !s->done;
    return e;
}
static bool with_files(void) {
    tape_file = scratch_file(); err_file = scratch_file();
    if (err_file >= 0) fcntl(err_file, F_SETFL, O_APPEND);
    return tape_file >= 0 && err_file >= 0 && !ftruncate(tape_file, sizeof(Shared));
}
static Shared *shared(void) { Shared *s = mmap(NULL, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED, tape_file, 0); return s == MAP_FAILED ? NULL : s; }

static int run_given(const ClackTestArgs *asked, const ClackCase *c, int id, const char *again) {
    enum { SECOND = 1000000000 };
    if (!with_files()) { fprintf(stderr, "clack: no temporary file for a test: %s\n", strerror(errno)); return 1; }
    Shared *s = shared();
    if (!s) { fprintf(stderr, "clack: no memory for a test: %s\n", strerror(errno)); return 1; }
    s->id = id; s->panics = c->panics != NULL; s->cases = asked->cases ? asked->cases : DEFAULT_CASES;
    s->seed = asked->seeded ? asked->seed : asked->fuzz ? (uint64_t)clack_time_monotonic_ns() ^ (uint64_t)getpid() << 32 : c->shape;
    if (!asked->replay) read_words(s, asked->plan, id);
    if (!again) again = "";
    char now[512]; End e;
    if (asked->replay) {
        const char *bad = read_token(s, asked->replay, c->shape);
        if (bad) { fprintf(stderr, "error: --replay: %s\n", bad); return 2; }
        s->mode = FINAL; s->case_no = 5;
        printf("  with\n"); fflush(stdout);
        e = watch(s, c, asked->argv[0], (int64_t)60 * SECOND);
        if (e.hung) fprintf(stderr, "it did not come to an end in 60 s\n");
        if (s->done && !s->ended) fprintf(stderr, "`requires` of the test does not admit this input any more\n");
        bool wrong = c->panics ? s->ended || (s->done && !s->ended) : e.died || (s->done && !s->ended);
        printf(NOTE "1\n"); fflush(stdout);
        return !wrong ? 0 : e.code && e.code < 126 ? e.code : 1;
    }
    s->until = asked->fuzz ? clack_time_monotonic_ns() + (int64_t)asked->fuzz * SECOND : 0;
    s->jump = s->panics;
    for (;;) {
        e = watch(s, c, asked->argv[0], (int64_t)60 * SECOND);
        if (!e.died) break;
        if (is_wrong(s, c, e)) {
            if (!s->jump) break;
            s->jump = false; s->again = true;       /* perhaps because of what a case before it left as it was when it panicked: from now on each has its own process */
            if (s->tried) --s->tried;
            if (s->accepted) --s->accepted;
            if (s->ended) --s->case_no;
        } else if (!s->ended) ++s->case_no;
    }
    if (!e.died) {
        if (s->too_few || (s->done && !s->accepted)) {
            printf("  only %llu of %llu made inputs met `requires`, and %llu are wanted: this says nothing about the test.\n  Take what `requires` asks for as a type or a value that is worked out from the parameters, or ask for less with --cases.\n",
                   (unsigned long long)s->accepted, (unsigned long long)s->tried, (unsigned long long)(s->listing ? 1 : s->cases));
            printf(NOTE "0 few\n"); fflush(stdout);
            return 1;
        }
        printf(NOTE "%llu%s\n", (unsigned long long)s->accepted, s->listing ? " all" : ""); fflush(stdout);
        return 0;
    }
    if (s->phase == MAKE && !s->ended) printf("  while the input was made, before the test itself ran\n");
    unsigned long long found = s->accepted; bool listing = s->listing;
    s->mode = SEARCH; adopt(s);
    place(s, e, s->first, sizeof s->first);
    End f; bool alone;
    Tape *kept = clack_alloc(sizeof *kept); *kept = s->best;
    /* First all in one process, which is fast. If what comes out does not fail alone, something was left behind in there: then again, each on its own. */
    for (s->jump = true;; s->jump = false) {
        s->best = *kept; s->steps = 0; memset(&s->cut, 0, sizeof s->cut);
        s->mode = SHRINK; s->until = clack_time_monotonic_ns() + (int64_t)20 * SECOND;
        for (s->tries = 0;;) {
            f = watch(s, c, asked->argv[0], e.hung ? 2 * SECOND : (int64_t)10 * SECOND);
            if (!f.died) break;
            if (!is_wrong(s, c, f)) continue;
            place(s, f, now, sizeof now);
            if (!strcmp(s->first, now)) adopt(s);
        }
        s->mode = FINAL; s->case_no = 5; s->want_n = s->best.n; memcpy(s->want, s->best.v, sizeof(uint64_t) * s->best.n);
        if (s->jump) {
            s->jump = false; s->mode = PROBE;
            f = watch(s, c, asked->argv[0], e.hung ? 2 * SECOND : (int64_t)60 * SECOND);
            s->mode = FINAL;
            if (!is_wrong(s, c, f)) continue;
        }
        break;
    }
    clack_free(kept);
    ClackString token = token_of(&s->best, c->shape);
    printf("  %s %llu", listing ? "input" : "case", found);
    if (!asked->fuzz && !listing) printf(" of %llu", (unsigned long long)s->cases);
    if (s->steps) printf(", made smaller in %llu step%s", (unsigned long long)s->steps, s->steps == 1 ? "" : "s");
    printf(":\n"); fflush(stdout);
    f = watch(s, c, asked->argv[0], e.hung ? 2 * SECOND : (int64_t)60 * SECOND);
    alone = c->panics ? s->ended || (f.died && is_wrong(s, c, f)) : f.died;
    if (f.hung) printf("  it does not come to an end\n");
    else if (s->ended && c->panics) printf("  it did not panic\n");
    else if (!s->ended && !f.sig && f.died) printf("  it ended the program with code %d\n", f.code);
    else if (f.sig && f.sig != SIGABRT) printf("  it was ended by signal %d (%s)\n", f.sig, strsignal(f.sig));
    if (alone) printf("  again: %s%s --exact --replay %.*s\n", again, c->name, (int)token.len, token.data);
    else printf("  this input alone does not fail: something that the cases before it left behind is part of it.\n  again: %s%s --exact --seed %llu --cases %llu\n", again, c->name, (unsigned long long)s->seed, (unsigned long long)s->cases);
    printf(NOTE "%llu %.*s\n", found, alone ? (int)token.len : 0, token.data); fflush(stdout);
    clack_str_drop(&token);
    return !s->ended && f.code > 0 && f.code < 126 ? f.code : 1;
}

/* ---- All tests, side by side, reported in order ---- */
typedef struct { pid_t pid; int fd[2]; ClackString said[2]; int64_t began, ns; int status; bool begun, over; } Job;
static bool begin(Job *j, char **args) {
    int out[2], err[2];
    if (pipe(out)) return false;
    if (pipe(err)) { close(out[0]); close(out[1]); return false; }
    int all[] = {out[0], out[1], err[0], err[1]};
    for (int i = 0; i < 4; ++i) fcntl(all[i], F_SETFD, FD_CLOEXEC);
    j->began = clack_time_monotonic_ns();
    j->pid = fork();
    if (!j->pid) { dup2(out[1], 1); dup2(err[1], 2); signal(SIGPIPE, SIG_DFL); execvp(args[0], args); _exit(127); }
    close(out[1]); close(err[1]);
    j->fd[0] = out[0]; j->fd[1] = err[0]; j->begun = true;
    if (j->pid < 0) { close(out[0]); close(err[0]); return false; }
    return true;
}
static void read_jobs(Job *jobs, const int *order, int from, int to) {
    struct pollfd p[256]; int who[256], n = 0;
    for (int k = from; k < to; ++k) { Job *j = &jobs[order[k]]; if (j->begun && !j->over) for (int e = 0; e < 2; ++e) if (j->fd[e] >= 0 && n < 256) { p[n] = (struct pollfd){j->fd[e], POLLIN, 0}; who[n++] = order[k] * 2 + e; } }
    if (n && poll(p, (nfds_t)n, -1) < 0) return;
    for (int i = 0; i < n; ++i) if (p[i].revents) {
        Job *j = &jobs[who[i] / 2]; int e = who[i] & 1; char buf[16384];
        ssize_t got = read(j->fd[e], buf, sizeof buf);
        if (got < 0 && errno == EINTR) continue;
        if (got > 0) { clack_str_push_len(&j->said[e], buf, (size_t)got); continue; }
        close(j->fd[e]); j->fd[e] = -1;
        if (j->fd[0] >= 0 || j->fd[1] >= 0) continue;
        while (waitpid(j->pid, &j->status, 0) < 0 && errno == EINTR) {}
        j->ns = clack_time_monotonic_ns() - j->began; j->over = true;
    }
}
#endif

static void json_text(ClackString s) {
    putchar('"');
    for (size_t i = 0; i < s.len; ++i) {
        unsigned char c = (unsigned char)s.data[i];
        if (c == '"' || c == '\\') printf("\\%c", c); else if (c == '\n') printf("\\n"); else if (c < 32 || c == 127) printf("\\u%04x", c); else putchar(c);
    }
    putchar('"');
}
typedef struct { ClackString out, err; int64_t ns; int code; bool ok; char note[24]; const char *token; } Result;
/* The last line is for the runner; the rest is what the test printed. */
static void take_note(Result *r) {
    static const char mark[] = "\001clack ";
    for (size_t i = r->out.len; i-- > 0;) if (r->out.data[i] == 1 && r->out.len - i > sizeof mark && !memcmp(r->out.data + i, mark, sizeof mark - 1)) {
        char *at = r->out.data + i + sizeof mark - 1, *end = memchr(at, '\n', r->out.len - (size_t)(at - r->out.data)); if (!end) return;
        *end = 0; char *space = strchr(at, ' '); if (space) *space = 0;
        snprintf(r->note, sizeof r->note, "%s%s", at, space && !strcmp(space + 1, "all") ? " all" : "");
        if (space && space[1] == 'c') r->token = space + 1;
        r->out.len = i; return;
    }
}

bool clack_check_sim_asked = false; bool (*clack_check_sim_takes)(const char *name) = NULL;  /* with a value each: without one a C compiler may make a common symbol, which Clack's own linker does not take */
int clack_check_main(int argc, char **argv, const ClackCase *cases, int count) {
#ifdef CLACK_FORKS
    if (argc == 6 && !strcmp(argv[1], "--clack-worker")) {
        int id = atoi(argv[2]); tape_file = atoi(argv[3]); err_file = atoi(argv[4]); clack_test_locks = atoi(argv[5]);
        Shared *s = shared();
        if (!s || id < 0 || id >= count) return 2;
        fcntl(tape_file, F_SETFD, FD_CLOEXEC); fcntl(err_file, F_SETFD, FD_CLOEXEC);
        work(s, &cases[id]);
    }
#endif
    if (argc >= 3 && !strcmp(argv[1], "--clack-test-id")) {
        int id = atoi(argv[2]);
        if (id < 0 || id >= count) return 2;
#ifdef __wasm__
        clack_w_test_begins(argv[2]);
#endif
#ifdef CLACK_FORKS
        if (!cases[id].given && argc >= 5 && !strcmp(argv[3], "--clack-locks")) { clack_test_locks = atoi(argv[4]); fcntl(clack_test_locks, F_SETFD, FD_CLOEXEC); }
#endif
        if (!cases[id].run) not_in_here(&cases[id]);
        if (!cases[id].given) return cases[id].run(NULL);
#ifdef CLACK_FORKS
        char **rest = argv + 2; char *self = argv[0]; rest[0] = self;  /* the options that are for it follow */
        ClackTestArgs own = clack_test_args(argc - 2, rest);
        Plan plan = read_plan(own.plan, count);
        return run_given(&own, &cases[id], id, plan.again);
#else
        fputs("a test with parameters runs on a Unix system only\n", stderr); return 1;
#endif
    }
    const char *mode = getenv("CLACK_TEST_JSON");
    ClackTestArgs asked = clack_test_args(argc, argv);
    if (asked.bad) return 2;
    asked.json |= mode && !strcmp(mode, "1");
    if (asked.list && asked.json) {
        int n = 0; printf("{\"schema_version\":\"1.0.0\",\"tests\":[");
        for (int i = 0; i < count; ++i) if (clack_test_takes(&asked, cases[i].name, cases[i].ignored)) printf("%s{\"name\":\"%s\",\"status\":\"LISTED\",\"duration_ns\":0}", n++ ? "," : "", cases[i].name);
        printf("],\"passed\":0,\"failed\":0,\"unchanged\":0}\n"); return 0;
    }
    if (asked.list) { for (int i = 0; i < count; ++i) if (clack_test_takes(&asked, cases[i].name, cases[i].ignored)) printf("%s: test\n", cases[i].name); return 0; }
    Plan plan = read_plan(asked.plan, count);
    int *order = clack_calloc((size_t)count + 1, sizeof *order), n = 0, chosen = 0, given = 0;
    int passed = 0, failed = 0, ignored = 0, same = 0, proved = 0, skipped = 0, shown = 0, code = 0;
    int *takes = clack_calloc((size_t)count + 1, sizeof *takes);
    for (int i = 0; i < count; ++i) {
        takes[i] = clack_test_takes(&asked, cases[i].name, cases[i].ignored);
        if (takes[i] && clack_check_sim_takes && !clack_check_sim_takes(cases[i].name)) takes[i] = 0;  /* a token is for one test */
        if (takes[i] == 1 && asked.fuzz && !cases[i].given) takes[i] = 0;  /* there is nothing to look for in it */
        if (takes[i] == 1) { ++chosen; given += cases[i].given; if (plan.same[i] < 0 && !plan.skip[i] && !plan.proved[i]) order[n++] = i; }
    }
    if (asked.replay && (chosen != 1 || given != 1)) { fprintf(stderr, "error: --replay is for one test that has parameters; name it, with --exact\n"); return 2; }
    if (asked.json) printf("{\"schema_version\":\"1.0.0\",\"tests\":[");
#ifdef CLACK_FORKS
    Job *jobs = clack_calloc((size_t)count + 1, sizeof *jobs);
    long cores = asked.threads ? (long)asked.threads : sysconf(_SC_NPROCESSORS_ONLN);
    int most = cores < 1 ? 1 : cores > 64 ? 64 : (int)cores, next = 0;
#endif
    char numbers[5][24]; char *options[24]; int option_count = 0;
    options[option_count++] = argv[0]; options[option_count++] = "--clack-test-id"; int id_at = option_count++;
#ifdef CLACK_FORKS
    int locks = n > 1 ? scratch_file() : -1;
    if (locks >= 0) { snprintf(numbers[4], 24, "%d", locks); options[option_count++] = "--clack-locks"; options[option_count++] = numbers[4]; }
#endif
    if (asked.cases) { snprintf(numbers[0], 24, "%llu", (unsigned long long)asked.cases); options[option_count++] = "--cases"; options[option_count++] = numbers[0]; }
    if (asked.seeded) { snprintf(numbers[1], 24, "%llu", (unsigned long long)asked.seed); options[option_count++] = "--seed"; options[option_count++] = numbers[1]; }
    if (asked.fuzz) { snprintf(numbers[2], 24, "%llu", (unsigned long long)asked.fuzz); options[option_count++] = "--fuzz"; options[option_count++] = numbers[2]; }
    if (asked.replay) { options[option_count++] = "--replay"; options[option_count++] = (char *)asked.replay; }
    if (asked.plan) { options[option_count++] = "--clack-plan"; options[option_count++] = (char *)asked.plan; }
    options[option_count] = NULL;
    char results_path[4096]; FILE *results = NULL;
    if (asked.plan && snprintf(results_path, sizeof results_path, "%s.done", asked.plan) < (int)sizeof results_path) results = fopen(results_path, "wb");
    for (int i = 0, k = 0; i < count; ++i) {
        const ClackCase *c = &cases[i];
        if (!takes[i]) continue;
        const char *word = takes[i] == 2 ? "IGNORED" : plan.proved[i] ? "PROVED" : plan.skip[i] ? "SKIPPED" : plan.same[i] >= 0 ? "PASS" : NULL;
        if (word) {
            ignored += takes[i] == 2; if (takes[i] == 1) { proved += plan.proved[i]; skipped += !plan.proved[i] && plan.skip[i]; if (!plan.proved[i] && !plan.skip[i]) { ++same; ++passed; } }
            if (asked.json) { printf("%s{\"name\":\"%s\",\"status\":\"%s\",\"duration_ns\":0", shown++ ? "," : "", c->name, word); if (*word == 'P' && word[1] == 'A') printf(",\"unchanged\":true"); if (*word == 'S') { printf(",\"why\":"); ClackString why = clack_str_from_cstr(plan.skip[i]); json_text(why); clack_str_drop(&why); } putchar('}'); }
            else if (*word == 'S') printf("SKIPPED %s: %s\n", c->name, plan.skip[i]);
            else if (*word != 'P' || word[1] != 'A') printf("%s %s\n", word, c->name);
            continue;
        }
        Result r = {0};
#ifdef CLACK_FORKS
        Job *j = &jobs[i];
        while (!j->over) {
            for (; next < n; ++next) {
                int running = 0; bool one_alone = false;
                for (int q = 0; q < next; ++q) { Job *o = &jobs[order[q]]; if (o->begun && !o->over) { ++running; one_alone |= cases[order[q]].alone; } }
                if (running >= most || (running && (one_alone || cases[order[next]].alone))) break;
                char id[16]; snprintf(id, sizeof id, "%d", order[next]); options[id_at] = id;
                fflush(NULL);
                if (!begin(&jobs[order[next]], options)) { if (running) break; fprintf(stderr, "clack: cannot start a test: %s\n", strerror(errno)); return 1; }
            }
            read_jobs(jobs, order, 0, next);
        }
        ++k;
        r = (Result){.out = j->said[0], .err = j->said[1], .ns = j->ns, .code = WIFEXITED(j->status) ? WEXITSTATUS(j->status) : 128 + WTERMSIG(j->status)};
#else
        ClackVec args = clack_vec_new(sizeof(ClackString));
        char id[16]; snprintf(id, sizeof id, "%d", i); options[id_at] = id; (void)k; (void)n; (void)order;
        for (int q = 1; q < option_count; ++q) { ClackString s = clack_str_from_cstr(options[q]); clack_vec_push_raw(&args, &s); }
        int64_t start = clack_time_monotonic_ns();
        ClackCmdOutput done = clack_proc_run(clack_str_from_cstr(argv[0]), args, clack_str_new());
        r = (Result){.out = done.stdout_str, .err = done.stderr_str, .ns = clack_time_monotonic_ns() - start, .code = done.exit_code ? (int)done.exit_code : !done.ok};
#endif
        take_note(&r);
        r.ok = !r.code;
        if (c->panics && !c->given) {
            ClackString said = clack_str_from_cstr(c->panics);
            r.ok = !r.ok && (!said.len || clack_str_contains(r.err, said));
            clack_str_drop(&said);
        }
        if (r.ok) { ++passed; if (results) fprintf(results, "%d %s\n", i, *r.note ? r.note : "0"); }
        else { ++failed; code = !c->panics && r.code > 0 && r.code < 126 ? r.code : 1; }
        bool all = strstr(r.note, " all") != NULL; unsigned long long tried = strtoull(r.note, NULL, 10);
        if (asked.json) {
            printf("%s{\"name\":\"%s\",\"status\":\"%s\",\"duration_ns\":%lld", shown++ ? "," : "", c->name, r.ok ? "PASS" : "FAIL", (long long)r.ns);
            if (c->given) printf(",\"cases\":%llu", tried);
            if (all) printf(",\"every_input\":true");
            if (!r.ok) { if (r.token) printf(",\"replay\":\"%s\"", r.token); printf(",\"output\":"); json_text(r.out); printf(",\"errors\":"); json_text(r.err); }
            if (c->simulated && r.ok && clack_check_sim_asked) { printf(",\"simulation\":"); json_text(r.out); }
            else if (c->simulated && !r.ok) { printf(",\"simulation\":"); json_text(r.err); }
            putchar('}');
        } else {
            printf("%s %s (%lld ns", r.ok ? "PASS" : "FAIL", c->name, (long long)r.ns);
            if (r.ok && c->given) printf(all ? ", all %llu inputs" : ", %llu cases", tried);
            printf(")\n");
            if ((!r.ok || asked.loud || (c->simulated && clack_check_sim_asked)) && r.out.len) clack_io_print(r.out);
            clack_io_flush(); fflush(stdout);  /* in order, and what is slow or hangs is seen at once */
            if ((!r.ok || asked.loud) && r.err.len) clack_io_eprintln(r.err);
        }
        clack_str_drop(&r.out); clack_str_drop(&r.err);
    }
    if (results) fclose(results);
    if (asked.json) printf("],\"passed\":%d,\"failed\":%d,\"unchanged\":%d}\n", passed, failed, same);
    else {
        printf("%d passed; %d failed", passed, failed);
        if (ignored) printf("; %d ignored", ignored);
        if (proved) printf("; %d proved", proved);
        if (skipped) printf("; %d skipped", skipped);
        if (same) printf(" (%d unchanged, not run again)", same);
        putchar('\n');
    }
    return passed + failed == 1 ? code : failed != 0;  /* the only test that ran may have ended the program with a code of its own */
}

/* ---- Benchmarks ----
 * `--clack-bench I WARM SAMPLE COUNT`: benchmark I, warmed up for WARM ns; then COUNT lines, each with how often it ran and how many ns that
 * took, about SAMPLE each. With 0 for COUNT one line, and how often one run asks for memory, and for how much. What it all means is worked
 * out by `clack bench` (compiler/benchrun.c). */
static uint64_t asked_times, asked_bytes;
#if defined(__APPLE__)
static void count_one(uint32_t type, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t result, uint32_t skip) {
    (void)a; (void)result; (void)skip;
    if (type & 2) { ++asked_times; asked_bytes += type & 4 ? c : b; }
}
typedef void (*Logger)(uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t);
static bool counts(bool on) {
    Logger *at = (Logger *)dlsym(RTLD_DEFAULT, "malloc_logger");
    if (at) *at = on ? count_one : NULL;
    return at != NULL;
}
#elif defined(__GLIBC__)
extern void *__libc_malloc(size_t); extern void *__libc_calloc(size_t, size_t); extern void *__libc_realloc(void *, size_t);
static bool counting;
void *malloc(size_t n) { if (counting) { ++asked_times; asked_bytes += n; } return __libc_malloc(n); }
void *calloc(size_t n, size_t m) { if (counting) { ++asked_times; asked_bytes += n * m; } return __libc_calloc(n, m); }
void *realloc(void *p, size_t n) { if (counting) { ++asked_times; asked_bytes += n; } return __libc_realloc(p, n); }
static bool counts(bool on) { counting = on; return true; }
#else
static bool counts(bool on) { (void)on; return false; }
#endif
static int64_t time_of(const ClackBench *b, uint64_t n) { int64_t t = clack_time_monotonic_ns(); b->run(n); return clack_time_monotonic_ns() - t; }
int clack_bench_main(int argc, char **argv, const ClackBench *benches, int count) {
    if (argc == 2 && !strcmp(argv[1], "--list")) { for (int i = 0; i < count; ++i) printf("%s\n", benches[i].name); return 0; }
    bool one_of = argc == 6 && !strcmp(argv[1], "--clack-bench");
    for (int i = one_of ? atoi(argv[2]) : 0; i >= 0 && i < count; ++i) {
        const ClackBench *b = &benches[i];
        int64_t warm = one_of ? atoll(argv[3]) : 50000000, sample = one_of ? atoll(argv[4]) : 2000000, spent = 0;
        int samples = one_of ? atoi(argv[5]) : 31;
        uint64_t n = 1; double each = 0;
        if (one_of && samples <= 0) {
            printf("1 %lld\n", (long long)time_of(b, 1));
            bool known = counts(true);
            if (known) { asked_times = asked_bytes = 0; b->run(1); uint64_t times = asked_times, bytes = asked_bytes; counts(false); printf("memory %llu %llu\n", (unsigned long long)times, (unsigned long long)bytes); }
            return 0;
        }
        for (;;) {  /* ever more runs, until it is warm and known how long one takes */
            int64_t t = time_of(b, n); spent += t; each = (double)t / (double)n;
            if (spent >= warm && (t >= sample / 4 || t >= 1000000)) break;
            if (t < sample) n *= 2;
        }
        double want = each > 0 ? (double)sample / each : (double)n;
        n = want < 1 ? 1 : want > 1e15 ? (uint64_t)1e15 : (uint64_t)want;
        int64_t *ns = clack_calloc((size_t)samples + 1, sizeof *ns);
        int had = 0;
        if (n == 1 && spent == (int64_t)each && spent >= sample) ns[had++] = spent;  /* one run is long, and the first is as good as any */
        for (int k = had; k < samples; ++k) ns[k] = time_of(b, n);
        if (one_of) {
            for (int k = 0; k < samples; ++k) printf("%llu %lld\n", (unsigned long long)n, (long long)ns[k]);
            clack_free(ns); return 0;
        }
        for (int k = 1; k < samples; ++k) for (int q = k; q && ns[q] < ns[q - 1]; --q) { int64_t x = ns[q]; ns[q] = ns[q - 1]; ns[q - 1] = x; }
        printf("%s: median %.2f ns\n", b->name, (double)ns[samples / 2] / (double)n);
        clack_free(ns);
    }
    return 0;
}
