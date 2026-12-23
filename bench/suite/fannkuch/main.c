#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
int main(void) {
    size_t n = 10;
    int64_t *perm1 = malloc(n * 8), *perm = malloc(n * 8), *count = malloc(n * 8);
    for (size_t i = 0; i < n; i++) { perm1[i] = (int64_t)i; perm[i] = 0; count[i] = 0; }
    int64_t max_flips = 0, checksum = 0, perm_count = 0;
    size_t r = n;
    for (;;) {
        while (r != 1) { count[r - 1] = (int64_t)r; r--; }
        for (size_t i = 0; i < n; i++) perm[i] = perm1[i];
        int64_t flips = 0;
        int64_t k = perm[0];
        while (k != 0) {
            size_t lo = 0, hi = (size_t)k;
            while (lo < hi) { int64_t t = perm[lo]; perm[lo] = perm[hi]; perm[hi] = t; lo++; hi--; }
            flips++;
            k = perm[0];
        }
        if (flips > max_flips) max_flips = flips;
        if (perm_count % 2 == 0) checksum += flips; else checksum -= flips;
        for (;;) {
            if (r == n) {
                printf("%lld\n", (long long)checksum);
                printf("Pfannkuchen(%zu) = %lld\n", n, (long long)max_flips);
                return 0;
            }
            int64_t p0 = perm1[0];
            for (size_t i = 0; i < r; i++) perm1[i] = perm1[i + 1];
            perm1[r] = p0;
            count[r]--;
            if (count[r] > 0) break;
            r++;
        }
        perm_count++;
    }
}
