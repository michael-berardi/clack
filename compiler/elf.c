/* Clack Stage 0: a small linker for Linux executables on arm64 and x86-64, with the GNU C library.
 *
 * Like macho.c it takes the object of the program and those of the runtime, and makes an executable that needs only the
 * system's own C library. Whatever is not known here is not an error: `false` is returned with the reason, and the caller asks
 * the system's linker, whose messages are the ones to show. The result is what `ld -pie -z relro -z now --gc-sections` makes,
 * without the files that only old C libraries need. */
#define _GNU_SOURCE
#include "clack.h"
#include "linker.h"

#if defined(__linux__) && defined(__GLIBC__) && defined(__LP64__) && (defined(__aarch64__) || defined(__x86_64__))
#include <dlfcn.h>
#include <elf.h>
#include <link.h>

#define NONE (-1)
#define ALIGN 0x10000u   /* the largest page there is: arm64 kernels have pages of 4, 16 or 64 KB */
#ifdef __aarch64__
#define ARM 1
#define MACHINE EM_AARCH64
#define T(arm, x86) (arm)
#else
#define ARM 0
#define MACHINE EM_X86_64
#define T(arm, x86) (x86)
#endif
#define STUB T(12u, 8u)

enum { O_RODATA, O_TEXT, O_RELRO, O_DATA, O_BSS, O_TDATA, O_TBSS, O_COUNT, O_SKIP, O_FRAME, O_DEBUG, O_REFUSE };

typedef struct Piece { uint32_t from, size; uint64_t addr; bool live; } Piece;  /* one constant of a section whose equal constants are kept once */
typedef struct Sect {
    const Elf64_Shdr *h;
    const char *name;
    const Elf64_Rela *rel;
    int rel_count, out, piece_count, debug;
    uint64_t addr;       /* in its output section first, then in the program */
    Piece *pieces;
    bool live;
} Sect;
typedef struct Obj {
    const LinkInput *in;
    const uint8_t *d;
    Sect *sects;
    int sect_count, sym_count;
    const Elf64_Sym *syms;
    const char *strs;
    int *ref;            /* the global that each symbol is, or NONE */
} Obj;
enum { LIBS = 3 };
typedef struct Library { const char *name; const Elf64_Sym *syms; const char *strs; const uint16_t *version; const uint8_t *versions; const uint32_t *hash; } Library;
typedef struct Global { const char *name; int obj, sym, import, got, stub, lib, version; } Global;  /* obj NONE: a library has it */
typedef struct Target { int obj, sect, piece, global; int64_t off; } Target;
typedef struct Frame { uint32_t at; int obj, sect; int64_t off; } Frame;      /* where in .eh_frame the entry of a function is */
typedef struct Debug { const char *name; uint64_t size, at; uint32_t type, entry; uint64_t flags; } Debug;

typedef struct Link {
    Arena a;
    Obj *objs;
    int obj_count;
    Global *globals;
    int global_count, global_cap;
    int *table;
    size_t table_cap;
    int *work;           /* pairs: object, section */
    int work_count, work_cap;
    Frame *frames;
    int frame_count, frame_cap;
    Debug *debug;
    int debug_count, debug_cap;
    Elf64_Rela *rela;
    int rela_count, rela_cap;
    int import_count, stub_count, got_count, pointers, plain;
    uint64_t got_at, stubs_at;
    uint64_t threads_at;  /* what a new thread's variables hold begins here, */
    int64_t thread_from;  /* and they are this far from the thread's own pointer */
    Library libs[LIBS];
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
        int next_ = (cap) ? 2 * (cap) : 128; \
        void *grown_ = arena_alloc(&(l)->a, sizeof(*(list)) * (size_t)next_); \
        if (count) memcpy(grown_, (list), sizeof(*(list)) * (size_t)(count)); \
        (list) = grown_; (cap) = next_; \
    } \
    (list)[(count)++] = (value); \
} while (0)
static uint64_t up(uint64_t v, uint64_t to) { return to > 1 ? (v + to - 1) / to * to : v; }
static bool starts(const char *s, const char *with) { return !strncmp(s, with, strlen(with)); }
static uint32_t word(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint32_t gnu_hash(const char *s) { uint32_t h = 5381; for (; *s; ++s) h = h * 33 + (uint8_t)*s; return h; }

static int global_named(Link *l, const char *name) {
    if ((size_t)l->global_count * 2 >= l->table_cap) {
        size_t cap = l->table_cap ? l->table_cap * 2 : 1024;
        int *t = arena_alloc(&l->a, cap * sizeof(int));
        for (size_t i = 0; i < cap; ++i) t[i] = NONE;
        for (int g = 0; g < l->global_count; ++g) {
            size_t at = gnu_hash(l->globals[g].name) & (cap - 1);
            while (t[at] != NONE) at = (at + 1) & (cap - 1);
            t[at] = g;
        }
        l->table = t; l->table_cap = cap;
    }
    size_t at = gnu_hash(name) & (l->table_cap - 1);
    for (; l->table[at] != NONE; at = (at + 1) & (l->table_cap - 1)) if (!strcmp(l->globals[l->table[at]].name, name)) return l->table[at];
    l->table[at] = l->global_count;
    PUSH(l, l->globals, l->global_count, l->global_cap, ((Global){name, NONE, NONE, NONE, NONE, NONE, 0, 0}));
    return l->global_count - 1;
}

/* ---- The C library: what it has, and under which version ---- */
static bool open_library(Link *l, int i) {
    /* The loader has the guard that compilers on arm64 protect the stack with. */
    static const char *const names[LIBS] = {"libc.so.6", "libm.so.6", ARM ? "ld-linux-aarch64.so.1" : "ld-linux-x86-64.so.2"};
    const char *name = names[i];
    Library *lib = &l->libs[i];
    if (lib->name) return lib->syms != NULL;
    lib->name = name;
    void *h = dlopen(name, RTLD_LAZY | RTLD_LOCAL);  /* it stays: this process has it already, or is about to end */
    struct link_map *map = NULL;
    if (!h || dlinfo(h, RTLD_DI_LINKMAP, &map) || !map) return false;
    const Elf64_Sym *syms = NULL;
    for (const Elf64_Dyn *d = map->l_ld; d->d_tag != DT_NULL; ++d) {
        const uint8_t *p = (const uint8_t *)(d->d_un.d_ptr < map->l_addr ? d->d_un.d_ptr + map->l_addr : d->d_un.d_ptr);
        if (d->d_tag == DT_SYMTAB) syms = (const void *)p;
        else if (d->d_tag == DT_STRTAB) lib->strs = (const void *)p;
        else if (d->d_tag == DT_VERSYM) lib->version = (const void *)p;
        else if (d->d_tag == DT_VERDEF) lib->versions = p;
        else if (d->d_tag == DT_GNU_HASH) lib->hash = (const void *)p;
    }
    if (lib->strs && lib->version && lib->versions && lib->hash) lib->syms = syms;
    return lib->syms != NULL;
}
/* The version of a symbol that new programs are linked with, or 0 when the library does not have it. */
static int version_in(const Library *lib, const char *name) {
    uint32_t h = gnu_hash(name), buckets = lib->hash[0], first = lib->hash[1], bloom = lib->hash[2];
    const uint32_t *bucket = lib->hash + 4 + 2 * bloom, *chain = bucket + buckets;
    uint32_t i = bucket[h % buckets];
    if (i < first) return 0;
    for (;; ++i) {
        uint32_t c = chain[i - first];
        if ((c | 1) == (h | 1) && !(lib->version[i] & 0x8000) && lib->syms[i].st_shndx != SHN_UNDEF && ELF64_ST_TYPE(lib->syms[i].st_info) != STT_TLS &&
            !strcmp(lib->strs + lib->syms[i].st_name, name)) return lib->version[i] > 1 ? lib->version[i] : 0;
        if (c & 1) return 0;
    }
}
static const Elf64_Verdef *version_of(const Library *lib, int version) {
    for (const uint8_t *p = lib->versions;; ) {
        const Elf64_Verdef *v = (const void *)p;
        if (v->vd_ndx == version) return v;
        if (!v->vd_next) return NULL;
        p += v->vd_next;
    }
}
static bool from_library(Link *l, int g) {
    Global *s = &l->globals[g];
    if (s->import != NONE) return true;
    for (int i = 0; i < LIBS; ++i) if (open_library(l, i) && (s->version = version_in(&l->libs[i], s->name)) && version_of(&l->libs[i], s->version)) {
        s->lib = i; s->import = l->import_count++;
        return true;
    }
    return refuse(l, "undefined symbol", s->name);
}

/* ---- Reading an object ---- */
static int kind_of(const Elf64_Shdr *h, const char *name) {
    const uint64_t known = SHF_WRITE | SHF_ALLOC | SHF_EXECINSTR | SHF_MERGE | SHF_STRINGS | SHF_INFO_LINK | SHF_TLS;
    if (h->sh_type == SHT_GROUP || h->sh_type == SHT_SYMTAB_SHNDX) return O_REFUSE;
    if (!(h->sh_flags & SHF_ALLOC)) {
        if (!strcmp(name, ".note.GNU-stack")) return h->sh_flags & SHF_EXECINSTR ? O_REFUSE : O_SKIP;
        return !starts(name, ".debug_") ? O_SKIP : h->sh_flags & ~known || h->sh_type != SHT_PROGBITS ? O_REFUSE : O_DEBUG;
    }
    if (h->sh_type == SHT_NOTE) return O_SKIP;
    if (!strcmp(name, ".eh_frame")) return h->sh_type == SHT_NOBITS ? O_REFUSE : O_FRAME;
    /* What runs before and after main, by the name alone in old objects. */
    static const char *const around[] = {".init", ".fini", ".ctors", ".dtors", ".preinit_array"};
    for (int i = 0; i < 5; ++i) if (starts(name, around[i])) return O_REFUSE;
    if (h->sh_flags & ~known || (h->sh_type != SHT_PROGBITS && h->sh_type != SHT_NOBITS)) return O_REFUSE;
    bool text = h->sh_flags & SHF_EXECINSTR, written = h->sh_flags & SHF_WRITE, empty = h->sh_type == SHT_NOBITS;
    if (text) return written || empty || h->sh_flags & SHF_TLS ? O_REFUSE : O_TEXT;
    if (h->sh_flags & SHF_TLS) return !written ? O_REFUSE : empty ? O_TBSS : O_TDATA;
    if (!written) return empty ? O_REFUSE : O_RODATA;
    return empty ? O_BSS : starts(name, ".data.rel.ro") ? O_RELRO : O_DATA;
}
static bool within(const Elf64_Rela *r, const Sect *s, uint64_t bytes) { return s->h->sh_size >= bytes && r->r_offset <= s->h->sh_size - bytes; }
static bool damaged(Link *l, const Obj *o) { return refuse(l, "damaged object", o->in->name); }

static bool cut(Link *l, Obj *o, Sect *s) {
    uint64_t each = s->h->sh_entsize, size = s->h->sh_size;
    const uint8_t *in = o->d + s->h->sh_offset;
    int cap = 0;
    if (s->h->sh_flags & SHF_STRINGS) {
        if (each != 1 || !size || in[size - 1]) return refuse(l, "strings of an unknown form", s->name);
        for (uint64_t at = 0; at < size; ) {
            uint32_t n = (uint32_t)strlen((const char *)in + at) + 1;
            PUSH(l, s->pieces, s->piece_count, cap, ((Piece){(uint32_t)at, n, 0, false}));
            at += n;
            /* Between aligned strings there are zeros, which are not strings. */
            for (; s->h->sh_addralign > 1 && at < size && at % s->h->sh_addralign && !in[at]; ++at) s->pieces[s->piece_count - 1].size++;
        }
    } else {
        if (!each || size % each) return refuse(l, "constants of an unknown form", s->name);
        for (uint64_t at = 0; at < size; at += each) PUSH(l, s->pieces, s->piece_count, cap, ((Piece){(uint32_t)at, (uint32_t)each, 0, false}));
    }
    return true;
}

static bool read_object(Link *l, int which) {
    Obj *o = &l->objs[which];
    const uint8_t *d = o->d;
    size_t len = o->in->len;
    const Elf64_Ehdr *e = (const void *)d;
    if (len < sizeof(*e) || memcmp(e->e_ident, ELFMAG, SELFMAG) || e->e_ident[EI_CLASS] != ELFCLASS64 || e->e_ident[EI_DATA] != ELFDATA2LSB || e->e_type != ET_REL || e->e_machine != MACHINE ||
        e->e_shentsize != sizeof(Elf64_Shdr) || !e->e_shnum || e->e_shoff > len || e->e_shnum > (len - e->e_shoff) / sizeof(Elf64_Shdr) || e->e_shstrndx >= e->e_shnum)
        return refuse(l, "not an object for this machine", o->in->name);
    const Elf64_Shdr *h = (const void *)(d + e->e_shoff);
    o->sect_count = e->e_shnum;
    o->sects = zeroed(l, sizeof(Sect) * (size_t)o->sect_count);
    for (int i = 0; i < o->sect_count; ++i) {
        if (h[i].sh_type != SHT_NOBITS && (h[i].sh_offset > len || h[i].sh_size > len - h[i].sh_offset)) return damaged(l, o);
        if (h[i].sh_type == SHT_STRTAB && (!h[i].sh_size || d[h[i].sh_offset + h[i].sh_size - 1])) return damaged(l, o);
        if (h[i].sh_size > UINT32_MAX / 2 || (h[i].sh_addralign & (h[i].sh_addralign - 1)) || h[i].sh_addralign > 4096) return refuse(l, "a section too large", o->in->name);
    }
    const Elf64_Shdr *names = &h[e->e_shstrndx];
    if (names->sh_type != SHT_STRTAB) return damaged(l, o);
    for (int i = 0; i < o->sect_count; ++i) {
        Sect *s = &o->sects[i];
        s->h = &h[i]; s->debug = NONE;
        if (h[i].sh_name >= names->sh_size) return damaged(l, o);
        s->name = (const char *)d + names->sh_offset + h[i].sh_name;
        if (h[i].sh_type == SHT_SYMTAB) {
            if (o->syms || h[i].sh_link >= e->e_shnum || h[h[i].sh_link].sh_type != SHT_STRTAB) return damaged(l, o);
            o->syms = (const void *)(d + h[i].sh_offset); o->sym_count = (int)(h[i].sh_size / sizeof(Elf64_Sym));
            o->strs = (const char *)d + h[h[i].sh_link].sh_offset;
            for (int y = 0; y < o->sym_count; ++y) if (o->syms[y].st_name >= h[h[i].sh_link].sh_size) return damaged(l, o);
        }
        if (h[i].sh_type == SHT_NULL || h[i].sh_type == SHT_SYMTAB || h[i].sh_type == SHT_STRTAB || h[i].sh_type == SHT_RELA) { s->out = O_SKIP; continue; }
        if ((s->out = kind_of(&h[i], s->name)) == O_REFUSE) return refuse(l, "a section of a kind left to the system's linker", s->name);
        if (s->out == O_RODATA && h[i].sh_flags & SHF_MERGE && h[i].sh_size && !cut(l, o, s)) return false;
        if (s->out == O_DEBUG) {
            for (s->debug = 0; s->debug < l->debug_count && strcmp(l->debug[s->debug].name, s->name); ++s->debug) {}
            if (s->debug == l->debug_count) PUSH(l, l->debug, l->debug_count, l->debug_cap, ((Debug){.name = s->name, .type = h[i].sh_type, .entry = (uint32_t)h[i].sh_entsize, .flags = h[i].sh_flags & (SHF_MERGE | SHF_STRINGS)}));
            Debug *g = &l->debug[s->debug];
            s->addr = up(g->size, h[i].sh_addralign); g->size = s->addr + h[i].sh_size;
        }
    }
    if (!o->syms) return damaged(l, o);
    for (int i = 0; i < o->sect_count; ++i) {
        if (h[i].sh_type == SHT_REL) return refuse(l, "relocations of an unknown form", o->in->name);
        if (h[i].sh_type != SHT_RELA) continue;
        if (h[i].sh_info >= e->e_shnum || h[i].sh_entsize != sizeof(Elf64_Rela) || o->sects[h[i].sh_info].rel) return damaged(l, o);
        Sect *s = &o->sects[h[i].sh_info];
        s->rel = (const void *)(d + h[i].sh_offset); s->rel_count = (int)(h[i].sh_size / sizeof(Elf64_Rela));
        for (int r = 0; r < s->rel_count; ++r) if (ELF64_R_SYM(s->rel[r].r_info) >= (uint32_t)o->sym_count || !within(&s->rel[r], s, 4)) return damaged(l, o);
    }
    o->ref = arena_alloc(&l->a, sizeof(int) * (size_t)(o->sym_count + 1));
    for (int y = 0; y < o->sym_count; ++y) {
        const Elf64_Sym *s = &o->syms[y];
        int bind = ELF64_ST_BIND(s->st_info), type = ELF64_ST_TYPE(s->st_info);
        const char *name = o->strs + s->st_name;
        o->ref[y] = NONE;
        if (s->st_shndx != SHN_UNDEF && s->st_shndx != SHN_ABS && s->st_shndx >= o->sect_count) return refuse(l, "a symbol of an unknown form", name);
        if (type == STT_GNU_IFUNC) return refuse(l, "a symbol of an unknown form", name);
        if (bind == STB_LOCAL) continue;
        if (bind != STB_GLOBAL || !*name || s->st_shndx == SHN_ABS) return refuse(l, "a symbol of an unknown form", name);
        int g = o->ref[y] = global_named(l, name);
        if (s->st_shndx == SHN_UNDEF) continue;
        if (l->globals[g].obj != NONE) return refuse(l, "defined twice", name);
        l->globals[g].obj = which; l->globals[g].sym = y;
    }
    return true;
}

/* ---- What refers to what ---- */
static bool find_target(Link *l, int obj, const Elf64_Rela *r, Target *t) {
    const Obj *o = &l->objs[obj];
    int y = (int)ELF64_R_SYM(r->r_info), g = o->ref[y];
    *t = (Target){obj, NONE, NONE, NONE, r->r_addend};
    if (g != NONE) {
        if (l->globals[g].obj == NONE) { t->global = g; return true; }
        t->obj = l->globals[g].obj; y = l->globals[g].sym; o = &l->objs[t->obj];
    }
    const Elf64_Sym *s = &o->syms[y];
    if (s->st_shndx == SHN_UNDEF || s->st_shndx == SHN_ABS) return refuse(l, "a symbol that is nowhere", o->strs + s->st_name);
    const Sect *in = &o->sects[t->sect = s->st_shndx];
    if (s->st_value > in->h->sh_size) return damaged(l, o);
    if (!in->piece_count) { t->off += (int64_t)s->st_value; return true; }
    /* Where a constant went: for the symbol of a whole section the addend says which one, else the symbol does. */
    int64_t at = (int64_t)s->st_value;
    if (ELF64_ST_TYPE(s->st_info) == STT_SECTION) { at += t->off; t->off = 0; }
    int low = 0, high = in->piece_count;
    if (at < 0 || at >= (int64_t)in->h->sh_size) return refuse(l, "a constant that is nowhere", in->name);
    while (high - low > 1) { int mid = (low + high) / 2; if ((int64_t)in->pieces[mid].from <= at) low = mid; else high = mid; }
    t->piece = low; t->off += at - in->pieces[low].from;
    return true;
}
static uint64_t address(Link *l, const Target *t) {
    const Sect *s = &l->objs[t->obj].sects[t->sect];
    return (t->piece == NONE ? s->addr : s->pieces[t->piece].addr) + (uint64_t)t->off;
}
static bool reach(Link *l, const Target *t) {
    Sect *s = &l->objs[t->obj].sects[t->sect];
    if (s->out >= O_COUNT) return refuse(l, "a reference to a section that is not in the program", s->name);
    if (t->piece != NONE) s->pieces[t->piece].live = true;
    if (s->live) return true;
    s->live = true;
    PUSH(l, l->work, l->work_count, l->work_cap, t->obj);
    PUSH(l, l->work, l->work_count, l->work_cap, t->sect);
    return true;
}
static bool wants_got(uint32_t type) {
    return ARM ? type == R_AARCH64_ADR_GOT_PAGE || type == R_AARCH64_LD64_GOT_LO12_NC : type == R_X86_64_GOTPCREL || type == R_X86_64_GOTPCRELX || type == R_X86_64_REX_GOTPCRELX;
}
static bool wants_call(uint32_t type) { return ARM ? type == R_AARCH64_CALL26 || type == R_AARCH64_JUMP26 : type == R_X86_64_PLT32; }
/* A load of an address out of the table, when the address itself will do. */
static bool loads(const uint8_t *in, const Elf64_Rela *r) {
    uint32_t type = ELF64_R_TYPE(r->r_info);
    return ARM || ((type == R_X86_64_GOTPCRELX || type == R_X86_64_REX_GOTPCRELX) && r->r_offset >= 2 && in[r->r_offset - 2] == 0x8b && r->r_addend == -4);
}
/* The variables of a thread. An object asks for their address in the way that also works in a library, by a call; in a program they
 * are at a fixed distance from the thread's pointer, and the instructions that call are written over, as every linker does. */
#if ARM
enum { TLS_FIRST = R_AARCH64_TLSLE_ADD_TPREL_HI12, TLS_LAST = R_AARCH64_TLSLE_LDST64_TPREL_LO12_NC };
static bool of_thread(uint32_t type) {
    return (type >= TLS_FIRST && type <= TLS_LAST) || type == R_AARCH64_TLSDESC_ADR_PAGE21 || type == R_AARCH64_TLSDESC_LD64_LO12 || type == R_AARCH64_TLSDESC_ADD_LO12 || type == R_AARCH64_TLSDESC_CALL;
}
#else
static bool of_thread(uint32_t type) { return type == R_X86_64_TLSGD || type == R_X86_64_TLSLD || type == R_X86_64_DTPOFF32 || type == R_X86_64_TPOFF32; }
/* `lea x(%rip), %rdi; call __tls_get_addr`, which are two relocations: the bytes before the first, and the way to the second. */
static bool asks_library(const Obj *o, const Sect *s, const uint8_t *in, int i) {
    static const uint8_t one[] = {0x66, 0x48, 0x8d, 0x3d}, call[] = {0x66, 0x66, 0x48, 0xe8};
    const Elf64_Rela *r = &s->rel[i];
    bool all = ELF64_R_TYPE(r->r_info) == R_X86_64_TLSLD;  /* where all of this object's are */
    uint64_t before = all ? 3 : 4, gap = all ? 5 : 8, at = r->r_offset;
    if (at < before || r->r_addend != -4 || i + 1 >= s->rel_count || r[1].r_offset != at + gap || !within(&r[1], s, 4)) return false;
    uint32_t next = ELF64_R_TYPE(r[1].r_info);
    return (next == R_X86_64_PLT32 || next == R_X86_64_PC32) && !strcmp(o->strs + o->syms[ELF64_R_SYM(r[1].r_info)].st_name, "__tls_get_addr") &&
        !memcmp(in + at - before, one + all, before) && (all ? in[at + 4] == 0xe8 : !memcmp(in + at + 4, call, 4));
}
#endif
static bool mark(Link *l, int obj, int sect) {
    const Sect *s = &l->objs[obj].sects[sect];
    if (s->h->sh_type == SHT_NOBITS && s->rel_count) return damaged(l, &l->objs[obj]);
    for (int i = 0; i < s->rel_count; ++i) {
        const Elf64_Rela *r = &s->rel[i];
        uint32_t type = ELF64_R_TYPE(r->r_info);
        Target t;
        if (type == 0) continue;
        if (!find_target(l, obj, r, &t)) return false;
        int kind = t.global == NONE ? l->objs[t.obj].sects[t.sect].out : O_REFUSE;
        if (of_thread(type) != (kind == O_TDATA || kind == O_TBSS)) return refuse(l, "a thread's variable of an unknown form", s->name);
        if (of_thread(type)) {
            if (s->out != O_TEXT) return refuse(l, "a thread's variable of an unknown form", s->name);
#if !ARM
            if (type == R_X86_64_TLSGD || type == R_X86_64_TLSLD) { if (!asks_library(&l->objs[obj], s, l->objs[obj].d + s->h->sh_offset, i)) return refuse(l, "a thread's variable of an unknown form", s->name); ++i; }
#endif
            if (!reach(l, &t)) return false;
            continue;
        }
        if (type == T(R_AARCH64_ABS64, R_X86_64_64)) {
            if (s->out != O_RELRO && s->out != O_DATA && s->out != O_TDATA) return refuse(l, "a pointer in code", s->name);
            ++l->pointers;
            if (t.global == NONE) ++l->plain;
        }
        if (t.global == NONE) {
            if (!reach(l, &t)) return false;
            if (wants_got(type) && !loads(l->objs[obj].d + s->h->sh_offset, r)) return refuse(l, "an unknown use of the table of addresses", s->name);
            continue;
        }
        Global *g = &l->globals[t.global];
        if (!from_library(l, t.global)) return false;
        if (type == T(R_AARCH64_ABS64, R_X86_64_64)) continue;
        if (wants_call(type)) { if (g->stub == NONE) g->stub = l->stub_count++; }
        else if (!wants_got(type)) return refuse(l, "a library symbol used directly", g->name);
        if (g->got == NONE) g->got = l->got_count++;
    }
    return true;
}

static bool relocate(Link *l, int obj, const Sect *s, uint8_t *out) {
    const uint8_t *in = l->objs[obj].d + s->h->sh_offset;
    for (int i = 0; i < s->rel_count; ++i) {
        const Elf64_Rela *r = &s->rel[i];
        uint32_t type = ELF64_R_TYPE(r->r_info);
        uint8_t *slot = out + r->r_offset;
        uint64_t here = s->addr + r->r_offset, to;
        Target t;
        if (type == 0) continue;
        if (!find_target(l, obj, r, &t)) return false;
        const Global *g = t.global != NONE ? &l->globals[t.global] : NULL;
        if (type == T(R_AARCH64_ABS64, R_X86_64_64)) {
            if (!within(r, s, 8)) return damaged(l, &l->objs[obj]);
            if (here % 8) return refuse(l, "a pointer at an odd address", s->name);
            Elf64_Rela x = {here, g ? ELF64_R_INFO((uint64_t)g->import + 1, type) : ELF64_R_INFO(0, T(R_AARCH64_RELATIVE, R_X86_64_RELATIVE)), g ? r->r_addend : (int64_t)address(l, &t)};
            PUSH(l, l->rela, l->rela_count, l->rela_cap, x);
            continue;
        }
        if (of_thread(type)) {
            int64_t far = (int64_t)(address(l, &t) - l->threads_at) + l->thread_from;
            uint32_t op = word(slot);
#if ARM
            int shift = 0;
            if (far < 0 || far >= 1 << 24) return refuse(l, "too many variables of a thread", s->name);
            switch (type) {
            case R_AARCH64_TLSDESC_ADR_PAGE21: case R_AARCH64_TLSDESC_LD64_LO12: case R_AARCH64_TLSDESC_ADD_LO12: case R_AARCH64_TLSDESC_CALL:
                /* adrp x0; ldr xN, [x0]; add x0, x0; blr xN: a number in two halves, and nothing twice. */
                if (type == R_AARCH64_TLSDESC_ADR_PAGE21 && (op & 0x9f00001fu) == 0x90000000u) op = 0xd2a00000u | (uint32_t)(far >> 16) << 5;
                else if (type == R_AARCH64_TLSDESC_LD64_LO12 && (op & 0xffc003e0u) == 0xf9400000u) op = 0xf2800000u | (uint32_t)(far & 0xffff) << 5;
                else if (type == R_AARCH64_TLSDESC_ADD_LO12 ? (op & 0xffc003ffu) == 0x91000000u : type == R_AARCH64_TLSDESC_CALL && (op & 0xfffffc1fu) == 0xd63f0000u) op = 0xd503201fu;
                else return refuse(l, "an unknown instruction", s->name);
                break;
            case R_AARCH64_TLSLE_ADD_TPREL_HI12: op = (op & ~0x003ffc00u) | (uint32_t)(far >> 12) << 10; break;
            case R_AARCH64_TLSLE_LDST64_TPREL_LO12: case R_AARCH64_TLSLE_LDST64_TPREL_LO12_NC: ++shift; /* fall through */
            case R_AARCH64_TLSLE_LDST32_TPREL_LO12: case R_AARCH64_TLSLE_LDST32_TPREL_LO12_NC: ++shift; /* fall through */
            case R_AARCH64_TLSLE_LDST16_TPREL_LO12: case R_AARCH64_TLSLE_LDST16_TPREL_LO12_NC: ++shift; /* fall through */
            case R_AARCH64_TLSLE_LDST8_TPREL_LO12: case R_AARCH64_TLSLE_LDST8_TPREL_LO12_NC:
            case R_AARCH64_TLSLE_ADD_TPREL_LO12: case R_AARCH64_TLSLE_ADD_TPREL_LO12_NC: {
                bool all = type == R_AARCH64_TLSLE_ADD_TPREL_LO12 || type == R_AARCH64_TLSLE_LDST8_TPREL_LO12 || type == R_AARCH64_TLSLE_LDST16_TPREL_LO12 || type == R_AARCH64_TLSLE_LDST32_TPREL_LO12 || type == R_AARCH64_TLSLE_LDST64_TPREL_LO12;
                uint32_t low = (uint32_t)far & 0xfff;
                if (low & ((1u << shift) - 1) || (all && far > 0xfff)) return refuse(l, "data at an odd address", s->name);
                op = (op & ~0x003ffc00u) | (low >> shift) << 10; break;
            }
            default: return refuse(l, "a relocation of a kind left to the system's linker", s->name);
            }
#else
            if (far != (int32_t)far) return refuse(l, "too many variables of a thread", s->name);
            op = (uint32_t)(int32_t)far;
            if (type == R_X86_64_TLSGD) {
                static const uint8_t direct[] = {0x64, 0x48, 0x8b, 0x04, 0x25, 0, 0, 0, 0, 0x48, 0x8d, 0x80};  /* mov %fs:0, %rax; lea x(%rax), %rax */
                memcpy(slot - 4, direct, sizeof(direct)); slot += 8; op += 4; ++i;
            } else if (type == R_X86_64_TLSLD) {
                static const uint8_t direct[] = {0x66, 0x66, 0x66, 0x64, 0x48, 0x8b, 0x04, 0x25, 0, 0, 0, 0};
                memcpy(slot - 3, direct, sizeof(direct)); ++i;
                continue;
            }
#endif
            memcpy(slot, &op, 4);
            continue;
        }
        to = !g ? address(l, &t) : wants_call(type) ? l->stubs_at + STUB * (unsigned)g->stub + (uint64_t)r->r_addend : l->got_at + 8u * (unsigned)g->got + (uint64_t)r->r_addend;
        int64_t far = (int64_t)(to - here);
        uint32_t op = word(slot);
#if ARM
        uint32_t low = (uint32_t)to & 0xfff;
        int shift = 0;
        switch (type) {
        case R_AARCH64_PREL32: if (far != (int32_t)far) return refuse(l, "a distance too far", s->name); op = (uint32_t)far; break;
        case R_AARCH64_CALL26: case R_AARCH64_JUMP26:
            if (far >= (1 << 27) || far < -(1 << 27) || far % 4) return refuse(l, "a call too far away", s->name);
            op = (op & 0xfc000000u) | ((uint32_t)(far >> 2) & 0x03ffffffu); break;
        case R_AARCH64_ADR_PREL_PG_HI21: case R_AARCH64_ADR_GOT_PAGE: {
            int64_t pages = ((int64_t)(to & ~0xfffull) - (int64_t)(here & ~0xfffull)) >> 12;
            if (pages >= (1 << 20) || pages < -(1 << 20) || (op & 0x9f000000u) != 0x90000000u) return refuse(l, "data too far away", s->name);
            op = (op & 0x9f00001fu) | (((uint32_t)pages & 3) << 29) | (((uint32_t)(pages >> 2) & 0x7ffff) << 5); break;
        }
        case R_AARCH64_LD64_GOT_LO12_NC:
            if ((op & 0xffc00000u) != 0xf9400000u) return refuse(l, "an unknown instruction", s->name);
            op = g ? (op & ~0x003ffc00u) | (low >> 3) << 10 : 0x91000000u | (op & 0x3ffu) | low << 10; break;  /* it is in this file: its address, not a load of it */
        case R_AARCH64_LDST128_ABS_LO12_NC: ++shift; /* fall through */
        case R_AARCH64_LDST64_ABS_LO12_NC: ++shift; /* fall through */
        case R_AARCH64_LDST32_ABS_LO12_NC: ++shift; /* fall through */
        case R_AARCH64_LDST16_ABS_LO12_NC: ++shift; /* fall through */
        case R_AARCH64_LDST8_ABS_LO12_NC: case R_AARCH64_ADD_ABS_LO12_NC:
            if (low & ((1u << shift) - 1)) return refuse(l, "data at an odd address", s->name);
            op = (op & ~0x003ffc00u) | (low >> shift) << 10; break;
        default: return refuse(l, "a relocation of a kind left to the system's linker", s->name);
        }
        (void)in;
#else
        switch (type) {
        case R_X86_64_GOTPCRELX: case R_X86_64_REX_GOTPCRELX:
            if (!g) slot[-2] = 0x8d;  /* it is in this file: its address, not a load of it */
            break;
        case R_X86_64_PC32: case R_X86_64_PLT32: case R_X86_64_GOTPCREL: break;
        default: return refuse(l, "a relocation of a kind left to the system's linker", s->name);
        }
        (void)in;
        if (far != (int32_t)far) return refuse(l, "a distance too far", s->name);
        op = (uint32_t)far;
#endif
        memcpy(slot, &op, 4);
    }
    return true;
}

/* ---- The table that a backtrace is made with ---- */
static bool copy_frames(Link *l, StrBuf *b) {
    /* There are usually only one or two different common records in the whole program. */
    uint32_t *cies = NULL;
    int cie_count = 0, cie_cap = 0;
    for (int k = 0; k < l->obj_count; ++k) for (int i = 0; i < l->objs[k].sect_count; ++i) {
        Obj *o = &l->objs[k];
        const Sect *s = &o->sects[i];
        if (s->out != O_FRAME) continue;
        const uint8_t *d = o->d + s->h->sh_offset;
        uint32_t *moved = zeroed(l, 4 * (s->h->sh_size / 4 + 1));  /* 0: not a CIE, UINT32_MAX: validated, else output offset + 1 */
        int next = 0;
        for (uint64_t at = 0; at + 4 <= s->h->sh_size; ) {
            uint32_t len = word(d + at);
            if (!len) break;
            if (len < 8 || len > s->h->sh_size - at - 4 || len % 4 || at % 4) return refuse(l, "a table of functions of an unknown form", o->in->name);
            uint32_t id = word(d + at + 4), size = len + 4;
            if (!id) {
                /* Only the usual form is known: "zR", where a function's address is a distance in 32 bits. */
                const uint8_t *p = d + at + 8, *end = d + at + size;
                size_t n = strnlen((const char *)p + 1, (size_t)(end - p - 1));
                if (*p != 1 || strncmp((const char *)p + 1, "zR", 3)) return refuse(l, "a table of functions of an unknown form", o->in->name);
                p += n + 2;
                for (int skip = 0; skip < 4 && p < end; ++skip) while (p < end && *p++ & 0x80) {}  /* two factors, a register, a length */
                if (p >= end || *p != 0x1b) return refuse(l, "a table of functions of an unknown form", o->in->name);
                if (next < s->rel_count && s->rel[next].r_offset < at + size) return refuse(l, "a relocation in a common frame", o->in->name);
                moved[at / 4] = UINT32_MAX;
                at += size;
                continue;
            }
            Target t;
            if (id > at + 4 || id % 4 || next == s->rel_count || s->rel[next].r_offset != at + 8 || ELF64_R_TYPE(s->rel[next].r_info) != T(R_AARCH64_PREL32, R_X86_64_PC32) ||
                (next + 1 < s->rel_count && s->rel[next + 1].r_offset < at + size)) return refuse(l, "a table of functions of an unknown form", o->in->name);
            uint64_t common = at + 4 - id;
            if (!moved[common / 4] || !find_target(l, k, &s->rel[next], &t) || t.global != NONE) return refuse(l, "a table of functions of an unknown form", o->in->name);
            ++next;
            if (l->objs[t.obj].sects[t.sect].live) {
                if (moved[common / 4] == UINT32_MAX) {
                    uint32_t n = word(d + common) + 4;
                    int j = 0;
                    while (j < cie_count && (word((const uint8_t *)b->data + cies[j]) + 4 != n || memcmp(b->data + cies[j], d + common, n))) ++j;
                    if (j == cie_count) {
                        PUSH(l, cies, cie_count, cie_cap, (uint32_t)b->len);
                        sb_push_len(b, (const char *)d + common, n);
                    }
                    moved[common / 4] = cies[j] + 1;
                }
                uint32_t back = (uint32_t)b->len + 4 - (moved[common / 4] - 1);
                PUSH(l, l->frames, l->frame_count, l->frame_cap, ((Frame){(uint32_t)b->len, t.obj, t.sect, t.off}));
                sb_push_len(b, (const char *)d + at, 4); sb_push_len(b, (const char *)&back, 4); sb_push_len(b, (const char *)d + at + 8, size - 8);
            }
            at += size;
        }
    }
    if (l->frame_count) sb_push_len(b, "\0\0\0\0", 4);
    return true;
}
typedef struct Row { int32_t function, entry; } Row;
static int by_function(const void *pa, const void *pb) { const Row *a = pa, *b = pb; return a->function < b->function ? -1 : a->function > b->function; }

static bool write_debug(Link *l, uint8_t *file) {
    for (int k = 0; k < l->obj_count; ++k) for (int i = 0; i < l->objs[k].sect_count; ++i) {
        const Sect *s = &l->objs[k].sects[i];
        if (s->out != O_DEBUG) continue;
        uint8_t *to = file + l->debug[s->debug].at + s->addr;
        memcpy(to, l->objs[k].d + s->h->sh_offset, s->h->sh_size);
        for (int n = 0; n < s->rel_count; ++n) {
            const Elf64_Rela *r = &s->rel[n];
            uint32_t type = ELF64_R_TYPE(r->r_info);
            bool wide = type == T(R_AARCH64_ABS64, R_X86_64_64);
            Target t;
            if (!type) continue;
            if (type == T(R_AARCH64_TLS_DTPREL, R_X86_64_DTPOFF64) || (!ARM && type == T(R_AARCH64_TLS_DTPREL, R_X86_64_DTPOFF32))) {  /* where in the block of a thread it is */
                if (!within(r, s, type == T(R_AARCH64_TLS_DTPREL, R_X86_64_DTPOFF64) ? 8 : 4) || !find_target(l, k, r, &t) || t.global != NONE) return refuse(l, "debugging information of an unknown form", s->name);
                uint64_t v = l->objs[t.obj].sects[t.sect].live ? address(l, &t) - l->threads_at : 0;
                memcpy(to + r->r_offset, &v, type == T(R_AARCH64_TLS_DTPREL, R_X86_64_DTPOFF64) ? 8 : 4);
                continue;
            }
            if ((!wide && type != T(R_AARCH64_ABS32, R_X86_64_32)) || !within(r, s, wide ? 8 : 4)) return refuse(l, "debugging information of an unknown form", s->name);
            if (!find_target(l, k, r, &t)) return false;
            const Sect *in = t.global == NONE ? &l->objs[t.obj].sects[t.sect] : NULL;
            /* What is not in the program is at 0. In these two lists a pair of zeros would be the end, so there it is at 1. */
            bool pairs = !strcmp(s->name, ".debug_ranges") || !strcmp(s->name, ".debug_loc");
            uint64_t v = in && (in->out == O_DEBUG || (in->live && (t.piece == NONE || in->pieces[t.piece].live))) ? address(l, &t) : pairs;
            memcpy(to + r->r_offset, &v, wide ? 8 : 4);
        }
    }
    return true;
}

static uint32_t named(StrBuf *b, const char *s) { uint32_t at = (uint32_t)b->len; sb_push_len(b, s, strlen(s) + 1); return at; }
static int loader(struct dl_phdr_info *info, size_t size, void *out) {  /* the first one is this program */
    (void)size;
    for (int i = 0; i < info->dlpi_phnum; ++i) if (info->dlpi_phdr[i].p_type == PT_INTERP) *(const char **)out = (const char *)(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
    return 1;
}
static int by_kind(const void *pa, const void *pb) {  /* those without a symbol go first: the loader does them in one go */
    const Elf64_Rela *a = pa, *b = pb;
    bool sa = ELF64_R_SYM(a->r_info) != 0, sb = ELF64_R_SYM(b->r_info) != 0;
    return sa != sb ? sa - sb : a->r_offset < b->r_offset ? -1 : a->r_offset > b->r_offset;
}

static bool link_all(Link *l, const LinkInput *in, int count, const LinkOptions *opt, const char *path) {
    l->objs = zeroed(l, sizeof(Obj) * (size_t)count); l->obj_count = count;
    if (opt->curl) return refuse(l, "std::http is used", NULL);
    for (int i = 0; i < count; ++i) {
        l->objs[i].in = &in[i]; l->objs[i].d = in[i].data;
        if ((uintptr_t)in[i].data % 8) l->objs[i].d = memcpy(arena_alloc(&l->a, in[i].len + 1), in[i].data, in[i].len);  /* out of an archive */
        if (!read_object(l, i)) return false;
    }
    int main_ = global_named(l, "main"), start = global_named(l, "__libc_start_main");
    const char *interp = NULL;
    dl_iterate_phdr(loader, &interp);
    if (l->globals[main_].obj == NONE) return refuse(l, "undefined symbol", "main");
    if (!interp || l->globals[start].obj != NONE || !from_library(l, start)) return refuse(l, "no C library for this", NULL);
    l->globals[start].got = l->got_count++;
    if (ARM) l->globals[start].stub = l->stub_count++;  /* x86-64 starts with a call through the GOT */
    /* The library's own calls would not find it: only the system's linker offers it to them. */
    for (int g = 0; g < l->global_count; ++g) if (l->globals[g].obj != NONE && g != main_ && !starts(l->globals[g].name, "clack_"))
        for (int i = 0; i < LIBS; ++i) if (open_library(l, i) && version_in(&l->libs[i], l->globals[g].name)) return refuse(l, "it has a function of the C library", l->globals[g].name);
    Target entry = {l->globals[main_].obj, l->objs[l->globals[main_].obj].syms[l->globals[main_].sym].st_shndx, NONE, NONE, (int64_t)l->objs[l->globals[main_].obj].syms[l->globals[main_].sym].st_value};
    if (!reach(l, &entry)) return false;
    while (l->work_count) { int s = l->work[--l->work_count], o = l->work[--l->work_count]; if (!mark(l, o, s)) return false; }

    /* What goes where within each output section. Equal constants are kept once. */
    uint64_t size[O_COUNT] = {0}, align[O_COUNT] = {8, 16, 8, 8, 8, 1, 1};
    typedef struct Seen { const uint8_t *text; uint32_t size, align; uint64_t at; } Seen;
    size_t cap = 64, constants = 0;
    for (int k = 0; k < count; ++k) for (int i = 0; i < l->objs[k].sect_count; ++i) constants += (size_t)l->objs[k].sects[i].piece_count;
    while (cap < constants * 2) cap *= 2;
    Seen *seen = zeroed(l, cap * sizeof(*seen));
    size[O_TEXT] = ARM ? 52 : 48;
    for (int k = 0; k < count; ++k) for (int i = 0; i < l->objs[k].sect_count; ++i) {
        Sect *s = &l->objs[k].sects[i];
        if (!s->live) continue;
        uint64_t by = s->h->sh_addralign ? s->h->sh_addralign : 1, *at = &size[s->out];
        if (by > align[s->out]) align[s->out] = by;
        if (!s->piece_count) { s->addr = *at = up(*at, by); *at += s->h->sh_size; continue; }
        for (int p = 0; p < s->piece_count; ++p) if (s->pieces[p].live) {
            Piece *c = &s->pieces[p];
            const uint8_t *text = l->objs[k].d + s->h->sh_offset + c->from;
            uint32_t h = 2166136261u;
            for (uint32_t n = 0; n < c->size; ++n) h = (h ^ text[n]) * 16777619u;
            size_t q = (h ^ (h >> 15)) & (cap - 1);
            while (seen[q].text && (seen[q].size != c->size || seen[q].align < by || memcmp(seen[q].text, text, c->size))) q = (q + 1) & (cap - 1);
            if (!seen[q].text) { *at = up(*at, by); seen[q] = (Seen){text, c->size, (uint32_t)by, *at}; *at += c->size; }
            c->addr = seen[q].at;
        }
    }
    StrBuf frames = {0}, dynstr = {0}, names = {0}, table = {0};
    bool ok = copy_frames(l, &frames);
    uint8_t *file = NULL;
    if (!ok) goto done;

    /* The tables for the loader. */
    const Library *const libs = l->libs;
    bool uses[LIBS] = {false};
    int *wanted[LIBS], wanted_count[LIBS] = {0};
    for (int i = 0; i < LIBS; ++i) wanted[i] = arena_alloc(&l->a, sizeof(int) * (size_t)(l->import_count + 1));
    Elf64_Sym *dynsym = zeroed(l, sizeof(Elf64_Sym) * (size_t)(l->import_count + 1));
    uint16_t *versym = zeroed(l, 2 * (size_t)(l->import_count + 1));
    sb_push_char(&dynstr, 0);
    for (int g = 0; g < l->global_count; ++g) if (l->globals[g].import != NONE) {
        const Global *s = &l->globals[g];
        int v = 0;
        uses[s->lib] = true;
        while (v < wanted_count[s->lib] && wanted[s->lib][v] != s->version) ++v;
        if (v == wanted_count[s->lib]) wanted[s->lib][wanted_count[s->lib]++] = s->version;
        dynsym[s->import + 1] = (Elf64_Sym){.st_name = named(&dynstr, s->name), .st_info = ELF64_ST_INFO(STB_GLOBAL, STT_NOTYPE)};
    }
    int needed = 0;
    uint32_t need_name[LIBS] = {0};
    for (int i = 0; i < LIBS; ++i) if (uses[i]) { need_name[i] = named(&dynstr, libs[i].name); ++needed; }
    StrBuf verneed = {0};
    for (int i = 0, id = 2, left = needed; i < LIBS; ++i) {
        if (!uses[i]) continue;
        Elf64_Verneed n = {1, (uint16_t)wanted_count[i], need_name[i], sizeof(n), --left ? (uint32_t)(sizeof(n) + sizeof(Elf64_Vernaux) * (size_t)wanted_count[i]) : 0};
        sb_push_len(&verneed, (const char *)&n, sizeof(n));
        for (int v = 0; v < wanted_count[i]; ++v, ++id) {
            const Elf64_Verdef *def = version_of(&libs[i], wanted[i][v]);
            const char *name = libs[i].strs + ((const Elf64_Verdaux *)((const uint8_t *)def + def->vd_aux))->vda_name;
            Elf64_Vernaux a = {def->vd_hash, 0, (uint16_t)id, named(&dynstr, name), v + 1 < wanted_count[i] ? sizeof(a) : 0};
            sb_push_len(&verneed, (const char *)&a, sizeof(a));
            for (int g = 0; g < l->global_count; ++g) if (l->globals[g].import != NONE && l->globals[g].lib == i && l->globals[g].version == wanted[i][v]) versym[l->globals[g].import + 1] = (uint16_t)id;
        }
    }
    uint32_t hash[] = {1, (uint32_t)l->import_count + 1, 1, 0, 0, 0, 0};  /* it gives nothing to others */
    int rela_count = l->pointers + l->got_count;
    enum { DYNAMIC = 16 };  /* the fixed entries, including DT_NULL */
    int dynamic = DYNAMIC + needed + !!l->plain;
    uint64_t threads = align[O_TDATA] > align[O_TBSS] ? align[O_TDATA] : align[O_TBSS];
    bool per_thread = size[O_TDATA] || size[O_TBSS];

    /* Addresses. Each segment begins on a page of its own in memory, and right after the one before in the file. */
    enum { S_NULL, S_INTERP, S_HASH, S_DYNSYM, S_DYNSTR, S_VERSYM, S_VERNEED, S_RELA, S_RODATA, S_FRAMES_HEAD, S_FRAMES, S_TEXT, S_STUBS, S_TDATA, S_TBSS, S_RELRO, S_DYNAMIC, S_GOT, S_PAD, S_DATA, S_BSS, S_FIXED };
    struct { const char *name; uint32_t type; uint64_t flags, addr, off, size, align, entry; uint32_t link, info; } sec[S_FIXED] = {
        [S_INTERP] = {".interp", SHT_PROGBITS, SHF_ALLOC, .size = strlen(interp) + 1, .align = 1},
        [S_HASH] = {".gnu.hash", SHT_GNU_HASH, SHF_ALLOC, .size = sizeof(hash), .align = 8, .link = S_DYNSYM},
        [S_DYNSYM] = {".dynsym", SHT_DYNSYM, SHF_ALLOC, .size = sizeof(Elf64_Sym) * (size_t)(l->import_count + 1), .align = 8, .entry = sizeof(Elf64_Sym), .link = S_DYNSTR, .info = 1},
        [S_DYNSTR] = {".dynstr", SHT_STRTAB, SHF_ALLOC, .size = dynstr.len, .align = 1},
        [S_VERSYM] = {".gnu.version", SHT_GNU_versym, SHF_ALLOC, .size = 2 * (size_t)(l->import_count + 1), .align = 2, .entry = 2, .link = S_DYNSYM},
        [S_VERNEED] = {".gnu.version_r", SHT_GNU_verneed, SHF_ALLOC, .size = verneed.len, .align = 8, .link = S_DYNSTR, .info = (uint32_t)needed},
        [S_RELA] = {".rela.dyn", SHT_RELA, SHF_ALLOC, .size = sizeof(Elf64_Rela) * (size_t)rela_count, .align = 8, .entry = sizeof(Elf64_Rela), .link = S_DYNSYM},
        [S_RODATA] = {".rodata", SHT_PROGBITS, SHF_ALLOC, .size = size[O_RODATA], .align = align[O_RODATA]},
        [S_FRAMES_HEAD] = {".eh_frame_hdr", SHT_PROGBITS, SHF_ALLOC, .size = l->frame_count ? 12 + 8 * (size_t)l->frame_count : 0, .align = 4},
        [S_FRAMES] = {".eh_frame", SHT_PROGBITS, SHF_ALLOC, .size = frames.len, .align = 8},
        [S_TEXT] = {".text", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, .size = size[O_TEXT], .align = align[O_TEXT]},
        [S_STUBS] = {".plt", SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, .size = STUB * (size_t)l->stub_count, .align = 16, .entry = STUB},
        [S_TDATA] = {".tdata", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE | SHF_TLS, .size = size[O_TDATA], .align = threads},
        [S_TBSS] = {".tbss", SHT_NOBITS, SHF_ALLOC | SHF_WRITE | SHF_TLS, .size = size[O_TBSS], .align = threads},
        [S_RELRO] = {".data.rel.ro", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE, .size = size[O_RELRO], .align = align[O_RELRO]},
        [S_DYNAMIC] = {".dynamic", SHT_DYNAMIC, SHF_ALLOC | SHF_WRITE, .size = sizeof(Elf64_Dyn) * (size_t)dynamic, .align = 8, .entry = sizeof(Elf64_Dyn), .link = S_DYNSTR},
        [S_GOT] = {".got", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE, .size = 8 * (size_t)l->got_count, .align = 8, .entry = 8},
        [S_PAD] = {".relro_padding", SHT_NOBITS, SHF_ALLOC | SHF_WRITE, .align = 1},  /* up to the end of the page: `strip` counts what the sections cover */
        [S_DATA] = {".data", SHT_PROGBITS, SHF_ALLOC | SHF_WRITE, .size = size[O_DATA], .align = align[O_DATA]},
        [S_BSS] = {".bss", SHT_NOBITS, SHF_ALLOC | SHF_WRITE, .size = size[O_BSS], .align = align[O_BSS]},
    };
    static const struct { int first, last; uint32_t flags; } parts[4] = {{S_INTERP, S_FRAMES, PF_R}, {S_TEXT, S_STUBS, PF_R | PF_X}, {S_TDATA, S_PAD, PF_R | PF_W}, {S_DATA, S_BSS, PF_R | PF_W}};
    Elf64_Phdr ph[11] = {{0}};
    bool written = size[O_DATA] || size[O_BSS];
    int heads = 9 + written + per_thread, n = 0;
    uint64_t off = sizeof(Elf64_Ehdr) + sizeof(Elf64_Phdr) * (size_t)heads, addr = off;
    ph[n++] = (Elf64_Phdr){PT_PHDR, PF_R, sizeof(Elf64_Ehdr), sizeof(Elf64_Ehdr), sizeof(Elf64_Ehdr), sizeof(Elf64_Phdr) * (size_t)heads, sizeof(Elf64_Phdr) * (size_t)heads, 8};
    ++n;  /* the loader's name */
    Elf64_Phdr load[4];
    for (int k = 0; k < 3 + written; ++k) {
        uint64_t from = k ? up(addr, ALIGN) + off % ALIGN : 0, file_from = k ? off : 0, held = 0;
        addr = k ? from : off;
        for (int s = parts[k].first; s <= parts[k].last; ++s) {
            sec[s].addr = up(addr, sec[s].align); sec[s].off = file_from + (sec[s].addr - from);
            if (s == S_PAD) sec[s].size = up(addr, ALIGN) - addr;
            if (s == S_TBSS) continue;  /* only a size: a thread has it, the program does not */
            addr = sec[s].addr + sec[s].size;
            if (s != S_BSS && s != S_PAD) { held = addr - from; off = file_from + held; }
        }
        load[k] = (Elf64_Phdr){PT_LOAD, parts[k].flags, file_from, from, from, held, addr - from, ALIGN};
        ph[n++] = load[k];
    }
    ph[1] = (Elf64_Phdr){PT_INTERP, PF_R, sec[S_INTERP].off, sec[S_INTERP].addr, sec[S_INTERP].addr, sec[S_INTERP].size, sec[S_INTERP].size, 1};
    ph[n++] = (Elf64_Phdr){PT_DYNAMIC, PF_R | PF_W, sec[S_DYNAMIC].off, sec[S_DYNAMIC].addr, sec[S_DYNAMIC].addr, sec[S_DYNAMIC].size, sec[S_DYNAMIC].size, 8};
    ph[n++] = (Elf64_Phdr){l->frame_count ? PT_GNU_EH_FRAME : PT_NULL, PF_R, sec[S_FRAMES_HEAD].off, sec[S_FRAMES_HEAD].addr, sec[S_FRAMES_HEAD].addr, sec[S_FRAMES_HEAD].size, sec[S_FRAMES_HEAD].size, 4};
    ph[n++] = (Elf64_Phdr){PT_GNU_STACK, PF_R | PF_W, 0, 0, 0, 0, 0, 16};
    ph[n++] = (Elf64_Phdr){PT_GNU_RELRO, PF_R, load[2].p_offset, load[2].p_vaddr, load[2].p_vaddr, load[2].p_filesz, load[2].p_memsz, 1};
    if (per_thread) {
        uint64_t from = sec[S_TDATA].addr, all = size[O_TBSS] ? sec[S_TBSS].addr + size[O_TBSS] - from : size[O_TDATA];
        ph[n++] = (Elf64_Phdr){PT_TLS, PF_R, sec[S_TDATA].off, from, from, size[O_TDATA], all, threads};
        l->threads_at = from; l->thread_from = ARM ? (int64_t)up(16, threads) : -(int64_t)up(all, threads);
    }
    if (addr > INT32_MAX) { ok = refuse(l, "a program too large", NULL); goto done; }

    /* From here on every address is final. */
    static const int section_of[O_COUNT] = {S_RODATA, S_TEXT, S_RELRO, S_DATA, S_BSS, S_TDATA, S_TBSS};
    for (int k = 0; k < count; ++k) for (int i = 0; i < l->objs[k].sect_count; ++i) {
        Sect *s = &l->objs[k].sects[i];
        if (!s->live) continue;
        s->addr += sec[section_of[s->out]].addr;
        for (int p = 0; p < s->piece_count; ++p) s->pieces[p].addr += sec[S_RODATA].addr;
    }
    l->got_at = sec[S_GOT].addr; l->stubs_at = sec[S_STUBS].addr;
    for (int i = 0; opt->symbols && i < l->debug_count; ++i) { l->debug[i].at = off = up(off, 8); off += l->debug[i].size; }
    uint64_t held = up(off, 8);
    if (!(file = calloc(1, held))) { ok = refuse(l, "out of memory", NULL); goto done; }
#define PUT(s, from) memcpy(file + sec[s].off, (from), sec[s].size)
    for (int k = 0; ok && k < count; ++k) for (int i = 0; ok && i < l->objs[k].sect_count; ++i) {
        Sect *s = &l->objs[k].sects[i];
        if (!s->live || s->out == O_BSS || s->out == O_TBSS) continue;
        const uint8_t *data = l->objs[k].d + s->h->sh_offset;
        int o = section_of[s->out];
        if (s->piece_count) for (int p = 0; p < s->piece_count; ++p) { if (s->pieces[p].live) memcpy(file + sec[o].off + (s->pieces[p].addr - sec[o].addr), data + s->pieces[p].from, s->pieces[p].size); }
        else { uint8_t *to = file + sec[o].off + (s->addr - sec[o].addr); memcpy(to, data, s->h->sh_size); ok = relocate(l, k, s, to); }
        if (s->piece_count && s->rel_count) ok = refuse(l, "a constant that refers to something", s->name);
    }
    if (ok && opt->symbols) ok = write_debug(l, file);
    if (!ok) goto done;
    for (int g = 0; g < l->global_count; ++g) if (l->globals[g].got != NONE)
        PUSH(l, l->rela, l->rela_count, l->rela_cap, ((Elf64_Rela){l->got_at + 8u * (unsigned)l->globals[g].got, ELF64_R_INFO((uint64_t)l->globals[g].import + 1, T(R_AARCH64_GLOB_DAT, R_X86_64_GLOB_DAT)), 0}));
    if (l->rela_count != rela_count) { ok = refuse(l, "a count that is wrong", NULL); goto done; }
    qsort(l->rela, (size_t)l->rela_count, sizeof(*l->rela), by_kind);
    PUT(S_INTERP, interp); PUT(S_HASH, hash); PUT(S_DYNSYM, dynsym); PUT(S_DYNSTR, dynstr.data); PUT(S_VERSYM, versym); PUT(S_VERNEED, verneed.data);
    PUT(S_RELA, l->rela);

    /* Where it begins, and the ways into the library. */
    uint64_t begin = sec[S_TEXT].addr;
    uint8_t *code = file + sec[S_TEXT].off;
#define REL(at, to) ((int64_t)(to) - (int64_t)(at))
#if ARM
#define ADRP(reg, at, to) (0x90000000u | (reg) | ((uint32_t)(((int64_t)((to) & ~0xfffull) - (int64_t)((at) & ~0xfffull)) >> 12) & 3) << 29 | ((uint32_t)(((int64_t)((to) & ~0xfffull) - (int64_t)((at) & ~0xfffull)) >> 14) & 0x7ffff) << 5)
    uint64_t m = address(l, &entry), s0 = l->stubs_at + STUB * (unsigned)l->globals[start].stub;
    uint32_t first[13] = {0xd503245f, 0xd280001d, 0xd280001e, 0xaa0003e5, 0xf94003e1, 0x910023e2, 0x910003e6, ADRP(0, begin + 28, m), 0x91000000u | (uint32_t)(m & 0xfff) << 10, 0xd2800003, 0xd2800004,
                          0x94000000u | ((uint32_t)(REL(begin + 44, s0) >> 2) & 0x03ffffffu), 0xd4200000};
    memcpy(code, first, sizeof(first));
    for (int g = 0; g < l->global_count; ++g) if (l->globals[g].stub != NONE) {
        uint64_t here = l->stubs_at + STUB * (unsigned)l->globals[g].stub, slot = l->got_at + 8u * (unsigned)l->globals[g].got;
        uint32_t way[3] = {ADRP(16u, here, slot), 0xf9400211u | (uint32_t)((slot & 0xfff) >> 3) << 10, 0xd61f0220u};
        memcpy(file + sec[S_STUBS].off + (here - l->stubs_at), way, sizeof(way));
    }
#else
    static const uint8_t first[] = {0xf3, 0x0f, 0x1e, 0xfa, 0x31, 0xed, 0x49, 0x89, 0xd1, 0x5e, 0x48, 0x89, 0xe2, 0x48, 0x83, 0xe4, 0xf0, 0x50, 0x54, 0x45, 0x31, 0xc0, 0x31, 0xc9,
                                    0x48, 0x8d, 0x3d, 0, 0, 0, 0, 0xff, 0x15, 0, 0, 0, 0, 0xf4};
    memcpy(code, first, sizeof(first));
    int32_t to_main = (int32_t)REL(begin + 31, address(l, &entry)), to_start = (int32_t)REL(begin + 37, l->got_at + 8u * (unsigned)l->globals[start].got);
    memcpy(code + 27, &to_main, 4); memcpy(code + 33, &to_start, 4);
    for (int g = 0; g < l->global_count; ++g) if (l->globals[g].stub != NONE) {
        uint64_t here = l->stubs_at + STUB * (unsigned)l->globals[g].stub, slot = l->got_at + 8u * (unsigned)l->globals[g].got;
        uint8_t way[8] = {0xff, 0x25, 0, 0, 0, 0, 0xcc, 0xcc};
        int32_t d = (int32_t)REL(here + 6, slot);
        memcpy(way + 2, &d, 4);
        memcpy(file + sec[S_STUBS].off + (here - l->stubs_at), way, sizeof(way));
    }
#endif

    if (l->frame_count) {
        uint64_t base = sec[S_FRAMES].addr, head = sec[S_FRAMES_HEAD].addr;
        Row *rows = arena_alloc(&l->a, sizeof(*rows) * (size_t)l->frame_count);
        for (int i = 0; i < l->frame_count; ++i) {
            const Frame *f = &l->frames[i];
            uint64_t to = l->objs[f->obj].sects[f->sect].addr + (uint64_t)f->off;
            int32_t d = (int32_t)REL(base + f->at + 8, to);
            memcpy(frames.data + f->at + 8, &d, 4);
            rows[i] = (Row){(int32_t)REL(head, to), (int32_t)REL(head, base + f->at)};
        }
        qsort(rows, (size_t)l->frame_count, sizeof(*rows), by_function);
        uint8_t *h = file + sec[S_FRAMES_HEAD].off;
        int32_t to = (int32_t)REL(head + 4, base), total = l->frame_count;
        memcpy(h, "\x01\x1b\x03\x3b", 4); memcpy(h + 4, &to, 4); memcpy(h + 8, &total, 4); memcpy(h + 12, rows, sizeof(*rows) * (size_t)l->frame_count);
        PUT(S_FRAMES, frames.data);
    }

    Elf64_Dyn dyn[DYNAMIC + LIBS + 1] = {{0}};
    int dn = 0;
#define DYN(tag, value) dyn[dn++] = (Elf64_Dyn){tag, {value}}
    for (int i = 0; i < LIBS; ++i) if (uses[i]) DYN(DT_NEEDED, need_name[i]);
    DYN(DT_GNU_HASH, sec[S_HASH].addr); DYN(DT_STRTAB, sec[S_DYNSTR].addr); DYN(DT_SYMTAB, sec[S_DYNSYM].addr); DYN(DT_STRSZ, dynstr.len); DYN(DT_SYMENT, sizeof(Elf64_Sym)); DYN(DT_DEBUG, 0);
    DYN(DT_PLTGOT, sec[S_GOT].addr); DYN(DT_RELA, sec[S_RELA].addr); DYN(DT_RELASZ, sec[S_RELA].size); DYN(DT_RELAENT, sizeof(Elf64_Rela)); if (l->plain) DYN(DT_RELACOUNT, (uint64_t)l->plain);
    DYN(DT_VERNEED, sec[S_VERNEED].addr); DYN(DT_VERNEEDNUM, (uint64_t)needed); DYN(DT_VERSYM, sec[S_VERSYM].addr); DYN(DT_FLAGS, DF_BIND_NOW); DYN(DT_FLAGS_1, DF_1_NOW | DF_1_PIE);
    if (dn + 1 != dynamic) { ok = refuse(l, "a count that is wrong", NULL); goto done; }
    PUT(S_DYNAMIC, dyn);

    /* For tools: the names of functions, and a table of the sections. */
    StrBuf heads_out = {0}, sect_names = {0};
    int number[S_FIXED] = {0}, sections = 1;
    for (int s = 1; s < S_FIXED; ++s) if (sec[s].size) number[s] = sections++;
    sb_push_char(&names, 0); sb_push_char(&sect_names, 0);
    Elf64_Sym none = {0};
    sb_push_len(&table, (const char *)&none, sizeof(none));
    uint32_t local = 1;
    for (int pass = 0; opt->symbols && pass < 2; ++pass) {
        for (int k = 0; k < count; ++k) {
            const Obj *o = &l->objs[k];
            for (int y = 1; y < o->sym_count; ++y) {
                const Elf64_Sym *s = &o->syms[y];
                int type = ELF64_ST_TYPE(s->st_info);
                bool public = ELF64_ST_BIND(s->st_info) != STB_LOCAL;
                const Sect *at = s->st_shndx && s->st_shndx < o->sect_count ? &o->sects[s->st_shndx] : NULL;
                if (!at || !at->live || at->piece_count || public != (pass == 1) || (type != STT_FUNC && type != STT_OBJECT) || (in[k].runtime && (!public || type != STT_FUNC))) continue;
                Elf64_Sym e = {named(&names, o->strs + s->st_name), s->st_info, s->st_other, (uint16_t)number[section_of[at->out]], at->addr + s->st_value, s->st_size};
                sb_push_len(&table, (const char *)&e, sizeof(e)); local += !pass;
            }
        }
        if (!pass) continue;
        Elf64_Sym e = {named(&names, "_start"), ELF64_ST_INFO(STB_GLOBAL, STT_FUNC), 0, (uint16_t)number[S_TEXT], begin, ARM ? 52 : 38};
        sb_push_len(&table, (const char *)&e, sizeof(e));
        for (int g = 0; g < l->global_count; ++g) if (l->globals[g].import != NONE) {
            Elf64_Sym u = {named(&names, l->globals[g].name), ELF64_ST_INFO(STB_GLOBAL, STT_NOTYPE), 0, 0, 0, 0};
            sb_push_len(&table, (const char *)&u, sizeof(u));
        }
    }
    Elf64_Shdr zero = {0};
    sb_push_len(&heads_out, (const char *)&zero, sizeof(zero));
#define HEAD(...) do { Elf64_Shdr h = __VA_ARGS__; sb_push_len(&heads_out, (const char *)&h, sizeof(h)); } while (0)
    for (int s = 1; s < S_FIXED; ++s) if (sec[s].size)
        HEAD({named(&sect_names, sec[s].name), sec[s].type, sec[s].flags, sec[s].addr, sec[s].off, sec[s].size, (uint32_t)number[sec[s].link], sec[s].info, sec[s].align, sec[s].entry});
    for (int i = 0; opt->symbols && i < l->debug_count; ++i, ++sections)
        HEAD({named(&sect_names, l->debug[i].name), l->debug[i].type, l->debug[i].flags, 0, l->debug[i].at, l->debug[i].size, 0, 0, 1, l->debug[i].entry});
    uint64_t end = held;
    if (opt->symbols) {
        HEAD({named(&sect_names, ".symtab"), SHT_SYMTAB, 0, 0, end, table.len, (uint32_t)sections + 1, local, 8, sizeof(Elf64_Sym)}); end += table.len; ++sections;
        HEAD({named(&sect_names, ".strtab"), SHT_STRTAB, 0, 0, end, names.len, 0, 0, 1, 0}); end += names.len; ++sections;
    }
    uint32_t own = named(&sect_names, ".shstrtab");
    HEAD({own, SHT_STRTAB, 0, 0, end, sect_names.len, 0, 0, 1, 0}); ++sections;
    uint64_t heads_at = up(end + sect_names.len, 8);
    Elf64_Ehdr eh = {.e_type = ET_DYN, .e_machine = MACHINE, .e_version = EV_CURRENT, .e_entry = begin, .e_phoff = sizeof(eh), .e_shoff = heads_at, .e_ehsize = sizeof(eh),
        .e_phentsize = sizeof(Elf64_Phdr), .e_phnum = (uint16_t)heads, .e_shentsize = sizeof(Elf64_Shdr), .e_shnum = (uint16_t)sections, .e_shstrndx = (uint16_t)(sections - 1)};
    memcpy(eh.e_ident, "\177ELF\2\1\1", 7);
    memcpy(file, &eh, sizeof(eh)); memcpy(file + sizeof(eh), ph, sizeof(Elf64_Phdr) * (size_t)heads);
    StrBuf whole = {0};
    sb_push_len(&whole, (const char *)file, held);
    if (opt->symbols) { sb_push_len(&whole, table.data, table.len); sb_push_len(&whole, names.data, names.len); }
    sb_push_len(&whole, sect_names.data, sect_names.len);
    while (whole.len < heads_at) sb_push_char(&whole, 0);
    sb_push_len(&whole, heads_out.data, heads_out.len);
    ok = (n == heads && whole.len == heads_at + sizeof(Elf64_Shdr) * (size_t)sections) || refuse(l, "the header has the wrong size", NULL);
    ok = ok && (clack_write_file_atomic(path, whole.data, whole.len) || refuse(l, "cannot write", path));
    sb_free(&whole); sb_free(&heads_out); sb_free(&sect_names); sb_free(&verneed);
done:
    sb_free(&frames); sb_free(&dynstr); sb_free(&names); sb_free(&table); free(file);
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
#endif
