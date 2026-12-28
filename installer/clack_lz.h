/* Tiny pure-C11 LZ77 block codec for Clack native installers (zero external deps).
 *
 * Stream format:
 *   token < 128 : literal run of (token + 1) bytes (1..128)
 *   token >= 128: match of length 3 + (token - 128) [+ extra bytes if (token - 128) == 127],
 *                 followed by 2-byte little-endian offset (1..65535).
 */
#ifndef CLACK_LZ_H
#define CLACK_LZ_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static inline bool clack_lz_decompress(const uint8_t *src, size_t src_len,
                                uint8_t *dst, size_t dst_len) {
    size_t sp = 0, dp = 0;
    while (sp < src_len) {
        uint8_t tok = src[sp++];
        if (tok < 128U) {
            size_t lit = (size_t)tok + 1U;
            if (sp + lit > src_len || dp + lit > dst_len) return false;
            memcpy(dst + dp, src + sp, lit);
            sp += lit;
            dp += lit;
        } else {
            size_t mlen = (size_t)(tok - 128U);
            if (mlen == 127U) {
                for (;;) {
                    if (sp >= src_len) return false;
                    uint8_t extra = src[sp++];
                    mlen += extra;
                    if (mlen > dst_len) return false;
                    if (extra < 255U) break;
                }
            }
            mlen += 3U;
            if (sp + 2U > src_len) return false;
            size_t dist = (size_t)src[sp] | ((size_t)src[sp + 1U] << 8);
            sp += 2U;
            if (dist == 0U || dist > dp || dp + mlen > dst_len) return false;
            for (size_t i = 0; i < mlen; ++i) {
                dst[dp] = dst[dp - dist];
                ++dp;
            }
        }
    }
    return dp == dst_len;
}

#ifdef CLACK_LZ_WITH_COMPRESSOR
static inline uint32_t clack_lz_hash3(const uint8_t *p) {
    uint32_t v = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[2];
    return ((v * 2654435761U) >> 16) & 0xFFFFU;
}

/* Compresses src[0..src_len) into dst[0..dst_cap). Returns compressed size, or 0 if it does not fit. */
static inline size_t clack_lz_compress(const uint8_t *src, size_t src_len,
                                uint8_t *dst, size_t dst_cap) {
    enum { HASH_SIZE = 65536, WIN_SIZE = 65535, MAX_CHAIN = 24 };
    int32_t *head = (int32_t *)malloc(HASH_SIZE * sizeof(int32_t));
    int32_t *prev = (int32_t *)malloc((src_len ? src_len : 1) * sizeof(int32_t));
    if (!head || !prev) { free(head); free(prev); return 0; }
    for (size_t i = 0; i < HASH_SIZE; ++i) head[i] = -1;

    size_t sp = 0, dp = 0, lit_start = 0;

    #define FLUSH_LITS(end_pos) do { \
        size_t _p = lit_start; \
        while (_p < (end_pos)) { \
            size_t _n = (end_pos) - _p; \
            if (_n > 128U) _n = 128U; \
            if (dp + 1U + _n > dst_cap) { free(head); free(prev); return 0; } \
            dst[dp++] = (uint8_t)(_n - 1U); \
            memcpy(dst + dp, src + _p, _n); \
            dp += _n; \
            _p += _n; \
        } \
        lit_start = (end_pos); \
    } while (0)

    while (sp < src_len) {
        size_t best_len = 0, best_dist = 0;
        if (sp + 3U <= src_len) {
            uint32_t h = clack_lz_hash3(src + sp);
            int32_t cand = head[h];
            prev[sp] = cand;
            head[h] = (int32_t)sp;

            int steps = 0;
            while (cand >= 0 && steps < MAX_CHAIN) {
                size_t dist = sp - (size_t)cand;
                if (dist > WIN_SIZE) break;
                const uint8_t *a = src + (size_t)cand;
                const uint8_t *b = src + sp;
                if (a[best_len] == b[best_len] && a[0] == b[0] && a[1] == b[1] && a[2] == b[2]) {
                    size_t max_l = src_len - sp;
                    size_t l = 3U;
                    while (l < max_l && a[l] == b[l]) ++l;
                    if (l > best_len) {
                        best_len = l;
                        best_dist = dist;
                        if (best_len >= 256U) break;
                    }
                }
                cand = prev[cand];
                ++steps;
            }
        }

        /* Only emit a match when it actually saves bytes (4+ bytes, or 3 bytes when not splitting a tiny literal run). */
        if (best_len >= 4U || (best_len == 3U && sp == lit_start)) {
            FLUSH_LITS(sp);
            size_t rem = best_len - 3U;
            if (rem < 127U) {
                if (dp + 3U > dst_cap) { free(head); free(prev); return 0; }
                dst[dp++] = (uint8_t)(128U + rem);
            } else {
                size_t extra = rem - 127U;
                size_t need = 1U + (extra / 255U) + 1U + 2U;
                if (dp + need > dst_cap) { free(head); free(prev); return 0; }
                dst[dp++] = 255U;
                while (extra >= 255U) {
                    dst[dp++] = 255U;
                    extra -= 255U;
                }
                dst[dp++] = (uint8_t)extra;
            }
            dst[dp++] = (uint8_t)(best_dist & 0xFFU);
            dst[dp++] = (uint8_t)((best_dist >> 8) & 0xFFU);

            /* Insert skipped positions into hash table for better compression ratio. */
            size_t end_match = sp + best_len;
            for (size_t p = sp + 1U; p < end_match && p + 3U <= src_len; ++p) {
                uint32_t h = clack_lz_hash3(src + p);
                prev[p] = head[h];
                head[h] = (int32_t)p;
            }
            sp = end_match;
            lit_start = sp;
        } else {
            ++sp;
        }
    }
    FLUSH_LITS(src_len);
    #undef FLUSH_LITS

    free(head);
    free(prev);
    return dp;
}
#endif /* CLACK_LZ_WITH_COMPRESSOR */

#endif /* CLACK_LZ_H */
