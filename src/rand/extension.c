// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// SQLite extension for generating random numbers.

#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sqlite3ext.h"
SQLITE_EXTENSION_INIT3

#include "rand/common.h"
#include "rand/rand.h"

// secure is the operating system's cryptographically secure generator.
static const RandSource secure = {rand_secure_next, NULL};

#pragma region Helpers

// has_null reports whether any of the arguments is NULL.
static bool has_null(int argc, sqlite3_value** argv) {
    for (int i = 0; i < argc; i++) {
        if (sqlite3_value_type(argv[i]) == SQLITE_NULL) {
            return true;
        }
    }
    return false;
}

// arg_int64 decodes an integer argument into out, converting numeric text.
// Returns false if the value is not an integer.
static bool arg_int64(sqlite3_value* value, int64_t* out) {
    if (sqlite3_value_numeric_type(value) != SQLITE_INTEGER) {
        return false;
    }
    *out = sqlite3_value_int64(value);
    return true;
}

// arg_double decodes a finite numeric argument into out, converting numeric
// text. Returns false if the value is not a number, or is infinite or NaN.
static bool arg_double(sqlite3_value* value, double* out) {
    int type = sqlite3_value_numeric_type(value);
    if (type != SQLITE_INTEGER && type != SQLITE_FLOAT) {
        return false;
    }
    double d = sqlite3_value_double(value);
    if (!isfinite(d)) {
        return false;
    }
    *out = d;
    return true;
}

// arg_range decodes the lo and hi integer arguments into out_lo and out_hi.
// Returns false if either is not an integer or the range is empty (lo > hi).
static bool arg_range(sqlite3_value* lo, sqlite3_value* hi, int64_t* out_lo, int64_t* out_hi) {
    return arg_int64(lo, out_lo) && arg_int64(hi, out_hi) && *out_lo <= *out_hi;
}

// result_os_error sets the error for a failed read from the operating
// system's generator. Running out of memory is reported as such.
static void result_os_error(sqlite3_context* context, int err) {
    if (err == ENOMEM) {
        sqlite3_result_error_nomem(context);
        return;
    }
    char* msg = sqlite3_mprintf("failed to read random bytes from the OS (error %d)", err);
    if (msg == NULL) {
        sqlite3_result_error_nomem(context);
        return;
    }
    sqlite3_result_error(context, msg, -1);
    sqlite3_free(msg);
}

#pragma endregion

#pragma region Pseudo-random

// State is the pseudo-random generator of a connection, shared by all
// the pseudo-random functions as their user data. It is reference-counted:
// SQLite calls release when it drops a function, and the last call frees it.
typedef struct {
    PCG pcg;
    int refs;
} State;

// state_seed seeds the generator of state from SQLite's randomness.
static void state_seed(State* state) {
    uint64_t seed[2];
    sqlite3_randomness(sizeof(seed), seed);
    state->pcg = pcg_new(seed[0], seed[1]);
}

// state_release drops a reference to state, and frees it with the last one.
static void state_release(void* p) {
    State* state = p;
    state->refs--;
    if (state->refs == 0) {
        sqlite3_free(state);
    }
}

// rand_seed([seed1 [, seed2]])
static void fn_seed(sqlite3_context* context, int argc, sqlite3_value** argv) {
    assert(argc >= 0 && argc <= 2);
    State* state = sqlite3_user_data(context);
    if (argc == 0) {
        state_seed(state);
        sqlite3_result_null(context);
        return;
    }
    int64_t seeds[2] = {0, 0};
    for (int i = 0; i < argc; i++) {
        if (!arg_int64(argv[i], &seeds[i])) {
            sqlite3_result_error(context, "rand_seed: seed must be an integer", -1);
            return;
        }
    }
    state->pcg = pcg_new((uint64_t)seeds[0], (uint64_t)seeds[1]);
    sqlite3_result_null(context);
}

// rand_int([lo, hi])
static void fn_int(sqlite3_context* context, int argc, sqlite3_value** argv) {
    assert(argc == 0 || argc == 2);
    State* state = sqlite3_user_data(context);
    if (argc == 0) {
        sqlite3_result_int64(context, uint64_to_int64(pcg_uint64(&state->pcg)));
        return;
    }
    int64_t lo, hi;
    if (has_null(argc, argv) || !arg_range(argv[0], argv[1], &lo, &hi)) {
        sqlite3_result_null(context);
        return;
    }
    RandSource src = {pcg_next, &state->pcg};
    int64_t n;
    int err = rand_int64_range(src, lo, hi, &n);
    assert(err == 0);  // PCG never fails
    (void)err;
    sqlite3_result_int64(context, n);
}

// rand_float([lo, hi])
static void fn_float(sqlite3_context* context, int argc, sqlite3_value** argv) {
    assert(argc == 0 || argc == 2);
    State* state = sqlite3_user_data(context);
    double lo = 0, hi = 1;
    if (argc == 2 && (has_null(argc, argv) || !arg_double(argv[0], &lo) ||
                      !arg_double(argv[1], &hi) || lo > hi)) {
        sqlite3_result_null(context);
        return;
    }
    double f = pcg_float64(&state->pcg);
    if (argc == 2) {
        f = rand_float64_scale(f, lo, hi);
    }
    sqlite3_result_double(context, f);
}

// rand_norm([mean, std])
static void fn_norm(sqlite3_context* context, int argc, sqlite3_value** argv) {
    assert(argc == 0 || argc == 2);
    State* state = sqlite3_user_data(context);
    double mean = 0, std = 1;
    if (argc == 2 && (has_null(argc, argv) || !arg_double(argv[0], &mean) ||
                      !arg_double(argv[1], &std) || std < 0)) {
        sqlite3_result_null(context);
        return;
    }
    double z = pcg_norm_float64(&state->pcg);
    double x = argc == 2 ? mul_add(z, std, mean) : z;
    if (!isfinite(x)) {
        // A huge std or mean can overflow.
        sqlite3_result_null(context);
        return;
    }
    sqlite3_result_double(context, x);
}

// rand_exp([rate])
static void fn_exp(sqlite3_context* context, int argc, sqlite3_value** argv) {
    assert(argc == 0 || argc == 1);
    State* state = sqlite3_user_data(context);
    double rate = 1;
    if (argc == 1 && (has_null(argc, argv) || !arg_double(argv[0], &rate) || rate <= 0)) {
        sqlite3_result_null(context);
        return;
    }
    double x = pcg_exp_float64(&state->pcg) / rate;
    if (!isfinite(x)) {
        // A tiny rate can overflow, and so can the tail, very rarely.
        sqlite3_result_null(context);
        return;
    }
    sqlite3_result_double(context, x);
}

#pragma endregion

#pragma region Keyed

// keyed_pcg decodes the seed and key arguments and returns the generator for
// them in out. The key is any value but NULL (the caller checks). Returns
// SQLITE_OK, SQLITE_MISMATCH if the seed is not an integer, or SQLITE_NOMEM.
static int keyed_pcg(sqlite3_value* seed_arg, sqlite3_value* key, PCG* out) {
    int64_t seed;
    if (!arg_int64(seed_arg, &seed)) {
        return SQLITE_MISMATCH;
    }
    uint64_t hash;
    switch (sqlite3_value_type(key)) {
        case SQLITE_INTEGER:
            hash = rand_keyed_hash_int(seed, sqlite3_value_int64(key));
            break;
        case SQLITE_FLOAT:
            hash = rand_keyed_hash_float(seed, sqlite3_value_double(key));
            break;
        case SQLITE_TEXT: {
            // The text in UTF-8, whatever the database encoding.
            const unsigned char* text = sqlite3_value_text(key);
            if (text == NULL) {
                // Out of memory converting from UTF-16 (empty text is not NULL).
                return SQLITE_NOMEM;
            }
            size_t n = (size_t)sqlite3_value_bytes(key);
            hash = rand_keyed_hash(seed, RAND_KEY_TEXT, text, n);
            break;
        }
        default: {
            assert(sqlite3_value_type(key) == SQLITE_BLOB);
            const void* blob = sqlite3_value_blob(key);
            size_t n = (size_t)sqlite3_value_bytes(key);
            hash = rand_keyed_hash(seed, RAND_KEY_BLOB, blob, n);
            break;
        }
    }
    *out = rand_keyed_pcg(hash);
    return SQLITE_OK;
}

// result_keyed_error sets the result for a failed keyed_pcg.
static void result_keyed_error(sqlite3_context* context, int rc) {
    if (rc == SQLITE_NOMEM) {
        sqlite3_result_error_nomem(context);
        return;
    }
    sqlite3_result_null(context);
}

// rand_keyed_int(seed, key [, lo, hi])
static void fn_keyed_int(sqlite3_context* context, int argc, sqlite3_value** argv) {
    assert(argc == 2 || argc == 4);
    PCG pcg;
    int64_t lo = INT64_MIN, hi = INT64_MAX;
    if (has_null(argc, argv) || (argc == 4 && !arg_range(argv[2], argv[3], &lo, &hi))) {
        sqlite3_result_null(context);
        return;
    }
    int rc = keyed_pcg(argv[0], argv[1], &pcg);
    if (rc != SQLITE_OK) {
        result_keyed_error(context, rc);
        return;
    }
    if (argc == 2) {
        sqlite3_result_int64(context, uint64_to_int64(pcg_uint64(&pcg)));
        return;
    }
    RandSource src = {pcg_next, &pcg};
    int64_t n;
    int err = rand_int64_range(src, lo, hi, &n);
    assert(err == 0);  // PCG never fails
    (void)err;
    sqlite3_result_int64(context, n);
}

// rand_keyed_float(seed, key [, lo, hi])
static void fn_keyed_float(sqlite3_context* context, int argc, sqlite3_value** argv) {
    assert(argc == 2 || argc == 4);
    PCG pcg;
    double lo = 0, hi = 1;
    if (has_null(argc, argv) ||
        (argc == 4 && (!arg_double(argv[2], &lo) || !arg_double(argv[3], &hi) || lo > hi))) {
        sqlite3_result_null(context);
        return;
    }
    int rc = keyed_pcg(argv[0], argv[1], &pcg);
    if (rc != SQLITE_OK) {
        result_keyed_error(context, rc);
        return;
    }
    double f = pcg_float64(&pcg);
    if (argc == 4) {
        f = rand_float64_scale(f, lo, hi);
    }
    sqlite3_result_double(context, f);
}

#pragma endregion

#pragma region Secure

// rand_secure_int([lo, hi])
static void fn_secure_int(sqlite3_context* context, int argc, sqlite3_value** argv) {
    assert(argc == 0 || argc == 2);
    if (has_null(argc, argv)) {
        sqlite3_result_null(context);
        return;
    }
    int64_t lo = INT64_MIN;
    int64_t hi = INT64_MAX;
    if (argc == 2 && !arg_range(argv[0], argv[1], &lo, &hi)) {
        sqlite3_result_null(context);
        return;
    }
    int64_t n;
    int err = rand_int64_range(secure, lo, hi, &n);
    if (err != 0) {
        result_os_error(context, err);
        return;
    }
    sqlite3_result_int64(context, n);
}

// rand_secure_blob(n)
static void fn_secure_blob(sqlite3_context* context, int argc, sqlite3_value** argv) {
    assert(argc == 1);
    int64_t n;
    if (!arg_int64(argv[0], &n) || n < 0) {
        sqlite3_result_null(context);
        return;
    }
    sqlite3* db = sqlite3_context_db_handle(context);
    if (n > sqlite3_limit(db, SQLITE_LIMIT_LENGTH, -1)) {
        sqlite3_result_error_toobig(context);
        return;
    }
    if (n == 0) {
        sqlite3_result_zeroblob(context, 0);
        return;
    }
    void* buf = sqlite3_malloc64((sqlite3_uint64)n);
    if (buf == NULL) {
        sqlite3_result_error_nomem(context);
        return;
    }
    int err = rand_secure_read(buf, (size_t)n);
    if (err != 0) {
        sqlite3_free(buf);
        result_os_error(context, err);
        return;
    }
    sqlite3_result_blob64(context, buf, (sqlite3_uint64)n, sqlite3_free);
}

#pragma endregion

// Random functions depend on more than their arguments, so they are not deterministic.
#define FLAGS_ND (SQLITE_UTF8 | SQLITE_INNOCUOUS)

// Keyed functions depend only on their arguments.
#define FLAGS_D (SQLITE_UTF8 | SQLITE_INNOCUOUS | SQLITE_DETERMINISTIC)

// rand_seed changes the state of the connection, so it is not innocuous:
// a view or a trigger must not be able to reseed behind the user's back.
#define FLAGS_SEED (SQLITE_UTF8 | SQLITE_DIRECTONLY)

// Function describes an SQL function to register.
typedef struct {
    const char* name;
    int nargs;
    int flags;
    bool pseudo;  // uses the connection's pseudo-random generator
    void (*fn)(sqlite3_context* context, int argc, sqlite3_value** argv);
} Function;

static const Function functions[] = {
    // pseudo-random
    {"rand_seed", 0, FLAGS_SEED, true, fn_seed},
    {"rand_seed", 1, FLAGS_SEED, true, fn_seed},
    {"rand_seed", 2, FLAGS_SEED, true, fn_seed},
    {"rand_int", 0, FLAGS_ND, true, fn_int},
    {"rand_int", 2, FLAGS_ND, true, fn_int},
    {"rand_float", 0, FLAGS_ND, true, fn_float},
    {"rand_float", 2, FLAGS_ND, true, fn_float},
    {"rand_norm", 0, FLAGS_ND, true, fn_norm},
    {"rand_norm", 2, FLAGS_ND, true, fn_norm},
    {"rand_exp", 0, FLAGS_ND, true, fn_exp},
    {"rand_exp", 1, FLAGS_ND, true, fn_exp},
    // keyed
    {"rand_keyed_int", 2, FLAGS_D, false, fn_keyed_int},
    {"rand_keyed_int", 4, FLAGS_D, false, fn_keyed_int},
    {"rand_keyed_float", 2, FLAGS_D, false, fn_keyed_float},
    {"rand_keyed_float", 4, FLAGS_D, false, fn_keyed_float},
    // secure
    {"rand_secure_int", 0, FLAGS_ND, false, fn_secure_int},
    {"rand_secure_int", 2, FLAGS_ND, false, fn_secure_int},
    {"rand_secure_blob", 1, FLAGS_ND, false, fn_secure_blob},
};

int rand_init(sqlite3* db) {
    // The connection's generator, seeded from SQLite's randomness.
    // init holds a reference until the end, so that a failed registration
    // (which releases its own reference) does not free it midway.
    State* state = sqlite3_malloc(sizeof(State));
    if (state == NULL) {
        return SQLITE_NOMEM;
    }
    state->refs = 1;
    state_seed(state);

    int rc = SQLITE_OK;
    for (size_t i = 0; i < sizeof(functions) / sizeof(functions[0]); i++) {
        const Function* f = &functions[i];
        if (f->pseudo) {
            // SQLite calls state_release even if the registration fails.
            state->refs++;
            rc = sqlite3_create_function_v2(db, f->name, f->nargs, f->flags, state, f->fn, 0, 0,
                                            state_release);
        } else {
            rc = sqlite3_create_function(db, f->name, f->nargs, f->flags, 0, f->fn, 0, 0);
        }
        if (rc != SQLITE_OK) {
            break;
        }
    }
    state_release(state);
    return rc;
}
