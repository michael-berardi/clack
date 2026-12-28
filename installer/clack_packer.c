/* Build-time payload packer for Clack native installers (pure C11, zero dependencies).
 * Usage: clack_packer <out.clpk> <version> <platform> <stage_root> <relpath[:x]> ...
 */
#define CLACK_LZ_WITH_COMPRESSOR
#include "clack_lz.h"
#include "clack_pack.h"
#include "clack_sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *read_file_all(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    size_t n = (size_t)sz;
    uint8_t *buf = (uint8_t *)malloc(n ? n : 1);
    if (!buf) { fclose(f); return NULL; }
    if (n > 0 && fread(buf, 1, n, f) != n) { free(buf); fclose(f); return NULL; }
    fclose(f);
    *out_len = n;
    return buf;
}

int main(int argc, char **argv) {
    if (argc < 6) {
        fprintf(stderr, "usage: %s <out.clpk> <version> <platform> <stage_root> <relpath[:x]>...\n", argv[0]);
        return 2;
    }
    const char *out_path = argv[1];
    const char *version = argv[2];
    const char *platform = argv[3];
    const char *stage_root = argv[4];
    int nfiles = argc - 5;

    FILE *out = fopen(out_path, "wb");
    if (!out) {
        perror(out_path);
        return 1;
    }

    uint8_t hdr[CLPK_HEADER_SIZE];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = CLPK_MAGIC0; hdr[1] = CLPK_MAGIC1;
    hdr[2] = CLPK_MAGIC2; hdr[3] = CLPK_MAGIC3;
    clpk_wr32(hdr + 4, CLPK_FORMAT_VERSION);
    clpk_wr32(hdr + 8, (uint32_t)nfiles);
    snprintf((char *)(hdr + 16), 16, "%s", version);
    snprintf((char *)(hdr + 32), 16, "%s", platform);
    if (fwrite(hdr, 1, sizeof(hdr), out) != sizeof(hdr)) {
        perror("write header");
        fclose(out);
        return 1;
    }

    size_t total_raw = 0, total_comp = 0;
    for (int i = 0; i < nfiles; ++i) {
        const char *spec = argv[5 + i];
        size_t slen = strlen(spec);
        uint16_t flags = 0;
        if (slen > 2 && spec[slen - 2] == ':' && spec[slen - 1] == 'x') {
            flags |= CLPK_FLAG_EXECUTABLE;
            slen -= 2;
        }
        if (!clpk_safe_relpath(spec, slen)) {
            fprintf(stderr, "clack_packer: unsafe relative path: %.*s\n", (int)slen, spec);
            fclose(out);
            return 1;
        }

        char full[4096];
        int n = snprintf(full, sizeof(full), "%s/%.*s", stage_root, (int)slen, spec);
        if (n < 0 || (size_t)n >= sizeof(full)) {
            fprintf(stderr, "clack_packer: path too long\n");
            fclose(out);
            return 1;
        }

        size_t raw_len = 0;
        uint8_t *raw = read_file_all(full, &raw_len);
        if (!raw) {
            fprintf(stderr, "clack_packer: failed to read %s\n", full);
            fclose(out);
            return 1;
        }
        if (raw_len > 0x7FFFFFFFU) {
            fprintf(stderr, "clack_packer: file too large: %s\n", full);
            free(raw);
            fclose(out);
            return 1;
        }

        uint8_t digest[32];
        clack_sha256(raw, raw_len, digest);

        const uint8_t *payload = raw;
        size_t payload_len = raw_len;
        uint8_t *comp = NULL;
        if (raw_len >= 64U) {
            comp = (uint8_t *)malloc(raw_len);
            if (comp) {
                size_t csz = clack_lz_compress(raw, raw_len, comp, raw_len);
                if (csz > 0 && csz < raw_len) {
                    /* Round-trip verify right at pack time! */
                    uint8_t *check = (uint8_t *)malloc(raw_len);
                    if (!check || !clack_lz_decompress(comp, csz, check, raw_len) ||
                        memcmp(check, raw, raw_len) != 0) {
                        fprintf(stderr, "clack_packer: round-trip verification failed for %.*s\n", (int)slen, spec);
                        free(check); free(comp); free(raw); fclose(out);
                        return 1;
                    }
                    free(check);
                    flags |= CLPK_FLAG_COMPRESSED;
                    payload = comp;
                    payload_len = csz;
                }
            }
        }

        uint8_t ehdr[CLPK_ENTRY_FIXED];
        clpk_wr16(ehdr + 0, (uint16_t)slen);
        clpk_wr16(ehdr + 2, flags);
        clpk_wr32(ehdr + 4, (uint32_t)raw_len);
        clpk_wr32(ehdr + 8, (uint32_t)payload_len);
        memcpy(ehdr + 12, digest, 32);

        if (fwrite(ehdr, 1, sizeof(ehdr), out) != sizeof(ehdr) ||
            fwrite(spec, 1, slen, out) != slen ||
            (payload_len > 0 && fwrite(payload, 1, payload_len, out) != payload_len)) {
            perror("write entry");
            free(comp); free(raw); fclose(out);
            return 1;
        }

        total_raw += raw_len;
        total_comp += payload_len;
        free(comp);
        free(raw);
    }

    if (fclose(out) != 0) {
        perror("close");
        return 1;
    }
    fprintf(stderr, "[clack-pack] %s (%s %s): %d files, %zu -> %zu bytes (%.1f%%)\n",
            out_path, platform, version, nfiles, total_raw, total_comp,
            total_raw ? (100.0 * (double)total_comp / (double)total_raw) : 0.0);
    return 0;
}
