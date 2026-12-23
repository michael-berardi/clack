#include <stdio.h>
#include <stdlib.h>
#include <math.h>
static double eval_a(size_t i, size_t j) { size_t ij = i + j; return 1.0 / (double)(ij * (ij + 1) / 2 + i + 1); }
static void mul_av(const double *v, double *out, size_t n) {
    for (size_t i = 0; i < n; i++) { double s = 0.0; for (size_t j = 0; j < n; j++) s += eval_a(i, j) * v[j]; out[i] = s; }
}
static void mul_atv(const double *v, double *out, size_t n) {
    for (size_t i = 0; i < n; i++) { double s = 0.0; for (size_t j = 0; j < n; j++) s += eval_a(j, i) * v[j]; out[i] = s; }
}
static void mul_atav(const double *v, double *out, double *tmp, size_t n) { mul_av(v, tmp, n); mul_atv(tmp, out, n); }
int main(void) {
    size_t n = 3000;
    double *u = malloc(n * sizeof(double)), *v = malloc(n * sizeof(double)), *tmp = malloc(n * sizeof(double));
    for (size_t i = 0; i < n; i++) { u[i] = 1.0; v[i] = 0.0; tmp[i] = 0.0; }
    for (int k = 0; k < 10; k++) { mul_atav(u, v, tmp, n); mul_atav(v, u, tmp, n); }
    double vbv = 0.0, vv = 0.0;
    for (size_t i = 0; i < n; i++) { vbv += u[i] * v[i]; vv += v[i] * v[i]; }
    printf("%.9f\n", sqrt(vbv / vv));
    free(u); free(v); free(tmp);
    return 0;
}
