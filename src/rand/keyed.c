// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// SipHash is based on the SipHash Go package by Dmitry Chestnykh, Public Domain
// https://github.com/dchest/siphash

// Keyed random values: derived from a seed and a key, without any state.
//
// The keyed values must stay the same on every platform and in every future
// version, since users store them or rely on them (in samples, test groups,
// indexes and generated columns). Everything in this file is part of the
// values: the hash, the key types and encodings, and how the generator
// is seeded. Don't change any of it.

#include <stdint.h>
#include <string.h>

#include "rand/rand.h"

#pragma region SipHash

// rotl returns x rotated left by b bits, 0 < b < 64.
static inline uint64_t rotl(uint64_t x, int b) {
    return (x << b) | (x >> (64 - b));
}

// SipHash state.
typedef struct {
    uint64_t v0, v1, v2, v3;
} SipState;

// sipround is one SipRound of the SipHash paper.
static inline void sipround(SipState* s) {
    s->v0 += s->v1;
    s->v1 = rotl(s->v1, 13);
    s->v1 ^= s->v0;
    s->v0 = rotl(s->v0, 32);

    s->v2 += s->v3;
    s->v3 = rotl(s->v3, 16);
    s->v3 ^= s->v2;

    s->v0 += s->v3;
    s->v3 = rotl(s->v3, 21);
    s->v3 ^= s->v0;

    s->v2 += s->v1;
    s->v1 = rotl(s->v1, 17);
    s->v1 ^= s->v2;
    s->v2 = rotl(s->v2, 32);
}

// compress mixes the message word m into s, with two rounds (the "2" of 2-4).
static inline void compress(SipState* s, uint64_t m) {
    s->v3 ^= m;
    sipround(s);
    sipround(s);
    s->v0 ^= m;
}

// rand_siphash returns the SipHash-2-4 of n bytes at data, with the 128-bit
// key k0, k1, as Go's siphash.Hash does. data may be NULL if n is 0.
// See "SipHash: a fast short-input PRF" (Aumasson & Bernstein, 2012).
uint64_t rand_siphash(uint64_t k0, uint64_t k1, const void* data, size_t n) {
    const unsigned char* p = data;
    SipState s = {
        k0 ^ 0x736f6d6570736575ULL,
        k1 ^ 0x646f72616e646f6dULL,
        k0 ^ 0x6c7967656e657261ULL,
        k1 ^ 0x7465646279746573ULL,
    };

    // The full 8-byte words, little-endian.
    size_t i = 0;
    for (; n - i >= 8; i += 8) {
        uint64_t m = 0;
        for (int j = 0; j < 8; j++) {
            m |= (uint64_t)p[i + j] << (8 * j);
        }
        compress(&s, m);
    }

    // The last word: the remaining bytes, with the length (modulo 256)
    // in the top byte.
    uint64_t t = (uint64_t)n << 56;
    for (size_t j = 0; i + j < n; j++) {
        t |= (uint64_t)p[i + j] << (8 * j);
    }
    compress(&s, t);

    // Finalization, with four rounds (the "4" of 2-4).
    s.v2 ^= 0xff;
    for (int r = 0; r < 4; r++) {
        sipround(&s);
    }
    return s.v0 ^ s.v1 ^ s.v2 ^ s.v3;
}

#pragma endregion

#pragma region Keyed

// rand_keyed_hash returns the hash of a key of the given type, encoded
// as n bytes at data (data may be NULL if n is 0), with the given seed.
//
// It's the SipHash of the encoded key, with the seed and the type as the
// SipHash key. So different seeds and types are independent hash functions,
// and keys of different types that look alike (42 and '42') don't collide.
uint64_t rand_keyed_hash(int64_t seed, RandKeyType type, const void* data, size_t n) {
    return rand_siphash((uint64_t)seed, (uint64_t)type, data, n);
}

// put_uint64_le stores x in b, little-endian.
static void put_uint64_le(unsigned char b[8], uint64_t x) {
    for (int i = 0; i < 8; i++) {
        b[i] = (unsigned char)(x >> (8 * i));
    }
}

// rand_keyed_hash_int returns the hash of an integer key with the given seed.
// The key is encoded as 8 bytes, little-endian.
uint64_t rand_keyed_hash_int(int64_t seed, int64_t key) {
    unsigned char b[8];
    put_uint64_le(b, (uint64_t)key);
    return rand_keyed_hash(seed, RAND_KEY_INTEGER, b, sizeof(b));
}

// rand_keyed_hash_float returns the hash of a float key with the given seed.
// The key is encoded as its IEEE 754 bits, 8 bytes, little-endian. -0.0 is
// encoded as 0.0, since they are equal. SQLite has no NaN values (it turns
// them into NULL), so they don't need a canonical encoding.
uint64_t rand_keyed_hash_float(int64_t seed, double key) {
    if (key == 0) {
        key = 0;
    }
    uint64_t bits;
    memcpy(&bits, &key, sizeof(bits));
    unsigned char b[8];
    put_uint64_le(b, bits);
    return rand_keyed_hash(seed, RAND_KEY_FLOAT, b, sizeof(b));
}

// rand_keyed_pcg returns the generator that the keyed values are drawn from,
// given the hash of the key: a PCG seeded with the hash and 0. Its first value
// is a bijection of the hash, so distinct hashes give distinct values.
PCG rand_keyed_pcg(uint64_t hash) {
    return pcg_new(hash, 0);
}

#pragma endregion
