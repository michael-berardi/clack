/* Clack fast in-memory Mach-O MH_OBJECT runner for macOS Apple Silicon (arm64).
 *
 * Usage: clack-host --abi <sha256> [--ready-fd <fd>] [--argv0 <name>] <obj_path> [-- prog_args...]
 *
 * --abi is the SHA-256 of the runtime (headers and objects) that the caller compiled against. It must be that of the runtime
 * linked in here, or nothing is loaded. --ready-fd is the write end of a pipe: one byte '1' is written to it, and it is closed,
 * right before the first code of the program runs. A caller that got the byte must never run the program again, whatever the
 * exit status is: the program itself may exit with 247.
 *
 * Strictly validates an arm64 Mach-O MH_OBJECT file, maps its code/rodata into
 * a W^X MAP_JIT region and writable data/BSS/GOT into a separate RW region,
 * resolves runtime and system symbols, applies arm64 relocations (with branch
 * veneers and runtime TLS descriptor binding), switches MAP_JIT to RX and
 * invalidates icache, invokes __mod_init_func constructors, and calls _main.
 *
 * Fail-closed security invariant: on ANY malformed header, out-of-bounds offset,
 * unsupported load command/section/relocation, range overflow, or unresolved
 * symbol, exits immediately with CLACK_HOST_FALLBACK (247) BEFORE running any
 * loaded code so `clack` transparently falls back to native linking. */

#define _DARWIN_C_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CLACK_HOST_FALLBACK 247

/* Given by build.sh, to this file and to driver.c. Without it nothing fits. */
#ifndef CLACK_HOST_ABI_SHA
#define CLACK_HOST_ABI_SHA ""
#endif

#if !(defined(__APPLE__) && defined(__aarch64__))
int main(void) {
    return CLACK_HOST_FALLBACK;
}
#else

#include "clack_rt.h"
#include <dlfcn.h>
#include <libkern/OSCacheControl.h>
#include <mach-o/arm64/reloc.h>
#include <mach-o/ldsyms.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <mach-o/reloc.h>
#include <pthread.h>
#include <sys/mman.h>

extern void *__dso_handle;

static void fallback(const char *reason) {
    if (getenv("CLACK_HOST_DEBUG")) {
        fprintf(stderr, "clack-host: fallback: %s\n", reason);
    }
    _exit(CLACK_HOST_FALLBACK);
}

/* Obtain clack-host's own dyld-initialized TLV descriptors for runtime TLS
 * variables so JIT'd code invokes Apple dyld's real _tlv_get_addr thunk with
 * exact macOS arm64 register preservation and shared per-thread storage. */
static void *get_tlv_desc_kept(void) {
    void *d;
    __asm__("adrp %0, _clack_kept@TLVPPAGE\n\t"
            "ldr  %0, [%0, _clack_kept@TLVPPAGEOFF]" : "=r"(d));
    return d;
}

static void *get_tlv_desc_panicking(void) {
    void *d;
    __asm__("adrp %0, _clack_panicking@TLVPPAGE\n\t"
            "ldr  %0, [%0, _clack_panicking@TLVPPAGEOFF]" : "=r"(d));
    return d;
}

static void *get_tlv_desc_half_done(void) {
    void *d;
    __asm__("adrp %0, _clack_half_done@TLVPPAGE\n\t"
            "ldr  %0, [%0, _clack_half_done@TLVPPAGEOFF]" : "=r"(d));
    return d;
}

static bool same16(const char *field, const char *name) {
    return strncmp(field, name, 16) == 0;
}

static uint64_t align_up(uint64_t v, uint64_t a) {
    if (a <= 1) return v;
    if (v > UINT64_MAX - (a - 1)) fallback("alignment overflow");
    return (v + (a - 1)) & ~(a - 1);
}

static uint64_t read_u64(const uint8_t *p) {
    uint64_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static uint32_t read_u32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static void write_u64(uint8_t *p, uint64_t v) {
    memcpy(p, &v, sizeof(v));
}

static void write_u32(uint8_t *p, uint32_t v) {
    memcpy(p, &v, sizeof(v));
}

typedef enum SectKind {
    SK_SKIP = 0,
    SK_RX,
    SK_RW,
    SK_ZERO,
    SK_INIT,
    SK_REFUSE
} SectKind;

static SectKind classify_section(const struct section_64 *s) {
    uint32_t type = s->flags & SECTION_TYPE;
    if (same16(s->segname, "__DWARF") || same16(s->segname, "__LD") ||
        same16(s->segname, "__LLVM") || same16(s->sectname, "__eh_frame") ||
        same16(s->sectname, "__compact_unwind") || same16(s->sectname, "__addrsig")) {
        return SK_SKIP;
    }
    if (same16(s->segname, "__TEXT")) {
        if (type == S_CSTRING_LITERALS || type == S_4BYTE_LITERALS ||
            type == S_8BYTE_LITERALS || type == S_16BYTE_LITERALS) {
            return SK_RX;
        }
        if (type == S_REGULAR) {
            if ((s->flags & S_ATTR_PURE_INSTRUCTIONS) || same16(s->sectname, "__const")) {
                return SK_RX;
            }
        }
        return SK_REFUSE;
    }
    if (same16(s->segname, "__DATA")) {
        if (type == S_ZEROFILL) return SK_ZERO;
        if (type == S_MOD_INIT_FUNC_POINTERS) return SK_INIT;
        if (type == S_REGULAR && (same16(s->sectname, "__data") || same16(s->sectname, "__const"))) {
            return SK_RW;
        }
        return SK_REFUSE;
    }
    if (same16(s->segname, "__DATA_CONST")) {
        if (type == S_MOD_INIT_FUNC_POINTERS) return SK_INIT;
        if (type == S_REGULAR && same16(s->sectname, "__const")) return SK_RW;
        return SK_REFUSE;
    }
    return SK_REFUSE;
}

typedef struct SectInfo {
    const struct section_64 *h;
    SectKind kind;
    uint64_t off;          /* offset inside rx_base or rw_base */
    uint64_t runtime_addr; /* final virtual address */
    uint8_t *dest;         /* writable pointer during load */
} SectInfo;

typedef enum SymKind {
    SYM_IGNORE = 0,
    SYM_LOCAL,
    SYM_COMMON,
    SYM_EXT,
    SYM_TLV,
    SYM_SKIPPED,
    SYM_UNRESOLVED,
    SYM_UNSUPPORTED
} SymKind;

typedef struct SymInfo {
    SymKind kind;
    uint32_t sect;         /* 0-based section index for SYM_LOCAL */
    uint64_t sect_off;     /* offset within section (SYM_LOCAL) or RW base (SYM_COMMON) */
    uint64_t addr;         /* final resolved runtime address */
    int32_t got_slot;      /* -1 if none */
} SymInfo;

typedef struct VeneerEntry {
    uint64_t target;
    uint64_t addr;
} VeneerEntry;

static uint64_t emit_veneer(uint8_t *rx_base, uint64_t *veneer_off, uint64_t veneer_end,
                            VeneerEntry *veneers, uint32_t *veneer_count, uint32_t veneer_cap,
                            uint64_t target) {
    for (uint32_t i = 0; i < *veneer_count; ++i) {
        if (veneers[i].target == target) return veneers[i].addr;
    }
    if (*veneer_count >= veneer_cap || *veneer_off + 20 > veneer_end) {
        fallback("veneer pool exhausted");
    }
    uint8_t *p = rx_base + *veneer_off;
    uint64_t vaddr = (uint64_t)(uintptr_t)p;
    /* movz x16, #imm0; movk x16, #imm1, lsl #16; movk x16, #imm2, lsl #32;
     * movk x16, #imm3, lsl #48; br x16 */
    uint32_t insns[5] = {
        0xd2800010u | (((uint32_t)(target >>  0) & 0xffffu) << 5),
        0xf2a00010u | (((uint32_t)(target >> 16) & 0xffffu) << 5),
        0xf2c00010u | (((uint32_t)(target >> 32) & 0xffffu) << 5),
        0xf2e00010u | (((uint32_t)(target >> 48) & 0xffffu) << 5),
        0xd61f0200u
    };
    memcpy(p, insns, sizeof(insns));
    *veneer_off += 20;
    veneers[(*veneer_count)++] = (VeneerEntry){.target = target, .addr = vaddr};
    return vaddr;
}

static bool patch_adrp(uint32_t *op_out, uint32_t op, uint64_t here, uint64_t to) {
    if ((op & 0x9f000000u) != 0x90000000u) return false;
    int64_t pages = ((int64_t)(to & ~0xfffULL) - (int64_t)(here & ~0xfffULL)) >> 12;
    if (pages >= (1LL << 20) || pages < -(1LL << 20)) return false;
    *op_out = (op & 0x9f00001fu) |
              (((uint32_t)pages & 3u) << 29) |
              (((uint32_t)(pages >> 2) & 0x7ffffu) << 5);
    return true;
}

static void require_sym_usable(const SymInfo *sym, bool want_tlv) {
    if (want_tlv) {
        if (sym->kind != SYM_TLV) fallback("TLVP relocation against non-runtime TLS symbol");
    } else {
        if (sym->kind == SYM_TLV) fallback("non-TLVP relocation against TLS symbol");
        if (sym->kind != SYM_LOCAL && sym->kind != SYM_COMMON && sym->kind != SYM_EXT) {
            fallback("unresolved or unsupported symbol referenced");
        }
    }
}

/* The last thing before the program's own code: after this there is no fallback any more. */
static void say_ready(int fd) {
    if (fd < 0) return;
    ssize_t n;
    do n = write(fd, "1", 1); while (n < 0 && errno == EINTR);
    if (n != 1) fallback("cannot write to the ready fd");
    close(fd);
}

int main(int argc, char **argv) {
    int argi = 1, ready_fd = -1;
    const char *prog_name = NULL, *abi = NULL;
    while (argi + 1 < argc) {
        if (strcmp(argv[argi], "--argv0") == 0) prog_name = argv[argi + 1];
        else if (strcmp(argv[argi], "--abi") == 0) abi = argv[argi + 1];
        else if (strcmp(argv[argi], "--ready-fd") == 0) {
            char *end = NULL;
            errno = 0;
            long fd = strtol(argv[argi + 1], &end, 10);
            if (errno || !end || end == argv[argi + 1] || *end || fd <= STDERR_FILENO || fd > INT32_MAX ||
                fcntl((int)fd, F_GETFD) < 0) fallback("invalid --ready-fd");
            ready_fd = (int)fd;
        } else break;
        argi += 2;
    }
    if (argc <= argi) {
        fprintf(stderr, "usage: clack-host --abi <sha256> [--ready-fd <fd>] [--argv0 <name>] <obj_path> [-- prog_args...]\n");
        return 2;
    }
    if (!abi || !*CLACK_HOST_ABI_SHA || strcmp(abi, CLACK_HOST_ABI_SHA) != 0) fallback("runtime ABI mismatch");
    const char *obj_path = argv[argi++];
    if (!prog_name) prog_name = obj_path;
    int prog_arg_start = argc;
    if (argi < argc) {
        if (strcmp(argv[argi], "--") == 0) {
            prog_arg_start = argi + 1;
        } else {
            prog_arg_start = argi;
        }
    }

    int fd = open(obj_path, O_RDONLY);
    if (fd < 0) fallback("cannot open object file");
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_size < (off_t)sizeof(struct mach_header_64) ||
        st.st_size > (off_t)(256LL << 20)) {
        close(fd);
        fallback("invalid object file size");
    }
    size_t file_len = (size_t)st.st_size;
    uint8_t *file = mmap(NULL, file_len, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (file == MAP_FAILED) fallback("cannot mmap object file");

    const struct mach_header_64 *mh = (const struct mach_header_64 *)file;
    if (mh->magic != MH_MAGIC_64 || mh->cputype != CPU_TYPE_ARM64 ||
        mh->filetype != MH_OBJECT || mh->sizeofcmds > file_len - sizeof(*mh)) {
        fallback("invalid arm64 MH_OBJECT header");
    }

    const struct section_64 *sect_hdrs = NULL;
    uint32_t sect_count = 0;
    const struct nlist_64 *raw_syms = NULL;
    uint32_t sym_count = 0;
    const char *strs = NULL;
    uint32_t strs_len = 0;
    bool seen_seg = false, seen_symtab = false;

    const uint8_t *lc_ptr = file + sizeof(*mh);
    const uint8_t *lc_end = lc_ptr + mh->sizeofcmds;
    for (uint32_t i = 0; i < mh->ncmds; ++i) {
        if ((size_t)(lc_end - lc_ptr) < sizeof(struct load_command)) {
            fallback("truncated load command");
        }
        const struct load_command *lc = (const struct load_command *)lc_ptr;
        if (lc->cmdsize < sizeof(struct load_command) || (lc->cmdsize & 3u) != 0 ||
            lc->cmdsize > (size_t)(lc_end - lc_ptr)) {
            fallback("malformed load command size");
        }
        switch (lc->cmd) {
        case LC_SEGMENT_64: {
            if (seen_seg || lc->cmdsize < sizeof(struct segment_command_64)) {
                fallback("invalid LC_SEGMENT_64");
            }
            const struct segment_command_64 *sg = (const struct segment_command_64 *)lc_ptr;
            if (sg->nsects > (lc->cmdsize - sizeof(*sg)) / sizeof(struct section_64)) {
                fallback("segment nsects overflow");
            }
            sect_hdrs = (const struct section_64 *)(sg + 1);
            sect_count = sg->nsects;
            seen_seg = true;
            break;
        }
        case LC_SYMTAB: {
            if (seen_symtab || lc->cmdsize < sizeof(struct symtab_command)) {
                fallback("invalid LC_SYMTAB");
            }
            const struct symtab_command *sc = (const struct symtab_command *)lc_ptr;
            if (sc->symoff > file_len ||
                sc->nsyms > (file_len - sc->symoff) / sizeof(struct nlist_64) ||
                sc->stroff > file_len || sc->strsize > file_len - sc->stroff ||
                (sc->strsize > 0 && file[sc->stroff + sc->strsize - 1] != '\0')) {
                fallback("invalid symtab bounds");
            }
            raw_syms = (const struct nlist_64 *)(file + sc->symoff);
            sym_count = sc->nsyms;
            strs = (const char *)(file + sc->stroff);
            strs_len = sc->strsize;
            seen_symtab = true;
            break;
        }
        case LC_BUILD_VERSION: {
            if (lc->cmdsize < sizeof(struct build_version_command)) {
                fallback("truncated LC_BUILD_VERSION");
            }
            const struct build_version_command *bv = (const struct build_version_command *)lc_ptr;
            if (bv->platform != PLATFORM_MACOS) fallback("non-macOS build platform");
            break;
        }
        case LC_DYSYMTAB:
        case LC_VERSION_MIN_MACOSX:
        case LC_DATA_IN_CODE:
        case LC_LINKER_OPTIMIZATION_HINT:
        case LC_NOTE:
            break;
        default:
            fallback("unsupported load command");
        }
        lc_ptr += lc->cmdsize;
    }

    if (!seen_seg || !seen_symtab || sect_count == 0 || sym_count == 0) {
        fallback("missing segment or symtab");
    }

    SectInfo *sects = calloc(sect_count, sizeof(SectInfo));
    SymInfo *syms = calloc(sym_count, sizeof(SymInfo));
    if (!sects || !syms) fallback("out of memory");

    uint64_t rx_cursor = 0;
    uint64_t rw_cursor = 0;
    for (uint32_t i = 0; i < sect_count; ++i) {
        const struct section_64 *h = &sect_hdrs[i];
        SectKind k = classify_section(h);
        if (k == SK_REFUSE && h->size == 0 && h->nreloc == 0) k = SK_SKIP;
        if (k == SK_REFUSE) fallback("unsupported section");
        sects[i].h = h;
        sects[i].kind = k;
        if (k == SK_SKIP) continue;

        if (h->align > 14 || h->size > (64ULL << 20)) fallback("section alignment or size out of bounds");
        if (k != SK_ZERO) {
            if (h->offset > file_len || h->size > file_len - h->offset) {
                fallback("section file range out of bounds");
            }
        }
        if (h->reloff > file_len ||
            h->nreloc > (file_len - h->reloff) / sizeof(struct relocation_info)) {
            fallback("section relocations out of bounds");
        }
        if (k == SK_INIT && (h->size % 8) != 0) {
            fallback("misaligned __mod_init_func section");
        }

        uint64_t align = 1ULL << h->align;
        if (k == SK_RX) {
            if ((h->flags & S_ATTR_PURE_INSTRUCTIONS) && align < 4) align = 4;
            rx_cursor = align_up(rx_cursor, align);
            sects[i].off = rx_cursor;
            rx_cursor += h->size;
        } else {
            rw_cursor = align_up(rw_cursor, align);
            sects[i].off = rw_cursor;
            rw_cursor += h->size;
        }
    }

    int64_t main_sym = -1;
    for (uint32_t i = 0; i < sym_count; ++i) {
        const struct nlist_64 *y = &raw_syms[i];
        syms[i].got_slot = -1;
        if (y->n_un.n_strx >= strs_len) fallback("symbol string offset out of bounds");
        if (y->n_type & N_STAB) {
            syms[i].kind = SYM_IGNORE;
            continue;
        }
        const char *name = strs + y->n_un.n_strx;
        uint8_t ntype = y->n_type & N_TYPE;
        if (ntype == N_SECT) {
            if (y->n_sect == 0 || y->n_sect > sect_count) fallback("symbol section index out of range");
            uint32_t sidx = (uint32_t)y->n_sect - 1u;
            if (sects[sidx].kind == SK_SKIP) {
                syms[i].kind = SYM_SKIPPED;
                continue;
            }
            const struct section_64 *sh = sects[sidx].h;
            if (y->n_value < sh->addr || y->n_value - sh->addr > sh->size) {
                fallback("symbol address outside its section");
            }
            syms[i].kind = SYM_LOCAL;
            syms[i].sect = sidx;
            syms[i].sect_off = y->n_value - sh->addr;
            if ((y->n_type & N_EXT) && strcmp(name, "_main") == 0) {
                if (sects[sidx].kind != SK_RX) fallback("_main not in executable section");
                main_sym = (int64_t)i;
            }
        } else if (ntype == N_UNDF) {
            if ((y->n_type & N_EXT) && y->n_value > 0) {
                uint8_t p2 = GET_COMM_ALIGN(y->n_desc);
                if (p2 > 14) fallback("common symbol alignment too large");
                uint64_t align = p2 ? (1ULL << p2) : 8ULL;
                if (y->n_value > (64ULL << 20)) fallback("common symbol too large");
                rw_cursor = align_up(rw_cursor, align);
                syms[i].kind = SYM_COMMON;
                syms[i].sect_off = rw_cursor;
                rw_cursor += y->n_value;
            } else if (y->n_type & N_EXT) {
                if (strcmp(name, "_clack_kept") == 0) {
                    syms[i].kind = SYM_TLV;
                    syms[i].addr = (uint64_t)(uintptr_t)get_tlv_desc_kept();
                } else if (strcmp(name, "_clack_panicking") == 0) {
                    syms[i].kind = SYM_TLV;
                    syms[i].addr = (uint64_t)(uintptr_t)get_tlv_desc_panicking();
                } else if (strcmp(name, "_clack_half_done") == 0) {
                    syms[i].kind = SYM_TLV;
                    syms[i].addr = (uint64_t)(uintptr_t)get_tlv_desc_half_done();
                } else if (strcmp(name, "___dso_handle") == 0) {
                    syms[i].kind = SYM_EXT;
                    syms[i].addr = (uint64_t)(uintptr_t)&__dso_handle;
                } else if (strcmp(name, "__mh_execute_header") == 0) {
                    syms[i].kind = SYM_EXT;
                    syms[i].addr = (uint64_t)(uintptr_t)&_mh_execute_header;
                } else if (name[0] == '_') {
                    void *p = dlsym(RTLD_DEFAULT, name + 1);
                    if (p) {
                        syms[i].kind = SYM_EXT;
                        syms[i].addr = (uint64_t)(uintptr_t)p;
                    } else if (y->n_desc & N_WEAK_REF) {
                        syms[i].kind = SYM_EXT;
                        syms[i].addr = 0;
                    } else {
                        syms[i].kind = SYM_UNRESOLVED;
                    }
                } else {
                    syms[i].kind = SYM_UNRESOLVED;
                }
            } else {
                syms[i].kind = SYM_UNRESOLVED;
            }
        } else {
            syms[i].kind = SYM_UNSUPPORTED;
        }
    }

    if (main_sym < 0) fallback("_main symbol not found");

    /* Pre-scan relocations to validate all types/bounds and count GOT + veneer slots. */
    uint32_t got_count = 0;
    uint32_t max_veneers = 0;
    for (uint32_t s = 0; s < sect_count; ++s) {
        if (sects[s].kind == SK_SKIP || sects[s].h->nreloc == 0) continue;
        const struct relocation_info *rels =
            (const struct relocation_info *)(file + sects[s].h->reloff);
        uint32_t nrel = sects[s].h->nreloc;
        for (uint32_t i = 0; i < nrel; ++i) {
            struct relocation_info r = rels[i];
            if (r.r_address < 0 || r.r_length > 3) fallback("invalid relocation address or length");
            uint64_t width = 1ULL << r.r_length;
            if ((uint64_t)r.r_address > sects[s].h->size ||
                width > sects[s].h->size - (uint64_t)r.r_address) {
                fallback("relocation out of section bounds");
            }
            switch (r.r_type) {
            case ARM64_RELOC_ADDEND:
                if (r.r_extern || r.r_pcrel || r.r_length != 2 || i + 1 >= nrel ||
                    rels[i + 1].r_address != r.r_address) {
                    fallback("malformed ARM64_RELOC_ADDEND");
                }
                break;
            case ARM64_RELOC_SUBTRACTOR: {
                if (i + 1 >= nrel) fallback("dangling ARM64_RELOC_SUBTRACTOR");
                struct relocation_info r2 = rels[++i];
                if (r2.r_type != ARM64_RELOC_UNSIGNED || r2.r_address != r.r_address ||
                    r2.r_length != r.r_length || !r.r_extern || !r2.r_extern ||
                    (r.r_length != 2 && r.r_length != 3)) {
                    fallback("malformed SUBTRACTOR/UNSIGNED pair");
                }
                if (r.r_symbolnum >= sym_count || r2.r_symbolnum >= sym_count) {
                    fallback("relocation symbol index out of bounds");
                }
                require_sym_usable(&syms[r.r_symbolnum], false);
                require_sym_usable(&syms[r2.r_symbolnum], false);
                break;
            }
            case ARM64_RELOC_UNSIGNED:
                if (r.r_length != 3) fallback("non-64-bit ARM64_RELOC_UNSIGNED");
                if (r.r_extern) {
                    if (r.r_symbolnum >= sym_count) fallback("relocation symbol index out of bounds");
                    require_sym_usable(&syms[r.r_symbolnum], false);
                } else {
                    if (r.r_symbolnum == 0 || r.r_symbolnum > sect_count ||
                        sects[r.r_symbolnum - 1].kind == SK_SKIP) {
                        fallback("internal UNSIGNED relocation to invalid/skipped section");
                    }
                }
                break;
            case ARM64_RELOC_BRANCH26:
                if (!r.r_extern || !r.r_pcrel || r.r_length != 2 || (r.r_address & 3) != 0) {
                    fallback("malformed ARM64_RELOC_BRANCH26");
                }
                if (r.r_symbolnum >= sym_count) fallback("relocation symbol index out of bounds");
                require_sym_usable(&syms[r.r_symbolnum], false);
                max_veneers++;
                break;
            case ARM64_RELOC_PAGE21:
                if (!r.r_extern || !r.r_pcrel || r.r_length != 2 || (r.r_address & 3) != 0) {
                    fallback("malformed ARM64_RELOC_PAGE21");
                }
                if (r.r_symbolnum >= sym_count) fallback("relocation symbol index out of bounds");
                require_sym_usable(&syms[r.r_symbolnum], false);
                break;
            case ARM64_RELOC_PAGEOFF12:
                if (!r.r_extern || r.r_pcrel || r.r_length != 2 || (r.r_address & 3) != 0) {
                    fallback("malformed ARM64_RELOC_PAGEOFF12");
                }
                if (r.r_symbolnum >= sym_count) fallback("relocation symbol index out of bounds");
                require_sym_usable(&syms[r.r_symbolnum], false);
                break;
            case ARM64_RELOC_GOT_LOAD_PAGE21:
            case ARM64_RELOC_GOT_LOAD_PAGEOFF12:
                if (!r.r_extern || r.r_length != 2 || (r.r_address & 3) != 0 ||
                    (r.r_type == ARM64_RELOC_GOT_LOAD_PAGE21 && !r.r_pcrel) ||
                    (r.r_type == ARM64_RELOC_GOT_LOAD_PAGEOFF12 && r.r_pcrel)) {
                    fallback("malformed GOT_LOAD relocation");
                }
                if (r.r_symbolnum >= sym_count) fallback("relocation symbol index out of bounds");
                require_sym_usable(&syms[r.r_symbolnum], false);
                if (syms[r.r_symbolnum].got_slot < 0) {
                    syms[r.r_symbolnum].got_slot = (int32_t)(got_count++);
                }
                break;
            case ARM64_RELOC_POINTER_TO_GOT:
                if (!r.r_extern) fallback("non-extern POINTER_TO_GOT");
                if (!((r.r_length == 2 && r.r_pcrel) || (r.r_length == 3 && !r.r_pcrel))) {
                    fallback("unsupported POINTER_TO_GOT encoding");
                }
                if (r.r_symbolnum >= sym_count) fallback("relocation symbol index out of bounds");
                require_sym_usable(&syms[r.r_symbolnum], false);
                if (syms[r.r_symbolnum].got_slot < 0) {
                    syms[r.r_symbolnum].got_slot = (int32_t)(got_count++);
                }
                break;
            case ARM64_RELOC_TLVP_LOAD_PAGE21:
            case ARM64_RELOC_TLVP_LOAD_PAGEOFF12:
                if (!r.r_extern || r.r_length != 2 || (r.r_address & 3) != 0 ||
                    (r.r_type == ARM64_RELOC_TLVP_LOAD_PAGE21 && !r.r_pcrel) ||
                    (r.r_type == ARM64_RELOC_TLVP_LOAD_PAGEOFF12 && r.r_pcrel)) {
                    fallback("malformed TLVP_LOAD relocation");
                }
                if (r.r_symbolnum >= sym_count) fallback("relocation symbol index out of bounds");
                require_sym_usable(&syms[r.r_symbolnum], true);
                if (syms[r.r_symbolnum].got_slot < 0) {
                    syms[r.r_symbolnum].got_slot = (int32_t)(got_count++);
                }
                break;
            default:
                fallback("unsupported arm64 relocation type");
            }
        }
    }

    long ps = sysconf(_SC_PAGESIZE);
    uint64_t page_size = (ps > 0) ? (uint64_t)ps : 16384ULL;

    rx_cursor = align_up(rx_cursor, 4);
    uint64_t veneer_off = rx_cursor;
    uint64_t veneer_bytes = (uint64_t)max_veneers * 20ULL;
    if (rx_cursor > (256ULL << 20) || rw_cursor > (256ULL << 20)) fallback("image too large");
    uint64_t rx_total = align_up(veneer_off + veneer_bytes, page_size);
    if (rx_total == 0) rx_total = page_size;

    rw_cursor = align_up(rw_cursor, 8);
    uint64_t got_off = rw_cursor;
    uint64_t rw_total = align_up(got_off + (uint64_t)got_count * 8ULL, page_size);

    uint8_t *rx_base = mmap(NULL, (size_t)rx_total,
                            PROT_READ | PROT_WRITE | PROT_EXEC,
                            MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
    if (rx_base == MAP_FAILED) fallback("mmap MAP_JIT failed");

    uint8_t *rw_base = NULL;
    if (rw_total > 0) {
        rw_base = mmap(rx_base + rx_total, (size_t)rw_total,
                       PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANON, -1, 0);
        if (rw_base == MAP_FAILED) fallback("mmap RW data failed");
    }

    /* Finalize section and symbol virtual addresses. */
    for (uint32_t i = 0; i < sect_count; ++i) {
        if (sects[i].kind == SK_SKIP) continue;
        if (sects[i].kind == SK_RX) {
            sects[i].dest = rx_base + sects[i].off;
        } else {
            sects[i].dest = rw_base + sects[i].off;
        }
        sects[i].runtime_addr = (uint64_t)(uintptr_t)sects[i].dest;
    }

    for (uint32_t i = 0; i < sym_count; ++i) {
        if (syms[i].kind == SYM_LOCAL) {
            syms[i].addr = sects[syms[i].sect].runtime_addr + syms[i].sect_off;
        } else if (syms[i].kind == SYM_COMMON) {
            syms[i].addr = (uint64_t)(uintptr_t)(rw_base + syms[i].sect_off);
        }
    }

    uint64_t *got_table = got_count ? (uint64_t *)(rw_base + got_off) : NULL;
    for (uint32_t i = 0; i < sym_count; ++i) {
        if (syms[i].got_slot >= 0) {
            got_table[syms[i].got_slot] = syms[i].addr;
        }
    }

    VeneerEntry *veneers = max_veneers ? calloc(max_veneers, sizeof(VeneerEntry)) : NULL;
    if (max_veneers && !veneers) fallback("out of memory for veneers");
    uint32_t veneer_count = 0;
    uint64_t veneer_end = veneer_off + veneer_bytes;

    /* Switch MAP_JIT to writable (non-executable) for copy + relocation. */
    pthread_jit_write_protect_np(0);

    for (uint32_t i = 0; i < sect_count; ++i) {
        if (sects[i].kind == SK_SKIP || sects[i].kind == SK_ZERO) continue;
        if (sects[i].h->size > 0) {
            memcpy(sects[i].dest, file + sects[i].h->offset, (size_t)sects[i].h->size);
        }
    }

    /* Apply relocations across all loaded sections. */
    for (uint32_t s = 0; s < sect_count; ++s) {
        if (sects[s].kind == SK_SKIP || sects[s].h->nreloc == 0) continue;
        const struct relocation_info *rels =
            (const struct relocation_info *)(file + sects[s].h->reloff);
        uint32_t nrel = sects[s].h->nreloc;
        bool has_addend = false;
        int64_t addend = 0;

        for (uint32_t i = 0; i < nrel; ++i) {
            struct relocation_info r = rels[i];
            uint32_t at = (uint32_t)r.r_address;
            uint8_t *slot = sects[s].dest + at;
            uint64_t here = sects[s].runtime_addr + at;

            if (r.r_type == ARM64_RELOC_ADDEND) {
                uint32_t raw = r.r_symbolnum & 0x00ffffffu;
                if (raw & 0x00800000u) raw |= 0xff000000u;
                addend = (int64_t)(int32_t)raw;
                has_addend = true;
                continue;
            }

            if (has_addend &&
                r.r_type != ARM64_RELOC_BRANCH26 &&
                r.r_type != ARM64_RELOC_PAGE21 &&
                r.r_type != ARM64_RELOC_PAGEOFF12) {
                fallback("ARM64_RELOC_ADDEND applied to unsupported relocation");
            }

            switch (r.r_type) {
            case ARM64_RELOC_SUBTRACTOR: {
                struct relocation_info r2 = rels[++i];
                uint64_t plus = syms[r2.r_symbolnum].addr;
                uint64_t minus = syms[r.r_symbolnum].addr;
                if (r.r_length == 3) {
                    int64_t existing = (int64_t)read_u64(slot);
                    uint64_t v = (plus - minus) + (uint64_t)existing;
                    write_u64(slot, v);
                } else {
                    int64_t existing = (int64_t)(int32_t)read_u32(slot);
                    int64_t v = (int64_t)(plus - minus) + existing;
                    if (v < INT32_MIN || v > INT32_MAX) fallback("SUBTRACTOR 32-bit overflow");
                    write_u32(slot, (uint32_t)(int32_t)v);
                }
                break;
            }
            case ARM64_RELOC_UNSIGNED: {
                uint64_t existing = read_u64(slot);
                uint64_t val = 0;
                if (r.r_extern) {
                    val = syms[r.r_symbolnum].addr + existing;
                } else {
                    uint32_t target_sect = r.r_symbolnum - 1u;
                    const struct section_64 *th = sects[target_sect].h;
                    if (existing < th->addr || existing - th->addr > th->size) {
                        fallback("internal UNSIGNED relocation target out of section");
                    }
                    val = sects[target_sect].runtime_addr + (existing - th->addr);
                }
                write_u64(slot, val);
                break;
            }
            case ARM64_RELOC_BRANCH26: {
                if (sects[s].kind != SK_RX) fallback("BRANCH26 in non-executable section");
                uint32_t op = read_u32(slot);
                if ((op & 0x7c000000u) != 0x14000000u) fallback("BRANCH26 non-branch instruction");
                uint64_t target = syms[r.r_symbolnum].addr + (uint64_t)addend;
                if (target == 0) fallback("BRANCH26 null target");
                int64_t diff = (int64_t)(target - here);
                if (diff >= (1LL << 27) || diff < -(1LL << 27) || (diff & 3) != 0) {
                    uint64_t vaddr = emit_veneer(rx_base, &veneer_off, veneer_end,
                                                 veneers, &veneer_count, max_veneers, target);
                    diff = (int64_t)(vaddr - here);
                    if (diff >= (1LL << 27) || diff < -(1LL << 27) || (diff & 3) != 0) {
                        fallback("veneer out of BRANCH26 range");
                    }
                }
                op = (op & 0xfc000000u) | ((uint32_t)(diff >> 2) & 0x03ffffffu);
                write_u32(slot, op);
                break;
            }
            case ARM64_RELOC_PAGE21: {
                uint64_t target = syms[r.r_symbolnum].addr + (uint64_t)addend;
                uint32_t op = read_u32(slot), patched = 0;
                if (!patch_adrp(&patched, op, here, target)) {
                    fallback("PAGE21 invalid instruction or out of 4GB range");
                }
                write_u32(slot, patched);
                break;
            }
            case ARM64_RELOC_PAGEOFF12: {
                uint64_t target = syms[r.r_symbolnum].addr + (uint64_t)addend;
                uint32_t op = read_u32(slot);
                uint32_t low = (uint32_t)(target & 0xfffu);
                int shift = 0;
                if ((op & 0x3b000000u) == 0x39000000u) {
                    shift = (int)(op >> 30);
                    if (shift == 0 && (op & 0x04800000u) == 0x04800000u) shift = 4;
                } else if ((op & 0x7fc00000u) == 0x11000000u) {
                    shift = 0;
                } else {
                    fallback("PAGEOFF12 unknown instruction");
                }
                if ((low & ((1u << shift) - 1u)) != 0) {
                    fallback("PAGEOFF12 unaligned target address");
                }
                op = (op & ~0x003ffc00u) | ((low >> shift) << 10);
                write_u32(slot, op);
                break;
            }
            case ARM64_RELOC_GOT_LOAD_PAGE21:
            case ARM64_RELOC_TLVP_LOAD_PAGE21: {
                int32_t gslot = syms[r.r_symbolnum].got_slot;
                uint64_t got_addr = (uint64_t)(uintptr_t)&got_table[gslot];
                uint32_t op = read_u32(slot), patched = 0;
                if (!patch_adrp(&patched, op, here, got_addr)) {
                    fallback("GOT/TLVP PAGE21 invalid instruction or out of range");
                }
                write_u32(slot, patched);
                break;
            }
            case ARM64_RELOC_GOT_LOAD_PAGEOFF12:
            case ARM64_RELOC_TLVP_LOAD_PAGEOFF12: {
                int32_t gslot = syms[r.r_symbolnum].got_slot;
                uint64_t got_addr = (uint64_t)(uintptr_t)&got_table[gslot];
                uint32_t op = read_u32(slot);
                if ((op & 0xffc00000u) != 0xf9400000u || (got_addr & 7u) != 0) {
                    fallback("GOT/TLVP PAGEOFF12 invalid ldr or alignment");
                }
                op = (op & ~0x003ffc00u) | (((uint32_t)((got_addr & 0xfffu) >> 3)) << 10);
                write_u32(slot, op);
                break;
            }
            case ARM64_RELOC_POINTER_TO_GOT: {
                int32_t gslot = syms[r.r_symbolnum].got_slot;
                uint64_t got_addr = (uint64_t)(uintptr_t)&got_table[gslot];
                if (r.r_length == 2 && r.r_pcrel) {
                    int64_t diff = (int64_t)(got_addr - here);
                    if (diff < INT32_MIN || diff > INT32_MAX) {
                        fallback("POINTER_TO_GOT 32-bit overflow");
                    }
                    write_u32(slot, (uint32_t)(int32_t)diff);
                } else {
                    write_u64(slot, got_addr);
                }
                break;
            }
            default:
                fallback("unexpected relocation type in apply pass");
            }
            has_addend = false;
            addend = 0;
        }
        if (has_addend) fallback("trailing ARM64_RELOC_ADDEND");
    }

    /* Enforce hardware W^X (RX only) and flush instruction cache before executing. */
    pthread_jit_write_protect_np(1);
    sys_icache_invalidate(rx_base, (size_t)rx_total);

    /* Collect constructors and _main address before freeing loader metadata. */
    uint64_t main_addr = syms[main_sym].addr;
    size_t init_cap = 0;
    for (uint32_t i = 0; i < sect_count; ++i) {
        if (sects[i].kind == SK_INIT) init_cap += (size_t)(sects[i].h->size / 8);
    }
    uint64_t *inits = init_cap ? malloc(init_cap * sizeof(uint64_t)) : NULL;
    if (init_cap && !inits) fallback("out of memory for constructors");
    size_t init_count = 0;
    for (uint32_t i = 0; i < sect_count; ++i) {
        if (sects[i].kind != SK_INIT) continue;
        size_t n = (size_t)(sects[i].h->size / 8);
        for (size_t k = 0; k < n; ++k) {
            uint64_t fn = read_u64(sects[i].dest + k * 8);
            if (fn != 0) inits[init_count++] = fn;
        }
    }

    munmap(file, file_len);
    free(veneers);
    free(syms);
    free(sects);

    /* Build argv for the loaded program: argv[0] = obj_path, followed by prog_args. */
    int prog_argc = 1 + (argc - prog_arg_start);
    char **prog_argv = calloc((size_t)prog_argc + 1, sizeof(char *));
    if (!prog_argv) {
        free(inits);
        fallback("out of memory for argv");
    }
    prog_argv[0] = (char *)prog_name;
    for (int i = 0; i < argc - prog_arg_start; ++i) {
        prog_argv[1 + i] = argv[prog_arg_start + i];
    }
    prog_argv[prog_argc] = NULL;

    say_ready(ready_fd);

    for (size_t i = 0; i < init_count; ++i) {
        void (*ctor)(int, char **) = (void (*)(int, char **))(uintptr_t)inits[i];
        ctor(prog_argc, prog_argv);
    }
    free(inits);

    int (*prog_main)(int, char **) = (int (*)(int, char **))(uintptr_t)main_addr;
    int rc = prog_main(prog_argc, prog_argv);
    free(prog_argv);
    fflush(NULL);
    return rc;
}

#endif /* __APPLE__ && __aarch64__ */
