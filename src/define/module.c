// Created by 0x09, Public Domain
// https://github.com/0x09/sqlite-statement-vtab/blob/master/statement_vtab.c

// Modified by Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean/

// Define table-valued functions.

#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sqlite3ext.h"
SQLITE_EXTENSION_INIT3

#include "define/define.h"

struct define_vtab {
    sqlite3_vtab base;
    sqlite3* db;
    char* name;
    char* sql;
    size_t sql_len;
    int num_inputs;
    int num_outputs;
};

struct define_cursor {
    sqlite3_vtab_cursor base;
    sqlite3_stmt* stmt;
    int rowid;
    sqlite3_value** param_argv;
};

// build_create_statement returns the CREATE TABLE statement that declares
// the table function: a column for each result column of the body, and a hidden
// column for each parameter. Returns NULL if out of memory.
static char* build_create_statement(sqlite3_stmt* stmt) {
    sqlite3_str* sql = sqlite3_str_new(NULL);
    sqlite3_str_appendall(sql, "CREATE TABLE x( ");
    for (int i = 0, nout = sqlite3_column_count(stmt); i < nout; i++) {
        const char* name = sqlite3_column_name(stmt, i);
        if (!name) {
            sqlite3_free(sqlite3_str_finish(sql));
            return NULL;
        }
        const char* type = sqlite3_column_decltype(stmt, i);
        sqlite3_str_appendf(sql, "%Q %s,", name, (type ? type : ""));
    }
    for (int i = 0, nargs = sqlite3_bind_parameter_count(stmt); i < nargs; i++) {
        const char* name = sqlite3_bind_parameter_name(stmt, i + 1);
        if (name)
            sqlite3_str_appendf(sql, "%Q hidden,", name + 1);
        else
            sqlite3_str_appendf(sql, "'%d' hidden,", i + 1);
    }
    if (sqlite3_str_length(sql))
        sqlite3_str_value(sql)[sqlite3_str_length(sql) - 1] = ')';
    return sqlite3_str_finish(sql);
}

// vtab_error sets the table's error message to the connection's one,
// and returns the code.
static int vtab_error(sqlite3_vtab* vtab, int code) {
    sqlite3_free(vtab->zErrMsg);
    vtab->zErrMsg = sqlite3_mprintf("%s", sqlite3_errmsg(((struct define_vtab*)vtab)->db));
    return code;
}

// define_vtab_disconnect frees the table.
static int define_vtab_disconnect(sqlite3_vtab* pVTab) {
    struct define_vtab* vtab = (struct define_vtab*)pVTab;
    sqlite3_free(vtab->name);
    sqlite3_free(vtab->sql);
    sqlite3_free(vtab);
    return SQLITE_OK;
}

// define_vtab_destroy deletes the function from sqlean_define and frees the table.
// SQLite calls it when the table is dropped, whether by undefine() or by drop table.
static int define_vtab_destroy(sqlite3_vtab* pVTab) {
    struct define_vtab* vtab = (struct define_vtab*)pVTab;
    sqlite3_stmt* stmt;
    int ret = sqlite3_prepare_v2(
        vtab->db, "delete from sqlean_define where name = ? collate nocase", -1, &stmt, NULL);
    if (ret != SQLITE_OK) {
        return ret;
    }
    sqlite3_bind_text(stmt, 1, vtab->name, -1, SQLITE_STATIC);
    ret = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (ret != SQLITE_DONE) {
        return ret;
    }
    return define_vtab_disconnect(pVTab);
}

// define_vtab_init declares the table of the table function from the body in argv[3].
// The body must be a parenthesized read-only statement. When creating a new function,
// the body must be a single statement, and the function is saved to sqlean_define.
// When connecting to an existing one, the statements after the first one are ignored
// (bodies saved by older versions may have them), and nothing is written, so that
// the function works in a read-only database.
static int define_vtab_init(sqlite3* db,
                            int argc,
                            const char* const* argv,
                            sqlite3_vtab** ppVtab,
                            char** pzErr,
                            bool is_new) {
    size_t len;
    if (argc < 4 || (len = strlen(argv[3])) < 3) {
        if (!(*pzErr = sqlite3_mprintf("no statement provided")))
            return SQLITE_NOMEM;
        return SQLITE_MISUSE;
    }
    if (argv[3][0] != '(' || argv[3][len - 1] != ')') {
        if (!(*pzErr = sqlite3_mprintf("statement must be parenthesized")))
            return SQLITE_NOMEM;
        return SQLITE_MISUSE;
    }

    int ret;
    sqlite3_stmt* stmt = NULL;
    char* create = NULL;

    struct define_vtab* vtab = sqlite3_malloc64(sizeof(*vtab));
    if (!vtab) {
        return SQLITE_NOMEM;
    }
    memset(vtab, 0, sizeof(*vtab));
    *ppVtab = &vtab->base;

    vtab->db = db;
    if (!(vtab->name = sqlite3_mprintf("%s", argv[2]))) {
        ret = SQLITE_NOMEM;
        goto error;
    }
    vtab->sql_len = len - 2;
    if (!(vtab->sql = sqlite3_mprintf("%.*s", vtab->sql_len, argv[3] + 1))) {
        ret = SQLITE_NOMEM;
        goto error;
    }

    const char* tail;
    ret = sqlite3_prepare_v2(db, vtab->sql, vtab->sql_len, &stmt, &tail);
    if (ret != SQLITE_OK) {
        goto sqlite_error;
    }
    if (is_new && (ret = define_check_tail(db, tail, pzErr)) != SQLITE_OK) {
        goto error;
    }

    if (!sqlite3_stmt_readonly(stmt)) {
        ret = SQLITE_ERROR;
        if (!(*pzErr = sqlite3_mprintf("Statement must be read only.")))
            ret = SQLITE_NOMEM;
        goto error;
    }

    vtab->num_inputs = sqlite3_bind_parameter_count(stmt);
    vtab->num_outputs = sqlite3_column_count(stmt);

    if (!(create = build_create_statement(stmt))) {
        ret = SQLITE_NOMEM;
        goto error;
    }

    if ((ret = sqlite3_declare_vtab(db, create)) != SQLITE_OK) {
        goto sqlite_error;
    }

    if (is_new && (ret = define_save_function(db, argv[2], "table", argv[3])) != SQLITE_OK) {
        goto sqlite_error;
    }

    sqlite3_free(create);
    sqlite3_finalize(stmt);
    return SQLITE_OK;

sqlite_error:
    if (!(*pzErr = sqlite3_mprintf("%s", sqlite3_errmsg(db))))
        ret = SQLITE_NOMEM;
error:
    sqlite3_free(create);
    sqlite3_finalize(stmt);
    define_vtab_disconnect(*ppVtab);
    *ppVtab = NULL;
    return ret;
}

// define_vtab_create creates a new table function (see define_vtab_init).
static int define_vtab_create(sqlite3* db,
                              void* pAux,
                              int argc,
                              const char* const* argv,
                              sqlite3_vtab** ppVtab,
                              char** pzErr) {
    return define_vtab_init(db, argc, argv, ppVtab, pzErr, true);
}

// define_vtab_connect connects to an existing table function (see define_vtab_init).
// It's a separate function, because if xCreate and xConnect pointed to the same one,
// SQLite would make define_vtab eponymous, which we don't want.
static int define_vtab_connect(sqlite3* db,
                               void* pAux,
                               int argc,
                               const char* const* argv,
                               sqlite3_vtab** ppVtab,
                               char** pzErr) {
    return define_vtab_init(db, argc, argv, ppVtab, pzErr, false);
}

// define_vtab_open opens a cursor and compiles the body for it.
// SQLite doesn't call xClose if xOpen fails, so it frees the cursor on failure.
static int define_vtab_open(sqlite3_vtab* pVTab, sqlite3_vtab_cursor** ppCursor) {
    struct define_vtab* vtab = (struct define_vtab*)pVTab;
    struct define_cursor* cur = sqlite3_malloc64(sizeof(*cur));
    if (!cur)
        return SQLITE_NOMEM;
    memset(cur, 0, sizeof(*cur));

    if (vtab->num_inputs > 0) {
        cur->param_argv = sqlite3_malloc64(sizeof(*cur->param_argv) * vtab->num_inputs);
        if (!cur->param_argv) {
            sqlite3_free(cur);
            return SQLITE_NOMEM;
        }
        memset(cur->param_argv, 0, sizeof(*cur->param_argv) * vtab->num_inputs);
    }

    // the body may no longer compile, e.g. if a table it uses was dropped
    int ret = sqlite3_prepare_v2(vtab->db, vtab->sql, vtab->sql_len, &cur->stmt, NULL);
    if (ret != SQLITE_OK) {
        sqlite3_free(cur->param_argv);
        sqlite3_free(cur);
        return vtab_error(pVTab, ret);
    }

    *ppCursor = &cur->base;
    return SQLITE_OK;
}

// define_vtab_close finalizes the cursor's statement and frees the cursor.
static int define_vtab_close(sqlite3_vtab_cursor* cur) {
    struct define_cursor* stmtcur = (struct define_cursor*)cur;
    sqlite3_finalize(stmtcur->stmt);
    sqlite3_free(stmtcur->param_argv);
    sqlite3_free(cur);
    return SQLITE_OK;
}

// define_vtab_next advances the cursor to the next row of the body.
static int define_vtab_next(sqlite3_vtab_cursor* cur) {
    struct define_cursor* stmtcur = (struct define_cursor*)cur;
    int ret = sqlite3_step(stmtcur->stmt);
    if (ret == SQLITE_ROW) {
        stmtcur->rowid++;
        return SQLITE_OK;
    }
    return ret == SQLITE_DONE ? SQLITE_OK : vtab_error(cur->pVtab, ret);
}

// define_vtab_rowid returns the number of the current row, starting from 1.
static int define_vtab_rowid(sqlite3_vtab_cursor* cur, sqlite_int64* pRowid) {
    *pRowid = ((struct define_cursor*)cur)->rowid;
    return SQLITE_OK;
}

// define_vtab_eof returns true if the cursor has no more rows.
static int define_vtab_eof(sqlite3_vtab_cursor* cur) {
    return !sqlite3_stmt_busy(((struct define_cursor*)cur)->stmt);
}

// define_vtab_column returns a result column of the body, or the value
// of a parameter for a hidden column.
static int define_vtab_column(sqlite3_vtab_cursor* cur, sqlite3_context* ctx, int i) {
    struct define_vtab* vtab = (struct define_vtab*)cur->pVtab;
    struct define_cursor* stmtcur = (struct define_cursor*)cur;
    if (i < vtab->num_outputs) {
        sqlite3_result_value(ctx, sqlite3_column_value(stmtcur->stmt, i));
    } else if (i - vtab->num_outputs < vtab->num_inputs) {
        sqlite3_value* val = stmtcur->param_argv[i - vtab->num_outputs];
        if (val)
            sqlite3_result_value(ctx, val);
    }
    return SQLITE_OK;
}

// parameter map encoding for xBestIndex/xFilter
// constraint -> param index mappings are stored in idxStr when not contiguous. idxStr is expected
// to be NUL terminated and printable, so we use a 6 bit encoding in the ASCII range. for simplicity
// encoded indexes are fixed to the length necessary to encode an int. this is overkill on most
// systems due to sqlite's current hard limit on number of columns but makes define_vtab agnostic
// to changes to this limit
static const size_t param_idx_size = (sizeof(int) * CHAR_BIT + 5) / 6;

// encode_param_idx writes the parameter index as the i-th entry of param_map.
static inline void encode_param_idx(int i, char* restrict param_map, int param_idx) {
    assert(param_idx >= 0);
    for (size_t j = 0; j < param_idx_size; j++)
        param_map[i * param_idx_size + j] = ((param_idx >> 6 * j) & 63) + 33;
}

// decode_param_idx returns the parameter index from the i-th entry of param_map.
static inline int decode_param_idx(int i, const char* param_map) {
    int param_idx = 0;
    for (size_t j = 0; j < param_idx_size; j++)
        param_idx |= (param_map[i * param_idx_size + j] - 33) << 6 * j;
    return param_idx;
}

// define_vtab_filter binds the arguments to the body's parameters and runs it.
// xBestIndex needs to communicate which columns are constrained by the where clause to xFilter;
// in terms of a statement table this translates to which parameters will be available to bind.
static int define_vtab_filter(sqlite3_vtab_cursor* cur,
                              int idxNum,
                              const char* idxStr,
                              int argc,
                              sqlite3_value** argv) {
    struct define_vtab* vtab = (struct define_vtab*)cur->pVtab;
    struct define_cursor* stmtcur = (struct define_cursor*)cur;
    stmtcur->rowid = 1;
    sqlite3_stmt* stmt = stmtcur->stmt;
    sqlite3_reset(stmt);
    sqlite3_clear_bindings(stmt);
    if (vtab->num_inputs > 0)
        memset(stmtcur->param_argv, 0, sizeof(*stmtcur->param_argv) * vtab->num_inputs);

    if (argc > vtab->num_inputs)
        return SQLITE_INTERNAL;

    int ret;
    for (int i = 0; i < argc; i++) {
        int param_idx = idxStr ? decode_param_idx(i, idxStr) : i + 1;
        if (param_idx < 1 || param_idx > vtab->num_inputs)
            return SQLITE_INTERNAL;
        if ((ret = sqlite3_bind_value(stmt, param_idx, argv[i])) != SQLITE_OK)
            return vtab_error(cur->pVtab, ret);
        // shallow copy args as these are explicitly retained in sqlite3WhereCodeOneLoopStart
        stmtcur->param_argv[param_idx - 1] = argv[i];
    }
    ret = sqlite3_step(stmt);
    if (!(ret == SQLITE_ROW || ret == SQLITE_DONE))
        return vtab_error(cur->pVtab, ret);

    return SQLITE_OK;
}

// col_is_used reports whether input column col_index has already been assigned
// an equality constraint in index_info->aConstraintUsage[0..n-1].
static bool col_is_used(const sqlite3_index_info* index_info,
                        int n,
                        int col_index,
                        sqlite3_uint64 used_cols) {
    if (col_index < 64)
        return (used_cols & (1ull << col_index)) != 0;
    for (int j = 0; j < n; j++) {
        if (index_info->aConstraintUsage[j].argvIndex == col_index + 1)
            return true;
    }
    return false;
}

// define_vtab_best_index plans a query: the function's parameters (hidden columns)
// accept only equality constraints, and are passed to define_vtab_filter in order.
static int define_vtab_best_index(sqlite3_vtab* pVTab, sqlite3_index_info* index_info) {
    int num_outputs = ((struct define_vtab*)pVTab)->num_outputs;
    int out_constraints = 0;
    index_info->orderByConsumed = 0;
    index_info->estimatedCost = 1;
    index_info->estimatedRows = 1;
    int col_max = 0;
    sqlite3_uint64 used_cols = 0;
    for (int i = 0; i < index_info->nConstraint; i++) {
        // skip if this is a constraint on one of our output columns
        if (index_info->aConstraint[i].iColumn < num_outputs)
            continue;
        // a given query plan is only usable if all provided "input" columns are usable and have
        // equal constraints only is this redundant / an EQ constraint ever unusable?
        if (!index_info->aConstraint[i].usable ||
            index_info->aConstraint[i].op != SQLITE_INDEX_CONSTRAINT_EQ)
            return SQLITE_CONSTRAINT;

        int col_index = index_info->aConstraint[i].iColumn - num_outputs;
        // only bind the first equality constraint per input column; leave duplicates
        // for SQLite to check against the hidden column via xColumn
        if (col_is_used(index_info, i, col_index, used_cols))
            continue;
        index_info->aConstraintUsage[i].argvIndex = col_index + 1;
        index_info->aConstraintUsage[i].omit = 1;

        if (col_index + 1 > col_max)
            col_max = col_index + 1;
        if (col_index < 64)
            used_cols |= 1ull << col_index;

        out_constraints++;
    }

    // if the constrained columns are contiguous then we can just tell sqlite to order the arg
    // vector provided to xFilter in the same order as our column bindings, so there's no need to
    // map between these (this will always be the case when calling the vtab as a table-valued
    // function) only support this optimization for up to 64 constrained columns since checking for
    // continuity more generally would cost nearly as much as just allocating the mapping
    sqlite_uint64 required_cols = (col_max < 64 ? 1ull << col_max : 0ull) - 1;
    if (!out_constraints ||
        (col_max <= 64 && used_cols == required_cols && out_constraints == col_max))
        return SQLITE_OK;

    // otherwise map the constraint index as provided to xFilter to column index for bindings
    // this will only be necessary when constraints are not contiguous e.g. where arg1 = x and arg3
    // = y in that case bound parameter indexes are encoded as a string in idxStr, in the order they
    // appear in constriants
    if ((size_t)out_constraints > (SIZE_MAX - 1) / param_idx_size) {
        sqlite3_free(pVTab->zErrMsg);
        if (!(pVTab->zErrMsg =
                  sqlite3_mprintf("Too many constraints to index: %d", out_constraints)))
            return SQLITE_NOMEM;
        return SQLITE_ERROR;
    }

    if (!(index_info->idxStr = sqlite3_malloc64(out_constraints * param_idx_size + 1)))
        return SQLITE_NOMEM;

    index_info->needToFreeIdxStr = 1;

    for (int i = 0, constraint_idx = 0; i < index_info->nConstraint; i++) {
        if (!index_info->aConstraintUsage[i].argvIndex)
            continue;
        encode_param_idx(constraint_idx, index_info->idxStr,
                         index_info->aConstraintUsage[i].argvIndex);
        index_info->aConstraintUsage[i].argvIndex = ++constraint_idx;
    }

    index_info->idxStr[out_constraints * param_idx_size] = '\0';

    return SQLITE_OK;
}

static sqlite3_module define_module = {
    .xCreate = define_vtab_create,
    .xConnect = define_vtab_connect,
    .xBestIndex = define_vtab_best_index,
    .xDisconnect = define_vtab_disconnect,
    .xDestroy = define_vtab_destroy,
    .xOpen = define_vtab_open,
    .xClose = define_vtab_close,
    .xFilter = define_vtab_filter,
    .xNext = define_vtab_next,
    .xEof = define_vtab_eof,
    .xColumn = define_vtab_column,
    .xRowid = define_vtab_rowid,
};

// define_module_init registers the "define" module for table functions,
// and returns SQLITE_OK.
int define_module_init(sqlite3* db) {
    sqlite3_create_module(db, "define", &define_module, NULL);
    return SQLITE_OK;
}
