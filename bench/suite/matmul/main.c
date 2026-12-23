#include <stdio.h>
#include <stdlib.h>
int main(void) {
    size_t n = 800;
    double *a = malloc(n * n * 8), *b = malloc(n * n * 8), *c = malloc(n * n * 8);
    for (size_t i = 0; i < n; i++) for (size_t j = 0; j < n; j++) {
        a[i * n + j] = (double)((i + 2 * j) % 7);
        b[i * n + j] = (double)((3 * i + j) % 5);
        c[i * n + j] = 0.0;
    }
    for (size_t i = 0; i < n; i++)
        for (size_t k = 0; k < n; k++) {
            double aik = a[i * n + k];
            for (size_t j = 0; j < n; j++) c[i * n + j] += aik * b[k * n + j];
        }
    double sum = 0.0, tr = 0.0;
    for (size_t i = 0; i < n; i++) { tr += c[i * n + i]; for (size_t j = 0; j < n; j++) sum += c[i * n + j]; }
    printf("sum=%.1f trace=%.1f\n", sum, tr);
    free(a); free(b); free(c);
    return 0;
}
