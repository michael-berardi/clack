/* Clack Stage 0: a small linker for arm64 macOS executables.
 *
 * It takes the object of the program and those of the runtime and makes an executable that needs only the system's own
 * libraries: what almost every Clack program is. The system's linker takes longer to start than this takes in all. Whatever is
 * not known here (another kind of section or relocation, a symbol that the system does not have) is not an error: `false` is
 * returned with the reason, and the caller asks the system's linker, whose messages are the ones to show. */
#include "clack.h"
#include "linker.h"

#if defined(__APPLE__) && defined(__aarch64__)
#include <dlfcn.h>
#include <mach-o/arm64/reloc.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <mach-o/reloc.h>

#define PAGE 0x4000u
#define BASE 0x100000000ull
#define NONE (-1)

typedef struct Atom {
    int obj, sect;       /* section number in the object, from 0 */
    uint32_t from, size; /* within that section */
    int out;             /* the output section, or NONE */
    uint64_t addr;
    int same;            /* the atom that stands for this one: equal constants are kept once */
    bool live;
} Atom;

typedef struct Sect {
    const struct section_64 *h;
    int first, count;                    /* its atoms, in order */
    struct relocation_info *rel;         /* in order of address */
    int kind;                            /* an output section, SKIP or REFUSE */
} Sect;

typedef struct Obj {
    const LinkInput *in;
    const uint8_t *d;
    Sect *sects;
    int sect_count;
    const struct nlist_64 *syms;
    int sym_count;
    const char *strs;
    uint32_t strs_len;
    int *sym_atom;                       /* the atom each symbol of this object is in, or NONE */
    int *sym_ref;                        /* for one from outside: a global (>= 0) or NONE */
    uint32_t minos, sdk;
} Obj;

typedef struct Global {                  /* one name known outside its object */
    const char *name;
    int obj, sym;                        /* where it is defined; obj NONE: the system has it */
    int got, stub, import, lib;
} Global;

enum { O_TEXT, O_STUBS, O_CSTRING, O_LIT4, O_LIT8, O_LIT16, O_CONST, O_GOT, O_CONST_DATA, O_DATA, O_THREAD_VARS, O_THREAD_DATA, O_THREAD_BSS, O_BSS, O_COUNT, O_SKIP, O_REFUSE };
#define EMPTY(kind) ((kind) == O_BSS || (kind) == O_THREAD_BSS)  /* only a size: there is nothing of it in a file */
static const struct { const char *seg, *sect; uint32_t flags; int segment; } outs[O_COUNT] = {
    [O_TEXT] = {"__TEXT", "__text", S_REGULAR | S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS, 0},
    [O_STUBS] = {"__TEXT", "__stubs", S_SYMBOL_STUBS | S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS, 0},
    [O_CSTRING] = {"__TEXT", "__cstring", S_CSTRING_LITERALS, 0},
    [O_LIT4] = {"__TEXT", "__literal4", S_4BYTE_LITERALS, 0},
    [O_LIT8] = {"__TEXT", "__literal8", S_8BYTE_LITERALS, 0},
    [O_LIT16] = {"__TEXT", "__literal16", S_16BYTE_LITERALS, 0},
    [O_CONST] = {"__TEXT", "__const", S_REGULAR, 0},
    [O_GOT] = {"__DATA_CONST", "__got", S_NON_LAZY_SYMBOL_POINTERS, 1},
    [O_CONST_DATA] = {"__DATA_CONST", "__const", S_REGULAR, 1},
    [O_DATA] = {"__DATA", "__data", S_REGULAR, 2},
    /* A variable of each thread: three words that say how to find it, and what it holds in a new thread. The last two are one piece. */
    [O_THREAD_VARS] = {"__DATA", "__thread_vars", S_THREAD_LOCAL_VARIABLES, 2},
    [O_THREAD_DATA] = {"__DATA", "__thread_data", S_THREAD_LOCAL_REGULAR, 2},
    [O_THREAD_BSS] = {"__DATA", "__thread_bss", S_THREAD_LOCAL_ZEROFILL, 2},
    [O_BSS] = {"__DATA", "__bss", S_ZEROFILL, 2},
};

typedef struct Fixup { uint64_t addr; int import; uint64_t target; uint32_t addend; } Fixup;

typedef struct Link {
    Arena a;
    Obj *objs;
    int obj_count;
    Atom *atoms;
    int atom_count, atom_cap;
    Global *globals;
    int global_count, global_cap;
    int *table;
    size_t table_cap;
    int *work;
    int work_count, work_cap;
    Fixup *fix;
    int fix_count, fix_cap;
    int got_count, stub_count, import_count;
    uint64_t got_at, stubs_at, threads_at;
    void *system;
    char *why;
    size_t why_cap;
} Link;

static bool refuse(Link *l, const char *what, const char *name) {
    if (!*l->why) snprintf(l->why, l->why_cap, "%s%s%s", what, name ? ": " : "", name ? name : "");
    return false;
}
static void *zeroed(Link *l, size_t n) { return memset(arena_alloc(&l->a, n ? n : 1), 0, n ? n : 1); }
#define PUSH(l, list, count, cap, value) do { \
    if ((count) == (cap)) { \
        int next_ = (cap) ? 2 * (cap) : 256; \
        void *grown_ = arena_alloc(&(l)->a, sizeof(*(list)) * (size_t)next_); \
        if (count) memcpy(grown_, (list), sizeof(*(list)) * (size_t)(count)); \
        (list) = grown_; (cap) = next_; \
    } \
    (list)[(count)++] = (value); \
} while (0)

static bool same16(const char *field, const char *name) { return !strncmp(field, name, 16); }
static int kind_of(const struct section_64 *s) {
    uint32_t type = s->flags & SECTION_TYPE;
    if (same16(s->segname, "__DWARF") || same16(s->segname, "__LD") || same16(s->segname, "__LLVM") ||
        same16(s->sectname, "__eh_frame") || same16(s->sectname, "__compact_unwind")) return O_SKIP;
    if (s->flags & S_ATTR_NO_DEAD_STRIP) return O_REFUSE;
    if (same16(s->segname, "__TEXT")) {
        if (type == S_CSTRING_LITERALS) return O_CSTRING;
        if (type == S_4BYTE_LITERALS) return O_LIT4;
        if (type == S_8BYTE_LITERALS) return O_LIT8;
        if (type == S_16BYTE_LITERALS) return O_LIT16;
        if (type != S_REGULAR) return O_REFUSE;
        if (s->flags & S_ATTR_PURE_INSTRUCTIONS) return O_TEXT;
        return same16(s->sectname, "__const") ? O_CONST : O_REFUSE;
    }
    if (same16(s->segname, "__DATA")) {
        if (type == S_ZEROFILL) return O_BSS;
        if (type == S_THREAD_LOCAL_VARIABLES) return O_THREAD_VARS;
        if (type == S_THREAD_LOCAL_REGULAR) return O_THREAD_DATA;
        if (type == S_THREAD_LOCAL_ZEROFILL) return O_THREAD_BSS;
        if (type != S_REGULAR) return O_REFUSE;
        if (same16(s->sectname, "__data")) return O_DATA;
        return same16(s->sectname, "__const") ? O_CONST_DATA : O_REFUSE;
    }
    return O_REFUSE;
}

static uint32_t hash_name(const char *s) {
    uint32_t h = 2166136261u;
    for (; *s; ++s) h = (h ^ (uint8_t)*s) * 16777619u;
    return h ^ (h >> 15);
}
static int global_named(Link *l, const char *name) {
    if ((size_t)l->global_count * 2 >= l->table_cap) {
        size_t cap = l->table_cap ? l->table_cap * 2 : 1024;
        int *t = arena_alloc(&l->a, cap * sizeof(int));
        for (size_t i = 0; i < cap; ++i) t[i] = NONE;
        for (int g = 0; g < l->global_count; ++g) {
            size_t at = hash_name(l->globals[g].name) & (cap - 1);
            while (t[at] != NONE) at = (at + 1) & (cap - 1);
            t[at] = g;
        }
        l->table = t; l->table_cap = cap;
    }
    size_t at = hash_name(name) & (l->table_cap - 1);
    while (l->table[at] != NONE) {
        if (!strcmp(l->globals[l->table[at]].name, name)) return l->table[at];
        at = (at + 1) & (l->table_cap - 1);
    }
    l->table[at] = l->global_count;
    PUSH(l, l->globals, l->global_count, l->global_cap, ((Global){name, NONE, NONE, NONE, NONE, NONE, 0}));
    return l->global_count - 1;
}

/* Symbols in the order of where they are, so that a section can be cut into atoms. */
typedef struct Cut { int sect; uint64_t addr; int sym; bool cuts; } Cut;
static int by_place(const void *pa, const void *pb) {
    const Cut *a = pa, *b = pb;
    if (a->sect != b->sect) return a->sect < b->sect ? -1 : 1;
    if (a->addr != b->addr) return a->addr < b->addr ? -1 : 1;
    return a->sym < b->sym ? -1 : a->sym > b->sym;
}
static int by_address(const void *pa, const void *pb) {
    const struct relocation_info *a = pa, *b = pb;
    return a->r_address < b->r_address ? -1 : a->r_address > b->r_address;
}
/* A stable sort for relocations: a pair at one address stays in its order. Compilers write them backwards. */
static void order(struct relocation_info *r, int n, struct relocation_info *tmp) {
    bool down = true;
    for (int i = 1; i < n && down; ++i) down = r[i].r_address <= r[i - 1].r_address;
    if (down) {
        int out = 0;
        for (int end = n; end > 0;) {
            int from = end - 1;
            while (from > 0 && r[from - 1].r_address == r[end - 1].r_address) --from;
            for (int i = from; i < end; ++i) tmp[out++] = r[i];
            end = from;
        }
        memcpy(r, tmp, sizeof(*r) * (size_t)n);
        return;
    }
    mergesort(r, (size_t)n, sizeof(*r), by_address);
}

/* `together`: sections stay in one piece, because the debugging information counts on that. */
static bool read_object(Link *l, Obj *o, bool together) {
    const uint8_t *d = o->d;
    size_t len = o->in->len;
    const struct mach_header_64 *mh = (const void *)d;
    if (len < sizeof(*mh) || mh->magic != MH_MAGIC_64 || mh->filetype != MH_OBJECT || mh->cputype != CPU_TYPE_ARM64 ||
        mh->sizeofcmds > len - sizeof(*mh)) return refuse(l, "not an arm64 object", o->in->name);
    const uint8_t *at = d + sizeof(*mh), *end = at + mh->sizeofcmds;
    const struct section_64 *heads = NULL;
    for (uint32_t i = 0; i < mh->ncmds; ++i) {
        const struct load_command *lc = (const void *)at;
        if ((size_t)(end - at) < sizeof(*lc) || lc->cmdsize < sizeof(*lc) || lc->cmdsize > (size_t)(end - at)) return refuse(l, "damaged object", o->in->name);
        if (lc->cmd == LC_SEGMENT_64) {
            const struct segment_command_64 *sg = (const void *)at;
            if (heads || lc->cmdsize < sizeof(*sg) || sg->nsects > (lc->cmdsize - sizeof(*sg)) / sizeof(*heads)) return refuse(l, "damaged object", o->in->name);
            heads = (const void *)(sg + 1); o->sect_count = (int)sg->nsects;
        } else if (lc->cmd == LC_SYMTAB) {
            const struct symtab_command *st = (const void *)at;
            if (st->symoff > len || st->nsyms > (len - st->symoff) / sizeof(struct nlist_64) || st->stroff > len || st->strsize > len - st->stroff ||
                (st->strsize && d[st->stroff + st->strsize - 1])) return refuse(l, "damaged object", o->in->name);
            o->syms = (const void *)(d + st->symoff); o->sym_count = (int)st->nsyms;
            o->strs = (const char *)d + st->stroff; o->strs_len = st->strsize;
        } else if (lc->cmd == LC_BUILD_VERSION) {
            const struct build_version_command *bv = (const void *)at;
            if (bv->platform != PLATFORM_MACOS) return refuse(l, "not for macOS", o->in->name);
            o->minos = bv->minos; o->sdk = bv->sdk;
        } else if (lc->cmd == LC_LINKER_OPTION) return refuse(l, "linker options in the object", o->in->name);
        at += lc->cmdsize;
    }
    if (o->sect_count && !heads) return refuse(l, "damaged object", o->in->name);
    o->sects = zeroed(l, sizeof(Sect) * (size_t)o->sect_count);
    int most = 0;
    for (int i = 0; i < o->sect_count; ++i) {
        Sect *s = &o->sects[i];
        s->h = &heads[i]; s->kind = kind_of(s->h);
        if (s->h->size > UINT32_MAX || s->h->align > 14) return refuse(l, "section too large", o->in->name);
        if (s->kind == O_REFUSE && !s->h->size) s->kind = O_SKIP;
        if (s->kind == O_REFUSE) { char n[17] = {0}; memcpy(n, s->h->sectname, 16); return refuse(l, "section of a kind left to the system's linker", arena_strdup(&l->a, n)); }
        if (s->kind == O_SKIP) continue;
        if (!EMPTY(s->kind) && (s->h->offset > len || s->h->size > len - s->h->offset)) return refuse(l, "damaged object", o->in->name);
        if (s->h->reloff > len || s->h->nreloc > (len - s->h->reloff) / sizeof(struct relocation_info)) return refuse(l, "damaged object", o->in->name);
        if ((int)s->h->nreloc > most) most = (int)s->h->nreloc;
    }
    struct relocation_info *tmp = arena_alloc(&l->a, sizeof(*tmp) * (size_t)(most + 1));
    for (int i = 0; i < o->sect_count; ++i) {
        Sect *s = &o->sects[i];
        if (s->kind == O_SKIP || !s->h->nreloc) continue;
        s->rel = arena_alloc(&l->a, sizeof(*tmp) * s->h->nreloc);
        memcpy(s->rel, d + s->h->reloff, sizeof(*tmp) * s->h->nreloc);
        order(s->rel, (int)s->h->nreloc, tmp);
        for (uint32_t k = 0; k < s->h->nreloc; ++k)
            if (s->rel[k].r_address < 0 || (uint64_t)s->rel[k].r_address + (1u << s->rel[k].r_length) > s->h->size) return refuse(l, "damaged object", o->in->name);
    }
    /* Atoms: each section is cut where a symbol begins. */
    o->sym_atom = arena_alloc(&l->a, sizeof(int) * (size_t)(o->sym_count + 1));
    o->sym_ref = arena_alloc(&l->a, sizeof(int) * (size_t)(o->sym_count + 1));
    Cut *cuts = arena_alloc(&l->a, sizeof(*cuts) * (size_t)(o->sym_count + 1));
    int n = 0, me = (int)(o - l->objs);
    bool whole = together || !(mh->flags & MH_SUBSECTIONS_VIA_SYMBOLS);
    for (int i = 0; i < o->sym_count; ++i) {
        const struct nlist_64 *y = &o->syms[i];
        o->sym_atom[i] = o->sym_ref[i] = NONE;
        if (y->n_un.n_strx >= o->strs_len) return refuse(l, "damaged object", o->in->name);
        if (y->n_type & N_STAB) continue;
        const char *name = o->strs + y->n_un.n_strx;
        if ((y->n_type & N_TYPE) == N_SECT) {
            if (!y->n_sect || y->n_sect > o->sect_count) return refuse(l, "damaged object", o->in->name);
            const Sect *s = &o->sects[y->n_sect - 1];
            if (s->kind == O_SKIP) continue;
            if (y->n_value < s->h->addr || y->n_value > s->h->addr + s->h->size) return refuse(l, "damaged object", o->in->name);
            if (y->n_desc & (N_WEAK_DEF | N_NO_DEAD_STRIP | N_SYMBOL_RESOLVER)) return refuse(l, "a weak or always kept symbol", name);
            cuts[n++] = (Cut){y->n_sect - 1, y->n_value - s->h->addr, i, !whole && !(y->n_desc & N_ALT_ENTRY)};
        } else if ((y->n_type & N_TYPE) != N_UNDF) return refuse(l, "a symbol of another kind", name);
        else if (y->n_value) return refuse(l, "a common symbol", name);
        else if (y->n_desc & N_WEAK_REF) return refuse(l, "a weak reference", name);
        if (y->n_type & N_EXT) {
            int g = global_named(l, name);
            o->sym_ref[i] = g;
            if ((y->n_type & N_TYPE) == N_SECT) {
                if (l->globals[g].obj != NONE) return refuse(l, "defined twice", name);
                l->globals[g].obj = me; l->globals[g].sym = i;
            }
        }
    }
    qsort(cuts, (size_t)n, sizeof(*cuts), by_place);
    for (int i = 0, c = 0; i < o->sect_count; ++i) {
        Sect *s = &o->sects[i];
        s->first = l->atom_count;
        while (c < n && cuts[c].sect < i) ++c;
        if (s->kind == O_SKIP || (!s->h->size && (c == n || cuts[c].sect != i))) continue;
        uint32_t size = (uint32_t)s->h->size;
        PUSH(l, l->atoms, l->atom_count, l->atom_cap, ((Atom){me, i, 0, size, NONE, 0, NONE, false}));
        for (; c < n && cuts[c].sect == i; ++c) {
            Atom *last = &l->atoms[l->atom_count - 1];
            if (cuts[c].cuts && cuts[c].addr > last->from) {
                last->size = (uint32_t)cuts[c].addr - last->from;
                PUSH(l, l->atoms, l->atom_count, l->atom_cap, ((Atom){me, i, (uint32_t)cuts[c].addr, size - (uint32_t)cuts[c].addr, NONE, 0, NONE, false}));
            }
            o->sym_atom[cuts[c].sym] = l->atom_count - 1;
        }
        s->count = l->atom_count - s->first;
    }
    return true;
}

static const uint8_t *bytes_of(Link *l, const Atom *a) {
    const Sect *s = &l->objs[a->obj].sects[a->sect];
    return EMPTY(s->kind) ? NULL : l->objs[a->obj].d + s->h->offset + a->from;
}
/* The first relocation at or after a place in a section. */
static int first_rel(const Sect *s, uint32_t at) {
    int lo = 0, hi = (int)s->h->nreloc;
    while (lo < hi) { int mid = (lo + hi) / 2; if ((uint32_t)s->rel[mid].r_address < at) lo = mid + 1; else hi = mid; }
    return lo;
}
/* The atom at an address of an object. */
static int atom_at(Link *l, int obj, uint64_t addr) {
    Obj *o = &l->objs[obj];
    for (int i = 0; i < o->sect_count; ++i) {
        Sect *s = &o->sects[i];
        if (!s->count || addr < s->h->addr || addr >= s->h->addr + s->h->size) continue;
        int lo = s->first, hi = s->first + s->count - 1;
        uint32_t at = (uint32_t)(addr - s->h->addr);
        while (lo < hi) { int mid = (lo + hi + 1) / 2; if (l->atoms[mid].from <= at) lo = mid; else hi = mid - 1; }
        return lo;
    }
    return NONE;
}

typedef struct Target { int atom, global; int64_t off; bool header; } Target;  /* off: from the start of the atom */
static bool symbol_target(Link *l, int obj, int sym, Target *t) {
    Obj *o = &l->objs[obj];
    if (sym < 0 || sym >= o->sym_count) return refuse(l, "damaged object", o->in->name);
    int g = o->sym_ref[sym];
    *t = (Target){NONE, NONE, 0, false};
    if (o->sym_atom[sym] == NONE) {
        if (g == NONE) return refuse(l, "a symbol that is nowhere", o->strs + o->syms[sym].n_un.n_strx);
        if (l->globals[g].obj == NONE) {
            const char *name = l->globals[g].name;
            if (!strcmp(name, "__mh_execute_header") || !strcmp(name, "___dso_handle")) t->header = true; else t->global = g;
            return true;
        }
        obj = l->globals[g].obj; sym = l->globals[g].sym; o = &l->objs[obj];
    }
    t->atom = o->sym_atom[sym];
    const Atom *a = &l->atoms[t->atom];
    t->off = (int64_t)(o->syms[sym].n_value - o->sects[a->sect].h->addr) - a->from;
    return true;
}
static uint64_t address(Link *l, const Target *t) {
    if (t->header) return BASE;
    const Atom *a = &l->atoms[t->atom];
    if (a->same != NONE) a = &l->atoms[a->same];
    return a->addr + (uint64_t)t->off;
}
static void reach(Link *l, int atom) {
    if (l->atoms[atom].live) return;
    l->atoms[atom].live = true;
    PUSH(l, l->work, l->work_count, l->work_cap, atom);
}
static bool from_system(Link *l, int g, const LinkOptions *opt) {
    Global *s = &l->globals[g];
    if (s->import != NONE) return true;
    if (*s->name != '_') return refuse(l, "undefined symbol", s->name);
    s->lib = 1;
    if (opt->curl && !strncmp(s->name, "_curl_", 6)) s->lib = 2;
    else if (!l->system || !dlsym(l->system, s->name + 1)) return refuse(l, "undefined symbol", s->name);
    s->import = l->import_count++;
    return true;
}
static uint64_t load(const uint8_t *p, int width) { uint64_t v = 0; memcpy(&v, p, (size_t)width); return v; }
static int64_t signed_load(const uint8_t *p, int width) { return width == 8 ? (int64_t)load(p, 8) : (int32_t)load(p, 4); }

/* Goes through what one atom refers to. With `out` it writes the addresses there; without, it only marks what is needed. */
static bool relocate(Link *l, Atom *a, uint8_t *out, const LinkOptions *opt) {
    Obj *o = &l->objs[a->obj];
    Sect *s = &o->sects[a->sect];
    const uint8_t *in = bytes_of(l, a);
    int64_t addend = 0;
    for (int i = s->rel ? first_rel(s, a->from) : (int)s->h->nreloc; i < (int)s->h->nreloc && (uint32_t)s->rel[i].r_address < a->from + a->size; ++i) {
        struct relocation_info r = s->rel[i];
        uint32_t at = (uint32_t)r.r_address - a->from;
        int width = 1 << r.r_length;
        if (r.r_type == ARM64_RELOC_ADDEND) { addend = (int32_t)(r.r_symbolnum << 8) >> 8; continue; }
        if (at + (uint32_t)width > a->size) return refuse(l, "a relocation across symbols", o->in->name);
        Target t = {NONE, NONE, 0, false};
        if (r.r_type == ARM64_RELOC_SUBTRACTOR) {
            Target minus;
            if (i + 1 >= (int)s->h->nreloc || s->rel[i + 1].r_type != ARM64_RELOC_UNSIGNED || s->rel[i + 1].r_address != r.r_address || !r.r_extern ||
                !s->rel[i + 1].r_extern || width < 4) return refuse(l, "a difference of an unknown form", o->in->name);
            if (!symbol_target(l, a->obj, (int)r.r_symbolnum, &minus) || !symbol_target(l, a->obj, (int)s->rel[++i].r_symbolnum, &t)) return false;
            if (minus.global != NONE || t.global != NONE) return refuse(l, "a difference with a system symbol", o->in->name);
            if (!out) { if (!minus.header) reach(l, minus.atom); if (!t.header) reach(l, t.atom); continue; }
            uint64_t v = address(l, &t) - address(l, &minus) + (uint64_t)signed_load(in + at, width);
            memcpy(out + at, &v, (size_t)width);
            continue;
        }
        if (r.r_extern) { if (!symbol_target(l, a->obj, (int)r.r_symbolnum, &t)) return false; }
        else if (r.r_type == ARM64_RELOC_UNSIGNED && width == 8) {  /* the address in the object stands where the pointer goes */
            uint64_t to = load(in + at, 8);
            if ((t.atom = atom_at(l, a->obj, to)) == NONE) return refuse(l, "a pointer to nowhere", o->in->name);
            t.off = (int64_t)(to - o->sects[l->atoms[t.atom].sect].h->addr) - l->atoms[t.atom].from;
        } else return refuse(l, "a relocation without a symbol", o->in->name);
        bool outside = t.global != NONE;
        if (r.r_type == ARM64_RELOC_TLVP_LOAD_PAGE21 || r.r_type == ARM64_RELOC_TLVP_LOAD_PAGEOFF12) {
            if (outside || t.header || l->objs[l->atoms[t.atom].obj].sects[l->atoms[t.atom].sect].kind != O_THREAD_VARS) return refuse(l, "a thread's variable of the system", o->in->name);
            r.r_type = r.r_type == ARM64_RELOC_TLVP_LOAD_PAGE21 ? ARM64_RELOC_GOT_LOAD_PAGE21 : ARM64_RELOC_GOT_LOAD_PAGEOFF12;  /* the same two instructions */
        }
        if (!out) {
            if (outside) {
                Global *g = &l->globals[t.global];
                if (!from_system(l, t.global, opt)) return false;
                if (r.r_type == ARM64_RELOC_BRANCH26 && g->stub == NONE) g->stub = l->stub_count++;
                if ((r.r_type == ARM64_RELOC_BRANCH26 || r.r_type == ARM64_RELOC_GOT_LOAD_PAGE21 || r.r_type == ARM64_RELOC_GOT_LOAD_PAGEOFF12) && g->got == NONE) g->got = l->got_count++;
            } else if (!t.header) reach(l, t.atom);
        }
        uint32_t op = width == 4 ? (uint32_t)load(in + at, 4) : 0;
        uint64_t to = 0, here = a->addr + at;
        bool got = r.r_type == ARM64_RELOC_GOT_LOAD_PAGE21 || r.r_type == ARM64_RELOC_GOT_LOAD_PAGEOFF12;
        if (out) {
            if (!outside) to = address(l, &t);
            else if (r.r_type == ARM64_RELOC_BRANCH26) to = l->stubs_at + 12u * (unsigned)l->globals[t.global].stub;
            else if (got) to = l->got_at + 8u * (unsigned)l->globals[t.global].got;
            to += (uint64_t)addend;
        }
        switch (r.r_type) {
        case ARM64_RELOC_UNSIGNED:
            if (width != 8) return refuse(l, "a short pointer", o->in->name);
            if (s->kind == O_THREAD_VARS && (uint32_t)r.r_address % 24 == 16) {  /* where in the block of a thread it is */
                int kind = outside || t.header ? O_REFUSE : l->objs[l->atoms[t.atom].obj].sects[l->atoms[t.atom].sect].kind;
                if (kind != O_THREAD_DATA && kind != O_THREAD_BSS) return refuse(l, "a thread's variable of an unknown form", o->in->name);
                if (out) { uint64_t v = to + (r.r_extern ? load(in + at, 8) : 0) - l->threads_at; memcpy(out + at, &v, 8); }
                break;
            }
            if (at % 4 || (outs[s->kind].segment == 0)) return refuse(l, "a pointer in code", o->in->name);
            if (out) {
                uint64_t more = r.r_extern ? load(in + at, 8) : 0;
                if (outside && more > 255) return refuse(l, "a system symbol with a large offset", l->globals[t.global].name);
                PUSH(l, l->fix, l->fix_count, l->fix_cap, ((Fixup){here, outside ? l->globals[t.global].import : NONE, to + more, (uint32_t)(outside ? more : 0)}));
            }
            break;
        case ARM64_RELOC_BRANCH26: {
            if (out) {
                int64_t far = (int64_t)(to - here);
                if (far >= (1 << 27) || far < -(1 << 27) || far % 4) return refuse(l, "a call too far away", o->in->name);
                op = (op & 0xfc000000u) | ((uint32_t)(far >> 2) & 0x03ffffffu);
            }
            break;
        }
        case ARM64_RELOC_PAGE21: case ARM64_RELOC_GOT_LOAD_PAGE21:
            if (outside && !got) return refuse(l, "a system symbol used directly", l->globals[t.global].name);
            if (out) {
                int64_t pages = ((int64_t)(to & ~0xfffull) - (int64_t)(here & ~0xfffull)) >> 12;
                if (pages >= (1 << 20) || pages < -(1 << 20)) return refuse(l, "data too far away", o->in->name);
                op = (op & 0x9f00001fu) | (((uint32_t)pages & 3) << 29) | (((uint32_t)(pages >> 2) & 0x7ffff) << 5);
            }
            break;
        case ARM64_RELOC_GOT_LOAD_PAGEOFF12:
            if ((op & 0xffc00000u) != 0xf9400000u) return refuse(l, "an unknown instruction", o->in->name);
            if (outside) { if (out) op = (op & ~0x003ffc00u) | (uint32_t)((to & 0xfff) >> 3) << 10; }
            else if (out) op = 0x91000000u | (op & 0x3ffu) | (uint32_t)(to & 0xfff) << 10;  /* it is in this file: its address, not a load of it */
            break;
        case ARM64_RELOC_PAGEOFF12: {
            if (outside) return refuse(l, "a system symbol used directly", l->globals[t.global].name);
            if (!out) break;
            uint32_t low = (uint32_t)(to & 0xfff);
            int shift = 0;
            if ((op & 0x3b000000u) == 0x39000000u) {  /* a load or store counts in its own size */
                shift = (int)(op >> 30);
                if (!shift && (op & 0x04800000u) == 0x04800000u) shift = 4;
            } else if ((op & 0x1f000000u) != 0x11000000u) return refuse(l, "an unknown instruction", o->in->name);
            if (low & ((1u << shift) - 1)) return refuse(l, "data at an odd address", o->in->name);
            op = (op & ~0x003ffc00u) | (low >> shift) << 10;
            break;
        }
        default: return refuse(l, "a relocation of a kind left to the system's linker", o->in->name);
        }
        if (out && r.r_type != ARM64_RELOC_UNSIGNED) memcpy(out + at, &op, 4);
        addend = 0;
    }
    return true;
}

static bool constant(const Atom *a) { return a->live && a->out >= O_CSTRING && a->out <= O_LIT16; }
static void merge_constants(Link *l) {
    size_t cap = 64, count = 0;
    for (int i = 0; i < l->atom_count; ++i) count += constant(&l->atoms[i]);
    while (cap < count * 2) cap *= 2;
    int *seen = arena_alloc(&l->a, cap * sizeof(int));
    for (size_t i = 0; i < cap; ++i) seen[i] = NONE;
    for (int i = 0; i < l->atom_count; ++i) {
        Atom *a = &l->atoms[i];
        if (!constant(a) || !a->size) continue;
        const Sect *s = &l->objs[a->obj].sects[a->sect];
        int r = first_rel(s, a->from);
        if (r < (int)s->h->nreloc && (uint32_t)s->rel[r].r_address < a->from + a->size) continue;
        const uint8_t *text = bytes_of(l, a);
        if (a->out == O_CSTRING) {
            if (text[a->size - 1] || memchr(text, 0, a->size - 1)) continue;  /* one string on its own */
        } else if (a->size != (4u << (a->out - O_LIT4))) continue;
        uint32_t h = 2166136261u;
        for (uint32_t n = 0; n < a->size; ++n) h = (h ^ text[n]) * 16777619u;
        size_t at = (h ^ (h >> 15)) & (cap - 1);
        for (; seen[at] != NONE; at = (at + 1) & (cap - 1)) {
            Atom *b = &l->atoms[seen[at]];
            if (b->out != a->out || b->size != a->size) continue;
            /* Layout preserves the offset within the input section's alignment. */
            if (l->objs[b->obj].sects[b->sect].h->align < s->h->align || ((a->from ^ b->from) & ((1u << s->h->align) - 1))) continue;
            if (!memcmp(bytes_of(l, b), text, a->size)) { a->same = seen[at]; break; }
        }
        if (a->same == NONE) seen[at] = i;
    }
}

static int by_fix(const void *pa, const void *pb) {
    const Fixup *a = pa, *b = pb;
    return a->addr < b->addr ? -1 : a->addr > b->addr;
}
static uint64_t up(uint64_t v, uint64_t to) { return (v + to - 1) & ~(to - 1); }
static void uleb(StrBuf *b, uint64_t v) { do { uint8_t c = v & 127; v >>= 7; sb_push_char(b, (char)(c | (v ? 128 : 0))); } while (v); }
static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void be64(uint8_t *p, uint64_t v) { be32(p, (uint32_t)(v >> 32)); be32(p + 4, (uint32_t)v); }

/* What dyld has to fill in, as chains through the pages of the data. */
static void write_fixups(Link *l, StrBuf *b, uint8_t *file, const uint64_t *seg_addr, const uint64_t *seg_size, const uint64_t *seg_off, int segs) {
    struct { uint32_t version, starts, imports, symbols, count, format, packed; } h = {0, 32, 0, 0, (uint32_t)l->import_count, 1, 0};
    uint32_t zero = 0;
    sb_push_len(b, (const char *)&h, sizeof(h)); sb_push_len(b, (const char *)&zero, 4);
    size_t starts = b->len;
    uint32_t count = (uint32_t)segs + 1, *info = zeroed(l, 4u * (count + 1));  /* the empty first segment, those with content, the link data */
    info[0] = count + 1;
    qsort(l->fix, (size_t)l->fix_count, sizeof(*l->fix), by_fix);
    size_t info_at = b->len;
    sb_push_len(b, (const char *)info, 4u * (count + 2 - 1)); sb_push_len(b, (const char *)&zero, 4);
    for (int s = 0, f = 0; s < segs; ++s) {
        while (f < l->fix_count && l->fix[f].addr < seg_addr[s]) ++f;
        if (f == l->fix_count || l->fix[f].addr >= seg_addr[s] + seg_size[s]) continue;
        while ((b->len - starts) % 8) sb_push_char(b, 0);
        uint32_t off = (uint32_t)(b->len - starts);
        memcpy(b->data + info_at + 4u * (unsigned)(s + 2), &off, 4);
        uint16_t pages = (uint16_t)((seg_size[s] + PAGE - 1) / PAGE);
        int last = f;
        while (last < l->fix_count && l->fix[last].addr < seg_addr[s] + seg_size[s]) ++last;
        pages = (uint16_t)((l->fix[last - 1].addr - seg_addr[s]) / PAGE + 1);
        struct { uint32_t size; uint16_t page, format; uint64_t offset; uint32_t max; uint16_t pages; } __attribute__((packed)) seg =
            {22u + 2u * pages, PAGE, 6, seg_addr[s] - BASE, 0, pages};
        sb_push_len(b, (const char *)&seg, sizeof(seg));
        for (uint16_t p = 0; p < pages; ++p) {
            uint64_t from = seg_addr[s] + (uint64_t)p * PAGE;
            uint16_t first = 0xffff;
            if (f < last && l->fix[f].addr < from + PAGE) first = (uint16_t)(l->fix[f].addr - from);
            sb_push_len(b, (const char *)&first, 2);
            for (; f < last && l->fix[f].addr < from + PAGE; ++f) {
                Fixup *x = &l->fix[f];
                uint64_t next = f + 1 < last && x[1].addr < from + PAGE ? (x[1].addr - x->addr) / 4 : 0;
                uint64_t v = x->import == NONE ? ((x->target - BASE) & 0xfffffffffull) | next << 51
                                               : (uint64_t)x->import | (uint64_t)x->addend << 24 | next << 51 | 1ull << 63;
                memcpy(file + seg_off[s] + (x->addr - seg_addr[s]), &v, 8);
            }
        }
    }
    while (b->len % 4) sb_push_char(b, 0);
    h.imports = (uint32_t)b->len;
    Global **by = zeroed(l, sizeof(*by) * (size_t)(l->import_count + 1));
    for (int g = 0; g < l->global_count; ++g) if (l->globals[g].import != NONE) by[l->globals[g].import] = &l->globals[g];
    uint32_t name = 1;
    for (int i = 0; i < l->import_count; ++i) {
        uint32_t v = (uint32_t)by[i]->lib | name << 9;
        sb_push_len(b, (const char *)&v, 4);
        name += (uint32_t)strlen(by[i]->name) + 1;
    }
    h.symbols = (uint32_t)b->len;
    sb_push_char(b, 0);
    for (int i = 0; i < l->import_count; ++i) sb_push_len(b, by[i]->name, strlen(by[i]->name) + 1);
    while (b->len % 8) sb_push_char(b, 0);
    memcpy(b->data, &h, sizeof(h));
}

typedef struct Place { uint64_t addr[O_COUNT], size[O_COUNT], seg_addr[4], seg_size[4]; uint32_t align[O_COUNT]; int seg_of[3], segs; } Place;

/* The debugging information of the program (the first object; the runtime has none), with the addresses that its code got, in a
 * file as `dsymutil` makes it. */
static bool write_debug(Link *l, const char *path, const Place *at, const uint8_t uuid[16], const StrBuf *table, const StrBuf *names) {
    const Obj *o = &l->objs[0];
    const struct section_64 *first = o->sect_count ? o->sects[0].h : NULL;
    int parts = 0;
    size_t commands = sizeof(struct uuid_command) + sizeof(struct build_version_command) + sizeof(struct symtab_command) + sizeof(struct segment_command_64) * (size_t)(at->segs + 2);
    for (int i = 0; i < o->sect_count; ++i) parts += same16(first[i].segname, "__DWARF");
    /* lldb finds the unit of an address in a table that the C compiler leaves out: here one unit, and where its code is. */
    uint64_t low = UINT64_MAX, high = 0;
    for (int i = 0; i < l->atom_count; ++i) {
        const Atom *t = &l->atoms[i];
        if (t->obj || !t->live || t->out != O_TEXT || t->same != NONE) continue;
        if (t->addr < low) low = t->addr;
        if (t->addr + t->size > high) high = t->addr + t->size;
    }
    struct { uint32_t len; uint16_t version; uint32_t unit; uint8_t address, segment; uint32_t gap; uint64_t from, size, end[2]; } __attribute__((packed)) ranges =
        {sizeof(ranges) - 4, 2, 0, 8, 0, 0, low, high - low, {0, 0}};
    bool ranged = parts && low < high;
    parts += ranged;
    for (int i = 0; i < O_COUNT; ++i) if (at->size[i]) commands += sizeof(struct section_64);
    commands += sizeof(struct section_64) * (size_t)parts;
    StrBuf b = {0};
    static const char zeros[4096];
#define ADD(T, ...) do { T c = __VA_ARGS__; sb_push_len(&b, (const char *)&c, sizeof(c)); } while (0)
    ADD(struct mach_header_64, {MH_MAGIC_64, CPU_TYPE_ARM64, CPU_SUBTYPE_ARM64_ALL, MH_DSYM, (uint32_t)(at->segs + 5), (uint32_t)commands, 0, 0});
    struct uuid_command id = {.cmd = LC_UUID, .cmdsize = sizeof(id)};
    memcpy(id.uuid, uuid, 16);
    sb_push_len(&b, (const char *)&id, sizeof(id));
    ADD(struct build_version_command, {LC_BUILD_VERSION, sizeof(c), PLATFORM_MACOS, o->minos, o->sdk ? o->sdk : o->minos, 0});
    uint32_t data = (uint32_t)up(sizeof(struct mach_header_64) + commands, 4096), names_at = data + (uint32_t)table->len, dwarf = (uint32_t)up(names_at + names->len, 4096);
    ADD(struct symtab_command, {LC_SYMTAB, sizeof(c), data, (uint32_t)(table->len / sizeof(struct nlist_64)), names_at, (uint32_t)names->len});
    ADD(struct segment_command_64, {.cmd = LC_SEGMENT_64, .cmdsize = sizeof(c), .segname = SEG_PAGEZERO, .vmsize = BASE});
    for (int g = 0; g <= 2; ++g) {
        int s = at->seg_of[g], n = 0;
        if (s == NONE) continue;
        for (int i = 0; i < O_COUNT; ++i) n += outs[i].segment == g && at->size[i];
        struct segment_command_64 c = {.cmd = LC_SEGMENT_64, .cmdsize = (uint32_t)(sizeof(c) + sizeof(struct section_64) * (size_t)n), .vmaddr = at->seg_addr[s], .vmsize = at->seg_size[s],
            .maxprot = g ? 3 : 5, .initprot = g ? 3 : 5, .nsects = (uint32_t)n};
        memcpy(c.segname, outs[g == 0 ? O_TEXT : g == 1 ? O_GOT : O_DATA].seg, strlen(outs[g == 0 ? O_TEXT : g == 1 ? O_GOT : O_DATA].seg));
        sb_push_len(&b, (const char *)&c, sizeof(c));
        for (int i = 0; i < O_COUNT; ++i) if (outs[i].segment == g && at->size[i]) {
            struct section_64 e = {.addr = at->addr[i], .size = at->size[i], .align = at->align[i], .flags = outs[i].flags};
            memcpy(e.sectname, outs[i].sect, strlen(outs[i].sect)); memcpy(e.segname, outs[i].seg, strlen(outs[i].seg));
            sb_push_len(&b, (const char *)&e, sizeof(e));
        }
    }
    uint64_t total = 0, vm = at->seg_addr[at->segs - 1] + at->seg_size[at->segs - 1];
    for (int i = 0; i < o->sect_count; ++i) if (same16(first[i].segname, "__DWARF")) total += first[i].size;
    if (ranged) total += sizeof(ranges);
    ADD(struct segment_command_64, {.cmd = LC_SEGMENT_64, .cmdsize = (uint32_t)(sizeof(c) + sizeof(struct section_64) * (size_t)parts), .segname = "__DWARF", .vmaddr = vm, .vmsize = up(total, PAGE),
        .fileoff = dwarf, .filesize = total, .maxprot = 7, .initprot = 3, .nsects = (uint32_t)parts});
    uint64_t to = 0;
    for (int i = 0; i < o->sect_count; ++i) if (same16(first[i].segname, "__DWARF")) {
        struct section_64 e = first[i];
        e.addr = vm + to; e.offset = dwarf + (uint32_t)to; e.align = 0; e.reloff = e.nreloc = 0; to += e.size;
        sb_push_len(&b, (const char *)&e, sizeof(e));
    }
    if (ranged) ADD(struct section_64, {.sectname = "__debug_aranges", .segname = "__DWARF", .addr = vm + to, .size = sizeof(ranges), .offset = dwarf + (uint32_t)to});
    sb_push_len(&b, zeros, data - b.len);
    if (table->len) sb_push_len(&b, table->data, table->len);
    sb_push_len(&b, names->data, names->len);
    sb_push_len(&b, zeros, dwarf - b.len);
    bool ok = true;
    for (int i = 0; ok && i < o->sect_count; ++i) {
        const struct section_64 *s = &first[i];
        if (!same16(s->segname, "__DWARF")) continue;
        if (s->offset > o->in->len || s->size > o->in->len - s->offset || s->reloff > o->in->len || s->nreloc > (o->in->len - s->reloff) / 8) { ok = refuse(l, "damaged object", o->in->name); break; }
        size_t start = b.len;
        sb_push_len(&b, (const char *)o->d + s->offset, s->size);
        for (uint32_t k = 0; ok && k < s->nreloc; ++k) {
            struct relocation_info r;
            memcpy(&r, o->d + s->reloff + 8 * (size_t)k, 8);
            uint8_t *slot = (uint8_t *)b.data + start + r.r_address;
            if (r.r_type != ARM64_RELOC_UNSIGNED || r.r_length != 3 || r.r_address < 0 || (uint64_t)r.r_address + 8 > s->size) { ok = refuse(l, "debugging information of an unknown form", o->in->name); break; }
            uint64_t v = load(slot, 8);
            Target t = {NONE, NONE, 0, false};
            if (r.r_extern) {
                ok = symbol_target(l, 0, (int)r.r_symbolnum, &t);
                if (ok && t.global == NONE) v += address(l, &t);
            } else if ((t.atom = atom_at(l, 0, v)) != NONE) v = l->atoms[t.atom].addr + (v - o->sects[l->atoms[t.atom].sect].h->addr) - l->atoms[t.atom].from;
            memcpy(slot, &v, 8);
        }
    }
    if (ranged) sb_push_len(&b, (const char *)&ranges, sizeof(ranges));
    ok = ok && (clack_write_file_atomic(path, b.data, b.len) || refuse(l, "cannot write", path));
    sb_free(&b);
    return ok;
}

static bool link_all(Link *l, const LinkInput *in, int count, const LinkOptions *opt, const char *path) {
    l->system = dlopen("/usr/lib/libSystem.B.dylib", RTLD_LAZY | RTLD_NOLOAD);
    l->objs = zeroed(l, sizeof(Obj) * (size_t)count); l->obj_count = count;
    for (int i = 0; i < count; ++i) {
        l->objs[i].in = &in[i]; l->objs[i].d = in[i].data;
        if ((uintptr_t)in[i].data % 8) return refuse(l, "an object at an odd address", in[i].name);
        if (!read_object(l, &l->objs[i], opt->debug && !i)) return false;
    }
    int entry = global_named(l, "_main");
    if (l->globals[entry].obj == NONE) return refuse(l, "undefined symbol", "_main");
    Target start;  /* not always the start of a piece: an object can be one as a whole, with a function of the program before it */
    if (!symbol_target(l, l->globals[entry].obj, l->globals[entry].sym, &start)) return false;
    int main_atom = start.atom;
    reach(l, main_atom);
    for (int i = 0; opt->debug && i < l->atom_count && !l->atoms[i].obj; ++i) reach(l, i);
    for (int i = 0; i < l->work_count; ++i) {
        Atom *a = &l->atoms[l->work[i]];
        a->out = l->objs[a->obj].sects[a->sect].kind;
        if (!relocate(l, a, NULL, opt)) return false;
    }
    merge_constants(l);
    bool curl = false;
    for (int g = 0; g < l->global_count; ++g) if (l->globals[g].import != NONE && l->globals[g].lib == 2) curl = true;

    /* Sizes first: what each output section holds, and where. */
    uint64_t size[O_COUNT] = {0}, addr[O_COUNT] = {0}, seg_addr[4] = {0}, seg_size[4] = {0}, seg_file[4] = {0}, seg_off[4] = {0};
    uint32_t align[O_COUNT] = {0};
    align[O_STUBS] = 2; align[O_GOT] = align[O_THREAD_VARS] = 3;
    size[O_STUBS] = 12u * (unsigned)l->stub_count; size[O_GOT] = 8u * (unsigned)l->got_count;
    int *members[O_COUNT] = {0}, member_count[O_COUNT] = {0}, member_cap[O_COUNT] = {0};
    for (int i = 0; i < l->atom_count; ++i) {
        Atom *a = &l->atoms[i];
        if (!a->live || a->same != NONE) continue;
        const Sect *s = &l->objs[a->obj].sects[a->sect];
        uint64_t to = 1ull << s->h->align, want = a->from & (to - 1);
        if (s->kind == O_TEXT && to < 4) return refuse(l, "code that is not aligned", l->objs[a->obj].in->name);
        uint64_t at = up(size[a->out], to) + want;
        if (at - to >= size[a->out] && at >= to) at -= to;
        a->addr = at; size[a->out] = at + a->size;
        if (s->h->align > align[a->out]) align[a->out] = s->h->align;
        PUSH(l, members[a->out], member_count[a->out], member_cap[a->out], i);
    }
    bool has_const = size[O_GOT] || size[O_CONST_DATA], has_data = size[O_DATA] || size[O_THREAD_VARS] || size[O_THREAD_DATA] || size[O_THREAD_BSS] || size[O_BSS];
    align[O_THREAD_DATA] = align[O_THREAD_BSS] = align[O_THREAD_DATA] > align[O_THREAD_BSS] ? align[O_THREAD_DATA] : align[O_THREAD_BSS];
    int sections = 0, segs = 0, seg_of[3] = {0, NONE, NONE};
    for (int i = 0; i < O_COUNT; ++i) sections += size[i] != 0;
    seg_of[0] = segs++;
    if (has_const) seg_of[1] = segs++;
    if (has_data) seg_of[2] = segs++;
    static const char libsystem[] = "/usr/lib/libSystem.B.dylib", libcurl[] = "/usr/lib/libcurl.4.dylib", dyld[] = "/usr/lib/dyld";
    size_t commands = sizeof(struct segment_command_64) * (size_t)(segs + 2) + sizeof(struct section_64) * (size_t)sections +
        sizeof(struct linkedit_data_command) * 3 + sizeof(struct symtab_command) + sizeof(struct dysymtab_command) +
        up(sizeof(struct dylinker_command) + sizeof(dyld), 8) + sizeof(struct uuid_command) + sizeof(struct build_version_command) +
        sizeof(struct entry_point_command) + up(sizeof(struct dylib_command) + sizeof(libsystem), 8) +
        (curl ? up(sizeof(struct dylib_command) + sizeof(libcurl), 8) : 0);
    uint64_t at = BASE + sizeof(struct mach_header_64) + commands + 64;  /* some room for tools that add to the header */
    for (int i = 0; i <= O_CONST; ++i) if (size[i]) { at = up(at, 1ull << align[i]); addr[i] = at; at += size[i]; }
    seg_addr[0] = BASE; seg_size[0] = up(at - BASE, PAGE); seg_file[0] = seg_size[0]; seg_off[0] = 0;
    for (int g = 1; g <= 2; ++g) {
        if (seg_of[g] == NONE) continue;
        int s = seg_of[g];
        seg_addr[s] = seg_addr[s - 1] + seg_size[s - 1]; seg_off[s] = seg_off[s - 1] + seg_file[s - 1];
        uint64_t end = at = seg_addr[s];
        for (int i = O_GOT; i <= O_BSS; ++i) if (outs[i].segment == g && size[i]) {
            at = up(at, 1ull << align[i]); addr[i] = at; at += size[i];
            if (!EMPTY(i)) end = at;
        }
        seg_size[s] = up(at - seg_addr[s], PAGE); seg_file[s] = up(end - seg_addr[s], PAGE);
    }
    for (int i = 0; i < l->atom_count; ++i) if (l->atoms[i].live && l->atoms[i].same == NONE) l->atoms[i].addr += addr[l->atoms[i].out];
    l->got_at = addr[O_GOT]; l->stubs_at = addr[O_STUBS]; l->threads_at = size[O_THREAD_DATA] ? addr[O_THREAD_DATA] : addr[O_THREAD_BSS];
    uint64_t data_end = seg_off[segs - 1] + seg_file[segs - 1];

    /* Then the content. */
    uint8_t *file = calloc(1, data_end ? data_end : 1);
    if (!file) return refuse(l, "out of memory", NULL);
    bool ok = true;
    for (int i = 0; ok && i < O_COUNT; ++i) for (int k = 0; ok && !EMPTY(i) && k < member_count[i]; ++k) {
        Atom *a = &l->atoms[members[i][k]];
        uint8_t *to = file + seg_off[seg_of[outs[i].segment]] + (a->addr - seg_addr[seg_of[outs[i].segment]]);
        memcpy(to, bytes_of(l, a), a->size);
        ok = relocate(l, a, to, opt);
    }
    Global **slots = zeroed(l, sizeof(*slots) * (size_t)(l->got_count + 1)), **stubs = zeroed(l, sizeof(*stubs) * (size_t)(l->stub_count + 1));
    for (int g = 0; g < l->global_count; ++g) {
        if (l->globals[g].got != NONE) slots[l->globals[g].got] = &l->globals[g];
        if (l->globals[g].stub != NONE) stubs[l->globals[g].stub] = &l->globals[g];
    }
    for (int i = 0; i < l->got_count; ++i) PUSH(l, l->fix, l->fix_count, l->fix_cap, ((Fixup){l->got_at + 8u * (unsigned)i, slots[i]->import, 0, 0}));
    for (int i = 0; i < l->stub_count; ++i) {
        uint64_t here = l->stubs_at + 12u * (unsigned)i, slot = l->got_at + 8u * (unsigned)stubs[i]->got;
        int64_t pages = ((int64_t)(slot & ~0xfffull) - (int64_t)(here & ~0xfffull)) >> 12;
        uint32_t code[3] = {0x90000010u | ((uint32_t)pages & 3) << 29 | ((uint32_t)(pages >> 2) & 0x7ffff) << 5,
                            0xf9400210u | (uint32_t)((slot & 0xfff) >> 3) << 10, 0xd61f0200u};
        memcpy(file + (here - BASE), code, sizeof(code));
    }
    StrBuf edit = {0};  /* all that follows the last segment with content */
    if (ok) write_fixups(l, &edit, file, seg_addr, seg_file, seg_off, segs);
    uint32_t fix_size = (uint32_t)edit.len;
    /* Where functions begin, for tools that show where a program is. */
    uint64_t was = BASE;
    for (int k = 0; k < member_count[O_TEXT]; ++k) {
        uint64_t to = l->atoms[members[O_TEXT][k]].addr;
        if (to != was) uleb(&edit, to - was);
        was = to;
    }
    sb_push_char(&edit, 0);
    while (edit.len % 8) sb_push_char(&edit, 0);
    uint32_t start_size = (uint32_t)edit.len - fix_size;
    /* Names: those of the program's own functions and the runtime's public ones, then the system's. */
    StrBuf names = {0}, table = {0};
    sb_push_char(&names, ' '); sb_push_char(&names, 0);
    uint32_t local = 0, public = 0, undefined = 0;
    int first_section[O_COUNT];
    for (int i = 0, n = 1; i < O_COUNT; ++i) first_section[i] = size[i] ? n++ : 0;
    for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < count; ++i) {
        Obj *o = &l->objs[i];
        if (!opt->symbols || (!pass && in[i].runtime)) continue;
        for (int y = 0; y < o->sym_count; ++y) {
            int a = o->sym_atom[y];
            const char *name = o->strs + o->syms[y].n_un.n_strx;
            bool ext = (o->syms[y].n_type & N_EXT) != 0;
            if (a == NONE || !l->atoms[a].live || l->atoms[a].same != NONE || ext != (pass == 1) || *name == 'l' || *name == 'L' || !*name) continue;
            if (in[i].runtime && l->atoms[a].out != O_TEXT) continue;
            struct nlist_64 e = {.n_un.n_strx = (uint32_t)names.len, .n_type = (uint8_t)(N_SECT | (pass ? N_EXT : 0)), .n_sect = (uint8_t)first_section[l->atoms[a].out],
                .n_value = l->atoms[a].addr + (o->syms[y].n_value - o->sects[l->atoms[a].sect].h->addr - l->atoms[a].from)};
            sb_push_len(&table, (const char *)&e, sizeof(e)); sb_push_len(&names, name, strlen(name) + 1);
            if (pass) ++public; else ++local;
        }
    }
    uint32_t *symbol_of = zeroed(l, sizeof(uint32_t) * (size_t)(l->import_count + 1));
    for (int g = 0; g < l->global_count; ++g) {
        if (l->globals[g].import == NONE) continue;
        struct nlist_64 e = {.n_un.n_strx = (uint32_t)names.len, .n_type = N_UNDF | N_EXT, .n_desc = (uint16_t)(l->globals[g].lib << 8)};
        symbol_of[l->globals[g].import] = local + public + undefined++;
        sb_push_len(&table, (const char *)&e, sizeof(e)); sb_push_len(&names, l->globals[g].name, strlen(l->globals[g].name) + 1);
    }
    uint32_t sym_at = (uint32_t)edit.len;
    if (table.len) sb_push_len(&edit, table.data, table.len);
    uint32_t indirect_at = (uint32_t)edit.len;
    for (int i = 0; i < l->stub_count; ++i) sb_push_len(&edit, (const char *)&symbol_of[stubs[i]->import], 4);
    for (int i = 0; i < l->got_count; ++i) sb_push_len(&edit, (const char *)&symbol_of[slots[i]->import], 4);
    uint32_t names_at = (uint32_t)edit.len;
    sb_push_len(&edit, names.data, names.len);
    while (edit.len % 8) sb_push_char(&edit, 0);
    uint32_t names_size = (uint32_t)edit.len - names_at;
    while ((data_end + edit.len) % 16) sb_push_char(&edit, 0);

    /* The signature every arm64 program needs: a hash of each page, not a statement of who made it. */
    uint64_t signed_end = data_end + edit.len, total;
    size_t ident = strlen(opt->name) + 1, hashes = (size_t)((signed_end + 4095) / 4096), directory = 88 + ident + 32 * hashes, blob = 20 + directory;
    uint64_t edit_size = edit.len + up(blob, 16);
    total = data_end + edit_size;
    uint8_t *whole = ok ? realloc(file, total) : NULL;
    if (!whole) { free(file); sb_free(&edit); sb_free(&names); sb_free(&table); return ok ? refuse(l, "out of memory", NULL) : false; }
    file = whole;
    memcpy(file + data_end, edit.data, edit.len);
    memset(file + data_end + edit.len, 0, (size_t)(edit_size - edit.len));
    sb_free(&edit);

    uint8_t *p = file;
#define WRITE(...) do { __VA_ARGS__; memcpy(p, &c, sizeof(c)); p += sizeof(c); } while (0)
    WRITE(struct mach_header_64 c = {MH_MAGIC_64, CPU_TYPE_ARM64, CPU_SUBTYPE_ARM64_ALL, MH_EXECUTE, (uint32_t)(segs + 2 + 10 + curl), (uint32_t)commands,
        MH_NOUNDEFS | MH_DYLDLINK | MH_TWOLEVEL | MH_PIE | (size[O_THREAD_VARS] ? MH_HAS_TLV_DESCRIPTORS : 0), 0});
    WRITE(struct segment_command_64 c = {.cmd = LC_SEGMENT_64, .cmdsize = sizeof(c), .segname = SEG_PAGEZERO, .vmsize = BASE});
    for (int g = 0; g <= 2; ++g) {
        int s = seg_of[g], n = 0;
        if (s == NONE) continue;
        for (int i = 0; i < O_COUNT; ++i) n += outs[i].segment == g && size[i];
        WRITE(struct segment_command_64 c = {.cmd = LC_SEGMENT_64, .cmdsize = (uint32_t)(sizeof(c) + sizeof(struct section_64) * (size_t)n), .vmaddr = seg_addr[s], .vmsize = seg_size[s],
            .fileoff = seg_off[s], .filesize = seg_file[s], .maxprot = g ? 3 : 5, .initprot = g ? 3 : 5, .nsects = (uint32_t)n, .flags = g == 1 ? SG_READ_ONLY : 0};
            memcpy(c.segname, g == 0 ? "__TEXT" : g == 1 ? "__DATA_CONST" : "__DATA", g == 0 ? 6 : g == 1 ? 12 : 6));
        for (int i = 0; i < O_COUNT; ++i) if (outs[i].segment == g && size[i])
            WRITE(struct section_64 c = {.addr = addr[i], .size = size[i], .offset = EMPTY(i) ? 0 : (uint32_t)(seg_off[s] + addr[i] - seg_addr[s]), .align = align[i], .flags = outs[i].flags,
                .reserved1 = i == O_GOT ? (uint32_t)l->stub_count : 0, .reserved2 = i == O_STUBS ? 12 : 0};
                memcpy(c.sectname, outs[i].sect, strlen(outs[i].sect)); memcpy(c.segname, outs[i].seg, strlen(outs[i].seg)));
    }
    WRITE(struct segment_command_64 c = {.cmd = LC_SEGMENT_64, .cmdsize = sizeof(c), .segname = SEG_LINKEDIT, .vmaddr = seg_addr[segs - 1] + seg_size[segs - 1], .vmsize = up(edit_size, PAGE),
        .fileoff = data_end, .filesize = edit_size, .maxprot = 1, .initprot = 1});
    uint32_t e0 = (uint32_t)data_end;
    WRITE(struct linkedit_data_command c = {LC_DYLD_CHAINED_FIXUPS, sizeof(c), e0, fix_size});
    WRITE(struct symtab_command c = {LC_SYMTAB, sizeof(c), e0 + sym_at, local + public + undefined, e0 + names_at, names_size});
    WRITE(struct dysymtab_command c = {.cmd = LC_DYSYMTAB, .cmdsize = sizeof(c), .nlocalsym = local, .iextdefsym = local, .nextdefsym = public, .iundefsym = local + public, .nundefsym = undefined,
        .indirectsymoff = e0 + indirect_at, .nindirectsyms = (uint32_t)(l->stub_count + l->got_count)});
#define NAMED(T, text, ...) do { T c = __VA_ARGS__; c.cmdsize = (uint32_t)up(sizeof(c) + sizeof(text), 8); \
        memcpy(p, &c, sizeof(c)); memcpy(p + sizeof(c), text, sizeof(text)); p += c.cmdsize; } while (0)
    NAMED(struct dylinker_command, dyld, {.cmd = LC_LOAD_DYLINKER, .name.offset = sizeof(struct dylinker_command)});
    uint8_t *uuid = p + 8;
    WRITE(struct uuid_command c = {.cmd = LC_UUID, .cmdsize = sizeof(c)});
    WRITE(struct build_version_command c = {LC_BUILD_VERSION, sizeof(c), PLATFORM_MACOS, l->objs[0].minos, l->objs[0].sdk ? l->objs[0].sdk : l->objs[0].minos, 0});
    WRITE(struct entry_point_command c = {LC_MAIN, sizeof(c), address(l, &start) - BASE, 0});
    NAMED(struct dylib_command, libsystem, {.cmd = LC_LOAD_DYLIB, .dylib = {.name.offset = sizeof(struct dylib_command), .timestamp = 2, .current_version = 0x05000000, .compatibility_version = 0x10000}});
    if (curl) NAMED(struct dylib_command, libcurl, {.cmd = LC_LOAD_DYLIB, .dylib = {.name.offset = sizeof(struct dylib_command), .timestamp = 2, .current_version = 0x90000, .compatibility_version = 0x70000}});
    WRITE(struct linkedit_data_command c = {LC_FUNCTION_STARTS, sizeof(c), e0 + fix_size, start_size});
    WRITE(struct linkedit_data_command c = {LC_CODE_SIGNATURE, sizeof(c), (uint32_t)signed_end, (uint32_t)(total - signed_end)});
    if ((size_t)(p - file) != sizeof(struct mach_header_64) + commands) { free(file); sb_free(&names); sb_free(&table); return refuse(l, "the header has the wrong size", NULL); }

    uint8_t *sig = file + signed_end, *cd = sig + 20, *hash = cd + 88 + ident;
    be32(sig, 0xfade0cc0); be32(sig + 4, (uint32_t)blob); be32(sig + 8, 1); be32(sig + 12, 0); be32(sig + 16, 20);
    be32(cd, 0xfade0c02); be32(cd + 4, (uint32_t)directory); be32(cd + 8, 0x20400); be32(cd + 12, 0x20002);
    be32(cd + 16, (uint32_t)(88 + ident)); be32(cd + 20, 88); be32(cd + 24, 0); be32(cd + 28, (uint32_t)hashes); be32(cd + 32, (uint32_t)signed_end);
    cd[36] = 32; cd[37] = 2; cd[38] = 0; cd[39] = 12;
    be64(cd + 64, 0); be64(cd + 72, seg_file[0]); be64(cd + 80, 1);
    memcpy(cd + 88, opt->name, ident);
    for (size_t i = 0; i < hashes; ++i) {
        size_t from = i * 4096, n = (size_t)signed_end - from < 4096 ? (size_t)signed_end - from : 4096;
        clack_sha256_raw(file + from, n, hash + 32 * i);
    }
    uint8_t id[32];
    clack_sha256_raw(hash, 32 * hashes, id);
    memcpy(uuid, id, 16); uuid[6] = (uint8_t)((uuid[6] & 15) | 64); uuid[8] = (uint8_t)((uuid[8] & 63) | 128);
    clack_sha256_raw(file, signed_end < 4096 ? (size_t)signed_end : 4096, hash);
    ok = clack_write_file_atomic(path, (const char *)file, (size_t)total) || refuse(l, "cannot write", path);
    if (ok && opt->debug) {
        Place place = {.segs = segs};
        memcpy(place.addr, addr, sizeof(addr)); memcpy(place.size, size, sizeof(size)); memcpy(place.align, align, sizeof(align));
        memcpy(place.seg_addr, seg_addr, sizeof(seg_addr)); memcpy(place.seg_size, seg_size, sizeof(seg_size)); memcpy(place.seg_of, seg_of, sizeof(seg_of));
        ok = write_debug(l, opt->debug, &place, uuid, &table, &names);
    }
    sb_free(&names); sb_free(&table); free(file);
    return ok;
}

bool clack_has_linker(void) { return true; }
bool clack_link_native(const LinkInput *in, int count, const LinkOptions *opt, const char *path, char *why, size_t why_cap) {
    Link l = {.why = why, .why_cap = why_cap};
    *why = 0;
    arena_init(&l.a);
    bool ok = link_all(&l, in, count, opt, path);
    arena_free(&l.a);
    return ok;
}
#elif !(defined(__linux__) && defined(__GLIBC__) && defined(__LP64__) && (defined(__aarch64__) || defined(__x86_64__)))  /* elf.c */
bool clack_has_linker(void) { return false; }
bool clack_link_native(const LinkInput *in, int count, const LinkOptions *opt, const char *path, char *why, size_t why_cap) {
    (void)in; (void)count; (void)opt; (void)path;
    snprintf(why, why_cap, "no linker of its own for this system");
    return false;
}
#endif
