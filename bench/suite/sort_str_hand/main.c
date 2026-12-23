#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
static char **keys;
static bool less(int64_t x, int64_t y) { return strcmp(keys[x], keys[y]) < 0; }
static void insertion(int64_t *a, size_t lo, size_t hi) {
    for (size_t i = lo + 1; i < hi; i++) {
        int64_t x = a[i]; size_t j = i;
        while (j > lo && less(x, a[j - 1])) { a[j] = a[j - 1]; j--; }
        a[j] = x;
    }
}
static void msort(int64_t *a, int64_t *t, size_t lo, size_t hi) {
    if (hi - lo <= 16) { insertion(a, lo, hi); return; }
    size_t mid = lo + (hi - lo) / 2;
    msort(a, t, lo, mid);
    msort(a, t, mid, hi);
    if (!less(a[mid], a[mid - 1])) return;
    for (size_t i = lo; i < hi; i++) t[i] = a[i];
    size_t i = lo, j = mid, k = lo;
    while (i < mid && j < hi) { if (less(t[j], t[i])) a[k] = t[j++]; else a[k] = t[i++]; k++; }
    while (i < mid) a[k++] = t[i++];
    while (j < hi) a[k++] = t[j++];
}
int main(void) {
    size_t n = 500000;
    keys = malloc(n * sizeof(char *));
    int64_t *a = malloc(n * 8), *t = malloc(n * 8);
    int64_t x = 7;
    for (size_t i = 0; i < n; i++) {
        x = (x * 1103515245 + 12345) % 2147483648;
        keys[i] = malloc(24);
        snprintf(keys[i], 24, "k%lld", (long long)x);
        a[i] = (int64_t)i; t[i] = 0;
    }
    msort(a, t, 0, n);
    bool sorted = true; int64_t check = 0;
    for (size_t i = 1; i < n; i++) if (less(a[i], a[i - 1])) sorted = false;
    for (size_t i = 0; i < n; i += 1000) check += (int64_t)strlen(keys[a[i]]) * (int64_t)(i % 97);
    printf("sorted=%s first=%s last=%s check=%lld\n", sorted ? "true" : "false", keys[a[0]], keys[a[n - 1]], (long long)check);
    for (size_t i = 0; i < n; i++) free(keys[i]);
    free(keys); free(a); free(t);
    return 0;
}
