/* Clack Stage 0: many downloads at once, with the system's libcurl.
 *
 * It is loaded when the first package is fetched, not before: no other command pays for it, and Clack does not depend on it. */
#ifndef _WIN32
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "package.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define open_library(name) ((void *)LoadLibraryA(name))
#define find_symbol(lib, name) ((void *)GetProcAddress((HMODULE)(lib), name))
#define pause_ms(n) Sleep((DWORD)(n))
#else
#include <dlfcn.h>
#include <time.h>
#define open_library(name) dlopen(name, RTLD_NOW | RTLD_LOCAL)
#define find_symbol(lib, name) dlsym(lib, name)
static void pause_ms(int n) { struct timespec t = {n / 1000, (n % 1000) * 1000000L}; nanosleep(&t, NULL); }
#endif

/* The parts of curl's stable interface that are used here, so that building Clack does not need its headers. */
enum {
    OPT_WRITEDATA = 10001, OPT_URL = 10002, OPT_USERAGENT = 10018, OPT_HTTPHEADER = 10023, OPT_HEADERDATA = 10029, OPT_ENCODING = 10102, OPT_PRIVATE = 10103,
    OPT_LOW_SPEED_LIMIT = 19, OPT_LOW_SPEED_TIME = 20, OPT_SSLVERSION = 32, OPT_FOLLOWLOCATION = 52, OPT_MAXREDIRS = 68, OPT_CONNECTTIMEOUT = 78, OPT_HTTP_VERSION = 84, OPT_NOSIGNAL = 99,
    OPT_PROTOCOLS = 181, OPT_REDIR_PROTOCOLS = 182, OPT_PIPEWAIT = 237, OPT_WRITEFUNCTION = 20011, OPT_HEADERFUNCTION = 20079,
    INFO_PRIVATE = 0x100000 + 21, INFO_STATUS = 0x200000 + 2,
    MOPT_PIPELINING = 3, MOPT_MAXCONNECTS = 6, MOPT_MAX_HOST_CONNECTIONS = 7, HTTP_2TLS = 4, TLS_1_2 = 6, PROTO_HTTP = 1, PROTO_HTTPS = 2, MSG_DONE = 1,
    TIMED_OUT = 28, CONNECTIONS = 64, HANDLES = 256, TRIES = 4, LARGEST = 64 << 20
};
typedef struct { int msg; void *easy; union { void *whatever; int result; } data; } Message;

struct Net {
    void *lib, *multi;
    void *(*easy_init)(void);
    int (*easy_setopt)(void *, int, ...);
    int (*easy_getinfo)(void *, int, ...);
    void (*easy_reset)(void *);
    void (*easy_cleanup)(void *);
    const char *(*easy_strerror)(int);
    void *(*slist_append)(void *, const char *);
    void (*slist_free_all)(void *);
    void *(*multi_init)(void);
    int (*multi_setopt)(void *, int, ...);
    int (*multi_add_handle)(void *, void *);
    int (*multi_remove_handle)(void *, void *);
    int (*multi_perform)(void *, int *);
    int (*multi_wait)(void *, void *, unsigned, int, int *);
    Message *(*multi_info_read)(void *, int *);
    int (*multi_cleanup)(void *);
    Fetch **queue; int queued, taken, cap;
    void *idle[HANDLES]; int idle_count, running, requests;
    int64_t hold;                   /* nothing new is asked for before this: a server has trouble */
    char *token;
};

static size_t on_body(char *p, size_t size, size_t n, void *to) {
    Fetch *f = to;
    if (f->body.len + size * n > LARGEST) return 0;
    sb_push_len(&f->body, p, size * n);
    return size * n;
}
static size_t on_header(char *p, size_t size, size_t n, void *to) {
    Fetch *f = to;
    size_t len = size * n;
    if (len > 5 && !strncmp(p, "HTTP/", 5)) { free(f->etag); f->etag = NULL; }  /* only the last answer's counts, after redirects */
    if (len > 5 && (p[0] == 'e' || p[0] == 'E') && (p[1] == 't' || p[1] == 'T') && (p[2] == 'a' || p[2] == 'A') && (p[3] == 'g' || p[3] == 'G') && p[4] == ':') {
        size_t from = 5;
        while (from < len && p[from] == ' ') ++from;
        while (len > from && (p[len - 1] == '\r' || p[len - 1] == '\n' || p[len - 1] == ' ')) --len;
        free(f->etag);
        f->etag = malloc(len - from + 1);
        if (f->etag) { memcpy(f->etag, p + from, len - from); f->etag[len - from] = 0; }
    }
    return size * n;
}

Net *clack_net_open(const char *token, char *why, size_t why_cap) {
    static const char *const names[] = {
#if defined(__APPLE__)
        "/usr/lib/libcurl.4.dylib",
#elif defined(_WIN32)
        "libcurl.dll", "libcurl-x64.dll",
#else
        "libcurl.so.4", "libcurl-gnutls.so.4", "libcurl.so",
#endif
    };
    Net *n = calloc(1, sizeof(*n));
    if (!n) return NULL;
    for (size_t i = 0; i < sizeof(names) / sizeof(*names) && !n->lib; ++i) n->lib = open_library(names[i]);
    if (!n->lib) { snprintf(why, why_cap, "packages are downloaded with libcurl, which is not installed (%s)", names[0]); free(n); return NULL; }
    struct { const char *name; void *to; } calls[] = {
        {"curl_easy_init", &n->easy_init}, {"curl_easy_setopt", &n->easy_setopt}, {"curl_easy_getinfo", &n->easy_getinfo}, {"curl_easy_reset", &n->easy_reset},
        {"curl_easy_cleanup", &n->easy_cleanup}, {"curl_easy_strerror", &n->easy_strerror}, {"curl_slist_append", &n->slist_append}, {"curl_slist_free_all", &n->slist_free_all},
        {"curl_multi_init", &n->multi_init}, {"curl_multi_setopt", &n->multi_setopt}, {"curl_multi_add_handle", &n->multi_add_handle}, {"curl_multi_remove_handle", &n->multi_remove_handle},
        {"curl_multi_perform", &n->multi_perform}, {"curl_multi_wait", &n->multi_wait}, {"curl_multi_info_read", &n->multi_info_read}, {"curl_multi_cleanup", &n->multi_cleanup},
    };
    for (size_t i = 0; i < sizeof(calls) / sizeof(*calls); ++i) {
        void *at = find_symbol(n->lib, calls[i].name);
        if (!at) { snprintf(why, why_cap, "the installed libcurl has no %s", calls[i].name); free(n); return NULL; }
        memcpy(calls[i].to, &at, sizeof(at));
    }
    if (!(n->multi = n->multi_init())) { snprintf(why, why_cap, "libcurl does not start"); free(n); return NULL; }
    n->multi_setopt(n->multi, MOPT_PIPELINING, 2L);
    n->multi_setopt(n->multi, MOPT_MAX_HOST_CONNECTIONS, (long)CONNECTIONS);
    n->multi_setopt(n->multi, MOPT_MAXCONNECTS, (long)CONNECTIONS);
    if (token && *token) {
        StrBuf line = {0};
        sb_printf(&line, "Authorization: Bearer %s", token);
        n->token = line.data;
    }
    return n;
}

void clack_net_get(Net *n, const char *url, const char *etag, int kind, int index) {
    if (n->queued == n->cap) {
        n->cap = n->cap ? 2 * n->cap : 256;
        Fetch **more = realloc(n->queue, sizeof(*more) * (size_t)n->cap);
        if (!more) { fputs("clack: out of memory\n", stderr); exit(1); }
        n->queue = more;
    }
    Fetch *f = calloc(1, sizeof(*f));
    StrBuf u = {0}, e = {0};
    if (!f) { fputs("clack: out of memory\n", stderr); exit(1); }
    sb_push_str(&u, url); f->url = u.data;
    if (etag && *etag) { sb_push_str(&e, etag); f->etag = e.data; }
    f->kind = kind; f->index = index;
    n->queue[n->queued++] = f;
}

static bool start(Net *n, Fetch *f) {
    void *h = n->idle_count ? n->idle[--n->idle_count] : n->easy_init();
    if (!h) return false;
    bool tls = !strncmp(f->url, "https:", 6);
    n->easy_setopt(h, OPT_URL, f->url);
    n->easy_setopt(h, OPT_PRIVATE, f);
    n->easy_setopt(h, OPT_WRITEDATA, f); n->easy_setopt(h, OPT_WRITEFUNCTION, on_body);
    n->easy_setopt(h, OPT_HEADERDATA, f); n->easy_setopt(h, OPT_HEADERFUNCTION, on_header);
    n->easy_setopt(h, OPT_USERAGENT, "clack/" CLACK_VERSION);
    n->easy_setopt(h, OPT_ENCODING, "");
    n->easy_setopt(h, OPT_NOSIGNAL, 1L);
    n->easy_setopt(h, OPT_FOLLOWLOCATION, 1L); n->easy_setopt(h, OPT_MAXREDIRS, 5L);
    n->easy_setopt(h, OPT_PROTOCOLS, (long)(PROTO_HTTP | PROTO_HTTPS));
    n->easy_setopt(h, OPT_REDIR_PROTOCOLS, (long)(tls ? PROTO_HTTPS : PROTO_HTTP | PROTO_HTTPS));  /* never from https to http */
    n->easy_setopt(h, OPT_CONNECTTIMEOUT, 15L);
    n->easy_setopt(h, OPT_LOW_SPEED_LIMIT, 1000L); n->easy_setopt(h, OPT_LOW_SPEED_TIME, 30L);
    n->easy_setopt(h, OPT_SSLVERSION, (long)TLS_1_2);  /* or newer */
    if (tls) { n->easy_setopt(h, OPT_HTTP_VERSION, (long)HTTP_2TLS); n->easy_setopt(h, OPT_PIPEWAIT, 1L); }
    void *headers = NULL;
    if (n->token) headers = n->slist_append(headers, n->token);
    if (f->etag) {
        StrBuf line = {0};
        sb_printf(&line, "If-None-Match: %s", f->etag);
        headers = n->slist_append(headers, line.data);
        sb_free(&line);
    }
    if (headers) n->easy_setopt(h, OPT_HTTPHEADER, headers);
    f->handle = h; f->headers = headers;
    if (n->multi_add_handle(n->multi, h)) return false;
    ++n->running; ++n->requests;
    return true;
}

void clack_net_run(Net *n, FetchDone done, void *ctx) {
    int live = 0;
    while (n->taken < n->queued || n->running) {
        int64_t now = n->hold ? clack_now_ns() : 0;
        while (n->taken < n->queued && n->running < HANDLES && now >= n->hold) {
            Fetch *f = n->queue[n->taken++];
            if (start(n, f)) continue;
            snprintf(f->error, sizeof(f->error), "libcurl refuses the request");
            done(n, f, ctx);
        }
        n->multi_perform(n->multi, &live);
        Message *m;
        int left;
        bool any = false;
        while ((m = n->multi_info_read(n->multi, &left))) {
            if (m->msg != MSG_DONE) continue;
            void *h = m->easy;
            int result = m->data.result;
            Fetch *f = NULL;
            n->easy_getinfo(h, INFO_PRIVATE, &f);
            n->easy_getinfo(h, INFO_STATUS, &f->status);
            n->multi_remove_handle(n->multi, h);
            n->easy_reset(h);
            if (f->headers) n->slist_free_all(f->headers);
            f->headers = f->handle = NULL;
            if (n->idle_count < HANDLES) n->idle[n->idle_count++] = h; else n->easy_cleanup(h);
            --n->running; any = true;
            if (result) { f->status = 0; snprintf(f->error, sizeof(f->error), "%s", n->easy_strerror(result)); }
            if ((result || f->status >= 500 || f->status == 429 || f->status == 408) && (f->tries += result == TIMED_OUT ? 2 : 1) < TRIES) {
                int64_t until = clack_now_ns() + ((int64_t)100000000 << f->tries);
                if (until > n->hold) n->hold = until;
                clack_net_get(n, f->url, NULL, f->kind, f->index);
                n->queue[n->queued - 1]->tries = f->tries;
            } else done(n, f, ctx);
            sb_free(&f->body); free(f->etag); free(f->url);
            free(f);
        }
        if (any) continue;
        int64_t left_ms = n->taken < n->queued && n->hold ? (n->hold - clack_now_ns()) / 1000000 + 1 : 1000;
        if (n->running) n->multi_wait(n->multi, NULL, 0, left_ms < 1 ? 1 : left_ms > 1000 ? 1000 : (int)left_ms, NULL);
        else if (n->taken < n->queued && left_ms > 0) pause_ms((int)left_ms);
    }
    n->queued = n->taken = 0;
}

int clack_net_requests(const Net *n) { return n->requests; }

void clack_net_close(Net *n) {
    if (!n) return;
    for (int i = 0; i < n->idle_count; ++i) n->easy_cleanup(n->idle[i]);
    n->multi_cleanup(n->multi);
    free(n->queue); free(n->token); free(n);
}
