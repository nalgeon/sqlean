// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// SQLite extension for generating random numbers.

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sqlite3ext.h"
SQLITE_EXTENSION_INIT3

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

// Function describes an SQL function to register.
typedef struct {
    const char* name;
    int nargs;
    int flags;
    void* user_data;
    void (*fn)(sqlite3_context* context, int argc, sqlite3_value** argv);
} Function;

static const Function functions[] = {
    // secure
    {"rand_secure_int", 0, FLAGS_ND, 0, fn_secure_int},
    {"rand_secure_int", 2, FLAGS_ND, 0, fn_secure_int},
    {"rand_secure_blob", 1, FLAGS_ND, 0, fn_secure_blob},
};

int rand_init(sqlite3* db) {
    for (size_t i = 0; i < sizeof(functions) / sizeof(functions[0]); i++) {
        const Function* f = &functions[i];
        int rc =
            sqlite3_create_function(db, f->name, f->nargs, f->flags, f->user_data, f->fn, 0, 0);
        if (rc != SQLITE_OK) {
            return rc;
        }
    }
    return SQLITE_OK;
}
