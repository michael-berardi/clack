/* Native self-contained ELF installer for Clack (Linux x86_64 / arm64).
 * Pure C11 + POSIX, zero external dependencies, atomic file installation, SHA-256 verified.
 */
#define _POSIX_C_SOURCE 200809L

#include "clack_lz.h"
#include "clack_pack.h"
#include "clack_sha256.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef CLACK_PAYLOAD_PATH
#error "Define CLACK_PAYLOAD_PATH to the .clpk payload file"
#endif

__asm__(
    ".section .rodata\n"
    ".globl clack_payload_begin\n"
    ".balign 16\n"
    "clack_payload_begin:\n"
    ".incbin \"" CLACK_PAYLOAD_PATH "\"\n"
    ".globl clack_payload_end\n"
    "clack_payload_end:\n"
    ".byte 0\n"
    ".text\n"
);
extern const uint8_t clack_payload_begin[];
extern const uint8_t clack_payload_end[];

static bool g_quiet = false;

static void info(const char *fmt, ...) {
    if (g_quiet) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stdout, fmt, ap);
    va_end(ap);
}


static bool mkdir_p(const char *path) {
    char buf[4096];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(buf)) return false;
    memcpy(buf, path, len + 1);
    for (size_t i = 1; i < len; ++i) {
        if (buf[i] == '/') {
            buf[i] = '\0';
            if (mkdir(buf, 0755) != 0 && errno != EEXIST) return false;
            buf[i] = '/';
        }
    }
    return mkdir(buf, 0755) == 0 || errno == EEXIST;
}

static bool mkdir_parent(const char *filepath) {
    const char *slash = strrchr(filepath, '/');
    if (!slash || slash == filepath) return true;
    char dir[4096];
    size_t n = (size_t)(slash - filepath);
    if (n >= sizeof(dir)) return false;
    memcpy(dir, filepath, n);
    dir[n] = '\0';
    return mkdir_p(dir);
}

static bool write_file_atomic(const char *dest, const uint8_t *data, size_t len, mode_t mode) {
    if (!mkdir_parent(dest)) return false;
    char tmp[4096];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp.%ld", dest, (long)getpid());
    if (n < 0 || (size_t)n >= sizeof(tmp)) return false;

    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, mode);
    if (fd < 0) return false;

    size_t written = 0;
    while (written < len) {
        ssize_t w = write(fd, data + written, len - written);
        if (w < 0) {
            if (errno == EINTR) continue;
            close(fd);
            unlink(tmp);
            return false;
        }
        written += (size_t)w;
    }
    if (fchmod(fd, mode) != 0 || close(fd) != 0) {
        unlink(tmp);
        return false;
    }
    if (rename(tmp, dest) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

static bool path_contains_dir(const char *dir) {
    const char *env = getenv("PATH");
    if (!env || !*env) return false;
    size_t dlen = strlen(dir);
    while (dlen > 1 && dir[dlen - 1] == '/') --dlen;

    const char *p = env;
    while (*p) {
        const char *colon = strchr(p, ':');
        size_t slen = colon ? (size_t)(colon - p) : strlen(p);
        while (slen > 1 && p[slen - 1] == '/') --slen;
        if (slen == dlen && memcmp(p, dir, dlen) == 0) return true;
        if (!colon) break;
        p = colon + 1;
    }
    return false;
}

static bool find_in_path(const char *cmd, char *out, size_t out_cap) {
    const char *env = getenv("PATH");
    if (!env || !*env) return false;
    const char *p = env;
    while (*p) {
        const char *colon = strchr(p, ':');
        size_t slen = colon ? (size_t)(colon - p) : strlen(p);
        if (slen > 0 && slen + 1 + strlen(cmd) + 1 < out_cap) {
            memcpy(out, p, slen);
            out[slen] = '/';
            strcpy(out + slen + 1, cmd);
            if (access(out, X_OK) == 0) return true;
        }
        if (!colon) break;
        p = colon + 1;
    }
    return false;
}

static bool find_c_compiler(char *out, size_t out_cap) {
    static const char *const compilers[] = { "cc", "clang", "gcc" };
    for (size_t i = 0; i < sizeof(compilers) / sizeof(compilers[0]); ++i) {
        if (find_in_path(compilers[i], out, out_cap)) return true;
    }
    return false;
}

static bool verify_clack_version(const char *bin_path, const char *expected_ver,
                                 char *actual, size_t actual_cap) {
    int fds[2];
    if (pipe(fds) != 0) return false;
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]); close(fds[1]);
        return false;
    }
    if (pid == 0) {
        close(fds[0]);
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[1]);
        char *const argv[] = { (char *)bin_path, "--version", NULL };
        execv(bin_path, argv);
        _exit(127);
    }
    close(fds[1]);
    size_t pos = 0;
    while (pos + 1 < actual_cap) {
        ssize_t r = read(fds[0], actual + pos, actual_cap - 1 - pos);
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (r == 0) break;
        pos += (size_t)r;
    }
    close(fds[0]);
    actual[pos] = '\0';
    while (pos > 0 && (actual[pos - 1] == '\n' || actual[pos - 1] == '\r')) {
        actual[--pos] = '\0';
    }

    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return false;
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) return false;

    char expected[64];
    snprintf(expected, sizeof(expected), "clack %s", expected_ver);
    return strcmp(actual, expected) == 0;
}

static bool extract_entry_bytes(const ClpkEntry *e, uint8_t **out_buf) {
    uint8_t *raw = (uint8_t *)malloc(e->raw_size ? e->raw_size : 1);
    if (!raw) return false;
    if (e->flags & CLPK_FLAG_COMPRESSED) {
        if (!clack_lz_decompress(e->data, e->comp_size, raw, e->raw_size)) {
            free(raw);
            return false;
        }
    } else if (e->raw_size > 0) {
        memcpy(raw, e->data, e->raw_size);
    }
    uint8_t digest[32];
    clack_sha256(raw, e->raw_size, digest);
    if (memcmp(digest, e->sha256, 32) != 0) {
        free(raw);
        return false;
    }
    *out_buf = raw;
    return true;
}

static void default_prefix(char *out, size_t cap) {
    if (geteuid() == 0) {
        snprintf(out, cap, "/usr/local");
        return;
    }
    const char *home = getenv("HOME");
    if (home && *home) {
        snprintf(out, cap, "%s/.local", home);
    } else {
        snprintf(out, cap, "/usr/local");
    }
}

static void print_usage(const char *prog, const ClpkHeader *hdr) {
    printf("Clack %s Native Installer (%s)\n\n"
           "Usage: %s [options]\n\n"
           "Options:\n"
           "  --prefix <dir>   Install under <dir> (default: /usr/local as root, ~/.local as user)\n"
           "  --uninstall      Remove Clack from the target prefix\n"
           "  --check          Verify embedded payload SHA-256 and environment without installing\n"
           "  -q, --quiet      Reduce output\n"
           "  -V, --version    Show installer version and target platform\n"
           "  -h, --help       Show this help\n",
           hdr->version, hdr->platform, prog);
}

int main(int argc, char **argv) {
    const uint8_t *payload = clack_payload_begin;
    size_t payload_len = (size_t)(clack_payload_end - clack_payload_begin);
    ClpkHeader hdr;
    if (!clpk_parse_header(payload, payload_len, &hdr)) {
        fprintf(stderr, "clack-installer: embedded payload is invalid or corrupted\n");
        return 1;
    }

    char prefix[2048];
    default_prefix(prefix, sizeof(prefix));
    bool do_uninstall = false;
    bool do_check = false;

    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            print_usage(argv[0], &hdr);
            return 0;
        } else if (strcmp(arg, "-V") == 0 || strcmp(arg, "--version") == 0) {
            printf("clack-installer %s (%s)\n", hdr.version, hdr.platform);
            return 0;
        } else if (strcmp(arg, "-q") == 0 || strcmp(arg, "--quiet") == 0) {
            g_quiet = true;
        } else if (strcmp(arg, "--uninstall") == 0) {
            do_uninstall = true;
        } else if (strcmp(arg, "--check") == 0) {
            do_check = true;
        } else if (strcmp(arg, "--prefix") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "clack-installer: --prefix requires a directory\n");
                return 2;
            }
            snprintf(prefix, sizeof(prefix), "%s", argv[++i]);
        } else if (strncmp(arg, "--prefix=", 9) == 0) {
            snprintf(prefix, sizeof(prefix), "%s", arg + 9);
        } else {
            fprintf(stderr, "clack-installer: unknown option: %s\n", arg);
            return 2;
        }
    }

    size_t plen = strlen(prefix);
    while (plen > 1 && prefix[plen - 1] == '/') prefix[--plen] = '\0';
    if (plen == 0) {
        fprintf(stderr, "clack-installer: prefix cannot be empty\n");
        return 2;
    }

    if (do_uninstall) {
        size_t off = CLPK_HEADER_SIZE;
        unsigned removed = 0;
        for (uint32_t i = 0; i < hdr.file_count; ++i) {
            ClpkEntry e;
            if (!clpk_next_entry(payload, payload_len, &off, &e)) {
                fprintf(stderr, "clack-installer: payload manifest corrupt\n");
                return 1;
            }
            char dest[4096];
            if (strlen(prefix) + 1 + e.path_len >= sizeof(dest)) { fprintf(stderr, "clack-installer: path too long\n"); return 1; } memcpy(dest, prefix, strlen(prefix)); dest[strlen(prefix)] = '/'; memcpy(dest + strlen(prefix) + 1, e.path, e.path_len); dest[strlen(prefix) + 1 + e.path_len] = '\0';
            if (unlink(dest) == 0) {
                ++removed;
            } else if (errno != ENOENT) {
                fprintf(stderr, "clack-installer: failed to remove %s: %s\n", dest, strerror(errno));
                return 1;
            }
        }
        char dir[4096];
        snprintf(dir, sizeof(dir), "%s/share/clack/runtime", prefix); (void)rmdir(dir);
        snprintf(dir, sizeof(dir), "%s/share/clack", prefix); (void)rmdir(dir);
        snprintf(dir, sizeof(dir), "%s/share", prefix); (void)rmdir(dir);
        snprintf(dir, sizeof(dir), "%s/bin", prefix); (void)rmdir(dir);
        info("Uninstalled Clack %s from %s (%u files removed).\n", hdr.version, prefix, removed);
        return 0;
    }

    if (do_check) {
        size_t off = CLPK_HEADER_SIZE;
        size_t total_bytes = 0;
        for (uint32_t i = 0; i < hdr.file_count; ++i) {
            ClpkEntry e;
            if (!clpk_next_entry(payload, payload_len, &off, &e)) {
                fprintf(stderr, "clack-installer: payload entry %u corrupt\n", i);
                return 1;
            }
            uint8_t *raw = NULL;
            if (!extract_entry_bytes(&e, &raw)) {
                fprintf(stderr, "clack-installer: SHA-256 verification failed for %.*s\n",
                        (int)e.path_len, e.path);
                return 1;
            }
            free(raw);
            total_bytes += e.raw_size;
        }
        char cc_path[4096];
        bool has_cc = find_c_compiler(cc_path, sizeof(cc_path));
        char bin_dir[4096];
        snprintf(bin_dir, sizeof(bin_dir), "%s/bin", prefix);
        bool in_path = path_contains_dir(bin_dir);
        info("Payload OK: Clack %s (%s), %u files, %zu bytes uncompressed (SHA-256 verified)\n",
             hdr.version, hdr.platform, hdr.file_count, total_bytes);
        info("Target prefix: %s (PATH %s)\n", prefix, in_path ? "includes bin" : "does not include bin");
        info("C11 compiler:  %s\n", has_cc ? cc_path : "not found in PATH");
        return 0;
    }

    info("Installing Clack %s (%s) to %s...\n", hdr.version, hdr.platform, prefix);

    size_t off = CLPK_HEADER_SIZE;
    for (uint32_t i = 0; i < hdr.file_count; ++i) {
        ClpkEntry e;
        if (!clpk_next_entry(payload, payload_len, &off, &e)) {
            fprintf(stderr, "clack-installer: payload entry %u corrupt\n", i);
            return 1;
        }
        uint8_t *raw = NULL;
        if (!extract_entry_bytes(&e, &raw)) {
            fprintf(stderr, "clack-installer: SHA-256 verification failed for %.*s\n",
                    (int)e.path_len, e.path);
            return 1;
        }
        char dest[4096];
        size_t _pl = strlen(prefix);
        if (_pl + 1 + e.path_len >= sizeof(dest)) {
            free(raw);
            fprintf(stderr, "clack-installer: destination path too long\n");
            return 1;
        }
        memcpy(dest, prefix, _pl);
        dest[_pl] = '/';
        memcpy(dest + _pl + 1, e.path, e.path_len);
        dest[_pl + 1 + e.path_len] = '\0';
        mode_t mode = (e.flags & CLPK_FLAG_EXECUTABLE) ? 0755 : 0644;
        if (!write_file_atomic(dest, raw, e.raw_size, mode)) {
            fprintf(stderr, "clack-installer: failed to write %s: %s\n", dest, strerror(errno));
            free(raw);
            return 1;
        }
        free(raw);
    }

    char clack_bin[4096], ver_out[256];
    snprintf(clack_bin, sizeof(clack_bin), "%s/bin/clack", prefix);
    if (!verify_clack_version(clack_bin, hdr.version, ver_out, sizeof(ver_out))) {
        fprintf(stderr, "clack-installer: installed binary failed verification (%s): got '%s'\n",
                clack_bin, ver_out);
        return 1;
    }
    info("Verified: %s (%s)\n", ver_out, clack_bin);

    char cc_path[4096];
    if (find_c_compiler(cc_path, sizeof(cc_path))) {
        info("C compiler: %s\n", cc_path);
    } else {
        info("Note: no C11 compiler (cc/clang/gcc) found in PATH.\n"
             "      Install gcc or clang (e.g. 'sudo apt install gcc' or 'sudo dnf install gcc').\n");
    }

    char bin_dir[4096];
    snprintf(bin_dir, sizeof(bin_dir), "%s/bin", prefix);
    if (!path_contains_dir(bin_dir)) {
        info("Add Clack to your PATH:\n"
             "  export PATH=\"%s:$PATH\"\n", bin_dir);
    }
    info("Clack %s installed successfully.\n", hdr.version);
    return 0;
}
