// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// Based on Go's math/rand/v2 package, BSD 3-Clause License
// https://github.com/golang/go

// PCG pseudo-random generator.

#include <stdint.h>

#include "rand/common.h"
#include "rand/rand.h"

#pragma region PCG

// pcg_new returns a generator seeded with seed1 and seed2, as Go's
// rand.NewPCG(seed1, seed2) is: the seeds are the initial state as is.
PCG pcg_new(uint64_t seed1, uint64_t seed2) {
    return (PCG){.hi = seed1, .lo = seed2};
}

// advance moves the 128-bit state of p to state * mul + inc (modulo 2^128),
// the PCG linear congruential step with the multiplier and increment of
// Go and the reference PCG code.
// https://github.com/imneme/pcg-cpp/blob/428802d1a5/include/pcg_random.hpp#L161
static void advance(PCG* p) {
    const uint64_t mul_hi = 2549297995355413924ULL;
    const uint64_t mul_lo = 4865540595714422341ULL;
    const uint64_t inc_hi = 6364136223846793005ULL;
    const uint64_t inc_lo = 1442695040888963407ULL;

    // The low 128 bits of state * mul. The high halves multiplied together
    // only contribute beyond 128 bits. Unsigned arithmetic wraps, as intended.
    uint64_t hi, lo;
    mul64(p->lo, mul_lo, &hi, &lo);
    hi += p->hi * mul_lo + p->lo * mul_hi;

    // + inc, with the carry from the low half.
    uint64_t sum = lo + inc_lo;
    uint64_t carry = sum < lo;
    p->lo = sum;
    p->hi = hi + inc_hi + carry;
}

// pcg_uint64 returns the next value of p, as Go's PCG.Uint64 does: advances
// the state, then mixes it with the DXSM ("double xorshift multiply") output
// function, as NumPy does and PCG's author recommends.
// https://github.com/imneme/pcg-cpp/blob/428802d1a5/include/pcg_random.hpp#L1015
uint64_t pcg_uint64(PCG* p) {
    advance(p);
    const uint64_t cheap_mul = 0xda942042e4dd58b5ULL;
    uint64_t hi = p->hi;
    hi ^= hi >> 32;
    hi *= cheap_mul;
    hi ^= hi >> 48;
    hi *= p->lo | 1;
    return hi;
}

// pcg_next stores the next value of the PCG that state points to in *out.
// Returns 0: it never fails, but has the RandSource signature.
int pcg_next(void* state, uint64_t* out) {
    *out = pcg_uint64(state);
    return 0;
}

// pcg_float64 returns a value from [0, 1) with 53 random bits, as Go's
// Rand.Float64 does: there are exactly 2^53 doubles k / 2^53 in [0, 1),
// and each is equally likely. Takes the low 53 bits of the value, as Go does.
// Both the conversion and the division are exact.
double pcg_float64(PCG* p) {
    uint64_t k = pcg_uint64(p) & (((uint64_t)1 << 53) - 1);
    return (double)k / 9007199254740992.0;  // 2^53
}

#pragma endregion
