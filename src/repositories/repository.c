#include "repositories/repository.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void repo_set_error(char *err, size_t cap, const char *fmt, ...) {
    if (!err || cap == 0) return;
    va_list args;
    va_start(args, fmt);
    vsnprintf(err, cap, fmt, args);
    va_end(args);
}

repo_status repo_status_from_sqlite(sqlite3 *handle, int rc,
                                    const char *conflict_msg,
                                    const char *reference_msg,
                                    char *err, size_t err_cap) {
    int ext = sqlite3_extended_errcode(handle);
    if (ext == SQLITE_CONSTRAINT_UNIQUE || ext == SQLITE_CONSTRAINT_PRIMARYKEY) {
        repo_set_error(err, err_cap, "%s", conflict_msg ? conflict_msg : "A record with the same value already exists.");
        return REPO_ERR_CONFLICT;
    }
    if (ext == SQLITE_CONSTRAINT_FOREIGNKEY) {
        repo_set_error(err, err_cap, "%s", reference_msg ? reference_msg : "A referenced record does not exist.");
        return REPO_ERR_REFERENCE;
    }
    if (rc == SQLITE_CONSTRAINT) {
        repo_set_error(err, err_cap, "The record breaks a database rule: %s", sqlite3_errmsg(handle));
        return REPO_ERR_CONSTRAINT;
    }
    /* SQLite reports integer overflow in SUM() as a plain error. */
    if (rc == SQLITE_ERROR && strstr(sqlite3_errmsg(handle), "integer overflow") != NULL) {
        repo_set_error(err, err_cap, "The total is too large to calculate.");
        return REPO_ERR_OVERFLOW;
    }
    repo_set_error(err, err_cap, "Database error: %s", sqlite3_errmsg(handle));
    return REPO_ERR_DB;
}
