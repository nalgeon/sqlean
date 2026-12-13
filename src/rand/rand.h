// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// Based on Go's math/rand/v2 package, BSD 3-Clause License
// https://github.com/golang/go

// Package rand provides random number generators.

#ifndef RAND_RAND_H
#define RAND_RAND_H

#include <stddef.h>
#include <stdint.h>

#pragma region Sources

// RandSource is a source of uniformly distributed random 64-bit values.
// next stores the next value in *out and returns 0, or an errno value if the
// source failed. state is passed to next as is.
typedef struct {
    int (*next)(void* state, uint64_t* out);
    void* state;
} RandSource;

#pragma endregion

#pragma region Secure

// rand_secure_read fills buf with n cryptographically secure random bytes
// from the operating system. Returns 0, or an errno value if the operating
// system failed (EIO on Windows).
int rand_secure_read(void* buf, size_t n);

// rand_secure_next stores a cryptographically secure random value in *out.
// Returns 0 or an errno value, as rand_secure_read does. Ignores state, so it
// can be used as a RandSource.
int rand_secure_next(void* state, uint64_t* out);

#pragma endregion

#pragma region PCG

// PCG is a PCG-DXSM pseudo-random generator with 128 bits of state,
// the same as Go's rand.PCG. It is fast and statistically good, but
// predictable, so it is not for secrets. The zero PCG is pcg_new(0, 0).
typedef struct {
    uint64_t hi;
    uint64_t lo;
} PCG;

// pcg_new returns a generator seeded with seed1 and seed2, as Go's
// rand.NewPCG(seed1, seed2) is.
PCG pcg_new(uint64_t seed1, uint64_t seed2);

// pcg_uint64 returns the next value of p, as Go's PCG.Uint64 does.
uint64_t pcg_uint64(PCG* p);

// pcg_next stores the next value of the PCG that state points to in *out.
// Returns 0: it never fails, but has the RandSource signature.
int pcg_next(void* state, uint64_t* out);

// pcg_float64 returns a value from [0, 1) with 53 random bits, as Go's
// Rand.Float64 does.
double pcg_float64(PCG* p);

#pragma endregion

#pragma region Distributions

// pcg_norm_float64 returns a value from the standard normal distribution
// (mean 0, standard deviation 1), as Go's Rand.NormFloat64 does.
double pcg_norm_float64(PCG* p);

// pcg_exp_float64 returns a value from the exponential distribution with rate
// 1 (mean 1), in [0, +inf], as Go's Rand.ExpFloat64 does.
double pcg_exp_float64(PCG* p);

#pragma endregion

#pragma region Keyed

// rand_siphash returns the SipHash-2-4 of n bytes at data, with the 128-bit
// key k0, k1. data may be NULL if n is 0.
uint64_t rand_siphash(uint64_t k0, uint64_t k1, const void* data, size_t n);

// RandKeyType is the type of a key. The values are part of the keyed values
// and must never change.
typedef enum {
    RAND_KEY_INTEGER = 1,
    RAND_KEY_FLOAT = 2,
    RAND_KEY_TEXT = 3,
    RAND_KEY_BLOB = 4,
} RandKeyType;

// rand_keyed_hash returns the hash of a key of the given type, encoded
// as n bytes at data (data may be NULL if n is 0), with the given seed.
uint64_t rand_keyed_hash(int64_t seed, RandKeyType type, const void* data, size_t n);

// rand_keyed_hash_int returns the hash of an integer key with the given seed.
uint64_t rand_keyed_hash_int(int64_t seed, int64_t key);

// rand_keyed_hash_float returns the hash of a float key with the given seed.
uint64_t rand_keyed_hash_float(int64_t seed, double key);

// rand_keyed_pcg returns the generator that the keyed values are drawn from,
// given the hash of the key.
PCG rand_keyed_pcg(uint64_t hash);

#pragma endregion

#pragma region Ranges

// rand_uint64n stores a value from [0, n) in *out, drawn from src without
// modulo bias. n = 0 means 2^64. Returns 0 or the error from src.
int rand_uint64n(RandSource src, uint64_t n, uint64_t* out);

// rand_int64_range stores a value from [lo, hi], both included, in *out,
// drawn from src without modulo bias. Returns 0, EINVAL if lo > hi,
// or the error from src.
int rand_int64_range(RandSource src, int64_t lo, int64_t hi, int64_t* out);

// rand_float64_scale returns f from [0, 1) scaled to [lo, hi), or lo if
// lo = hi. lo and hi must be finite, with lo <= hi.
double rand_float64_scale(double f, double lo, double hi);

#pragma endregion

#endif /* RAND_RAND_H */
