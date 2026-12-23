#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { char *d; size_t len, cap; } Str;
static void push(Str *s, const char *p, size_t n) {
    if (s->len + n + 1 > s->cap) { s->cap = (s->cap ? s->cap * 2 : 16); while (s->cap < s->len + n + 1) s->cap *= 2; s->d = realloc(s->d, s->cap); }
    memcpy(s->d + s->len, p, n); s->len += n; s->d[s->len] = 0;
}
typedef struct { const char *p; size_t n; } Span;
typedef struct { Span *d; size_t len, cap; } Spans;
static void sp_push(Spans *v, Span x) {
    if (v->len == v->cap) { v->cap = v->cap ? v->cap * 2 : 8; v->d = realloc(v->d, v->cap * sizeof(Span)); }
    v->d[v->len++] = x;
}
static Spans split(const char *p, size_t n, char sep) {
    Spans out = {0, 0, 0};
    const char *end = p + n, *start = p;
    for (;;) {
        const char *q = memchr(start, sep, (size_t)(end - start));
        if (!q) { sp_push(&out, (Span){start, (size_t)(end - start)}); break; }
        sp_push(&out, (Span){start, (size_t)(q - start)});
        start = q + 1;
    }
    return out;
}
int main(void) {
    Str text = {0, 0, 0};
    char buf[32];
    for (int i = 0; i < 340000; i++) {
        if (i > 0) push(&text, "\n", 1);
        for (int w = 0; w < 10; w++) {
            if (w > 0) push(&text, " ", 1);
            int n = snprintf(buf, sizeof buf, "wd%d", (i * 10 + w) % 977);
            push(&text, buf, (size_t)n);
        }
    }
    Spans lines = split(text.d, text.len, '\n');
    long long words = 0, bytes = 0;
    for (size_t l = 0; l < lines.len; l++) {
        Spans parts = split(lines.d[l].p, lines.d[l].n, ' ');
        words += (long long)parts.len;
        for (size_t p = 0; p < parts.len; p++) bytes += (long long)parts.d[p].n;
        free(parts.d);
    }
    printf("text=%zu lines=%zu words=%lld bytes=%lld\n", text.len, lines.len, words, bytes);
    free(lines.d); free(text.d);
    return 0;
}
