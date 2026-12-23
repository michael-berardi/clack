#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
static void insertion(int64_t *a, size_t lo, size_t hi) {
    for (size_t i = lo + 1; i < hi; i++) {
        int64_t x = a[i]; size_t j = i;
        while (j > lo && a[j - 1] > x) { a[j] = a[j - 1]; j--; }
        a[j] = x;
    }
}
static void msort(int64_t *a, int64_t *t, size_t lo, size_t hi) {
    if (hi - lo <= 16) { insertion(a, lo, hi); return; }
    size_t mid = lo + (hi - lo) / 2;
    msort(a, t, lo, mid);
    msort(a, t, mid, hi);
    if (a[mid - 1] <= a[mid]) return;
    for (size_t i = lo; i < hi; i++) t[i] = a[i];
    size_t i = lo, j = mid, k = lo;
    while (i < mid && j < hi) { if (t[j] < t[i]) a[k] = t[j++]; else a[k] = t[i++]; k++; }
    while (i < mid) a[k++] = t[i++];
    while (j < hi) a[k++] = t[j++];
}
int main(void) {
    size_t n = 5000000;
    int64_t *a = malloc(n * 8), *t = malloc(n * 8);
    int64_t x = 42;
    for (size_t i = 0; i < n; i++) {
        x = (x * 1103515245 + 12345) % 2147483648; int64_t hi = x;
        x = (x * 1103515245 + 12345) % 2147483648;
        a[i] = hi * 2147483648 + x; t[i] = 0;
    }
    msort(a, t, 0, n);
    bool sorted = true; int64_t check = 0;
    for (size_t i = 1; i < n; i++) if (a[i - 1] > a[i]) sorted = false;
    for (size_t i = 0; i < n; i += 1000) check += a[i] % 1000003;
    printf("sorted=%s first=%lld last=%lld check=%lld\n", sorted ? "true" : "false", (long long)a[0], (long long)a[n - 1], (long long)check);
    free(a); free(t);
    return 0;
}
