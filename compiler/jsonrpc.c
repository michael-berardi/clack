/* JSON as far as an editor needs it, and messages behind a `Content-Length`. Everything that is read belongs to an arena. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "lsp.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#ifndef _WIN32
#include <poll.h>
#include <unistd.h>
#endif

typedef struct In { Arena *a; const char *at, *end; int deep; } In;
static void space(In *in) { while (in->at < in->end && (*in->at == ' ' || *in->at == '\n' || *in->at == '\r' || *in->at == '\t')) ++in->at; }
static int hex4(In *in) {
    int v = 0;
    if (in->end - in->at < 4) return -1;
    for (int i = 0; i < 4; ++i) { int c = (unsigned char)*in->at++; if (!isxdigit(c)) return -1; v = v * 16 + (isdigit(c) ? c - '0' : (c | 32) - 'a' + 10); }
    return v;
}
static void utf8(StrBuf *b, uint32_t c) {
    if (c < 0x80) sb_push_char(b, (char)c);
    else if (c < 0x800) { sb_push_char(b, (char)(0xc0 | c >> 6)); sb_push_char(b, (char)(0x80 | (c & 63))); }
    else if (c < 0x10000) { sb_push_char(b, (char)(0xe0 | c >> 12)); sb_push_char(b, (char)(0x80 | (c >> 6 & 63))); sb_push_char(b, (char)(0x80 | (c & 63))); }
    else { sb_push_char(b, (char)(0xf0 | c >> 18)); sb_push_char(b, (char)(0x80 | (c >> 12 & 63))); sb_push_char(b, (char)(0x80 | (c >> 6 & 63))); sb_push_char(b, (char)(0x80 | (c & 63))); }
}
static bool string(In *in, char **text, size_t *len) {
    if (in->at >= in->end || *in->at != '"') return false;
    const char *from = ++in->at;
    while (in->at < in->end && *in->at != '"' && *in->at != '\\' && (unsigned char)*in->at >= 32) ++in->at;
    if (in->at < in->end && *in->at == '"') { *len = (size_t)(in->at++ - from); *text = arena_strndup(in->a, from, *len); return true; }
    StrBuf b = {0}; bool ok = false;
    sb_push_len(&b, from, (size_t)(in->at - from));
    while (in->at < in->end) {
        char c = *in->at++;
        if (c == '"') { ok = true; break; }
        if ((unsigned char)c < 32) break;
        if (c != '\\') { sb_push_char(&b, c); continue; }
        if (in->at >= in->end) break;
        c = *in->at++;
        const char *plain = strchr("\"\\/", c), *escapes = "bfnrt", *is = strchr(escapes, c);
        if (plain && c) sb_push_char(&b, c);
        else if (is && c) sb_push_char(&b, "\b\f\n\r\t"[is - escapes]);
        else if (c == 'u') {
            int one = hex4(in); if (one < 0) break;
            uint32_t v = (uint32_t)one;
            if (v >= 0xd800 && v < 0xdc00 && in->end - in->at >= 6 && in->at[0] == '\\' && in->at[1] == 'u') {
                in->at += 2; int two = hex4(in); if (two < 0) break;
                v = two >= 0xdc00 && two < 0xe000 ? 0x10000 + ((v - 0xd800) << 10) + ((uint32_t)two - 0xdc00) : 0xfffd;
            } else if (v >= 0xd800 && v < 0xe000) v = 0xfffd;
            utf8(&b, v);
        } else break;
    }
    if (ok) { *len = b.len; *text = arena_strndup(in->a, b.data ? b.data : "", b.len); }
    sb_free(&b); return ok;
}
static Js *value(In *in) {
    if (++in->deep > 200) return NULL;
    space(in); if (in->at >= in->end) return NULL;
    Js *v = arena_alloc(in->a, sizeof(*v)); char c = *in->at;
    if (c == '"') { v->kind = JS_STRING; if (!string(in, &v->text, &v->len)) return NULL; }
    else if (c == '{' || c == '[') {
        char close = c == '{' ? '}' : ']'; Js **to = &v->first; ++in->at; v->kind = c == '{' ? JS_OBJECT : JS_ARRAY;
        space(in);
        if (in->at < in->end && *in->at == close) ++in->at;
        else for (;;) {
            char *key = NULL; size_t n;
            space(in);
            if (close == '}') { if (!string(in, &key, &n)) return NULL; space(in); if (in->at >= in->end || *in->at++ != ':') return NULL; }
            Js *one = value(in); if (!one) return NULL;
            one->key = key; *to = one; to = &one->next;
            space(in); if (in->at >= in->end) return NULL;
            char next = *in->at++;
            if (next == close) break;
            if (next != ',') return NULL;
        }
    } else if (in->end - in->at >= 4 && !memcmp(in->at, "true", 4)) { v->kind = JS_BOOL; v->yes = true; in->at += 4; }
    else if (in->end - in->at >= 5 && !memcmp(in->at, "false", 5)) { v->kind = JS_BOOL; in->at += 5; }
    else if (in->end - in->at >= 4 && !memcmp(in->at, "null", 4)) in->at += 4;
    else if (c == '-' || isdigit((unsigned char)c)) {
        char room[64]; size_t n = 0;
        while (in->at < in->end && n + 1 < sizeof(room) && strchr("+-.eE0123456789", *in->at) && *in->at) room[n++] = *in->at++;
        room[n] = 0; char *end; v->kind = JS_NUMBER; v->number = strtod(room, &end); if (*end || end == room) return NULL;
    } else return NULL;
    --in->deep; return v;
}
Js *js_read(Arena *a, const char *text, size_t len) {
    In in = {a, text, text + len, 0}; Js *v = value(&in);
    if (v) { space(&in); if (in.at != in.end) return NULL; }
    return v;
}
const Js *js_get(const Js *of, const char *path) {
    while (of && *path) {
        size_t n = strcspn(path, "."); const Js *in = of->kind == JS_OBJECT ? of->first : NULL;
        while (in && !(strlen(in->key) == n && !memcmp(in->key, path, n))) in = in->next;
        of = in; path += n; if (*path) ++path;
    }
    return of;
}
const char *js_text(const Js *of, const char *path) { const Js *v = js_get(of, path); return v && v->kind == JS_STRING ? v->text : NULL; }
int64_t js_int(const Js *of, const char *path, int64_t otherwise) {
    const Js *v = js_get(of, path);
    return v && v->kind == JS_NUMBER && v->number > -9e15 && v->number < 9e15 ? (int64_t)v->number : otherwise;
}
bool js_yes(const Js *of, const char *path) { const Js *v = js_get(of, path); return v && v->kind == JS_BOOL && v->yes; }

void js_put(StrBuf *out, const char *s, size_t n) {
    sb_push_char(out, '"');
    for (size_t i = 0; i < n; ) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') { sb_push_char(out, '\\'); sb_push_char(out, (char)c); ++i; }
        else if (c == '\n') { sb_push_str(out, "\\n"); ++i; }
        else if (c == '\t') { sb_push_str(out, "\\t"); ++i; }
        else if (c < 32 || c == 127) { sb_printf(out, "\\u%04x", c); ++i; }
        else if (c < 128) { size_t from = i; while (i < n && (unsigned char)s[i] < 127 && (unsigned char)s[i] >= 32 && s[i] != '"' && s[i] != '\\') ++i; sb_push_len(out, s + from, i - from); }
        else {
            size_t more = c < 0xc2 || c > 0xf4 ? 0 : c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3, k = 0;
            while (k < more && i + 1 + k < n && ((unsigned char)s[i + 1 + k] & 0xc0) == 0x80) ++k;
            bool ok = more && k == more;
            if (ok && more == 2) { unsigned char d = (unsigned char)s[i + 1]; ok = !(c == 0xe0 && d < 0xa0) && !(c == 0xed && d >= 0xa0); }
            if (ok && more == 3) { unsigned char d = (unsigned char)s[i + 1]; ok = !(c == 0xf0 && d < 0x90) && !(c == 0xf4 && d >= 0x90); }
            if (ok) { sb_push_len(out, s + i, more + 1); i += more + 1; } else { sb_push_str(out, "\\ufffd"); ++i; }
        }
    }
    sb_push_char(out, '"');
}
void js_str(StrBuf *out, const char *s) { js_put(out, s ? s : "", s ? strlen(s) : 0); }
void js_write(StrBuf *out, const Js *v) {
    if (!v) { sb_push_str(out, "null"); return; }
    switch (v->kind) {
    case JS_NULL: sb_push_str(out, "null"); return;
    case JS_BOOL: sb_push_str(out, v->yes ? "true" : "false"); return;
    case JS_NUMBER: if (v->number == floor(v->number) && fabs(v->number) < 9e15) sb_printf(out, "%lld", (long long)v->number); else sb_printf(out, "%.17g", v->number); return;
    case JS_STRING: js_put(out, v->text, v->len); return;
    case JS_ARRAY: case JS_OBJECT:
        sb_push_char(out, v->kind == JS_ARRAY ? '[' : '{');
        for (const Js *i = v->first; i; i = i->next) { if (i != v->first) sb_push_char(out, ','); if (i->key) { js_str(out, i->key); sb_push_char(out, ':'); } js_write(out, i); }
        sb_push_char(out, v->kind == JS_ARRAY ? ']' : '}');
    }
}

/* ---- messages ---- */
enum { MOST_HEAD = 8192, MOST_BODY = 1 << 28 };
char *rpc_take(StrBuf *in, size_t *len, bool *broken) {
    size_t at = 0; long long body = -1; bool ended = false;
    while (!ended) {
        const char *end = in->len > at ? memchr(in->data + at, '\n', in->len - at) : NULL;
        if (!end) { if (in->len - at > MOST_HEAD) *broken = true; return NULL; }
        size_t n = (size_t)(end - in->data) - at, line = at; at += n + 1;
        if (n && in->data[line + n - 1] == '\r') --n;
        if (!n) { if (body >= 0) ended = true; else if (at > MOST_HEAD) { *broken = true; return NULL; } continue; }
        static const char name[] = "content-length:"; size_t k = 0;
        while (k < sizeof(name) - 1 && k < n && tolower((unsigned char)in->data[line + k]) == name[k]) ++k;
        if (k == sizeof(name) - 1) {
            while (k < n && in->data[line + k] == ' ') ++k;
            body = 0; size_t digits = 0;
            while (k < n && isdigit((unsigned char)in->data[line + k]) && body <= MOST_BODY) { body = body * 10 + (in->data[line + k++] - '0'); ++digits; }
            if (!digits || k != n || body > MOST_BODY) { *broken = true; return NULL; }
        }
        if (at > MOST_HEAD) { *broken = true; return NULL; }
    }
    if (in->len - at < (size_t)body) return NULL;
    char *text = malloc((size_t)body + 1); if (!text) { *broken = true; return NULL; }
    memcpy(text, in->data + at, (size_t)body); text[body] = 0; *len = (size_t)body;
    in->len -= at + (size_t)body; memmove(in->data, in->data + at + (size_t)body, in->len);
    return text;
}
void rpc_send(int fd, const char *body, size_t len) {
#ifndef _WIN32
    char head[64]; int n = snprintf(head, sizeof(head), "Content-Length: %zu\r\n\r\n", len);
    const char *part[] = {head, body}; size_t size[] = {(size_t)n, len};
    for (int i = 0; i < 2; ++i) for (size_t at = 0; at < size[i]; ) {
        ssize_t did = write(fd, part[i] + at, size[i] - at);
        if (did < 0 && errno == EINTR) continue;
        if (did < 0 && errno == EAGAIN) { struct pollfd p = {fd, POLLOUT, 0}; poll(&p, 1, -1); continue; }
        if (did <= 0) return;  /* the editor is gone: reading says so, too */
        at += (size_t)did;
    }
#endif
}
