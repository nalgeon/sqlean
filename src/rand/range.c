// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// Based on Go's math/rand/v2 package, BSD 3-Clause License
// https://github.com/golang/go

// Random values from a range.

#include <errno.h>
#include <math.h>
#include <stdint.h>

#include "rand/common.h"
#include "rand/rand.h"

#pragma region Ranges

// rand_uint64n stores a value from [0, n) in *out, drawn from src without
// modulo bias. n = 0 means 2^64, so the value is the one from src as is
// (Go panics instead). Returns 0 or the error from src.
//
// Uses Daniel Lemire's multiply-and-shift method, as Go's Rand.uint64n does on
// 64-bit platforms (on 32-bit platforms, Go takes a different path for
// n < 2^32, so its results differ there). Usually draws one value from src,
// rarely more: the probability of another draw is less than n / 2^64.
// https://lemire.me/blog/2016/06/30/fast-random-shuffling/
int rand_uint64n(RandSource src, uint64_t n, uint64_t* out) {
    uint64_t x;
    int err = src.next(src.state, &x);
    if (err != 0) {
        return err;
    }
    if (n == 0) {
        *out = x;
        return 0;
    }
    if ((n & (n - 1)) == 0) {
        // n is a power of two, so masking is unbiased.
        *out = x & (n - 1);
        return 0;
    }
    uint64_t hi, lo;
    mul64(x, n, &hi, &lo);
    if (lo < n) {
        // thresh is 2^64 mod n. Negating an unsigned value wraps, which is defined.
        uint64_t thresh = (0 - n) % n;
        while (lo < thresh) {
            err = src.next(src.state, &x);
            if (err != 0) {
                return err;
            }
            mul64(x, n, &hi, &lo);
        }
    }
    *out = hi;
    return 0;
}

// rand_int64_range stores a value from [lo, hi], both included, in *out,
// drawn from src without modulo bias. Any range is allowed, up to the full
// int64 one. Returns 0, EINVAL if lo > hi, or the error from src.
//
// The value is lo + rand_uint64n(hi - lo + 1), so for a range that fits in
// int64 it's the same as Go's r.Int64N(hi-lo+1) + lo.
int rand_int64_range(RandSource src, int64_t lo, int64_t hi, int64_t* out) {
    if (lo > hi) {
        return EINVAL;
    }
    // hi - lo overflows int64 for a range wider than INT64_MAX, so compute
    // the span in unsigned arithmetic, which wraps (converting a negative
    // int64 to uint64 is defined, modulo 2^64). For the full range, span + 1
    // wraps to 0, which rand_uint64n takes as 2^64.
    uint64_t span = (uint64_t)hi - (uint64_t)lo;
    uint64_t r;
    int err = rand_uint64n(src, span + 1, &r);
    if (err != 0) {
        return err;
    }
    *out = uint64_to_int64((uint64_t)lo + r);
    return 0;
}

// rand_float64_scale returns f from [0, 1) scaled to [lo, hi), or lo if
// lo = hi. lo and hi must be finite, with lo <= hi.
//
// The result is lo + (hi - lo) * f, never fused (see mul_add). When hi - lo
// overflows to infinity (lo and hi of opposite signs near the limits), it's
// lo * (1 - f) + hi * f instead, where both terms are finite. Rounding can
// give hi for f close to 1, which is then replaced with the largest value
// below hi. That makes this one value slightly more likely, which is negligible.
double rand_float64_scale(double f, double lo, double hi) {
    if (lo == hi) {
        return lo;
    }
    double span = hi - lo;
    double r = isfinite(span) ? mul_add(span, f, lo) : mul_add(hi, f, lo * (1 - f));
    if (r >= hi) {
        r = nextafter(hi, lo);
    }
    return r;
}

#pragma endregion
