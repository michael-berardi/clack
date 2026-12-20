/* Clack threads, synchronization, and ordered process batches. Apache-2.0 */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "clack_rt.h"

#ifndef CLACK_OS_WINDOWS
#include <pthread.h>
#include <stdatomic.h>

/* Handles are typed and never point into a relocatable array. References
 * keep a dropped channel alive for blocked receivers, and a dropped mutex
 * alive through its last unlock. Never block on a user lock under registry. */
typedef enum { THREAD, MUTEX, CHANNEL } Kind;
typedef struct Handle {
    struct Handle *next;
    int64_t id;
    Kind kind;
    size_t refs;
    bool dropped;
} Handle;

static pthread_mutex_t registry = PTHREAD_MUTEX_INITIALIZER;
#define BUCKETS 256
static Handle *handles[BUCKETS];
static int64_t last_id;

static Handle **lookup(int64_t id) {
    Handle **link = &handles[(uint64_t)id % BUCKETS];
    while (*link && (*link)->id != id) link = &(*link)->next;
    return link;
}

static int64_t publish(Handle *h, Kind kind) {
    pthread_mutex_lock(&registry);
    Handle **link;
    do {
        last_id = last_id == INT64_MAX ? 1 : last_id + 1;
        link = lookup(last_id);
    } while (*link);
    int64_t id = last_id;
    *h = (Handle){.id = id, .kind = kind};
    *link = h;
    pthread_mutex_unlock(&registry);
    return id;
}

static Handle *acquire(int64_t id, Kind kind, bool drop) {
    pthread_mutex_lock(&registry);
    Handle *h = *lookup(id);
    if (h && h->kind == kind && !h->dropped) {
        ++h->refs;
        h->dropped = drop;
    } else h = NULL;
    pthread_mutex_unlock(&registry);
    return h;
}

/* Returns true only to the final owner, responsible for destruction. */
static bool release(Handle *h) {
    pthread_mutex_lock(&registry);
    bool destroy = --h->refs == 0 && h->dropped;
    if (destroy) *lookup(h->id) = h->next;
    pthread_mutex_unlock(&registry);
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
    pthread_mutex_lock(&registry);
    Handle **link = lookup(handle);
    Thread *t = *link && (*link)->kind == THREAD ? (Thread *)*link : NULL;
    if (!t || pthread_equal(t->thread, pthread_self())) {
        pthread_mutex_unlock(&registry);
        return -1;
    }
    *link = t->handle.next;
    pthread_mutex_unlock(&registry);
    if (pthread_join(t->thread, NULL)) {
        /* A failed join does not establish that the worker has stopped. */
        pthread_mutex_lock(&registry);
        *lookup(handle) = &t->handle;
        t->handle.next = NULL;
        pthread_mutex_unlock(&registry);
        return -1;
    }
    int64_t result = t->result;
    free(t);
    return result;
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
    pthread_mutex_lock(&registry);
    Handle *h = *lookup(id);
    Mutex *m = h && h->kind == MUTEX ? (Mutex *)h : NULL;
    bool unlocked = m && !pthread_mutex_unlock(&m->lock);
    pthread_mutex_unlock(&registry);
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
#endif
