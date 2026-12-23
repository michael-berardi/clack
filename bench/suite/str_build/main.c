#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { char *d; size_t len, cap; } Str;
static void push_str(Str *s, const char *p, size_t n) {
    if (s->len + n + 1 > s->cap) { s->cap = (s->cap ? s->cap * 2 : 16); while (s->cap < s->len + n + 1) s->cap *= 2; s->d = realloc(s->d, s->cap); }
    memcpy(s->d + s->len, p, n); s->len += n; s->d[s->len] = 0;
}
int main(void) {
    size_t total_len = 0; long long count = 0;
    for (int r = 0; r < 5; r++) {
        Str s = {0, 0, 0};
        for (int i = 0; i < 5000000; i++) push_str(&s, "0123456789", 10);
        for (size_t i = 0; i < s.len; i++) if ((unsigned char)s.d[i] == 55) count++;
        total_len += s.len;
        free(s.d);
    }
    printf("len=%zu sevens=%lld\n", total_len, count);
    return 0;
}
