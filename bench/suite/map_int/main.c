/* Open-addressing string-keyed hash map (FNV-1a / SipHash is not in libc; this is a plain C map). */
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
static void insert(Map *m, char *key, size_t klen, int64_t val) {
    if ((m->len + 1) * 4 > m->cap * 3) grow(m);
    uint64_t h = hash_bytes(key, klen);
    size_t j = h & (m->cap - 1);
    while (m->e[j].key) {
        if (m->e[j].hash == h && m->e[j].klen == klen && memcmp(m->e[j].key, key, klen) == 0) { m->e[j].val = val; free(key); return; }
        j = (j + 1) & (m->cap - 1);
    }
    m->e[j] = (Entry){key, klen, val, h}; m->len++;
}
static Entry *find(Map *m, const char *key, size_t klen) {
    if (!m->cap) return NULL;
    uint64_t h = hash_bytes(key, klen);
    size_t j = h & (m->cap - 1);
    while (m->e[j].key) {
        if (m->e[j].hash == h && m->e[j].klen == klen && memcmp(m->e[j].key, key, klen) == 0) return &m->e[j];
        j = (j + 1) & (m->cap - 1);
    }
    return NULL;
}
static char *key_of(int64_t i, size_t *len) {
    char *buf = malloc(24);
    *len = (size_t)snprintf(buf, 24, "%lld", (long long)((i * 1000003) % 4294967291LL));
    return buf;
}
int main(void) {
    int64_t n = 2000000;
    Map m = {0, 0, 0};
    for (int64_t i = 0; i < n; i++) { size_t kl; char *k = key_of(i, &kl); insert(&m, k, kl, i); }
    int64_t hits = 0, sum = 0;
    for (int64_t i = 0; i < n; i++) {
        char k[24]; size_t kl = (size_t)snprintf(k, sizeof k, "%lld", (long long)(((i + 1000000) * 1000003) % 4294967291LL));
        Entry *e = find(&m, k, kl);
        if (e) { hits++; sum += e->val; }
    }
    printf("len=%zu hits=%lld sum=%lld\n", m.len, (long long)hits, (long long)sum);
    for (size_t i = 0; i < m.cap; i++) free(m.e[i].key);
    free(m.e);
    return 0;
}
