#include "clack_rt.h"
int64_t taker(ClackString);
void call_taker(void) { ClackString s = clack_str_from_cstr("a text long enough to be on the heap for certain"); taker(s); clack_str_drop(&s); }
