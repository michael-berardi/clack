#define _DEFAULT_SOURCE
#include <stdlib.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#define getentropy(to, n) BCryptGenRandom(NULL, to, (ULONG)(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG)
#else
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <sys/random.h>
#endif
#include "clack_rt.h"

bool clk_enc_random(int64_t n, ClackVec *out) {
    if (n < 0) return false;
    clack_vec_reserve(out, (size_t)n);
    for (int64_t done = 0; done < n;) {
        size_t part = n - done > 256 ? 256 : (size_t)(n - done);
        if (getentropy(out->data + out->len, part)) return false;
        out->len += part;
        done += (int64_t)part;
    }
    return true;
}
