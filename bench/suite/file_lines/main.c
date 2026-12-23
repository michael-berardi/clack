#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { char *d; size_t len, cap; } Str;
static void push(Str *s, const char *p, size_t n) {
    if (s->len + n + 1 > s->cap) { s->cap = (s->cap ? s->cap * 2 : 16); while (s->cap < s->len + n + 1) s->cap *= 2; s->d = realloc(s->d, s->cap); }
    memcpy(s->d + s->len, p, n); s->len += n; s->d[s->len] = 0;
}
int main(void) {
    Str text = {0, 0, 0};
    char buf[96];
    for (int i = 0; i < 1060000; i++) {
        if (i > 0) push(&text, "\n", 1);
        int n = snprintf(buf, sizeof buf, "line %d payload-abcdefghijklmnopqrstuvwxyz", i);
        push(&text, buf, (size_t)n);
    }
    size_t wrote = text.len;
    FILE *f = fopen("lines.tmp", "wb");
    if (!f || fwrite(text.d, 1, text.len, f) != text.len) { fprintf(stderr, "write failed\n"); return 1; }
    fclose(f);
    f = fopen("lines.tmp", "rb");
    if (!f) { fprintf(stderr, "open failed\n"); return 1; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    char *back = malloc((size_t)sz + 1);
    if (fread(back, 1, (size_t)sz, f) != (size_t)sz) { fprintf(stderr, "read failed\n"); return 1; }
    fclose(f);
    back[sz] = 0;
    long long lines = 0, total = 0;
    const char *start = back, *end = back + sz;
    for (;;) {
        const char *q = memchr(start, '\n', (size_t)(end - start));
        if (!q) { lines++; total += (long long)(end - start); break; }
        lines++; total += (long long)(q - start);
        start = q + 1;
    }
    remove("lines.tmp");
    printf("wrote=%zu lines=%lld sum=%lld\n", wrote, lines, total);
    free(back); free(text.d);
    return 0;
}
