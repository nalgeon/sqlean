// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// Cryptographically secure random numbers from the operating system.

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// After windows.h, which defines the types it uses.
#include <bcrypt.h>
// For MSVC. MinGW and Clang link with -lbcrypt (see the Makefile).
#pragma comment(lib, "bcrypt")
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || \
    defined(__DragonFly__)
#define RAND_ARC4RANDOM
#include <stdlib.h>
#elif defined(__linux__)
#include <sys/random.h>
#else
#include <unistd.h>
#endif

#include "rand/rand.h"

#pragma region Secure

// os_read fills buf with n > 0 cryptographically secure random bytes.
// Returns 0 or an errno value. This is the only platform-specific code.
static int os_read(unsigned char* buf, size_t n) {
#if defined(_WIN32)
    // BCryptGenRandom takes a ULONG size, which is 32 bits even on 64-bit Windows.
    while (n > 0) {
        ULONG chunk = n > ULONG_MAX ? ULONG_MAX : (ULONG)n;
        NTSTATUS status = BCryptGenRandom(NULL, buf, chunk, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        if (!BCRYPT_SUCCESS(status)) {
            return EIO;
        }
        buf += chunk;
        n -= chunk;
    }
    return 0;
#elif defined(RAND_ARC4RANDOM)
    // Never fails.
    arc4random_buf(buf, n);
    return 0;
#elif defined(__linux__)
    // A read of more than 256 bytes can be cut short or interrupted by a signal.
    while (n > 0) {
        ssize_t got = getrandom(buf, n, 0);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            return errno;
        }
        buf += got;
        n -= (size_t)got;
    }
    return 0;
#else
    // getentropy reads at most 256 bytes at a time.
    while (n > 0) {
        size_t chunk = n > 256 ? 256 : n;
        if (getentropy(buf, chunk) != 0) {
            return errno;
        }
        buf += chunk;
        n -= chunk;
    }
    return 0;
#endif
}

// rand_secure_read fills buf with n cryptographically secure random bytes
// from the operating system: BCryptGenRandom on Windows, arc4random_buf on
// macOS and BSDs, getrandom on Linux, getentropy elsewhere. Returns 0, or an
// errno value if the operating system failed (EIO on Windows). Does nothing
// if n is 0, so buf may be NULL then.
int rand_secure_read(void* buf, size_t n) {
    if (n == 0) {
        return 0;
    }
    return os_read(buf, n);
}

// rand_secure_next stores a cryptographically secure random value in *out.
// Returns 0 or an errno value, as rand_secure_read does. Ignores state, so it
// can be used as a RandSource.
int rand_secure_next(void* state, uint64_t* out) {
    (void)state;
    unsigned char buf[sizeof(uint64_t)];
    int err = os_read(buf, sizeof(buf));
    if (err != 0) {
        return err;
    }
    // Any byte order gives a uniformly random value.
    memcpy(out, buf, sizeof(buf));
    return 0;
}

#pragma endregion
