/* Small blocks from many threads at once, given back by another one than took them: none is handed out twice, and none is lost. */
#include "clack_rt.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
enum { THREADS = 8, PLACES = 4096, ROUNDS = 200000 };
static unsigned char *place[PLACES];
static void *run(void *arg) {
    uint64_t r = 88172645463325252ull * (2 * (uintptr_t)arg + 1);
    for (int i = 0; i < ROUNDS; ++i) {
        r ^= r << 13; r ^= r >> 7; r ^= r << 17;
        size_t n = 3 + r % (r % 50 ? 200 : 3000); unsigned char *p = clack_alloc(n);
        assert(!((uintptr_t)p % 16)); p[0] = (unsigned char)n; p[1] = (unsigned char)(n >> 8); memset(p + 2, (int)(n * 7 & 255), n - 2);
        if (r % 5 == 0) { size_t m = 3 + n * 2 % 1500; p = clack_realloc(p, m); size_t k = n < m ? n : m; for (size_t q = 2; q < k; ++q) assert(p[q] == (n * 7 & 255)); n = m; p[0] = (unsigned char)n; p[1] = (unsigned char)(n >> 8); memset(p + 2, (int)(n * 7 & 255), n - 2); }
        p = __atomic_exchange_n(&place[(r >> 20) % PLACES], p, __ATOMIC_ACQ_REL);
        if (!p) continue;
        n = p[0] | (size_t)p[1] << 8; for (size_t q = 2; q < n; ++q) assert(p[q] == (n * 7 & 255));
        memset(p, 0xEE, n); clack_free(p);
    }
    return NULL;
}
int main(void) {
    for (int again = 0; again < 3; ++again) {
        pthread_t t[THREADS];
        for (uintptr_t i = 0; i < THREADS; ++i) pthread_create(&t[i], NULL, run, (void *)i);
        for (int i = 0; i < THREADS; ++i) pthread_join(t[i], NULL);
    }
    for (int i = 0; i < PLACES; ++i) if (place[i]) clack_free(place[i]);
    puts("ok"); return 0;
}
