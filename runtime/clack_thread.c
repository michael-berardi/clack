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
#include <pthread.h>
#include <stdatomic.h>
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
    atomic_int over;  /* 1: it has ended, or nobody will join it. Whoever comes second frees it */
} Thread;

static void *thread_main(void *arg) {
    Thread *t = arg;
    t->result = t->fn(t->arg);
    if (atomic_exchange(&t->over, 1)) free(t);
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

void clack_thread_detach__(int64_t handle) {
    size_t s = shard_of(handle);
    pthread_mutex_lock(&shard_locks[s]);
    Handle **link = lookup(handle);
    Thread *t = *link && (*link)->kind == THREAD ? (Thread *)*link : NULL;
    if (t) *link = t->handle.next;
    pthread_mutex_unlock(&shard_locks[s]);
    if (!t) return;
    pthread_detach(t->thread);
    if (atomic_exchange(&t->over, 1)) free(t);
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

typedef struct {
    Handle handle;
    pthread_mutex_t lock;
    pthread_cond_t ready;
    Message *head, *tail;
    bool closed;
} Channel;

int64_t clack_chan_new(void) {
    Channel *c = clack_calloc(1, sizeof *c);
    if (pthread_mutex_init(&c->lock, NULL)) { free(c); return -1; }
    if (pthread_cond_init(&c->ready, NULL)) {
        pthread_mutex_destroy(&c->lock);
        free(c);
        return -1;
    }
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
        pthread_cond_destroy(&c->ready);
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
        pthread_cond_signal(&c->ready);
    }
    channel_release(c);
    return sent;
}

static bool channel_receive(int64_t id, ClackString *out, bool block) {
    if (!out) return false;
    *out = (ClackString){0};
    Channel *c = (Channel *)acquire(id, CHANNEL, false);
    if (!c) return false;
    pthread_mutex_lock(&c->lock);
    while (block && !c->head && !c->closed) pthread_cond_wait(&c->ready, &c->lock);
    bool received = c->head != NULL;
    if (received) {
        Message *msg = c->head;
        c->head = msg->next;
        if (!c->head) c->tail = NULL;
        *out = msg->text;
        free(msg);
    }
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
    pthread_cond_broadcast(&c->ready);
    channel_release(c);
}

void clack_chan_close(int64_t id) { channel_close(id, false); }
void clack_chan_drop(int64_t id) { channel_close(id, true); }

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
void clack_thread_detach__(int64_t handle) {}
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
#endif
