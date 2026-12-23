#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
static int cmp(const void *x, const void *y) { return strcmp(*(char *const *)x, *(char *const *)y); }
int main(void) {
    size_t n = 500000;
    char **keys = malloc(n * sizeof(char *));
    int64_t x = 7;
    for (size_t i = 0; i < n; i++) {
        x = (x * 1103515245 + 12345) % 2147483648;
        keys[i] = malloc(24);
        snprintf(keys[i], 24, "k%lld", (long long)x);
    }
    qsort(keys, n, sizeof(char *), cmp);
    bool sorted = true; int64_t check = 0;
    for (size_t i = 1; i < n; i++) if (strcmp(keys[i], keys[i - 1]) < 0) sorted = false;
    for (size_t i = 0; i < n; i += 1000) check += (int64_t)strlen(keys[i]) * (int64_t)(i % 97);
    printf("sorted=%s first=%s last=%s check=%lld\n", sorted ? "true" : "false", keys[0], keys[n - 1], (long long)check);
    for (size_t i = 0; i < n; i++) free(keys[i]);
    free(keys);
    return 0;
}
