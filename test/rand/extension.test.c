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

// query_int64 runs a query that returns one integer.
static sqlite3_int64 query_int64(sqlite3* db, const char* sql) {
    sqlite3_stmt* stmt;
    int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    assert(rc == SQLITE_OK);
    rc = sqlite3_step(stmt);
    assert(rc == SQLITE_ROW);
    sqlite3_int64 n = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);
    return n;
}

// exec runs a statement that must succeed.
static void exec(sqlite3* db, const char* sql) {
    int rc = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (rc != SQLITE_OK) {
        printf("%s: %s\n", sql, sqlite3_errmsg(db));
    }
    assert(rc == SQLITE_OK);
}

// exec_error runs a statement that must fail with the given message.
static void exec_error(sqlite3* db, const char* sql, const char* want) {
    int rc = sqlite3_exec(db, sql, NULL, NULL, NULL);
    if (rc == SQLITE_OK || strcmp(sqlite3_errmsg(db), want) != 0) {
        printf("%s: rc = %d, %s\n", sql, rc, sqlite3_errmsg(db));
    }
    assert(rc != SQLITE_OK);
    assert(strcmp(sqlite3_errmsg(db), want) == 0);
}

// test_seed_error checks that a seed that is not an integer is an error.
static void test_seed_error(void) {
    printf("test_seed_error...");
    static const char* const tests[] = {
        "select rand_seed(null)",    "select rand_seed(1.5)",     "select rand_seed('abc')",
        "select rand_seed(x'01')",   "select rand_seed(1, null)", "select rand_seed(1, 2.5)",
        "select rand_seed(null, 1)", "select rand_seed(1e100)",   "select rand_seed(42.0)",
    };
    sqlite3* db = open_db();
    for (size_t i = 0; i < LEN(tests); i++) {
        exec_error(db, tests[i], "rand_seed: seed must be an integer");
    }
    // Numeric text is converted, as elsewhere.
    exec(db, "select rand_seed('42')");
    exec(db, "select rand_seed(' 42 ', '0')");
    int rc = sqlite3_close(db);
    assert(rc == SQLITE_OK);
    printf("OK\n");
}

// test_seed_directonly checks that rand_seed can't be called from a view or a trigger,
// while the other functions can.
static void test_seed_directonly(void) {
    printf("test_seed_directonly...");
    sqlite3* db = open_db();
    exec(db, "create view v_seed as select rand_seed(42)");
    exec_error(db, "select * from v_seed", "unsafe use of rand_seed()");
    exec(db, "create table t(x)");
    exec(db, "create trigger t_seed after insert on t begin select rand_seed(42); end");
    exec_error(db, "insert into t values (1)", "unsafe use of rand_seed()");
    exec(db, "drop trigger t_seed");

    exec(db, "create view v_rand as select rand_int(), rand_float(), rand_norm(), rand_exp()");
    exec(db, "select * from v_rand");
    exec(db, "create trigger t_rand after insert on t begin select rand_int(1, 6); end");
    exec(db, "insert into t values (1)");
    int rc = sqlite3_close(db);
    assert(rc == SQLITE_OK);
    printf("OK\n");
}

// test_connections checks that each connection has its own generator.
static void test_connections(void) {
    printf("test_connections...");
    sqlite3* db1 = open_db();
    sqlite3* db2 = open_db();

    // New connections start different sequences.
    sqlite3_int64 a = query_int64(db1, "select rand_int()");
    sqlite3_int64 b = query_int64(db2, "select rand_int()");
    assert(a != b);

    // Seeding and drawing in one connection doesn't affect the other.
    exec(db1, "select rand_seed(42)");
    exec(db2, "select rand_seed(42)");
    a = query_int64(db1, "select rand_int()");
    query_int64(db2, "select rand_seed(7)");
    query_int64(db2, "select rand_int()");
    sqlite3_int64 a2 = query_int64(db1, "select rand_int()");
    exec(db2, "select rand_seed(42)");
    assert(query_int64(db2, "select rand_int()") == a);
    assert(query_int64(db2, "select rand_int()") == a2);
    assert(a == -2627820202447361633LL);

    // All the functions share the connection's generator.
    exec(db1, "select rand_seed(42)");
    exec(db1, "select rand_float()");
    exec(db2, "select rand_seed(42)");
    exec(db2, "select rand_norm()");
    assert(query_int64(db1, "select rand_int()") == query_int64(db2, "select rand_int()"));

    // Reseeding without arguments starts a new sequence.
    exec(db1, "select rand_seed(42)");
    exec(db2, "select rand_seed()");
    assert(query_int64(db1, "select rand_int()") != query_int64(db2, "select rand_int()"));

    int rc = sqlite3_close(db1);
    assert(rc == SQLITE_OK);
    rc = sqlite3_close(db2);
    assert(rc == SQLITE_OK);
    printf("OK\n");
}

// test_reinit checks that loading the extension again into a connection
// replaces the functions and frees the old generator.
static void test_reinit(void) {
    printf("test_reinit...");
    sqlite3* db = open_db();
    exec(db, "select rand_seed(42)");
    int rc = rand_init(db);
    assert(rc == SQLITE_OK);
    assert(query_int64(db, "select rand_int()") != -2627820202447361633LL);
    exec(db, "select rand_seed(42)");
    assert(query_int64(db, "select rand_int()") == -2627820202447361633LL);
    rc = sqlite3_close(db);
    assert(rc == SQLITE_OK);
    printf("OK\n");
}

// test_keyed_utf16 checks that text keys give the same values in a UTF-16
// database as in a UTF-8 one: they are hashed as UTF-8.
static void test_keyed_utf16(void) {
    printf("test_keyed_utf16...");
    static const char* const encodings[] = {"UTF-8", "UTF-16le", "UTF-16be"};
    for (size_t i = 0; i < LEN(encodings); i++) {
        sqlite3* db = open_db();
        char sql[64];
        snprintf(sql, sizeof(sql), "pragma encoding = '%s'", encodings[i]);
        exec(db, sql);
        exec(db, "create table t(k text)");
        exec(db, "insert into t values ('alice'), ('привет')");
        snprintf(sql, sizeof(sql), "select encoding = '%s' from pragma_encoding", encodings[i]);
        assert(query_int64(db, sql) == 1);
        assert(query_int64(db, "select rand_keyed_int(42, k) from t where rowid = 1") ==
               6298787924611072324LL);
        assert(query_int64(db, "select rand_keyed_int(42, k) from t where rowid = 2") ==
               6308779580875092306LL);
        int rc = sqlite3_close(db);
        assert(rc == SQLITE_OK);
    }
    printf("OK\n");
}

int main(void) {
    test_toobig();
    test_limit();
    test_seed_error();
    test_seed_directonly();
    test_connections();
    test_reinit();
    test_keyed_utf16();
}
