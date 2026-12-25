#include "clack_rt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static unsigned long long r = 88172645463325252ull;
static unsigned rnd(unsigned n) { r ^= r << 13; r ^= r >> 7; r ^= r << 17; return (unsigned)(r % n); }
static char *K[40000]; static long V[40000]; static int has[40000]; static int order[4000000], no;
int main(void) {
    for (int i = 0; i < 40000; ++i) { char b[80]; int n = snprintf(b, 80, "%0*d", i % 7 ? 1 + i % 20 : 1 + i % 60, i); K[i] = malloc((size_t)n + 1); memcpy(K[i], b, (size_t)n + 1); }
    for (int round = 0; round < 24; ++round) {
        size_t vs = round % 3 == 0 ? 8 : round % 3 == 1 ? 1 : 40; unsigned range = round % 4 == 0 ? 12 : round % 4 == 1 ? 300 : 40000;
        ClackMap m = clack_map_new(vs); memset(has, 0, sizeof has); size_t len = 0; no = 0; bool sorted = round % 5 == 0; if (sorted) clack_map_sort(&m);
        for (int i = 0; i < 200000; ++i) {
            unsigned k = rnd(range); ClackString key = {K[k], strlen(K[k]), 0}; long v[5] = {i & 127, i, i, i, i}; void *at = clack_map_get_raw(&m, key);
            assert(!at == !has[k]); if (at) assert(vs == 1 ? *(char *)at == V[k] : *(long *)at == V[k]);
            unsigned how = rnd(range < 100 ? 2 : (unsigned)(2 + round % 6));
            if (how) { if (!has[k]) { ++len; order[no++] = (int)k; if (rnd(2)) { void *p = clack_map_add_raw(&m, key, v); assert(p == clack_map_get_raw(&m, key)); } else clack_map_set_raw(&m, key, v); } else clack_map_set_raw(&m, key, v); has[k] = 1; V[k] = i & 127; }
            else { bool was = clack_map_remove(&m, key); assert(was == !!has[k]); if (was) { --len; for (int q = no - 1; q >= 0; --q) if (order[q] == (int)k) { if (no < 5000) memmove(order + q, order + q + 1, (size_t)(--no - q) * sizeof *order); else order[q] = -1; break; } } has[k] = 0; }
            assert(m.len == len); if (sorted && i % 5000 == 0) clack_map_sort(&m);
        }
        if (sorted) clack_map_sort(&m); 
        ClackVec keys = clack_map_keys(&m); assert(keys.len == len); int q = 0; for (size_t i = 0; i < keys.len; ++i) { ClackString s = ((ClackString *)keys.data)[i]; 
            if (sorted) { if (i) assert(clack_str_cmp(((ClackString *)keys.data)[i - 1], s) < 0); } else { while (order[q] < 0) ++q; assert(!strcmp(s.data, K[order[q++]])); } }
        for (size_t i = 0; i < keys.len; ++i) clack_str_drop((ClackString *)keys.data + i);
        clack_vec_drop(&keys); clack_map_drop(&m);
    }
    ClackMap wide = clack_map_new(16);  /* a value of 16 bytes, as an i128, stands where the processor may ask for it */
    for (int i = 0; i < 40; ++i) { char k[24]; int n = snprintf(k, sizeof k, "%.*d", 1 + i % 20, i); _Alignas(16) char v[16] = {(char)i}; clack_map_set_raw(&wide, (ClackString){k, (size_t)n, 0}, v); char *p = clack_map_get_raw(&wide, (ClackString){k, (size_t)n, 0}); assert(!((uintptr_t)p % 16) && *p == i); }
    clack_map_drop(&wide);
    puts("ok"); return 0;
}
