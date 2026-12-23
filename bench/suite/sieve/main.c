#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
int main(void) {
    size_t n = 60000000;
    bool *p = malloc(n + 1);
    for (size_t i = 0; i < n + 1; i++) p[i] = true;
    p[0] = false; p[1] = false;
    for (size_t i = 2; i * i <= n; i++)
        if (p[i]) for (size_t j = i * i; j <= n; j += i) p[j] = false;
    long long count = 0;
    for (size_t k = 0; k < n + 1; k++) if (p[k]) count++;
    printf("primes=%lld\n", count);
    free(p);
    return 0;
}
