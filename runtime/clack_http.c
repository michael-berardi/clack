/* Clack HTTP, TLS and streaming server-sent events. Apache-2.0 */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "clack_rt.h"

#define LIT(s) ((ClackString){(s), sizeof(s) - 1, 0})

#ifndef CLACK_OS_WINDOWS
#include <curl/curl.h>
#include <pthread.h>
#include <stdatomic.h>

static pthread_once_t curl_once = PTHREAD_ONCE_INIT;
static CURLcode curl_init_result;

static void init_curl(void) {
    curl_init_result = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (curl_init_result == CURLE_OK) atexit(curl_global_cleanup);
}

typedef struct Event {
    struct Event *next;
    ClackString json;
} Event;

typedef struct Stream {
    struct Stream *next;
    int64_t handle;
    pthread_t worker;
    pthread_mutex_t lock;
    pthread_cond_t ready;
    Event *head, *tail;
    size_t readers;
    atomic_bool cancel;
    bool done;
    int64_t status;
    ClackString error;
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
    Stream *stream;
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

static bool request_headers(ClackString input, struct curl_slist **list, bool json, bool sse) {
    ClackJson *obj = clack_json_parse(input.len ? input : LIT("{}"), NULL);
    bool ok = obj && obj->kind == CLACK_JSON_OBJECT;
    for (size_t i = 0; ok && i < obj->u.obj.len; ++i) {
        ClackJsonPair *pair = &obj->u.obj.pairs[i];
        if (pair->val->kind != CLACK_JSON_STR || !header_valid(pair->key, pair->val->u.s)) {
            ok = false;
            break;
        }
        ClackString name = clack_str_to_lower(pair->key);
        if (clack_str_eq(name, LIT("content-type"))) json = false;
        if (clack_str_eq(name, LIT("accept"))) sse = false;
        clack_str_drop(&name);
        /* curl's semicolon syntax sends an explicitly empty field. */
        ClackString line = clack_str_clone(pair->key);
        clack_str_push_cstr(&line, pair->val->u.s.len ? ": " : ";");
        clack_str_push_str(&line, pair->val->u.s);
        ok = add_header(list, line.data);
        clack_str_drop(&line);
    }
    clack_json_free(obj);
    return ok && (!json || add_header(list, "Content-Type: application/json")) &&
                 (!sse || add_header(list, "Accept: text/event-stream"));
}

static size_t receive_header(char *ptr, size_t size, size_t count, void *arg) {
    Transfer *t = arg;
    size_t n = size * count;
    if (n >= 5 && !memcmp(ptr, "HTTP/", 5)) {
        /* Start fresh after proxy CONNECT or an interim 1xx response. */
        long status = 0;
        curl_easy_getinfo(t->easy, CURLINFO_RESPONSE_CODE, &status);
        t->response.status = status;
        if (t->stream) {
            pthread_mutex_lock(&t->stream->lock);
            t->stream->status = status;
            pthread_mutex_unlock(&t->stream->lock);
        } else {
            clack_json_free(t->headers);
            t->headers = clack_json_object();
        }
        return n;
    }
    if (t->stream || !t->headers) return n;
    char *colon = memchr(ptr, ':', n);
    if (!colon || colon == ptr) return n;
    ClackString key = clack_str_to_lower((ClackString){ptr, (size_t)(colon - ptr), 0});
    char *start = colon + 1, *end = ptr + n;
    while (start < end && (*start == ' ' || *start == '\t')) ++start;
    while (end > start && strchr(" \t\r\n", end[-1])) --end;
    clack_json_object_set(t->headers, key, clack_json_str((ClackString){start, (size_t)(end - start), 0}));
    clack_str_drop(&key);
    return n;
}

static void enqueue_event(Stream *s) {
    ClackJson *event = clack_json_object();
    clack_json_object_set(event, LIT("event"), clack_json_str(s->event.len ? s->event : LIT("message")));
    clack_json_object_set(event, LIT("data"), clack_json_str(s->data));
    Event *node = clack_alloc(sizeof *node);
    *node = (Event){NULL, clack_json_stringify(event)};
    clack_json_free(event);
    pthread_mutex_lock(&s->lock);
    if (s->tail) s->tail->next = node;
    else s->head = node;
    s->tail = node;
    pthread_cond_signal(&s->ready);
    pthread_mutex_unlock(&s->lock);
}

static void sse_line(Stream *s) {
    ClackString line = s->line;
    if (s->first_line && clack_str_starts_with(line, LIT("\xef\xbb\xbf"))) {
        line.data += 3;
        line.len -= 3;
    }
    s->first_line = false;
    if (!line.len) {
        if (s->have_data) enqueue_event(s);
        s->event.len = s->data.len = 0;
        s->have_data = false;
        return;
    }
    char *colon = memchr(line.data, ':', line.len);
    size_t keylen = colon ? (size_t)(colon - line.data) : line.len;
    size_t pos = keylen + (colon != NULL);
    if (pos < line.len && line.data[pos] == ' ') ++pos;
    if (keylen == 5 && !memcmp(line.data, "event", 5)) {
        s->event.len = 0;
        clack_str_push_len(&s->event, line.data + pos, line.len - pos);
    } else if (keylen == 4 && !memcmp(line.data, "data", 4)) {
        if (s->have_data) clack_str_push_char(&s->data, '\n');
        clack_str_push_len(&s->data, line.data + pos, line.len - pos);
        s->have_data = true;
    }
}

static size_t receive_body(char *ptr, size_t size, size_t count, void *arg) {
    Transfer *t = arg;
    Stream *s = t->stream;
    size_t n = size * count;
    if (s && atomic_load(&s->cancel)) return 0;
    if (!s || t->response.status >= 400) {
        clack_str_push_len(&t->response.body, ptr, n);
        return n;
    }
    /* Parse across arbitrary callback boundaries, including split CRLF. */
    for (size_t i = 0; i < n; ++i) {
        char c = ptr[i];
        if (c == '\r' || c == '\n') {
            if (!(s->after_cr && c == '\n')) sse_line(s);
            s->line.len = 0;
        } else clack_str_push_char(&s->line, c);
        s->after_cr = c == '\r';
    }
    return n;
}

static int check_cancel(void *arg, curl_off_t dl, curl_off_t got, curl_off_t ul, curl_off_t sent) {
    (void)dl; (void)got; (void)ul; (void)sent;
    return atomic_load(&((Stream *)arg)->cancel);
}

static bool valid_method(ClackString m) {
    return clack_str_eq(m, LIT("GET")) || clack_str_eq(m, LIT("POST")) ||
           clack_str_eq(m, LIT("PUT")) || clack_str_eq(m, LIT("PATCH")) ||
           clack_str_eq(m, LIT("DELETE")) || clack_str_eq(m, LIT("HEAD"));
}

/* Use libcurl's certificate chain and hostname verification defaults. Do
 * not follow redirects or allow non-HTTP protocols for caller-supplied URLs. */
static ClackHttpResponse perform(ClackString method, ClackString url, ClackString headers,
                                 ClackString body, int64_t timeout_ms, bool json, Stream *stream) {
    Transfer t = {.stream = stream};
    t.response.body = clack_str_new();
    struct curl_slist *list = NULL;
    const char *error = NULL;
    pthread_once(&curl_once, init_curl);
    CURLcode res = curl_init_result;
    if (res != CURLE_OK) goto done;
    if (!valid_method(method) || !url.len || memchr(url.data, 0, url.len)) {
        error = "invalid HTTP method or URL";
        goto done;
    }
    if (!request_headers(headers, &list, json, stream != NULL)) {
        error = "invalid HTTP headers: expected a JSON object of string fields";
        goto done;
    }
    t.easy = curl_easy_init();
    if (!t.easy) { res = CURLE_FAILED_INIT; goto done; }
#define SETOPT(key, value) do { \
    res = curl_easy_setopt(t.easy, CURLOPT_##key, value); \
    if (res != CURLE_OK) goto done; \
} while (0)
    SETOPT(NOSIGNAL, 1L);
#if LIBCURL_VERSION_NUM >= 0x075500
    SETOPT(PROTOCOLS_STR, "http,https");
#else
    SETOPT(PROTOCOLS, (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
    SETOPT(URL, url.data);
    SETOPT(HTTPHEADER, list);
    SETOPT(HEADERFUNCTION, receive_header);
    SETOPT(HEADERDATA, &t);
    SETOPT(WRITEFUNCTION, receive_body);
    SETOPT(WRITEDATA, &t);
    if (timeout_ms > 0) SETOPT(TIMEOUT_MS, timeout_ms > LONG_MAX ? LONG_MAX : (long)timeout_ms);
    if (clack_str_eq(method, LIT("HEAD"))) {
        SETOPT(NOBODY, 1L);
    } else if (body.len || clack_str_eq(method, LIT("POST"))) {
        SETOPT(POSTFIELDSIZE_LARGE, (curl_off_t)body.len);
        SETOPT(POSTFIELDS, body.len ? body.data : "");
    }
    SETOPT(CUSTOMREQUEST, method.data);
    if (stream) {
        SETOPT(XFERINFOFUNCTION, check_cancel);
        SETOPT(XFERINFODATA, stream);
        SETOPT(NOPROGRESS, 0L);
    }
#undef SETOPT
    res = curl_easy_perform(t.easy);
    long status = 0;
    curl_easy_getinfo(t.easy, CURLINFO_RESPONSE_CODE, &status);
    t.response.status = status;
done:
    if (t.easy) curl_easy_cleanup(t.easy);
    curl_slist_free_all(list);
    t.response.ok = !error && res == CURLE_OK;
    if (!error && res != CURLE_OK) error = curl_easy_strerror(res);
    t.response.error = clack_str_from_cstr(error);
    t.response.headers_json = t.headers ? clack_json_stringify(t.headers) : clack_str_from_cstr("{}");
    clack_json_free(t.headers);
    return t.response;
}

ClackHttpResponse clack_http_request(ClackString method, ClackString url, ClackString headers_json,
                                     ClackString body, int64_t timeout_ms) {
    return perform(method, url, headers_json, body, timeout_ms, false, NULL);
}

ClackHttpResponse clack_http_get(ClackString url) {
    return clack_http_request(LIT("GET"), url, LIT("{}"), LIT(""), 30000);
}

ClackHttpResponse clack_http_post_json(ClackString url, ClackString headers_json, ClackString body) {
    return perform(LIT("POST"), url, headers_json, body, 60000, true, NULL);
}

static void *stream_worker(void *arg) {
    Stream *s = arg;
    ClackHttpResponse r = perform(s->method, s->url, s->headers, s->body, s->timeout_ms, false, s);
    clack_str_drop(&s->method);
    clack_str_drop(&s->url);
    clack_str_drop(&s->headers);
    clack_str_drop(&s->body);
    clack_str_drop(&s->line);
    clack_str_drop(&s->event);
    clack_str_drop(&s->data);
    clack_str_drop(&r.headers_json);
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
    s->method = clack_str_clone(method);
    s->url = clack_str_clone(url);
    s->headers = clack_str_clone(headers_json);
    s->body = clack_str_clone(body);
    s->timeout_ms = timeout_ms;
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

bool clack_http_sse_next(int64_t handle, ClackString *out) {
    if (!out) return false;
    *out = (ClackString){0};
    Stream *s = stream_lock(handle, false);
    if (!s) return false;
    ++s->readers;
    while (!s->head && !s->done && !atomic_load(&s->cancel)) pthread_cond_wait(&s->ready, &s->lock);
    bool received = s->head && !atomic_load(&s->cancel);
    if (received) {
        Event *node = s->head;
        s->head = node->next;
        if (!s->head) s->tail = NULL;
        *out = node->json;
        free(node);
    }
    if (!--s->readers && atomic_load(&s->cancel)) pthread_cond_broadcast(&s->ready);
    pthread_mutex_unlock(&s->lock);
    return received;
}

int64_t clack_http_sse_status(int64_t handle) {
    Stream *s = stream_lock(handle, false);
    if (!s) return -1;
    int64_t status = s->status;
    pthread_mutex_unlock(&s->lock);
    return status;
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
    while (s->head) {
        Event *node = s->head;
        s->head = node->next;
        clack_str_drop(&node->json);
        free(node);
    }
    clack_str_drop(&s->error);
    pthread_cond_destroy(&s->ready);
    pthread_mutex_destroy(&s->lock);
    free(s);
}
#else
static ClackHttpResponse unsupported(void) {
    return (ClackHttpResponse){0, clack_str_new(), clack_str_from_cstr("{}"),
                               clack_str_from_cstr("HTTP unavailable on Windows"), false};
}
ClackHttpResponse clack_http_request(ClackString method, ClackString url, ClackString headers_json,
                                     ClackString body, int64_t timeout_ms) { return unsupported(); }
ClackHttpResponse clack_http_get(ClackString url) { return unsupported(); }
ClackHttpResponse clack_http_post_json(ClackString url, ClackString headers_json, ClackString body) {
    return unsupported();
}
int64_t clack_http_sse_open(ClackString method, ClackString url, ClackString headers_json,
                            ClackString body, int64_t timeout_ms) { return -1; }
bool clack_http_sse_next(int64_t handle, ClackString *out) {
    if (out) *out = (ClackString){0};
    return false;
}
int64_t clack_http_sse_status(int64_t handle) { return -1; }
ClackString clack_http_sse_error(int64_t handle) { return clack_str_from_cstr("HTTP unavailable on Windows"); }
void clack_http_sse_close(int64_t handle) {}
#endif
