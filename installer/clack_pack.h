/* Binary payload archive format (CLPK v1) for Clack native installers. */
#ifndef CLACK_PACK_H
#define CLACK_PACK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define CLPK_MAGIC0 'C'
#define CLPK_MAGIC1 'L'
#define CLPK_MAGIC2 'P'
#define CLPK_MAGIC3 'K'
#define CLPK_FORMAT_VERSION 1U
#define CLPK_HEADER_SIZE 64U
#define CLPK_ENTRY_FIXED 44U

#define CLPK_FLAG_COMPRESSED 0x0001U
#define CLPK_FLAG_EXECUTABLE 0x0002U

typedef struct {
    uint32_t file_count;
    char version[16];
    char platform[16];
} ClpkHeader;

typedef struct {
    const char *path;
    uint16_t path_len;
    uint16_t flags;
    uint32_t raw_size;
    uint32_t comp_size;
    const uint8_t *sha256;
    const uint8_t *data;
} ClpkEntry;

static inline uint16_t clpk_rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline uint32_t clpk_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline void clpk_wr16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

static inline void clpk_wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static inline bool clpk_safe_relpath(const char *path, size_t len) {
    if (len == 0 || len > 512) return false;
    if (path[0] == '/' || path[0] == '\\') return false;
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)path[i];
        if (c < 0x20U || c == '\\' || c == ':') return false;
        if (c == '.' && (i == 0 || path[i - 1] == '/')) {
            if (i + 1 < len && path[i + 1] == '.' &&
                (i + 2 == len || path[i + 2] == '/')) {
                return false;
            }
        }
    }
    return path[len - 1] != '/';
}

static inline bool clpk_parse_header(const uint8_t *buf, size_t len, ClpkHeader *hdr) {
    if (len < CLPK_HEADER_SIZE) return false;
    if (buf[0] != CLPK_MAGIC0 || buf[1] != CLPK_MAGIC1 ||
        buf[2] != CLPK_MAGIC2 || buf[3] != CLPK_MAGIC3) return false;
    if (clpk_rd32(buf + 4) != CLPK_FORMAT_VERSION) return false;
    hdr->file_count = clpk_rd32(buf + 8);
    if (hdr->file_count == 0 || hdr->file_count > 1024U) return false;
    memcpy(hdr->version, buf + 16, 16);
    hdr->version[15] = '\0';
    memcpy(hdr->platform, buf + 32, 16);
    hdr->platform[15] = '\0';
    return hdr->version[0] != '\0' && hdr->platform[0] != '\0';
}

static inline bool clpk_next_entry(const uint8_t *buf, size_t len, size_t *offset, ClpkEntry *e) {
    if (*offset + CLPK_ENTRY_FIXED > len) return false;
    const uint8_t *p = buf + *offset;
    e->path_len = clpk_rd16(p + 0);
    e->flags = clpk_rd16(p + 2);
    e->raw_size = clpk_rd32(p + 4);
    e->comp_size = clpk_rd32(p + 8);
    e->sha256 = p + 12;
    size_t hdr_end = *offset + CLPK_ENTRY_FIXED + (size_t)e->path_len;
    if (hdr_end > len || hdr_end + (size_t)e->comp_size > len) return false;
    e->path = (const char *)(buf + *offset + CLPK_ENTRY_FIXED);
    if (!clpk_safe_relpath(e->path, e->path_len)) return false;
    if (!(e->flags & CLPK_FLAG_COMPRESSED) && e->comp_size != e->raw_size) return false;
    e->data = buf + hdr_end;
    *offset = hdr_end + (size_t)e->comp_size;
    return true;
}

#endif /* CLACK_PACK_H */
