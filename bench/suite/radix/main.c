#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
static void restore(const uint64_t *input, uint64_t *rows, uint64_t *out, size_t *pos, size_t n, size_t side) {
    size_t i, at = 0;
    for (i = 0; i < side; i++) pos[i] = 0;
    for (i = 0; i < n; i++) pos[input[i] >> 34]++;
    for (i = 0; i < side; i++) { size_t size = pos[i]; pos[i] = at; at += size; }
    for (i = 0; i < n; i++) { uint64_t px = input[i]; rows[pos[px >> 34]++] = px; }
    for (size_t start = 0; start < n; start += side) {
        for (i = 0; i < side; i++) pos[i] = 0;
        for (i = start; i < start + side; i++) pos[(rows[i] >> 24) & 1023]++;
        at = start;
        for (i = 0; i < side; i++) { size_t size = pos[i]; pos[i] = at; at += size; }
        for (i = start; i < start + side; i++) { uint64_t px = rows[i]; out[pos[(px >> 24) & 1023]++] = px; }
    }
}
int main(void) {
    size_t side = 1000, n = side * side;
    uint64_t *input = malloc(n * 8), *rows = calloc(n, 8), *out = calloc(n, 8);
    size_t *pos = calloc(side, sizeof *pos);
    for (size_t i = 0; i < n; i++) input[i] = (uint64_t)(i / side) * 17179869184u + (uint64_t)(i % side) * 16777216u + ((uint64_t)i * 7919) % 16777216u;
    uint64_t x = 42;
    for (size_t i = n - 1; i > 0; i--) {
        x = (x * 1103515245 + 12345) % 2147483648u;
        size_t j = (size_t)(x % (i + 1));
        uint64_t t = input[i]; input[i] = input[j]; input[j] = t;
    }
    uint64_t check = 0;
    for (size_t round = 0; round < 60; round++) { restore(input, rows, out, pos, n, side); check += out[round * 1000 + 7] % 16777216u; }
    int sorted = 1;
    for (size_t i = 1; i < n; i++) if (out[i - 1] >= out[i]) sorted = 0;
    printf("sorted=%s check=%llu\n", sorted ? "true" : "false", (unsigned long long)check);
    free(input); free(rows); free(out); free(pos);
    return 0;
}
