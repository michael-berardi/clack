#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef struct { char *key; size_t klen; int64_t val; uint64_t hash; } Entry;
typedef struct { Entry *e; size_t cap, len; } Map;
static uint64_t hash_bytes(const char *p, size_t n) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= (unsigned char)p[i]; h *= 1099511628211ULL; }
    h ^= h >> 32; h *= 0x9E3779B97F4A7C15ULL; h ^= h >> 29;
    return h;
}
static void grow(Map *m) {
    size_t ncap = m->cap ? m->cap * 2 : 16;
    Entry *ne = calloc(ncap, sizeof(Entry));
    for (size_t i = 0; i < m->cap; i++) if (m->e[i].key) {
        size_t j = m->e[i].hash & (ncap - 1);
        while (ne[j].key) j = (j + 1) & (ncap - 1);
        ne[j] = m->e[i];
    }
    free(m->e); m->e = ne; m->cap = ncap;
}
/* increments the count of key (takes ownership of key) */
static void bump(Map *m, char *key, size_t klen) {
    if ((m->len + 1) * 4 > m->cap * 3) grow(m);
    uint64_t h = hash_bytes(key, klen);
    size_t j = h & (m->cap - 1);
    while (m->e[j].key) {
        if (m->e[j].hash == h && m->e[j].klen == klen && memcmp(m->e[j].key, key, klen) == 0) { m->e[j].val++; free(key); return; }
        j = (j + 1) & (m->cap - 1);
    }
    m->e[j] = (Entry){key, klen, 1, h}; m->len++;
}
int main(void) {
    int64_t n = 500000;
    Map m = {0, 0, 0};
    for (int64_t i = 0; i < n; i++) {
        char *w = malloc(32);
        size_t wl = (size_t)snprintf(w, 32, "word%lld", (long long)((i * 7919) % 250007));
        bump(&m, w, wl);
    }
    int64_t weighted = 0, maxc = 0;
    for (size_t i = 0; i < m.cap; i++) if (m.e[i].key) {
        weighted += m.e[i].val * (int64_t)m.e[i].klen;
        if (m.e[i].val > maxc) maxc = m.e[i].val;
    }
    printf("distinct=%zu weighted=%lld max=%lld\n", m.len, (long long)weighted, (long long)maxc);
    for (size_t i = 0; i < m.cap; i++) free(m.e[i].key);
    free(m.e);
    return 0;
}
