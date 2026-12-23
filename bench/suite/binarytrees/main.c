#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
typedef struct { int64_t left, right; } Node;
typedef struct { Node *d; size_t len, cap; } Arena;
static int64_t push(Arena *a, Node n) {
    if (a->len == a->cap) { a->cap = a->cap ? a->cap * 2 : 4; a->d = realloc(a->d, a->cap * sizeof(Node)); }
    a->d[a->len] = n;
    return (int64_t)a->len++;
}
static int64_t build(Arena *a, int64_t depth) {
    int64_t idx = (int64_t)a->len;
    push(a, (Node){-1, -1});
    if (depth > 0) {
        int64_t l = build(a, depth - 1);
        int64_t r = build(a, depth - 1);
        a->d[idx].left = l;
        a->d[idx].right = r;
    }
    return idx;
}
static int64_t check(const Arena *a, int64_t idx) {
    int64_t left = a->d[idx].left;
    if (left < 0) return 1;
    return 1 + check(a, left) + check(a, a->d[idx].right);
}
int main(void) {
    int64_t max_depth = 18;
    Arena arena = {0, 0, 0};
    int64_t stretch = build(&arena, max_depth + 1);
    printf("stretch tree of depth %lld\t check: %lld\n", (long long)(max_depth + 1), (long long)check(&arena, stretch));
    arena.len = 0;
    Arena long_arena = {0, 0, 0};
    int64_t long_lived = build(&long_arena, max_depth);
    for (int64_t d = 4; d <= max_depth; d += 2) {
        int64_t iterations = (int64_t)1 << (max_depth - d + 4), total = 0;
        for (int64_t i = 0; i < iterations; i++) {
            arena.len = 0;
            int64_t t = build(&arena, d);
            total += check(&arena, t);
        }
        printf("%lld\t trees of depth %lld\t check: %lld\n", (long long)iterations, (long long)d, (long long)total);
    }
    printf("long lived tree of depth %lld\t check: %lld\n", (long long)max_depth, (long long)check(&long_arena, long_lived));
    free(arena.d); free(long_arena.d);
    return 0;
}
