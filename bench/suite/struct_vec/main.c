#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
typedef struct { int64_t a, b, c; } P;
typedef struct { P *d; size_t len, cap; } Vec;
static void push(Vec *v, P x) {
    if (v->len == v->cap) { v->cap = v->cap ? v->cap * 2 : 4; v->d = realloc(v->d, v->cap * sizeof(P)); }
    v->d[v->len++] = x;
}
int main(void) {
    size_t n = 10000000;
    int64_t total = 0;
    for (int r = 0; r < 3; r++) {
        Vec v = {0, 0, 0};
        for (size_t i = 0; i < n; i++) push(&v, (P){(int64_t)i, (int64_t)i * 2, (int64_t)(i % 7)});
        for (size_t i = 0; i < n; i++) { v.d[i].b = v.d[i].a + v.d[i].c; v.d[i].c += 1; }
        for (size_t i = 0; i < n; i++) total += v.d[i].a + v.d[i].b + v.d[i].c;
        free(v.d);
    }
    printf("total=%lld\n", (long long)total);
    return 0;
}
