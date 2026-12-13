// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// Keyed tests.

// The golden values come from the SipHash Go package (github.com/dchest/siphash)
// and Go's math/rand/v2. They must never change: see keyed.c.

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rand/common.h"
#include "rand/rand.h"

#define LEN(a) (sizeof(a) / sizeof((a)[0]))

#pragma region SipHash

// test_siphash_vectors checks the reference vectors of the SipHash paper:
// the key is 00..0f, the message for vector i is 00..(i-1).
static void test_siphash_vectors(void) {
    printf("test_siphash_vectors...");
    static const uint64_t want[64] = {
        0x726fdb47dd0e0e31, 0x74f839c593dc67fd, 0x0d6c8009d9a94f5a, 0x85676696d7fb7e2d,
        0xcf2794e0277187b7, 0x18765564cd99a68d, 0xcbc9466e58fee3ce, 0xab0200f58b01d137,
        0x93f5f5799a932462, 0x9e0082df0ba9e4b0, 0x7a5dbbc594ddb9f3, 0xf4b32f46226bada7,
        0x751e8fbc860ee5fb, 0x14ea5627c0843d90, 0xf723ca908e7af2ee, 0xa129ca6149be45e5,
        0x3f2acc7f57c29bdb, 0x699ae9f52cbe4794, 0x4bc1b3f0968dd39c, 0xbb6dc91da77961bd,
        0xbed65cf21aa2ee98, 0xd0f2cbb02e3b67c7, 0x93536795e3a33e88, 0xa80c038ccd5ccec8,
        0xb8ad50c6f649af94, 0xbce192de8a85b8ea, 0x17d835b85bbb15f3, 0x2f2e6163076bcfad,
        0xde4daaaca71dc9a5, 0xa6a2506687956571, 0xad87a3535c49ef28, 0x32d892fad841c342,
        0x7127512f72f27cce, 0xa7f32346f95978e3, 0x12e0b01abb051238, 0x15e034d40fa197ae,
        0x314dffbe0815a3b4, 0x027990f029623981, 0xcadcd4e59ef40c4d, 0x9abfd8766a33735c,
        0x0e3ea96b5304a7d0, 0xad0c42d6fc585992, 0x187306c89bc215a9, 0xd4a60abcf3792b95,
        0xf935451de4f21df2, 0xa9538f0419755787, 0xdb9acddff56ca510, 0xd06c98cd5c0975eb,
        0xe612a3cb9ecba951, 0xc766e62cfcadaf96, 0xee64435a9752fe72, 0xa192d576b245165a,
        0x0a8787bf8ecb74b2, 0x81b3e73d20b49b6f, 0x7fa8220ba3b2ecea, 0x245731c13ca42499,
        0xb78dbfaf3a8d83bd, 0xea1ad565322a1a0b, 0x60e61c23a3795013, 0x6606d7e446282b93,
        0x6ca4ecb15c5f91e1, 0x9f626da15c9625f3, 0xe51b38608ef25f57, 0x958a324ceb064572,
    };
    const uint64_t k0 = 0x0706050403020100;
    const uint64_t k1 = 0x0f0e0d0c0b0a0908;
    unsigned char msg[64];
    for (size_t i = 0; i < LEN(want); i++) {
        msg[i] = (unsigned char)i;
        uint64_t got = rand_siphash(k0, k1, msg, i);
        if (got != want[i]) {
            printf("#%zu: got %016llx, want %016llx\n", i, (unsigned long long)got,
                   (unsigned long long)want[i]);
        }
        assert(got == want[i]);
    }
    // An empty message may be NULL.
    assert(rand_siphash(k0, k1, NULL, 0) == want[0]);
    printf("OK\n");
}

// test_siphash_many checks many keys and messages of every length from 0 to 299,
// drawn from PCG(1, 2), folded into one value.
static void test_siphash_many(void) {
    printf("test_siphash_many...");
    PCG p = pcg_new(1, 2);
    unsigned char buf[300];
    uint64_t acc = 0;
    for (int i = 0; i < 3000; i++) {
        uint64_t k0 = pcg_uint64(&p);
        uint64_t k1 = pcg_uint64(&p);
        size_t n = (size_t)(i % 300);
        for (size_t j = 0; j < n; j++) {
            buf[j] = (unsigned char)pcg_uint64(&p);
        }
        acc = acc * 31 + rand_siphash(k0, k1, buf, n);
    }
    assert(acc == 0xd5d8599852b9bd42);
    printf("OK\n");
}

#pragma endregion

#pragma region Keyed

// keyed_int returns the full-range integer for a hash, as rand_keyed_int does.
static int64_t keyed_int(uint64_t hash) {
    PCG p = rand_keyed_pcg(hash);
    return uint64_to_int64(pcg_uint64(&p));
}

// keyed_int_range returns an integer from [lo, hi] for a hash, as rand_keyed_int does.
static int64_t keyed_int_range(uint64_t hash, int64_t lo, int64_t hi) {
    PCG p = rand_keyed_pcg(hash);
    RandSource src = {pcg_next, &p};
    int64_t n;
    int err = rand_int64_range(src, lo, hi, &n);
    assert(err == 0);
    return n;
}

// keyed_float returns a float from [lo, hi) for a hash, as rand_keyed_float does.
static double keyed_float(uint64_t hash, double lo, double hi) {
    PCG p = rand_keyed_pcg(hash);
    return rand_float64_scale(pcg_float64(&p), lo, hi);
}

// test_keyed_int checks integer and float keys, including their encoding.
static void test_keyed_int(void) {
    printf("test_keyed_int...");
    assert(keyed_int(rand_keyed_hash_int(42, 42)) == -5435919907919555664LL);
    assert(keyed_int(rand_keyed_hash_int(0, 0)) == -9212122465100656841LL);
    assert(keyed_int(rand_keyed_hash_int(-1, INT64_MIN)) == 1459437082169027247LL);
    assert(keyed_int(rand_keyed_hash_int(INT64_MIN, INT64_MAX)) == 1534626738053231939LL);
    assert(keyed_int_range(rand_keyed_hash_int(2026, 1), 1, 4) == 4);
    assert(keyed_int_range(rand_keyed_hash_int(7, 100), -10, 10) == 3);
    assert(keyed_int_range(rand_keyed_hash_int(7, 100), INT64_MIN, INT64_MAX) ==
           2946987189506695974LL);
    printf("OK\n");
}

// test_keyed_float_key checks float keys, including -0.0.
static void test_keyed_float_key(void) {
    printf("test_keyed_float_key...");
    assert(keyed_int(rand_keyed_hash_float(42, 42.0)) == -4059332202829530705LL);
    assert(keyed_int(rand_keyed_hash_float(42, 0.0)) == -7528268590655246410LL);
    assert(keyed_int(rand_keyed_hash_float(42, -0.0)) == -7528268590655246410LL);
    assert(keyed_int(rand_keyed_hash_float(42, 1.5)) == 9164788196161662914LL);
    assert(keyed_int(rand_keyed_hash_float(42, 1e308)) == -5175610354719607660LL);
    printf("OK\n");
}

// test_keyed_bytes checks text and blob keys.
static void test_keyed_bytes(void) {
    printf("test_keyed_bytes...");
    const char* alice = "alice";
    uint64_t h = rand_keyed_hash(42, RAND_KEY_TEXT, alice, strlen(alice));
    assert(keyed_int(h) == 6298787924611072324LL);
    assert(keyed_int_range(h, 1, 6) == 3);

    const char* bob = "bob";
    assert(keyed_int_range(rand_keyed_hash(42, RAND_KEY_TEXT, bob, strlen(bob)), 1, 6) == 6);

    // The same bytes as text and as a blob are different keys.
    assert(keyed_int(rand_keyed_hash(42, RAND_KEY_TEXT, "42", 2)) == -1032543663616031813LL);
    assert(keyed_int(rand_keyed_hash(42, RAND_KEY_BLOB, "42", 2)) == 5128198622905873138LL);

    // Empty keys, which may be NULL.
    assert(keyed_int(rand_keyed_hash(42, RAND_KEY_TEXT, "", 0)) == -2680592827559421948LL);
    assert(keyed_int(rand_keyed_hash(42, RAND_KEY_BLOB, NULL, 0)) == -8582679004155679425LL);

    // UTF-8 text.
    const char* privet = "\xd0\xbf\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82";
    assert(keyed_int(rand_keyed_hash(42, RAND_KEY_TEXT, privet, strlen(privet))) ==
           6308779580875092306LL);
    printf("OK\n");
}

// test_keyed_float checks float values from [0, 1) and from a range.
static void test_keyed_float(void) {
    printf("test_keyed_float...");
    uint64_t h = rand_keyed_hash_int(42, 1);
    assert(keyed_float(h, 0, 1) == 0.65628271463109344);
    assert(keyed_float(h, 10, 20) == 16.562827146310934);
    h = rand_keyed_hash(42, RAND_KEY_TEXT, "alice", 5);
    assert(keyed_float(h, 0, 1) == 0.30593811341172072);
    assert(keyed_float(h, -1, 1) == -0.38812377317655855);
    printf("OK\n");
}

// test_keyed_sample checks a 10% sample and four test groups of 10000 ids.
static void test_keyed_sample(void) {
    printf("test_keyed_sample...");
    int count = 0;
    int64_t sum = 0;
    int groups[4] = {0};
    for (int64_t id = 1; id <= 10000; id++) {
        if (keyed_float(rand_keyed_hash_int(42, id), 0, 1) < 0.1) {
            count++;
            sum += id;
        }
        groups[keyed_int_range(rand_keyed_hash_int(2026, id), 1, 4) - 1]++;
    }
    assert(count == 1004 && sum == 4913159);
    assert(groups[0] == 2545 && groups[1] == 2527 && groups[2] == 2395 && groups[3] == 2533);
    printf("OK\n");
}

#pragma endregion

int main(void) {
    test_siphash_vectors();
    test_siphash_many();
    test_keyed_int();
    test_keyed_float_key();
    test_keyed_bytes();
    test_keyed_float();
    test_keyed_sample();
}
