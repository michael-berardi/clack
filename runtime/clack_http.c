/* Clack HTTP, TLS and streaming server-sent events. Apache-2.0 */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "clack_rt.h"
#define free(p) clack_free(p)  /* what comes from clack_alloc is not always malloc's */

#define LIT(s) ((ClackString){(s), sizeof(s) - 1, 0})

#include <pthread.h>
#include <stdatomic.h>
#ifdef CLACK_OS_WINDOWS
#include "clack_win.h"
#include "clack_win_http.h"
#else
#include <curl/curl.h>
#include <fcntl.h>
#include <unistd.h>
#define part_keep rename
#define part_remove unlink
#endif

static pthread_once_t curl_once = PTHREAD_ONCE_INIT;
static CURLcode curl_init_result;

#ifndef CLACK_OS_WINDOWS
#define HTTP_POOL_MAX 16
#define HTTP_POOL_MAX_IDLE_NS (60LL * 1000000000LL)
typedef struct { CURL *easy; CURLM *multi; int64_t released_ns; } PooledHandle;
static pthread_mutex_t http_pool_lock = PTHREAD_MUTEX_INITIALIZER;
static PooledHandle http_pool[HTTP_POOL_MAX];
static size_t http_pool_len, http_active_handles;
static bool http_shutting_down, http_share_locks_ready;
static CURLSH *http_share;
static pthread_mutex_t http_share_locks[CURL_LOCK_DATA_LAST];

static void http_share_lock_cb(CURL *h, curl_lock_data d, curl_lock_access a, void *u) {
    (void)h; (void)a; (void)u;
    if ((unsigned)d < CURL_LOCK_DATA_LAST) pthread_mutex_lock(&http_share_locks[d]);
}
static void http_share_unlock_cb(CURL *h, curl_lock_data d, void *u) {
    (void)h; (void)u;
    if ((unsigned)d < CURL_LOCK_DATA_LAST) pthread_mutex_unlock(&http_share_locks[d]);
}
static void http_share_destroy(CURLSH *sh, bool destroy_locks) {
    if (sh) curl_share_cleanup(sh);
    if (destroy_locks)
        for (int i = 0; i < CURL_LOCK_DATA_LAST; ++i) pthread_mutex_destroy(&http_share_locks[i]);
}
static void http_destroy_list(PooledHandle *a, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (a[i].easy) {
            curl_easy_setopt(a[i].easy, CURLOPT_SHARE, NULL);
            curl_easy_cleanup(a[i].easy);
        }
        if (a[i].multi) curl_multi_cleanup(a[i].multi);
    }
}
static size_t http_pool_prune(int64_t now, PooledHandle *stale) {
    size_t keep = 0, n = 0;
    for (size_t i = 0; i < http_pool_len; ++i)
        if (now - http_pool[i].released_ns > HTTP_POOL_MAX_IDLE_NS) stale[n++] = http_pool[i];
        else http_pool[keep++] = http_pool[i];
    http_pool_len = keep;
    return n;
}
static void http_pool_teardown(void) {
    PooledHandle stale[HTTP_POOL_MAX]; size_t n;
    CURLSH *sh = NULL; bool dl = false;
    pthread_mutex_lock(&http_pool_lock);
    http_shutting_down = true;
    n = http_pool_len; memcpy(stale, http_pool, n * sizeof *stale); http_pool_len = 0;
    if (n) http_active_handles++;
    else if (!http_active_handles) { sh = http_share; http_share = NULL; dl = http_share_locks_ready; http_share_locks_ready = false; }
    pthread_mutex_unlock(&http_pool_lock);
    if (n) {
        http_destroy_list(stale, n);
        pthread_mutex_lock(&http_pool_lock);
        if (http_active_handles) http_active_handles--;
        if (!http_active_handles) { sh = http_share; http_share = NULL; dl = http_share_locks_ready; http_share_locks_ready = false; }
        pthread_mutex_unlock(&http_pool_lock);
    }
    http_share_destroy(sh, dl);
}
static CURL *http_pool_acquire(bool allow_pool, bool need_multi, CURLM **out_multi, CURLSH **out_share) {
    *out_multi = NULL; *out_share = NULL;
    if (!allow_pool) return curl_easy_init();
    PooledHandle stale[HTTP_POOL_MAX], got = {0};
    int64_t now = clack_time_monotonic_ns();
    pthread_mutex_lock(&http_pool_lock);
    size_t n = http_pool_prune(now, stale);
    if (!http_shutting_down) {
        if (http_pool_len) {
            size_t pick = http_pool_len - 1;
            for (size_t i = http_pool_len; i-- > 0;) {
                if (need_multi ? (http_pool[i].multi != NULL) : (http_pool[i].multi == NULL)) {
                    pick = i;
                    break;
                }
            }
            got = http_pool[pick];
            if (pick + 1 < http_pool_len)
                memmove(http_pool + pick, http_pool + pick + 1, (http_pool_len - pick - 1) * sizeof *http_pool);
            http_pool_len--;
            if (!need_multi && got.multi) {
                stale[n++] = (PooledHandle){NULL, got.multi, 0};
                got.multi = NULL;
            }
        }
        if (http_share) { *out_share = http_share; http_active_handles++; }
    }
    pthread_mutex_unlock(&http_pool_lock);
    http_destroy_list(stale, n);
    if (got.easy) { curl_easy_reset(got.easy); *out_multi = got.multi; return got.easy; }
    return curl_easy_init();
}
static void http_pool_release(CURL *easy, CURLM *multi, CURLSH *share, bool reusable, bool need_multi) {
    PooledHandle stale[HTTP_POOL_MAX + 1]; size_t n = 0;
    if (easy) curl_easy_setopt(easy, CURLOPT_SHARE, NULL);
    if (!need_multi && multi) {
        curl_multi_cleanup(multi);
        multi = NULL;
    }
    if (easy && reusable) curl_easy_reset(easy);
    else if (easy || multi) { PooledHandle h = {easy, multi, 0}; http_destroy_list(&h, 1); easy = NULL; multi = NULL; }
    int64_t now = easy ? clack_time_monotonic_ns() : 0;
    if (easy) {
        pthread_mutex_lock(&http_pool_lock);
        if (http_shutting_down) stale[n++] = (PooledHandle){easy, multi, 0};
        else {
            n = http_pool_prune(now, stale);
            if (http_pool_len == HTTP_POOL_MAX) {
                stale[n++] = http_pool[0];
                memmove(http_pool, http_pool + 1, (HTTP_POOL_MAX - 1) * sizeof *http_pool);
                http_pool_len = HTTP_POOL_MAX - 1;
            }
            http_pool[http_pool_len++] = (PooledHandle){easy, multi, now};
        }
        pthread_mutex_unlock(&http_pool_lock);
    }
    http_destroy_list(stale, n);
    if (share) {
        CURLSH *sh = NULL; bool dl = false;
        pthread_mutex_lock(&http_pool_lock);
        if (http_active_handles) http_active_handles--;
        if (http_shutting_down && !http_active_handles) {
            sh = http_share; http_share = NULL;
            dl = http_share_locks_ready; http_share_locks_ready = false;
        }
        pthread_mutex_unlock(&http_pool_lock);
        http_share_destroy(sh, dl);
    }
}
#else
static CURL *http_pool_acquire(bool allow_pool, bool need_multi, void **m, void **s) { (void)allow_pool; (void)need_multi; *m = NULL; *s = NULL; return curl_easy_init(); }
static void http_pool_release(CURL *e, void *m, void *s, bool r, bool need_multi) { (void)m; (void)s; (void)r; (void)need_multi; if (e) curl_easy_cleanup(e); }
#endif

static void init_curl(void) {
    curl_init_result = curl_global_init(CURL_GLOBAL_DEFAULT);
#ifndef CLACK_OS_WINDOWS
    if (curl_init_result == CURLE_OK) {
        for (int i = 0; i < CURL_LOCK_DATA_LAST; ++i) pthread_mutex_init(&http_share_locks[i], NULL);
        http_share_locks_ready = true;
        CURLSH *sh = curl_share_init();
        if (sh) {
            if (curl_share_setopt(sh, CURLSHOPT_LOCKFUNC, http_share_lock_cb) == CURLSHE_OK &&
                curl_share_setopt(sh, CURLSHOPT_UNLOCKFUNC, http_share_unlock_cb) == CURLSHE_OK) {
                curl_share_setopt(sh, CURLSHOPT_SHARE, CURL_LOCK_DATA_DNS);
                curl_share_setopt(sh, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
                http_share = sh;
            } else {
                curl_share_cleanup(sh);
            }
        }
        atexit(http_pool_teardown);
    }
#endif
    /* No curl_global_cleanup at exit: detached tasks/streams may still be in flight during exit. */
}

typedef struct EventSlot {
    ClackString event;
    ClackString data;
} EventSlot;

typedef struct Stream {
    struct Stream *next;
    int64_t handle;
    pthread_t worker;
    pthread_mutex_t lock;
    pthread_cond_t ready;
    EventSlot *ring;
    size_t ring_cap, ring_head, ring_len;
    size_t readers;
    atomic_bool cancel;
    atomic_bool idle_timed_out;
    _Atomic int64_t last_activity_ns;
    int64_t last_ul;
    bool done;
    int64_t status;
    ClackString error, headers_json;
    /* Owned request arguments and incremental framing state, worker only. */
    ClackString method, url, headers, body;
    int64_t timeout_ms;
    ClackString line, event, data;
    bool have_data, after_cr, first_line;
} Stream;

typedef struct {
    CURL *easy;
    ClackHttpResponse response;
    ClackJson *headers;
    size_t header_bytes;
    Stream *stream;
    /* Options of http::send. */
    int64_t max_bytes, received;
    char *save_to, *part;
    FILE *file;
    bool too_large, write_failed, follow_redirects, is_head;
} Transfer;

static bool header_valid(ClackString name, ClackString value) {
    if (!name.len) return false;
    for (size_t i = 0; i < name.len; ++i) {
        unsigned char c = (unsigned char)name.data[i];
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
            (!c || !strchr("!#$%&'*+-.^_`|~", c))) return false;
    }
    for (size_t i = 0; i < value.len; ++i) {
        unsigned char c = (unsigned char)value.data[i];
        if ((c < 32 && c != '\t') || c == 127) return false;
    }
    return true;
}

static bool add_header(struct curl_slist **list, const char *line) {
    struct curl_slist *next = curl_slist_append(*list, line);
    if (!next) return false;
    *list = next;
    return true;
}

static bool request_headers(ClackString input, struct curl_slist **list, bool json, bool sse, bool *has_ct) {
    ClackJson *obj = clack_json_parse(input.len ? input : LIT("{}"), NULL);
    bool ok = obj && obj->kind == CLACK_JSON_OBJECT;
    if (has_ct) *has_ct = false;
    for (size_t i = 0; ok && i < obj->len; ++i) {
        ClackString key = clack_json_key(obj, i), value = clack_json_text(clack_json_at(obj, i));
        if (clack_json_at(obj, i)->kind != CLACK_JSON_STR || !header_valid(key, value)) {
            ok = false;
            break;
        }
        ClackString name = clack_str_to_lower(key);
        if (clack_str_eq(name, LIT("content-type"))) { json = false; if (has_ct) *has_ct = true; }
        if (clack_str_eq(name, LIT("accept"))) sse = false;
        clack_str_drop(&name);
        /* curl's semicolon syntax sends an explicitly empty field. */
        ClackString line = clack_str_clone(key);
        clack_str_push_cstr(&line, value.len ? ": " : ";");
        clack_str_push_str(&line, value);
        ok = add_header(list, line.data);
        clack_str_drop(&line);
    }
    clack_json_free(obj);
    if (json && has_ct) *has_ct = true;
    return ok && (!json || add_header(list, "Content-Type: application/json")) &&
                 (!sse || add_header(list, "Accept: text/event-stream"));
}

static bool sse_idle_expired(Stream *s, int64_t now) {
    if (!s || s->timeout_ms <= 0 || s->timeout_ms > INT64_MAX / 1000000LL) return false;
    int64_t last = atomic_load_explicit(&s->last_activity_ns, memory_order_relaxed);
    if (now - last >= s->timeout_ms * 1000000LL) {
        atomic_store(&s->idle_timed_out, true);
        return true;
    }
    return false;
}

static int64_t sse_idle_left_ms(Stream *s) {
    if (!s || s->timeout_ms <= 0 || s->timeout_ms > INT64_MAX / 1000000LL) return -1;
    int64_t now = clack_time_monotonic_ns();
    int64_t last = atomic_load_explicit(&s->last_activity_ns, memory_order_relaxed);
    int64_t rem_ns = s->timeout_ms * 1000000LL - (now - last);
    if (rem_ns <= 0) return 0;
    return (rem_ns + 999999LL) / 1000000LL;
}

/* Bound both the input and its escaped JSON. Never publish a partial header block. */
#define SSE_HEADER_LIMIT (64 * 1024)
static ClackString response_headers_json(Transfer *t) {
    ClackString json = clack_json_stringify(t->headers);
    clack_json_free(t->headers);
    t->headers = NULL;
    if (t->stream && json.len > SSE_HEADER_LIMIT) clack_str_drop(&json);
    return json;
}

static size_t receive_header(char *ptr, size_t size, size_t count, void *arg) {
    Transfer *t = arg;
    size_t n = size * count;
    if (t->stream && n > 0) {
        int64_t now = clack_time_monotonic_ns();
        if (sse_idle_expired(t->stream, now)) return 0;
        atomic_store_explicit(&t->stream->last_activity_ns, now, memory_order_relaxed);
    }
    if (n >= 5 && !memcmp(ptr, "HTTP/", 5)) {
        /* Start fresh after proxy CONNECT or an interim 1xx response. */
        long status = 0;
        curl_easy_getinfo(t->easy, CURLINFO_RESPONSE_CODE, &status);
        t->response.status = status;
        if (status == 303 && t->follow_redirects && !t->is_head) {
            curl_easy_setopt(t->easy, CURLOPT_CUSTOMREQUEST, NULL);
            curl_easy_setopt(t->easy, CURLOPT_HTTPGET, 1L);
        }
        t->response.body.len = 0;   /* of a redirect that is followed */
        t->received = 0;
        if (t->stream) {
            pthread_mutex_lock(&t->stream->lock);
            t->stream->status = status;
            clack_str_drop(&t->stream->headers_json);
            pthread_mutex_unlock(&t->stream->lock);
        }
        clack_json_free(t->headers);
        t->headers = clack_json_object();
        t->header_bytes = 0;
        return n;
    }
    if (!t->headers) return n;
    if (t->stream) {
        if ((n == 2 && !memcmp(ptr, "\r\n", 2)) || (n == 1 && *ptr == '\n')) {
            /* The stream may never end. Make its headers available before the first event. */
            ClackString json = response_headers_json(t);
            pthread_mutex_lock(&t->stream->lock);
            t->stream->headers_json = json;
            pthread_mutex_unlock(&t->stream->lock);
            return n;
        }
        if (n > SSE_HEADER_LIMIT - t->header_bytes) {
            clack_json_free(t->headers);
            t->headers = NULL;
            return n;
        }
        t->header_bytes += n;
    }
    char *colon = memchr(ptr, ':', n);
    if (!colon || colon == ptr) return n;
    ClackString key = clack_str_to_lower((ClackString){ptr, (size_t)(colon - ptr), 0});
    char *start = colon + 1, *end = ptr + n;
    while (start < end && (*start == ' ' || *start == '\t')) ++start;
    while (end > start && strchr(" \t\r\n", end[-1])) --end;
    ClackString val = (ClackString){start, (size_t)(end - start), 0};
    /* HTTP allows opaque bytes, but both header maps promise UTF-8 JSON. */
    clack_str_fix_utf8(&key);
    clack_str_fix_utf8(&val);
    ClackJson *prev = clack_json_object_get(t->headers, key);
    if (prev && prev->kind == CLACK_JSON_STR) {
        ClackString joined = clack_str_clone(clack_json_text(prev));
        clack_str_push_cstr(&joined, ", ");
        clack_str_push_len(&joined, val.data, val.len);
        clack_json_object_set(t->headers, key, clack_json_str(joined));
        clack_str_drop(&joined);
    } else {
        clack_json_object_set(t->headers, key, clack_json_str(val));
    }
    clack_str_drop(&val);
    clack_str_drop(&key);
    return n;
}

#define SSE_BATCH 64
static void flush_events(Stream *s, EventSlot *batch, size_t *bn) {
    size_t count = *bn;
    if (!count) return;
    pthread_mutex_lock(&s->lock);
    if (count > SIZE_MAX - s->ring_len || s->ring_len + count > (SIZE_MAX / sizeof(EventSlot)) / 2) {
        pthread_mutex_unlock(&s->lock);
        clack_panic("SSE queue overflow", __FILE__, __LINE__);
    }
    size_t need = s->ring_len + count;
    if (need > s->ring_cap) {
        size_t ncap = s->ring_cap ? s->ring_cap * 2 : 64;
        while (ncap < need) ncap *= 2;
        EventSlot *nr = clack_alloc(ncap * sizeof(EventSlot));
        for (size_t i = 0; i < s->ring_len; ++i) nr[i] = s->ring[(s->ring_head + i) & (s->ring_cap - 1)];
        free(s->ring);
        s->ring = nr; s->ring_cap = ncap; s->ring_head = 0;
    }
    size_t mask = s->ring_cap - 1;
    for (size_t i = 0; i < count; ++i) s->ring[(s->ring_head + s->ring_len + i) & mask] = batch[i];
    s->ring_len += count;
    *bn = 0;
    pthread_cond_broadcast(&s->ready);
    pthread_mutex_unlock(&s->lock);
}

static void sse_line(Stream *s, const char *p, size_t len, EventSlot *batch, size_t *bn) {
    if (s->first_line && len >= 3 && (unsigned char)p[0] == 0xef &&
        (unsigned char)p[1] == 0xbb && (unsigned char)p[2] == 0xbf) { p += 3; len -= 3; }
    s->first_line = false;
    if (!len) {
        if (s->have_data) {
            ClackString ev = s->event.len ? s->event : LIT("message");
            if (s->event.len) { clack_str_fix_utf8(&ev); s->event = clack_str_new(); }
            ClackString data = s->data.len ? s->data : clack_str_new();
            if (s->data.len) { clack_str_fix_utf8(&data); s->data = clack_str_new(); }
            batch[(*bn)++] = (EventSlot){ev, data};
            if (*bn == SSE_BATCH) flush_events(s, batch, bn);
        }
        s->event.len = s->data.len = 0;
        s->have_data = false;
        return;
    }
    const char *colon = memchr(p, ':', len);
    size_t keylen = colon ? (size_t)(colon - p) : len;
    size_t pos = keylen + (colon != NULL);
    if (pos < len && p[pos] == ' ') ++pos;
    if (keylen == 5 && !memcmp(p, "event", 5)) {
        s->event.len = 0;
        clack_str_push_len(&s->event, p + pos, len - pos);
    } else if (keylen == 4 && !memcmp(p, "data", 4)) {
        if (s->have_data) clack_str_push_char(&s->data, '\n');
        clack_str_push_len(&s->data, p + pos, len - pos);
        s->have_data = true;
    }
}

/* A download is written beside its place and moved there when all of it arrived. */
static bool open_part(Transfer *t) {
    size_t n = strlen(t->save_to) + sizeof ".part.XXXXXX";
    t->part = clack_alloc(n);
    snprintf(t->part, n, "%s.part.XXXXXX", t->save_to);
#ifdef CLACK_OS_WINDOWS
    t->file = part_open(t->part);
#else
    int fd = mkstemp(t->part);
    if (fd >= 0) fcntl(fd, F_SETFD, FD_CLOEXEC);
    if (fd >= 0 && !(t->file = fdopen(fd, "wb"))) { close(fd); unlink(t->part); }
#endif
    if (!t->file) t->write_failed = true;
    return t->file != NULL;
}

static size_t receive_body(char *ptr, size_t size, size_t count, void *arg) {
    Transfer *t = arg;
    Stream *s = t->stream;
    size_t n = size * count;
    if (s && atomic_load(&s->cancel)) return 0;
    if (s && n > 0) {
        int64_t now = clack_time_monotonic_ns();
        if (sse_idle_expired(s, now)) return 0;
        atomic_store_explicit(&s->last_activity_ns, now, memory_order_relaxed);
    }
    if (!s && t->max_bytes >= 0 && (t->received > t->max_bytes || n > (size_t)(t->max_bytes - t->received))) {
        t->too_large = true;
        return 0;
    }
    t->received += (int64_t)n;
    if (t->save_to && t->response.status >= 200 && t->response.status < 300) {
        if (!t->file && !open_part(t)) return 0;
        if (fwrite(ptr, 1, n, t->file) != n) { t->write_failed = true; return 0; }
        return n;
    }
    if (!s || t->response.status >= 400) {
        clack_str_push_len(&t->response.body, ptr, n);
        return n;
    }
    EventSlot batch[SSE_BATCH];
    size_t bn = 0, i = 0;
    while (i < n) {
        if (s->after_cr) { s->after_cr = false; if (ptr[i] == '\n') { ++i; continue; } }
        size_t start = i;
        const char *nl = memchr(ptr + start, '\n', n - start);
        size_t limit = nl ? (size_t)(nl - (ptr + start)) : (n - start);
        const char *cr = memchr(ptr + start, '\r', limit);
        i = cr ? (size_t)(cr - ptr) : nl ? (size_t)(nl - ptr) : n;
        if (i < n) {
            size_t seg = i - start;
            if (!s->line.len) sse_line(s, ptr + start, seg, batch, &bn);
            else {
                if (seg) clack_str_push_len(&s->line, ptr + start, seg);
                sse_line(s, s->line.data, s->line.len, batch, &bn);
                s->line.len = 0;
            }
            s->after_cr = (ptr[i] == '\r');
            ++i;
        } else clack_str_push_len(&s->line, ptr + start, n - start);
    }
    flush_events(s, batch, &bn);
    return n;
}

static int check_cancel(void *arg, curl_off_t dl, curl_off_t got, curl_off_t ul, curl_off_t sent) {
    (void)dl; (void)got; (void)ul;
    Stream *s = arg;
    if (atomic_load(&s->cancel)) return 1;
    int64_t now = clack_time_monotonic_ns();
    if (sse_idle_expired(s, now)) return 1;
    if (sent > s->last_ul) {
        s->last_ul = (int64_t)sent;
        atomic_store_explicit(&s->last_activity_ns, now, memory_order_relaxed);
    }
    return 0;
}

static bool valid_method(ClackString m) {
    return clack_str_eq(m, LIT("GET")) || clack_str_eq(m, LIT("POST")) ||
           clack_str_eq(m, LIT("PUT")) || clack_str_eq(m, LIT("PATCH")) ||
           clack_str_eq(m, LIT("DELETE")) || clack_str_eq(m, LIT("HEAD"));
}

typedef struct {
    int64_t timeout_ms, connect_timeout_ms, redirects, max_bytes;
    bool https_only, no_proxy;
    ClackJson *json; /* holds the texts below */
    const char *user_agent, *bearer, *basic_user, *basic_password, *save_to;
    ClackJson *query, *form, *resolve;
} Options;

static const char *option_text(ClackJson *v) {
    ClackString s = clack_json_text(v);
    return s.len && !memchr(s.data, 0, s.len) ? s.data : NULL;
}

/* Unknown names and values of the wrong kind are errors: an option that is silently ignored may be a safety one. */
static bool parse_options(ClackString input, Options *o) {
    o->json = clack_json_parse(input.len ? input : LIT("{}"), NULL);
    if (!o->json || o->json->kind != CLACK_JSON_OBJECT) return false;
    for (size_t i = 0; i < o->json->len; ++i) {
        ClackString k = clack_json_key(o->json, i);
        ClackJson *v = clack_json_at(o->json, i);
        int64_t *number = NULL;
        bool *flag = NULL;
        const char **text = NULL;
        if (clack_str_eq(k, LIT("timeout_ms"))) number = &o->timeout_ms;
        else if (clack_str_eq(k, LIT("connect_timeout_ms"))) number = &o->connect_timeout_ms;
        else if (clack_str_eq(k, LIT("redirects"))) number = &o->redirects;
        else if (clack_str_eq(k, LIT("max_bytes"))) number = &o->max_bytes;
        else if (clack_str_eq(k, LIT("https_only"))) flag = &o->https_only;
        else if (clack_str_eq(k, LIT("no_proxy"))) flag = &o->no_proxy;
        else if (clack_str_eq(k, LIT("user_agent"))) text = &o->user_agent;
        else if (clack_str_eq(k, LIT("bearer"))) text = &o->bearer;
        else if (clack_str_eq(k, LIT("basic_user"))) text = &o->basic_user;
        else if (clack_str_eq(k, LIT("basic_password"))) text = &o->basic_password;
        else if (clack_str_eq(k, LIT("save_to"))) text = &o->save_to;
        else if (clack_str_eq(k, LIT("query")) && v->kind == CLACK_JSON_OBJECT) { o->query = v; continue; }
        else if (clack_str_eq(k, LIT("form")) && v->kind == CLACK_JSON_OBJECT) { o->form = v; continue; }
        else if (clack_str_eq(k, LIT("resolve")) && v->kind == CLACK_JSON_ARRAY) { o->resolve = v; continue; }
        else return false;
        if (number) {
            if (v->kind != CLACK_JSON_INT || v->u.i < 0 || v->u.i > INT_MAX) return false;
            *number = v->u.i;
        } else if (flag) {
            if (v->kind != CLACK_JSON_BOOL) return false;
            *flag = v->u.b;
        } else if (!(*text = option_text(v)) && !(text == &o->basic_password && v->kind == CLACK_JSON_STR)) return false;
        else if (!*text) *text = "";
    }
    return true;
}

/* `a=1&b=x%20y` from an object of texts, numbers and booleans. */
static bool encode_fields(CURL *easy, ClackJson *object, ClackString *out, const char *first) {
    for (size_t i = 0; i < object->len; ++i) {
        ClackString key = clack_json_key(object, i);
        ClackJson *of = clack_json_at(object, i);
        ClackString value;
        if (of->kind == CLACK_JSON_STR) value = clack_str_clone(clack_json_text(of));
        else if (of->kind == CLACK_JSON_INT || of->kind == CLACK_JSON_BOOL) value = clack_json_stringify(of);
        else return false;
        if (key.len > INT_MAX || value.len > INT_MAX) { clack_str_drop(&value); return false; }
        char *k = curl_easy_escape(easy, key.data, (int)key.len);
        char *v = curl_easy_escape(easy, value.len ? value.data : "", (int)value.len);
        clack_str_drop(&value);
        if (k && v) {
            clack_str_push_cstr(out, i ? "&" : first);
            clack_str_push_cstr(out, k);
            clack_str_push_cstr(out, "=");
            clack_str_push_cstr(out, v);
        }
        bool ok = k && v;
        curl_free(k);
        curl_free(v);
        if (!ok) return false;
    }
    return true;
}

static const char *error_kind(CURLcode res) {
    switch (res) {
    case CURLE_OK: return "";
    case CURLE_OPERATION_TIMEDOUT: return "timeout";
    case CURLE_COULDNT_CONNECT: case CURLE_COULDNT_RESOLVE_HOST: case CURLE_COULDNT_RESOLVE_PROXY: return "connect";
    case CURLE_SSL_CONNECT_ERROR: case CURLE_PEER_FAILED_VERIFICATION: case CURLE_SSL_CERTPROBLEM:
    case CURLE_SSL_CIPHER: case CURLE_SSL_CACERT_BADFILE: case CURLE_USE_SSL_FAILED: return "tls";
    case CURLE_TOO_MANY_REDIRECTS: return "redirect";
    case CURLE_UNSUPPORTED_PROTOCOL: return "protocol";
    default: return "other";
    }
}

/* In a task, or under task::timeout, the transfer is watched so that it can be given up at once. */
static CURLcode transfer(CURL *easy, Stream *stream, bool *stopped,
#ifndef CLACK_OS_WINDOWS
                         CURLM **pooled_multi
#else
                         void **pooled_multi
#endif
) {
#ifdef CLACK_OS_WINDOWS
    (void)stream; (void)pooled_multi;
    CURLcode done = curl_easy_perform(easy);
    *stopped = easy->stopped;
    return done;
#elif LIBCURL_VERSION_NUM >= 0x074200
    bool stoppable = clack_stoppable();
    bool watch_idle = stream && stream->timeout_ms > 0;
    if (stoppable || watch_idle) {
        CURLM *multi = (pooled_multi && *pooled_multi) ? *pooled_multi : curl_multi_init();
        bool own_multi = !pooled_multi;
        if (pooled_multi && !*pooled_multi) *pooled_multi = multi;
        if (!multi || curl_multi_add_handle(multi, easy) != CURLM_OK) {
            if (multi && own_multi) curl_multi_cleanup(multi);
            return CURLE_FAILED_INIT;
        }
        CURLcode result = CURLE_FAILED_INIT;
        int running = 1;
        while (running) {
            if (stoppable && clack_stopped()) { *stopped = true; break; }
            if (stream && atomic_load(&stream->cancel)) { result = CURLE_ABORTED_BY_CALLBACK; break; }
            if (watch_idle && sse_idle_expired(stream, clack_time_monotonic_ns())) { result = CURLE_OPERATION_TIMEDOUT; break; }
            if (curl_multi_perform(multi, &running) != CURLM_OK) break;
            if (!running) break;
            if (stoppable && clack_stop_ops->giving_up()) { *stopped = true; break; }
            if (stream && atomic_load(&stream->cancel)) { result = CURLE_ABORTED_BY_CALLBACK; break; }
            if (watch_idle && sse_idle_expired(stream, clack_time_monotonic_ns())) { result = CURLE_OPERATION_TIMEDOUT; break; }
            int64_t wait_ms = watch_idle ? 100 : 1000;
            if (stoppable) {
                int64_t left = clack_stop_ops->left_ms();
                if (left >= 0 && left < wait_ms) wait_ms = left;
            }
            if (watch_idle) {
                int64_t left = sse_idle_left_ms(stream);
                if (left >= 0 && left < wait_ms) wait_ms = left;
            }
            struct curl_waitfd wake = {stoppable ? clack_stop_ops->wake_fd() : -1, CURL_WAIT_POLLIN, 0};
            if (curl_multi_poll(multi, &wake, wake.fd >= 0 ? 1 : 0, (int)wait_ms, NULL) != CURLM_OK) break;
        }
        int pending;
        CURLMsg *message;
        while ((message = curl_multi_info_read(multi, &pending)))
            if (message->msg == CURLMSG_DONE) result = message->data.result;
        curl_multi_remove_handle(multi, easy);
        if (own_multi) curl_multi_cleanup(multi);
        return *stopped ? CURLE_ABORTED_BY_CALLBACK : result;
    }
    return curl_easy_perform(easy);
#else
    (void)stream; (void)pooled_multi;
    return curl_easy_perform(easy);
#endif
}

/* A program that is started meanwhile does not get the connection. */
static int own_socket(void *of, curl_socket_t s, curlsocktype what) {
    (void)of; (void)s; (void)what;
#ifndef CLACK_OS_WINDOWS
    fcntl((int)s, F_SETFD, FD_CLOEXEC);
#endif
    return CURL_SOCKOPT_OK;
}
typedef struct {
    struct curl_slist *list;
    bool has_ct;
    const char *error;
} Headers;

static Headers prepare(ClackString method, ClackString url) {
    pthread_once(&curl_once, init_curl);
    bool plain = url.len > 0;
    for (size_t i = 0; i < url.len; ++i) plain &= (unsigned char)url.data[i] > 32 && url.data[i] != 127;
    if (!valid_method(method) || !plain) return (Headers){.error = "invalid HTTP method or URL"};
    return (Headers){0};
}

/* libcurl's certificate chain and host name verification stay on. TLS is 1.2 or newer. Redirects are followed only
 * when asked for, and only to HTTP and HTTPS; nothing else is allowed for caller-supplied URLs. */
static ClackHttpResponse perform(ClackString method, ClackString url, Headers headers,
                                 ClackString body, const Options *o, Stream *stream) {
    Transfer t = {.stream = stream, .max_bytes = o->max_bytes, .follow_redirects = o->redirects > 0, .is_head = clack_str_eq(method, LIT("HEAD"))};
    t.response.body = clack_str_new();
    t.save_to = (char *)o->save_to;
    struct curl_slist *list = headers.list, *resolve = NULL;
    ClackString full = clack_str_clone(url), fields = clack_str_new();
    const char *error = NULL, *kind = "invalid";
    bool stopped = false;
    bool allow_pool = (o->resolve == NULL);
    bool need_multi = false;
#if !defined(CLACK_OS_WINDOWS) && LIBCURL_VERSION_NUM >= 0x074200
    need_multi = clack_stoppable() || (stream && stream->timeout_ms > 0);
#endif
#ifndef CLACK_OS_WINDOWS
    CURLSH *share = NULL;
    CURLM *multi = NULL;
#else
    void *share = NULL, *multi = NULL;
#endif
    CURLcode res = curl_init_result;
    if (res != CURLE_OK) goto done;
    if (headers.error) { error = headers.error; goto done; }
    t.easy = http_pool_acquire(allow_pool, need_multi, &multi, &share);
    if (!t.easy) { res = CURLE_FAILED_INIT; goto done; }
#define SETOPT(key, value) do { \
    res = curl_easy_setopt(t.easy, CURLOPT_##key, value); \
    if (res != CURLE_OK) goto done; \
} while (0)
#ifndef CLACK_OS_WINDOWS
    if (share) SETOPT(SHARE, share);
#endif
    SETOPT(NOSIGNAL, 1L);
    SETOPT(SOCKOPTFUNCTION, own_socket);
#if LIBCURL_VERSION_NUM >= 0x075500
    SETOPT(PROTOCOLS_STR, o->https_only ? "https" : "http,https");
    SETOPT(REDIR_PROTOCOLS_STR, o->https_only ? "https" : "http,https");
#else
    SETOPT(PROTOCOLS, (long)(o->https_only ? CURLPROTO_HTTPS : CURLPROTO_HTTP | CURLPROTO_HTTPS));
    SETOPT(REDIR_PROTOCOLS, (long)(o->https_only ? CURLPROTO_HTTPS : CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
    SETOPT(SSLVERSION, (long)CURL_SSLVERSION_TLSv1_2);
    if (o->query) {
        char *hash = memchr(full.data, '#', full.len);
        ClackString frag = clack_str_new();
        if (hash) {
            frag = clack_str_from_len(hash, full.len - (size_t)(hash - full.data));
            ClackString base = clack_str_from_len(full.data, (size_t)(hash - full.data));
            clack_str_drop(&full);
            full = base;
        }
        bool ok = encode_fields(t.easy, o->query, &full, memchr(full.data, '?', full.len) ? "&" : "?");
        if (ok && frag.len) clack_str_push_str(&full, frag);
        clack_str_drop(&frag);
        if (!ok) {
            error = "invalid HTTP query: expected texts, numbers or booleans";
            goto done;
        }
    }
    if (o->form) {
        if (body.len || !encode_fields(t.easy, o->form, &fields, "")) {
            error = "invalid HTTP form: expected texts, numbers or booleans, and no body beside it";
            goto done;
        }
        body = fields;
    } else if (!headers.has_ct && (body.len || clack_str_eq(method, LIT("POST")) || clack_str_eq(method, LIT("PUT")) || clack_str_eq(method, LIT("PATCH")))) {
        if (!add_header(&list, "Content-Type:")) { res = CURLE_OUT_OF_MEMORY; goto done; }
    }
    SETOPT(URL, full.data);
    SETOPT(HTTPHEADER, list);
    SETOPT(HEADERFUNCTION, receive_header);
    SETOPT(HEADERDATA, &t);
    SETOPT(WRITEFUNCTION, receive_body);
    SETOPT(WRITEDATA, &t);
    if (stream) {
        atomic_store_explicit(&stream->last_activity_ns, clack_time_monotonic_ns(), memory_order_relaxed);
        atomic_store(&stream->idle_timed_out, false);
        int64_t ct = o->connect_timeout_ms > 0 ? o->connect_timeout_ms : o->timeout_ms;
        if (ct > 0) SETOPT(CONNECTTIMEOUT_MS, (long)ct);
    } else {
        if (o->timeout_ms > 0) SETOPT(TIMEOUT_MS, (long)o->timeout_ms);
        if (o->connect_timeout_ms > 0) SETOPT(CONNECTTIMEOUT_MS, (long)o->connect_timeout_ms);
    }
    if (o->redirects > 0) {
        SETOPT(FOLLOWLOCATION, 1L);
        SETOPT(MAXREDIRS, (long)o->redirects);
    }
    if (o->user_agent) {
        if (!header_valid(LIT("User-Agent"), (ClackString){(char *)o->user_agent, strlen(o->user_agent), 0})) {
            error = "invalid HTTP options: user_agent";
            goto done;
        }
        SETOPT(USERAGENT, o->user_agent);
    }
    if (o->bearer) {
        if (!header_valid(LIT("Authorization"), (ClackString){(char *)o->bearer, strlen(o->bearer), 0}) || o->basic_user) {
            error = "invalid HTTP options: bearer";
            goto done;
        }
        SETOPT(XOAUTH2_BEARER, o->bearer);
        SETOPT(HTTPAUTH, (long)CURLAUTH_BEARER);
    }
    if (o->basic_user) {
        SETOPT(USERNAME, o->basic_user);
        SETOPT(PASSWORD, o->basic_password ? o->basic_password : "");
        SETOPT(HTTPAUTH, (long)CURLAUTH_BASIC);
    }
    if (o->no_proxy) SETOPT(PROXY, "");
    if (o->resolve) {
        for (size_t i = 0; i < o->resolve->len; ++i) {
            const char *entry = option_text(clack_json_at(o->resolve, i));
            if (!entry || !add_header(&resolve, entry)) { error = "invalid HTTP options: resolve"; goto done; }
        }
        SETOPT(RESOLVE, resolve);
    }
    if (clack_str_eq(method, LIT("HEAD"))) {
        SETOPT(NOBODY, 1L);
    } else if (body.len || clack_str_eq(method, LIT("POST")) || clack_str_eq(method, LIT("PUT")) || clack_str_eq(method, LIT("PATCH"))) {
        SETOPT(POSTFIELDSIZE_LARGE, (curl_off_t)body.len);
        SETOPT(POSTFIELDS, body.len ? body.data : "");
    }
    /* Only where curl would not use this method by itself: it would keep it across every redirect. */
    if (!clack_str_eq(method, LIT("GET")) && !clack_str_eq(method, LIT("HEAD")) && !clack_str_eq(method, LIT("POST"))) {
        ClackCStr method_c;
        if (!clack_cstr_open(&method_c, method)) { error = "invalid HTTP method"; goto done; }
        CURLcode mc = curl_easy_setopt(t.easy, CURLOPT_CUSTOMREQUEST, method_c.p);
        clack_cstr_close(&method_c);
        if (mc != CURLE_OK) { error = "could not configure HTTP request"; goto done; }
    }
    else if (clack_str_eq(method, LIT("GET")) && body.len) SETOPT(CUSTOMREQUEST, "GET");
    if (stream) {
        SETOPT(XFERINFOFUNCTION, check_cancel);
        SETOPT(XFERINFODATA, stream);
        SETOPT(NOPROGRESS, 0L);
    }
#undef SETOPT
    res = transfer(t.easy, stream, &stopped, allow_pool ? &multi : NULL);
    if (stream && atomic_load(&stream->idle_timed_out) && (res == CURLE_ABORTED_BY_CALLBACK || res == CURLE_WRITE_ERROR)) res = CURLE_OPERATION_TIMEDOUT;
    long status = 0;
    curl_easy_getinfo(t.easy, CURLINFO_RESPONSE_CODE, &status);
    t.response.status = status;
    /* An empty download has no first chunk to open the file. */
    if (res == CURLE_OK && t.save_to && status >= 200 && status < 300 && !t.file && !t.write_failed) open_part(&t);
done:
    if (t.file) {
        if (fclose(t.file)) t.write_failed = true;
        if (res != CURLE_OK || t.write_failed || part_keep(t.part, t.save_to)) {
            if (res == CURLE_OK) t.write_failed = true;
            part_remove(t.part);
        }
    }
    free(t.part);
    bool reusable = allow_pool && !error && res == CURLE_OK && !stopped && !t.too_large && !t.write_failed;
    http_pool_release(t.easy, multi, share, reusable, need_multi);
    curl_slist_free_all(list);
    curl_slist_free_all(resolve);
    clack_str_drop(&full);
    clack_str_drop(&fields);
    t.response.ok = !error && res == CURLE_OK && !t.write_failed;
    if (!error) {
        kind = error_kind(res);
        if (stopped) kind = "cancelled", error = "stopped before the response arrived";
        else if (t.too_large) kind = "too_large", error = "response is larger than max_bytes";
        else if (t.write_failed) kind = "other", error = "cannot write the download";
        else if (res != CURLE_OK) error = curl_easy_strerror(res);
        else if (t.response.status >= 400) kind = "status";
    }
    t.response.error = clack_str_from_cstr(error);
    t.response.error_kind = clack_str_from_cstr(kind);
    if (stream) clack_json_free(t.headers);  /* an incomplete header block */
    else t.response.headers_json = t.headers ? response_headers_json(&t) : clack_str_from_cstr("{}");
    return t.response;
}

/* Only callers that supply headers need the JSON parser. perform frees even a partially built list. */
static ClackHttpResponse with_headers(ClackString method, ClackString url, ClackString headers,
                                      ClackString body, const Options *o, bool json, Stream *stream) {
    Headers h = prepare(method, url);
    if (curl_init_result == CURLE_OK && !h.error && !request_headers(headers, &h.list, json, stream != NULL, &h.has_ct))
        h.error = "invalid HTTP headers: expected a JSON object of string fields";
    return perform(method, url, h, body, o, stream);
}

static ClackHttpResponse simple(ClackString method, ClackString url, ClackString headers,
                                ClackString body, int64_t timeout_ms, bool json, Stream *stream) {
    Options o = {.timeout_ms = timeout_ms > INT_MAX ? INT_MAX : timeout_ms, .max_bytes = -1};
    return with_headers(method, url, headers, body, &o, json, stream);
}

ClackHttpResponse clack_http_send(ClackString method, ClackString url, ClackString headers_json,
                                  ClackString body, ClackString options_json) {
    Options o = {.timeout_ms = 30000, .max_bytes = -1};
    ClackHttpResponse r;
    if (parse_options(options_json, &o)) r = with_headers(method, url, headers_json, body, &o, false, NULL);
    else r = (ClackHttpResponse){0, clack_str_new(), clack_str_from_cstr("{}"),
                                 clack_str_from_cstr("invalid HTTP options"), false, clack_str_from_cstr("invalid")};
    clack_json_free(o.json);
    return r;
}

ClackHttpResponse clack_http_request(ClackString method, ClackString url, ClackString headers_json,
                                     ClackString body, int64_t timeout_ms) {
    return simple(method, url, headers_json, body, timeout_ms, false, NULL);
}

ClackHttpResponse clack_http_get(ClackString url) {
    Options o = {.timeout_ms = 30000, .max_bytes = -1};
    return perform(LIT("GET"), url, prepare(LIT("GET"), url), LIT(""), &o, NULL);
}

ClackHttpResponse clack_http_post_json(ClackString url, ClackString headers_json, ClackString body) {
    return simple(LIT("POST"), url, headers_json, body, 60000, true, NULL);
}

static void *stream_worker(void *arg) {
    Stream *s = arg;
    ClackHttpResponse r = simple(s->method, s->url, s->headers, s->body, s->timeout_ms, false, s);
    clack_str_drop(&s->method);
    clack_str_drop(&s->url);
    clack_str_drop(&s->headers);
    clack_str_drop(&s->body);
    clack_str_drop(&s->line);
    clack_str_drop(&s->event);
    clack_str_drop(&s->data);
    clack_str_drop(&r.error_kind);
    if (r.status >= 400 && r.body.len) {
        clack_str_drop(&r.error);
        r.error = r.body;
    } else clack_str_drop(&r.body);
    pthread_mutex_lock(&s->lock);
    s->status = r.status;
    s->error = r.error;
    s->done = true;
    pthread_cond_broadcast(&s->ready);
    pthread_mutex_unlock(&s->lock);
    return NULL;
}

/* Lock order: registry then stream. Removing the slot prevents new readers;
 * close waits for any blocked next() callers before destroying the stream. */
static pthread_mutex_t stream_table = PTHREAD_MUTEX_INITIALIZER;
static Stream *streams;
static int64_t last_handle;

static Stream **stream_slot(int64_t handle) {
    Stream **slot = &streams;
    while (*slot && (*slot)->handle != handle) slot = &(*slot)->next;
    return slot;
}

static Stream *stream_lock(int64_t handle, bool remove) {
    pthread_mutex_lock(&stream_table);
    Stream **slot = stream_slot(handle);
    Stream *s = *slot;
    if (s) {
        if (remove) *slot = s->next;
        pthread_mutex_lock(&s->lock);
    }
    pthread_mutex_unlock(&stream_table);
    return s;
}

int64_t clack_http_sse_open(ClackString method, ClackString url, ClackString headers_json,
                            ClackString body, int64_t timeout_ms) {
    Stream *s = clack_calloc(1, sizeof *s);
    if (pthread_mutex_init(&s->lock, NULL)) { free(s); return -1; }
    if (pthread_cond_init(&s->ready, NULL)) {
        pthread_mutex_destroy(&s->lock);
        free(s);
        return -1;
    }
    atomic_init(&s->cancel, false);
    atomic_init(&s->idle_timed_out, false);
    atomic_init(&s->last_activity_ns, clack_time_monotonic_ns());
    s->method = clack_str_clone(method);
    s->url = clack_str_clone(url);
    s->headers = clack_str_clone(headers_json);
    s->body = clack_str_clone(body);
    s->timeout_ms = timeout_ms > INT_MAX ? INT_MAX : timeout_ms;
    s->first_line = true;
    if (pthread_create(&s->worker, NULL, stream_worker, s)) {
        clack_str_drop(&s->method);
        clack_str_drop(&s->url);
        clack_str_drop(&s->headers);
        clack_str_drop(&s->body);
        pthread_cond_destroy(&s->ready);
        pthread_mutex_destroy(&s->lock);
        free(s);
        return -1;
    }
    pthread_mutex_lock(&stream_table);
    do { last_handle = last_handle == INT64_MAX ? 1 : last_handle + 1; }
    while (*stream_slot(last_handle));
    int64_t id = last_handle;
    s->handle = id;
    s->next = streams;
    streams = s;
    pthread_mutex_unlock(&stream_table);
    return id;
}

static bool sse_pop_event(int64_t handle, ClackString *out_event, ClackString *out_data) {
    if (out_event) *out_event = (ClackString){0};
    if (out_data) *out_data = (ClackString){0};
    Stream *s = stream_lock(handle, false);
    if (!s) return false;
    ++s->readers;
    bool stoppable = clack_stoppable();
    if (stoppable) {
        pthread_mutex_unlock(&s->lock);
        clack_stop_ops->watch(&s->lock, &s->ready);
        pthread_mutex_lock(&s->lock);
    }
    bool received = false;
    for (;;) {
        if (atomic_load(&s->cancel)) break;
        if (s->ring_len) {
            int may = !stoppable ? 1 : clack_stopped() ? 0 : clack_stop_ops->claim();
            if (may != 2) { received = may == 1; break; }
            pthread_mutex_unlock(&s->lock);
            clack_stop_ops->turn();
            pthread_mutex_lock(&s->lock);
        } else if (s->done) break;
        else if (!stoppable) pthread_cond_wait(&s->ready, &s->lock);
        else if (!clack_stop_ops->cond_wait(&s->ready, &s->lock, 0)) break;
    }
    EventSlot slot = {{0}, {0}};
    if (received) {
        slot = s->ring[s->ring_head];
        s->ring_head = (s->ring_head + 1) & (s->ring_cap - 1);
        s->ring_len--;
    }
    if (stoppable) {  /* this reader still counts, so the stream stays */
        pthread_mutex_unlock(&s->lock);
        clack_stop_ops->unwatch();
        pthread_mutex_lock(&s->lock);
    }
    if (!--s->readers && atomic_load(&s->cancel)) pthread_cond_broadcast(&s->ready);
    pthread_mutex_unlock(&s->lock);
    if (!received) return false;
    if (out_event) *out_event = slot.event;
    else clack_str_drop(&slot.event);
    if (out_data) *out_data = slot.data;
    else clack_str_drop(&slot.data);
    return true;
}

bool clack_http_sse_next_event(int64_t handle, ClackString *out_event, ClackString *out_data) {
    if (!out_event || !out_data) return false;
    return sse_pop_event(handle, out_event, out_data);
}

bool clack_http_sse_next_data(int64_t handle, ClackString *out_data) {
    if (!out_data) return false;
    return sse_pop_event(handle, NULL, out_data);
}

bool clack_http_sse_next(int64_t handle, ClackString *out) {
    if (!out) return false;
    *out = (ClackString){0};
    ClackString ev = {0}, data = {0};
    if (!sse_pop_event(handle, &ev, &data)) return false;
    ClackJson *event = clack_json_object();
    clack_json_object_set(event, LIT("event"), clack_json_str(ev));
    clack_json_object_set(event, LIT("data"), clack_json_str(data));
    *out = clack_json_stringify(event);
    clack_json_free(event);
    clack_str_drop(&ev);
    clack_str_drop(&data);
    return true;
}

int64_t clack_http_sse_status(int64_t handle) {
    Stream *s = stream_lock(handle, false);
    if (!s) return -1;
    int64_t status = s->status;
    pthread_mutex_unlock(&s->lock);
    return status;
}

ClackString clack_http_sse_headers(int64_t handle) {
    Stream *s = stream_lock(handle, false);
    if (!s) return clack_str_from_cstr("{}");
    ClackString headers = s->headers_json.len ? clack_str_clone(s->headers_json) : clack_str_from_cstr("{}");
    pthread_mutex_unlock(&s->lock);
    return headers;
}

ClackString clack_http_sse_error(int64_t handle) {
    Stream *s = stream_lock(handle, false);
    if (!s) return clack_str_from_cstr("invalid SSE handle");
    ClackString error = clack_str_clone(s->error);
    pthread_mutex_unlock(&s->lock);
    return error;
}

void clack_http_sse_close(int64_t handle) {
    Stream *s = stream_lock(handle, true);
    if (!s) return;
    atomic_store(&s->cancel, true);
    pthread_cond_broadcast(&s->ready);
    while (s->readers) pthread_cond_wait(&s->ready, &s->lock);
    pthread_mutex_unlock(&s->lock);
    pthread_join(s->worker, NULL);
    for (size_t i = 0; i < s->ring_len; ++i) {
        EventSlot *slot = &s->ring[(s->ring_head + i) & (s->ring_cap - 1)];
        clack_str_drop(&slot->event);
        clack_str_drop(&slot->data);
    }
    free(s->ring);
    clack_str_drop(&s->error);
    clack_str_drop(&s->headers_json);
    pthread_cond_destroy(&s->ready);
    pthread_mutex_destroy(&s->lock);
    free(s);
}
