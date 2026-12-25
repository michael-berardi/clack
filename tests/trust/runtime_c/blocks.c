/* Small blocks from many threads at once, given back by another one than took them: none is handed out twice, and none is lost. */
#include "clack_rt.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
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
/* What an ended thread left is given back by threads that never took a block themselves, while another one takes it over. */
enum { LEFT = 16000, BACK = 4 };
static void *left[LEFT]; static int go;
static void *leaves(void *arg) { for (int i = 0; i < LEFT; ++i) left[i] = clack_alloc(32); return arg; }
static void *gives_back(void *arg) { while (!__atomic_load_n(&go, __ATOMIC_ACQUIRE)) {} for (size_t i = (size_t)arg; i < LEFT; i += BACK) clack_free(left[i]); return NULL; }
static void *takes_over(void *arg) {
    static long *mine[4000];
    while (!__atomic_load_n(&go, __ATOMIC_ACQUIRE)) {}
    for (int again = 0; again < 6; ++again) {
        for (long i = 0; i < 4000; ++i) { mine[i] = clack_alloc(32); mine[i][0] = mine[i][1] = i; }
        for (long i = 0; i < 4000; ++i) { assert(mine[i][0] == i && mine[i][1] == i); clack_free(mine[i]); }
    }
    return arg;
}
static void *one_of_each(void *arg) { for (size_t i = 0; i < 64; ++i) left[i] = clack_alloc((i + 1) * 16); return arg; }
int main(void) {
    for (int round = 0; round < 60; ++round) {
        pthread_t t, b[BACK], o; __atomic_store_n(&go, 0, __ATOMIC_RELEASE);
        pthread_create(&t, NULL, leaves, NULL); pthread_join(t, NULL);
        for (size_t i = 0; i < BACK; ++i) pthread_create(&b[i], NULL, gives_back, (void *)i);
        pthread_create(&o, NULL, takes_over, NULL); __atomic_store_n(&go, 1, __ATOMIC_RELEASE);
        for (int i = 0; i < BACK; ++i) pthread_join(b[i], NULL);
        pthread_join(o, NULL);
    }
    struct rusage before, after; getrusage(RUSAGE_SELF, &before);
    for (int round = 0; round < 1500; ++round) { pthread_t t; pthread_create(&t, NULL, one_of_each, NULL); pthread_join(t, NULL); for (int i = 0; i < 64; ++i) clack_free(left[i]); }
    getrusage(RUSAGE_SELF, &after);
#ifdef __APPLE__
    long grown = (after.ru_maxrss - before.ru_maxrss) / 1024;
#else
    long grown = after.ru_maxrss - before.ru_maxrss;
#endif
    if (grown > 200000) { printf("pages of ended threads are not used again: %ld KB more\n", grown); return 1; }
    for (int again = 0; again < 3; ++again) {
        pthread_t t[THREADS];
        for (uintptr_t i = 0; i < THREADS; ++i) pthread_create(&t[i], NULL, run, (void *)i);
        for (int i = 0; i < THREADS; ++i) pthread_join(t[i], NULL);
    }
    for (int i = 0; i < PLACES; ++i) if (place[i]) clack_free(place[i]);
    puts("ok"); return 0;
}
