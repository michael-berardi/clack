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

#ifndef CLACK_OS_WINDOWS
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/thread_act.h>
#include <mach/thread_policy.h>
#elif defined(__linux__)
#include <sched.h>
#endif

/* Handles are typed and sharded across 16 independent lock stripes to eliminate
 * global contention across concurrent mutexes, channels, and atomics. */
typedef enum { THREAD, MUTEX, CHANNEL, ATOMIC } Kind;
typedef struct Handle {
    struct Handle *next;
    int64_t id;
    Kind kind;
    size_t refs;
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
        ++h->refs;
        h->dropped = drop;
    } else h = NULL;
    pthread_mutex_unlock(&shard_locks[s]);
    return h;
}

/* Returns true only to the final owner, responsible for destruction. */
static bool release(Handle *h) {
    size_t s = shard_of(h->id);
    pthread_mutex_lock(&shard_locks[s]);
    bool destroy = --h->refs == 0 && h->dropped;
    if (destroy) *lookup(h->id) = h->next;
    pthread_mutex_unlock(&shard_locks[s]);
    return destroy;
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
    long n = sysconf(_SC_NPROCESSORS_ONLN);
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

int64_t clack_atomic_load(int64_t id, int64_t order) {
    AtomicI64 *a = (AtomicI64 *)acquire(id, ATOMIC, false);
    if (!a) return 0;
    memory_order mo = map_order(order);
    if (mo == memory_order_release || mo == memory_order_acq_rel) mo = memory_order_acquire;
    int64_t v = atomic_load_explicit(&a->value, mo);
    if (release(&a->handle)) free(a);
    return v;
}

void clack_atomic_store(int64_t id, int64_t val, int64_t order) {
    AtomicI64 *a = (AtomicI64 *)acquire(id, ATOMIC, false);
    if (!a) return;
    memory_order mo = map_order(order);
    if (mo == memory_order_acquire || mo == memory_order_acq_rel) mo = memory_order_release;
    atomic_store_explicit(&a->value, val, mo);
    if (release(&a->handle)) free(a);
}

int64_t clack_atomic_fetch_add(int64_t id, int64_t delta, int64_t order) {
    AtomicI64 *a = (AtomicI64 *)acquire(id, ATOMIC, false);
    if (!a) return 0;
    int64_t old = atomic_fetch_add_explicit(&a->value, delta, map_order(order));
    if (release(&a->handle)) free(a);
    return old;
}

bool clack_atomic_cas(int64_t id, int64_t expected, int64_t desired, int64_t order) {
    AtomicI64 *a = (AtomicI64 *)acquire(id, ATOMIC, false);
    if (!a) return false;
    memory_order succ = map_order(order);
    memory_order fail = (succ == memory_order_release || succ == memory_order_acq_rel)
                        ? memory_order_relaxed : succ;
    bool ok = atomic_compare_exchange_strong_explicit(&a->value, &expected, desired, succ, fail);
    if (release(&a->handle)) free(a);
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

void clack_mutex_lock(int64_t id) {
    Mutex *m = (Mutex *)acquire(id, MUTEX, false);
    if (m && pthread_mutex_lock(&m->lock)) mutex_release(m);
}

void clack_mutex_unlock(int64_t id) {
    /* Only a successful unlock can release the reference held by lock. */
    size_t s = shard_of(id);
    pthread_mutex_lock(&shard_locks[s]);
    Handle *h = *lookup(id);
    Mutex *m = h && h->kind == MUTEX ? (Mutex *)h : NULL;
    bool unlocked = m && !pthread_mutex_unlock(&m->lock);
    pthread_mutex_unlock(&shard_locks[s]);
    if (unlocked) mutex_release(m);
}

void clack_mutex_drop(int64_t id) {
    Mutex *m = (Mutex *)acquire(id, MUTEX, true);
    if (m) mutex_release(m);
}

typedef struct Message {
    ClackString text;
    struct Message *next;
} Message;

/* Each receiver that waits has a condition of its own: a message, or an abort, wakes that one and no other. */
typedef struct Waiter {
    struct Waiter *next;
    pthread_cond_t ready;
    bool woken;
} Waiter;

typedef struct {
    Handle handle;
    pthread_mutex_t lock;
    Message *head, *tail;
    Waiter *first, *last;
    bool closed;
} Channel;

/* Both with the channel locked. A woken waiter is no longer in the line. */
static void wake_one(Channel *c) {
    Waiter *w = c->first;
    if (!w) return;
    c->first = w->next;
    if (!c->first) c->last = NULL;
    w->woken = true;
    pthread_cond_signal(&w->ready);
}
static void leave_line(Channel *c, Waiter *w) {
    Waiter **at = &c->first, *before = NULL;
    while (*at && *at != w) { before = *at; at = &before->next; }
    if (!*at) return;
    *at = w->next;
    if (c->last == w) c->last = before;
}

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
        wake_one(c);
    }
    channel_release(c);
    return sent;
}

static bool channel_receive(int64_t id, ClackString *out, bool block) {
    if (!out) return false;
    *out = (ClackString){0};
    Channel *c = (Channel *)acquire(id, CHANNEL, false);
    if (!c) return false;
    bool stoppable = clack_stoppable();
    Waiter w = {NULL, PTHREAD_COND_INITIALIZER, false};
    if (stoppable) clack_stop_ops->watch(&c->lock, &w.ready);
    pthread_mutex_lock(&c->lock);
    bool stop = false;
    while (block && !stop && !c->head && !c->closed) {
        w.next = NULL;
        w.woken = false;
        if (c->last) c->last->next = &w;
        else c->first = &w;
        c->last = &w;
        while (!w.woken && !stop) {
            if (!stoppable) pthread_cond_wait(&w.ready, &c->lock);
            else stop = !clack_stop_ops->cond_wait(&w.ready, &c->lock);
        }
        if (!w.woken) leave_line(c, &w);
    }
    bool received = c->head != NULL && !(stoppable && clack_stopped()) && clack_claim();
    if (!received && c->head) wake_one(c);  /* what this one does not take is for the next */
    if (received) {
        Message *msg = c->head;
        c->head = msg->next;
        if (!c->head) c->tail = NULL;
        *out = msg->text;
        free(msg);
    }
    pthread_mutex_unlock(&c->lock);
    if (stoppable) clack_stop_ops->unwatch();
    pthread_cond_destroy(&w.ready);
    pthread_mutex_lock(&c->lock);
    channel_release(c);
    return received;
}

bool clack_chan_recv(int64_t id, ClackString *out) { return channel_receive(id, out, true); }
bool clack_chan_try_recv(int64_t id, ClackString *out) { return channel_receive(id, out, false); }

static void channel_close(int64_t id, bool drop) {
    Channel *c = (Channel *)acquire(id, CHANNEL, drop);
    if (!c) return;
    pthread_mutex_lock(&c->lock);
    c->closed = true;
    while (c->first) wake_one(c);
    channel_release(c);
}

void clack_chan_close(int64_t id) { channel_close(id, false); }
void clack_chan_drop(int64_t id) { channel_close(id, true); }

/* ---- Tasks ----
 * Lock order: a task's `lock` may be held while the mutex it waits on is taken, never the other way round. */
typedef struct Group {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    atomic_int refs;
    int winner, n;
    ClackTaskState *tasks[32];
} Group;

struct ClackTaskState {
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
    ClackTaskDrop drop;
    void *env, *result;
    Group *group;
};

typedef struct {
    ClackTaskState *task;
    int64_t deadline; /* monotonic ns, 0 without one */
    bool late;        /* something was cut short by the deadline */
    Group *building;
} Self;

static pthread_key_t self_key;
static pthread_once_t self_once = PTHREAD_ONCE_INIT;
static const ClackStopOps stop_ops;

static void make_key(void) {
    if (pthread_key_create(&self_key, free)) clack_panic("cannot set up tasks", __FILE__, __LINE__);
    clack_stop_ops = &stop_ops;
}
static Self *self_get(void) { return pthread_getspecific(self_key); }
static Self *self_make(void) {
    pthread_once(&self_once, make_key);
    Self *s = self_get();
    if (!s) {
        s = clack_calloc(1, sizeof *s);
        if (pthread_setspecific(self_key, s)) clack_panic("cannot set up tasks", __FILE__, __LINE__);
    }
    return s;
}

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
    if (s->deadline && clack_time_monotonic_ns() >= s->deadline) {
        s->late = true;
        return true;
    }
    return false;
}
static int op_wake_fd(void) {
    Self *s = self_get();
    ClackTaskState *t = s ? s->task : NULL;
    if (!t) return -1;
    if (t->wake_read < 0) {
        int p[2];
        if (pipe(p)) clack_panic("too many open files to wait in a task", __FILE__, __LINE__);
        fcntl(p[0], F_SETFD, FD_CLOEXEC);
        fcntl(p[1], F_SETFD, FD_CLOEXEC);
        t->wake_read = p[0];
        atomic_store(&t->wake_write, p[1]);
        if (atomic_load(&t->cancel) && write(p[1], "x", 1) < 0) { /* seen by the check before the wait */ }
    }
    return t->wake_read;
}
static int64_t op_left_ms(void) {
    Self *s = self_get();
    if (!s || !s->deadline) return -1;
    int64_t ns = s->deadline - clack_time_monotonic_ns();
    return ns <= 0 ? 0 : (ns + 999999) / 1000000;
}
static bool op_claim(void) {
    Self *s = self_get();
    ClackTaskState *t = s ? s->task : NULL;
    if (!t || !t->group) return true;
    Group *g = t->group;
    pthread_mutex_lock(&g->lock);
    if (g->winner == -1) {
        g->winner = t->index;
        pthread_cond_broadcast(&g->cond);
    }
    bool won = g->winner == t->index;
    pthread_mutex_unlock(&g->lock);
    if (!won) {
        atomic_store(&t->cancel, true);
        atomic_store(&t->seen, true);
    }
    return won;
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
static bool op_cond_wait(void *cond, void *mutex) {
    if (op_stopped()) return false;
    int64_t left = op_left_ms();
    if (left < 0) {
        pthread_cond_wait(cond, mutex);
    } else {
        struct timespec at;
        clock_gettime(CLOCK_REALTIME, &at);
        int64_t ns = at.tv_nsec + (left % 1000) * 1000000;
        at.tv_sec += (time_t)(left / 1000 + ns / 1000000000);
        at.tv_nsec = (long)(ns % 1000000000);
        pthread_cond_timedwait(cond, mutex, &at);
    }
    return true;
}
static const ClackStopOps stop_ops = {op_stoppable, op_stopped, op_wake_fd, op_left_ms, op_claim, op_watch, op_unwatch, op_cond_wait};

static void group_release(Group *g) {
    if (atomic_fetch_sub(&g->refs, 1) != 1) return;
    pthread_cond_destroy(&g->cond);
    pthread_mutex_destroy(&g->lock);
    free(g);
}
static void task_release(ClackTaskState *t) {
    if (atomic_fetch_sub(&t->refs, 1) != 1) return;
    if (!t->taken && t->drop) t->drop(t->result);
    if (t->wake_read >= 0) {
        close(t->wake_read);
        close(atomic_load(&t->wake_write));
    }
    pthread_cond_destroy(&t->done_cond);
    pthread_mutex_destroy(&t->done_lock);
    pthread_mutex_destroy(&t->lock);
    free(t->result);
    free(t);
}

static void *task_main(void *arg) {
    ClackTaskState *t = arg;
    Self *s = self_make();
    s->task = t;
    t->run(t->env, t->result);
    free(t->env);
    pthread_mutex_lock(&t->done_lock);
    atomic_store(&t->done, true);
    pthread_cond_broadcast(&t->done_cond);
    pthread_mutex_unlock(&t->done_lock);
    if (t->group) {
        pthread_mutex_lock(&t->group->lock);
        if (t->group->winner == -1 && !atomic_load(&t->seen)) {
            t->group->winner = t->index;
            pthread_cond_broadcast(&t->group->cond);
        }
        pthread_mutex_unlock(&t->group->lock);
        group_release(t->group);
    }
    s->task = NULL;
    task_release(t);
    return NULL;
}

ClackTask clack_task_spawn(ClackTaskRun run, ClackTaskDrop drop, void *env, size_t result_size, bool blocking) {
    Self *s = self_make();
    ClackTaskState *t = clack_calloc(1, sizeof *t);
    t->run = run;
    t->drop = drop;
    t->env = env;
    t->result = clack_calloc(1, result_size ? result_size : 1);
    t->wake_read = -1;
    atomic_init(&t->wake_write, -1);
    atomic_init(&t->refs, 2);
    if (pthread_mutex_init(&t->lock, NULL) || pthread_mutex_init(&t->done_lock, NULL) ||
        pthread_cond_init(&t->done_cond, NULL)) clack_panic("cannot start a task", __FILE__, __LINE__);
    Group *g = s->building;
    if (g) {
        if (g->n >= 32) clack_panic("select! takes at most 32 arms", __FILE__, __LINE__);
        t->group = g;
        t->index = g->n;
        atomic_fetch_add(&g->refs, 1);
        atomic_fetch_add(&t->refs, 1);
        g->tasks[g->n++] = t;
    }
    pthread_attr_t attr;
    pthread_t thread;
    if (pthread_attr_init(&attr) || pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED) ||
        pthread_attr_setstacksize(&attr, blocking ? 2u << 20 : 512u << 10) ||
        pthread_create(&thread, &attr, task_main, t))
        clack_panic("cannot start a task: no more threads", __FILE__, __LINE__);
    pthread_attr_destroy(&attr);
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

int clack_task_join(ClackTask h, void *out, size_t size) {
    ClackTaskState *t = h.p;
    if (!t) return 2;
    bool stoppable = op_stoppable();
    if (stoppable) op_watch(&t->done_lock, &t->done_cond);
    pthread_mutex_lock(&t->done_lock);
    while (!atomic_load(&t->done)) {
        if (!stoppable) pthread_cond_wait(&t->done_cond, &t->done_lock);
        else if (!op_cond_wait(&t->done_cond, &t->done_lock)) break;
    }
    int r;
    if (!atomic_load(&t->done) || !clack_claim()) r = 3;
    else if (atomic_load(&t->seen)) r = 1;
    else if (t->taken) r = 2;
    else {
        if (size) memcpy(out, t->result, size);
        t->taken = true;
        r = 0;
    }
    pthread_mutex_unlock(&t->done_lock);
    if (stoppable) op_unwatch();
    return r;
}

bool clack_task_stopped(void) { return clack_stopped(); }

int64_t clack_task_deadline_push(int64_t ms) {
    Self *s = self_make();
    int64_t before = s->deadline, now = clack_time_monotonic_ns();
    if (ms < 0) ms = 0;
    if (ms > INT64_C(1000000000000)) ms = INT64_C(1000000000000);
    int64_t at = ms > (INT64_MAX - now) / 1000000 ? INT64_MAX : now + ms * 1000000;
    s->deadline = before && before < at ? before : at;
    s->late = false;
    return before;
}
bool clack_task_deadline_pop(int64_t before) {
    Self *s = self_make();
    bool late = s->late;
    s->late = false;
    s->deadline = before;
    return late;
}

void clack_task_select_begin(void) {
    Self *s = self_make();
    Group *g = clack_calloc(1, sizeof *g);
    g->winner = -1;
    atomic_init(&g->refs, 1);
    if (pthread_mutex_init(&g->lock, NULL) || pthread_cond_init(&g->cond, NULL))
        clack_panic("cannot start select!", __FILE__, __LINE__);
    s->building = g;
}

/* The arm that first takes something or finishes wins; the others are stopped and waited for. -1: the caller was stopped. */
int64_t clack_task_select_wait(void) {
    Self *s = self_make();
    Group *g = s->building;
    s->building = NULL;
    if (!g) return -1;
    bool stoppable = op_stoppable();
    if (stoppable) op_watch(&g->lock, &g->cond);
    pthread_mutex_lock(&g->lock);
    while (g->winner == -1) {
        if (!stoppable) pthread_cond_wait(&g->cond, &g->lock);
        else if (!op_cond_wait(&g->cond, &g->lock)) break;
    }
    int winner = stoppable && op_stopped() ? -1 : g->winner;
    if (winner == -1) g->winner = -2;
    pthread_mutex_unlock(&g->lock);
    if (stoppable) op_unwatch();
    for (int i = 0; i < g->n; ++i)
        if (i != winner) clack_task_abort((ClackTask){g->tasks[i]});
    for (int i = 0; i < g->n; ++i) {
        if (i != winner) wait_done(g->tasks[i]);
        task_release(g->tasks[i]);
    }
    group_release(g);
    return winner;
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
    ClackString argv[] = {LIT("-c"), cmd->u.s};
    ClackVec args = {(uint8_t *)argv, 2, 2, sizeof *argv};
    return clack_proc_run_timeout(LIT("/bin/sh"), args, cwd ? cwd->u.s : LIT(""),
                                  timeout ? timeout->u.i : 0);
}

static void *run_batch(void *arg) {
    Batch *b = arg;
    for (;;) {
        size_t i = atomic_fetch_add(&b->next, 1);
        if (i >= b->commands->u.arr.len) return NULL;
        b->results[i] = run_command(b->commands->u.arr.items[i]);
    }
}

ClackString clack_proc_run_batch(ClackString cmds_json, int64_t max_parallel) {
    ClackJson *cmds = clack_json_parse(cmds_json, NULL);
    if (!cmds || cmds->kind != CLACK_JSON_ARRAY || !cmds->u.arr.len) {
        clack_json_free(cmds);
        return clack_str_from_cstr("[]");
    }
    size_t n = cmds->u.arr.len;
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
#else
int64_t clack_thread_spawn(ClackThreadFn fn, int64_t arg) { return -1; }
int64_t clack_thread_join(int64_t handle) { return -1; }
int64_t clack_mutex_new(void) { return -1; }
void clack_mutex_lock(int64_t id) {}
void clack_mutex_unlock(int64_t id) {}
void clack_mutex_drop(int64_t id) {}
int64_t clack_chan_new(void) { return -1; }
bool clack_chan_send(int64_t id, ClackString msg) { return false; }
bool clack_chan_recv(int64_t id, ClackString *out) { if (out) *out = (ClackString){0}; return false; }
bool clack_chan_try_recv(int64_t id, ClackString *out) { return clack_chan_recv(id, out); }
void clack_chan_close(int64_t id) {}
void clack_chan_drop(int64_t id) {}
ClackString clack_proc_run_batch(ClackString cmds_json, int64_t max_parallel) { return clack_str_from_cstr("[]"); }
int64_t clack_thread_available_parallelism(void) { return 1; }
bool clack_thread_set_affinity(int64_t core_id) { (void)core_id; return false; }
int64_t clack_atomic_new(int64_t init) { (void)init; return -1; }
int64_t clack_atomic_load(int64_t id, int64_t order) { (void)id; (void)order; return 0; }
void clack_atomic_store(int64_t id, int64_t val, int64_t order) { (void)id; (void)val; (void)order; }
int64_t clack_atomic_fetch_add(int64_t id, int64_t delta, int64_t order) { (void)id; (void)delta; (void)order; return 0; }
bool clack_atomic_cas(int64_t id, int64_t expected, int64_t desired, int64_t order) { (void)id; (void)expected; (void)desired; (void)order; return false; }
void clack_atomic_drop(int64_t id) { (void)id; }
static _Noreturn void no_tasks(void) { clack_panic("std::task is not available on Windows", __FILE__, __LINE__); }
ClackTask clack_task_spawn(ClackTaskRun run, ClackTaskDrop drop, void *env, size_t result_size, bool blocking) { no_tasks(); }
ClackTask clack_task_clone(ClackTask t) { return t; }
void clack_task_drop(ClackTask t) { (void)t; }
int clack_task_join(ClackTask t, void *out, size_t size) { no_tasks(); }
void clack_task_abort(ClackTask t) { (void)t; }
void clack_task_stop(ClackTask t) { (void)t; }
bool clack_task_is_finished(ClackTask t) { return true; }
bool clack_task_stopped(void) { return false; }
int64_t clack_task_deadline_push(int64_t ms) { no_tasks(); }
bool clack_task_deadline_pop(int64_t before) { no_tasks(); }
void clack_task_select_begin(void) { no_tasks(); }
int64_t clack_task_select_wait(void) { no_tasks(); }
#endif
