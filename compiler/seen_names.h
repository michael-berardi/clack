/* What was found or made for a name, so that nothing is looked for twice. What is forgotten leaves its place to a later one of that name.
 * Included by codegen_c.c. */
typedef struct { const char *name; int kind; void *is; } SeenName;
typedef struct { SeenName *all; size_t cap, count; } SeenNames;
static SeenName *seen_place(const SeenNames *s, const char *name, int kind) {
    uint64_t h = UINT64_C(1469598103934665603) + (uint64_t)kind;
    for (const char *p = name; *p; ++p) h = (h ^ (unsigned char)*p) * UINT64_C(1099511628211);
    size_t at = (size_t)(h ^ (h >> 32)) & (s->cap - 1);
    while (s->all[at].name && (s->all[at].kind != kind || strcmp(s->all[at].name, name))) at = (at + 1) & (s->cap - 1);
    return &s->all[at];
}
static void *seen(const SeenNames *s, const char *name, int kind) { return s->cap ? seen_place(s, name, kind)->is : NULL; }
/* `name` has to stay where it is as long as the arena does. */
static void see(Arena *a, SeenNames *s, const char *name, int kind, void *is) {
    if ((s->count + 1) * 2 > s->cap) {
        SeenNames more = {.cap = s->cap ? s->cap * 2 : 256, .count = s->count}; more.all = arena_alloc(a, more.cap * sizeof(*more.all)); memset(more.all, 0, more.cap * sizeof(*more.all));
        for (size_t i = 0; i < s->cap; ++i) if (s->all[i].name) *seen_place(&more, s->all[i].name, s->all[i].kind) = s->all[i];
        *s = more;
    }
    SeenName *at = seen_place(s, name, kind); if (!at->name) ++s->count;
    *at = (SeenName){name, kind, is};
}
static void unsee(SeenNames *s, const char *name, int kind) { if (s->cap) seen_place(s, name, kind)->is = NULL; }
