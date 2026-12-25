#include "clack_rt.h"
#include <stdio.h>
int64_t reads(ClackString); int64_t moves(ClackString); int64_t grows(ClackString); ClackString gives(ClackString); int64_t either(ClackString, bool); int64_t shadows(ClackString); int64_t list(ClackVec);
void call_all(void) {
  const char *text = "a text long enough to be on the heap for certain";
  ClackString s = clack_str_from_cstr(text);
  printf("%lld", (long long)reads(s)); printf(" %lld", (long long)moves(s)); printf(" %lld", (long long)grows(s));
  ClackString back = gives(s); printf(" %zu", back.len); clack_str_drop(&back);
  printf(" %lld %lld", (long long)either(s, true), (long long)either(s, false)); printf(" %lld", (long long)shadows(s));
  ClackVec v = clack_vec_with_cap(sizeof(ClackString), 1); ((ClackString *)v.data)[0] = clack_str_clone(s); v.len = 1;
  printf(" %lld %zu", (long long)list(v), v.len); clack_str_drop((ClackString *)v.data); clack_vec_drop(&v);
  printf(" %d\n", strcmp(s.data, text)); clack_str_drop(&s); fflush(stdout);
}
