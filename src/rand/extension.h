// Copyright (c) 2026 Anton Zhiyanov, MIT License
// https://github.com/nalgeon/sqlean

// SQLite extension for generating random numbers.

#ifndef RAND_EXTENSION_H
#define RAND_EXTENSION_H

#include "sqlite3ext.h"

int rand_init(sqlite3* db);

#endif /* RAND_EXTENSION_H */
