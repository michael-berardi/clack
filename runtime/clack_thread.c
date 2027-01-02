/* Clack threads, synchronization, and ordered process batches. Apache-2.0 */
#ifndef _WIN32
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif
#include "clack_rt.h"
#define free(p) clack_free(p)  /* what comes from clack_alloc is not always malloc's */

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdatomic.h>
#include <time.h>
#ifdef _WIN32
#include <sched.h>
#define CLACK_WIN_POSIX
#include "clack_win.h"
/* The functions that a panic leaves stay as they are. Windows's own jump goes through each of them, and where it is told not to, Windows on Arm
 * ends the program. So here are its two halves: what a function has to give back, where it was called, and nothing else. */
#ifdef __x86_64__
_Static_assert(sizeof(jmp_buf) >= 256, "room for the registers");
__attribute__((naked, noinline, noclone, returns_twice)) static int mark_here(void *at) {
    __asm__(
            "movq %rbx, 0(%rcx); movq %rbp, 8(%rcx); movq %rdi, 16(%rcx)\n"
            "movq %rsi, 24(%rcx); movq %r12, 32(%rcx); movq %r13, 40(%rcx)\n"
            "movq %r14, 48(%rcx); movq %r15, 56(%rcx); leaq 8(%rsp), %rdx\n"
            "movq %rdx, 64(%rcx); movq (%rsp), %rdx; movq %rdx, 72(%rcx)\n"
            "stmxcsr 80(%rcx); fnstcw 84(%rcx); movups %xmm6, 96(%rcx)\n"
            "movups %xmm7, 112(%rcx); movups %xmm8, 128(%rcx); movups %xmm9, 144(%rcx)\n"
            "movups %xmm10, 160(%rcx); movups %xmm11, 176(%rcx); movups %xmm12, 192(%rcx)\n"
            "movups %xmm13, 208(%rcx); movups %xmm14, 224(%rcx); movups %xmm15, 240(%rcx)\n"
            "xorl %eax, %eax; ret\n"
    );
}
__attribute__((naked, noinline, noclone, noreturn)) static void go_back(void *at, int value) {
    __asm__(
            "movl %edx, %eax; movups 96(%rcx), %xmm6; movups 112(%rcx), %xmm7\n"
            "movups 128(%rcx), %xmm8; movups 144(%rcx), %xmm9; movups 160(%rcx), %xmm10\n"
            "movups 176(%rcx), %xmm11; movups 192(%rcx), %xmm12; movups 208(%rcx), %xmm13\n"
            "movups 224(%rcx), %xmm14; movups 240(%rcx), %xmm15; ldmxcsr 80(%rcx)\n"
            "fldcw 84(%rcx); movq 0(%rcx), %rbx; movq 8(%rcx), %rbp\n"
            "movq 16(%rcx), %rdi; movq 24(%rcx), %rsi; movq 32(%rcx), %r12\n"
            "movq 40(%rcx), %r13; movq 48(%rcx), %r14; movq 56(%rcx), %r15\n"
            "movq 64(%rcx), %rsp; jmpq *72(%rcx)\n"
    );
}
#define _setjmp(at) mark_here(at)
#define _longjmp(at, value) go_back(at, value)
#else
#define _setjmp(at) (_setjmp)(at, NULL)
#define _longjmp longjmp
#endif
#else
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach/thread_act.h>
#include <mach/thread_policy.h>
#elif defined(__linux__)
#include <sched.h>
#include <sys/syscall.h>
#endif

/* Handles are typed and sharded across 16 independent lock stripes to eliminate
 * global contention across concurrent mutexes, channels, and atomics. */
typedef enum { THREAD, MUTEX, CHANNEL, ATOMIC } Kind;
typedef struct Handle {
    struct Handle *next;
    int64_t id;
    Kind kind;
    atomic_size_t refs;  /* one of them is that of the handle itself, until it is dropped */
    bool dropped;
} Handle;

#define SHARDS 16
#define BUCKETS 256
static pthread_mutex_t shard_locks[SHARDS] = {
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER,
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER,
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER,
    PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER, PTHREAD_MUTEX_INITIALIZER
};
static Handle *handles[BUCKETS];
static _Atomic int64_t next_handle_id = 0;

static inline size_t shard_of(int64_t id) { return (size_t)((uint64_t)id % SHARDS); }

static Handle **lookup(int64_t id) {
    Handle **link = &handles[(uint64_t)id % BUCKETS];
    while (*link && (*link)->id != id) link = &(*link)->next;
    return link;
}

static int64_t publish(Handle *h, Kind kind) {
    for (;;) {
        int64_t id = atomic_fetch_add_explicit(&next_handle_id, 1, memory_order_relaxed) + 1;
        if (id <= 0) {
            atomic_store_explicit(&next_handle_id, 1, memory_order_relaxed);
            id = 1;
        }
        size_t s = shard_of(id);
        pthread_mutex_lock(&shard_locks[s]);
        Handle **link = lookup(id);
        if (!*link) {
            *h = (Handle){.id = id, .kind = kind};
            atomic_init(&h->refs, 1);
            *link = h;
            pthread_mutex_unlock(&shard_locks[s]);
            return id;
        }
        pthread_mutex_unlock(&shard_locks[s]);
    }
}

static Handle *acquire(int64_t id, Kind kind, bool drop) {
    size_t s = shard_of(id);
    pthread_mutex_lock(&shard_locks[s]);
    Handle *h = *lookup(id);
    if (h && h->kind == kind && !h->dropped) {
        if (drop) h->dropped = true;  /* and has the one of the handle */
        else atomic_fetch_add_explicit(&h->refs, 1, memory_order_relaxed);
    } else h = NULL;
    pthread_mutex_unlock(&shard_locks[s]);
    return h;
}

/* Returns true only to the final owner, responsible for destruction. None are left only after the drop, and then nobody gets another. */
static bool release(Handle *h) {
    if (atomic_fetch_sub_explicit(&h->refs, 1, memory_order_acq_rel) != 1) return false;
    size_t s = shard_of(h->id);
    pthread_mutex_lock(&shard_locks[s]);
    *lookup(h->id) = h->next;
    pthread_mutex_unlock(&shard_locks[s]);
    return true;
}

typedef struct {
    Handle handle;
    pthread_t thread;
    ClackThreadFn fn;
    int64_t arg, result;
} Thread;

static void *thread_main(void *arg) {
    Thread *t = arg;
    t->result = t->fn(t->arg);
    return NULL;
}

int64_t clack_thread_spawn(ClackThreadFn fn, int64_t arg) {
    if (!fn) return -1;
    Thread *t = clack_calloc(1, sizeof *t);
    t->fn = fn;
    t->arg = arg;
    if (pthread_create(&t->thread, NULL, thread_main, t)) { free(t); return -1; }
    return publish(&t->handle, THREAD);
}

int64_t clack_thread_join(int64_t handle) {
    size_t s = shard_of(handle);
    pthread_mutex_lock(&shard_locks[s]);
    Handle **link = lookup(handle);
    Thread *t = *link && (*link)->kind == THREAD ? (Thread *)*link : NULL;
    if (!t || pthread_equal(t->thread, pthread_self())) {
        pthread_mutex_unlock(&shard_locks[s]);
        return -1;
    }
    *link = t->handle.next;
    pthread_mutex_unlock(&shard_locks[s]);
    if (pthread_join(t->thread, NULL)) {
        /* A failed join does not establish that the worker has stopped. */
        pthread_mutex_lock(&shard_locks[s]);
        *lookup(handle) = &t->handle;
        t->handle.next = NULL;
        pthread_mutex_unlock(&shard_locks[s]);
        return -1;
    }
    int64_t result = t->result;
    free(t);
    return result;
}

int64_t clack_thread_available_parallelism(void) {
#ifdef _WIN32
    long n = (long)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
#else
    long n = sysconf(_SC_NPROCESSORS_ONLN);
#endif
    return n > 0 ? (int64_t)n : 1;
}

bool clack_thread_set_affinity(int64_t core_id) {
    if (core_id < 0) return false;
#if defined(__linux__)
    cpu_set_t set;
    CPU_ZERO(&set);
    if (core_id >= CPU_SETSIZE) return false;
    CPU_SET((int)core_id, &set);
    return pthread_setaffinity_np(pthread_self(), sizeof set, &set) == 0;
#elif defined(__APPLE__)
    thread_affinity_policy_data_t policy = { (integer_t)(core_id + 1) };
    return thread_policy_set(pthread_mach_thread_np(pthread_self()),
                             THREAD_AFFINITY_POLICY,
                             (thread_policy_t)&policy,
                             THREAD_AFFINITY_POLICY_COUNT) == KERN_SUCCESS;
#elif defined(_WIN32)
    return core_id < 64 && SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)1 << core_id) != 0;
#else
    (void)core_id;
    return false;
#endif
}

/* ---- C11 Atomics with Explicit Memory Ordering (Relaxed/Acq/Rel/AcqRel/SeqCst) ---- */
typedef struct {
    Handle handle;
    _Atomic int64_t value;
} AtomicI64;

static memory_order map_order(int64_t ord) {
    switch (ord) {
    case 0: return memory_order_relaxed;
    case 1: return memory_order_acquire;
    case 2: return memory_order_release;
    case 3: return memory_order_acq_rel;
    default: return memory_order_seq_cst;
    }
}

int64_t clack_atomic_new(int64_t init) {
    AtomicI64 *a = clack_calloc(1, sizeof *a);
    atomic_init(&a->value, init);
    return publish(&a->handle, ATOMIC);
}

/* The number, with the lock of its handle held: it is not dropped as long, and one lock is all it takes. NULL, without it, where there is none. */
static AtomicI64 *atomic_held(int64_t id) {
    pthread_mutex_lock(&shard_locks[shard_of(id)]);
    Handle *h = *lookup(id);
    if (h && h->kind == ATOMIC && !h->dropped) return (AtomicI64 *)h;
    pthread_mutex_unlock(&shard_locks[shard_of(id)]);
    return NULL;
}
static void atomic_let_go(int64_t id) { pthread_mutex_unlock(&shard_locks[shard_of(id)]); }

int64_t clack_atomic_load(int64_t id, int64_t order) {
    AtomicI64 *a = atomic_held(id);
    if (!a) return 0;
    memory_order mo = map_order(order);
    if (mo == memory_order_release || mo == memory_order_acq_rel) mo = memory_order_acquire;
    int64_t v = atomic_load_explicit(&a->value, mo);
    atomic_let_go(id);
    return v;
}

void clack_atomic_store(int64_t id, int64_t val, int64_t order) {
    AtomicI64 *a = atomic_held(id);
    if (!a) return;
    memory_order mo = map_order(order);
    if (mo == memory_order_acquire || mo == memory_order_acq_rel) mo = memory_order_release;
    atomic_store_explicit(&a->value, val, mo);
    atomic_let_go(id);
}

int64_t clack_atomic_fetch_add(int64_t id, int64_t delta, int64_t order) {
    AtomicI64 *a = atomic_held(id);
    if (!a) return 0;
    int64_t old = atomic_fetch_add_explicit(&a->value, delta, map_order(order));
    atomic_let_go(id);
    return old;
}

bool clack_atomic_cas(int64_t id, int64_t expected, int64_t desired, int64_t order) {
    AtomicI64 *a = atomic_held(id);
    if (!a) return false;
    memory_order succ = map_order(order);
    memory_order fail = (succ == memory_order_release || succ == memory_order_acq_rel)
                        ? memory_order_relaxed : succ;
    bool ok = atomic_compare_exchange_strong_explicit(&a->value, &expected, desired, succ, fail);
    atomic_let_go(id);
    return ok;
}

void clack_atomic_drop(int64_t id) {
    AtomicI64 *a = (AtomicI64 *)acquire(id, ATOMIC, true);
    if (a && release(&a->handle)) free(a);
}

typedef struct {
    Handle handle;
    pthread_mutex_t lock;
} Mutex;

int64_t clack_mutex_new(void) {
    Mutex *m = clack_alloc(sizeof *m);
    pthread_mutexattr_t attr;
    if (pthread_mutexattr_init(&attr)) { free(m); return -1; }
    int err = pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK);
    if (!err) err = pthread_mutex_init(&m->lock, &attr);
    pthread_mutexattr_destroy(&attr);
    if (err) { free(m); return -1; }
    return publish(&m->handle, MUTEX);
}

static void mutex_release(Mutex *m) {
    if (release(&m->handle)) {
        pthread_mutex_destroy(&m->lock);
        free(m);
    }
}

static void hold(int64_t id);
static void let_go(int64_t id);
static void leave_turn(void);
void clack_mutex_lock(int64_t id) {
    if (!id) return;  /* no mutex: programs give 0 where nothing else runs */
    Mutex *m = (Mutex *)acquire(id, MUTEX, false);
    if (!m) clack_panic("mutex lock on an invalid or dropped mutex", __FILE__, __LINE__);
    int failed = pthread_mutex_trylock(&m->lock);
    /* Whoever has it may be another arm of the same select!, which waits for its turn. */
    if (failed == EBUSY) { leave_turn(); failed = pthread_mutex_lock(&m->lock); }
    if (failed) {
        mutex_release(m);
        clack_panic(failed == EDEADLK ? "mutex lock would deadlock (already locked by current thread)" : "mutex lock failed", __FILE__, __LINE__);
    }
    hold(id);
}

void clack_mutex_unlock(int64_t id) {
    /* Only a successful unlock can release the reference held by lock. */
    size_t s = shard_of(id);
    pthread_mutex_lock(&shard_locks[s]);
    Handle *h = *lookup(id);
    Mutex *m = h && h->kind == MUTEX ? (Mutex *)h : NULL;
    bool unlocked = m && !pthread_mutex_unlock(&m->lock);
    pthread_mutex_unlock(&shard_locks[s]);
    if (unlocked) { let_go(id); mutex_release(m); }
}

void clack_mutex_drop(int64_t id) {
    Mutex *m = (Mutex *)acquire(id, MUTEX, true);
    if (m) mutex_release(m);
}

typedef struct Message {
    ClackString text;
    struct Message *next;
} Message;

/* Each one that waits has a condition of its own: a message, or an abort, wakes that one and no other. */
typedef struct Waiter {
    struct Waiter *next;
    pthread_cond_t ready;
    bool woken;
} Waiter;
typedef struct { Waiter *first, *last; } Line;

/* All with the lock of the line held. A woken waiter is no longer in the line. */
static void wake_one(Line *l) {
    Waiter *w = l->first;
    if (!w) return;
    l->first = w->next;
    if (!l->first) l->last = NULL;
    w->woken = true;
    pthread_cond_signal(&w->ready);
}
static void wake_all(Line *l) { while (l->first) wake_one(l); }
static void leave_line(Line *l, Waiter *w) {
    Waiter **at = &l->first, *before = NULL;
    while (*at && *at != w) { before = *at; at = &before->next; }
    if (!*at) return;
    *at = w->next;
    if (l->last == w) l->last = before;
}
bool clack_no_real_time = false;  /* a simulated test: clack_sim.c */
static void cond_until(pthread_cond_t *cond, pthread_mutex_t *mutex, int64_t until);
enum { WOKEN, STOPPED, LATE };
/* `again`: it was woken before and found nothing, so it keeps its place. until: monotonic, 0 for no end. */
static int wait_in(Line *l, pthread_mutex_t *lock, Waiter *w, bool stoppable, int64_t until, bool again) {
    w->woken = false;
    w->next = again ? l->first : NULL;
    if (again) { l->first = w; if (!l->last) l->last = w; }
    else { if (l->last) l->last->next = w; else l->first = w; l->last = w; }
    int r = WOKEN;
    while (!w->woken && !r) {
        if (until && clack_time_monotonic_ns() >= until) r = LATE;
        else if (!stoppable) cond_until(&w->ready, lock, until);
        else if (!clack_stop_ops->cond_wait(&w->ready, lock, until)) r = STOPPED;
    }
    if (w->woken) return WOKEN;
    leave_line(l, w);
    return r;
}

typedef struct {
    Handle handle;
    pthread_mutex_t lock;
    Message *head, *tail;
    Line line;
    bool closed;
} Channel;

int64_t clack_chan_new(void) {
    Channel *c = clack_calloc(1, sizeof *c);
    if (pthread_mutex_init(&c->lock, NULL)) { free(c); return -1; }
    return publish(&c->handle, CHANNEL);
}

static void channel_release(Channel *c) {
    pthread_mutex_unlock(&c->lock);
    if (release(&c->handle)) {
        while (c->head) {
            Message *msg = c->head;
            c->head = msg->next;
            clack_str_drop(&msg->text);
            free(msg);
        }
        pthread_mutex_destroy(&c->lock);
        free(c);
    }
}

bool clack_chan_send(int64_t id, ClackString msg) {
    Channel *c = (Channel *)acquire(id, CHANNEL, false);
    if (!c) return false;
    pthread_mutex_lock(&c->lock);
    bool sent = !c->closed;
    if (sent) {
        Message *item = clack_alloc(sizeof *item);
        *item = (Message){clack_str_clone(msg), NULL};
        if (c->tail) c->tail->next = item;
        else c->head = item;
        c->tail = item;
        wake_one(&c->line);
    }
    channel_release(c);
    return sent;
}

static int64_t ms_from_now(int64_t ms);
/* ms: -1 waits for as long as it takes, 0 does not wait. */
static bool channel_receive(int64_t id, ClackString *out, int64_t ms) {
    if (!out) return false;
    *out = (ClackString){0};
    Channel *c = (Channel *)acquire(id, CHANNEL, false);
    if (!c) return false;
    bool stoppable = clack_stoppable();
    Waiter w;
    int64_t until = 0;
    pthread_mutex_lock(&c->lock);
    bool received = false, again = false, ready = false;
    for (;;) {
        if (c->head) {
            int may = stoppable && clack_stopped() ? 0 : stoppable ? clack_stop_ops->claim() : 1;
            if (may == 2) {
                pthread_mutex_unlock(&c->lock);
                clack_stop_ops->turn();
                pthread_mutex_lock(&c->lock);
                continue;
            }
            received = may == 1;
            break;
        }
        if (!ms || c->closed) break;
        if (!ready) {  /* only who waits needs a condition and the clock */
            w = (Waiter){NULL, PTHREAD_COND_INITIALIZER, false};
            if (ms > 0) until = ms_from_now(ms);
            ready = true;
            if (stoppable) {  /* the task's lock comes first, so it looks once more */
                pthread_mutex_unlock(&c->lock);
                clack_stop_ops->watch(&c->lock, &w.ready);
                pthread_mutex_lock(&c->lock);
                continue;
            }
        }
        if (wait_in(&c->line, &c->lock, &w, stoppable, until, again)) break;
        again = true;
    }
    if (!received && c->head) wake_one(&c->line);  /* what this one does not take is for the next */
    if (received) {
        Message *msg = c->head;
        c->head = msg->next;
        if (!c->head) c->tail = NULL;
        *out = msg->text;
        free(msg);
    }
    if (ready) {
        pthread_mutex_unlock(&c->lock);
        if (stoppable) clack_stop_ops->unwatch();
        pthread_cond_destroy(&w.ready);
        pthread_mutex_lock(&c->lock);
    }
    channel_release(c);
    return received;
}

bool clack_chan_recv(int64_t id, ClackString *out) { return channel_receive(id, out, -1); }
bool clack_chan_try_recv(int64_t id, ClackString *out) { return channel_receive(id, out, 0); }
/* False after `ms` milliseconds without a message, and at once where the channel is closed and empty. */
bool clack_chan_recv_timeout(int64_t id, int64_t ms, ClackString *out) { return channel_receive(id, out, ms > 0 ? ms : 0); }

static void channel_close(int64_t id, bool drop) {
    Channel *c = (Channel *)acquire(id, CHANNEL, drop);
    if (!c) return;
    pthread_mutex_lock(&c->lock);
    c->closed = true;
    wake_all(&c->line);
    channel_release(c);
}

void clack_chan_close(int64_t id) { channel_close(id, false); }
void clack_chan_drop(int64_t id) { channel_close(id, true); }

/* ---- Tasks ----
 * Lock order: a task's `lock`, then the mutex it waits on (that of a channel, a stream or a finished task), then `turns`. */
typedef struct Group {
    pthread_cond_t cond;
    atomic_int refs;
    int winner, turn, n;   /* -1: none yet; winner -2: whoever waited was stopped */
    bool in_order;
    uint32_t parked;       /* arms that have waited once */
    ClackTaskState *owner; /* the task that waits for the arms; it stays until all of them are over */
    ClackTaskState *tasks[32];
#ifdef __wasm__
    int64_t assumed;            /* clack_wasm_tasks.h */
#endif
} Group;
/* An arm of select! that takes something has the turn until it waits again or is over, and the others take nothing as long. So an arm is
 * stopped between two waits only as a future is dropped between two polls: what it took and finished with is not lost. */
static pthread_mutex_t turns = PTHREAD_MUTEX_INITIALIZER;
/* Where something can come between a check and a wait. A test puts a sleep here. */
#ifndef CLACK_TASK_GAP
#define CLACK_TASK_GAP() ((void)0)
#endif

/* What `std::thread::Thread` names: where a thread parks. It stays as long as someone knows it, also when the thread is over. */
typedef struct Seat { atomic_int refs; pthread_mutex_t lock; pthread_cond_t cond; bool go; uint64_t id; char *name; size_t name_len; } Seat;

struct ClackTaskState {
    _Atomic(Seat *) seat;
    pthread_mutex_t lock;       /* what it waits on */
    pthread_mutex_t done_lock;  /* done and taken */
    pthread_cond_t done_cond;
    atomic_int refs, wake_write;
    atomic_bool cancel, seen, done;
    bool taken;
    int wake_read, index;
    pthread_mutex_t *wait_mutex;
    pthread_cond_t *wait_cond;
    ClackTaskRun run;
    const ClackOps *ops;
    void *env, *result;
    char *panic;
    Group *group;
    struct Bell *bell;          /* of the JoinSet it is in; with done_lock */
#ifdef __wasm__
    int64_t wakes;              /* clack_wasm_tasks.h */
#endif
};

typedef struct Frame { struct Frame *up; int64_t deadline; size_t held; } Frame;
/* What a thread knows of itself; only that thread uses it. */
typedef struct Self_ {
    ClackTaskState *task;
    int64_t deadline; /* the nearest one, monotonic ns, 0 without */
    bool late;        /* something was cut short by it */
    bool no_pipe, running;
    bool here;        /* the next task runs on this thread: clack_std_task_here */
    bool releasing;   /* true while let_go_from is draining this frame's held locks */
    int past;
    Frame *frames;
    struct Held { int64_t id; void (*give)(int64_t); } *held;    /* mutexes */
    size_t held_len, held_cap;
    ClackEnd *ends;
    Group *building;
    char *pending;    /* an arm of join! panicked */
    _Atomic(Seat *) seat; /* of a thread that is no task */
    struct Self_ *around; /* whose thread this is, for a task that runs on that of another one */
    jmp_buf out;
} Self;

struct ClackEnd {
    struct Sync *of;
    ClackEnd *next, **link;  /* in the list of the task that holds it */
    enum { SENDER, RECEIVER, PERMIT } role;
    uint64_t at;             /* the next value of a broadcast, the last seen one of a watch, or how many permits */
};

static pthread_key_t self_key;
static pthread_once_t self_once = PTHREAD_ONCE_INIT;
static const ClackStopOps stop_ops;

static atomic_uint_fast64_t seats = 2;  /* 1 is the main thread */
static void seat_release(Seat *t) {
    if (!t || atomic_fetch_sub(&t->refs, 1) != 1) return;
    pthread_cond_destroy(&t->cond);
    pthread_mutex_destroy(&t->lock);
    free(t->name);
    free(t);
}
static bool main_thread(void) {
#if defined(__APPLE__)
    return pthread_main_np() != 0;
#elif defined(__linux__)
    return getpid() == (pid_t)syscall(SYS_gettid);
#elif defined(_WIN32)
    return GetCurrentThreadId() == clack_win_main;
#else
    return false;
#endif
}
/* The seat at `at`, made by whoever asks first. */
static Seat *seat_at(_Atomic(Seat *) *at, bool of_main) {
    Seat *t = atomic_load(at), *none = NULL;
    if (t) return t;
    t = clack_calloc(1, sizeof *t);
    if (pthread_mutex_init(&t->lock, NULL) || pthread_cond_init(&t->cond, NULL)) clack_fatal("cannot set up a thread");
    atomic_init(&t->refs, 1);
    if (of_main) { t->id = 1; t->name = clack_calloc(1, 5); memcpy(t->name, "main", 4); t->name_len = 4; }
    else t->id = atomic_fetch_add(&seats, 1);
    if (atomic_compare_exchange_strong(at, &none, t)) return t;
    seat_release(t);
    return none;
}
static void self_free(void *p) { seat_release(atomic_load(&((Self *)p)->seat)); free(p); }

static void make_key(void) {
    if (pthread_key_create(&self_key, self_free)) clack_fatal("cannot set up tasks");
    __atomic_store_n(&clack_stop_ops, &stop_ops, __ATOMIC_RELEASE);
}
static Self *self_get(void) { return CLACK_STOP_OPS ? pthread_getspecific(self_key) : NULL; }
static Self *self_make(void) {
    pthread_once(&self_once, make_key);
    Self *s = self_get();
    if (!s) {
        s = clack_calloc(1, sizeof *s);
        if (pthread_setspecific(self_key, s)) clack_fatal("cannot set up tasks");
    }
    return s;
}

/* Mutexes a task holds, so that one that is stopped or panics does not keep them for ever. */
static void give_mutex(int64_t id) { clack_mutex_unlock(id); }
static void hold_as(int64_t id, void (*give)(int64_t)) {
    Self *s = self_get();
    if (!s) return;
    if (s->held_len == s->held_cap) s->held = clack_realloc(s->held, (s->held_cap = s->held_cap ? 2 * s->held_cap : 4) * sizeof *s->held);
    s->held[s->held_len++] = (struct Held){id, give};
}
static void hold(int64_t id) { hold_as(id, give_mutex); }
static void let_go(int64_t id) {
    for (Self *s = self_get(); s; s = s->around) {
        if (s->releasing) return;
        for (size_t i = s->held_len; i-- > 0;) if (s->held[i].id == id) {
            for (; i + 1 < s->held_len; ++i) s->held[i] = s->held[i + 1];
            --s->held_len;
            return;
        }
    }
}
static void let_go_from(Self *s, size_t n) {
    bool was = s->releasing;
    s->releasing = true;
    while (s->held_len > n) {
        struct Held h = s->held[--s->held_len];
        h.give(h.id);
    }
    s->releasing = was;
}
static void op_holds(int64_t lock, void (*give)(int64_t), bool taken) { if (taken) hold_as(lock, give); else let_go(lock); }

static bool op_stoppable(void) {
    Self *s = self_get();
    return s && (s->task || s->deadline);
}
static bool op_stopped(void) {
    Self *s = self_get();
    if (!s) return false;
    if (s->task && atomic_load(&s->task->cancel)) {
        atomic_store(&s->task->seen, true);
        return true;
    }
    return s->late;
}
/* With `turns` locked: the turn of this arm ends, and that of the arms around it. */
static void end_turn(ClackTaskState *t) {
    for (; t && t->group && t->group->turn == t->index; t = t->group->owner) {
        t->group->turn = -1;
        pthread_cond_broadcast(&t->group->cond);
    }
}
static void leave_turn(void) {
    Self *s = self_get();
    ClackTaskState *t = s ? s->task : NULL;
    if (!t || !t->group) return;
    pthread_mutex_lock(&turns);
    uint32_t me = (uint32_t)1 << t->index;
    if (!(t->group->parked & me)) {
        t->group->parked |= me;
        pthread_cond_broadcast(&t->group->cond);
    }
    end_turn(t);
    pthread_mutex_unlock(&turns);
}
static bool op_giving_up(void) {
    Self *s = self_get();
    if (!s) return false;
    if (op_stopped()) return true;
    if (s->deadline && clack_time_monotonic_ns() >= s->deadline) return s->late = true;
    leave_turn();
    return false;
}
static int op_wake_fd(void) {
    Self *s = self_get();
    ClackTaskState *t = s ? s->task : NULL;
    if (!t) return -1;
    if (t->wake_read < 0) {
        int p[2];
        s->no_pipe = pipe(p) != 0;  /* too many open files: it looks again from time to time */
        if (s->no_pipe) return -1;
        fcntl(p[0], F_SETFD, FD_CLOEXEC);
        fcntl(p[1], F_SETFD, FD_CLOEXEC);
        fcntl(p[1], F_SETFL, O_NONBLOCK);
        t->wake_read = p[0];
        atomic_store(&t->wake_write, p[1]);
        if (atomic_load(&t->cancel) && write(p[1], "x", 1) < 0) { /* seen by the check before the wait */ }
    }
    return t->wake_read;
}
static int64_t op_left_ms(void) {
    Self *s = self_get();
    if (!s) return -1;
    int64_t most = s->no_pipe ? 20 : -1;
    if (!s->deadline) return most;
    int64_t ns = s->deadline - clack_time_monotonic_ns(), ms = ns <= 0 ? 0 : (ns + 999999) / 1000000;
    return most >= 0 && ms > most ? most : ms;
}
/* With `turns` locked. 0: another arm has won, here or around. 2: another arm has the turn, in *busy. */
static int take_turn(ClackTaskState *t, Group **busy) {
    for (ClackTaskState *x = t; x && x->group; x = x->group->owner) {
        Group *g = x->group;
        if (g->winner != -1 && g->winner != x->index) return 0;
        if (g->winner == -1 && g->turn != -1 && g->turn != x->index) { *busy = g; return 2; }
    }
    for (ClackTaskState *x = t; x && x->group; x = x->group->owner) x->group->turn = x->index;
    return 1;
}
static void lost(ClackTaskState *t) {
    atomic_store(&t->cancel, true);
    atomic_store(&t->seen, true);
}
static int op_claim(void) {
    Self *s = self_get();
    if (!s) return 1;
    /* What is there is taken even when the time is up, but not for ever. */
    if (s->deadline && clack_time_monotonic_ns() >= s->deadline && ++s->past > 128) { s->late = true; return 0; }
    ClackTaskState *t = s->task;
    if (!t || !t->group) return 1;
    Group *busy;
    pthread_mutex_lock(&turns);
    int may = take_turn(t, &busy);
    pthread_mutex_unlock(&turns);
    if (!may) lost(t);
    return may;
}
static void op_turn(void) {
    Self *s = self_get();
    Group *busy;
    pthread_mutex_lock(&turns);
    if (take_turn(s->task, &busy) == 2) pthread_cond_wait(&busy->cond, &turns);
    else end_turn(s->task);  /* it is taken again with the claim */
    pthread_mutex_unlock(&turns);
}
static void op_watch(void *mutex, void *cond) {
    Self *s = self_get();
    if (!s || !s->task) return;
    pthread_mutex_lock(&s->task->lock);
    s->task->wait_mutex = mutex;
    s->task->wait_cond = cond;
    pthread_mutex_unlock(&s->task->lock);
}
static void op_unwatch(void) { op_watch(NULL, NULL); }
/* The wall clock may be set while it waits: it looks at the right one at least once a second. */
#ifdef __wasm__
#include "clack_wasm_tasks.h"
#else
#define BEFORE_WAIT(until) ((void)0)
#define AFTER_WAIT() ((void)0)
#endif
static void cond_until_(pthread_cond_t *cond, pthread_mutex_t *mutex, int64_t until);
static void cond_until(pthread_cond_t *cond, pthread_mutex_t *mutex, int64_t until) {
    BEFORE_WAIT(until);
    cond_until_(cond, mutex, until);
    AFTER_WAIT();
}
static void cond_until_(pthread_cond_t *cond, pthread_mutex_t *mutex, int64_t until) {
    if (!until) { pthread_cond_wait(cond, mutex); return; }
    int64_t left = until - clack_time_monotonic_ns();
    if (left <= 0) return;
    if (left > 1000000000 && !clack_no_real_time) left = 1000000000;
    struct timespec at;
    clock_gettime(CLOCK_REALTIME, &at);
    int64_t ns = at.tv_nsec + left;
    at.tv_sec += (time_t)(ns / 1000000000);
    at.tv_nsec = (long)(ns % 1000000000);
    pthread_cond_timedwait(cond, mutex, &at);
}
static bool op_cond_wait(void *cond, void *mutex, int64_t until) {
    Self *s = self_get();
    if (op_giving_up()) return false;
    if (s->deadline && (!until || s->deadline < until)) until = s->deadline;
    cond_until(cond, mutex, until);
    return true;
}
static void op_nap(int64_t ms) {
    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
    int64_t now = clack_time_monotonic_ns(), until = ms > (INT64_MAX - now) / 1000000 ? INT64_MAX : now + ms * 1000000;
    op_watch(&mutex, &cond);
    pthread_mutex_lock(&mutex);
#ifdef __wasm__
    napping = until;
#endif
    while (clack_time_monotonic_ns() < until && op_cond_wait(&cond, &mutex, until)) {}
    pthread_mutex_unlock(&mutex);
    op_unwatch();
    Self *s = self_get();
    if (s->deadline && s->deadline < until && !op_stopped()) s->late = true;  /* it woke so late that both had passed */
    pthread_cond_destroy(&cond);
    pthread_mutex_destroy(&mutex);
}
/* A task that panics leaves its functions where they are. What they had with a `drop` is released first, while they are still there; other
 * memory of theirs stays, and nothing of it is used again. Its locks and its ends of channels are released in task_main. Every panic is
 * raised without a lock of the runtime held. A panic in one of those drops ends them. */
static void op_panicked(char *message) {
    Self *s = self_get();
    if (!s || !s->running) return;
    free(s->task->panic);
    s->task->panic = message;
    clack_panicking = 1;  /* until the thread ends */
    if (!clack_half_done) {
        clack_half_done = 1;
        for (ClackKept *k; (k = clack_kept);) { clack_kept = k->up; if (k->at) k->end(k->at); }
    }
    clack_kept = NULL;
    clack_half_done = 0;
    _longjmp(s->out, 1);  /* the partner of `_setjmp`: `longjmp` would put back a signal mask that was not kept */
}
static const ClackStopOps stop_ops = {op_stoppable, op_stopped, op_giving_up, op_wake_fd, op_left_ms, op_claim, op_turn, op_nap,
                                      op_watch, op_unwatch, op_cond_wait, op_panicked, op_holds};

/* For clack_sim.c: what a task waits on, and what says that it is over. */
void *clack_task_part(ClackTaskState *t, bool done) { return done ? &t->done_lock : &t->lock; }

/* What a JoinSet waits for: the tasks of it that are over, in the order in which they ended. Each is kept until it is taken from here. */
typedef struct Bell { pthread_mutex_t lock; Line line; atomic_int refs; ClackTaskState **over; size_t head, len, cap; } Bell;
static void task_release(ClackTaskState *t);
static Bell *bell_at(int64_t b) { return (Bell *)(intptr_t)b; }
static ClackTaskState *task_at(int64_t t) { return (ClackTaskState *)(intptr_t)t; }
int64_t clack_std_task_keep(int64_t t) { atomic_fetch_add(&task_at(t)->refs, 1); return t; }
void clack_std_task_drop(int64_t t) { if (t) task_release(task_at(t)); }
void clack_std_task_abort(int64_t t) { clack_task_abort((ClackTask){task_at(t)}); }
static Seat *seat_mine(void) { Self *s = self_make(); while (s->around) s = s->around; return s->task ? seat_at(&s->task->seat, false) : seat_at(&s->seat, main_thread()); }
int64_t clack_std_seat_keep(int64_t h) { atomic_fetch_add(&((Seat *)(intptr_t)h)->refs, 1); return h; }
void clack_std_seat_drop(int64_t h) { seat_release((Seat *)(intptr_t)h); }
int64_t clack_std_seat_mine(void) { return clack_std_seat_keep((int64_t)(intptr_t)seat_mine()); }
int64_t clack_std_seat_of(int64_t task) { return clack_std_seat_keep((int64_t)(intptr_t)seat_at(&task_at(task)->seat, false)); }
uint64_t clack_std_seat_id(int64_t h) { return ((Seat *)(intptr_t)h)->id; }
static void seat_set_name(Seat *t, ClackString name) {
    char *own = clack_calloc(1, name.len + 1);
    if (name.len) memcpy(own, name.data, name.len);
    pthread_mutex_lock(&t->lock);
    char *was = t->name; t->name = own; t->name_len = name.len;
    pthread_mutex_unlock(&t->lock);
    free(was);
}
void clack_std_seat_named(ClackString name) { seat_set_name(seat_mine(), name); }
void clack_std_seat_name_of(int64_t task, ClackString name) { seat_set_name(seat_at(&task_at(task)->seat, false), name); }
bool clack_std_seat_name(int64_t h, ClackString *out) {
    Seat *t = (Seat *)(intptr_t)h;
    pthread_mutex_lock(&t->lock);
    bool has = t->name != NULL;
    if (has) clack_str_push_len(out, t->name, t->name_len);
    pthread_mutex_unlock(&t->lock);
    return has;
}
void clack_std_seat_wake(int64_t h) {
    Seat *t = (Seat *)(intptr_t)h;
    pthread_mutex_lock(&t->lock);
    t->go = true;
    pthread_cond_signal(&t->cond);
    pthread_mutex_unlock(&t->lock);
}
/* Until someone wakes this thread, or `ns` are over; below 0: for as long as it takes. */
void clack_std_seat_wait(int64_t ns) {
    Seat *t = seat_mine();
    int64_t now = clack_time_monotonic_ns(), until = ns < 0 ? 0 : ns > INT64_MAX - now ? INT64_MAX : now + ns;
    bool stoppable = op_stoppable();
    if (stoppable) op_watch(&t->lock, &t->cond);
    pthread_mutex_lock(&t->lock);
    while (!t->go && (ns < 0 || clack_time_monotonic_ns() < until)) {
        if (!stoppable) cond_until(&t->cond, &t->lock, until);
        else if (!op_cond_wait(&t->cond, &t->lock, until)) break;
    }
    t->go = false;
    pthread_mutex_unlock(&t->lock);
    if (stoppable) op_unwatch();
}
bool clack_std_task_over(int64_t t) { return atomic_load(&task_at(t)->done); }
bool clack_std_task_stopped(void) { return clack_stopped(); }
void clack_std_task_paused(void) { if (!clack_no_real_time) clack_panic("time is not frozen: `advance` is for a test with start_paused = true, or a simulated one", __FILE__, __LINE__); }
int64_t clack_std_bell_new(void) {
    Bell *b = clack_calloc(1, sizeof *b);
    if (pthread_mutex_init(&b->lock, NULL)) clack_fatal("cannot make a set of tasks");
    atomic_init(&b->refs, 1);
    return (int64_t)(intptr_t)b;
}
void clack_std_bell_drop(int64_t h) {
    Bell *b = bell_at(h);
    if (!b || atomic_fetch_sub(&b->refs, 1) != 1) return;
    for (; b->head < b->len; ++b->head) task_release(b->over[b->head]);
    pthread_mutex_destroy(&b->lock);
    free(b->over);
    free(b);
}
static void ring(Bell *b, ClackTaskState *t) {
    atomic_fetch_add(&t->refs, 1);
    pthread_mutex_lock(&b->lock);
    if (b->len == b->cap) b->over = clack_realloc(b->over, (b->cap = b->cap ? 2 * b->cap : 8) * sizeof *b->over);
    b->over[b->len++] = t;
    wake_one(&b->line);
    pthread_mutex_unlock(&b->lock);
    clack_std_bell_drop((int64_t)(intptr_t)b);
}
void clack_std_bell_of(int64_t h, int64_t task) {
    Bell *b = bell_at(h); ClackTaskState *t = task_at(task);
    atomic_fetch_add(&b->refs, 1);
    pthread_mutex_lock(&t->done_lock);
    bool over = atomic_load(&t->done);
    if (!over) t->bell = b;
    pthread_mutex_unlock(&t->done_lock);
    if (over) ring(b, t);
}
/* The next one, which the set still holds; 0 where nothing is over and it does not wait, or who waited was stopped. */
int64_t clack_std_bell_next(int64_t h, bool wait) {
    Bell *b = bell_at(h);
    bool stoppable = wait && op_stoppable(), again = false;
    Waiter w = {NULL, PTHREAD_COND_INITIALIZER, false};
    ClackTaskState *t = NULL;
    if (stoppable) op_watch(&b->lock, &w.ready);
    pthread_mutex_lock(&b->lock);
    for (;;) {
        if (b->head < b->len) {
            int may = !stoppable ? 1 : op_stopped() ? 0 : op_claim();
            if (may == 2) { pthread_mutex_unlock(&b->lock); op_turn(); pthread_mutex_lock(&b->lock); continue; }
            if (may) { t = b->over[b->head++]; if (b->head == b->len) b->head = b->len = 0; }
            break;
        }
        if (!wait || wait_in(&b->line, &b->lock, &w, stoppable, 0, again)) break;
        again = true;
    }
    pthread_mutex_unlock(&b->lock);
    if (stoppable) op_unwatch();
    pthread_cond_destroy(&w.ready);
    if (t) task_release(t);
    return (int64_t)(intptr_t)t;
}
static void group_release(Group *g) {
    if (atomic_fetch_sub(&g->refs, 1) != 1) return;
    pthread_cond_destroy(&g->cond);
    free(g);
}
static void task_release(ClackTaskState *t) {
    if (atomic_fetch_sub(&t->refs, 1) != 1) return;
    if (!t->taken && t->ops && t->ops->drop) t->ops->drop(t->result);
    if (t->wake_read >= 0) {
        close(t->wake_read);
        close(atomic_load(&t->wake_write));
    }
    pthread_cond_destroy(&t->done_cond);
    pthread_mutex_destroy(&t->done_lock);
    pthread_mutex_destroy(&t->lock);
    free(t->result);
    free(t->panic);
    seat_release(atomic_load(&t->seat));
    free(t);
}
static void end_group(Group *g, int winner);

#if defined(_MSC_VER)
__declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static void run_to_end(Self *s, ClackTaskState *t) {
    s->running = true;
    if (!_setjmp(s->out)) {
        t->run(t->env, t->result);
        /* It has dropped what was its own by now. What is still here was put where others hold it, and is theirs. */
        while (s->ends) clack_sync_own(s->ends, false);
    }
    s->running = false;
}
/* What a task leaves behind, however it ended. */
static void leave_nothing(Self *s) {
    while (s->ends) clack_sync_drop(s->ends);
    let_go_from(s, 0);
    while (s->frames) { Frame *f = s->frames; s->frames = f->up; free(f); }
    free(s->held);
    free(s->pending);
    s->held = NULL; s->pending = NULL; s->held_cap = 0; s->deadline = 0;
}
/* For `catch_unwind`: the next task that this thread starts is over when `spawn` comes back, and needs no thread. It is a task like any other:
 * a panic ends it and nothing else, and what it held is given back. Where the order of threads is simulated it gets one, and in WebAssembly,
 * where nothing comes back from a panic. */
void clack_std_task_here(void) {
#ifndef __wasm__
    if (!clack_no_real_time) self_make()->here = true;
#endif
}
#ifndef __wasm__
static void run_here(Self *around, ClackTaskState *t) {
    Self own = {.task = t, .around = around};
    /* What the functions around this one have at hand stays as it is, also when they are being left because of a panic. */
    ClackKept *kept = clack_kept;
    int panicking = clack_panicking, half_done = clack_half_done;
    leave_turn();  /* another arm of the same select! does not wait for this one */
    clack_kept = NULL; clack_panicking = clack_half_done = 0;
    if (pthread_setspecific(self_key, &own)) clack_fatal("cannot set up tasks");
    run_to_end(&own, t);
    if (own.building) { Group *arms = own.building; own.building = NULL; end_group(arms, -2); }
    leave_nothing(&own);
    free(t->env);
    t->env = NULL;
    if (pthread_setspecific(self_key, around)) clack_fatal("cannot set up tasks");
    clack_kept = kept; clack_panicking = panicking; clack_half_done = half_done;
    atomic_store(&t->done, true);  /* nobody else knows of it yet */
    task_release(t);
}
#endif

static void *task_main(void *arg) {
    ClackTaskState *t = arg;
    Self *s = self_make();
    Group *g = t->group;
    s->task = t;
    bool go = true;
    if (g && g->in_order) {  /* `biased;`: the arms before this one have found nothing */
        uint32_t before = ((uint32_t)1 << t->index) - 1;
        pthread_mutex_lock(&turns);
        while (g->winner == -1 && (g->parked & before) != before) pthread_cond_wait(&g->cond, &turns);
        go = g->winner == -1;
        pthread_mutex_unlock(&turns);
    }
    if (!go) {
        lost(t);
        t->run(t->env, NULL);
    } else run_to_end(s, t);
    if (s->building) { Group *arms = s->building; s->building = NULL; end_group(arms, -2); }
    clack_thread_ends();
    leave_nothing(s);
    free(t->env);
    pthread_mutex_lock(&t->done_lock);
    atomic_store(&t->done, true);
    pthread_cond_broadcast(&t->done_cond);
    Bell *bell = t->bell;
    t->bell = NULL;
    pthread_mutex_unlock(&t->done_lock);
    if (bell) ring(bell, t);
    if (g) {
        Group *busy = g;
        pthread_mutex_lock(&turns);
        int may = 0;
        while (!atomic_load(&t->seen) && (may = take_turn(t, &busy)) == 2) pthread_cond_wait(&busy->cond, &turns);
        if (may == 1 && g->winner == -1) g->winner = t->index;
        else if (g->turn == t->index) end_turn(t);
        pthread_cond_broadcast(&g->cond);
        pthread_mutex_unlock(&turns);
        group_release(g);
    }
    s->task = NULL;
    task_release(t);
    return NULL;
}

ClackTask clack_task_spawn(ClackTaskRun run, const ClackOps *ops, void *env) {
    Self *s = self_make();
    ClackTaskState *t = clack_calloc(1, sizeof *t);
    t->run = run;
    t->ops = ops;
    t->env = env;
    t->result = clack_calloc(1, ops && ops->size ? ops->size : 1);
    t->wake_read = -1;
    atomic_init(&t->wake_write, -1);
    atomic_init(&t->refs, 2);
    if (pthread_mutex_init(&t->lock, NULL) || pthread_mutex_init(&t->done_lock, NULL) ||
        pthread_cond_init(&t->done_cond, NULL)) clack_fatal("cannot start a task");
#ifndef __wasm__
    if (s->here) { s->here = false; run_here(s, t); return (ClackTask){t}; }
#endif
    Group *g = s->building;
    pthread_attr_t attr;
    pthread_t thread;
    if (pthread_attr_init(&attr) || pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED) ||
        pthread_attr_setstacksize(&attr, 2u << 20)) clack_fatal("cannot start a task");
    if (g) {  /* the parser counts the arms: 32 at most */
        t->group = g;
        t->index = g->n;
        atomic_fetch_add(&g->refs, 1);
        atomic_fetch_add(&t->refs, 1);
        g->tasks[g->n++] = t;
    }
    int failed = pthread_create(&thread, &attr, task_main, t);
    pthread_attr_destroy(&attr);
    if (failed) {
        run(env, NULL);
        free(env);
        if (g) { --g->n; atomic_fetch_sub(&g->refs, 1); }
        t->taken = true;
        atomic_store(&t->refs, 1);
        task_release(t);
        clack_panic("cannot start a task: no more threads", __FILE__, __LINE__);
    }
    return (ClackTask){t};
}

ClackTask clack_task_clone(ClackTask t) {
    if (t.p) atomic_fetch_add(&t.p->refs, 1);
    return t;
}
void clack_task_drop(ClackTask t) { if (t.p) task_release(t.p); }

void clack_task_abort(ClackTask h) {
    ClackTaskState *t = h.p;
    if (!t) return;
    atomic_store(&t->cancel, true);
    int fd = atomic_load(&t->wake_write);
    if (fd >= 0 && write(fd, "x", 1) < 0) { /* the pipe already holds a byte */ }
    pthread_mutex_lock(&t->lock);
    if (t->wait_mutex) {
        pthread_mutex_lock(t->wait_mutex);
        pthread_cond_broadcast(t->wait_cond);
        pthread_mutex_unlock(t->wait_mutex);
    }
    pthread_mutex_unlock(&t->lock);
}

static void wait_done(ClackTaskState *t) {
    pthread_mutex_lock(&t->done_lock);
    while (!atomic_load(&t->done)) pthread_cond_wait(&t->done_cond, &t->done_lock);
    pthread_mutex_unlock(&t->done_lock);
}
void clack_task_stop(ClackTask t) {
    if (!t.p) return;
    clack_task_abort(t);
    wait_done(t.p);
}
bool clack_task_is_finished(ClackTask t) { return !t.p || atomic_load(&t.p->done); }
void clack_task_yield(void) { sched_yield(); }

int clack_task_join(ClackTask h, void *out, size_t size) {
    ClackTaskState *t = h.p;
    if (!t) return 2;
    bool stoppable = op_stoppable();
    if (stoppable) op_watch(&t->done_lock, &t->done_cond);
    pthread_mutex_lock(&t->done_lock);
    int r = 0;
    for (;;) {
        if (!atomic_load(&t->done)) {
            if (!stoppable) pthread_cond_wait(&t->done_cond, &t->done_lock);
            else if (!op_cond_wait(&t->done_cond, &t->done_lock, 0)) { r = 3; break; }
            continue;
        }
        int may = stoppable ? op_claim() : 1;
        if (may != 2) { r = may ? 0 : 3; break; }
        pthread_mutex_unlock(&t->done_lock);
        op_turn();
        pthread_mutex_lock(&t->done_lock);
    }
    if (!r) {
        if (t->panic) r = 4;
        else if (atomic_load(&t->seen)) r = 1;
        else if (t->taken) r = 2;
        else {
            if (size) memcpy(out, t->result, size);
            if (t->ops && t->ops->own) t->ops->own(out, true);
            t->taken = true;
        }
    }
    pthread_mutex_unlock(&t->done_lock);
    if (stoppable) op_unwatch();
    return r;
}
ClackString clack_task_error(ClackTask h, int why) {
    ClackString s = clack_str_from_cstr(why == 1 ? "task was cancelled" : why == 2 ? "task result was already taken" :
                                        why == 4 ? "task panicked: " : "stopped while waiting for a task");
    if (why == 4) clack_str_push_cstr(&s, h.p->panic);
    return s;
}
void clack_task_output(ClackTask h, void *out, size_t size, bool last) {
    Self *s = self_make();
    int r = s->pending ? 3 : clack_task_join(h, out, size);
    if (r == 3) clack_task_stop(h);
    if (r == 4) {
        size_t n = strlen(h.p->panic) + 1;
        s->pending = clack_alloc(n);
        memcpy(s->pending, h.p->panic, n);
    }
    if (!last || !s->pending) return;
    char *message = s->pending;
    s->pending = NULL;
    op_panicked(message);  /* the arm has said it already */
    clack_panic_fmt(__FILE__, __LINE__, "%s", message);
}

void clack_task_deadline_push(int64_t ms) {
    Self *s = self_make();
    Frame *f = clack_alloc(sizeof *f);
    *f = (Frame){s->frames, s->deadline, s->held_len};
    s->frames = f;
    int64_t now = clack_time_monotonic_ns();
    if (ms < 0) ms = 0;
    int64_t at = ms > (INT64_MAX - now) / 1000000 ? INT64_MAX : now + ms * 1000000;
    if (!s->deadline || at < s->deadline) s->deadline = at;
    s->past = 0;
}
bool clack_task_deadline_pop(void) {
    Self *s = self_make();
    Frame *f = s->frames;
    bool late = s->late;
    if (late) let_go_from(s, f->held);
    s->deadline = f->deadline;
    s->frames = f->up;
    s->past = 0;
    /* The time of the one around may be up as well: then that is cut short here, too. */
    s->late = late && s->deadline && clack_time_monotonic_ns() >= s->deadline;
    free(f);
    return late;
}

void clack_task_select_begin(bool in_order) {
    Self *s = self_make();
    Group *g = clack_calloc(1, sizeof *g);
    g->winner = g->turn = -1;
    g->in_order = in_order;
    g->owner = s->task;
    atomic_init(&g->refs, 1);
    if (pthread_cond_init(&g->cond, NULL)) clack_fatal("cannot start select!");
    s->building = g;
}
/* All arms but the winner are stopped and waited for. */
static void end_group(Group *g, int winner) {
    if (winner < 0) {
        pthread_mutex_lock(&turns);
        g->winner = -2;
        pthread_cond_broadcast(&g->cond);
        pthread_mutex_unlock(&turns);
    }
    for (int i = 0; i < g->n; ++i)
        if (i != winner) clack_task_abort((ClackTask){g->tasks[i]});
    for (int i = 0; i < g->n; ++i) {
        if (i != winner) wait_done(g->tasks[i]);
        task_release(g->tasks[i]);
    }
    group_release(g);
}
/* The arm that is over first wins. -1: the caller was stopped. */
int64_t clack_task_select_wait(void) {
    Self *s = self_make();
    Group *g = s->building;
    s->building = NULL;
    if (!g) return -1;
    bool stoppable = op_stoppable();
    if (stoppable) op_watch(&turns, &g->cond);
    pthread_mutex_lock(&turns);
    int winner;
    while ((winner = g->winner) == -1) {
        if (!stoppable) pthread_cond_wait(&g->cond, &turns);
        else {
            /* op_giving_up takes `turns` itself. */
            pthread_mutex_unlock(&turns);
            bool stop = op_giving_up();
            CLACK_TASK_GAP();
            pthread_mutex_lock(&turns);
            /* An abort in between has signalled already, when nobody waited yet. */
            if ((stop || op_stopped()) && g->winner == -1) break;
            if (g->winner == -1) cond_until(&g->cond, &turns, s->deadline);
        }
    }
    if (winner == -1) g->winner = -2;
    pthread_mutex_unlock(&turns);
    if (stoppable) op_unwatch();
    end_group(g, winner);
    return winner;
}

/* ---- Channels of values and semaphores ---- */
typedef struct Sync {
    pthread_mutex_t lock;
    ClackSyncKind kind;
    const ClackOps *ops;
    int64_t room;             /* of values; -1 for no limit */
    atomic_long senders, receivers, ends;
    bool closed;
    Line readers, writers, closed_waiters;
    uint8_t *data;            /* a ring; for a watch the one value */
    size_t cap, head, len;
    uint64_t count;           /* values sent so far */
    int64_t permits;
} Sync;

void clack_sync_own(ClackEnd *e, bool mine) {
    if (!e) return;
    if (e->link) {
        *e->link = e->next;
        if (e->next) e->next->link = e->link;
        e->link = NULL;
    }
    Self *s = mine ? self_get() : NULL;
    if (!s || !s->task) return;
    e->next = s->ends;
    if (e->next) e->next->link = &e->next;
    e->link = &s->ends;
    s->ends = e;
}
static ClackEnd *end_of(Sync *c, int role, uint64_t at) {
    ClackEnd *e = clack_calloc(1, sizeof *e);
    e->of = c;
    e->role = role;
    e->at = at;
    atomic_fetch_add(&c->ends, 1);
    if (role == SENDER) atomic_fetch_add(&c->senders, 1);
    if (role == RECEIVER) atomic_fetch_add(&c->receivers, 1);
    clack_sync_own(e, true);
    return e;
}
static size_t size_of(const Sync *c) { return c->ops ? c->ops->size : 0; }
static uint8_t *slot(Sync *c, size_t i) { return c->data + ((c->head + i) & (c->cap - 1)) * size_of(c); }  /* cap: a power of two */
static void give(Sync *c, void *to, void *value) {
    if (size_of(c)) memcpy(to, value, size_of(c));
    if (c->ops && c->ops->own) c->ops->own(to, false);
}
ClackEnd *clack_sync_open(ClackSyncKind kind, int64_t room, const ClackOps *ops, void *first, ClackEnd **receiver) {
    if (room == 0 && kind != CLACK_PERMITS) clack_panic("a channel needs room for at least one value", __FILE__, __LINE__);
    if (room > (INT64_C(1) << 40)) clack_panic("no channel can be this large", __FILE__, __LINE__);
    Sync *c = clack_calloc(1, sizeof *c);
    if (pthread_mutex_init(&c->lock, NULL)) clack_fatal("cannot make a channel");
    c->kind = kind;
    c->ops = ops;
    c->room = room;
    if (kind == CLACK_PERMITS) { c->permits = room; return end_of(c, SENDER, 0); }
    if (kind == CLACK_BROADCAST) for (c->room = 1; c->room < room;) c->room *= 2;
    if (kind == CLACK_WATCH) {
        c->data = clack_alloc(size_of(c) ? size_of(c) : 1);
        c->cap = c->len = c->count = 1;
        give(c, c->data, first);
    }
    *receiver = end_of(c, RECEIVER, c->count);
    return end_of(c, SENDER, 0);
}
/* The values that are there, for the last one who could have taken them. */
static void drop_values(Sync *c, uint8_t *data, size_t cap, size_t head, size_t len) {
    if (c->ops && c->ops->drop) for (size_t i = 0; i < len; ++i) c->ops->drop(data + ((head + i) & (cap - 1)) * size_of(c));
    free(data);
}
ClackEnd *clack_sync_clone(ClackEnd *e) { return e ? end_of(e->of, e->role, e->at) : NULL; }
ClackEnd *clack_sync_subscribe(ClackEnd *e) {
    pthread_mutex_lock(&e->of->lock);
    uint64_t at = e->of->count;
    pthread_mutex_unlock(&e->of->lock);
    return end_of(e->of, RECEIVER, at);
}
void clack_sync_drop(ClackEnd *e) {
    if (!e) return;
    clack_sync_own(e, false);
    Sync *c = e->of;
    uint8_t *data = NULL;
    size_t cap = 0, head = 0, len = 0;
    pthread_mutex_lock(&c->lock);
    if (e->role == PERMIT) {
        c->permits += (int64_t)e->at;
        wake_one(&c->readers);
    } else if (e->role == SENDER) {
        if (atomic_fetch_sub(&c->senders, 1) == 1) wake_all(&c->readers);
    } else if (atomic_fetch_sub(&c->receivers, 1) == 1) {
        wake_all(&c->writers);
        wake_all(&c->closed_waiters);
        if (c->kind == CLACK_QUEUE || c->kind == CLACK_ONCE) {  /* what is in them may be waited for by others */
            data = c->data; cap = c->cap; head = c->head; len = c->len;
            c->data = NULL;
            c->cap = c->head = c->len = 0;
        }
    }
    pthread_mutex_unlock(&c->lock);
    free(e);
    if (data) drop_values(c, data, cap, head, len);
    if (atomic_fetch_sub(&c->ends, 1) != 1) return;
    drop_values(c, c->data, c->cap, c->head, c->len);
    pthread_mutex_destroy(&c->lock);
    free(c);
}
void clack_sync_close(ClackEnd *e) {
    Sync *c = e->of;
    pthread_mutex_lock(&c->lock);
    c->closed = true;
    wake_all(&c->readers);
    wake_all(&c->writers);
    wake_all(&c->closed_waiters);
    pthread_mutex_unlock(&c->lock);
}
static bool is_closed(Sync *c, int role) {
    return c->closed || (c->kind != CLACK_PERMITS && !atomic_load(role == SENDER ? &c->receivers : &c->senders));
}
bool clack_sync_is_closed(ClackEnd *e) {
    pthread_mutex_lock(&e->of->lock);
    bool closed = is_closed(e->of, e->role);
    pthread_mutex_unlock(&e->of->lock);
    return closed;
}
int64_t clack_sync_count(ClackEnd *e, int what) {
    Sync *c = e->of;
    pthread_mutex_lock(&c->lock);
    int64_t n = what == 1 ? atomic_load(&c->senders) : what == 2 ? atomic_load(&c->receivers) : what == 3 ? c->room :
                c->kind == CLACK_PERMITS ? c->permits : c->kind == CLACK_BROADCAST && e->role == RECEIVER ?
                (int64_t)(c->count - e->at) : (int64_t)c->len;
    pthread_mutex_unlock(&c->lock);
    return n;
}
/* With the lock held; claims what is there for this arm. Without one on return, and with one again, if it had to wait for its turn. */
static int claimed(Sync *c, bool stoppable) {
    if (!stoppable) return 1;
    if (op_stopped()) return 0;
    int may = op_claim();
    if (may != 2) return may;
    pthread_mutex_unlock(&c->lock);
    op_turn();
    pthread_mutex_lock(&c->lock);
    return 2;
}
/* Most of the time nobody has to wait, so the condition, the clock and the abort are only looked after by the first wait. */
typedef struct { Waiter w; bool stoppable, again, ready; int64_t ms, until; } Wait;
static inline void start(Sync *c, Wait *x, int64_t ms) {
    x->stoppable = clack_stoppable(); x->again = x->ready = false; x->ms = ms; x->until = 0;
    pthread_mutex_lock(&c->lock);
}
static int64_t ms_from_now(int64_t ms) {
    int64_t now = clack_time_monotonic_ns();
    return ms > (INT64_MAX - now) / 1000000 ? INT64_MAX : now + ms * 1000000;
}
static int waits(Sync *c, Wait *x, Line *l) {
    if (!x->ready) {
        x->w = (Waiter){NULL, PTHREAD_COND_INITIALIZER, false};
        if (x->ms > 0) x->until = ms_from_now(x->ms);
        x->ready = true;
        if (x->stoppable) {  /* the task's lock comes before that of the channel, so what is there is looked at once more */
            pthread_mutex_unlock(&c->lock);
            op_watch(&c->lock, &x->w.ready);
            pthread_mutex_lock(&c->lock);
            return CLACK_DONE;
        }
    }
    int r = wait_in(l, &c->lock, &x->w, x->stoppable, x->until, x->again);
    x->again = true;
    return r == STOPPED ? CLACK_CUT : r == LATE ? CLACK_NOT_NOW : CLACK_DONE;
}
static inline void finish(Sync *c, Wait *x) {
    pthread_mutex_unlock(&c->lock);
    if (!x->ready) return;
    if (x->stoppable) op_unwatch();
    pthread_cond_destroy(&x->w.ready);
}
static void room_for_one(Sync *c) {
    if (c->len < c->cap) return;
    size_t cap = c->cap ? 2 * c->cap : 4, size = size_of(c);
    uint8_t *data = clack_array(cap, size ? size : 1);
    for (size_t i = 0; i < c->len && size; ++i) memcpy(data + i * size, slot(c, i), size);
    free(c->data);
    c->data = data;
    c->cap = cap;
    c->head = 0;
}
int clack_sync_send(ClackEnd *e, void *value, int64_t ms) {
    Sync *c = e->of;
    uint8_t *old = NULL;
    Wait x;
    start(c, &x, ms);
    int r;
    for (;;) {
        if (is_closed(c, SENDER) || (c->kind == CLACK_ONCE && c->count)) { r = CLACK_CLOSED; break; }
        if (c->kind == CLACK_QUEUE && c->room >= 0 && ((int64_t)c->len >= c->room || (c->writers.first && ms && !x.again))) {
            if (!ms) { r = CLACK_NOT_NOW; break; }
            if ((r = waits(c, &x, &c->writers))) break;
            continue;
        }
        int may = ms ? claimed(c, x.stoppable) : 1;
        if (may == 2) continue;
        r = may ? CLACK_DONE : CLACK_CUT;
        break;
    }
    if (!r) {
        if (c->kind == CLACK_BROADCAST || c->kind == CLACK_WATCH) {
            if (c->kind == CLACK_WATCH || (int64_t)c->len == c->room) {  /* the oldest one goes, after the lock is free */
                old = clack_alloc(size_of(c) ? size_of(c) : 1);
                if (size_of(c)) memcpy(old, slot(c, 0), size_of(c));
                c->head = (c->head + 1) & (c->cap - 1);
                --c->len;
            }
        }
        room_for_one(c);
        give(c, slot(c, c->len), value);
        ++c->len;
        ++c->count;
        if (c->kind == CLACK_BROADCAST || c->kind == CLACK_WATCH) wake_all(&c->readers);
        else wake_one(&c->readers);
        if (c->kind == CLACK_QUEUE && c->room >= 0 && (int64_t)c->len < c->room) wake_one(&c->writers);
    } else if (x.again && c->room >= 0 && (int64_t)c->len < c->room) wake_one(&c->writers);
    finish(c, &x);
    if (old) drop_values(c, old, 1, 0, 1);
    return r;
}
int clack_sync_recv(ClackEnd *e, void *out, int64_t ms, uint64_t *lagged) {
    Sync *c = e->of;
    bool each = c->kind == CLACK_BROADCAST;
    Wait x;
    start(c, &x, ms);
    int r;
    for (;;) {
        uint64_t oldest = c->count - c->len;
        bool there = each ? e->at < c->count : c->len > 0;
        if (!there && !is_closed(c, RECEIVER)) {
            if (!ms) { r = CLACK_NOT_NOW; break; }
            if ((r = waits(c, &x, &c->readers))) break;
            continue;
        }
        int may = ms ? claimed(c, x.stoppable) : 1;
        if (may == 2) continue;
        r = !may ? CLACK_CUT : !there ? CLACK_CLOSED : CLACK_DONE;
        if (r) break;
        if (each && e->at < oldest) {
            *lagged = oldest - e->at;
            e->at = oldest;
            r = CLACK_LAGGED;
        } else if (each) {
            uint8_t *from = slot(c, (size_t)(e->at++ - oldest));
            if (c->ops && c->ops->clone) c->ops->clone(out, from);
            else if (size_of(c)) memcpy(out, from, size_of(c));
        } else {
            if (size_of(c)) memcpy(out, slot(c, 0), size_of(c));
            if (c->ops && c->ops->own) c->ops->own(out, true);
            c->head = (c->head + 1) & (c->cap - 1);
            --c->len;
            if (c->room >= 0) wake_one(&c->writers);
        }
        break;
    }
    if (!each && c->len) wake_one(&c->readers);  /* what this one does not take is for the next */
    finish(c, &x);
    return r;
}
int clack_sync_changed(ClackEnd *e) {
    Sync *c = e->of;
    Wait x;
    start(c, &x, -1);
    int r;
    for (;;) {
        bool there = e->role == RECEIVER && c->kind == CLACK_WATCH && e->at != c->count;
        if (!there && !is_closed(c, e->role)) {
            if ((r = waits(c, &x, e->role == SENDER ? &c->closed_waiters : &c->readers))) break;
            x.again = false;
            continue;
        }
        int may = claimed(c, x.stoppable);
        if (may == 2) continue;
        r = !may ? CLACK_CUT : there ? CLACK_DONE : CLACK_CLOSED;
        if (!r) e->at = c->count;
        break;
    }
    finish(c, &x);
    return r;
}
bool clack_sync_unseen(ClackEnd *e) {
    pthread_mutex_lock(&e->of->lock);
    bool unseen = e->at != e->of->count;
    pthread_mutex_unlock(&e->of->lock);
    return unseen;
}
void clack_sync_look(ClackEnd *e, void *out, bool seen) {
    Sync *c = e->of;
    pthread_mutex_lock(&c->lock);
    if (c->ops && c->ops->clone) c->ops->clone(out, slot(c, 0));
    else if (size_of(c)) memcpy(out, slot(c, 0), size_of(c));
    if (seen) e->at = c->count;
    pthread_mutex_unlock(&c->lock);
}
int clack_sync_acquire(ClackEnd *e, int64_t permits, int64_t ms, ClackEnd **permit) {
    Sync *c = e->of;
    if (permits < 0) clack_panic("a number of permits cannot be negative", __FILE__, __LINE__);
    Wait x;
    start(c, &x, ms);
    int r;
    for (;;) {
        if (c->closed) { r = CLACK_CLOSED; break; }
        if (c->permits < permits || (c->readers.first && ms && !x.again)) {
            if (!ms) { r = CLACK_NOT_NOW; break; }
            if ((r = waits(c, &x, &c->readers))) break;
            continue;
        }
        int may = ms ? claimed(c, x.stoppable) : 1;
        if (may == 2) continue;
        r = may ? CLACK_DONE : CLACK_CUT;
        break;
    }
    if (!r) {
        c->permits -= permits;
        *permit = end_of(c, PERMIT, (uint64_t)permits);
    }
    if (c->permits > 0) wake_one(&c->readers);
    finish(c, &x);
    return r;
}
void clack_sync_permits(ClackEnd *e, int64_t more) {
    if (more < 0) clack_panic("a number of permits cannot be negative", __FILE__, __LINE__);
    Sync *c = e->of;
    pthread_mutex_lock(&c->lock);
    if (e->role == PERMIT) e->at = 0;
    else { c->permits += more; wake_one(&c->readers); }
    pthread_mutex_unlock(&c->lock);
}
uint64_t clack_str_number_after(ClackString s, size_t at) {
    uint64_t n = 0;
    for (; at < s.len && s.data[at] >= '0' && s.data[at] <= '9'; ++at) n = 10 * n + (uint64_t)(s.data[at] - '0');
    return n;
}
ClackString clack_sync_error(ClackEnd *e, int why, uint64_t lagged) {
    bool permits = e->of->kind == CLACK_PERMITS;
    if (why == CLACK_LAGGED) {
        char text[64];
        snprintf(text, sizeof text, "channel lagged by %llu", (unsigned long long)lagged);
        return clack_str_from_cstr(text);
    }
    return clack_str_from_cstr(why == CLACK_CLOSED ? (permits ? "semaphore closed" : "channel closed") :
                               why == CLACK_NOT_NOW ? (permits ? "no permits available" : e->role == SENDER ? "no available capacity" : "channel empty") :
                               "stopped while waiting");
}
/* A semaphore that is a `static`: the first use makes it, and it stays. */
ClackEnd *clack_sync_static(const char *name, int64_t permits) {
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static struct Named { const char *name; ClackEnd *end; struct Named *next; } *all;
    pthread_mutex_lock(&lock);
    struct Named *n = all;
    while (n && strcmp(n->name, name)) n = n->next;
    if (!n) {
        n = clack_alloc(sizeof *n);
        *n = (struct Named){name, clack_sync_open(CLACK_PERMITS, permits < 0 ? 0 : permits, NULL, NULL, NULL), all};
        clack_sync_own(n->end, false);
        all = n;
    }
    pthread_mutex_unlock(&lock);
    return n->end;
}

/* Batch input is immutable for the lifetime of all workers. Each index has
 * exactly one writer; joining publishes all results in submission order. */
typedef struct {
    ClackJson *commands;
    ClackCmdOutput *results;
    atomic_size_t next;
} Batch;

#define LIT(s) ((ClackString){(s), sizeof(s) - 1, 0})

static ClackCmdOutput run_command(ClackJson *object) {
    ClackJson *cmd = clack_json_object_get(object, LIT("cmd"));
    ClackJson *cwd = clack_json_object_get(object, LIT("cwd"));
    ClackJson *timeout = clack_json_object_get(object, LIT("timeout_ms"));
    if (!cmd || cmd->kind != CLACK_JSON_STR || (cwd && cwd->kind != CLACK_JSON_STR) ||
        (timeout && timeout->kind != CLACK_JSON_INT)) {
        return (ClackCmdOutput){-1, clack_str_new(), clack_str_from_cstr("invalid batch command"), false};
    }
#ifdef CLACK_OS_WINDOWS
    ClackString shell = LIT(CLACK_WIN_SHELL), argv[] = {clack_json_text(cmd)};
#else
    ClackString shell = LIT("/bin/sh"), argv[] = {LIT("-c"), clack_json_text(cmd)};
#endif
    ClackVec args = {(uint8_t *)argv, sizeof argv / sizeof *argv, sizeof argv / sizeof *argv, sizeof *argv};
    return clack_proc_run_timeout(shell, args, cwd ? clack_json_text(cwd) : LIT(""),
                                  timeout ? timeout->u.i : 0);
}

static void *run_batch(void *arg) {
    Batch *b = arg;
    for (;;) {
        size_t i = atomic_fetch_add(&b->next, 1);
        if (i >= b->commands->len) return NULL;
        b->results[i] = run_command(clack_json_at(b->commands, i));
    }
}

ClackString clack_proc_run_batch(ClackString cmds_json, int64_t max_parallel) {
    ClackJson *cmds = clack_json_parse(cmds_json, NULL);
    if (!cmds || cmds->kind != CLACK_JSON_ARRAY || !cmds->len) {
        clack_json_free(cmds);
        return clack_str_from_cstr("[]");
    }
    size_t n = cmds->len;
    Batch batch = {cmds, clack_calloc(n, sizeof(ClackCmdOutput)), 0};
    pthread_t workers[31];
    size_t count = 0;
    size_t limit = max_parallel <= 0 ? 4 : max_parallel > 32 ? 32 : (size_t)max_parallel;
    if (limit > n) limit = n;
    while (count + 1 < limit && !pthread_create(&workers[count], NULL, run_batch, &batch)) ++count;
    run_batch(&batch);
    for (size_t i = 0; i < count; ++i) pthread_join(workers[i], NULL);
    clack_json_free(cmds);

    ClackJson *results = clack_json_array();
    for (size_t i = 0; i < n; ++i) {
        ClackCmdOutput *r = &batch.results[i];
        ClackJson *obj = clack_json_object();
        clack_json_object_set(obj, LIT("exit_code"), clack_json_int(r->exit_code));
        clack_json_object_set(obj, LIT("stdout"), clack_json_str(r->stdout_str));
        clack_json_object_set(obj, LIT("stderr"), clack_json_str(r->stderr_str));
        clack_json_object_set(obj, LIT("ok"), clack_json_bool(r->ok));
        clack_json_array_push(results, obj);
        clack_str_drop(&r->stdout_str);
        clack_str_drop(&r->stderr_str);
    }
    free(batch.results);
    ClackString json = clack_json_stringify(results);
    clack_json_free(results);
    return json;
}
