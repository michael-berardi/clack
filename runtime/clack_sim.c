/* Clack simulated tests: every thread of a test under a scheduler of our own, with a clock of its own. Apache-2.0
 *
 * Linked only into a test program that has a `#[test(simulated)]` or a `#[tokio::test(start_paused = true)]`. It has functions of the C
 * library under their own names (pthread_mutex_lock, clock_gettime, open, ..): the linker takes these for the runtime, which needs no
 * second form. Outside of a simulated test each passes the call on.
 *
 * One thread runs at a time and gives the turn away only at a `point`, before an operation that others can see, and where it waits. The
 * test program marks its operations (compiler/sim_glue.h) with clack_sim_begin and _end: between them the locks of the runtime are part
 * of one step. A lock of the runtime outside of them is a step of its own, so what is not marked is seen all the same. */
#ifndef _WIN32
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif
#undef _FORTIFY_SOURCE  /* these are the functions themselves */
#endif
#include "clack_rt.h"

#ifndef CLACK_OS_WINDOWS
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <sys/file.h>
#include <sys/random.h>
#include <poll.h>
#include <netdb.h>
#include <spawn.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/semaphore.h>
typedef semaphore_t Turn;
#else
#include <sched.h>
#include <semaphore.h>
typedef sem_t Turn;
#endif

#define free(p) clack_free(p)  /* what comes from clack_alloc is not always malloc's */

/* The function of the C library behind one of ours. RTLD_NEXT gives a program without a table of exports, as our linker makes them, its
 * own function back on macOS. */
#ifdef __APPLE__
static void *in_system(const char *name) {
    static void *system_;
    if (!system_) system_ = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY | RTLD_NOLOAD);
    return system_ ? dlsym(system_, name) : NULL;
}
#else
static void *in_system(const char *name) {
#if defined(__GLIBC__) && defined(__x86_64__)
    /* There glibc has the conditions of before 2.3.2 as well, and gives those to who names no version. */
    void *f = strncmp(name, "pthread_cond_", 13) ? NULL : dlvsym(RTLD_NEXT, name, "GLIBC_2.3.2");
    if (f) return f;
#endif
    return dlsym(RTLD_NEXT, name);
}
#endif
#define REAL(ret, name, sym, ...) \
    static ret (*real_##name)(__VA_ARGS__); \
    static void *find_##name(void) { void *f = in_system(sym); if (!f) { fputs("clack: the C library has no " sym "\n", stderr); _exit(2); } *(void **)&real_##name = f; return f; }
#define CALL(name) (real_##name ? real_##name : (find_##name(), real_##name))
#ifdef __APPLE__
#define EXT "$DARWIN_EXTSN"
#else
#define EXT ""
#endif
#if defined(__APPLE__) && defined(__x86_64__)
#define INO "$INODE64"
#else
#define INO ""
#endif

/* ---- What a run leaves behind, for the process that started it ---- */
enum { RING = 1 << 15, OBJS = 4096, TASKS = 1024, DEVS = 4096, ACCESSES = 8, HEAT = 2000 };
enum { NO_FAILURE, PANICKED, STUCK, ENDLESS, REFUSED, ENDED };
enum { READS = 1, ADDS, WRITES, FREES, TRIES };  /* ADDS: in any order with others of its kind; FREES: only says what came before; TRIES: writes, and may come before a lock is given back */
enum { SW_SWITCH, SW_WAKE, SW_FAULT };
typedef struct { uint32_t task, what, count, to; } Dev;  /* where a run does not go the ordinary way */
typedef struct {
    uint64_t ready, asleep, access[ACCESSES];
    const char *at, *does, *more;
    int64_t value, tick;
    uint32_t count, by, object, started;     /* by: 1 + the step that let it go on */
    uint16_t task, before, options; /* options: a choice that is not between tasks */
    uint8_t accesses, mode[ACCESSES];
    char path[40];
    bool shows, fault, phantom, before_ready, yields, all, resumed, picked, over;
} Step;
typedef struct { const char *at; uint8_t kind; uint32_t number, task; } ObjSeen;
typedef struct { const char *from; char name[24]; bool over; } TaskSeen;
typedef struct { uint64_t access[ACCESSES]; uint8_t mode[ACCESSES], accesses, task; bool all; } Next;  /* what a task did next, in a run before */
typedef enum { ORDINARY, RANDOM, PRIORITIES, FORCED } How;
typedef struct {
    How how;
    uint64_t seed, dice;
    uint32_t depth, length, faults;
    uint32_t dev_count, forced, sleepers;
    Next asleep[64];
    Dev dev[DEVS];
    uint16_t force[RING];
    /* from here on, what the run says */
    int failure;
    const char *failed_at;
    uint32_t steps, used, made_devs, switches, preemptions, tasks, objects, ended_at;
    bool real_files, hot, strayed, many, known;
    int64_t time;
    Dev made[DEVS];
    ObjSeen obj[OBJS];
    TaskSeen task[TASKS];
    Step ring[RING];
} Run;

/* ---- State of a run ---- */
typedef struct Object {
    struct Object *next;
    const void *addr;
    uint64_t id;                 /* the same in every run in which it is made at the same place of the same task */
    uint32_t number;             /* for people */
    uint8_t kind;
    struct Task *owner, *waits;  /* waits: for a lock or a condition */
    struct Object *inner;        /* of what the program has: the lock of the C library in it */
    int readers;
    bool checks, recursive, monotonic;
    int depth;
} Object;
typedef struct Task {
    struct Task *next_all, *next_wait, *next_line;
    Turn turn;
    pthread_t thread;
    void *(*start)(void *);
    void *arg, *result, *state;
    int id, inside;
    const char *does;
    uint32_t count, wakes, faults, streak, made, by;
    const char *at, *from;
    char name[24];
    bool ready, over, taken, yields, resumed, late, reads, in_line;
    enum { RUNS, FOR_LOCK, FOR_COND, FOR_TASK, FOR_TIME, FOR_FILE } waits;
    Object *on, *then, *read[16];  /* read: the locks that it reads now */
    int reading, rounds;
    struct Task *follows;        /* who goes on when this one has ended */
    struct Task *joins;
    int64_t until;
    uint64_t dice, priority;
} Task;

#define BUCKETS 4096
static bool on;                      /* a simulated test is running in this process */
static bool files_in_memory, with_faults;
static Run *run;
static Task *tasks, *last_task, *current;
static Task **by_id;
static int task_count, task_room, ready_count;
static uint64_t *ready_bits;
static Object *table[BUCKETS];
static int64_t now;                  /* since the start of the test */
static uint64_t dice, points_since;  /* points since time last moved */
static int64_t clock_looks;
static uint32_t change_at[8];
static uint64_t lowest;
static uint32_t *dev_table;
static int faults_left;
static _Thread_local Task *me;
const char *clack_sim_at = NULL;     /* the line of the program that runs */
extern bool clack_no_real_time;      /* clack_thread.c: a wait need not look at the clock now and then */
void *clack_task_part(ClackTaskState *t, bool done);

#define FIRST_NS INT64_C(1000000000000)              /* never 0, which says "no time" to the runtime */
#define FIRST_DAY INT64_C(1767225600)                /* 2026-01-01T00:00:00Z */
static bool simulated(void) { return on && me; }

static uint64_t mix(uint64_t x) {
    x += UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ x >> 30) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ x >> 27) * UINT64_C(0x94d049bb133111eb);
    return x ^ x >> 31;
}
static uint64_t roll(uint64_t *state) { return mix((*state)++); }

static void turn_new(Turn *t) {
#ifdef __APPLE__
    if (semaphore_create(mach_task_self(), t, SYNC_POLICY_FIFO, 0) != KERN_SUCCESS) { fputs("clack: cannot start a simulated task\n", stderr); _exit(2); }
#else
    sem_init(t, 0, 0);
#endif
}
static void turn_give(Turn *t) {
#ifdef __APPLE__
    semaphore_signal(*t);
#else
    sem_post(t);
#endif
}
static void turn_wait(Turn *t) {
#ifdef __APPLE__
    while (semaphore_wait(*t) != KERN_SUCCESS) {}
#else
    while (sem_wait(t)) {}
#endif
}
static void turn_pass(Turn *to, Turn *mine) {
#ifdef __APPLE__
    if (semaphore_wait_signal(*mine, *to) == KERN_ABORTED) turn_wait(mine);
#else
    sem_post(to); turn_wait(mine);
#endif
}

/* ---- Objects: what tasks wait for or share ---- */
static const char *const kind_names[] = {"thing", "lock", "read-write lock", "condition", "atomic", "Arc", "channel", "semaphore", "task lock", "result of a task", "file system", "once-value", "lock of the runtime", "set of tasks"};
enum { O_ANY, O_LOCK, O_RWLOCK, O_COND, O_ATOMIC, O_ARC, O_CHANNEL, O_PERMITS, O_GATE, O_TASK, O_FILES, O_ONCE, O_INNER, O_BELL };
static uint8_t making;
static uint32_t of_kind[16];
static Object *last_made;
static Object **bucket(const void *addr) { return &table[mix((uint64_t)(uintptr_t)addr) % BUCKETS]; }
static Object *object(const void *addr, uint8_t kind, bool fresh) {
    Object **at = bucket(addr), *o = *at;
    while (o && o->addr != addr) o = o->next;
    if (o && !fresh) return o;
    if (!o) { o = calloc(1, sizeof *o); if (!o) _exit(2); o->next = *at; *at = o; }
    *o = (Object){.next = o->next, .addr = addr, .kind = kind, .number = ++run->objects};
    /* What was made before anyone could race for it, or is static, is known by where it is. */
    o->id = fresh && me ? mix((uint64_t)me->id << 32 | ++me->made) | 1 : mix((uint64_t)(uintptr_t)addr) & ~UINT64_C(1);
    if (o->number < OBJS) run->obj[o->number] = (ObjSeen){fresh ? clack_sim_at : NULL, kind, ++of_kind[kind], 0};
    if (fresh) last_made = o;
    return o;
}
static Step *step_now(void) { return run->steps ? &run->ring[(run->steps - 1) % RING] : NULL; }
static void touch(Object *o, uint8_t mode) {
    Step *s = step_now();
    if (!s) return;
    if (!s->object && mode != FREES && o->kind != O_INNER && !(me && me->state && o->addr == clack_task_part(me->state, false))) s->object = o->number;
    for (int i = 0; i < s->accesses; ++i) if (s->access[i] == o->id && (s->mode[i] == mode || (s->mode[i] == WRITES && mode != FREES && mode != TRIES))) return;
    if (s->accesses == ACCESSES) { s->all = true; return; }
    s->access[s->accesses] = o->id; s->mode[s->accesses++] = mode;
}

/* ---- Which one goes on ---- */
static void set_ready(Task *t, bool to) {
    if (t->ready == to) return;
    t->ready = to; ready_count += to ? 1 : -1;
    ready_bits[t->id / 64] ^= UINT64_C(1) << (t->id % 64);
}
static Task *ready_after(int id, const Task *not) {  /* round and round, so that nobody is forgotten */
    for (int i = 1; i <= task_count;) {
        int k = (id + i) % task_count;
        if (!(k % 64) && !ready_bits[k / 64] && k + 64 <= task_count) { i += 64; continue; }
        if (ready_bits[k / 64] >> (k % 64) & 1 && by_id[k] != not) return by_id[k];
        ++i;
    }
    return NULL;
}
static uint64_t dev_key(const Dev *d) { return mix((uint64_t)d->task << 40 ^ (uint64_t)d->what << 36 ^ d->count); }
static bool deviates(uint32_t task, uint32_t what, uint32_t count, uint32_t *to) {
    if (!run->dev_count) return false;
    Dev want = {task, what, count, 0};
    for (uint64_t h = dev_key(&want) % (2 * DEVS);; h = (h + 1) % (2 * DEVS)) {
        if (!dev_table[h]) return false;
        Dev *d = &run->dev[dev_table[h] - 1];
        if (d->task == task && d->what == what && d->count == count) { *to = d->to; ++run->used; return true; }
    }
}
static void deviated(uint32_t task, uint32_t what, uint32_t count, uint32_t to) {
    if (run->made_devs < DEVS) run->made[run->made_devs] = (Dev){task, what, count, to};
    ++run->made_devs;
}
static bool draining;
static uint32_t drained;
static _Noreturn void run_ends(void);
static _Noreturn void drain(int code);
static _Noreturn void over(int failure);
static void say_stuck(void);
static void grant(Task *t, uint32_t by) { t->by = by; set_ready(t, true); }

static void waits_for_lock(Task *t, Object *m) {
    if (t->waits != FOR_LOCK) { t->waits = FOR_LOCK; t->on = m; t->next_wait = m->waits; m->waits = t; }
    if (!m->owner && !m->readers && !t->ready) grant(t, run->steps);
}
/* Whose time has come. One that waits for a condition keeps its place until it runs: a signal may still come first. */
static void time_is(int64_t at) {
    if (at > now) { now = at; run->time = now; }
    points_since = 0;
    for (Task *t = tasks; t; t = t->next_all) if (!t->over && t->until && t->until <= now) {
        t->late = true; t->until = 0;
        if (t->waits == FOR_COND) waits_for_lock(t, t->then); else { t->waits = RUNS; grant(t, 0); }
    }
}
/* Nobody can go on: the clock jumps to the next time somebody waits for. */
static bool time_moves(void) {
    int64_t next = INT64_MAX;
    for (Task *t = tasks; t; t = t->next_all) if (!t->over && t->until && t->until < next) next = t->until;
    if (next == INT64_MAX) return false;
    time_is(next);
    return true;
}
static bool matters(uint8_t a, uint8_t b) { return a == TRIES || b == TRIES || (a != FREES && b != FREES && (a == WRITES || b == WRITES || a != b)); }
/* Tasks whose next step was already tried from here on, and what they would do: until something that matters to it happens, trying it again
 * gives nothing new. True when that is so for all who could go on. */
static bool all_known(Task *before, Task **usual, uint64_t *mask) {
    const Step *s = step_now();
    *mask = 0;
    if (run->how != FORCED || run->steps < run->forced || !run->sleepers) return false;
    for (uint32_t i = 0; i < run->sleepers;) {
        const Next *n = &run->asleep[i];
        bool met = !s || n->all || s->all;
        for (int a = 0; a < n->accesses && !met; ++a) for (int b = 0; b < s->accesses; ++b) if (n->access[a] == s->access[b] && matters(n->mode[a], s->mode[b])) { met = true; break; }
        if (met) run->asleep[i] = run->asleep[--run->sleepers]; else { *mask |= UINT64_C(1) << n->task; ++i; }
    }
    if (task_count > 64 || !(ready_bits[0] & ~*mask)) return task_count <= 64;
    for (int k = 0; k <= task_count && *mask >> (*usual)->id & 1; ++k) *usual = ready_after(k ? (*usual)->id : before->id, NULL);
    return false;
}
/* `before` runs now, or has just begun to wait. A choice is written down, also where there is only one. */
static Task *choose(Task *before, bool can_go_on) {
    int64_t was = now;
    if (draining && (!ready_count || ++drained > 5000)) { if (ready_count) run->hot = true; run_ends(); }
    while (!ready_count) if (!time_moves()) { say_stuck(); over(STUCK); }
    bool yields = can_go_on && before->yields && ready_count > 1;
    before->yields = false;
    int among = ready_count - yields;
    Task *const ordinary = can_go_on && !yields ? before : ready_after(before->id, yields ? before : NULL);
    Task *usual = ordinary, *to = usual;
    uint32_t count = ++before->count, wanted, index = run->steps;
    uint64_t asleep;
    if (all_known(before, &usual, &asleep)) { if (!draining) { run->known = true; over(ENDED); } run_ends(); }
    if (asleep) to = usual;
    if (run->how == FORCED && index < run->forced) {
        int id = run->force[index];
        if (id < task_count && by_id[id]->ready) to = by_id[id]; else { run->strayed = true; over(ENDED); }
    } else if (among > 1) {
        if (deviates((uint32_t)before->id, SW_SWITCH, count, &wanted)) { if (wanted < (uint32_t)task_count && by_id[wanted]->ready) to = by_id[wanted]; }
        else if (run->how == RANDOM && (run->depth <= 1 || !can_go_on || roll(&dice) % run->depth == 0)) {
            int k = (int)(roll(&dice) % (uint64_t)among);
            for (Task *t = ready_after(before->id, yields ? before : NULL); ; t = ready_after(t->id, yields ? before : NULL)) if (!k--) { to = t; break; }
        } else if (run->how == PRIORITIES) {
            if (yields) before->priority = --lowest;
            for (uint32_t i = 0; i + 1 < run->depth && i < 8; ++i) if (change_at[i] == index) before->priority = --lowest;
            to = NULL;
            for (Task *t = tasks; t; t = t->next_all) if (t->ready && !(yields && t == before) && (!to || t->priority > to->priority)) to = t;
        }
    }
    if (to != ordinary) deviated((uint32_t)before->id, SW_SWITCH, count, (uint32_t)to->id);
    if (to != before) { ++run->switches; if (can_go_on && !yields) ++run->preemptions; }
    Step *s = &run->ring[run->steps++ % RING];
    *s = (Step){.asleep = asleep, .ready = task_count <= 64 ? ready_bits[0] & ~(yields ? UINT64_C(1) << before->id : 0) : 0, .at = to->at, .tick = now - was,
                .count = count, .by = to->by, .task = (uint16_t)to->id, .before = (uint16_t)before->id, .does = to->does,
                .before_ready = can_go_on, .yields = yields, .resumed = to->resumed, .picked = to != ordinary};
    if (task_count > 64) run->many = true;
    to->by = 0;
    if (++points_since > UINT64_C(4000000)) over(ENDLESS);
    return to;
}
static void set_running(Task *t) { current = t; clack_sim_at = t->at; }
static void entered(void) {  /* what every step of a task looks at: whether it was told to stop */
    Step *s = step_now();
    uint32_t object_ = s ? s->object : 0;
    if (me->state) touch(object(clack_task_part(me->state, false), O_INNER, false), READS);
    if (s) s->object = object_;  /* it is not what the step is about */
}
static void pass_to(Task *to) {
    if (to == me) return;
    me->streak = 0;
    set_running(to);
    turn_pass(&to->turn, &me->turn);
}
/* Before something that others can see. */
static void point(const char *does) {
    me->does = does; me->at = clack_sim_at; me->resumed = false;
    /* A loop that waits by looking again and again would never let the others go on. */
    if (++me->streak > HEAT && ready_count > 1) { me->yields = true; run->hot = true; me->streak = 0; }
    pass_to(choose(me, true));
    entered();
}
/* It waits: comes back when it was let go on, or its time is up (true). */
static bool wait_here(int why, Object *on_, int64_t until) {
    me->waits = why; me->on = on_; me->until = until; me->late = false; me->at = clack_sim_at; me->resumed = true;
    set_ready(me, false);
    pass_to(choose(me, false));
    me->until = 0; me->waits = RUNS;
    entered();
    return me->late;
}

/* ---- Locks ---- */
bool clack_sim_tries = false;  /* set by a program with a try_lock: only that can see a lock that is held for a moment, so only there giving it back is a step of its own */
/* Whoever waits for a lock can go on exactly while it could have it. Who reads already and wants to read again cannot while somebody waits
 * to write: the systems let the writer go first, and each then waits for the other. */
static bool is_free(const Object *o, bool reads, const Task *who) {
    if (o->owner || (!reads && o->readers)) return false;
    bool again = false;
    for (int i = 0; reads && who && i < who->reading; ++i) again |= who->read[i] == o;
    for (const Task *t = again ? o->waits : NULL; t; t = t->next_wait) if (!t->reads && t != who) return false;
    return true;
}
static void lock_changed(Object *o) {
    for (Task *t = o->waits; t; t = t->next_wait) {
        bool may = is_free(o, t->reads, t);
        if (may && !t->ready) grant(t, run->steps); else if (!may && t->ready && t != me) set_ready(t, false);
    }
}
static void leave_waits(Object *o) { for (Task **p = &o->waits; *p; p = &(*p)->next_wait) if (*p == me) { *p = me->next_wait; return; } }
static void reads_no_more(Task *t, const Object *o) { for (int i = t->reading; i-- > 0;) if (t->read[i] == o) { t->read[i] = t->read[--t->reading]; return; } }
/* The point before a lock is taken: who waits for one that is taken is not somebody who could go on. */
static void lock_point(Object *o, bool reads, const char *does) {
    me->does = does; me->at = clack_sim_at; me->resumed = false; me->reads = reads;
    me->waits = FOR_LOCK; me->on = o; me->next_wait = o->waits; o->waits = me;
    if (o->kind == O_RWLOCK && !reads) { touch(o, WRITES); lock_changed(o); }  /* from here on it waits, which who reads twice can see */
    bool may = is_free(o, reads, me);
    if (may && ++me->streak > HEAT && ready_count > 1) { me->yields = true; run->hot = true; me->streak = 0; }
    if (!may) set_ready(me, false);
    pass_to(choose(me, may));
    leave_waits(o);
    me->waits = RUNS;
    entered();
}
static int take_lock(Object *o, bool reads, bool wait) {
    if (o->owner == me && !reads && o->kind != O_RWLOCK) {
        if (o->recursive) { ++o->depth; return 0; }
        if (o->checks) return wait ? EDEADLK : EBUSY;
    }
    touch(o, wait ? WRITES : TRIES);
    if (!is_free(o, reads, NULL) && !wait) return EBUSY;
    while (!is_free(o, reads, me)) { lock_point(o, reads, me->does); touch(o, WRITES); }
    if (reads) { ++o->readers; if (me->reading < (int)(sizeof me->read / sizeof *me->read)) me->read[me->reading++] = o; } else o->owner = me;
    lock_changed(o);
    return 0;
}
static int give_lock(Object *o) {
    if (o->owner == me) {
        if (o->recursive && o->depth) { --o->depth; return 0; }
        o->owner = NULL;
    } else if (o->readers) { --o->readers; reads_no_more(me, o); }
    else return EPERM;
    touch(o, clack_panicking ? WRITES : FREES);  /* a panic leaves its mark on the lock */
    lock_changed(o);
    return 0;
}
static int give_back(Object *o) {
    if (clack_sim_tries && !me->inside && (o->kind == O_LOCK || o->kind == O_RWLOCK)) point(NULL);
    return give_lock(o);
}
static uint8_t made_as(uint8_t otherwise) { return making ? making : otherwise; }

REAL(int, mutex_init, "pthread_mutex_init", pthread_mutex_t *, const pthread_mutexattr_t *)
REAL(int, mutex_destroy, "pthread_mutex_destroy", pthread_mutex_t *)
REAL(int, mutex_lock, "pthread_mutex_lock", pthread_mutex_t *)
REAL(int, mutex_trylock, "pthread_mutex_trylock", pthread_mutex_t *)
REAL(int, mutex_unlock, "pthread_mutex_unlock", pthread_mutex_t *)
int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a) {
    int r = CALL(mutex_init)(m, a), type = PTHREAD_MUTEX_DEFAULT;
    if (r || !simulated()) return r;
    Object *o = object(m, made_as(O_INNER), true);
    if (a) pthread_mutexattr_gettype(a, &type);
    o->checks = type == PTHREAD_MUTEX_ERRORCHECK; o->recursive = type == PTHREAD_MUTEX_RECURSIVE;
    return 0;
}
int pthread_mutex_destroy(pthread_mutex_t *m) { return CALL(mutex_destroy)(m); }
static Object *point_at(const void *m, uint8_t kind, bool reads, bool wait) {
    Object *o = object(m, kind, false);
    if (me->inside) return o;
    if (wait && !(o->owner == me && (o->checks || o->recursive))) lock_point(o, reads, NULL); else point(NULL);
    return o;
}
int pthread_mutex_lock(pthread_mutex_t *m) { return simulated() ? take_lock(point_at(m, O_INNER, false, true), false, true) : CALL(mutex_lock)(m); }
int pthread_mutex_trylock(pthread_mutex_t *m) { return simulated() ? take_lock(point_at(m, O_INNER, false, false), false, false) : CALL(mutex_trylock)(m); }
int pthread_mutex_unlock(pthread_mutex_t *m) { return simulated() ? give_back(object(m, O_INNER, false)) : CALL(mutex_unlock)(m); }

REAL(int, rwlock_init, "pthread_rwlock_init", pthread_rwlock_t *, const pthread_rwlockattr_t *)
REAL(int, rwlock_rdlock, "pthread_rwlock_rdlock", pthread_rwlock_t *)
REAL(int, rwlock_wrlock, "pthread_rwlock_wrlock", pthread_rwlock_t *)
REAL(int, rwlock_tryrdlock, "pthread_rwlock_tryrdlock", pthread_rwlock_t *)
REAL(int, rwlock_trywrlock, "pthread_rwlock_trywrlock", pthread_rwlock_t *)
REAL(int, rwlock_unlock, "pthread_rwlock_unlock", pthread_rwlock_t *)
int pthread_rwlock_init(pthread_rwlock_t *l, const pthread_rwlockattr_t *a) {
    int r = CALL(rwlock_init)(l, a);
    if (!r && simulated()) object(l, O_RWLOCK, true);
    return r;
}
int pthread_rwlock_rdlock(pthread_rwlock_t *l) { return simulated() ? take_lock(point_at(l, O_RWLOCK, true, true), true, true) : CALL(rwlock_rdlock)(l); }
int pthread_rwlock_wrlock(pthread_rwlock_t *l) { return simulated() ? take_lock(point_at(l, O_RWLOCK, false, true), false, true) : CALL(rwlock_wrlock)(l); }
int pthread_rwlock_tryrdlock(pthread_rwlock_t *l) { return simulated() ? take_lock(point_at(l, O_RWLOCK, true, false), true, false) : CALL(rwlock_tryrdlock)(l); }
int pthread_rwlock_trywrlock(pthread_rwlock_t *l) { return simulated() ? take_lock(point_at(l, O_RWLOCK, false, false), false, false) : CALL(rwlock_trywrlock)(l); }
int pthread_rwlock_unlock(pthread_rwlock_t *l) { return simulated() ? give_back(object(l, O_RWLOCK, false)) : CALL(rwlock_unlock)(l); }

/* ---- Conditions ---- */
/* A choice that is not between tasks: which of those that wait is woken, or what goes wrong with a file. */
static uint32_t choice(uint32_t what, uint32_t count, uint32_t options, uint32_t usual) {
    uint32_t to = usual, index = run->steps, wanted;
    if (run->how == FORCED) { if (index < run->forced) to = run->force[index]; }
    else if (deviates((uint32_t)me->id, what, count, &wanted)) to = wanted < options ? wanted : usual;
    else if (what == SW_WAKE && run->how != ORDINARY) to = (uint32_t)(roll(&dice) % options);
    else if (what == SW_FAULT && faults_left && run->how != ORDINARY && roll(&dice) % 8 == 0) { --faults_left; to = 1 + (uint32_t)(roll(&dice) % (options - 1)); }
    if (to != usual) deviated((uint32_t)me->id, what, count, to);
    run->ring[run->steps++ % RING] = (Step){.at = clack_sim_at, .task = (uint16_t)me->id, .before = (uint16_t)me->id, .options = (uint16_t)options, .fault = what == SW_FAULT, .value = to, .does = what == SW_WAKE ? "wakes one of those that wait" : "the system answers", .count = count};
    return to;
}
static void leave_line(Object *c, Task *t) {
    for (Task **p = &c->waits; *p; p = &(*p)->next_line) if (*p == t) { *p = t->next_line; break; }
    t->in_line = false;
}
static void wake(Object *c, Task *t) { leave_line(c, t); t->until = 0; t->late = false; waits_for_lock(t, t->then); }
static int wait_cond(Object *c, Object *m, int64_t until) {
    if (!me->inside) point(NULL);
    touch(c, WRITES);
    if (until && until <= now) return ETIMEDOUT;
    give_lock(m);
    Task **end = &c->waits;
    while (*end) end = &(*end)->next_line;
    *end = me; me->next_line = NULL; me->in_line = true; me->then = m; me->reads = false;
    wait_here(FOR_COND, c, until);
    leave_waits(m);
    if (until) touch(c, WRITES);
    bool late = me->in_line;
    if (late) leave_line(c, me);
    take_lock(m, false, true);
    return late ? ETIMEDOUT : 0;
}
static int signal_cond(Object *c, bool all) {
    if (!me->inside) point(NULL);
    touch(c, WRITES);
    if (all) { while (c->waits) wake(c, c->waits); return 0; }
    uint32_t n = 0, k = 0;
    for (Task *t = c->waits; t; t = t->next_line) ++n;
    if (n > 1) { k = choice(SW_WAKE, ++me->wakes, n, 0); touch(c, WRITES); }
    Task *t = c->waits;
    while (t && k--) t = t->next_line;
    if (t) wake(c, t);
    return 0;
}
REAL(int, cond_init, "pthread_cond_init", pthread_cond_t *, const pthread_condattr_t *)
REAL(int, cond_wait, "pthread_cond_wait", pthread_cond_t *, pthread_mutex_t *)
REAL(int, cond_timedwait, "pthread_cond_timedwait", pthread_cond_t *, pthread_mutex_t *, const struct timespec *)
REAL(int, cond_signal, "pthread_cond_signal", pthread_cond_t *)
REAL(int, cond_broadcast, "pthread_cond_broadcast", pthread_cond_t *)
int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *a) {
    int r = CALL(cond_init)(c, a);
    if (!r && simulated()) object(c, O_COND, true);
    return r;
}
int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m) { return simulated() ? wait_cond(object(c, O_COND, false), object(m, O_INNER, false), 0) : CALL(cond_wait)(c, m); }
static int64_t in_ns(const struct timespec *t) { return t->tv_sec > INT64_MAX / 1000000000 - 1 ? INT64_MAX : (int64_t)t->tv_sec * 1000000000 + t->tv_nsec; }
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t) {
    if (!simulated()) return CALL(cond_timedwait)(c, m, t);
    int64_t at = in_ns(t), wall = FIRST_DAY * 1000000000 - FIRST_NS;  /* the wall clock is far ahead of the other one */
    if (at != INT64_MAX && at >= wall) at -= wall;
    return wait_cond(object(c, O_COND, false), object(m, O_INNER, false), at < 1 ? 1 : at);
}
#ifdef __APPLE__
REAL(int, cond_timedwait_rel, "pthread_cond_timedwait_relative_np", pthread_cond_t *, pthread_mutex_t *, const struct timespec *)
int pthread_cond_timedwait_relative_np(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t) {
    if (!simulated()) return CALL(cond_timedwait_rel)(c, m, t);
    int64_t ns = in_ns(t);
    return wait_cond(object(c, O_COND, false), object(m, O_INNER, false), ns > INT64_MAX - now ? INT64_MAX : now + ns);
}
#endif
int pthread_cond_signal(pthread_cond_t *c) { return simulated() ? signal_cond(object(c, O_COND, false), false) : CALL(cond_signal)(c); }
int pthread_cond_broadcast(pthread_cond_t *c) { return simulated() ? signal_cond(object(c, O_COND, false), true) : CALL(cond_broadcast)(c); }

/* ---- Threads ---- */
static Task *new_task(void) {
    Task *t = calloc(1, sizeof *t);
    if (!t) _exit(2);
    if (task_count == task_room) {
        int room = task_room ? 2 * task_room : 64;
        by_id = realloc(by_id, (size_t)room * sizeof *by_id);
        ready_bits = realloc(ready_bits, (size_t)room / 8);
        if (!by_id || !ready_bits) _exit(2);
        memset(ready_bits + task_room / 64, 0, (size_t)(room - task_room) / 8);
        task_room = room;
    }
    t->id = task_count++;
    by_id[t->id] = t;
    if (last_task) last_task->next_all = t; else tasks = t;
    last_task = t;
    t->at = t->from = clack_sim_at;
    t->dice = mix(run->seed ^ mix((uint64_t)t->id));
    t->priority = (UINT64_C(1) << 62) + (mix(run->dice ^ mix(~(uint64_t)t->id)) >> 3);
    turn_new(&t->turn);
    if (t->id < TASKS) { run->task[t->id] = (TaskSeen){.from = t->from}; run->tasks = (uint32_t)task_count; }
    return t;
}
/* A thread that has ended still cleans up: what the runtime keeps for each thread goes back under locks that the simulation only plays. So the next
 * one gets its turn after that, from a key whose destructor waits for the others to be done: they run in rounds, at least four of them. */
static pthread_key_t leaving;
static void leaves(void *p) {
    Task *t = p;
    if (++t->rounds < 3 && !pthread_setspecific(leaving, t)) return;
    turn_give(&t->follows->turn);
}
static void *begins(void *p) {
    Task *t = p;
    turn_wait(&t->turn);
    me = t;
    t->result = t->start(t->arg);
    if (t->id < TASKS) run->task[t->id].over = true;
    Step *s = step_now();
    if (s) s->over = true;
    t->over = true;
    set_ready(t, false);
    if (t->joins) { t->joins->waits = RUNS; grant(t->joins, run->steps); }
    t->at = clack_sim_at;
    void *result = t->result;
    Task *to = choose(t, false);
    set_running(to);
    me = NULL;                 /* what is cleaned up now is no step of the test */
    t->follows = to;
    if (pthread_setspecific(leaving, t)) turn_give(&to->turn);
    return result;
}
REAL(int, create, "pthread_create", pthread_t *, const pthread_attr_t *, void *(*)(void *), void *)
REAL(int, join, "pthread_join", pthread_t, void **)
static bool spawns_task;
int pthread_create(pthread_t *thread, const pthread_attr_t *a, void *(*start)(void *), void *arg) {
    if (!simulated()) return CALL(create)(thread, a, start, arg);
    if (!me->inside) point(NULL);
    Task *t = new_task();
    t->start = start; t->arg = arg;
    if (spawns_task) t->state = arg;
    t->does = "begins";
    int r = CALL(create)(thread, a, begins, t);
    if (r) { t->over = true; return r; }
    t->thread = *thread;
    grant(t, run->steps);
    Step *s = step_now();
    if (s) s->started = (uint32_t)t->id;
    return 0;
}
int pthread_join(pthread_t thread, void **result) {
    if (!simulated()) return CALL(join)(thread, result);
    Task *t = NULL;  /* the newest: an older one that nobody joins may have had the same number */
    for (Task *x = tasks; x; x = x->next_all) if (x->start && !x->taken && pthread_equal(x->thread, thread)) t = x;
    if (!t) return CALL(join)(thread, result);
    if (!me->inside) point(NULL);
    if (!t->over) { t->joins = me; me->then = NULL; wait_here(FOR_TASK, NULL, 0); }
    t->taken = true;
    return CALL(join)(thread, result);
}
REAL(int, yield, "sched_yield", void)
int sched_yield(void) {
    if (!simulated()) return CALL(yield)();
    me->yields = true;
    int in = me->inside; me->inside = 0; point("lets the others go first"); me->inside = in;
    return 0;
}

/* ---- The clock ---- */
static int64_t looked(void) {
    /* A loop that looks at the clock until it is late enough has to end. */
    if (++clock_looks > 1000) {
        clock_looks = 900;
        time_is(now + 1000000);
        if (ready_count > 1) sched_yield();
    }
    return now;
}
static void sleep_until(int64_t until) {
    if (until <= now) { sched_yield(); return; }
    if (!me->inside) { point("sleeps"); }
    wait_here(FOR_TIME, NULL, until);
    clock_looks = 0;
}
REAL(int, clock_gettime, "clock_gettime", clockid_t, struct timespec *)
REAL(int, nanosleep, "nanosleep", const struct timespec *, struct timespec *)
REAL(time_t, time, "time", time_t *)
int clock_gettime(clockid_t which, struct timespec *t) {
    if (!simulated() || which == CLOCK_PROCESS_CPUTIME_ID || which == CLOCK_THREAD_CPUTIME_ID) return CALL(clock_gettime)(which, t);
    int64_t ns = looked();
    if (which == CLOCK_REALTIME) *t = (struct timespec){(time_t)(FIRST_DAY + (ns - FIRST_NS) / 1000000000), (long)((ns - FIRST_NS) % 1000000000)};
    else *t = (struct timespec){(time_t)(ns / 1000000000), (long)(ns % 1000000000)};
    return 0;
}
time_t time(time_t *t) {
    if (!simulated()) return CALL(time)(t);
    time_t at = (time_t)(FIRST_DAY + (looked() - FIRST_NS) / 1000000000);
    if (t) *t = at;
    return at;
}
int nanosleep(const struct timespec *t, struct timespec *left) {
    if (!simulated()) return CALL(nanosleep)(t, left);
    int64_t ns = in_ns(t);
    if (left) *left = (struct timespec){0, 0};
    sleep_until(ns > INT64_MAX - now ? INT64_MAX : now + ns);
    return 0;
}

/* ---- What the test program marks (compiler/sim_glue.h) ---- */
void clack_sim_begin(const char *does) { if (simulated()) { point(does); ++me->inside; } }
void clack_sim_end(void) { if (simulated() && me->inside) --me->inside; }
void clack_sim_make(int kind) { making = simulated() ? (uint8_t)kind : 0; }
void clack_sim_made(void) { making = 0; }
static const char *place(const char *at) {  /* the whole path of a file elsewhere says no more than its name */
    const char *slash = at && *at == '/' ? strrchr(at, '/') : NULL;
    return !at ? "?" : slash ? slash + 1 : at;
}
static _Noreturn void refuse(const char *what) {
    fprintf(stderr, "error: a simulated test cannot %s", what);
    if (clack_sim_at) fprintf(stderr, " (%s)", place(clack_sim_at));
    fputs(": it would leave the simulation. Put it behind a trait or a function that the test replaces, or use #[test] alone.\n", stderr);
    over(REFUSED);
}
void clack_sim_refuse(const char *what) { if (simulated()) refuse(what); }
void clack_sim_c_call(const char *name) {
    if (!simulated()) return;
    char what[160];
    snprintf(what, sizeof what, "call the C function `%s`", name);
    refuse(what);
}
static void seen(int64_t value) { Step *s = step_now(); if (s) { s->value = value; s->shows = true; } }

int64_t clack_std_atom_new(int64_t n);
int64_t clack_std_atom_do(int64_t a, int64_t what, int64_t x, int64_t bits);
int64_t clack_std_atom_swap_if(int64_t a, int64_t x, int64_t y, bool *ok);
int64_t clack_sim_atom_new(int64_t n) {
    int64_t a = clack_std_atom_new(n);
    if (simulated()) object((void *)(intptr_t)a, O_ATOMIC, true);
    return a;
}
int64_t clack_sim_atom_do(int64_t a, int64_t what, int64_t x, int64_t bits) {
    static const char *const does[] = {"loads", "stores to", "swaps", "adds to", "subtracts from", "ands", "ors", "xors"};
    if (!simulated()) return clack_std_atom_do(a, what, x, bits);
    point(what >= 0 && what < 8 ? does[what] : "changes");
    touch(object((void *)(intptr_t)a, O_ATOMIC, false), what ? WRITES : READS);
    int64_t r = clack_std_atom_do(a, what, x, bits);
    seen(what == 1 ? x : r);
    return r;
}
int64_t clack_sim_atom_swap_if(int64_t a, int64_t x, int64_t y, bool *ok) {
    if (!simulated()) return clack_std_atom_swap_if(a, x, y, ok);
    point("compares and swaps");
    int64_t r = clack_std_atom_swap_if(a, x, y, ok);
    touch(object((void *)(intptr_t)a, O_ATOMIC, false), *ok ? WRITES : READS);
    seen(r);
    return r;
}
/* The counts of an `Arc`. */
void clack_sim_share_new(void *at) { if (simulated()) object(at, O_ARC, true); }
void clack_sim_share(void *at, const char *does, int mode) {
    if (!simulated() || !at) return;
    point(does); touch(object(at, O_ARC, false), (uint8_t)mode);
}
/* A value that is made at its first use: whoever makes it has it like a lock. */
bool clack_sim_once_first(int64_t *once) {
    if (!simulated()) return clack_once_first(once);
    Object *o = object(once, O_ONCE, false);
    lock_point(o, true, "uses");
    touch(o, *once == 2 ? READS : WRITES);
    bool first = clack_once_first(once);
    if (first) o->owner = me;
    return first;
}
void clack_sim_once_over(int64_t *once) {
    if (!simulated()) return;
    Object *o = object(once, O_ONCE, false);
    if (o->owner == me) give_lock(o);
}
/* std::sync::Mutex and RwLock. */
int64_t clack_std_lock_new(bool shared);
bool clack_std_lock_take(int64_t m, int64_t alone, bool wait);
bool clack_std_lock_bad(int64_t m, bool forget);
int64_t clack_sim_lock_new(bool shared) {
    if (!simulated()) return clack_std_lock_new(shared);
    making = O_LOCK; last_made = NULL;
    int64_t m = clack_std_lock_new(shared);
    making = 0;
    Object *inner = last_made;
    object((void *)(intptr_t)m, O_INNER, true)->inner = inner;
    return m;
}
static Object *lock_in(int64_t m) { Object *o = object((void *)(intptr_t)m, O_INNER, false); return o->inner ? o->inner : o; }
bool clack_sim_lock_take(int64_t m, int64_t alone, bool wait) {
    if (!simulated()) return clack_std_lock_take(m, alone, wait);
    Object *o = lock_in(m);
    if (wait && o->inner == NULL) lock_point(o, o->kind == O_RWLOCK && !alone, o->kind != O_RWLOCK ? "takes" : alone ? "takes, to write," : "takes, to read,");
    else point("tries to take");
    ++me->inside;
    bool got = clack_std_lock_take(m, alone, wait);
    if (me->inside) --me->inside;
    if (!wait) seen(got);
    return got;
}
bool clack_sim_lock_bad(int64_t m, bool forget) {
    if (!simulated()) return clack_std_lock_bad(m, forget);
    Object *o = lock_in(m);
    if (o->owner != me) { point("asks whether a panic has spoilt"); touch(o, forget ? WRITES : READS); }
    return clack_std_lock_bad(m, forget);
}
ClackTask clack_sim_task_spawn(ClackTaskRun does, const ClackOps *ops, void *env) {
    if (!simulated()) return clack_task_spawn(does, ops, env);
    clack_sim_begin("starts");
    making = O_TASK; spawns_task = true;
    int id = task_count;
    ClackTask t = clack_task_spawn(does, ops, env);
    making = 0; spawns_task = false;
    if (task_count > id) {
        for (int k = 0; k < 2; ++k) { Object *o = object(clack_task_part(t.p, k), O_TASK, false); if (o->number < OBJS) run->obj[o->number].task = (uint32_t)id; }
    }
    clack_sim_end();
    return t;
}
/* What the runtime reads of a task without its lock. */
void clack_sim_task_seen(ClackTaskState *t, bool done, bool writes) { if (simulated() && t) touch(object(clack_task_part(t, done), O_TASK, false), writes ? WRITES : READS); }
void clack_sim_task_name(int64_t task, ClackString name) {
    if (simulated()) for (Task *t = tasks; t; t = t->next_all) if (t->state == (void *)(intptr_t)task && t->id < TASKS)
        snprintf(run->task[t->id].name, sizeof run->task[t->id].name, "%.*s", (int)name.len, name.data);
}

/* ---- Where a run ends ---- */
REAL(void, abort, "abort", void)
void abort(void) {
    if (simulated()) over(PANICKED);
    CALL(abort)();
    _exit(134);
}
/* A panic ends a program with 134 and without abort (stop_here in clack_rt.c). */
REAL(void, exit_, "_exit", int)
__attribute__((noreturn)) void _exit(int code) {
    if (code == 134 && simulated()) over(PANICKED);
    CALL(exit_)(code);
    for (;;) {}
}
#if defined(__APPLE__) || defined(__linux__)
/* A task that panics leaves what it was in the middle of. */
REAL(void, longjmp_, "_longjmp", jmp_buf, int)
__attribute__((noreturn)) void _longjmp(jmp_buf to, int value) {
    if (simulated()) { me->inside = 0; making = 0; spawns_task = false; }
    CALL(longjmp_)(to, value);
    _exit(134);
}
#endif
static const char *task_text(char *b, size_t n, uint32_t id) {
    if (!id) snprintf(b, n, "main");
    else if (id < TASKS && *run->task[id].name) snprintf(b, n, "%s", run->task[id].name);
    else snprintf(b, n, "task %u", id);
    return b;
}
static const char *object_text(char *b, size_t n, uint32_t number) {
    char who[40];
    if (!number || number >= OBJS) { snprintf(b, n, "something"); return b; }
    const ObjSeen *o = &run->obj[number];
    if (o->kind == O_TASK) snprintf(b, n, "%s", task_text(who, sizeof who, o->task));
    else if (o->kind == O_FILES) snprintf(b, n, "the files");
    else if (o->at) snprintf(b, n, "%s %u (made at %s)", kind_names[o->kind], o->number, place(o->at));
    else snprintf(b, n, "%s %u", kind_names[o->kind], o->number);
    return b;
}
static void say_stuck(void) {
    char who[40], what[200], holder[40];
    fputs("deadlock: every task waits, and no time runs out\n", stderr);
    for (Task *t = tasks; t; t = t->next_all) {
        if (t->over) continue;
        fprintf(stderr, "  %s", task_text(who, sizeof who, (uint32_t)t->id));
        if (t->start) fprintf(stderr, " (started at %s)", place(t->from));
        fprintf(stderr, " at %s: ", place(t->at));
        if (t->waits == FOR_LOCK && t->on) {
            fprintf(stderr, "waits for %s", object_text(what, sizeof what, t->on->number));
            if (t->on->owner) fprintf(stderr, t->on->owner == t ? ", which it has itself" : ", which %s has", task_text(holder, sizeof holder, (uint32_t)t->on->owner->id));
            else if (t->on->readers) {
                bool again = false;
                for (int i = 0; i < t->reading; ++i) again |= t->read[i] == t->on;
                fputs(again ? ", which it reads already, and somebody waits to write" : ", which others read", stderr);
            }
        } else if (t->waits == FOR_COND) {
            Object *o = t->then->kind == O_LOCK || t->then->kind == O_INNER ? t->on : t->then;
            fprintf(stderr, "%s", t->does ? t->does : "waits for");
            if (o->number < OBJS && (o->kind != O_COND || run->obj[o->number].at)) fprintf(stderr, " %s", object_text(what, sizeof what, o->number));
        } else if (t->waits == FOR_TASK) fputs("waits for a thread to end", stderr);
        else if (t->waits == FOR_FILE) fputs("waits for the lock of a file", stderr);
        else fputs(t->does ? t->does : "waits", stderr);
        fputc('\n', stderr);
    }
}
static _Noreturn void over(int failure) {
    if (failure == ENDLESS) fprintf(stderr, "endless: 4000000 steps, and the clock has not moved: some loop waits for what never comes (now at %s)\n", place(clack_sim_at));
    if (draining && ready_count) run->hot = true;
    if (draining) run_ends();  /* what comes after the end of the test cannot fail it */
    if (!run->failure && failure != ENDED) { run->failure = failure; run->failed_at = clack_sim_at; }
    fflush(stdout); fflush(stderr);
    if (failure == PANICKED && run->how == FORCED && !draining && me->id == 0) drain(101);
    _exit(failure == ENDED ? 0 : 101);
}

/* ---- What is not simulated ---- */
#define REFUSE(ret, name, says, params, args) \
    REAL(ret, name, #name, params) \
    ret name(params) { if (simulated()) refuse(says); return CALL(name)(args); }
#define P(...) __VA_ARGS__
REFUSE(int, socket, "open a socket", P(int a, int b, int c), P(a, b, c))
REFUSE(int, socketpair, "open a socket", P(int a, int b, int c, int d[2]), P(a, b, c, d))
REFUSE(int, getaddrinfo, "look up a host", P(const char *a, const char *b, const struct addrinfo *c, struct addrinfo **d), P(a, b, c, d))
REFUSE(int, execv, "start a program", P(const char *a, char *const b[]), P(a, b))
REFUSE(int, execvp, "start a program", P(const char *a, char *const b[]), P(a, b))
REFUSE(int, posix_spawn, "start a program", P(pid_t *a, const char *b, const posix_spawn_file_actions_t *c, const posix_spawnattr_t *d, char *const e[], char *const f[]), P(a, b, c, d, e, f))
REFUSE(int, posix_spawnp, "start a program", P(pid_t *a, const char *b, const posix_spawn_file_actions_t *c, const posix_spawnattr_t *d, char *const e[], char *const f[]), P(a, b, c, d, e, f))
REFUSE(int, kill, "send a signal", P(pid_t a, int b), P(a, b))
REAL(pid_t, getpid, "getpid", void)
pid_t getpid(void) { return simulated() ? 4711 : CALL(getpid)(); }  /* the same in each run, or a token would not repeat what depends on it */
REAL(pid_t, fork, "fork", void)
pid_t fork(void) { if (simulated()) refuse("start a program"); return CALL(fork)(); }
REAL(int, poll, "poll", struct pollfd *, nfds_t, int)
int poll(struct pollfd *fds, nfds_t n, int ms) {
    if (!simulated()) return CALL(poll)(fds, n, ms);
    int64_t until = ms < 0 ? 0 : now + (int64_t)ms * 1000000;
    for (;;) {
        int r = CALL(poll)(fds, n, 0);
        if (r || !ms || (until && now >= until)) return r;
        if (until) sleep_until(until);
        else if (ready_count > 1) sched_yield();
        else return CALL(poll)(fds, n, -1);
    }
}

/* ---- Numbers by chance: the same for the same seed ---- */
static void chance(void *to, size_t n) {
    for (uint8_t *b = to; n;) { uint64_t x = roll(&me->dice); size_t k = n < 8 ? n : 8; memcpy(b, &x, k); b += k; n -= k; }
}
REAL(int, getentropy, "getentropy", void *, size_t)
int getentropy(void *to, size_t n) { if (!simulated()) return CALL(getentropy)(to, n); chance(to, n); return 0; }
#ifdef __APPLE__
REAL(void, arc4random_buf, "arc4random_buf", void *, size_t)
void arc4random_buf(void *to, size_t n) { if (simulated()) chance(to, n); else CALL(arc4random_buf)(to, n); }
#else
REAL(ssize_t, getrandom, "getrandom", void *, size_t, unsigned)
ssize_t getrandom(void *to, size_t n, unsigned how) { if (!simulated()) return CALL(getrandom)(to, n, how); chance(to, n); return (ssize_t)n; }
#endif

/* ---- Files ----
 * With `files` a test has a tree of its own in memory, which begins with the working folder, the folder for temporary files and /tmp, all
 * empty. Without it the files are the real ones, and the run says so. */
enum { FD0 = 20000, FDS = 4096, WAYS = 40 };
struct Entry;
typedef struct Node {
    struct Node *up;            /* of a folder */
    struct Entry *entries;
    uint8_t *data;              /* of a file, or where a link leads */
    size_t len, cap, count, room;
    mode_t mode;
    uint64_t number;
    int links, open, locked;    /* locked: how many have it with flock, -1 for one alone */
    int64_t changed, looked;
    char device;                /* r: chance, n: nothing */
} Node;
typedef struct Entry { char *name; Node *node; } Entry;
typedef struct { size_t at; int holds, files; } Open;  /* what a file and its copies (try_clone) share */
typedef struct { Node *node; Open *open; int how; bool used; char path[40]; } File;
typedef struct Folder { struct Folder *next; Node *node; size_t at; int fd; struct dirent entry; } Folder;
static File file[FDS];
static Folder *folders;
static Node *root, *here;
static uint64_t nodes;
static bool real_fd[1024];  /* opened by the test, outside of the simulation */
static const char *opening;  /* the path of the file that is opened */
static Object *all_files(void) { static char files; return object(&files, O_FILES, false); }

static Node *node_new(mode_t mode) {
    Node *n = clack_calloc(1, sizeof *n);
    n->mode = mode; n->number = ++nodes; n->links = 1; n->changed = n->looked = now;
    return n;
}
static void node_free(Node *n) { if (!n->links && !n->open) { free(n->data); free(n->entries); free(n); } }
static Entry *entry_of(Node *d, const char *name, size_t len) {
    for (size_t i = 0; i < d->count; ++i) if (!strncmp(d->entries[i].name, name, len) && !d->entries[i].name[len]) return &d->entries[i];
    return NULL;
}
static void entry_add(Node *d, const char *name, Node *n) {
    if (d->count == d->room) d->entries = clack_realloc(d->entries, (d->room = d->room ? 2 * d->room : 8) * sizeof *d->entries);
    char *own = clack_alloc(strlen(name) + 1);
    strcpy(own, name);
    d->entries[d->count++] = (Entry){own, n};
    if (S_ISDIR(n->mode)) n->up = d;
    d->changed = now;
}
static void entry_remove(Node *d, Entry *e) {
    free(e->name);
    size_t i = (size_t)(e - d->entries);
    memmove(e, e + 1, (--d->count - i) * sizeof *e);  /* the others keep their order */
    d->changed = now;
}
/* Where a path leads. `dir` and `last`: the folder and the name in it, also when there is nothing there yet. */
static Node *walk(Node *from, const char *path, bool follow, Node **dir, char *last, int *ways) {
    Node *at = *path == '/' ? root : from;
    if (dir) *dir = NULL;
    if (!*path) { errno = ENOENT; return NULL; }
    while (*path == '/') ++path;
    if (dir && !*path) { *dir = at; strcpy(last, "."); }
    while (*path) {
        size_t len = strcspn(path, "/");
        const char *rest = path + len;
        while (*rest == '/') ++rest;
        if (!S_ISDIR(at->mode)) { errno = ENOTDIR; return NULL; }
        if (!(at->mode & S_IXUSR)) { errno = EACCES; return NULL; }
        if (len > NAME_MAX) { errno = ENAMETOOLONG; return NULL; }
        if (dir && !*rest) { *dir = at; memcpy(last, path, len); last[len] = 0; }
        Node *next;
        if (len == 1 && *path == '.') next = at;
        else if (len == 2 && path[0] == '.' && path[1] == '.') next = at->up ? at->up : at;
        else {
            Entry *e = entry_of(at, path, len);
            if (!e) { if (*rest && dir) *dir = NULL; errno = ENOENT; return NULL; }
            next = e->node;
        }
        if (S_ISLNK(next->mode) && (*rest || follow || path[len] == '/')) {
            if (++*ways > WAYS) { errno = ELOOP; return NULL; }
            next = walk(at, (const char *)next->data, true, *rest ? NULL : dir, last, ways);
            if (!next) return NULL;
        }
        if (path[len] == '/' && !S_ISDIR(next->mode)) { errno = ENOTDIR; return NULL; }
        at = next; path = rest;
    }
    return at;
}
static Node *find(int dirfd, const char *path, bool follow, Node **dir, char *last) {
    int ways = 0;
    Node *from = dirfd >= FD0 && dirfd < FD0 + FDS && file[dirfd - FD0].used ? file[dirfd - FD0].node : here;
    return walk(from, path, follow, dir, last, &ways);
}
static void make_way(const char *path) {
    char part[PATH_MAX], last[NAME_MAX + 1];
    if (!path || *path != '/') return;
    snprintf(part, sizeof part, "%s", path);
    for (char *p = part + 1; ; ++p) if (!*p || *p == '/') {
        char was = *p; *p = 0;
        Node *dir, *n = p > part + 1 ? find(-1, part, true, &dir, last) : root;
        if (!n && dir) entry_add(dir, last, node_new(S_IFDIR | 0755));
        *p = was;
        if (!was) return;
    }
}
REAL(char *, getcwd, "getcwd", char *, size_t)
static void files_begin(void) {
    char cwd[PATH_MAX];
    root = node_new(S_IFDIR | 0755);
    make_way("/tmp"); make_way(getenv("TMPDIR")); make_way(getenv("HOME"));
    if (CALL(getcwd)(cwd, sizeof cwd)) { make_way(cwd); here = find(-1, cwd, true, NULL, NULL); }
    if (!here) here = root;
}

/* Before each call that has to do with files. In memory: true, or false with an error that was put there on purpose. */
static void files_step(const char *does, bool writes, const char *path) {
    if (!files_in_memory) run->real_files = true;
    if (!me->inside) point(does);
    touch(all_files(), writes ? WRITES : READS);
    Step *s = step_now();
    size_t n = path ? strlen(path) : 0;
    if (s && n) snprintf(s->path, sizeof s->path, "%s", n < sizeof s->path ? path : path + n - sizeof s->path + 1);
}
static bool fault(int a, int b) {
    if (!with_faults) return false;
    int errs[] = {a, b};
    uint32_t k = choice(SW_FAULT, ++me->faults, b ? 3 : 2, 0);
    touch(all_files(), WRITES);
    if (!k) return false;
    ++run->faults;
    errno = errs[k - 1];
    Step *s = step_now();
    if (s) s->more = strerror(errno);
    return true;
}
static int file_new(Node *n, int how) {
    for (int i = 0; i < FDS; ++i) if (!file[i].used) {
        file[i] = (File){.node = n, .open = clack_calloc(1, sizeof(Open)), .how = how, .used = true}; file[i].open->files = 1;
        size_t len = opening ? strlen(opening) : 0;  /* only until here: the text is the caller's */
        if (len) snprintf(file[i].path, sizeof file[i].path, "%s", len < sizeof file[i].path ? opening : opening + len - sizeof file[i].path + 1);
        opening = NULL; ++n->open;
        return FD0 + i;
    }
    errno = EMFILE;
    return -1;
}
static File *file_at(int fd) { return fd >= FD0 && fd < FD0 + FDS && file[fd - FD0].used ? &file[fd - FD0] : NULL; }
static bool ours(int fd) { return on && fd >= FD0 && fd < FD0 + FDS; }
static bool in_memory(void) { return simulated() && files_in_memory; }

static int open_at(int dirfd, const char *path, int how, mode_t mode) {
    static Node *device[2];
    int d = !strcmp(path, "/dev/urandom") || !strcmp(path, "/dev/random") ? 0 : !strcmp(path, "/dev/null") ? 1 : -1;
    if (d >= 0) {
        if (!device[d]) { device[d] = node_new(S_IFCHR | 0666); device[d]->device = "rn"[d]; }
        return file_new(device[d], how);
    }
    bool writes = (how & O_ACCMODE) != O_RDONLY;
    Node *dir; char last[NAME_MAX + 1];
    opening = NULL;
    files_step(how & O_CREAT ? "makes or opens" : writes ? "opens, to write," : "opens", how & (O_CREAT | O_TRUNC), path);
    if (fault(writes ? ENOSPC : EIO, EMFILE)) return -1;
    Node *n = find(dirfd, path, !(how & O_NOFOLLOW) && !(how & O_CREAT && how & O_EXCL), &dir, last);
    if (!n) {
        if (!(how & O_CREAT) || errno != ENOENT || !dir) return -1;
        if (path[strlen(path) - 1] == '/') { errno = EISDIR; return -1; }
        if (!(dir->mode & S_IWUSR)) { errno = EACCES; return -1; }
        n = node_new(S_IFREG | (mode & 07777 & ~(mode_t)022));
        entry_add(dir, last, n);
        opening = path; return file_new(n, how);
    }
    if (how & O_CREAT && how & O_EXCL) { errno = EEXIST; return -1; }
    if (S_ISLNK(n->mode)) { errno = ELOOP; return -1; }
    if (how & O_DIRECTORY && !S_ISDIR(n->mode)) { errno = ENOTDIR; return -1; }
    if (writes && S_ISDIR(n->mode)) { errno = EISDIR; return -1; }
    if ((writes && !(n->mode & S_IWUSR)) || ((how & O_ACCMODE) != O_WRONLY && !(n->mode & S_IRUSR))) { errno = EACCES; return -1; }
    if (how & O_TRUNC && writes) { n->len = 0; n->changed = now; }
    opening = path; return file_new(n, how);
}
REAL(int, open, "open", const char *, int, ...)
REAL(int, openat, "openat", int, const char *, int, ...)
static bool chance_or_nothing(const char *path) { return !strcmp(path, "/dev/urandom") || !strcmp(path, "/dev/random"); }
static int opened_real(int fd) { if (fd >= 0 && fd < 1024) real_fd[fd] = simulated(); return fd; }
int open(const char *path, int how, ...) {
    va_list ap; va_start(ap, how); mode_t mode = how & O_CREAT ? (mode_t)va_arg(ap, int) : 0; va_end(ap);
    if (in_memory() || (simulated() && chance_or_nothing(path))) return open_at(-1, path, how, mode);
    if (simulated()) files_step("opens the real file", how & O_CREAT, path);
    return opened_real(CALL(open)(path, how, mode));
}
int openat(int dir, const char *path, int how, ...) {
    va_list ap; va_start(ap, how); mode_t mode = how & O_CREAT ? (mode_t)va_arg(ap, int) : 0; va_end(ap);
    if (in_memory()) return open_at(dir, path, how, mode);
    if (simulated()) files_step("opens the real file", how & O_CREAT, path);
    return opened_real(CALL(openat)(dir, path, how, mode));
}
static void unlock_file(File *f) {
    if (!f->open->holds) return;
    f->node->locked = f->open->holds < 0 ? 0 : f->node->locked - 1; f->open->holds = 0;
    for (Task *t = tasks; t; t = t->next_all) if (t->waits == FOR_FILE && !t->over && !t->ready) { t->waits = RUNS; grant(t, run->steps); }
}
REAL(int, close, "close", int)
int close(int fd) {
    if (!ours(fd)) { if (fd >= 0 && fd < 1024) real_fd[fd] = false; return CALL(close)(fd); }
    File *f = file_at(fd);
    if (!f) { errno = EBADF; return -1; }
    if (!--f->open->files) { if (f->open->holds) unlock_file(f); clack_free(f->open); }
    f->used = false; --f->node->open;
    if (!f->node->device) node_free(f->node);
    return 0;
}
static ssize_t read_at(File *f, void *to, size_t n, size_t at, bool moves) {
    if (!f || (f->how & O_ACCMODE) == O_WRONLY) { errno = EBADF; return -1; }
    if (f->node->device) { if (f->node->device == 'n') return 0; chance(to, n); return (ssize_t)n; }
    if (S_ISDIR(f->node->mode)) { errno = EISDIR; return -1; }
    files_step("reads", false, f->path);
    if (fault(EIO, 0)) return -1;
    size_t left = at < f->node->len ? f->node->len - at : 0;
    if (n > left) n = left;
    if (n) memcpy(to, f->node->data + at, n);
    if (moves) f->open->at = at + n;
    f->node->looked = now;
    return (ssize_t)n;
}
#define LONGEST ((size_t)1 << 32)  /* of a file in memory: beyond it is what a disk calls too large */
static bool grow(Node *n, size_t len) {
    if (len > LONGEST) { errno = EFBIG; return false; }
    if (len > n->cap) {
        size_t cap = n->cap ? n->cap : 256;
        while (cap < len) cap *= 2;
        n->data = clack_realloc(n->data, cap); n->cap = cap;
    }
    if (len > n->len) memset(n->data + n->len, 0, len - n->len);
    return true;
}
static ssize_t write_at(File *f, const void *from, size_t n, size_t at, bool moves) {
    if (!f || (f->how & O_ACCMODE) == O_RDONLY) { errno = EBADF; return -1; }
    if (f->node->device) return (ssize_t)n;
    files_step("writes to", true, f->path);
    if (fault(ENOSPC, EIO)) return -1;
    if (f->how & O_APPEND) at = moves ? f->node->len : at;
    if (n) {
        if (at > LONGEST || !grow(f->node, at + n)) { errno = EFBIG; return -1; }
        memcpy(f->node->data + at, from, n);
        if (at + n > f->node->len) f->node->len = at + n;
    }
    if (moves) f->open->at = at + n;
    f->node->changed = now;
    return (ssize_t)n;
}
static void real_step(int fd, bool writes) { if (simulated() && fd >= 0 && fd < 1024 && real_fd[fd]) files_step(writes ? "writes to a real file" : "reads a real file", writes, NULL); }
REAL(ssize_t, read, "read", int, void *, size_t)
REAL(ssize_t, write, "write", int, const void *, size_t)
REAL(ssize_t, pread, "pread", int, void *, size_t, off_t)
REAL(ssize_t, pwrite, "pwrite", int, const void *, size_t, off_t)
REAL(off_t, lseek, "lseek", int, off_t, int)
REAL(int, ftruncate, "ftruncate", int, off_t)
REAL(int, fsync, "fsync", int)
ssize_t read(int fd, void *to, size_t n) { if (ours(fd)) { File *f = file_at(fd); return read_at(f, to, n, f ? f->open->at : 0, true); } real_step(fd, false); return CALL(read)(fd, to, n); }
ssize_t write(int fd, const void *from, size_t n) { if (ours(fd)) { File *f = file_at(fd); return write_at(f, from, n, f ? f->open->at : 0, true); } real_step(fd, true); return CALL(write)(fd, from, n); }
ssize_t pread(int fd, void *to, size_t n, off_t at) { if (ours(fd) && at < 0) { errno = EINVAL; return -1; } if (ours(fd)) return read_at(file_at(fd), to, n, (size_t)at, false); real_step(fd, false); return CALL(pread)(fd, to, n, at); }
ssize_t pwrite(int fd, const void *from, size_t n, off_t at) { if (ours(fd) && at < 0) { errno = EINVAL; return -1; } if (ours(fd)) return write_at(file_at(fd), from, n, (size_t)at, false); real_step(fd, true); return CALL(pwrite)(fd, from, n, at); }
off_t lseek(int fd, off_t by, int from) {
    if (!ours(fd)) return CALL(lseek)(fd, by, from);
    File *f = file_at(fd);
    if (!f) { errno = EBADF; return -1; }
    off_t at;
    if (__builtin_add_overflow(by, from == SEEK_CUR ? (off_t)f->open->at : from == SEEK_END ? (off_t)f->node->len : (off_t)0, &at)) { errno = EOVERFLOW; return -1; }
    if (at < 0) { errno = EINVAL; return -1; }
    f->open->at = (size_t)at;
    return at;
}
int ftruncate(int fd, off_t to) {
    if (!ours(fd)) { real_step(fd, true); return CALL(ftruncate)(fd, to); }
    File *f = file_at(fd);
    if (!f || to < 0 || (f->how & O_ACCMODE) == O_RDONLY) { errno = EINVAL; return -1; }
    files_step("changes the length of", true, f->path);
    if (fault(EIO, 0)) return -1;
    if (!grow(f->node, (size_t)to)) return -1;
    f->node->len = (size_t)to; f->node->changed = now;
    return 0;
}
int fsync(int fd) {
    if (!ours(fd)) return CALL(fsync)(fd);
    files_step("syncs", true, file_at(fd) ? file_at(fd)->path : NULL);
    return fault(EIO, 0) ? -1 : 0;
}
static int about(const Node *n, struct stat *st) {
    memset(st, 0, sizeof *st);
    st->st_mode = n->mode; st->st_ino = n->number; st->st_dev = 1; st->st_nlink = (nlink_t)(S_ISDIR(n->mode) ? 2 : n->links);
    st->st_size = (off_t)(S_ISDIR(n->mode) ? 0 : n->len); st->st_blksize = 4096; st->st_blocks = (blkcnt_t)((n->len + 511) / 512);
    st->st_uid = getuid(); st->st_gid = getgid();
    int64_t m = FIRST_DAY * 1000000000 + n->changed - FIRST_NS, a = FIRST_DAY * 1000000000 + n->looked - FIRST_NS;
    struct timespec changed = {(time_t)(m / 1000000000), (long)(m % 1000000000)}, looked_ = {(time_t)(a / 1000000000), (long)(a % 1000000000)};
#ifdef __APPLE__
    st->st_mtimespec = st->st_ctimespec = changed; st->st_atimespec = looked_; st->st_birthtimespec = changed;
#else
    st->st_mtim = st->st_ctim = changed; st->st_atim = looked_;
#endif
    return 0;
}
static int stat_at(int dir, const char *path, struct stat *st, bool follow) {
    files_step("looks for", false, path);
    Node *n = find(dir, path, follow, NULL, NULL);
    return n ? about(n, st) : -1;
}
REAL(int, stat, "stat" INO, const char *, struct stat *)
REAL(int, lstat, "lstat" INO, const char *, struct stat *)
REAL(int, fstat, "fstat" INO, int, struct stat *)
REAL(int, fstatat, "fstatat" INO, int, const char *, struct stat *, int)
int stat(const char *path, struct stat *st) { if (in_memory()) return stat_at(-1, path, st, true); if (simulated()) files_step("looks for the real file", false, path); return CALL(stat)(path, st); }
int lstat(const char *path, struct stat *st) { if (in_memory()) return stat_at(-1, path, st, false); if (simulated()) files_step("looks for the real file", false, path); return CALL(lstat)(path, st); }
int fstat(int fd, struct stat *st) {
    if (!ours(fd)) return CALL(fstat)(fd, st);
    File *f = file_at(fd);
    if (!f) { errno = EBADF; return -1; }
    return about(f->node, st);
}
int fstatat(int dir, const char *path, struct stat *st, int how) { return in_memory() ? stat_at(dir, path, st, !(how & AT_SYMLINK_NOFOLLOW)) : CALL(fstatat)(dir, path, st, how); }

/* Each of these takes a path: in memory by `mine`, else by the system, and the run says that it did. */
#define BY_PATH(ret, name, sym, does, params, args, mine) \
    REAL(ret, name, sym, params) \
    ret name(params) { if (in_memory()) { files_step(does, true, path); mine } if (simulated()) files_step(does, true, path); return CALL(name)(args); }
static int remove_at(int dirfd, const char *path, bool folder) {
    Node *dir; char last[NAME_MAX + 1];
    Node *n = find(dirfd, path, false, &dir, last);
    if (!n) return -1;
    if (fault(EIO, 0)) return -1;
    if (folder != S_ISDIR(n->mode)) { errno = folder ? ENOTDIR : EPERM; return -1; }
    if (folder && n->count) { errno = ENOTEMPTY; return -1; }
    if (n == root || n == here || !strcmp(last, ".") || !strcmp(last, "..")) { errno = EINVAL; return -1; }
    if (!(dir->mode & S_IWUSR)) { errno = EACCES; return -1; }
    entry_remove(dir, entry_of(dir, last, strlen(last)));
    --n->links; node_free(n);
    return 0;
}
static int put(const char *path, Node *n) {  /* a new name for n */
    Node *dir; char last[NAME_MAX + 1];
    if (find(-1, path, false, &dir, last)) { errno = EEXIST; return -1; }
    if (errno != ENOENT || !dir) return -1;
    if (!(dir->mode & S_IWUSR)) { errno = EACCES; return -1; }
    entry_add(dir, last, n);
    return 0;
}
BY_PATH(int, mkdir, "mkdir", "makes the folder", P(const char *path, mode_t mode), P(path, mode), {
    if (fault(ENOSPC, 0)) return -1;
    Node *n = node_new(S_IFDIR | (mode & 0777 & ~(mode_t)022));
    if (!put(path, n)) return 0;
    int e = errno; n->links = 0; node_free(n); errno = e; return -1;
})
BY_PATH(int, unlink, "unlink", "removes", P(const char *path), P(path), { return remove_at(-1, path, false); })
BY_PATH(int, rmdir, "rmdir", "removes the folder", P(const char *path), P(path), { return remove_at(-1, path, true); })
BY_PATH(int, unlinkat, "unlinkat", "removes", P(int dir, const char *path, int how), P(dir, path, how), { return remove_at(dir, path, how & AT_REMOVEDIR); })
BY_PATH(int, symlink, "symlink", "makes the link", P(const char *to, const char *path), P(to, path), {
    Node *n = node_new(S_IFLNK | 0777); size_t len = strlen(to);
    grow(n, len + 1); memcpy(n->data, to, len + 1); n->len = len;
    if (!put(path, n)) return 0;
    int e = errno; n->links = 0; node_free(n); errno = e; return -1;
})
BY_PATH(int, linkat, "linkat", "gives another name to", P(int a, const char *path, int b, const char *to, int how), P(a, path, b, to, how), {
    Node *n = find(a, path, false, NULL, NULL);
    if (!n) return -1;
    if (S_ISDIR(n->mode)) { errno = EPERM; return -1; }
    if (put(to, n)) return -1;
    ++n->links; return 0;
})
static bool ends_in_dots(const char *p) {  /* `a/.`, `..`: no name that could be changed */
    size_t n = strlen(p);
    while (n > 1 && p[n - 1] == '/') --n;
    size_t from = n;
    while (from && p[from - 1] != '/') --from;
    return n - from && n - from <= 2 && p[from] == '.' && p[n - 1] == '.';
}
BY_PATH(int, rename, "rename", "renames", P(const char *path, const char *to), P(path, to), {
    Node *a; Node *b; char x[NAME_MAX + 1]; char y[NAME_MAX + 1];
    if (ends_in_dots(path) || ends_in_dots(to)) { errno = EINVAL; return -1; }
    Node *n = find(-1, path, false, &a, x);
    if (!n || fault(EIO, ENOSPC)) return -1;
    Node *was = find(-1, to, false, &b, y);
    if (!was && (errno != ENOENT || !b)) return -1;
    if (was == n) return 0;
    if (S_ISDIR(n->mode)) for (Node *d = b; d; d = d->up) if (d == n) { errno = EINVAL; return -1; }
    if (!(a->mode & S_IWUSR) || !(b->mode & S_IWUSR)) { errno = EACCES; return -1; }
    if (was) {
        if (S_ISDIR(was->mode) && !S_ISDIR(n->mode)) { errno = EISDIR; return -1; }
        if (!S_ISDIR(was->mode) && S_ISDIR(n->mode)) { errno = ENOTDIR; return -1; }
        if (was->count) { errno = ENOTEMPTY; return -1; }
        entry_remove(b, entry_of(b, y, strlen(y))); --was->links; node_free(was);
    }
    entry_remove(a, entry_of(a, x, strlen(x))); entry_add(b, y, n);
    return 0;
})
BY_PATH(int, chmod, "chmod", "changes the rights of", P(const char *path, mode_t mode), P(path, mode), {
    Node *n = find(-1, path, true, NULL, NULL);
    if (!n) return -1;
    n->mode = (n->mode & S_IFMT) | (mode & 07777); return 0;
})
BY_PATH(int, chown, "chown", "changes the owner of", P(const char *path, uid_t u, gid_t g), P(path, u, g), { return find(-1, path, true, NULL, NULL) ? 0 : -1; })
BY_PATH(int, lchown, "lchown", "changes the owner of", P(const char *path, uid_t u, gid_t g), P(path, u, g), { return find(-1, path, false, NULL, NULL) ? 0 : -1; })
BY_PATH(int, access, "access", "looks for", P(const char *path, int how), P(path, how), {
    Node *n = find(-1, path, true, NULL, NULL);
    if (!n) return -1;
    if (((how & R_OK) && !(n->mode & S_IRUSR)) || ((how & W_OK) && !(n->mode & S_IWUSR)) || ((how & X_OK) && !(n->mode & S_IXUSR))) { errno = EACCES; return -1; }
    return 0;
})
BY_PATH(int, chdir, "chdir", "goes to the folder", P(const char *path), P(path), {
    Node *n = find(-1, path, true, NULL, NULL);
    if (!n) return -1;
    if (!S_ISDIR(n->mode)) { errno = ENOTDIR; return -1; }
    here = n; return 0;
})
BY_PATH(ssize_t, readlink, "readlink", "follows the link", P(const char *path, char *to, size_t room), P(path, to, room), {
    Node *n = find(-1, path, false, NULL, NULL);
    if (!n) return -1;
    if (!S_ISLNK(n->mode)) { errno = EINVAL; return -1; }
    size_t len = n->len < room ? n->len : room;
    memcpy(to, n->data, len); return (ssize_t)len;
})
/* The names from the root to a folder. */
static char *way_to(Node *dir, const char *last, char *to, size_t room) {
    char b[PATH_MAX]; size_t at = sizeof b - 1;
    b[at] = 0;
    if (last && *last) { size_t n = strlen(last); if (n + 1 > at) goto longer; at -= n; memcpy(b + at, last, n); b[--at] = '/'; }
    for (Node *d = dir; d && d->up; d = d->up) for (size_t i = 0; i < d->up->count; ++i) if (d->up->entries[i].node == d) {
        size_t n = strlen(d->up->entries[i].name);
        if (n + 1 > at) goto longer;
        at -= n; memcpy(b + at, d->up->entries[i].name, n); b[--at] = '/';
        break;
    }
    if (!b[at]) b[--at] = '/';
    if (!to) { room = sizeof b - at; to = malloc(room); }
    if (sizeof b - at > room) { errno = ERANGE; return NULL; }
    return to ? strcpy(to, b + at) : NULL;
longer:
    errno = ENAMETOOLONG;
    return NULL;
}
char *getcwd(char *to, size_t room) { return in_memory() ? way_to(here, NULL, to, room) : CALL(getcwd)(to, room); }
REAL(char *, realpath, "realpath" EXT, const char *, char *)
char *realpath(const char *path, char *to) {
    if (!in_memory()) return CALL(realpath)(path, to);
    files_step("looks for", false, path);
    Node *dir; char last[NAME_MAX + 1];
    Node *n = find(-1, path, true, &dir, last);
    if (!n) return NULL;
    return S_ISDIR(n->mode) ? way_to(n, NULL, to, PATH_MAX) : way_to(dir, last, to, PATH_MAX);
}
REAL(int, fchmod, "fchmod", int, mode_t)
int fchmod(int fd, mode_t mode) {
    if (!ours(fd)) return CALL(fchmod)(fd, mode);
    File *f = file_at(fd);
    if (!f) { errno = EBADF; return -1; }
    f->node->mode = (f->node->mode & S_IFMT) | (mode & 07777);
    return 0;
}
REAL(int, futimens, "futimens", int, const struct timespec *)
int futimens(int fd, const struct timespec t[2]) {
    if (!ours(fd)) return CALL(futimens)(fd, t);
    File *f = file_at(fd);
    if (!f) { errno = EBADF; return -1; }
    int64_t wall = FIRST_DAY * 1000000000 - FIRST_NS;
    f->node->looked = t && t[0].tv_nsec != UTIME_NOW ? in_ns(&t[0]) - wall : now;
    f->node->changed = t && t[1].tv_nsec != UTIME_NOW ? in_ns(&t[1]) - wall : now;
    return 0;
}
REAL(int, flock, "flock", int, int)
int flock(int fd, int how) {
    if (!ours(fd)) return CALL(flock)(fd, how);
    File *f = file_at(fd);
    if (!f) { errno = EBADF; return -1; }
    files_step(how & LOCK_UN ? "gives back the lock of" : "takes the lock of", true, f->path);
    unlock_file(f);
    if (how & LOCK_UN) return 0;
    while (how & LOCK_EX ? f->node->locked != 0 : f->node->locked < 0) {
        if (how & LOCK_NB) { errno = EWOULDBLOCK; return -1; }
        wait_here(FOR_FILE, NULL, 0);
        touch(all_files(), WRITES);
    }
    f->open->holds = how & LOCK_EX ? -1 : 1;
    f->node->locked += f->open->holds;
    return 0;
}
REAL(int, fcntl, "fcntl", int, int, ...)
int fcntl(int fd, int what, ...) {
    va_list ap; va_start(ap, what); void *with = va_arg(ap, void *); va_end(ap);
    if (!ours(fd)) return CALL(fcntl)(fd, what, with);
    File *f = file_at(fd);
    if (!f) { errno = EBADF; return -1; }
    if (what == F_GETFL) return f->how;
#ifdef F_FULLFSYNC
    if (what == F_FULLFSYNC) return fsync(fd);
#endif
    if (what == F_GETFD || what == F_SETFD || what == F_SETFL) return 0;
    if (what == F_DUPFD || what == F_DUPFD_CLOEXEC) { int to = file_new(f->node, f->how); if (to >= 0) { File *copy = &file[to - FD0]; clack_free(copy->open); copy->open = f->open; ++f->open->files; memcpy(copy->path, f->path, sizeof copy->path); } return to; }
    errno = EINVAL;
    return -1;
}
static int temporary(char *path, int how) {
    size_t n = strlen(path);
    if (n < 6 || strcmp(path + n - 6, "XXXXXX")) { errno = EINVAL; return -1; }
    for (int tries = 0; tries < 100; ++tries) {
        uint64_t x = roll(&me->dice);
        for (size_t i = n - 6; i < n; ++i, x /= 36) path[i] = "0123456789abcdefghijklmnopqrstuvwxyz"[x % 36];
        int fd = open_at(-1, path, O_RDWR | O_CREAT | O_EXCL | how, 0600);
        if (fd >= 0 || errno != EEXIST) return fd;
    }
    return -1;
}
REAL(int, mkostemp, "mkostemp", char *, int)
REAL(int, mkstemp, "mkstemp", char *)
int mkostemp(char *path, int how) { if (in_memory()) return temporary(path, how); if (simulated()) files_step("makes a real file like", true, path); return opened_real(CALL(mkostemp)(path, how)); }
int mkstemp(char *path) { if (in_memory()) return temporary(path, 0); if (simulated()) files_step("makes a real file like", true, path); return opened_real(CALL(mkstemp)(path)); }

/* Folders that are read. */
static DIR *folder_new(int fd) {
    File *f = file_at(fd);
    if (!f || !S_ISDIR(f->node->mode)) { errno = f ? ENOTDIR : EBADF; return NULL; }
    Folder *d = clack_calloc(1, sizeof *d);
    d->node = f->node; d->fd = fd; d->next = folders; folders = d;
    return (DIR *)(void *)d;
}
static Folder *folder_of(DIR *d) { Folder *f = on ? folders : NULL; while (f && f != (Folder *)(void *)d) f = f->next; return f; }
REAL(DIR *, opendir, "opendir" INO, const char *)
REAL(DIR *, fdopendir, "fdopendir" INO, int)
REAL(struct dirent *, readdir, "readdir" INO, DIR *)
REAL(void, rewinddir, "rewinddir" INO, DIR *)
REAL(int, closedir, "closedir", DIR *)
DIR *opendir(const char *path) {
    if (!in_memory()) { if (simulated()) files_step("reads the real folder", false, path); return CALL(opendir)(path); }
    int fd = open_at(-1, path, O_RDONLY | O_DIRECTORY, 0);
    return fd < 0 ? NULL : folder_new(fd);
}
DIR *fdopendir(int fd) { return ours(fd) ? folder_new(fd) : CALL(fdopendir)(fd); }
struct dirent *readdir(DIR *d) {
    Folder *f = folder_of(d);
    if (!f) return CALL(readdir)(d);
    if (f->at >= f->node->count) return NULL;
    const Entry *e = &f->node->entries[f->at++];
    memset(&f->entry, 0, sizeof f->entry);
    snprintf(f->entry.d_name, sizeof f->entry.d_name, "%s", e->name);
    f->entry.d_ino = e->node->number;
    f->entry.d_type = S_ISDIR(e->node->mode) ? DT_DIR : S_ISLNK(e->node->mode) ? DT_LNK : DT_REG;
#ifdef __APPLE__
    f->entry.d_namlen = (uint16_t)strlen(f->entry.d_name);
#endif
    return &f->entry;
}
void rewinddir(DIR *d) { Folder *f = folder_of(d); if (f) f->at = 0; else CALL(rewinddir)(d); }
int closedir(DIR *d) {
    Folder *f = folder_of(d);
    if (!f) return CALL(closedir)(d);
    for (Folder **p = &folders; *p; p = &(*p)->next) if (*p == f) { *p = f->next; break; }
    int r = close(f->fd);
    free(f);
    return r;
}

/* A FILE of the C library over one of ours. */
#ifdef __APPLE__
static int stream_read(void *f, char *to, int n) { return (int)read((int)(intptr_t)f, to, (size_t)n); }
static int stream_write(void *f, const char *from, int n) { return (int)write((int)(intptr_t)f, from, (size_t)n); }
static fpos_t stream_seek(void *f, fpos_t by, int from) { return lseek((int)(intptr_t)f, by, from); }
static int stream_close(void *f) { return close((int)(intptr_t)f); }
static FILE *stream(int fd, const char *mode) {
    FILE *f = funopen((void *)(intptr_t)fd, stream_read, *mode == 'r' && !strchr(mode, '+') ? NULL : stream_write, stream_seek, stream_close);
    if (f) f->_file = (short)fd;  /* for fileno */
    return f;
}
#else
static ssize_t stream_read(void *f, char *to, size_t n) { return read((int)(intptr_t)f, to, n); }
static ssize_t stream_write(void *f, const char *from, size_t n) { ssize_t r = write((int)(intptr_t)f, from, n); return r < 0 ? 0 : r; }
#ifdef __GLIBC__
typedef off64_t StreamPlace;
#else
typedef off_t StreamPlace;  /* musl: 64 bits everywhere, and no other name for it */
#endif
static int stream_seek(void *f, StreamPlace *at, int from) { off_t r = lseek((int)(intptr_t)f, (off_t)*at, from); if (r < 0) return -1; *at = r; return 0; }
static int stream_close(void *f) { return close((int)(intptr_t)f); }
static struct { FILE *f; int fd; } streams[64];
static FILE *stream(int fd, const char *mode) {
    FILE *f = fopencookie((void *)(intptr_t)fd, mode, (cookie_io_functions_t){stream_read, stream_write, stream_seek, stream_close});
    static size_t next;
    if (f) { streams[next].f = f; streams[next++].fd = fd; next %= 64; }
    return f;
}
REAL(int, fileno, "fileno", FILE *)
int fileno(FILE *f) {
    int fd = CALL(fileno)(f);
    if (fd < 0 && on) for (size_t i = 64; i-- > 0;) if (streams[i].f == f && file_at(streams[i].fd)) return streams[i].fd;
    return fd;
}
#endif
REAL(FILE *, fopen, "fopen" EXT, const char *, const char *)
REAL(FILE *, fdopen, "fdopen" EXT, int, const char *)
FILE *fopen(const char *path, const char *mode) {
    if (!in_memory()) { if (simulated()) files_step("opens the real file", *mode != 'r', path); return CALL(fopen)(path, mode); }
    bool both = strchr(mode, '+') != NULL;
    int fd = open_at(-1, path, (both ? O_RDWR : *mode == 'r' ? O_RDONLY : O_WRONLY) | (*mode == 'r' ? 0 : O_CREAT) | (*mode == 'w' ? O_TRUNC : *mode == 'a' ? O_APPEND : 0), 0666);
    return fd < 0 ? NULL : stream(fd, mode);
}
FILE *fdopen(int fd, const char *mode) { return ours(fd) ? stream(fd, mode) : CALL(fdopen)(fd, mode); }
REAL(void *, mmap, "mmap", void *, size_t, int, int, int, off_t)
void *mmap(void *at, size_t n, int may, int how, int fd, off_t from) {
    if (!ours(fd)) return CALL(mmap)(at, n, may, how, fd, from);
    File *f = file_at(fd);
    void *m = f ? CALL(mmap)(at, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0) : MAP_FAILED;
    if (m != MAP_FAILED && (size_t)from < f->node->len) { size_t left = f->node->len - (size_t)from; memcpy(m, f->node->data + from, left < n ? left : n); }
    return m;
}
/* ---- One run ---- */
static int end_code;
static void run_begins(Run *r) {
    run = r; now = FIRST_NS; r->time = now; dice = r->dice; lowest = UINT64_C(1) << 61;
    for (size_t i = 0; i < 8; ++i) change_at[i] = (uint32_t)(roll(&dice) % (r->length ? r->length : 1));
    faults_left = with_faults ? 1 + (int)(roll(&dice) % 2) : 0;
    if (r->dev_count) {
        dev_table = calloc(2 * DEVS, sizeof *dev_table);
        for (uint32_t i = 0; i < r->dev_count; ++i) { uint64_t h = dev_key(&r->dev[i]) % (2 * DEVS); while (dev_table[h]) h = (h + 1) % (2 * DEVS); dev_table[h] = i + 1; }
    }
    if (pthread_key_create(&leaving, leaves)) { fputs("clack: cannot start a simulated test\n", stderr); _exit(2); }
    clack_no_real_time = true;
    me = new_task(); me->thread = pthread_self(); set_ready(me, true); set_running(me);
    on = true;
    if (files_in_memory) files_begin();
}
static _Noreturn void run_ends(void) {
    for (Task *t = tasks; t; t = t->next_all) if (!t->over && t->waits == FOR_LOCK && !t->in_line && t->on) {  /* what it was about to do */
        Step *s = &run->ring[run->steps++ % RING];
        *s = (Step){.task = (uint16_t)t->id, .before = (uint16_t)t->id, .phantom = true, .accesses = 1};
        s->access[0] = t->on->id; s->mode[0] = WRITES;
    }
    fflush(stdout); fflush(stderr);
    _exit(end_code);
}
/* The test is over. To know what else could have happened, the others go on until they wait for time: what they were about to do may have
 * mattered, had it come first. */
static _Noreturn void drain(int code) {
    draining = true; end_code = code; run->ended_at = run->steps;
    me->over = true; set_ready(me, false);
    if (!ready_count) run_ends();
    Task *to = choose(me, false);
    set_running(to);
    turn_give(&to->turn);
    for (;;) pause();
}
int clack_sim_over(int code) {
    if (!simulated()) return code;
    if (code) { run->failure = ENDED; run->failed_at = clack_sim_at; }
    if (run->how == FORCED && !draining) drain(code);
    run->ended_at = run->steps;
    return code;
}

/* ---- Many runs ---- */
static struct { int64_t schedules, preemptions, limit; bool asked, all, seeded, replay; uint64_t seed; char token[8192]; } want;
static uint32_t name_hash(const char *s) { uint32_t h = 2166136261u; while (*s) h = (h ^ (uint8_t)*s++) * 16777619u; return h; }
/* Takes what is ours out of the arguments of the test program, and leaves it where each test finds it. */
bool clack_sim_args(int *argc, char **argv) {
    static const char *const ours_[] = {"--schedules", "--seed", "--preemptions", "--limit", "--replay"};
    if (*argc > 1 && !strcmp(argv[1], "--clack-test-id")) return getenv("CLACK_SIM") != NULL;  /* one test, in a process of its own */
    char *said = calloc(1, 9000);
    int kept = 1;
    if (!said) return false;
    for (int i = 1; i < *argc; ++i) {
        size_t k = 0, len = strcspn(argv[i], "=");
        while (k < 5 && (strlen(ours_[k]) != len || strncmp(argv[i], ours_[k], len))) ++k;
        const char *value = k == 5 ? NULL : argv[i][len] ? argv[i] + len + 1 : i + 1 < *argc ? argv[i + 1] : "";
        if (k == 4 && value && strncmp(value, "cs1-", 4) && *value) value = NULL;  /* of a test with parameters */
        if (k == 1 && value) { argv[kept++] = argv[i]; if (!argv[i][len] && i + 1 < *argc) argv[kept++] = argv[i + 1]; }  /* theirs, too */
        if (value && !argv[i][len] && i + 1 < *argc) ++i;
        if (!value) { argv[kept++] = argv[i]; continue; }
        bool number = *value && strspn(value, "0123456789") == strlen(value) && strlen(value) < 19, fits = k == 4 ? !strncmp(value, "cs1-", 4) && strlen(value) < 8000 : number;
        if ((k == 0 && !strcmp(value, "all")) || (k == 2 && !strcmp(value, "any"))) fits = true;
        if (!fits) { fprintf(stderr, "error: %s needs %s\n", ours_[k], k == 0 ? "a number or `all`" : k == 2 ? "a number or `any`" : k == 4 ? "a token that a failed test has printed" : "a number"); exit(2); }
        snprintf(said + strlen(said), 9000 - strlen(said), "%s=%s;", ours_[k] + 2, value);
    }
    argv[kept] = NULL; *argc = kept;
    bool any_ = *said;
    if (any_) setenv("CLACK_SIM", said, 1); else unsetenv("CLACK_SIM");
    free(said);
    return any_;
}
static void read_wants(void) {
    const char *s = getenv("CLACK_SIM"), *v;
    want.preemptions = -1; want.limit = 100000;
#define SAID(name) (s && (v = strstr(s, name "=")) ? v + sizeof name : NULL)
    if (SAID("schedules")) { v = SAID("schedules"); want.asked = true; want.all = *v == 'a'; want.schedules = want.all ? 0 : strtoll(v, NULL, 10); }
    if (SAID("preemptions")) { v = SAID("preemptions"); want.preemptions = *v == 'a' ? INT32_MAX : strtoll(v, NULL, 10); }
    if (SAID("limit")) want.limit = strtoll(SAID("limit"), NULL, 10);
    if (SAID("seed")) { want.seed = strtoull(SAID("seed"), NULL, 10); want.seeded = want.asked = true; }
    if (SAID("replay")) { v = SAID("replay"); want.replay = want.asked = true; snprintf(want.token, sizeof want.token, "%.*s", (int)strcspn(v, ";"), v); }
}
/* Whether a test is run at all: with a token only the one that it is from. */
bool clack_sim_takes(const char *name) {
    static bool read_;
    if (!read_) { read_wants(); read_ = true; }
    return !want.replay || (uint32_t)strtoul(want.token + 4, NULL, 16) == name_hash(name);
}

static jmp_buf child;
static bool wants_panic;
static const char *panic_text;
static FILE *said_;       /* what a run that has to panic says */
static int64_t runs;
static Run *run_new(void) {
    Run *r = CALL(mmap)(NULL, sizeof *r, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
    if (r == MAP_FAILED) { fputs("error: no memory for a simulated test\n", stderr); exit(2); }
    return r;
}
static void run_reset(Run *r, How how, uint64_t seed) {
    r->how = how; r->seed = seed; r->dice = 0; r->depth = 0; r->length = 0; r->dev_count = 0; r->forced = 0; r->faults = 0;
    r->failure = 0; r->failed_at = NULL; r->steps = r->used = r->made_devs = r->switches = r->preemptions = r->tasks = r->objects = r->ended_at = 0;
    r->real_files = r->hot = r->strayed = r->many = r->known = false; r->sleepers = 0;
}
static pid_t run_start(Run *r, bool quiet) {
    fflush(stdout); fflush(stderr);
    if (said_) { rewind(said_); if (CALL(ftruncate)(fileno(said_), 0)) {} }
    pid_t pid = CALL(fork)();
    if (pid < 0) { fprintf(stderr, "error: cannot start a run of a simulated test: %s\n", strerror(errno)); exit(2); }
    if (pid) return pid;
    if (quiet) {
        const char *out = getenv("CLACK_SIM_OUT");  /* for the tests of this file: what each run prints */
        int nothing = CALL(open)("/dev/null", O_WRONLY), to = out ? CALL(open)(out, O_WRONLY | O_APPEND | O_CREAT, 0600) : nothing;
        dup2(to, 1); dup2(said_ ? fileno(said_) : nothing, 2);
    }
    setenv("CLACK_BACKTRACE", "0", 1);  /* the steps say more */
    run_begins(r);
    _longjmp(child, 1);
}
static int killed_by;     /* the signal that ended the last run without a word of ours */
static bool run_over(Run *r, pid_t pid) {  /* whether it went as it should */
    int status = 0;
    killed_by = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    ++runs;
    if (!r->failure && WIFSIGNALED(status)) killed_by = WTERMSIG(status);
    if (!r->failure && (WIFSIGNALED(status) || WEXITSTATUS(status))) r->failure = WIFSIGNALED(status) || WEXITSTATUS(status) == 134 ? PANICKED : ENDED;  /* 134: a panic (clack_rt.c) */
    if (!wants_panic || r->failure == STUCK || r->failure == ENDLESS || r->failure == REFUSED) return !r->failure;
    if (r->failure != PANICKED) return false;
    if (!*panic_text || !said_) return true;
    char text[4096];
    rewind(said_);
    size_t n = fread(text, 1, sizeof text - 1, said_);
    text[n] = 0;
    return strstr(text, panic_text) != NULL;
}
static bool goes_well(Run *r, bool quiet) { return run_over(r, run_start(r, quiet)); }

static const char *failure_text(const Run *r, char *b, size_t n) {
    static const char *const kinds[] = {"it did not panic", "a panic", "a deadlock", "a loop without end", "something that cannot be simulated", "a result that is an error"};
    snprintf(b, n, "%s%s%s", kinds[r->failure], r->failed_at ? " at " : "", r->failed_at ? place(r->failed_at) : "");
    return b;
}
static int by_place(const void *a, const void *b) {
    const Dev *x = a, *y = b;
    return x->task != y->task ? (x->task > y->task) - (x->task < y->task) : x->what != y->what ? (x->what > y->what) - (x->what < y->what) : (x->count > y->count) - (x->count < y->count);
}
/* Fewer switches with the same failure: parts are left out as long as it stays. */
static uint32_t shrink(Run *r, Dev *dev, uint32_t n, uint64_t seed, int failure, const char *at) {
    Dev *try_ = malloc(sizeof *try_ * DEVS);
    int left = 600;
    for (uint32_t part = n > 1 ? (n + 1) / 2 : 1; n && try_ && left > 0;) {
        bool less = false;
        for (uint32_t from = 0; from < n && left-- > 0;) {
            uint32_t m = 0;
            for (uint32_t i = 0; i < n; ++i) if (i < from || i >= from + part) try_[m++] = dev[i];
            run_reset(r, ORDINARY, seed);
            memcpy(r->dev, try_, m * sizeof *try_); r->dev_count = m;
            if (!goes_well(r, true) && r->failure == failure && r->failed_at == at && r->made_devs <= m) {
                n = r->made_devs; memcpy(dev, r->made, n * sizeof *dev);  /* those that came up */
                less = true;
            } else from += part;
        }
        if (part > 1) part = (part + 1) / 2; else if (!less) break;
        if (part > n) part = n ? n : 1;
    }
    free(try_);
    qsort(dev, n, sizeof *dev, by_place);
    return n;
}
static void say_token(const Run *r, const char *name, const Dev *dev, uint32_t n, bool whole) {
    fprintf(stderr, "cs1-%08x-%llx-", name_hash(name), (unsigned long long)r->seed);
    if (!whole) { fprintf(stderr, "r%d.%llx.%u.%u", (int)r->how, (unsigned long long)r->dice, r->depth, r->length); return; }
    if (!n) fputc('0', stderr);
    for (uint32_t i = 0; i < n; ++i) fprintf(stderr, "%s%u%c%u.%u", i ? "_" : "", dev[i].task, "swf"[dev[i].what], dev[i].count, dev[i].to);
}
static bool read_token(Run *r, const char *token) {
    char *p = strchr(token + 4, '-');
    if (!p) return false;
    uint64_t seed = strtoull(p + 1, &p, 16);
    if (*p != '-') return false;
    run_reset(r, ORDINARY, seed);
    if (*++p == 'r') {
        int how; unsigned long long d; unsigned a, b;
        if (sscanf(p + 1, "%d.%llx.%u.%u", &how, &d, &a, &b) != 4 || how < ORDINARY || how > PRIORITIES) return false;
        r->how = (How)how; r->dice = d; r->depth = a; r->length = b;
        return true;
    }
    if (!strcmp(p, "0")) return true;
    for (;;) {
        Dev d; char what;
        int used = 0;
        if (sscanf(p, "%u%c%u.%u%n", &d.task, &what, &d.count, &d.to, &used) != 4 || !strchr("swf", what) || r->dev_count == DEVS) return false;
        d.what = what == 's' ? SW_SWITCH : what == 'w' ? SW_WAKE : SW_FAULT;
        r->dev[r->dev_count++] = d;
        p += used;
        if (!*p) return true;
        if (*p++ != '_') return false;
    }
}
static void say_time(char *b, size_t n, int64_t ns) {
    if (ns >= 1000000000) snprintf(b, n, "%.6g s", (double)ns / 1e9);
    else if (ns >= 1000000) snprintf(b, n, "%.6g ms", (double)ns / 1e6);
    else snprintf(b, n, "%lld ns", (long long)ns);
}
/* The interleaving, one line for each step that says something. */
static void say_steps(Run *r) {
    run = r;
    uint32_t end = r->ended_at ? r->ended_at : r->steps, first = r->steps > RING ? r->steps - RING : 0, lines = 0, shown = 0, last = UINT32_MAX;
    const uint32_t most = 160, head = 20;
#define SKIP(s) (!(s)->does || (s)->phantom || ((s)->fault && !(s)->value))
    for (uint32_t i = first; i < end; ++i) lines += !SKIP(&r->ring[i % RING]);
    char who[40], what[160], t1[32], t2[32];
    int64_t at = 0;
    fputs("  step  task          does\n", stderr);
    for (uint32_t i = first; i < end; ++i) {
        Step *s = &r->ring[i % RING];
        at += s->tick;
        bool hidden = lines > most && shown >= head && shown < lines - (most - head);
        if (s->tick && !hidden) { say_time(t1, sizeof t1, s->tick); say_time(t2, sizeof t2, at); fprintf(stderr, "        ----          the clock moves on by %s, to %s\n", t1, t2); }
        if (s->picked && s->before_ready && !hidden) fprintf(stderr, "        ----          %s could go on, but ", task_text(who, sizeof who, s->before)), fprintf(stderr, "%s does\n", task_text(who, sizeof who, s->task));
        if (SKIP(s)) continue;
        ++shown;
        if (hidden) { if (shown == head + 1) fprintf(stderr, "        ....          %u more steps\n", lines - most); continue; }
        fprintf(stderr, "  %4u  %-12s  ", shown, last == s->task ? "" : task_text(who, sizeof who, s->task));
        last = s->task;
        if (s->options) fprintf(stderr, s->fault ? "gets an error that the test put there: %s" : "wakes number %s%lld of those that wait", s->fault ? s->more ? s->more : "?" : "", (long long)s->value + 1);
        else {
            fprintf(stderr, "%s%s", s->resumed ? "goes on: " : "", s->does);
            if (!strcmp(s->does, "starts") && s->started) fprintf(stderr, " %s", task_text(who, sizeof who, s->started));
            else if (*s->path) fprintf(stderr, " %s", s->path);
            else if (s->object) fprintf(stderr, " %s", object_text(what, sizeof what, s->object));
            if (s->shows) fprintf(stderr, " -> %lld", (long long)s->value);
        }
        fprintf(stderr, "  (%s)\n", place(s->at));
    }
}
static int report(Run *r, const char *name, int64_t of, uint64_t number) {
    static Dev dev[DEVS];
    char text[400];
    int failure = r->failure, killed = killed_by; const char *at = r->failed_at;
    uint64_t seed = r->seed, dice_ = r->dice; How how = r->how;
    uint32_t n = r->made_devs, was = r->made_devs, depth = r->depth, length = r->length;
    bool whole = n <= DEVS;
    if (whole) {
        memcpy(dev, r->made, n * sizeof *dev);
        n = shrink(r, dev, n, seed, failure, at);
        run_reset(r, ORDINARY, seed);
        memcpy(r->dev, dev, n * sizeof *dev); r->dev_count = n;
    } else { run_reset(r, how, seed); r->dice = dice_; r->depth = depth; r->length = length; }
    bool once = goes_well(r, false);
    fprintf(stderr, "\nsimulated test `%s` failed in interleaving %llu", name, (unsigned long long)number);
    if (of) fprintf(stderr, " of %lld", (long long)of);
    if (once) {
        r->failure = failure; r->failed_at = at;
        if (killed) snprintf(text, sizeof text, "its process ended by signal %d", killed); else failure_text(r, text, sizeof text);
        fprintf(stderr, ": %s, and the same interleaving went well when it was run again. %s. These are the steps that went well\n", text,
                r->real_files ? "It uses real files, which one run leaves to the next; #[test(simulated, files)] has files in memory" :
                "What ended it was not the order of the steps, but the system (an emulator, too little memory) or memory that is not set");
    } else fprintf(stderr, ": %s\n", failure_text(r, text, sizeof text));
    if (whole && was) fprintf(stderr, "shrunk from %u to %u choice%s that differ%s from the ordinary run\n", was, n, n == 1 ? "" : "s", n == 1 ? "s" : "");
    if (r->failure != REFUSED) say_steps(r);
    fputs("run it again: clack test -- --replay ", stderr);
    say_token(r, name, dev, n, whole);
    fputc('\n', stderr);
    return wants_panic && !r->failure ? 0 : 1;  /* the caller looks for a panic itself */
}

/* ---- Every interleaving ----
 * Depth first over the choices, each run from its beginning. Of two steps that do not touch the same thing the order does not matter: only
 * where two do, and nothing else puts them in order, the later one is tried first as well (Flanagan and Godefroid 2005). With a bound on
 * preemptions that is not enough, because the other order may need one more: it is tried where that task's turn began, too (Coons,
 * Musuvathi and McKinley 2013). */
typedef struct { uint64_t ready, back, tried, asleep; Next *steps; int step_count; uint32_t cost; uint16_t chosen, before; bool before_ready, choice, faulty; } Branch;
typedef struct { uint64_t id; uint32_t w[64], r[64], a[64]; } Seen;
static Branch *branch;
static uint32_t (*step_clock)[64];
static Seen *seen_;
static uint32_t seen_room, seen_used;
static void join_clock(uint32_t *to, const uint32_t *from) { for (int i = 0; i < 64; ++i) if (from[i] > to[i]) to[i] = from[i]; }
static Seen *seen_at(uint64_t id) {
    if (2 * (seen_used + 1) > seen_room) {
        uint32_t was = seen_room; Seen *old = seen_;
        seen_room = was ? 2 * was : 256; seen_ = calloc(seen_room, sizeof *seen_); seen_used = 0;
        if (!seen_) { fputs("error: no memory to explore every interleaving\n", stderr); exit(2); }
        for (uint32_t i = 0; i < was; ++i) if (old[i].id) *seen_at(old[i].id) = old[i];
        free(old);
    }
    uint64_t h = mix(id) % seen_room;
    while (seen_[h].id && seen_[h].id != id) h = (h + 1) % seen_room;
    if (!seen_[h].id) { seen_[h].id = id; ++seen_used; }
    return &seen_[h];
}
static bool meet(const Step *a, const Step *b) {
    if (a->all || b->all) return true;
    for (int i = 0; i < a->accesses; ++i) for (int k = 0; k < b->accesses; ++k) if (a->access[i] == b->access[k] && matters(a->mode[i], b->mode[k])) return true;
    return false;
}
static void also_try(uint32_t i, const Step *later, bool bounded) {
    while (i && branch[i].choice) --i;
    uint64_t bit = UINT64_C(1) << later->task;
    if (!(branch[i].ready & bit) && later->by == i + 1) return;  /* it is what let the other one go on */
    branch[i].back |= branch[i].ready & bit ? bit : branch[i].ready;
    if (!bounded) return;
    while (i && (branch[i].choice || branch[i - 1].chosen == branch[i].chosen || branch[i - 1].choice)) --i;
    branch[i].back |= branch[i].ready & bit ? bit : branch[i].ready;
}
static void races(const Run *r, uint32_t n, uint32_t from, bool bounded) {
    static uint32_t clock[64][64], count[64];
    static int64_t before[64];
    memset(clock, 0, sizeof clock); memset(count, 0, sizeof count); memset(before, -1, sizeof before);
    memset(seen_, 0, seen_room * sizeof *seen_); seen_used = 0;
    for (uint32_t j = 0; j < n; ++j) {
        const Step *s = &r->ring[j];
        uint32_t *c = clock[s->task];
        if (s->tick) { uint32_t all[64] = {0}; for (int t = 0; t < 64; ++t) join_clock(all, clock[t]); for (int t = 0; t < 64; ++t) memcpy(clock[t], all, sizeof all); }
        if (j >= from) for (int64_t i = (int64_t)j - 1; i >= 0; --i) {
            const Step *e = &r->ring[i];
            if (e->task == s->task || !meet(e, s) || c[e->task] >= step_clock[i][e->task]) continue;
            also_try((uint32_t)i, s, bounded);
            if (i < before[s->task]) break;  /* what comes before that one was looked at when it was the last */
        }
        if (s->by && s->by <= j) join_clock(c, step_clock[s->by - 1]);
        for (int k = 0; k < s->accesses; ++k) {
            Seen *o = seen_at(s->access[k]);
            join_clock(c, o->w);
            if (s->mode[k] != READS) join_clock(c, o->r);
            if (s->mode[k] != ADDS) join_clock(c, o->a);
        }
        c[s->task] = ++count[s->task];
        for (int k = 0; k < s->accesses; ++k) {
            Seen *o = seen_at(s->access[k]);
            join_clock(s->mode[k] == READS ? o->r : s->mode[k] == ADDS ? o->a : o->w, c);
        }
        memcpy(step_clock[j], c, sizeof step_clock[j]);
        before[s->task] = j;
    }
}
typedef struct { bool cut, hot, real_files, strayed, longer, many, stopped; } Left;
/* False when a run failed: it is in r. */
static bool explore(Run *r, uint32_t bound, bool bounded, Left *left) {
    static uint16_t force[RING];
    static Next asleep[64];
    uint32_t sleepers = 0;
    bool naive = getenv("CLACK_SIM_NAIVE") != NULL;  /* for the tests of this file: without leaving anything out */
    uint32_t forced = 0;
    for (;;) {
        run_reset(r, FORCED, want.seed);
        memcpy(r->force, force, forced * sizeof *force); r->forced = forced;
        memcpy(r->asleep, asleep, sleepers * sizeof *asleep); r->sleepers = sleepers;
        if (!goes_well(r, true)) return false;
        left->hot |= r->hot; left->real_files |= r->real_files; left->strayed |= r->strayed; left->many |= r->many;
        if (r->strayed || r->many) return true;
        uint32_t n = r->steps;
        if (n > RING) { left->longer = true; return true; }
        for (uint32_t k = forced; k < n; ++k) {
            const Step *s = &r->ring[k];
            Branch *b = &branch[k];
            free(b->steps);
            *b = (Branch){.asleep = s->asleep, .ready = s->options ? (UINT64_C(1) << s->options) - 1 : s->phantom ? 0 : s->ready, .chosen = s->options ? (uint16_t)s->value : s->task, .before = s->before,
                          .before_ready = s->before_ready && !s->yields, .choice = s->options != 0};
            if (k) {
                const Branch *a = &branch[k - 1];
                b->cost = a->cost + (!a->choice && a->before_ready && a->chosen != a->before);
                b->faulty = a->faulty;
            }
            b->tried = b->back = s->phantom ? 0 : UINT64_C(1) << b->chosen;
            if (b->choice && !(s->fault && b->faulty)) b->back = b->ready;
            if (naive && !b->choice) b->back = b->ready;
            if (s->fault && s->value) b->faulty = true;
        }
        races(r, n, forced ? forced - 1 : 0, bounded);
        uint32_t k = n;
        int to = -1;
        while (k-- > 0) {
            Branch *b = &branch[k];
            if (!bounded && !naive && !b->choice && b->back & ~b->tried & ~b->asleep) {  /* what was tried last from here sleeps while the others are tried */
                const Step *s = &r->ring[k];
                b->steps = realloc(b->steps, (size_t)(b->step_count + 1) * sizeof *b->steps);
                if (!b->steps) exit(2);
                Next *x = &b->steps[b->step_count++];
                *x = (Next){.accesses = s->accesses, .task = (uint8_t)s->task, .all = s->all};
                memcpy(x->access, s->access, sizeof x->access); memcpy(x->mode, s->mode, sizeof x->mode);
            }
            for (int t = 0; t < 64 && to < 0; ++t) if ((b->back & ~b->tried) >> t & 1) {
                b->tried |= UINT64_C(1) << t;
                if (!b->choice && b->asleep >> t & 1) continue;
                if (!b->choice && b->cost + (b->before_ready && t != b->before) > bound) left->cut = true; else to = t;
            }
            if (to >= 0) break;
        }
        if (to < 0) return true;
        branch[k].chosen = (uint16_t)to;
        if (r->ring[k].fault) branch[k].faulty = to != 0;
        for (uint32_t i = 0; i <= k; ++i) force[i] = branch[i].chosen;
        forced = k + 1;
        /* Who sleeps from here on, each with the step that it was last seen to make. */
        sleepers = 0;
        if (!bounded && !naive) {
            uint64_t known = 0;
            const Branch *b = &branch[k];
            for (int i = 0; i < b->step_count; ++i) if (b->steps[i].task != to || b->choice) { asleep[sleepers++] = b->steps[i]; known |= UINT64_C(1) << b->steps[i].task; }
            uint64_t more = b->choice ? 0 : b->asleep & ~known;
            for (uint32_t i = k; i-- > 0 && more;) for (int q = 0; q < branch[i].step_count; ++q) if (more >> branch[i].steps[q].task & 1) {
                asleep[sleepers++] = branch[i].steps[q]; more &= ~(UINT64_C(1) << branch[i].steps[q].task);
            }
        }
        if (runs >= want.limit) { left->stopped = true; return true; }
    }
}
static int every(Run *r, const char *name) {
    branch = calloc(RING, sizeof *branch); step_clock = calloc(RING, sizeof *step_clock);
    if (!branch || !step_clock) { fputs("error: no memory to explore every interleaving\n", stderr); return 2; }
    seen_at(1);
    Left left = {0};
    /* Few switches first: a failure is found there soonest, and is easiest to read. Then all, if that is not too much; else up to two. */
    int64_t limit = want.limit;
    uint32_t bound = 0;
    for (int turn = 0;; ++turn) {
        static const uint32_t usual[] = {0, 1, UINT32_MAX, 2};
        bound = want.preemptions < 0 ? usual[turn] : want.preemptions == INT32_MAX ? UINT32_MAX : (uint32_t)turn;
        left = (Left){0};
        want.limit = want.preemptions < 0 && turn == 2 && limit > 20000 ? runs + 20000 : limit;
        if (!explore(r, bound, bound != UINT32_MAX, &left)) return report(r, name, 0, (uint64_t)runs);
        if (!left.cut && !left.stopped) break;
        if (want.preemptions < 0 ? turn == 3 : left.stopped || bound >= want.preemptions) break;
    }
    const char *why = left.strayed ? "the test does not do the same in every run, so its interleavings cannot be told apart" : left.many ? "it has more than 64 tasks" :
        left.longer ? "a run has more than 32768 steps" : left.stopped ? "stopped at the limit; --limit N allows more" : left.hot ? "a loop looks again and again without waiting; let it call std::hint::spin_loop or yield_now" :
        left.real_files ? "it uses real files, which one run leaves to the next; #[test(simulated, files)] has files in memory" : NULL;
    printf("%s: %lld interleaving%s, none failed; ", name, (long long)runs, runs == 1 ? "" : "s");
    if (why) printf("not complete: %s\n", why);
    else if (left.cut) printf("complete up to %u preemption%s, and there are interleavings with more\n", bound, bound == 1 ? "" : "s");
    else printf("complete: all that matter were tried\n");
    return 0;
}

/* ---- By chance ---- */
static void by_chance(Run *r, uint64_t i, uint32_t length) {
    run_reset(r, ORDINARY, want.seed + i);
    if (!i && !want.seeded) return;  /* as it goes without any switch that is not needed */
    static const struct { How how; uint32_t depth; } ways[] = {{RANDOM, 1}, {PRIORITIES, 2}, {RANDOM, 4}, {PRIORITIES, 3}, {RANDOM, 16}, {PRIORITIES, 4}};
    r->how = ways[i % 6].how; r->depth = ways[i % 6].depth; r->dice = mix(r->seed ^ UINT64_C(0x5ced)); r->length = length;
}
static int many(const char *name) {
    enum { MOST = 8 };
    long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    int side = said_ ? 1 : cpus > 2 * MOST ? MOST : cpus > 2 ? (int)cpus / 2 : 1;
    Run *slot[MOST]; pid_t pid[MOST] = {0}; uint64_t index[MOST] = {0};
    for (int k = 0; k < side; ++k) slot[k] = run_new();
    uint64_t next = 0, total = (uint64_t)want.schedules, worst = UINT64_MAX;
    uint32_t length = 64;
    int bad = -1;
    bool real_files = false;
    /* The first one alone: how long it is says where to look for the others. */
    by_chance(slot[0], 0, length);
    if (!goes_well(slot[0], true)) return report(slot[0], name, (int64_t)total, 1);
    length = slot[0]->steps; real_files = slot[0]->real_files;
    for (next = 1; next < total || side; ) {
        int busy = 0;
        for (int k = 0; k < side; ++k) {
            if (!pid[k] && next < total && bad < 0) { index[k] = next++; by_chance(slot[k], index[k], length); pid[k] = run_start(slot[k], true); }
            busy += pid[k] != 0;
        }
        if (!busy) break;
        /* In order: the first one that fails is the same however fast each of them is. */
        int k = -1;
        for (int i = 0; i < side; ++i) if (pid[i] && (k < 0 || index[i] < index[k])) k = i;
        bool well = run_over(slot[k], pid[k]);
        pid[k] = 0; real_files |= slot[k]->real_files;
        if (!well && index[k] < worst) { worst = index[k]; bad = k; }
    }
    if (bad >= 0) return report(slot[bad], name, (int64_t)total, worst + 1);
    printf("%s: %llu interleavings by chance, none failed%s\n", name, (unsigned long long)total, real_files ? "; it uses real files, which one run leaves to the next" : "");
    return 0;
}

/* Begins a simulated test. Below 0: go on, this process runs it. Else it is over, with that as its result. */
int clack_sim_test(const char *name, int how, int schedules, const char *panics) {
    files_in_memory = how & 2; with_faults = how & 4; wants_panic = panics != NULL; panic_text = panics ? panics : "";
    read_wants();
    if (!want.asked && schedules > 1) want.schedules = schedules;
    if (!want.replay && !want.all && want.schedules <= 1) {
        Run *r = run_new();
        want.asked = want.asked && want.seeded;
        if (want.seeded) by_chance(r, 0, 1000); else run_reset(r, ORDINARY, 0);
        run_begins(r);
        return -1;
    }
    if (wants_panic && *panic_text) said_ = tmpfile();
    if (setjmp(child)) return -1;
    if (want.replay) {
        Run *r = run_new();
        if (!read_token(r, want.token)) { fputs("error: this token is not whole\n", stderr); return 2; }
        uint32_t asked = r->dev_count;
        bool well = goes_well(r, false);
        char text[400];
        fprintf(stderr, "\nsimulated test `%s`: %s\n", name, r->failure ? failure_text(r, text, sizeof text) : "it goes well in this interleaving");
        if (r->used < asked) fprintf(stderr, "%u of the %u switches of the token did not come up: the test has changed since\n", asked - r->used, asked);
        say_steps(r);
        return wants_panic && !r->failure ? 0 : wants_panic ? 1 : !well;
    }
    if (want.all) {
        Run *r = run_new();
        int code = every(r, name);
        return code || !wants_panic ? code : (run_reset(r, ORDINARY, want.seed), goes_well(r, false), 1);
    }
    int code = many(name);
    if (code || !wants_panic) return code;
    Run *r = run_new();  /* the test runner looks for the panic itself */
    run_reset(r, ORDINARY, want.seed); goes_well(r, false);
    return 1;
}
#else
bool clack_sim_tries = false;
int clack_sim_test(const char *name, int how, int schedules, const char *panics) { (void)name; (void)how; (void)schedules; (void)panics; fputs("error: simulated tests need macOS or Linux\n", stderr); return 1; }
#endif
