// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// Extension tests.

// These tests run the extension in a real connection (statically linked
// SQLite, see the Makefile) to cover what the SQL tests can't: errors
// for results longer than SQLITE_LIMIT_LENGTH.

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "rand/extension.h"
#include "sqlite3.h"

#define LEN(a) (sizeof(a) / sizeof((a)[0]))

// open_db opens an in-memory database with the extension and a length limit of 1000.
static sqlite3* open_db(void) {
    sqlite3* db;
    int rc = sqlite3_open(":memory:", &db);
    assert(rc == SQLITE_OK);
    rc = rand_init(db);
    assert(rc == SQLITE_OK);
    sqlite3_limit(db, SQLITE_LIMIT_LENGTH, 1000);
    return db;
}

// test_toobig checks that results longer than SQLITE_LIMIT_LENGTH are an error.
static void test_toobig(void) {
    printf("test_toobig...");
    static const char* const tests[] = {
        "select rand_secure_blob(1001)",
        "select rand_secure_blob(9223372036854775807)",
    };
    sqlite3* db = open_db();
    for (size_t i = 0; i < LEN(tests); i++) {
        sqlite3_stmt* stmt;
        int rc = sqlite3_prepare_v2(db, tests[i], -1, &stmt, NULL);
        assert(rc == SQLITE_OK);
        rc = sqlite3_step(stmt);
        if (rc != SQLITE_TOOBIG || strcmp(sqlite3_errmsg(db), "string or blob too big") != 0) {
            printf("%s: rc = %d, %s\n", tests[i], rc, sqlite3_errmsg(db));
        }
        assert(rc == SQLITE_TOOBIG);
        assert(strcmp(sqlite3_errmsg(db), "string or blob too big") == 0);
        sqlite3_finalize(stmt);
    }
    int rc = sqlite3_close(db);
    assert(rc == SQLITE_OK);
    printf("OK\n");
}

// test_limit checks that a result of exactly SQLITE_LIMIT_LENGTH still works.
static void test_limit(void) {
    printf("test_limit...");
    sqlite3* db = open_db();
    sqlite3_stmt* stmt;
    int rc = sqlite3_prepare_v2(db, "select rand_secure_blob(1000)", -1, &stmt, NULL);
    assert(rc == SQLITE_OK);
    rc = sqlite3_step(stmt);
    assert(rc == SQLITE_ROW);
    assert(sqlite3_column_type(stmt, 0) == SQLITE_BLOB);
    assert(sqlite3_column_bytes(stmt, 0) == 1000);
    sqlite3_finalize(stmt);
    rc = sqlite3_close(db);
    assert(rc == SQLITE_OK);
    printf("OK\n");
}

int main(void) {
    test_toobig();
    test_limit();
}
