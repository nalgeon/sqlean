// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// PCG and distribution tests.

// The golden values come from Go's math/rand/v2 (rand.NewPCG and rand.New).

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "rand/rand.h"

#define LEN(a) (sizeof(a) / sizeof((a)[0]))

// near reports whether got is within a relative tolerance of want.
static int near(double got, double want, double tol) {
    return fabs(got - want) <= tol * fabs(want);
}

#pragma region PCG

// test_pcg_uint64 checks the values against Go's pcg_test.go.
static void test_pcg_uint64(void) {
    printf("test_pcg_uint64...");
    static const uint64_t want[] = {
        0xc4f5a58656eef510, 0x9dcec3ad077dec6c, 0xc8d04605312f8088, 0xcbedc0dcb63ac19a,
        0x3bf98798cae97950, 0xa8c6d7f8d485abc,  0x7ffa3780429cd279, 0x730ad2626b1c2f8e,
        0x21ff2330f4a0ad99, 0x2f0901a1947094b0, 0xa9735a3cfbe36cef, 0x71ddb0a01a12c84a,
        0xf0e53e77a78453bb, 0x1f173e9663be1e9d, 0x657651da3ac4115e, 0xc8987376b65a157b,
        0xbb17008f5fca28e7, 0x8232bd645f29ed22, 0x12be8f07ad14c539, 0x54908a48e8e4736e,
    };
    PCG p = pcg_new(1, 2);
    for (size_t i = 0; i < LEN(want); i++) {
        uint64_t got = pcg_uint64(&p);
        if (got != want[i]) {
            printf("#%zu: got %llx, want %llx\n", i, (unsigned long long)got,
                   (unsigned long long)want[i]);
        }
        assert(got == want[i]);
    }
    printf("OK\n");
}

// test_pcg_seed checks seeds with the high bit set, as rand_seed passes
// negative integers.
static void test_pcg_seed(void) {
    printf("test_pcg_seed...");
    PCG p = pcg_new(UINT64_MAX, (uint64_t)1 << 63);
    assert(pcg_uint64(&p) == 4198039676004563429ULL);
    printf("OK\n");
}

// test_pcg_next checks that the RandSource adapter draws from the generator.
static void test_pcg_next(void) {
    printf("test_pcg_next...");
    PCG p = pcg_new(1, 2);
    RandSource src = {pcg_next, &p};
    uint64_t got = 0;
    assert(src.next(src.state, &got) == 0);
    assert(got == 0xc4f5a58656eef510);
    assert(src.next(src.state, &got) == 0);
    assert(got == 0x9dcec3ad077dec6c);
    printf("OK\n");
}

// test_pcg_float64 checks the values against Go's Rand.Float64.
// The values are exact, so they are compared exactly.
static void test_pcg_float64(void) {
    printf("test_pcg_float64...");
    static const double want[] = {
        0x1.036e5b70f533ep-02,  // 0.25335066677989804
        0x1.16d2d76b09fe4p-01,  // 0.54457734281185965
        0x1.0942a25c0cb1cp-03,  // 0.12952162593281791
        0x1.10405d16ac2e2p-02,  // 0.26587052775270881
        0x1.81b23465d7381p-01,  // 0.75331271880314443
    };
    PCG p = pcg_new(42, 0);
    for (size_t i = 0; i < LEN(want); i++) {
        double got = pcg_float64(&p);
        if (got != want[i]) {
            printf("#%zu: got %a, want %a\n", i, got, want[i]);
        }
        assert(got == want[i]);
    }
    printf("OK\n");
}

// test_pcg_float64_range checks the range and the mean.
static void test_pcg_float64_range(void) {
    printf("test_pcg_float64_range...");
    const int n = 1000000;
    PCG p = pcg_new(7, 0);
    double sum = 0;
    for (int i = 0; i < n; i++) {
        double f = pcg_float64(&p);
        assert(f >= 0 && f < 1);
        sum += f;
    }
    // The standard deviation of the mean is about 0.0003.
    assert(fabs(sum / n - 0.5) < 0.002);
    printf("OK\n");
}

#pragma endregion

#pragma region Distributions

// DistTest is a sequence from a distribution, then a summary of the next
// n values: their sum, the sum of their squares, and the generator's state.
typedef struct {
    const char* name;
    double (*fn)(PCG* p);
    double first[10];
    double sum;
    double sumsq;
    uint64_t hi;
    uint64_t lo;
} DistTest;

static const DistTest dist_tests[] = {
    {"norm",
     pcg_norm_float64,
     {-0.70062939194968421, 1.1840344308841066, -0.6305519418768617, -0.066029793287316271,
      0.62475905654435593, 1.0318464816185249, 0.59926912925891251, -1.3121299662539436,
      -0.18482999733560512, -0.7597944887213357},
     742.67813324229712,
     999951.61209824705,
     0x8f34c0b2423bc617,
     0xf6e5c54539a5c428},
    {"exp",
     pcg_exp_float64,
     {1.2869017226784369, 0.34497589003148632, 0.15597524579307689, 0.27564357738522866,
      1.7700066354014732, 0.1249533887300331, 0.6521829897307474, 1.3267539344837687,
      1.3228540304684908, 0.60212027578164629},
     999286.55487403506,
     1997301.7307127554,
     0x10c50e50a8a2c695,
     0x93162b1338b69457},
};

// test_dist checks the distributions against Go's Rand.NormFloat64 and
// Rand.ExpFloat64. The values can differ from Go's by rounding in exp and
// log (see ziggurat.c), so they are compared with a tolerance. The state
// after a million values checks that the number of draws is the same.
static void test_dist(void) {
    printf("test_dist...");
    const int n = 1000000;
    for (size_t t = 0; t < LEN(dist_tests); t++) {
        const DistTest* test = &dist_tests[t];
        PCG p = pcg_new(42, 0);
        for (size_t i = 0; i < LEN(test->first); i++) {
            double got = test->fn(&p);
            if (!near(got, test->first[i], 1e-15)) {
                printf("%s #%zu: got %.17g, want %.17g\n", test->name, i, got, test->first[i]);
            }
            assert(near(got, test->first[i], 1e-15));
        }
        double sum = 0, sumsq = 0;
        for (int i = 0; i < n; i++) {
            double x = test->fn(&p);
            sum += x;
            sumsq += x * x;
        }
        if (!near(sum, test->sum, 1e-9) || !near(sumsq, test->sumsq, 1e-9)) {
            printf("%s: sum %.17g, sumsq %.17g\n", test->name, sum, sumsq);
        }
        assert(near(sum, test->sum, 1e-9));
        assert(near(sumsq, test->sumsq, 1e-9));
        assert(p.hi == test->hi && p.lo == test->lo);
    }
    printf("OK\n");
}

// test_dist_moments checks the mean and the variance with another seed.
static void test_dist_moments(void) {
    printf("test_dist_moments...");
    const int n = 1000000;
    PCG p = pcg_new(7, 0);
    double sum = 0, sumsq = 0;
    for (int i = 0; i < n; i++) {
        double x = pcg_norm_float64(&p);
        sum += x;
        sumsq += x * x;
    }
    // Mean 0 and variance 1, with standard deviations of 0.001 and 0.0014.
    assert(fabs(sum / n) < 0.01);
    assert(fabs(sumsq / n - 1) < 0.01);

    sum = 0, sumsq = 0;
    for (int i = 0; i < n; i++) {
        double x = pcg_exp_float64(&p);
        assert(x >= 0);
        sum += x;
        sumsq += x * x;
    }
    // Mean 1 and variance 1, with standard deviations of 0.001 and 0.003.
    double mean = sum / n;
    assert(fabs(mean - 1) < 0.01);
    assert(fabs(sumsq / n - mean * mean - 1) < 0.02);
    printf("OK\n");
}

#pragma endregion

int main(void) {
    test_pcg_uint64();
    test_pcg_seed();
    test_pcg_next();
    test_pcg_float64();
    test_pcg_float64_range();
    test_dist();
    test_dist_moments();
}
