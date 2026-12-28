/* Native self-contained Win32 PE32+ installer for Clack (Windows x64).
 * Pure C11 + Win32 API (kernel32, advapi32, user32), zero external DLLs,
 * atomic file writes, SHA-256 verified payload, HKCU\Environment Path management.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "clack_lz.h"
#include "clack_pack.h"
#include "clack_sha256.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef CLACK_PAYLOAD_PATH
#error "Define CLACK_PAYLOAD_PATH to the .clpk payload file"
#endif

__asm__(
    ".section .rdata,\"dr\"\n"
    ".globl clack_payload_begin\n"
    ".balign 16\n"
    "clack_payload_begin:\n"
    ".incbin \"" CLACK_PAYLOAD_PATH "\"\n"
    ".globl clack_payload_end\n"
    ".balign 1\n"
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

static bool mkdir_p_win(const char *path) {
    char buf[4096];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(buf)) return false;
    memcpy(buf, path, len + 1);
    for (size_t i = 0; i < len; ++i) {
        if (buf[i] == '/') buf[i] = '\\';
    }
    size_t start = 0;
    if (len >= 3 && isalpha((unsigned char)buf[0]) && buf[1] == ':' && buf[2] == '\\') {
        start = 3;
    } else if (len >= 2 && buf[0] == '\\' && buf[1] == '\\') {
        start = 2;
    }
    for (size_t i = start; i < len; ++i) {
        if (buf[i] == '\\') {
            buf[i] = '\0';
            if (buf[0] != '\0') {
                if (!CreateDirectoryA(buf, NULL)) {
                    DWORD err = GetLastError();
                    if (err != ERROR_ALREADY_EXISTS) return false;
                }
            }
            buf[i] = '\\';
        }
    }
    if (!CreateDirectoryA(buf, NULL)) {
        DWORD err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS) return false;
    }
    return true;
}

static bool mkdir_parent_win(const char *filepath) {
    const char *slash = strrchr(filepath, '\\');
    if (!slash) return true;
    size_t n = (size_t)(slash - filepath);
    if (n == 0 || (n == 2 && filepath[1] == ':')) return true;
    char dir[4096];
    if (n >= sizeof(dir)) return false;
    memcpy(dir, filepath, n);
    dir[n] = '\0';
    return mkdir_p_win(dir);
}

static void build_win_path(char *out, size_t cap, const char *prefix, const char *rel, size_t rel_len) {
    size_t plen = strlen(prefix);
    size_t pos = 0;
    if (plen >= cap) plen = cap - 1;
    memcpy(out, prefix, plen);
    pos = plen;
    if (pos > 0 && out[pos - 1] != '\\' && pos + 1 < cap) {
        out[pos++] = '\\';
    }
    for (size_t i = 0; i < rel_len && pos + 1 < cap; ++i) {
        out[pos++] = (rel[i] == '/') ? '\\' : rel[i];
    }
    out[pos] = '\0';
}

static bool write_file_atomic_win(const char *dest, const uint8_t *data, size_t len) {
    if (!mkdir_parent_win(dest)) return false;
    char tmp[4096];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp.%lu", dest, (unsigned long)GetCurrentProcessId());
    if (n < 0 || (size_t)n >= sizeof(tmp)) return false;

    HANDLE h = CreateFileA(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;

    size_t written = 0;
    while (written < len) {
        DWORD chunk = (len - written > 0x1000000U) ? 0x1000000U : (DWORD)(len - written);
        DWORD got = 0;
        if (!WriteFile(h, data + written, chunk, &got, NULL) || got == 0) {
            CloseHandle(h);
            DeleteFileA(tmp);
            return false;
        }
        written += (size_t)got;
    }
    if (!CloseHandle(h)) {
        DeleteFileA(tmp);
        return false;
    }
    if (!MoveFileExA(tmp, dest, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileA(tmp);
        return false;
    }
    return true;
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

static bool eq_path_ci(const char *a, size_t alen, const char *b, size_t blen) {
    while (alen > 0 && (a[alen - 1] == '\\' || a[alen - 1] == '/')) --alen;
    while (blen > 0 && (b[blen - 1] == '\\' || b[blen - 1] == '/')) --blen;
    if (alen != blen) return false;
    for (size_t i = 0; i < alen; ++i) {
        unsigned char ca = (unsigned char)a[i];
        unsigned char cb = (unsigned char)b[i];
        if (ca == '/') ca = '\\';
        if (cb == '/') cb = '\\';
        if (tolower(ca) != tolower(cb)) return false;
    }
    return true;
}

static bool reg_read_user_path(char *buf, size_t cap, bool *exists) {
    *exists = false;
    buf[0] = '\0';
    HKEY key = NULL;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Environment", 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return true;
    }
    DWORD type = 0;
    DWORD sz = (DWORD)(cap - 1);
    LONG rc = RegQueryValueExA(key, "Path", NULL, &type, (LPBYTE)buf, &sz);
    RegCloseKey(key);
    if (rc == ERROR_FILE_NOT_FOUND) {
        buf[0] = '\0';
        return true;
    }
    if (rc != ERROR_SUCCESS) return false;
    buf[sz < cap ? sz : cap - 1] = '\0';
    *exists = true;
    return true;
}

static bool path_list_contains(const char *path_list, const char *dir) {
    size_t dlen = strlen(dir);
    const char *p = path_list;
    while (*p) {
        const char *semi = strchr(p, ';');
        size_t slen = semi ? (size_t)(semi - p) : strlen(p);
        if (slen > 0 && eq_path_ci(p, slen, dir, dlen)) return true;
        if (!semi) break;
        p = semi + 1;
    }
    return false;
}

static bool reg_update_user_path(const char *bin_dir, bool add, bool *changed) {
    *changed = false;
    char cur[32768];
    bool existed = false;
    if (!reg_read_user_path(cur, sizeof(cur), &existed)) return false;

    char next[32768];
    next[0] = '\0';
    size_t npos = 0;
    size_t dlen = strlen(bin_dir);
    bool found = false;

    const char *p = cur;
    while (*p) {
        const char *semi = strchr(p, ';');
        size_t slen = semi ? (size_t)(semi - p) : strlen(p);
        if (slen > 0) {
            bool match = eq_path_ci(p, slen, bin_dir, dlen);
            if (match) {
                found = true;
                if (!add) {
                    *changed = true;
                    if (!semi) break;
                    p = semi + 1;
                    continue;
                }
            }
            if (npos > 0 && npos + 1 < sizeof(next)) next[npos++] = ';';
            if (npos + slen < sizeof(next)) {
                memcpy(next + npos, p, slen);
                npos += slen;
                next[npos] = '\0';
            }
        }
        if (!semi) break;
        p = semi + 1;
    }

    if (add && !found) {
        if (npos > 0 && npos + 1 < sizeof(next)) next[npos++] = ';';
        if (npos + dlen >= sizeof(next)) return false;
        memcpy(next + npos, bin_dir, dlen);
        npos += dlen;
        next[npos] = '\0';
        *changed = true;
    }

    if (!*changed) return true;

    HKEY key = NULL;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, "Environment", 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) != ERROR_SUCCESS) {
        return false;
    }
    LONG rc = RegSetValueExA(key, "Path", 0, REG_EXPAND_SZ, (const BYTE *)next, (DWORD)(npos + 1));
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) return false;

    typedef LRESULT (WINAPI *SendMsgTimeoutFn)(HWND, UINT, WPARAM, LPARAM, UINT, UINT, PDWORD_PTR);
    HMODULE u32 = LoadLibraryA("user32.dll");
    if (u32) {
        SendMsgTimeoutFn fn = (SendMsgTimeoutFn)(void *)GetProcAddress(u32, "SendMessageTimeoutA");
        if (fn) {
            DWORD_PTR res = 0;
            (void)fn(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)"Environment",
                     SMTO_ABORTIFHUNG, 250, &res);
        }
        FreeLibrary(u32);
    }
    return true;
}

static bool find_c_compiler_win(char *out, size_t cap) {
    static const char *const compilers[] = { "cl.exe", "clang.exe", "gcc.exe" };
    for (size_t i = 0; i < sizeof(compilers) / sizeof(compilers[0]); ++i) {
        DWORD n = SearchPathA(NULL, compilers[i], NULL, (DWORD)cap, out, NULL);
        if (n > 0 && n < cap) return true;
    }
    return false;
}

static bool verify_clack_version_win(const char *bin_path, const char *expected_ver,
                                     char *actual, size_t actual_cap) {
    SECURITY_ATTRIBUTES sa;
    memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return false;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    char cmd[4200];
    snprintf(cmd, sizeof(cmd), "\"%s\" --version", bin_path);
    BOOL ok = CreateProcessA(bin_path, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    CloseHandle(wr);
    if (!ok) {
        CloseHandle(rd);
        return false;
    }

    size_t pos = 0;
    while (pos + 1 < actual_cap) {
        DWORD got = 0;
        if (!ReadFile(rd, actual + pos, (DWORD)(actual_cap - 1 - pos), &got, NULL) || got == 0) break;
        pos += (size_t)got;
    }
    CloseHandle(rd);
    actual[pos] = '\0';
    while (pos > 0 && (actual[pos - 1] == '\n' || actual[pos - 1] == '\r')) {
        actual[--pos] = '\0';
    }

    WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (code != 0) return false;
    char expected[64];
    snprintf(expected, sizeof(expected), "clack %s", expected_ver);
    return strcmp(actual, expected) == 0;
}

static void default_prefix_win(char *out, size_t cap) {
    char env[2000];
    DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", env, (DWORD)sizeof(env));
    if (n > 0 && n < sizeof(env)) {
        snprintf(out, cap, "%s\\Clack", env);
        return;
    }
    n = GetEnvironmentVariableA("USERPROFILE", env, (DWORD)sizeof(env));
    if (n > 0 && n < sizeof(env)) {
        snprintf(out, cap, "%s\\AppData\\Local\\Clack", env);
        return;
    }
    snprintf(out, cap, "C:\\Clack");
}

static void print_usage(const char *prog, const ClpkHeader *hdr) {
    printf("Clack %s Native Installer (%s)\n\n"
           "Usage: %s [options]\n\n"
           "Options:\n"
           "  --prefix <dir>   Install under <dir> (default: %%LOCALAPPDATA%%\\Clack)\n"
           "  --uninstall      Remove Clack from the target prefix and HKCU\\Environment Path\n"
           "  --check          Verify embedded payload SHA-256 and environment without installing\n"
           "  --no-path        Do not modify HKCU\\Environment Path\n"
           "  -q, --quiet, /S  Reduce output\n"
           "  -V, --version    Show installer version and target platform\n"
           "  -h, --help       Show this help\n",
           hdr->version, hdr->platform, prog);
}

int main(int argc, char **argv) {
    const uint8_t *payload = clack_payload_begin;
    size_t payload_len = (size_t)(clack_payload_end - clack_payload_begin);
    ClpkHeader hdr;
    if (!clpk_parse_header(payload, payload_len, &hdr)) {
        fprintf(stderr, "Clack-Setup: embedded payload is invalid or corrupted\n");
        return 1;
    }

    char prefix[2048];
    default_prefix_win(prefix, sizeof(prefix));
    bool do_uninstall = false;
    bool do_check = false;
    bool modify_path = true;

    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0 || strcmp(arg, "/?") == 0) {
            print_usage(argv[0], &hdr);
            return 0;
        } else if (strcmp(arg, "-V") == 0 || strcmp(arg, "--version") == 0) {
            printf("Clack-Setup %s (%s)\n", hdr.version, hdr.platform);
            return 0;
        } else if (strcmp(arg, "-q") == 0 || strcmp(arg, "--quiet") == 0 || strcmp(arg, "/S") == 0) {
            g_quiet = true;
        } else if (strcmp(arg, "--uninstall") == 0) {
            do_uninstall = true;
        } else if (strcmp(arg, "--check") == 0) {
            do_check = true;
        } else if (strcmp(arg, "--no-path") == 0) {
            modify_path = false;
        } else if (strcmp(arg, "--prefix") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Clack-Setup: --prefix requires a directory\n");
                return 2;
            }
            snprintf(prefix, sizeof(prefix), "%s", argv[++i]);
        } else if (strncmp(arg, "--prefix=", 9) == 0) {
            snprintf(prefix, sizeof(prefix), "%s", arg + 9);
        } else if (strncmp(arg, "/D=", 3) == 0) {
            snprintf(prefix, sizeof(prefix), "%s", arg + 3);
        } else {
            fprintf(stderr, "Clack-Setup: unknown option: %s\n", arg);
            return 2;
        }
    }

    for (char *c = prefix; *c; ++c) {
        if (*c == '/') *c = '\\';
    }
    size_t plen = strlen(prefix);
    while (plen > 3 && prefix[plen - 1] == '\\') prefix[--plen] = '\0';
    if (plen == 0) {
        fprintf(stderr, "Clack-Setup: prefix cannot be empty\n");
        return 2;
    }

    char bin_dir[4096];
    snprintf(bin_dir, sizeof(bin_dir), "%s\\bin", prefix);

    if (do_uninstall) {
        size_t off = CLPK_HEADER_SIZE;
        unsigned removed = 0;
        for (uint32_t i = 0; i < hdr.file_count; ++i) {
            ClpkEntry e;
            if (!clpk_next_entry(payload, payload_len, &off, &e)) {
                fprintf(stderr, "Clack-Setup: payload manifest corrupt\n");
                return 1;
            }
            char dest[4096];
            build_win_path(dest, sizeof(dest), prefix, e.path, e.path_len);
            if (DeleteFileA(dest)) {
                ++removed;
            } else {
                DWORD err = GetLastError();
                if (err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND) {
                    fprintf(stderr, "Clack-Setup: failed to remove %s (error %lu)\n",
                            dest, (unsigned long)err);
                    return 1;
                }
            }
        }
        char dir[4096];
        snprintf(dir, sizeof(dir), "%s\\share\\clack\\runtime", prefix); (void)RemoveDirectoryA(dir);
        snprintf(dir, sizeof(dir), "%s\\share\\clack", prefix); (void)RemoveDirectoryA(dir);
        snprintf(dir, sizeof(dir), "%s\\share", prefix); (void)RemoveDirectoryA(dir);
        snprintf(dir, sizeof(dir), "%s\\bin", prefix); (void)RemoveDirectoryA(dir);
        (void)RemoveDirectoryA(prefix);

        if (modify_path) {
            bool changed = false;
            if (!reg_update_user_path(bin_dir, false, &changed)) {
                fprintf(stderr, "Clack-Setup: warning: could not update HKCU\\Environment Path\n");
            } else if (changed) {
                info("Removed %s from HKCU\\Environment Path.\n", bin_dir);
            }
        }
        info("Uninstalled Clack %s from %s (%u files removed).\n", hdr.version, prefix, removed);
        return 0;
    }

    if (do_check) {
        size_t off = CLPK_HEADER_SIZE;
        size_t total_bytes = 0;
        for (uint32_t i = 0; i < hdr.file_count; ++i) {
            ClpkEntry e;
            if (!clpk_next_entry(payload, payload_len, &off, &e)) {
                fprintf(stderr, "Clack-Setup: payload entry %u corrupt\n", i);
                return 1;
            }
            uint8_t *raw = NULL;
            if (!extract_entry_bytes(&e, &raw)) {
                fprintf(stderr, "Clack-Setup: SHA-256 verification failed for %.*s\n",
                        (int)e.path_len, e.path);
                return 1;
            }
            free(raw);
            total_bytes += e.raw_size;
        }
        char cur_path[32768];
        bool existed = false;
        (void)reg_read_user_path(cur_path, sizeof(cur_path), &existed);
        bool in_path = path_list_contains(cur_path, bin_dir);
        char cc_path[4096];
        bool has_cc = find_c_compiler_win(cc_path, sizeof(cc_path));
        info("Payload OK: Clack %s (%s), %u files, %zu bytes uncompressed (SHA-256 verified)\n",
             hdr.version, hdr.platform, hdr.file_count, total_bytes);
        info("Target prefix: %s (HKCU Path %s)\n", prefix, in_path ? "includes bin" : "does not include bin");
        info("C11 compiler:  %s\n", has_cc ? cc_path : "not found in PATH");
        return 0;
    }

    info("Installing Clack %s (%s) to %s...\n", hdr.version, hdr.platform, prefix);

    size_t off = CLPK_HEADER_SIZE;
    for (uint32_t i = 0; i < hdr.file_count; ++i) {
        ClpkEntry e;
        if (!clpk_next_entry(payload, payload_len, &off, &e)) {
            fprintf(stderr, "Clack-Setup: payload entry %u corrupt\n", i);
            return 1;
        }
        uint8_t *raw = NULL;
        if (!extract_entry_bytes(&e, &raw)) {
            fprintf(stderr, "Clack-Setup: SHA-256 verification failed for %.*s\n",
                    (int)e.path_len, e.path);
            return 1;
        }
        char dest[4096];
        build_win_path(dest, sizeof(dest), prefix, e.path, e.path_len);
        if (!write_file_atomic_win(dest, raw, e.raw_size)) {
            fprintf(stderr, "Clack-Setup: failed to write %s (error %lu)\n",
                    dest, (unsigned long)GetLastError());
            free(raw);
            return 1;
        }
        free(raw);
    }

    if (modify_path) {
        bool changed = false;
        if (!reg_update_user_path(bin_dir, true, &changed)) {
            fprintf(stderr, "Clack-Setup: warning: failed to update HKCU\\Environment Path\n");
        } else if (changed) {
            info("Added %s to HKCU\\Environment Path.\n", bin_dir);
        } else {
            info("HKCU\\Environment Path already includes %s.\n", bin_dir);
        }
    }

    char clack_bin[4096], ver_out[256];
    snprintf(clack_bin, sizeof(clack_bin), "%s\\bin\\clack.exe", prefix);
    if (!verify_clack_version_win(clack_bin, hdr.version, ver_out, sizeof(ver_out))) {
        fprintf(stderr, "Clack-Setup: installed binary failed verification (%s): got '%s'\n",
                clack_bin, ver_out);
        return 1;
    }
    info("Verified: %s (%s)\n", ver_out, clack_bin);

    char cc_path[4096];
    if (find_c_compiler_win(cc_path, sizeof(cc_path))) {
        info("C compiler: %s\n", cc_path);
    } else {
        info("Note: no C11 compiler (cl.exe, clang.exe, or gcc.exe) found in PATH.\n"
             "      Install Visual Studio Build Tools, LLVM/Clang, or MinGW-w64 to compile Clack programs.\n");
    }
    info("Clack %s installed successfully. Open a new terminal to use 'clack'.\n", hdr.version);
    return 0;
}
