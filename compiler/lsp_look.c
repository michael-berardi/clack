/* Runs a check in a child of the language server, and writes down what it found.
 *
 * The compiler was made for one run: it keeps names in static tables, and leaves its memory to the end of the process. A fork gives every
 * check a fresh copy of all that, a few hundred microseconds after it was asked for, with the unsaved texts already in its memory. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE
#endif
#include "lsp.h"
#include "slice.h"
#include "package.h"
#include <errno.h>
#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libproc.h>
#endif

enum { MOST_SECONDS = 300 };

void put_num(StrBuf *b, uint32_t n) { char c[4]; memcpy(c, &n, 4); sb_push_len(b, c, 4); }
void put_text(StrBuf *b, const char *s) { size_t n = s ? strlen(s) : 0; put_num(b, (uint32_t)n); sb_push_len(b, s ? s : "", n + 1); }
uint32_t get_num(Reader *r) {
    uint32_t n = 0;
    if (r->bad || r->end - r->at < 4) { r->bad = true; return 0; }
    memcpy(&n, r->at, 4); r->at += 4; return n;
}
const char *get_text(Reader *r) {
    uint32_t n = get_num(r); const char *s = r->at;
    if (r->bad || (size_t)(r->end - r->at) < (size_t)n + 1 || s[n]) { r->bad = true; return ""; }
    r->at += n + 1; return s;
}

/* ---- what generic.c tells ---- */
typedef struct Told { Span at; const TypeExpr *type; const char *name; } Told;
typedef struct Meant { Span at; const Item *fn; } Meant;
static struct { Told *types; int type_count, type_cap; Meant *calls; int call_count, call_cap; } told;
static void *more(void *old, int *cap, size_t width) {
    *cap = *cap ? 2 * *cap : 1024;
    void *p = realloc(old, (size_t)*cap * width);
    if (!p) _exit(71);
    return p;
}
static void on_type(Span at, const TypeExpr *t, const char *name) {
    if (told.type_count == told.type_cap) told.types = more(told.types, &told.type_cap, sizeof(Told));
    told.types[told.type_count++] = (Told){at, t, name};
}
static void on_call(Span at, const Item *fn) {
    if (told.call_count == told.call_cap) told.calls = more(told.calls, &told.call_cap, sizeof(Meant));
    told.calls[told.call_count++] = (Meant){at, fn};
}

/* ---- a type in the words of the program ---- */
typedef struct Known { const char *name; const Item *item; } Known;
static struct { Known *v; size_t mask; const SourceSet *ss; } known;
static size_t hash(const char *s) { uint64_t h = 1469598103934665603u; for (; *s; ++s) h = (h ^ (unsigned char)*s) * 1099511628211u; return (size_t)(h ^ h >> 29); }
static void know(const Item *it) {
    if (!it->name) return;
    size_t at = hash(it->name) & known.mask;
    while (known.v[at].name) { if (!strcmp(known.v[at].name, it->name)) return; at = (at + 1) & known.mask; }
    known.v[at] = (Known){it->name, it};
}
static int count_types(Item *const *items, int n) {
    int all = 0;
    for (int i = 0; i < n; ++i) {
        if (!items[i]) continue;
        if (items[i]->kind == ITEM_MOD) all += count_types(items[i]->mod_items, items[i]->mod_item_count);
        all += items[i]->kind == ITEM_STRUCT || items[i]->kind == ITEM_ENUM || items[i]->kind == ITEM_TRAIT;
    }
    return all;
}
static void know_types(Item *const *items, int n) {
    for (int i = 0; i < n; ++i) {
        if (!items[i]) continue;
        if (items[i]->kind == ITEM_MOD) know_types(items[i]->mod_items, items[i]->mod_item_count);
        if (items[i]->kind == ITEM_STRUCT || items[i]->kind == ITEM_ENUM || items[i]->kind == ITEM_TRAIT) know(items[i]);
    }
}
static const Item *known_type(const char *name) {
    for (size_t at = hash(name) & known.mask; known.v && known.v[at].name; at = (at + 1) & known.mask) if (!strcmp(known.v[at].name, name)) return known.v[at].item;
    return NULL;
}
static const char *last_part(const char *s) { const char *c = strrchr(s, ':'); return c ? c + 1 : s; }
/* `name__3_1` of an item in a function, `Name__std` of the library: as the program has them. */
static void put_name(StrBuf *b, const char *name) {
    const Item *it = known_type(name); const char *s = it && it->source_name ? it->source_name : last_part(name);
    size_t n = strlen(s);
    if (n > 5 && !strcmp(s + n - 5, "__std")) n -= 5;
    for (size_t i = 1; i + 2 < n; ++i) if (s[i] == '_' && s[i + 1] == '_' && s[i + 2] >= '0' && s[i + 2] <= '9') { n = i; break; }
    sb_push_len(b, s, n);
    if (it && it->span.file_id >= 0 && it->span.file_id < known.ss->count && !known.ss->files[it->span.file_id].in_memory) sb_printf(b, "@%d:%u", it->span.file_id, it->span.start);
}
static const TypeExpr *found(const TypeExpr *t) { while (t && t->kind == TY_INFER && t->inner) t = t->inner; return t; }
static bool put_type(StrBuf *b, const TypeExpr *t, int deep);
static bool put_types(StrBuf *b, TypeExpr *const *v, int n, const char *between, int deep) {
    for (int i = 0; i < n; ++i) { if (i) sb_push_str(b, between); if (!put_type(b, v[i], deep + 1)) return false; }
    return true;
}
/* False where part of it is not known: then nothing is said, rather than something that may be wrong. */
static bool put_type(StrBuf *b, const TypeExpr *t, int deep) {
    t = found(t);
    if (!t) { sb_push_str(b, "()"); return true; }
    if (deep > 24 || b->len > 2000) return false;
    switch (t->kind) {
    case TY_REF: sb_push_str(b, t->is_mut ? "&mut " : "&"); return put_type(b, t->inner, deep + 1);
    case TY_SLICE: sb_push_str(b, "["); if (!put_type(b, t->inner, deep + 1)) return false; sb_push_str(b, "]"); return true;
    case TY_ARRAY: sb_push_str(b, "["); if (!put_type(b, t->inner, deep + 1)) return false;
        if (t->arg_count) { sb_push_str(b, "; "); if (!put_type(b, t->args[0], deep + 1)) return false; sb_push_str(b, "]"); } else if (t->array_len >= 0) sb_printf(b, "; %lld]", (long long)t->array_len); else sb_push_str(b, "; _]");
        return true;
    case TY_INFER:
        if (t->name && !strcmp(t->name, "{integer}")) { sb_push_str(b, "i64"); return true; }
        if (t->name && !strcmp(t->name, "{float}")) { sb_push_str(b, "f64"); return true; }
        return false;
    case TY_TUPLE: sb_push_str(b, "("); if (!put_types(b, t->args, t->arg_count, ", ", deep)) return false; sb_push_str(b, t->arg_count == 1 ? ",)" : ")"); return true;
    case TY_FN: sb_push_str(b, "fn("); if (!put_types(b, t->args, t->arg_count, ", ", deep)) return false; sb_push_str(b, ")");
        if (t->inner) { sb_push_str(b, " -> "); return put_type(b, t->inner, deep + 1); }
        return true;
    case TY_DYN: case TY_IMPL: sb_push_str(b, t->kind == TY_DYN ? "dyn " : "impl "); return put_types(b, t->args, t->arg_count, " + ", deep);
    case TY_BIND: sb_printf(b, "%s = ", t->name); return put_type(b, t->inner, deep + 1);
    case TY_PARAM: sb_push_str(b, t->name ? t->name : "_"); return true;
    case TY_NAMED: {
        if (!t->name || !*t->name) return false;
        const Item *it = known_type(t->name);
        if (t->raw) { sb_push_str(b, "*const "); return t->points ? put_type(b, t->points, deep + 1) : false; }
        if (!it && strstr(t->name, "__") && !strstr(t->name, "__std") && *t->name != '_' && !(t->name[0] >= 'A' && t->name[0] <= 'Z')) return false;
        if (t->name[0] >= '0' && t->name[0] <= '9') { sb_push_str(b, t->name); return true; }
        const char *own = last_part(t->name);
        if (!strcmp(own, "Later__") || !strncmp(own, "Closure", 7)) return false;  /* made by the compiler: it has no name in the program */
        put_name(b, t->name);
        if (t->arg_count) { sb_push_str(b, "<"); if (!put_types(b, t->args, t->arg_count, ", ", deep)) return false; sb_push_str(b, ">"); }
        return true;
    }
    default: return false;
    }
}

/* ---- the child ---- */
static int to_parent;
static void send_all(StrBuf *b) {
    for (size_t at = 0; at < b->len; ) {
        ssize_t n = write(to_parent, b->data + at, b->len - at);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) _exit(72);
        at += (size_t)n;
    }
    b->len = 0;
}
/* A part of the answer: a letter, the length, and that many bytes. */
static void part(char kind, StrBuf *b) {
    StrBuf head = {0};
    sb_push_char(&head, kind); put_num(&head, (uint32_t)b->len);
    send_all(&head); send_all(b); sb_free(&head);
}
static const char *file_of(const SourceSet *ss, Span at) { return at.file_id >= 0 && at.file_id < ss->count ? ss->files[at.file_id].path : ""; }
typedef struct Child { const LookAsk *ask; bool second, ok, part; } Child;
static Child child;
static void send_diags(const ClackSeen *s) {  /* `Q` in place of the files and the proofs: those are as they were, for this was a part of the program */
    StrBuf b = {0};
    put_num(&b, s->ok);
    put_num(&b, (uint32_t)s->diags->count);
    for (int i = 0; i < s->diags->count; ++i) {
        const Diag *d = &s->diags->items[i];
        put_num(&b, d->level); put_text(&b, d->code); put_text(&b, file_of(s->ss, d->span)); put_num(&b, d->span.start); put_num(&b, d->span.end);
        put_text(&b, d->message); put_text(&b, d->note ? d->note : "");
        put_num(&b, d->fix.present);
        if (d->fix.present) { put_text(&b, file_of(s->ss, d->fix.span)); put_num(&b, d->fix.span.start); put_num(&b, d->fix.span.end); put_text(&b, d->fix.replacement ? d->fix.replacement : ""); put_text(&b, d->fix.message ? d->fix.message : ""); put_num(&b, d->fix.applies); }
    }
    part('D', &b);
    if (s->of) { part('Q', &b); sb_free(&b); return; }
    /* The files it was made of: those of packages with their text, which no folder has. */
    int n = 0; for (int i = 0; i < s->ss->count; ++i) n += strncmp(s->ss->files[i].path, "clack/", 6) != 0;
    put_num(&b, (uint32_t)n);
    for (int i = 0; i < s->ss->count; ++i) {
        const SourceFile *f = &s->ss->files[i]; if (!strncmp(f->path, "clack/", 6)) continue;
        put_text(&b, f->path); put_num(&b, f->in_memory);
        if (f->in_memory) put_text(&b, f->data);
    }
    n = s->packages ? s->packages->n : 0;
    put_num(&b, (uint32_t)(n ? n - 1 : 0));
    for (int i = 1; i < n; ++i) { const Package *k = &s->packages->v[i]; put_text(&b, k->name); put_text(&b, k->entry ? k->entry : ""); }
    n = n ? s->packages->v[0].use_count : 0;
    put_num(&b, (uint32_t)n);
    for (int i = 0; i < n; ++i) { const PackageName *u = &s->packages->v[0].uses[i]; put_text(&b, u->alias); put_text(&b, s->packages->v[u->to].entry ? s->packages->v[u->to].entry : ""); }
    part('F', &b);
    /* What was to be proved. */
    static const char *const how[] = {"proved", "checked at run time", "not proved"};
    n = s->ok ? s->proofs->count : 0; put_num(&b, s->ok); put_num(&b, (uint32_t)n);
    for (int i = 0; i < n; ++i) {
        const ProofObligation *o = &s->proofs->obligations[i];
        put_text(&b, file_of(s->ss, o->span)); put_num(&b, o->span.start); put_num(&b, o->span.end);
        put_text(&b, o->kind); put_text(&b, how[o->status <= OBLIG_UNPROVED ? o->status : OBLIG_UNPROVED]); put_text(&b, o->reason); put_text(&b, o->func_name);
    }
    part('P', &b);
    sb_free(&b);
}
static int by_place(const void *x, const void *y) {
    const Told *a = x, *b = y;
    if (a->at.file_id != b->at.file_id) return a->at.file_id < b->at.file_id ? -1 : 1;
    if (a->at.start != b->at.start) return a->at.start < b->at.start ? -1 : 1;
    if (a->at.end != b->at.end) return a->at.end < b->at.end ? -1 : 1;
    if (!a->name != !b->name) return a->name ? -1 : 1;
    return a < b ? -1 : a > b;
}
static int by_place_too(const void *x, const void *y) {
    const Meant *a = x, *b = y;
    if (a->at.file_id != b->at.file_id) return a->at.file_id < b->at.file_id ? -1 : 1;
    if (a->at.start != b->at.start) return a->at.start < b->at.start ? -1 : 1;
    return a->at.end < b->at.end ? -1 : a->at.end > b->at.end;
}
static void send_types(const ClackSeen *s, const LookAsk *ask) {
    int types = 0; known.ss = s->ss;
    for (int i = 0; i < s->sema->module_count; ++i) types += count_types(s->sema->modules[i]->items, s->sema->modules[i]->item_count);
    size_t room = 64; while (room < (size_t)types * 2) room *= 2;
    known.v = calloc(room, sizeof(Known)); known.mask = room - 1; if (!known.v) _exit(71);
    for (int i = 0; i < s->sema->module_count; ++i) know_types(s->sema->modules[i]->items, s->sema->modules[i]->item_count);
    bool *wanted = calloc((size_t)s->ss->count + 1, 1); if (!wanted) _exit(71);
    for (int i = 0; i < s->ss->count; ++i) wanted[i] = !s->ss->files[i].in_memory && ask->wants(ask->at, s->ss->files[i].path);
    int n = 0;
    for (int i = 0; i < told.type_count; ++i) { int f = told.types[i].at.file_id; if (f >= 0 && f < s->ss->count && wanted[f] && told.types[i].at.end > told.types[i].at.start) told.types[n++] = told.types[i]; }
    told.type_count = n; if (n) qsort(told.types, (size_t)n, sizeof(Told), by_place);
    n = 0;
    for (int i = 0; i < told.call_count; ++i) { int f = told.calls[i].at.file_id; if (f >= 0 && f < s->ss->count && wanted[f]) told.calls[n++] = told.calls[i]; }
    told.call_count = n; if (n) qsort(told.calls, (size_t)n, sizeof(Meant), by_place_too);
    StrBuf b = {0}, t = {0}, was = {0};
    put_num(&b, (uint32_t)s->ss->count); for (int i = 0; i < s->ss->count; ++i) put_text(&b, s->ss->files[i].path);
    part('N', &b);
    /* A generic function is looked at once for each set of types: what they do not agree on is not said. */
    for (int i = 0, j; i < told.type_count; i = j) {
        Span at = told.types[i].at; bool some = false, same = true, named = false; was.len = 0;
        for (j = i; j < told.type_count && told.types[j].at.file_id == at.file_id && told.types[j].at.start == at.start && told.types[j].at.end == at.end; ++j) {
            t.len = 0; if (told.types[i].name && !told.types[j].name) continue;
            named |= told.types[j].name != NULL;
            if (!same || !put_type(&t, told.types[j].type, 0)) continue;
            if (!some) { was.len = 0; sb_push_len(&was, t.data, t.len); some = true; } else same = t.len == was.len && !memcmp(t.data, was.data, t.len);
        }
        if (!some || !same) continue;
        put_num(&b, (uint32_t)at.file_id); put_num(&b, at.start); put_num(&b, at.end); put_num(&b, named); put_text(&b, was.data);
        if (b.len > 1 << 20) part('T', &b);
    }
    if (b.len) part('T', &b);
    for (int i = 0; i < told.call_count; ++i) {
        const Meant *m = &told.calls[i]; if (i && !by_place_too(&told.calls[i - 1], m) && told.calls[i - 1].fn->span.start == m->fn->span.start && told.calls[i - 1].fn->span.file_id == m->fn->span.file_id) continue;
        if (m->fn->span.file_id < 0 || m->fn->span.file_id >= s->ss->count) continue;
        put_num(&b, (uint32_t)m->at.file_id); put_num(&b, m->at.start); put_num(&b, m->at.end); put_num(&b, (uint32_t)m->fn->span.file_id); put_num(&b, m->fn->span.start);
        put_text(&b, m->fn->source_name ? m->fn->source_name : m->fn->name);
    }
    if (b.len) part('C', &b);
}
static void finish_types(const SourceSet *ss, const SemaProgram *sema) {
    ClackSeen s = {.ss = ss, .sema = sema}; send_types(&s, child.ask);
    StrBuf b = {0}; put_num(&b, child.part ? 2 : child.ok); part('E', &b); _exit(0);
}
/* The second time through is for the types alone: the proofs are known by then. */
static void on_all(const SourceSet *ss, const SemaProgram *sema) { if (child.second && told.type_count) finish_types(ss, sema); }
static void seen(void *at, const ClackSeen *s) {
    Child *c = at;
    if (!s) { told.type_count = told.call_count = 0; return; }
    if (s->of) { send_diags(s); c->ok = s->ok; c->part = true; if (c->ask->complete && told.type_count) finish_types(s->ss, s->sema); return; }
    if (!c->second) { send_diags(s); c->ok = s->ok; }
    if (c->ask->types && (c->second || told.type_count)) finish_types(s->ss, s->sema);
}

/* A crash is no report to the system and no file left behind: the parent sees that the answer does not come. */
static void on_crash(int sig) { _exit(64 + sig); }
static void as_child(void) {
    static char spare[64 * 1024];
    stack_t own = {.ss_sp = spare, .ss_size = sizeof(spare)};
    sigaltstack(&own, NULL);
    struct sigaction act = {0}; act.sa_handler = on_crash; act.sa_flags = SA_ONSTACK;
    int all[] = {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE, SIGTRAP, SIGSYS};
    for (size_t i = 0; i < sizeof(all) / sizeof(*all); ++i) sigaction(all[i], &act, NULL);
    signal(SIGPIPE, SIG_DFL); signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_IGN);
    struct rlimit most = {MOST_SECONDS, MOST_SECONDS + 5}; setrlimit(RLIMIT_CPU, &most);
    struct rlimit none = {0, 0}; setrlimit(RLIMIT_CORE, &none);
}
static void quiet_input(void) { int none = open("/dev/null", O_RDWR); if (none >= 0) { dup2(none, 0); dup2(none, 1); if (none > 2) close(none); } }

bool look_start(Look *l, const LookAsk *ask) {
    int out[2], err[2];
    *l = (Look){.pid = -1, .out = -1, .err = -1};
    if (pipe(out)) return false;
    if (pipe(err)) { close(out[0]); close(out[1]); return false; }
    for (int i = 0; i < 2; ++i) { fcntl(out[i], F_SETFD, FD_CLOEXEC); fcntl(err[i], F_SETFD, FD_CLOEXEC); }
    l->started = clack_now_ns();
    pid_t pid = fork();
    if (pid < 0) { close(out[0]); close(out[1]); close(err[0]); close(err[1]); return false; }
    if (!pid) {
        as_child(); quiet_input(); dup2(err[1], 2);
        close(out[0]); close(err[0]); to_parent = out[1];
        child = (Child){.ask = ask}; clack_wishes = ask->wishes; clack_wish_count = ask->wish_count;
        BuildRequest r = {.input_path = ask->path, .check_only = true, .offline = true, .locked = true, .seen = seen, .seen_at = &child, .seen_parts = ask->quick};
        static const ClackWatch watch = {on_type, on_call, on_all};
        clack_watch = &watch;
        clack_cmd_check(&r);
        if (child.part) {
            if (ask->complete || !child.ok) { StrBuf b = {0}; put_num(&b, 2); part('E', &b); _exit(0); }
            child.part = r.seen_parts = false; told.type_count = told.call_count = 0;  /* a file was opened: now the types of all of it */
            clack_cmd_check(&r);
        }
        /* A program that did without the stage that knows all types goes through it now, for its types only. */
        if (ask->types) { child.second = true; told.type_count = told.call_count = 0; r.whole = true; clack_cmd_check(&r); }
        StrBuf b = {0}; put_num(&b, 0); part('E', &b);
        _exit(0);
    }
    close(out[1]); close(err[1]);
    fcntl(out[0], F_SETFL, O_NONBLOCK); fcntl(err[0], F_SETFL, O_NONBLOCK);
    l->pid = pid; l->out = out[0]; l->err = err[0];
    return true;
}
void look_stop(Look *l) {
    if (l->pid > 0) { kill(l->pid, SIGKILL); while (waitpid(l->pid, NULL, 0) < 0 && errno == EINTR) {} }
    if (l->out >= 0) close(l->out);
    if (l->err >= 0) close(l->err);
    sb_free(&l->in); sb_free(&l->said);
    *l = (Look){.pid = -1, .out = -1, .err = -1};
}

bool look_aside(void (*work)(void *at, StrBuf *out), void *at, int ms, StrBuf *result) {
    int out[2]; if (pipe(out)) return false;
    pid_t pid = fork();
    if (pid < 0) { close(out[0]); close(out[1]); return false; }
    if (!pid) { as_child(); quiet_input(); dup2(1, 2); close(out[0]); to_parent = out[1]; StrBuf b = {0}; work(at, &b); send_all(&b); _exit(0); }
    close(out[1]);
    int64_t until = clack_now_ns() + (int64_t)ms * 1000000; bool ended = false;
    for (;;) {
        int64_t left = (until - clack_now_ns()) / 1000000; if (left <= 0) break;
        struct pollfd p = {out[0], POLLIN, 0}; int n = poll(&p, 1, (int)left);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        char room[65536]; ssize_t got = read(out[0], room, sizeof(room));
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) { ended = got == 0; break; }
        sb_push_len(result, room, (size_t)got);
    }
    close(out[0]); if (!ended) kill(pid, SIGKILL);
    int status = 0; while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return ended && WIFEXITED(status) && !WEXITSTATUS(status);
}

/* How much memory a child has, in bytes; -1 where nobody says. */
int64_t look_memory(LookPid pid) {
#ifdef __APPLE__
    struct proc_taskinfo info;
    return proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &info, sizeof(info)) == (int)sizeof(info) ? (int64_t)info.pti_resident_size : -1;
#else
    char path[64]; long pages = -1, all; snprintf(path, sizeof(path), "/proc/%d/statm", (int)pid);
    FILE *f = fopen(path, "r"); if (!f) return -1;
    if (fscanf(f, "%ld %ld", &all, &pages) != 2) pages = -1;
    fclose(f); return pages < 0 ? -1 : (int64_t)pages * sysconf(_SC_PAGESIZE);
#endif
}
#endif
