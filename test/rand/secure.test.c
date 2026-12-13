// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// Secure random number tests.

// The output is random, so these tests check its properties: every byte of
// the buffer is written, nothing beyond it is (the sanitizers catch that,
// since the buffers have the exact size), and the bytes look uniform.

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rand/rand.h"

#define LEN(a) (sizeof(a) / sizeof((a)[0]))

#pragma region Secure

// test_read checks reads of different sizes, including the ones where the
// operating system reads in chunks (256 bytes for getentropy and getrandom).
static void test_read(void) {
    printf("test_read...");

    // Nothing to read: buf is not touched, so it may be NULL.
    assert(rand_secure_read(NULL, 0) == 0);

    static const size_t sizes[] = {1, 7, 8, 255, 256, 257, 1000, 4096, 100000};
    for (size_t i = 0; i < LEN(sizes); i++) {
        size_t n = sizes[i];
        unsigned char* buf = malloc(n);
        assert(buf != NULL);
        // Fill with a value, then check that the read changed the bytes.
        // Each byte stays 0xAA with probability 1/256, so allow a few.
        memset(buf, 0xAA, n);
        int err = rand_secure_read(buf, n);
        assert(err == 0);
        size_t same = 0;
        for (size_t j = 0; j < n; j++) {
            same += buf[j] == 0xAA;
        }
        assert(n < 8 || same < n / 32 + 4);
        // The last chunk is written too.
        if (n >= 512) {
            size_t tail = 0;
            for (size_t j = n - 64; j < n; j++) {
                tail += buf[j] == 0xAA;
            }
            assert(tail < 8);
        }
        free(buf);
    }
    printf("OK\n");
}

// test_read_differs checks that two reads give different bytes.
static void test_read_differs(void) {
    printf("test_read_differs...");
    unsigned char a[32], b[32];
    assert(rand_secure_read(a, sizeof(a)) == 0);
    assert(rand_secure_read(b, sizeof(b)) == 0);
    assert(memcmp(a, b, sizeof(a)) != 0);
    printf("OK\n");
}

// test_read_uniform checks that every byte value comes up about equally
// often, with Pearson's chi-squared test.
static void test_read_uniform(void) {
    printf("test_read_uniform...");
    enum { N = 1 << 20 };
    unsigned char* buf = malloc(N);
    assert(buf != NULL);
    assert(rand_secure_read(buf, N) == 0);
    long counts[256] = {0};
    for (size_t i = 0; i < N; i++) {
        counts[buf[i]]++;
    }
    free(buf);
    double expected = N / 256.0;
    double chi2 = 0;
    for (int i = 0; i < 256; i++) {
        double d = counts[i] - expected;
        chi2 += d * d / expected;
    }
    // With 255 degrees of freedom, the statistic has a mean of 255 and a
    // standard deviation of about 22.6, so 400 is more than 6 of them away.
    if (chi2 >= 400) {
        printf("\nchi2 = %f\n", chi2);
    }
    assert(chi2 < 400);
    printf("OK\n");
}

// test_next checks that values are distinct and about half of their bits are set.
static void test_next(void) {
    printf("test_next...");
    enum { N = 1000 };
    static uint64_t vals[N];
    long ones = 0;
    for (int i = 0; i < N; i++) {
        assert(rand_secure_next(NULL, &vals[i]) == 0);
        for (uint64_t v = vals[i]; v != 0; v >>= 1) {
            ones += v & 1;
        }
    }
    // 64000 bits: about 32000 set, with a standard deviation of about 126.
    assert(ones > 31000 && ones < 33000);
    // A repeat among 1000 random 64-bit values has a probability of about 2^-45.
    for (int i = 0; i < N; i++) {
        for (int j = i + 1; j < N; j++) {
            assert(vals[i] != vals[j]);
        }
    }
    printf("OK\n");
}

#pragma endregion

int main(void) {
    test_read();
    test_read_differs();
    test_read_uniform();
    test_next();
}
