// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// mul64 is based on Go's math/bits package, BSD 3-Clause License
// https://github.com/golang/go

// Arithmetic shared by the random number generators.

#ifndef RAND_COMMON_H
#define RAND_COMMON_H

#include <stdint.h>

// uint64_to_int64 interprets u modulo 2^64 as a signed 64-bit value.
// Unlike a direct cast, this is fully defined when u > INT64_MAX.
static inline int64_t uint64_to_int64(uint64_t u) {
    if (u <= INT64_MAX) {
        return (int64_t)u;
    }
    return -1 - (int64_t)(UINT64_MAX - u);
}

// mul64 stores the 128-bit product of x and y in hi and lo, as Go's bits.Mul64
// does. Portable: MSVC has no 128-bit integers.
static inline void mul64(uint64_t x, uint64_t y, uint64_t* hi, uint64_t* lo) {
    const uint64_t mask32 = ((uint64_t)1 << 32) - 1;
    uint64_t x0 = x & mask32;
    uint64_t x1 = x >> 32;
    uint64_t y0 = y & mask32;
    uint64_t y1 = y >> 32;
    uint64_t w0 = x0 * y0;
    uint64_t t = x1 * y0 + (w0 >> 32);
    uint64_t w1 = t & mask32;
    uint64_t w2 = t >> 32;
    w1 += x0 * y1;
    *hi = x1 * y1 + w2 + (w1 >> 32);
    *lo = x * y;
}

// mul_add returns x * y + z, rounding after both the multiplication and the
// addition. Compilers may otherwise fuse them into one instruction with a
// single rounding (GCC and Clang do on arm64), which gives a different
// result. Reading the product from a volatile variable prevents that, so
// a seeded sequence is the same on every platform.
static inline double mul_add(double x, double y, double z) {
    volatile double product = x * y;
    return product + z;
}

#endif /* RAND_COMMON_H */
