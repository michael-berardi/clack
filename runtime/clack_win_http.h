/* The part of libcurl's interface that clack_http.c uses, made of WinHTTP, which every Windows has: with the system's certificates, its TLS and
 * its proxies. A request is asynchronous inside, so that a deadline or a stopped task ends it at once. Apache-2.0 */
#include <winhttp.h>

typedef enum {
    CURLE_OK, CURLE_UNSUPPORTED_PROTOCOL, CURLE_FAILED_INIT, CURLE_URL_MALFORMAT, CURLE_NOT_BUILT_IN, CURLE_COULDNT_RESOLVE_PROXY, CURLE_COULDNT_RESOLVE_HOST,
    CURLE_COULDNT_CONNECT, CURLE_WEIRD_SERVER_REPLY, CURLE_PARTIAL_FILE = 18, CURLE_WRITE_ERROR = 23, CURLE_OUT_OF_MEMORY = 27, CURLE_OPERATION_TIMEDOUT = 28,
    CURLE_SSL_CONNECT_ERROR = 35, CURLE_ABORTED_BY_CALLBACK = 42, CURLE_BAD_FUNCTION_ARGUMENT = 43, CURLE_TOO_MANY_REDIRECTS = 47, CURLE_UNKNOWN_OPTION = 48,
    CURLE_GOT_NOTHING = 52, CURLE_SEND_ERROR = 55, CURLE_RECV_ERROR = 56, CURLE_SSL_CERTPROBLEM = 58, CURLE_SSL_CIPHER = 59, CURLE_PEER_FAILED_VERIFICATION = 60,
    CURLE_USE_SSL_FAILED = 64, CURLE_SSL_CACERT_BADFILE = 77
} CURLcode;
typedef enum {  /* below OPT_POINTERS a long, from OPT_SIZES on a curl_off_t */
    CURLOPT_NOSIGNAL, CURLOPT_PROTOCOLS, CURLOPT_REDIR_PROTOCOLS, CURLOPT_SSLVERSION, CURLOPT_TIMEOUT_MS, CURLOPT_CONNECTTIMEOUT_MS, CURLOPT_FOLLOWLOCATION,
    CURLOPT_MAXREDIRS, CURLOPT_HTTPAUTH, CURLOPT_NOBODY, CURLOPT_HTTPGET, CURLOPT_NOPROGRESS, OPT_POINTERS,
    CURLOPT_SOCKOPTFUNCTION, CURLOPT_URL, CURLOPT_HTTPHEADER, CURLOPT_HEADERFUNCTION, CURLOPT_HEADERDATA, CURLOPT_WRITEFUNCTION, CURLOPT_WRITEDATA,
    CURLOPT_USERAGENT, CURLOPT_XOAUTH2_BEARER, CURLOPT_USERNAME, CURLOPT_PASSWORD, CURLOPT_PROXY, CURLOPT_RESOLVE, CURLOPT_POSTFIELDS, CURLOPT_CUSTOMREQUEST,
    CURLOPT_XFERINFOFUNCTION, CURLOPT_XFERINFODATA, OPT_SIZES, CURLOPT_POSTFIELDSIZE_LARGE
} CURLoption;
enum { CURLPROTO_HTTP = 1, CURLPROTO_HTTPS = 2, CURL_SSLVERSION_TLSv1_2 = 6, CURLAUTH_BASIC = 1, CURLAUTH_BEARER = 64, CURL_GLOBAL_DEFAULT = 3, CURLINFO_RESPONSE_CODE = 1, CURL_SOCKOPT_OK = 0 };
typedef int64_t curl_off_t;
typedef SOCKET curl_socket_t;
typedef int curlsocktype;
struct curl_slist { char *data; struct curl_slist *next; };

/* What the system writes to while a request runs. The request's handle holds it too, until the system says that it has closed. */
typedef struct { LONG refs; HANDLE ready; volatile LONG connected, progress; DWORD error, got; char data[65536]; } Wire;
typedef struct {
    long number[OPT_POINTERS]; void *pointer[OPT_SIZES]; curl_off_t body, sent; char method[16];
    long status; int64_t until, connect_until;  /* in ms; 0: none */
    bool stopped;
    Wire *wire;
} CURL;

static CURLcode curl_global_init(long what) { (void)what; return CURLE_OK; }
static CURL *curl_easy_init(void) { CURL *c = clack_alloc(sizeof *c); memset(c, 0, sizeof *c); return c; }
static void curl_easy_cleanup(CURL *c) { clack_free(c); }
static void curl_free(char *p) { clack_free(p); }
static CURLcode curl_easy_getinfo(CURL *c, int what, long *to) { (void)what; *to = c->status; return CURLE_OK; }
static CURLcode curl_easy_setopt(CURL *c, CURLoption what, ...) {
    va_list v; va_start(v, what);
    if (what == CURLOPT_CUSTOMREQUEST) { const char *m = va_arg(v, const char *); snprintf(c->method, sizeof c->method, "%s", m ? m : ""); }
    else if (what < OPT_POINTERS) c->number[what] = va_arg(v, long);
    else if (what < OPT_SIZES) c->pointer[what] = va_arg(v, void *);
    else c->body = va_arg(v, curl_off_t);
    va_end(v);
    if (what == CURLOPT_HTTPGET) c->pointer[CURLOPT_POSTFIELDS] = NULL, c->body = 0;
    return CURLE_OK;
}
static struct curl_slist *curl_slist_append(struct curl_slist *list, const char *line) {
    struct curl_slist *made = clack_alloc(sizeof *made), *at = list;
    size_t n = strlen(line) + 1;
    *made = (struct curl_slist){memcpy(clack_alloc(n), line, n), NULL};
    if (!list) return made;
    while (at->next) at = at->next;
    at->next = made;
    return list;
}
static void curl_slist_free_all(struct curl_slist *list) {
    while (list) { struct curl_slist *next = list->next; clack_free(list->data); clack_free(list); list = next; }
}
static char *curl_easy_escape(CURL *c, const char *s, int n) {
    char *out = clack_alloc((size_t)n * 3 + 1), *to = out;
    (void)c;
    for (int i = 0; i < n; ++i) {
        unsigned char b = (unsigned char)s[i];
        if ((b >= '0' && b <= '9') || ((b | 32) >= 'a' && (b | 32) <= 'z') || (b && strchr("-._~", b))) *to++ = (char)b;
        else to += sprintf(to, "%%%02X", b);
    }
    *to = 0;
    return out;
}
static const char *curl_easy_strerror(CURLcode e) {
    switch (e) {
    case CURLE_OK: return "No error";
    case CURLE_UNSUPPORTED_PROTOCOL: return "Unsupported protocol";
    case CURLE_FAILED_INIT: return "Failed initialization";
    case CURLE_URL_MALFORMAT: return "URL using bad/illegal format or missing URL";
    case CURLE_NOT_BUILT_IN: return "This Windows cannot be told the address of an HTTPS host: `resolve` needs Windows 10 2004 or newer";
    case CURLE_COULDNT_RESOLVE_PROXY: return "Could not resolve proxy name, or not an HTTP proxy";
    case CURLE_COULDNT_RESOLVE_HOST: return "Could not resolve hostname";
    case CURLE_COULDNT_CONNECT: return "Could not connect to server";
    case CURLE_WEIRD_SERVER_REPLY: return "Weird server reply";
    case CURLE_PARTIAL_FILE: return "Transferred a partial file";
    case CURLE_WRITE_ERROR: return "Failed writing received data to disk/application";
    case CURLE_OUT_OF_MEMORY: return "Out of memory";
    case CURLE_OPERATION_TIMEDOUT: return "Timeout was reached";
    case CURLE_SSL_CONNECT_ERROR: return "SSL connect error";
    case CURLE_ABORTED_BY_CALLBACK: return "Operation was aborted by an application callback";
    case CURLE_BAD_FUNCTION_ARGUMENT: return "A header has a character that Windows does not send: only ASCII";
    case CURLE_TOO_MANY_REDIRECTS: return "Number of redirects hit maximum amount";
    case CURLE_GOT_NOTHING: return "Server returned nothing (no headers, no data)";
    case CURLE_SEND_ERROR: return "Failed sending data to the peer";
    case CURLE_RECV_ERROR: return "Failure when receiving data from the peer";
    case CURLE_SSL_CERTPROBLEM: return "Problem with the local SSL certificate";
    case CURLE_PEER_FAILED_VERIFICATION: return "SSL peer certificate or SSH remote key was not OK";
    default: return "Error of the system's HTTP";
    }
}

/* ---- addresses: scheme://user:password@host:port/path?query ---- */
typedef struct { bool tls; int port; ClackString host, user, password, path; bool has_user; } Address;
static void address_drop(Address *a) { clack_str_drop(&a->host); clack_str_drop(&a->user); clack_str_drop(&a->password); clack_str_drop(&a->path); *a = (Address){0}; }
static bool same_place(const Address *a, const Address *b) { return a->tls == b->tls && a->port == b->port && a->host.len == b->host.len && !_strnicmp(a->host.data, b->host.data, a->host.len); }
static int hex_of(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static ClackString decoded(const char *s, size_t n) {
    ClackString out = clack_str_new();
    for (size_t i = 0; i < n; ++i) {
        if (s[i] == '%' && i + 2 < n && hex_of(s[i + 1]) >= 0 && hex_of(s[i + 2]) >= 0) { clack_str_push_char(&out, (char)(hex_of(s[i + 1]) << 4 | hex_of(s[i + 2]))); i += 2; }
        else clack_str_push_char(&out, s[i]);
    }
    return out;
}
/* The path with `.` and `..` taken out, and what is not ASCII as %XX. */
static ClackString clean_path(const char *s, size_t n) {
    ClackString out = clack_str_new();
    size_t path = 0;
    while (path < n && s[path] != '?') ++path;
    for (size_t i = 0; i < path;) {  /* s[i] is a `/` */
        size_t end = i + 1;
        while (end < path && s[end] != '/') ++end;
        size_t len = end - i - 1; bool last = end == path;
        if (len == 1 && s[i + 1] == '.') { if (last) clack_str_push_char(&out, '/'); }
        else if (len == 2 && s[i + 1] == '.' && s[i + 2] == '.') {
            while (out.len && out.data[--out.len] != '/') {}
            if (last) clack_str_push_char(&out, '/');
        } else clack_str_push_len(&out, s + i, len + 1);
        i = end;
    }
    if (!out.len) clack_str_push_char(&out, '/');
    clack_str_push_len(&out, s + path, n - path);
    ClackString safe = clack_str_new();
    for (size_t i = 0; i < out.len; ++i) {
        unsigned char b = (unsigned char)out.data[i]; char hex[4];
        if (b > 32 && b < 127) clack_str_push_char(&safe, (char)b);
        else { snprintf(hex, sizeof hex, "%%%02X", b); clack_str_push_cstr(&safe, hex); }
    }
    clack_str_drop(&out);
    return safe;
}
/* `from`: where it was said, for an address that is not a whole one. */
static CURLcode address_of(ClackString url, const Address *from, long allowed, Address *out) {
    const char *s = url.data, *end = s + url.len, *hash = memchr(s, '#', url.len), *p = s;
    if (hash) end = hash;
    while (p < end && (((*p | 32) >= 'a' && (*p | 32) <= 'z') || (p > s && ((*p >= '0' && *p <= '9') || strchr("+-.", *p))))) ++p;
    bool scheme = p > s && p < end && *p == ':' && (from || (end - p > 2 && p[1] == '/' && p[2] == '/'));
    *out = (Address){0};
    out->tls = from && from->tls;
    if (scheme) {
        size_t n = (size_t)(p - s);
        out->tls = n == 5 && !_strnicmp(s, "https", 5);
        if (!out->tls && !(n == 4 && !_strnicmp(s, "http", 4))) return CURLE_UNSUPPORTED_PROTOCOL;
        s = p + 1;
        if (end - s < 2 || s[0] != '/' || s[1] != '/') return CURLE_URL_MALFORMAT;
    }
    if (!(allowed & (out->tls ? CURLPROTO_HTTPS : CURLPROTO_HTTP))) return CURLE_UNSUPPORTED_PROTOCOL;
    bool place = !from || (end - s >= 2 && s[0] == '/' && s[1] == '/');
    if (!place) {
        out->port = from->port; out->host = clack_str_clone(from->host);
        ClackString whole = clack_str_new();
        size_t keep = 0, path = 0;
        while (path < from->path.len && from->path.data[path] != '?') ++path;
        if (s == end) keep = from->path.len;
        else if (*s == '?') keep = path;
        else if (*s != '/') for (keep = path; keep && from->path.data[keep - 1] != '/';) --keep;
        clack_str_push_len(&whole, from->path.data, keep);
        clack_str_push_len(&whole, s, (size_t)(end - s));
        out->path = clean_path(whole.data, whole.len);
        clack_str_drop(&whole);
        return CURLE_OK;
    }
    if (end - s >= 2 && s[0] == '/' && s[1] == '/') s += 2;
    const char *stop = s, *at = NULL;
    while (stop < end && *stop != '/' && *stop != '?') { if (*stop == '@') at = stop; ++stop; }
    if (at) {
        const char *colon = memchr(s, ':', (size_t)(at - s));
        out->user = decoded(s, (size_t)((colon ? colon : at) - s));
        out->password = colon ? decoded(colon + 1, (size_t)(at - colon - 1)) : clack_str_new();
        out->has_user = true;
        s = at + 1;
    }
    const char *host = s;
    if (s < stop && *s == '[') { while (s < stop && *s != ']') ++s; if (s == stop) return CURLE_URL_MALFORMAT; ++s; }
    else while (s < stop && *s != ':') ++s;
    if (s == host) return CURLE_URL_MALFORMAT;
    out->host = clack_str_from_len(host, (size_t)(s - host));
    out->port = out->tls ? 443 : 80;
    if (s < stop) {
        long port = 0;
        if (*s != ':') return CURLE_URL_MALFORMAT;
        for (const char *d = s + 1; d < stop; ++d) { if (*d < '0' || *d > '9' || (port = port * 10 + *d - '0') > 65535) return CURLE_URL_MALFORMAT; }
        if (stop > s + 1) out->port = (int)port;
    }
    if (stop < end && *stop == '?') { ClackString p2 = clack_str_from_cstr("/"); clack_str_push_len(&p2, stop, (size_t)(end - stop)); out->path = clean_path(p2.data, p2.len); clack_str_drop(&p2); }
    else out->path = clean_path(stop, (size_t)(end - stop));
    return CURLE_OK;
}

/* ---- one step after the other ---- */
static void wire_drop(Wire *w) { if (!InterlockedDecrement(&w->refs)) { CloseHandle(w->ready); clack_free(w); } }
static void CALLBACK wire_told(HINTERNET h, DWORD_PTR of, DWORD what, void *info, DWORD n) {
    Wire *w = (Wire *)of;
    (void)h;
    if (!w) return;
    switch (what) {
    case WINHTTP_CALLBACK_STATUS_SENDING_REQUEST: w->connected = 1; InterlockedIncrement(&w->progress); return;
    case WINHTTP_CALLBACK_STATUS_REQUEST_SENT: case WINHTTP_CALLBACK_STATUS_RECEIVING_RESPONSE: case WINHTTP_CALLBACK_STATUS_RESPONSE_RECEIVED: InterlockedIncrement(&w->progress); return;
    case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR: w->error = ((WINHTTP_ASYNC_RESULT *)info)->dwError; if (!w->error) w->error = ERROR_WINHTTP_INTERNAL_ERROR; break;
    case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE: w->got = *(DWORD *)info; break;
    case WINHTTP_CALLBACK_STATUS_READ_COMPLETE: w->got = n; break;
    case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE: case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE: case WINHTTP_CALLBACK_STATUS_WRITE_COMPLETE: break;
    case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING: wire_drop(w); return;
    default: return;
    }
    SetEvent(w->ready);
}
static CURLcode code_of(DWORD e, CURLcode otherwise) {
    switch (e) {
    case ERROR_WINHTTP_TIMEOUT: return CURLE_OPERATION_TIMEDOUT;
    case ERROR_WINHTTP_NAME_NOT_RESOLVED: return CURLE_COULDNT_RESOLVE_HOST;
    case ERROR_WINHTTP_CANNOT_CONNECT: return CURLE_COULDNT_CONNECT;
    case ERROR_WINHTTP_INVALID_URL: return CURLE_URL_MALFORMAT;
    case ERROR_WINHTTP_UNRECOGNIZED_SCHEME: return CURLE_UNSUPPORTED_PROTOCOL;
    case ERROR_WINHTTP_INVALID_SERVER_RESPONSE: return CURLE_WEIRD_SERVER_REPLY;
    case ERROR_WINHTTP_CLIENT_AUTH_CERT_NEEDED: return CURLE_SSL_CERTPROBLEM;
    case ERROR_WINHTTP_SECURE_CHANNEL_ERROR: return CURLE_SSL_CONNECT_ERROR;
    case ERROR_WINHTTP_SECURE_FAILURE: case ERROR_WINHTTP_SECURE_CERT_DATE_INVALID: case ERROR_WINHTTP_SECURE_CERT_CN_INVALID: case ERROR_WINHTTP_SECURE_INVALID_CA:
    case ERROR_WINHTTP_SECURE_CERT_REV_FAILED: case ERROR_WINHTTP_SECURE_INVALID_CERT: case ERROR_WINHTTP_SECURE_CERT_REVOKED: case ERROR_WINHTTP_SECURE_CERT_WRONG_USAGE:
        return CURLE_PEER_FAILED_VERIFICATION;
    case ERROR_NOT_ENOUGH_MEMORY: case ERROR_OUTOFMEMORY: return CURLE_OUT_OF_MEMORY;
    default: return otherwise;
    }
}
/* Waits for what `begun` has started: for its end, a deadline, or the word to stop. */
static CURLcode await(CURL *c, BOOL begun, CURLcode otherwise) {
    Wire *w = c->wire;
    if (!begun && GetLastError() != ERROR_IO_PENDING) return code_of(GetLastError(), otherwise);
    int (*look)(void *, curl_off_t, curl_off_t, curl_off_t, curl_off_t) = c->number[CURLOPT_NOPROGRESS] ? NULL : (int (*)(void *, curl_off_t, curl_off_t, curl_off_t, curl_off_t))c->pointer[CURLOPT_XFERINFOFUNCTION];
    bool stoppable = clack_stoppable();
    for (;;) {
        int64_t now = (int64_t)GetTickCount64(), until = c->until;
        if (c->connect_until && !w->connected && (!until || c->connect_until < until)) until = c->connect_until;
        if (until && now >= until) return CURLE_OPERATION_TIMEDOUT;
        if (stoppable && (clack_stopped() || clack_stop_ops->giving_up())) { c->stopped = true; return CURLE_ABORTED_BY_CALLBACK; }
        /* WinHTTP buffers response headers until WinHttpReceiveResponse completes; wire progress notifications
         * still report request-sent and response-receive boundaries between write/read chunks. */
        if (look && look(c->pointer[CURLOPT_XFERINFODATA], 0, 0, 0, c->sent + (curl_off_t)InterlockedCompareExchange(&w->progress, 0, 0))) return CURLE_ABORTED_BY_CALLBACK;
        int64_t most = stoppable ? 10 : look ? 50 : 60000;
        if (until && until - now < most) most = until - now;
        if (stoppable) { int64_t left = clack_stop_ops->left_ms(); if (left >= 0 && left < most) most = left; }
        if (WaitForSingleObject(w->ready, (DWORD)most) == WAIT_OBJECT_0) break;
    }
    return w->error ? code_of(w->error, otherwise) : CURLE_OK;
}

/* ---- proxies: those of the environment as curl has them, else those of the system ---- */
static ClackString environment(const wchar_t *name) {
    wchar_t w[2048]; DWORD n = GetEnvironmentVariableW(name, w, 2048);
    return n && n < 2048 ? win_text(w, (int)n) : clack_str_new();
}
static bool goes_straight(ClackString host) {  /* no_proxy: names and what is below them, or `*` */
    ClackString list = environment(L"no_proxy");
    bool found = false;
    for (size_t i = 0; i < list.len && !found;) {
        size_t e = i;
        while (e < list.len && list.data[e] != ',' && list.data[e] != ' ') ++e;
        const char *one = list.data + i; size_t n = e - i;
        if (n && *one == '.') ++one, --n;
        found = n && ((n == 1 && *one == '*') || (n <= host.len && !_strnicmp(host.data + host.len - n, one, n) && (n == host.len || host.data[host.len - n - 1] == '.')));
        i = e + 1;
    }
    clack_str_drop(&list);
    return found;
}
static CURLcode session_open(CURL *c, const Address *a, HINTERNET *session, Address *proxy) {
    const char *agent = c->pointer[CURLOPT_USERAGENT], *own = c->pointer[CURLOPT_PROXY];
    DWORD how = WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY; wchar_t *through = NULL;
    if ((own && !*own) || goes_straight(a->host)) how = WINHTTP_ACCESS_TYPE_NO_PROXY;
    else {
        ClackString named = clack_str_new(), web = environment(L"REQUEST_METHOD");  /* in a CGI program HTTP_PROXY is a header of the visitor */
        if (a->tls || !web.len) { clack_str_drop(&named); named = environment(a->tls ? L"https_proxy" : L"http_proxy"); }
        if (!named.len) { clack_str_drop(&named); named = environment(L"all_proxy"); }
        clack_str_drop(&web);
        if (named.len) {
            CURLcode bad = address_of(named, NULL, CURLPROTO_HTTP, proxy);
            clack_str_drop(&named);
            if (bad) return CURLE_COULDNT_RESOLVE_PROXY;
            ClackString at = clack_str_fmt("%.*s:%d", (int)proxy->host.len, proxy->host.data, proxy->port);
            through = win_wider(at.data, at.len); how = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
            clack_str_drop(&at);
        } else clack_str_drop(&named);
    }
    wchar_t *name = agent ? win_wider(agent, strlen(agent)) : NULL;
    *session = WinHttpOpen(name, how, through, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC);
    clack_free(name); clack_free(through);
    return *session ? CURLE_OK : CURLE_FAILED_INIT;
}

/* ---- a request ---- */
static bool set_number(HINTERNET h, DWORD what, DWORD v) { return WinHttpSetOption(h, what, &v, sizeof v); }
static CURLcode header_put(HINTERNET h, const char *line, size_t n, bool only) {
    for (size_t i = 0; i < n; ++i) if ((unsigned char)line[i] > 126) return CURLE_BAD_FUNCTION_ARGUMENT;
    wchar_t *w = win_wider(line, n);
    bool ok = WinHttpAddRequestHeaders(h, w, (DWORD)n, WINHTTP_ADDREQ_FLAG_ADD | (only ? WINHTTP_ADDREQ_FLAG_REPLACE : 0));
    clack_free(w);
    return ok ? CURLE_OK : CURLE_FAILED_INIT;
}
static bool is_header(const char *line, const char *name) { size_t n = strlen(name); return !_strnicmp(line, name, n) && (line[n] == ':' || line[n] == ';'); }
static CURLcode headers_put(CURL *c, HINTERNET h, const Address *a, bool first_place) {
    bool accept = false, signed_ = false, type = !c->pointer[CURLOPT_POSTFIELDS];
    CURLcode r = CURLE_OK;
    for (struct curl_slist *l = c->pointer[CURLOPT_HTTPHEADER]; l && !r; l = l->next) {
        size_t n = strlen(l->data); bool who = is_header(l->data, "authorization");
        accept |= is_header(l->data, "accept"); type |= is_header(l->data, "content-type"); signed_ |= who;
        if ((who || is_header(l->data, "cookie")) && !first_place) continue;
        if (l->data[n - 1] == ':') continue;  /* "Name:" leaves out what curl would add by itself */
        ClackString line = clack_str_from_len(l->data, n);
        if (line.data[n - 1] == ';' && !strchr(l->data, ':')) line.data[n - 1] = ':';
        r = header_put(h, line.data, n, is_header(l->data, "host"));
        clack_str_drop(&line);
    }
    if (!r && !accept) r = header_put(h, "Accept: */*", 11, false);
    if (!r && !type) r = header_put(h, "Content-Type: application/x-www-form-urlencoded", 47, false);
    const char *bearer = c->pointer[CURLOPT_XOAUTH2_BEARER], *user = c->pointer[CURLOPT_USERNAME], *password = c->pointer[CURLOPT_PASSWORD];
    ClackString line = clack_str_new();
    if (first_place && bearer) { clack_str_push_cstr(&line, "Authorization: Bearer "); clack_str_push_cstr(&line, bearer); }
    else if ((first_place && user) || a->has_user) {
        ClackString both = a->has_user && !(first_place && user) ? clack_str_clone(a->user) : clack_str_from_cstr(user);
        clack_str_push_char(&both, ':');
        if (a->has_user && !(first_place && user)) clack_str_push_str(&both, a->password); else clack_str_push_cstr(&both, password ? password : "");
        ClackString text = clack_base64_encode((const uint8_t *)both.data, both.len);
        clack_str_push_cstr(&line, "Authorization: Basic "); clack_str_push_str(&line, text);
        clack_str_drop(&both); clack_str_drop(&text);
    }
    if (!r && line.len && !signed_) r = header_put(h, line.data, line.len, true);
    clack_str_drop(&line);
    return r;
}
/* An entry "host:port:address" of `resolve` for this place, or an empty text. */
static ClackString told_address(CURL *c, const Address *a) {
    for (struct curl_slist *l = c->pointer[CURLOPT_RESOLVE]; l; l = l->next) {
        const char *s = l->data + (*l->data == '+'), *p = *s == '[' ? strchr(s, ']') : s;
        const char *colon = p ? strchr(p, ':') : NULL, *next = colon ? strchr(colon + 1, ':') : NULL;
        if (!next || atoi(colon + 1) != a->port) continue;
        size_t n = (size_t)(colon - s);
        if (!(n == 1 && *s == '*') && (n != a->host.len || _strnicmp(s, a->host.data, n))) continue;
        return clack_str_from_len(next + 1, strcspn(next + 1, ","));
    }
    return clack_str_new();
}
static ClackString response_headers(HINTERNET h, DWORD what) {
    DWORD size = 0;
    WinHttpQueryHeaders(h, what, WINHTTP_HEADER_NAME_BY_INDEX, NULL, &size, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) return clack_str_new();
    wchar_t *w = clack_alloc(size + sizeof *w);
    ClackString out = WinHttpQueryHeaders(h, what, WINHTTP_HEADER_NAME_BY_INDEX, w, &size, WINHTTP_NO_HEADER_INDEX) ? win_text(w, (int)(size / sizeof *w)) : clack_str_new();
    clack_free(w);
    return out;
}
typedef size_t Receiver(char *, size_t, size_t, void *);
/* One request and its answer. `*next`: where a redirect leads that is to be followed. */
static CURLcode one_request(CURL *c, const Address *a, bool first_place, bool follow, ClackString *next) {
    HINTERNET session = NULL, connection = NULL, h = NULL;
    Address proxy = {0};
    ClackString told = told_address(c, a), text = clack_str_new();
    const char *body = c->pointer[CURLOPT_POSTFIELDS];
    const char *method = *c->method ? c->method : c->number[CURLOPT_NOBODY] ? "HEAD" : body ? "POST" : "GET";
    bool head = !strcmp(method, "HEAD");
    Wire *w = c->wire = clack_alloc(sizeof *w);
    memset(w, 0, offsetof(Wire, data)); w->refs = 1; w->ready = CreateEventW(NULL, FALSE, FALSE, NULL);
    CURLcode r = w->ready ? session_open(c, a, &session, &proxy) : CURLE_FAILED_INIT;
    if (r) goto done;
    r = CURLE_FAILED_INIT;
    if (!set_number(session, WINHTTP_OPTION_SECURE_PROTOCOLS, WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3) &&
        !set_number(session, WINHTTP_OPTION_SECURE_PROTOCOLS, WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2)) goto done;  /* before Windows 11 there is no 1.3 */
    long patience = c->number[CURLOPT_CONNECTTIMEOUT_MS] ? c->number[CURLOPT_CONNECTTIMEOUT_MS] : 300000;
    if (!WinHttpSetTimeouts(session, (int)patience, (int)patience, 0, 0)) goto done;
    c->connect_until = (int64_t)GetTickCount64() + patience;
    ClackString host = told.len && !a->tls ? told : a->host;
    wchar_t *wide = win_wider(host.data, host.len);
    connection = WinHttpConnect(session, wide, (INTERNET_PORT)a->port, 0);
    clack_free(wide);
    if (!connection) { r = code_of(GetLastError(), CURLE_URL_MALFORMAT); goto done; }
    wchar_t *path = win_wider(a->path.data, a->path.len), *verb = win_wider(method, strlen(method));
    h = WinHttpOpenRequest(connection, verb, path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                           WINHTTP_FLAG_ESCAPE_DISABLE | WINHTTP_FLAG_ESCAPE_DISABLE_QUERY | (a->tls ? WINHTTP_FLAG_SECURE : 0));
    clack_free(path); clack_free(verb);
    if (!h) { r = code_of(GetLastError(), CURLE_FAILED_INIT); goto done; }
    DWORD_PTR of = (DWORD_PTR)w;
    if (!WinHttpSetOption(h, WINHTTP_OPTION_CONTEXT_VALUE, &of, sizeof of)) goto done;
    if (WinHttpSetStatusCallback(h, wire_told, WINHTTP_CALLBACK_FLAG_ALL_NOTIFICATIONS, 0) == WINHTTP_INVALID_STATUS_CALLBACK) goto done;
    InterlockedIncrement(&w->refs);  /* the handle's, until HANDLE_CLOSING */
    /* Redirects are followed below. Nobody's name and password go out unasked. */
    if (!set_number(h, WINHTTP_OPTION_DISABLE_FEATURE, WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS | (proxy.has_user ? 0 : WINHTTP_DISABLE_AUTHENTICATION)) ||
        !set_number(h, WINHTTP_OPTION_AUTOLOGON_POLICY, WINHTTP_AUTOLOGON_SECURITY_LEVEL_HIGH)) goto done;
    if (a->tls) WinHttpSetOption(h, WINHTTP_OPTION_CLIENT_CERT_CONTEXT, WINHTTP_NO_CLIENT_CERT_CONTEXT, 0);  /* a server that would like a certificate of ours hears that there is none */
    if (proxy.has_user) {
        wchar_t *user = win_wider(proxy.user.data, proxy.user.len), *password = win_wider(proxy.password.data, proxy.password.len);
        bool ok = WinHttpSetCredentials(h, WINHTTP_AUTH_TARGET_PROXY, WINHTTP_AUTH_SCHEME_BASIC, user, password, NULL);
        clack_free(user); clack_free(password);
        if (!ok) goto done;
    }
    if (told.len && a->tls) {
        wchar_t *at = win_wider(told.data, told.len);
        bool ok = WinHttpSetOption(h, 203 /* WINHTTP_OPTION_RESOLUTION_HOSTNAME */, at, (DWORD)((wcslen(at) + 1) * sizeof *at));
        clack_free(at);
        if (!ok) { r = CURLE_NOT_BUILT_IN; goto done; }
    } else if (told.len) {
        text = clack_str_fmt(a->port == 80 ? "Host: %.*s" : "Host: %.*s:%d", (int)a->host.len, a->host.data, a->port);
        if ((r = header_put(h, text.data, text.len, true))) goto done;
        clack_str_drop(&text); text = clack_str_new();
    }
    if ((r = headers_put(c, h, a, first_place))) goto done;
    DWORD size = body ? (DWORD)c->body : 0;
    if (body && (uint64_t)c->body >= UINT32_MAX) {  /* more than the call's number can say */
        text = clack_str_fmt("Content-Length: %lld", (long long)c->body); size = WINHTTP_IGNORE_REQUEST_TOTAL_LENGTH;
        if ((r = header_put(h, text.data, text.len, true))) goto done;
        clack_str_drop(&text); text = clack_str_new();
    }
    c->sent = 0;
    if ((r = await(c, WinHttpSendRequest(h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, size, of), CURLE_SEND_ERROR))) goto done;
    w->connected = 1;
    for (curl_off_t sent = 0; body && sent < c->body;) {
        DWORD n = c->body - sent < (curl_off_t)sizeof w->data ? (DWORD)(c->body - sent) : (DWORD)sizeof w->data;
        memcpy(w->data, body + sent, n);
        if ((r = await(c, WinHttpWriteData(h, w->data, n, NULL), CURLE_SEND_ERROR))) goto done;
        sent += n;
        c->sent = sent;
    }
    if ((r = await(c, WinHttpReceiveResponse(h, NULL), CURLE_RECV_ERROR))) goto done;
    DWORD status = 0, room = sizeof status;
    if (!WinHttpQueryHeaders(h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &room, WINHTTP_NO_HEADER_INDEX)) { r = CURLE_WEIRD_SERVER_REPLY; goto done; }
    c->status = (long)status;
    text = response_headers(h, WINHTTP_QUERY_RAW_HEADERS_CRLF);
    Receiver *header = (Receiver *)c->pointer[CURLOPT_HEADERFUNCTION], *receive = (Receiver *)c->pointer[CURLOPT_WRITEFUNCTION];
    for (size_t i = 0; i < text.len;) {
        char *line = text.data + i, *nl = memchr(line, '\n', text.len - i);
        size_t n = nl ? (size_t)(nl - line) + 1 : text.len - i;
        if (header(line, 1, n, c->pointer[CURLOPT_HEADERDATA]) != n) { r = CURLE_WRITE_ERROR; goto done; }
        i += n;
    }
    /* As with curl, finish the header block before delivering any SSE events. */
    if (text.len && !clack_str_ends_with(text, LIT("\r\n\r\n")) && header("\r\n", 1, 2, c->pointer[CURLOPT_HEADERDATA]) != 2) { r = CURLE_WRITE_ERROR; goto done; }
    if (follow && status >= 300 && status < 400) {
        *next = response_headers(h, WINHTTP_QUERY_LOCATION);
        if (next->len) goto done;
    }
    ClackString said = response_headers(h, WINHTTP_QUERY_CONTENT_LENGTH);
    uint64_t want = said.len ? strtoull(said.data, NULL, 10) : 0, had = 0;
    clack_str_drop(&said);
    while (!head) {
        /* What is there, and not a full buffer: an event is passed on when it comes. */
        if ((r = await(c, WinHttpQueryDataAvailable(h, NULL), CURLE_RECV_ERROR))) goto done;
        DWORD n = w->got < sizeof w->data ? w->got : (DWORD)sizeof w->data;
        if (!n) break;
        if ((r = await(c, WinHttpReadData(h, w->data, n, NULL), CURLE_RECV_ERROR))) goto done;
        if (!w->got) break;
        had += w->got;
        if (receive(w->data, 1, w->got, c->pointer[CURLOPT_WRITEDATA]) != w->got) { r = CURLE_WRITE_ERROR; goto done; }
    }
    if (!head && had < want && status != 304) r = CURLE_PARTIAL_FILE;
done:
    if (h) WinHttpCloseHandle(h);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    if (w->ready) wire_drop(w); else clack_free(w);
    c->wire = NULL;
    clack_str_drop(&told); clack_str_drop(&text); address_drop(&proxy);
    return r;
}
static CURLcode curl_easy_perform(CURL *c) {
    Address first, now;
    CURLcode r = address_of((ClackString){c->pointer[CURLOPT_URL], strlen(c->pointer[CURLOPT_URL]), 0}, NULL, c->number[CURLOPT_PROTOCOLS], &first);
    long left = c->number[CURLOPT_MAXREDIRS];
    c->until = c->number[CURLOPT_TIMEOUT_MS] ? (int64_t)GetTickCount64() + c->number[CURLOPT_TIMEOUT_MS] : 0;
    if (r) { address_drop(&first); return r; }
    now = first;
    for (;;) {
        ClackString next = clack_str_new();
        r = one_request(c, &now, same_place(&first, &now), c->number[CURLOPT_FOLLOWLOCATION] != 0, &next);
        if (r || !next.len) { clack_str_drop(&next); break; }
        if (left-- <= 0) { clack_str_drop(&next); r = CURLE_TOO_MANY_REDIRECTS; break; }
        if ((c->status == 301 || c->status == 302) && c->pointer[CURLOPT_POSTFIELDS]) curl_easy_setopt(c, CURLOPT_HTTPGET, 1L);
        Address to;
        r = address_of(next, &now, c->number[CURLOPT_REDIR_PROTOCOLS], &to);
        clack_str_drop(&next);
        if (now.host.data != first.host.data) address_drop(&now);
        now = to;
        if (r) break;
    }
    if (now.host.data != first.host.data) address_drop(&now);
    address_drop(&first);
    return r;
}

/* ---- the file of a download, by a path in UTF-8 ---- */
static FILE *part_open(char *path) {  /* ends in XXXXXX, which is filled in */
    char *x = path + strlen(path) - 6;
    for (int tries = 0; tries < 100; ++tries) {
        unsigned char r[6];
        if (BCryptGenRandom(NULL, r, sizeof r, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) return NULL;
        for (int i = 0; i < 6; ++i) x[i] = "abcdefghijklmnopqrstuvwxyz234567"[r[i] & 31];
        wchar_t *w = win_path((ClackString){path, strlen(path), 0});
        HANDLE h = CreateFileW(w, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        DWORD e = GetLastError();
        clack_free(w);
        if (h == INVALID_HANDLE_VALUE) { if (e == ERROR_FILE_EXISTS) continue; return NULL; }
        int fd = _open_osfhandle((intptr_t)h, _O_BINARY);
        if (fd < 0) { CloseHandle(h); return NULL; }
        return _fdopen(fd, "wb");
    }
    return NULL;
}
static int part_remove(const char *path) { wchar_t *w = win_path((ClackString){(char *)path, strlen(path), 0}); bool ok = DeleteFileW(w); clack_free(w); return ok ? 0 : -1; }
static int part_keep(const char *part, const char *to) {
    ClackString why = {0}, from = {(char *)part, strlen(part), 0}, place = {(char *)to, strlen(to), 0};
    bool ok = clack_fs_rename(from, place, &why);
    clack_str_drop(&why);
    return ok ? 0 : -1;
}
