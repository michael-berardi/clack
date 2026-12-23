#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
int main(void) {
    int64_t total = 0;
    for (int round = 0; round < 10; round++) {
        int64_t *d = NULL; size_t len = 0, cap = 0;
        for (int64_t i = 0; i < 10000000; i++) {
            if (len == cap) { cap = cap ? cap * 2 : 4; d = realloc(d, cap * 8); }
            d[len++] = i;
        }
        total += d[len - 1] + (int64_t)len;
        free(d);
    }
    printf("total=%lld\n", (long long)total);
    return 0;
}
