/* Clack Stage 0: many downloads at once, with the system's libcurl, on Windows with its WinHTTP.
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
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <winhttp.h>
enum { CONNECTIONS = 32, TRIES = 4, REDIRECTS = 5, LARGEST = 64 << 20 };

/* A thread for each connection takes the next of `queue`; what is over goes to `over`, for the thread that asked. */
struct Net {
    HMODULE lib; HINTERNET session;
    Fetch **queue; int queued, taken, cap;
    Fetch *over; int running, requests, threads;
    HANDLE thread[CONNECTIONS];
    SRWLOCK lock; CONDITION_VARIABLE more, ready;
    int64_t hold;                   /* nothing new is asked for before this: a server has trouble */
    char *token; bool ends;
};
/* Loaded with the first package too. */
#define CALLS(X) X(WinHttpOpen) X(WinHttpSetOption) X(WinHttpSetTimeouts) X(WinHttpConnect) X(WinHttpOpenRequest) X(WinHttpAddRequestHeaders) \
    X(WinHttpSendRequest) X(WinHttpReceiveResponse) X(WinHttpQueryHeaders) X(WinHttpReadData) X(WinHttpCloseHandle)
#define X(name) static __typeof__(&name) p##name;
CALLS(X)
#undef X

static wchar_t *wide(const char *s, size_t n) {
    wchar_t *w = calloc(n + 1, sizeof *w);
    if (!w) { fputs("clack: out of memory\n", stderr); exit(1); }
    if (n) MultiByteToWideChar(CP_UTF8, 0, s, (int)n, w, (int)n);
    return w;
}
static char *header(HINTERNET h, DWORD what) {
    wchar_t w[2048]; DWORD size = sizeof w;
    if (!pWinHttpQueryHeaders(h, what, WINHTTP_HEADER_NAME_BY_INDEX, w, &size, WINHTTP_NO_HEADER_INDEX)) return NULL;
    char *out = calloc(size / 2 * 3 + 1, 1);
    if (out) WideCharToMultiByte(CP_UTF8, 0, w, (int)(size / 2), out, (int)(size / 2 * 3), NULL, NULL);
    return out;
}
static bool add_header(HINTERNET h, const char *name, const char *value) {
    StrBuf line = {0};
    sb_printf(&line, "%s: %s", name, value);
    wchar_t *w = wide(line.data, line.len);
    bool ok = pWinHttpAddRequestHeaders(h, w, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
    free(w); sb_free(&line);
    return ok;
}
/* One request. A redirect is written to `to`. False: GetLastError() says why. */
static bool ask(Net *n, Fetch *f, const char *url, bool own_host, char **to) {
    bool tls = !strncmp(url, "https://", 8), ok = false;
    const char *host = url + (tls ? 8 : 7), *path = host + strcspn(host, "/?#"), *colon = memchr(host, ':', (size_t)(path - host));
    int port = colon ? atoi(colon + 1) : tls ? 443 : 80;
    wchar_t *place = wide(host, (size_t)((colon ? colon : path) - host)), *what = wide(path, strcspn(path, "#"));
    HINTERNET c = pWinHttpConnect(n->session, place, (INTERNET_PORT)port, 0);
    HINTERNET h = c ? pWinHttpOpenRequest(c, L"GET", *what ? what : L"/", NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_ESCAPE_DISABLE | (tls ? WINHTTP_FLAG_SECURE : 0)) : NULL;
    DWORD off = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION, status = 0, size = sizeof status;
    DWORD packed = WINHTTP_DECOMPRESSION_FLAG_ALL;
    if (h) pWinHttpSetOption(h, WINHTTP_OPTION_DECOMPRESSION, &packed, sizeof packed);
    if (h && pWinHttpSetOption(h, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off) && (!n->token || !own_host || add_header(h, "Authorization", n->token)) &&
        (!f->etag || add_header(h, "If-None-Match", f->etag)) && pWinHttpSendRequest(h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && pWinHttpReceiveResponse(h, NULL) &&
        pWinHttpQueryHeaders(h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX)) {
        f->status = (long)status;
        if (status >= 300 && status < 400 && status != 304) *to = header(h, WINHTTP_QUERY_LOCATION);
        else { free(f->etag); f->etag = header(h, WINHTTP_QUERY_ETAG); }
        DWORD got = 1; char buf[16384];
        char *length = header(h, WINHTTP_QUERY_CONTENT_LENGTH), *coding = header(h, WINHTTP_QUERY_CONTENT_ENCODING);
        ok = true;
        while (!*to && got && (ok = pWinHttpReadData(h, buf, sizeof buf, &got))) {
            if (f->body.len + got > LARGEST) { SetLastError(ERROR_FILE_TOO_LARGE); ok = false; break; }
            sb_push_len(&f->body, buf, got);
        }
        if (ok && !*to && length && !coding && status != 304 && f->body.len < strtoull(length, NULL, 10)) { SetLastError(ERROR_WINHTTP_CONNECTION_ERROR); ok = false; }
        free(length); free(coding);
    }
    DWORD e = GetLastError();
    if (h) pWinHttpCloseHandle(h);
    if (c) pWinHttpCloseHandle(c);
    free(place); free(what);
    SetLastError(e);
    return ok;
}
static const char *trouble(DWORD e) {
    switch (e) {
    case ERROR_WINHTTP_TIMEOUT: return "Timeout was reached";
    case ERROR_WINHTTP_NAME_NOT_RESOLVED: return "Could not resolve hostname";
    case ERROR_WINHTTP_CANNOT_CONNECT: return "Could not connect to server";
    case ERROR_WINHTTP_CONNECTION_ERROR: return "The connection ended too early";
    case ERROR_WINHTTP_SECURE_FAILURE: return "The server's certificate is not valid";
    case ERROR_WINHTTP_REDIRECT_FAILED: return "A redirect that is not followed: too many, or from https to http";
    case ERROR_FILE_TOO_LARGE: return "The answer is too large";
    default: return NULL;
    }
}
static void fetch_one(Net *n, Fetch *f) {
    char *url = _strdup(f->url); DWORD e = 0;
    size_t home = strcspn(f->url + 8, "/?#") + 8;  /* scheme, host and port */
    bool own = true;
    for (int hops = 0; url; ++hops) {
        char *to = NULL;
        sb_free(&f->body); f->body = (StrBuf){0};
        if (!ask(n, f, url, own, &to)) { e = GetLastError(); if (!e) e = ERROR_WINHTTP_CONNECTION_ERROR; break; }
        if (!to) break;
        StrBuf next = {0};
        if (*to == '/' && to[1] != '/') sb_push_len(&next, url, strcspn(url + 8, "/?#") + 8);
        sb_push_str(&next, to); free(to);
        bool may = hops < REDIRECTS && (!strncmp(next.data, "https://", 8) || (!strncmp(next.data, "http://", 7) && strncmp(url, "https:", 6)));
        free(url); url = next.data;
        if (!may) { e = ERROR_WINHTTP_REDIRECT_FAILED; break; }
        own = !strncmp(url, f->url, home) && (!url[home] || strchr("/?#", url[home]));
    }
    free(url);
    if (!e) return;
    f->status = e == ERROR_WINHTTP_TIMEOUT ? -1 : 0;
    if (trouble(e)) snprintf(f->error, sizeof(f->error), "%s", trouble(e));
    else snprintf(f->error, sizeof(f->error), "WinHTTP error %lu", (unsigned long)e);
}
static DWORD WINAPI worker(void *x) {
    Net *n = x;
    AcquireSRWLockExclusive(&n->lock);
    while (!n->ends) {
        int64_t wait = n->hold ? (n->hold - clack_now_ns()) / 1000000 + 1 : 0;
        if (n->taken == n->queued || wait > 1) { SleepConditionVariableSRW(&n->more, &n->lock, n->taken == n->queued ? INFINITE : (DWORD)wait, 0); continue; }
        Fetch *f = n->queue[n->taken++];
        ++n->running; ++n->requests;
        ReleaseSRWLockExclusive(&n->lock);
        fetch_one(n, f);
        AcquireSRWLockExclusive(&n->lock);
        f->handle = n->over; n->over = f; --n->running;
        WakeConditionVariable(&n->ready);
    }
    ReleaseSRWLockExclusive(&n->lock);
    return 0;
}

Net *clack_net_open(const char *token, char *why, size_t why_cap) {
    Net *n = calloc(1, sizeof(*n));
    if (!n) return NULL;
    n->lib = LoadLibraryExA("winhttp.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    bool all = n->lib != NULL;
#define X(name) { FARPROC at = all ? GetProcAddress(n->lib, #name) : NULL; memcpy(&p##name, &at, sizeof at); all = at != NULL; }
    CALLS(X)
#undef X
    if (all) n->session = pWinHttpOpen(L"clack/" CLACK_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3, old = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2, h2 = WINHTTP_PROTOCOL_FLAG_HTTP2;
    if (!n->session || (!pWinHttpSetOption(n->session, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls) && !pWinHttpSetOption(n->session, WINHTTP_OPTION_SECURE_PROTOCOLS, &old, sizeof old)) ||
        !pWinHttpSetTimeouts(n->session, 15000, 15000, 30000, 30000)) {
        snprintf(why, why_cap, "Windows's WinHTTP does not start (error %lu)", (unsigned long)GetLastError());
        clack_net_close(n);
        return NULL;
    }
    pWinHttpSetOption(n->session, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &h2, sizeof h2);
    if (token && *token) {
        StrBuf line = {0};
        sb_printf(&line, "Bearer %s", token);
        n->token = line.data;
    }
    return n;
}
static void push(Net *n, const char *url, const char *etag, int kind, int index, int tries) {
    Fetch *f = calloc(1, sizeof(*f));
    if (!f) { fputs("clack: out of memory\n", stderr); exit(1); }
    f->url = _strdup(url); f->etag = etag && *etag ? _strdup(etag) : NULL;
    f->kind = kind; f->index = index; f->tries = tries;
    AcquireSRWLockExclusive(&n->lock);
    if (n->queued == n->cap) {
        n->cap = n->cap ? 2 * n->cap : 256;
        Fetch **more = realloc(n->queue, sizeof(*more) * (size_t)n->cap);
        if (!more) { fputs("clack: out of memory\n", stderr); exit(1); }
        n->queue = more;
    }
    n->queue[n->queued++] = f;
    if (n->threads < CONNECTIONS && n->threads < n->queued - n->taken + n->running && (n->thread[n->threads] = CreateThread(NULL, 0, worker, n, 0, NULL))) ++n->threads;
    ReleaseSRWLockExclusive(&n->lock);
    WakeConditionVariable(&n->more);
}
void clack_net_get(Net *n, const char *url, const char *etag, int kind, int index) { push(n, url, etag, kind, index, 0); }

void clack_net_run(Net *n, FetchDone done, void *ctx) {
    AcquireSRWLockExclusive(&n->lock);
    while (n->taken < n->queued || n->running || n->over) {
        Fetch *f = n->over;
        if (!f && !n->threads) { ReleaseSRWLockExclusive(&n->lock); fputs("clack: cannot start a thread for downloads\n", stderr); exit(1); }
        if (!f) { SleepConditionVariableSRW(&n->ready, &n->lock, INFINITE, 0); continue; }
        n->over = f->handle; f->handle = NULL;
        ReleaseSRWLockExclusive(&n->lock);
        bool late = f->status == -1;
        if (late) f->status = 0;
        if ((!f->status || f->status >= 500 || f->status == 429 || f->status == 408) && (f->tries += late ? 2 : 1) < TRIES) {
            AcquireSRWLockExclusive(&n->lock);
            int64_t until = clack_now_ns() + ((int64_t)100000000 << f->tries);
            if (until > n->hold) n->hold = until;
            ReleaseSRWLockExclusive(&n->lock);
            push(n, f->url, NULL, f->kind, f->index, f->tries);
        } else done(n, f, ctx);
        sb_free(&f->body); free(f->etag); free(f->url);
        free(f);
        AcquireSRWLockExclusive(&n->lock);
    }
    n->queued = n->taken = 0;
    ReleaseSRWLockExclusive(&n->lock);
}

int clack_net_requests(const Net *n) { return n->requests; }

void clack_net_close(Net *n) {
    if (!n) return;
    AcquireSRWLockExclusive(&n->lock);
    n->ends = true;
    ReleaseSRWLockExclusive(&n->lock);
    WakeAllConditionVariable(&n->more);
    if (n->threads) WaitForMultipleObjects((DWORD)n->threads, n->thread, TRUE, INFINITE);
    while (n->threads) CloseHandle(n->thread[--n->threads]);
    if (n->session) pWinHttpCloseHandle(n->session);
    if (n->lib) FreeLibrary(n->lib);
    free(n->queue); free(n->token); free(n);
}
#else
#include <dlfcn.h>
#include <time.h>
#define open_library(name) dlopen(name, RTLD_NOW | RTLD_LOCAL)
#define find_symbol(lib, name) dlsym(lib, name)
static void pause_ms(int n) { struct timespec t = {n / 1000, (n % 1000) * 1000000L}; nanosleep(&t, NULL); }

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
#endif
