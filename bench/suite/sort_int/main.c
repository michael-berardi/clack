#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
static int cmp(const void *x, const void *y) { int64_t a = *(const int64_t *)x, b = *(const int64_t *)y; return (a > b) - (a < b); }
int main(void) {
    size_t n = 5000000;
    int64_t *a = malloc(n * 8), *t = malloc(n * 8);
    int64_t x = 42;
    for (size_t i = 0; i < n; i++) {
        x = (x * 1103515245 + 12345) % 2147483648; int64_t hi = x;
        x = (x * 1103515245 + 12345) % 2147483648;
        a[i] = hi * 2147483648 + x; t[i] = 0;
    }
    qsort(a, n, sizeof(int64_t), cmp);
    bool sorted = true; int64_t check = 0;
    for (size_t i = 1; i < n; i++) if (a[i - 1] > a[i]) sorted = false;
    for (size_t i = 0; i < n; i += 1000) check += a[i] % 1000003;
    printf("sorted=%s first=%lld last=%lld check=%lld\n", sorted ? "true" : "false", (long long)a[0], (long long)a[n - 1], (long long)check);
    free(a); free(t);
    return 0;
}
