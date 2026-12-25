#include "clack_rt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define S(x) ((ClackString){(char*)(x), strlen(x), 0})
static unsigned long long r = 88172645463325252ull;
static unsigned rnd(unsigned n) { r ^= r << 13; r ^= r >> 7; r ^= r << 17; return (unsigned)(r % n); }
static ClackJson *made(int d) {
    char k[32]; ClackJson *v;
    switch (rnd(d > 0 ? 9 : 5)) {
    case 0: return clack_json_null(); case 1: return clack_json_bool(rnd(2)); case 2: return clack_json_int((int64_t)(r * 7) >> rnd(60)); case 3: return clack_json_float(rnd(1000) / 8.0 + 0.0625);
    case 4: snprintf(k, 32, "t%u\"\\\n\xc3\xa9%u", rnd(9), rnd(99999)); { char *at = k + rnd(3); return clack_json_str(S(at)); }
    case 5: case 6: v = clack_json_array(); for (int n = rnd(d > 2 ? 20 : 6); n; --n) clack_json_array_push(v, made(d - 1)); return v;
    default: v = clack_json_object(); for (int n = rnd(d > 2 ? 40 : 6); n; --n) { snprintf(k, 32, "k%u%s", rnd(50), rnd(9) ? "" : "\"\n"); clack_json_object_set(v, S(k), made(d - 1)); } return v;
    }
}
static ClackJson *parsed(ClackJson *v) { ClackString s = clack_json_stringify(v), e = {0}; ClackJson *p = clack_json_parse(s, &e); if (!p) { printf("%s\n%s\n", s.data, e.data); abort(); } 
    ClackString s2 = clack_json_stringify(p); assert(clack_str_eq(s, s2)); clack_str_drop(&s); clack_str_drop(&s2); return p; }
static ClackJson *pick(ClackJson *v) { while (v->kind >= 5 && v->len && rnd(3)) v = clack_json_at(v, rnd((unsigned)v->len)); return v; }
int main(void) {
    for (int round = 0; round < 4000; ++round) {
        ClackJson *a = made(4), *b = rnd(2) ? parsed(a) : clack_json_clone(a);
        assert(clack_json_eq(a, b) );
        for (int i = 0; i < 30; ++i) {   /* the same change in both */
            unsigned long long at = r; ClackJson *x = pick(a); r = at; ClackJson *y = pick(b);
            assert(x->kind == y->kind && x->len == y->len);
            unsigned how = rnd(4); at = r; ClackJson *n = made(2); r = at; ClackJson *m = made(2); if (rnd(2)) { ClackJson *t = parsed(m); clack_json_free(m); m = t; }
            if (x->kind == CLACK_JSON_ARRAY) {
                if (how && x->len) { size_t k = rnd((unsigned)x->len); clack_json_array_set(x, k, n); clack_json_array_set(y, k, m); }
                else { ClackJson *held = y->len ? clack_json_at(y, 0) : NULL; clack_json_array_push(x, n); clack_json_array_push(y, m); assert(!held || held == clack_json_at(y, 0)); }
            } else if (x->kind == CLACK_JSON_OBJECT) {
                char k[32]; snprintf(k, 32, "k%u", rnd(60)); ClackString key = how == 1 && x->len ? clack_json_key(x, rnd((unsigned)x->len)) : S(k); key = clack_str_clone(key);
                if (how == 2) { assert(clack_json_object_remove(x, key) == clack_json_object_remove(y, key)); clack_json_free(n); clack_json_free(m); }
                else { ClackJson *held = y->len ? clack_json_at(y, 0) : NULL; ClackString hk = y->len ? clack_json_key(y, 0) : key; bool other = !clack_str_eq(hk, key); clack_json_object_set(x, key, n); clack_json_object_set(y, key, m); assert(!held || !other || held == clack_json_at(y, 0)); assert(clack_json_object_has(y, key)); }
                clack_str_drop(&key);
            } else { clack_json_free(n); clack_json_free(m); }
        }
        ClackString p = clack_json_stringify(a), q = clack_json_stringify(b); if (!clack_str_eq(p, q)) { size_t i = 0; while (p.data[i] == q.data[i]) ++i; i = i > 60 ? i - 60 : 0; printf("%d\n%.120s\n%.120s\n", __LINE__, p.data + i, q.data + i); abort(); } clack_str_drop(&p); clack_str_drop(&q);
        p = clack_json_stringify_canonical(a), q = clack_json_stringify_canonical(b); if (!clack_str_eq(p, q)) { size_t i = 0; while (p.data[i] == q.data[i]) ++i; i = i > 60 ? i - 60 : 0; printf("%d\n%.120s\n%.120s\n", __LINE__, p.data + i, q.data + i); abort(); } clack_str_drop(&p); clack_str_drop(&q);
        ClackJson *c = clack_json_clone(b); assert(clack_json_eq(b, c)); clack_json_free(b); 
        p = clack_json_stringify_pretty(a), q = clack_json_stringify_pretty(c); if (!clack_str_eq(p, q)) { size_t i = 0; while (p.data[i] == q.data[i]) ++i; i = i > 60 ? i - 60 : 0; printf("%d\n%.120s\n%.120s\n", __LINE__, p.data + i, q.data + i); abort(); } clack_str_drop(&p); clack_str_drop(&q);
        clack_json_free(a); clack_json_free(c);
    }
    const char *bad[] = {"", "[", "[1,", "[1,]", "{\"a\"}", "{\"a\":}", "{\"a\":1,}", "\"abc", "\"a\\", "\"\\ud800\"", "01", "-", "1.", "1e", "nul", "[1 2]", "\"\x01\"", "\"\xff\"", "1 1", "{\"aaaaaaaaaaaaaaaa", "[\"a\\u00", NULL};
    for (int i = 0; bad[i]; ++i) { size_t n = strlen(bad[i]); char *own = malloc(n ? n : 1); memcpy(own, bad[i], n); ClackString e = {0}; assert(!clack_json_parse((ClackString){own, n, 0}, &e)); assert(e.len); clack_str_drop(&e); free(own); }
    ClackString e = {0}; ClackJson *d = clack_json_parse(S("{\"a\":1,\"b\":2,\"a\":{\"x\":[]}}"), &e); assert(d->len == 2 && clack_json_at(d, 0)->kind == CLACK_JSON_OBJECT); clack_json_array_push(clack_json_object_get(clack_json_at(d, 0), S("x")), clack_json_int(5)); ClackString t = clack_json_stringify(d); assert(!strcmp(t.data, "{\"a\":{\"x\":[5]},\"b\":2}")); clack_str_drop(&t); clack_json_free(d);
    for (int i = 0; i < 300; ++i) {  /* a name that comes again after many others in an object inside: it is the same name */
        static char b[8192]; int at = snprintf(b, sizeof b, "{\"A%d\":1,\"x\":{", i); for (int k = 0; k < 200; ++k) at += snprintf(b + at, sizeof b - (size_t)at, "%s\"k%d\":0", k ? "," : "", k); snprintf(b + at, sizeof b - (size_t)at, "},\"A%d\":2}", i);
        char k[16]; snprintf(k, sizeof k, "A%d", i); ClackJson *two = clack_json_parse(S(b), NULL); assert(two && two->len == 2 && clack_json_object_get(two, S(k))->u.i == 2); clack_json_free(two);
    }
    int64_t v[] = {0, 9, 10, 99, 100, 101, 12345, INT64_MAX, INT64_MIN, -1, -10, 1000000000000000000}; for (unsigned i = 0; i < sizeof v / 8; ++i) { char b[32]; snprintf(b, 32, "%lld", (long long)v[i]); ClackString s = clack_str_from_i64(v[i]); assert(!strcmp(b, s.data)); clack_str_drop(&s); }
    for (int i = 0; i < 500000; ++i) { uint64_t x = (r = r * 6364136223846793005ull + 1442695040888963407ull) >> (i % 64); char b[32]; snprintf(b, 32, "%llu", (unsigned long long)x); ClackString s = clack_str_from_u64(x); assert(!strcmp(b, s.data)); clack_str_drop(&s); }
    for (int i = 0; i < 300000; ++i) {   /* decimal numbers, against strtod */
        char b[64], *at = b; if (rnd(2)) *at++ = '-'; int whole = 1 + (int)rnd(rnd(3) ? 6 : 22), part = (int)rnd(rnd(3) ? 6 : 22);
        *at++ = (char)('1' + rnd(9)); for (int k = 1; k < whole; ++k) *at++ = (char)('0' + rnd(10)); if (part) { *at++ = '.'; for (int k = 0; k < part; ++k) *at++ = (char)('0' + rnd(10)); }
        if (!part || rnd(3) == 0) at += snprintf(at, 16, "%c%s%u", rnd(2) ? 'e' : 'E', rnd(3) ? rnd(2) ? "-" : "+" : "", rnd(rnd(3) ? 25 : 280));
        *at = 0;
        ClackJson *n = clack_json_parse(S(b), NULL); assert(n && n->kind == CLACK_JSON_FLOAT && n->u.f == strtod(b, NULL)); clack_json_free(n);
    }
    for (int d = 1; d <= 256; d += 51) { char b[600]; memset(b, '[', (size_t)d); memset(b + d, ']', (size_t)d); b[2 * d] = 0; ClackJson *n = clack_json_parse(S(b), NULL); assert(n); ClackString o = clack_json_stringify(n), q = clack_json_stringify_pretty(n); assert(!strcmp(o.data, b)); clack_str_drop(&o); clack_str_drop(&q); clack_json_free(n); }
    for (size_t n = 1; n < 40000; n = n * 3 + 1) { char *b = malloc(n + 1); for (size_t k = 0; k < n; ++k) b[k] = (char)(rnd(20) ? 'a' + rnd(26) : 1 + rnd(40)); b[n] = 0; ClackJson *j = clack_json_str(S(b)), *k = parsed(j); assert(clack_json_eq(j, k) && k->len == n && !memcmp(clack_json_text(k).data, b, n)); clack_json_free(j); clack_json_free(k); free(b); }
    puts("ok"); return 0;
}
