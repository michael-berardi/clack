/* Generic passwords through the SecKeychain calls of the Security framework. Apple marks them deprecated, but they are what
 * the file keychains (the login keychain) are read with, and what made the items that existing programs have. */
#define __STDC_WANT_LIB_EXT1__ 1
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <Security/Security.h>

/* The layouts of a Clack &str / String and Vec. */
typedef struct { char *data; size_t len, cap; } Text;
typedef struct { uint8_t *data; size_t len, cap, elem_size; } Vec;

/* The login keychain, or the keychain file at `file`. */
static OSStatus open_store(bool own_file, Text file, SecKeychainRef *store) {
    if (!own_file) return SecKeychainCopyDomainDefault(kSecPreferencesDomainUser, store);
    if (!file.len || memchr(file.data, 0, file.len)) return errSecParam;
    char *path = strndup(file.data, file.len);
    if (!path) abort();
    OSStatus status = SecKeychainOpen(path, store);
    free(path);
    if (status != errSecSuccess) return status;
    /* Opening succeeds for a file that is not there, and a search in it then says "no such item". */
    SecKeychainStatus state = 0;
    status = SecKeychainGetStatus(*store, &state);
    if (status != errSecSuccess) CFRelease(*store);
    return status;
}

/* An empty service or account would match any item. */
static bool named(Text service, Text account) {
    return service.len && account.len && service.len <= UINT32_MAX && account.len <= UINT32_MAX;
}

static OSStatus find(SecKeychainRef store, Text service, Text account, UInt32 *n, void **data, SecKeychainItemRef *item) {
    return SecKeychainFindGenericPassword(store, (UInt32)service.len, service.data, (UInt32)account.len, account.data, n, data, item);
}

int32_t clk_keychain_get(bool own_file, Text file, Text service, Text account, Vec *out) {
    if (!named(service, account)) return errSecParam;
    SecKeychainRef store = NULL;
    OSStatus status = open_store(own_file, file, &store);
    if (status != errSecSuccess) return status;
    UInt32 n = 0;
    void *data = NULL;
    status = find(store, service, account, &n, &data, NULL);
    if (status == errSecSuccess) {
        uint8_t *copy = malloc(n ? n : 1);
        if (!copy) abort();
        if (n) memcpy(copy, data, n);
        free(out->data);
        out->data = copy;
        out->len = out->cap = n;
        out->elem_size = 1;
        if (n) memset_s(data, n, 0, n);
        SecKeychainItemFreeContent(NULL, data);
    }
    CFRelease(store);
    return status;
}

int32_t clk_keychain_set(bool own_file, Text file, Text service, Text account, Vec *secret) {
    if (!named(service, account) || secret->len > UINT32_MAX) return errSecParam;
    SecKeychainRef store = NULL;
    OSStatus status = open_store(own_file, file, &store);
    if (status != errSecSuccess) return status;
    SecKeychainItemRef item = NULL;
    const void *data = secret->len ? (const void *)secret->data : "";
    status = find(store, service, account, NULL, NULL, &item);
    if (status == errSecSuccess) {
        status = SecKeychainItemModifyAttributesAndData(item, NULL, (UInt32)secret->len, data);
        CFRelease(item);
    } else if (status == errSecItemNotFound) {
        status = SecKeychainAddGenericPassword(store, (UInt32)service.len, service.data, (UInt32)account.len, account.data,
                                               (UInt32)secret->len, data, NULL);
    }
    CFRelease(store);
    return status;
}

int32_t clk_keychain_delete(bool own_file, Text file, Text service, Text account) {
    if (!named(service, account)) return errSecParam;
    SecKeychainRef store = NULL;
    OSStatus status = open_store(own_file, file, &store);
    if (status != errSecSuccess) return status;
    SecKeychainItemRef item = NULL;
    status = find(store, service, account, NULL, NULL, &item);
    if (status == errSecSuccess) {
        status = SecKeychainItemDelete(item);
        CFRelease(item);
    }
    CFRelease(store);
    return status;
}

/* Copies `bytes` into the empty String `out` if they are UTF-8. */
bool clk_keychain_text(Vec *bytes, Text *out) {
    CFStringRef s = CFStringCreateWithBytes(NULL, bytes->len ? bytes->data : (const uint8_t *)"", (CFIndex)bytes->len,
                                            kCFStringEncodingUTF8, false);
    if (!s) return false;
    CFRelease(s);
    if (bytes->len) {
        char *copy = malloc(bytes->len + 1);
        if (!copy) abort();
        memcpy(copy, bytes->data, bytes->len);
        copy[bytes->len] = 0;
        if (out->cap) free(out->data);
        out->data = copy;
        out->len = out->cap = bytes->len;
    }
    return true;
}

/* The system's words for a status. */
void clk_keychain_message(int32_t status, Text *out) {
    CFStringRef s = SecCopyErrorMessageString(status, NULL);
    char buffer[512];
    if (s && CFStringGetCString(s, buffer, sizeof buffer, kCFStringEncodingUTF8) && buffer[0]) {
        size_t n = strlen(buffer);
        char *copy = strdup(buffer);
        if (!copy) abort();
        if (out->cap) free(out->data);
        out->data = copy;
        out->len = out->cap = n;
    }
    if (s) CFRelease(s);
}
