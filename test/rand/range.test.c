// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// Range tests.

// The golden integer values come from Go's math/rand/v2 (Rand.Uint64N and Rand.Int64N)
// with a Source that returns the same values as the scripted source below.

#include <assert.h>
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "rand/rand.h"

#define LEN(a) (sizeof(a) / sizeof((a)[0]))
#define MAX_VALS 3

// filler is returned once the scripted values run out.
static const uint64_t filler = 0x0123456789abcdefULL;

// Script is the state of a source that returns the given values in order,
// then filler. It fails with fail_err on draw number fail_at (from 1),
// if fail_at is not 0.
typedef struct {
    const uint64_t* vals;
    size_t nvals;
    size_t draws;
    size_t fail_at;
    int fail_err;
} Script;

static int script_next(void* state, uint64_t* out) {
    Script* s = state;
    s->draws++;
    if (s->draws == s->fail_at) {
        return s->fail_err;
    }
    *out = s->draws <= s->nvals ? s->vals[s->draws - 1] : filler;
    return 0;
}

#pragma region Ranges

typedef struct {
    uint64_t n;
    uint64_t vals[MAX_VALS];
    size_t nvals;
    uint64_t want;
    size_t draws;
} Uint64nTest;

static const Uint64nTest uint64n_tests[] = {
    {6, {0, 1}, 2, 0, 2},                         // 0 is rejected for n that is not a power of 2
    {6, {UINT64_MAX}, 1, 5, 1},                   // the largest value gives n - 1
    {6, {0x8000000000000000}, 1, 0, 2},           // rejected, then filler
    {6, {0x123456789abcdef0}, 1, 0, 1},           // accepted in the first draw
    {8, {UINT64_MAX}, 1, 7, 1},                   // power of 2: masks the low bits
    {8, {0x123456789abcdef5}, 1, 5, 1},           // power of 2: masks the low bits
    {1, {UINT64_MAX}, 1, 0, 1},                   // the only value, still one draw
    {1ULL << 63, {UINT64_MAX}, 1, INT64_MAX, 1},  // the largest power of 2
    {UINT64_MAX, {UINT64_MAX}, 1, UINT64_MAX - 1, 1},      // the largest n
    {UINT64_MAX, {UINT64_MAX - 1}, 1, UINT64_MAX - 2, 1},  // the largest n
    {3ULL << 62, {0, 4, 1}, 3, 0, 3},                      // rejected twice
    {3ULL << 62, {0x8000000000000000, 7}, 2, 5, 2},        // rejected once
    {10, {1}, 1, 0, 1},                                    // low product >= n: no threshold
    {10, {0x1999999999999999}, 1, 0, 1},                   // low product near 2^64
    {0, {0}, 1, 0, 1},                                     // n = 0 means 2^64: the value as is
    {0, {UINT64_MAX}, 1, UINT64_MAX, 1},                   // n = 0 means 2^64: the value as is
    {0, {0x123456789abcdef0}, 1, 0x123456789abcdef0, 1},   // n = 0 means 2^64: the value as is
};

static void test_uint64n(void) {
    printf("test_uint64n...");
    for (size_t i = 0; i < LEN(uint64n_tests); i++) {
        const Uint64nTest* t = &uint64n_tests[i];
        Script s = {t->vals, t->nvals, 0, 0, 0};
        RandSource src = {script_next, &s};
        uint64_t got;
        int err = rand_uint64n(src, t->n, &got);
        if (err != 0 || got != t->want || s.draws != t->draws) {
            printf("\ncase %zu: err = %d, got %llu (%zu draws), want %llu (%zu draws)\n", i, err,
                   (unsigned long long)got, s.draws, (unsigned long long)t->want, t->draws);
        }
        assert(err == 0);
        assert(got == t->want);
        assert(s.draws == t->draws);
    }
    printf("OK\n");
}

typedef struct {
    uint64_t n;
    uint64_t vals[MAX_VALS];
    size_t nvals;
    size_t fail_at;
} Uint64nErrorTest;

static const Uint64nErrorTest uint64n_error_tests[] = {
    {6, {0}, 1, 1},           // the first draw fails
    {8, {0}, 1, 1},           // the first draw fails, power of 2
    {0, {0}, 1, 1},           // the first draw fails, 2^64
    {6, {0}, 1, 2},           // rejected, then the second draw fails
    {3ULL << 62, {0}, 1, 2},  // rejected, then the second draw fails
};

static void test_uint64n_error(void) {
    printf("test_uint64n_error...");
    for (size_t i = 0; i < LEN(uint64n_error_tests); i++) {
        const Uint64nErrorTest* t = &uint64n_error_tests[i];
        Script s = {t->vals, t->nvals, 0, t->fail_at, EIO};
        RandSource src = {script_next, &s};
        uint64_t got = 42;
        int err = rand_uint64n(src, t->n, &got);
        assert(err == EIO);
        assert(got == 42);  // not written
        assert(s.draws == t->fail_at);
    }
    printf("OK\n");
}

typedef struct {
    int64_t lo;
    int64_t hi;
    uint64_t vals[MAX_VALS];
    size_t nvals;
    int64_t want;
    size_t draws;
} RangeTest;

static const RangeTest range_tests[] = {
    {1, 6, {0x123456789abcdef0}, 1, 1, 1},          // a die
    {-10, 10, {UINT64_MAX}, 1, 10, 1},              // around zero, the upper end is included
    {5, 5, {42}, 1, 5, 1},                          // a single value, still one draw
    {INT64_MIN, -1, {UINT64_MAX}, 1, -1, 1},        // the negative half
    {0, INT64_MAX, {UINT64_MAX}, 1, INT64_MAX, 1},  // the non-negative half
    {INT64_MIN, INT64_MAX - 1, {0, 7}, 2, INT64_MIN + 6, 2},  // hi - lo overflows int64
    {INT64_MIN, INT64_MIN + 2, {0x8000000000000000}, 1, INT64_MIN + 1, 1},  // at the minimum
    {INT64_MAX - 2, INT64_MAX, {UINT64_MAX}, 1, INT64_MAX, 1},              // at the maximum
    // The full range has no Go equivalent: the value is lo + x, modulo 2^64.
    {INT64_MIN, INT64_MAX, {0}, 1, INT64_MIN, 1},
    {INT64_MIN, INT64_MAX, {UINT64_MAX}, 1, INT64_MAX, 1},
    {INT64_MIN, INT64_MAX, {0x8000000000000000}, 1, 0, 1},
};

static void test_int64_range(void) {
    printf("test_int64_range...");
    for (size_t i = 0; i < LEN(range_tests); i++) {
        const RangeTest* t = &range_tests[i];
        Script s = {t->vals, t->nvals, 0, 0, 0};
        RandSource src = {script_next, &s};
        int64_t got;
        int err = rand_int64_range(src, t->lo, t->hi, &got);
        if (err != 0 || got != t->want || s.draws != t->draws) {
            printf("\ncase %zu: err = %d, got %lld (%zu draws), want %lld (%zu draws)\n", i, err,
                   (long long)got, s.draws, (long long)t->want, t->draws);
        }
        assert(err == 0);
        assert(got == t->want);
        assert(s.draws == t->draws);
    }
    printf("OK\n");
}

static void test_int64_range_error(void) {
    printf("test_int64_range_error...");

    // An empty range fails without drawing.
    const int64_t empty[][2] = {{6, 1}, {0, -1}, {INT64_MAX, INT64_MIN}};
    for (size_t i = 0; i < LEN(empty); i++) {
        Script s = {NULL, 0, 0, 0, 0};
        RandSource src = {script_next, &s};
        int64_t got = 42;
        int err = rand_int64_range(src, empty[i][0], empty[i][1], &got);
        assert(err == EINVAL);
        assert(got == 42);
        assert(s.draws == 0);
    }

    // A source error is passed on.
    Script s = {NULL, 0, 0, 1, EIO};
    RandSource src = {script_next, &s};
    int64_t got = 42;
    int err = rand_int64_range(src, 1, 6, &got);
    assert(err == EIO);
    assert(got == 42);

    printf("OK\n");
}

// test_int64_range_uniform checks that every value of a small range comes up
// about equally often with the secure source.
static void test_int64_range_uniform(void) {
    printf("test_int64_range_uniform...");
    enum { N = 6, DRAWS = 60000 };
    RandSource src = {rand_secure_next, NULL};
    int counts[N] = {0};
    for (int i = 0; i < DRAWS; i++) {
        int64_t got;
        int err = rand_int64_range(src, 1, N, &got);
        assert(err == 0);
        assert(got >= 1 && got <= N);
        counts[got - 1]++;
    }
    // Each count is about 10000 with a standard deviation of about 91,
    // so 9500..10500 is more than 5 standard deviations away.
    for (int i = 0; i < N; i++) {
        assert(counts[i] > 9500 && counts[i] < 10500);
    }
    printf("OK\n");
}

typedef struct {
    double f;
    double lo;
    double hi;
    double want;
} ScaleTest;

// test_float64_scale checks scaling a value from [0, 1) to [lo, hi).
static void test_float64_scale(void) {
    printf("test_float64_scale...");
    const double below_one = 1 - 0x1p-53;  // the largest value of pcg_float64
    const ScaleTest tests[] = {
        {0, 10, 20, 10},
        {0.5, 10, 20, 15},
        {0.25, -1, 1, -0.5},
        {0.5, 5, 5, 5},                    // lo = hi gives lo
        {below_one, 5, 5, 5},              // lo = hi gives lo
        {below_one, 0, 1, below_one},      // exact
        {below_one, 1, 2, 2 - 0x1p-52},    // rounds to hi, then below it
        {0, -DBL_MAX, DBL_MAX, -DBL_MAX},  // the span overflows
        {0.5, -DBL_MAX, DBL_MAX, 0},       // the span overflows
    };
    for (size_t i = 0; i < LEN(tests); i++) {
        const ScaleTest* t = &tests[i];
        double got = rand_float64_scale(t->f, t->lo, t->hi);
        if (got != t->want) {
            printf("#%zu: got %a, want %a\n", i, got, t->want);
        }
        assert(got == t->want);
    }
    // The largest value stays below hi, even when the span overflows.
    assert(rand_float64_scale(below_one, -DBL_MAX, DBL_MAX) < DBL_MAX);
    assert(rand_float64_scale(below_one, DBL_MAX / 2, DBL_MAX) < DBL_MAX);
    assert(rand_float64_scale(below_one, -1, -0.0) < 0);
    printf("OK\n");
}

#pragma endregion

int main(void) {
    test_uint64n();
    test_uint64n_error();
    test_int64_range();
    test_int64_range_error();
    test_int64_range_uniform();
    test_float64_scale();
}
