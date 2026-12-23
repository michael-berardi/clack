#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
static unsigned char *gen(int64_t seed, size_t n) {
    unsigned char *out = malloc(n);
    int64_t x = seed;
    for (size_t i = 0; i < n; i++) { x = (x * 1103515245 + 12345) % 2147483648; out[i] = (unsigned char)(97 + (x / 65536) % 4); }
    return out;
}
int main(void) {
    size_t n = 10000;
    unsigned char *a = gen(1, n), *b = gen(2, n);
    int64_t *prev = malloc((n + 1) * 8), *cur = malloc((n + 1) * 8);
    for (size_t j = 0; j <= n; j++) { prev[j] = (int64_t)j; cur[j] = 0; }
    for (size_t i = 1; i <= n; i++) {
        cur[0] = (int64_t)i;
        for (size_t j = 1; j <= n; j++) {
            int64_t cost = a[i - 1] == b[j - 1] ? 0 : 1;
            int64_t best = prev[j - 1] + cost;
            int64_t del = prev[j] + 1;
            if (del < best) best = del;
            int64_t ins = cur[j - 1] + 1;
            if (ins < best) best = ins;
            cur[j] = best;
        }
        for (size_t j = 0; j <= n; j++) prev[j] = cur[j];
    }
    printf("distance=%lld\n", (long long)prev[n]);
    free(a); free(b); free(prev); free(cur);
    return 0;
}
