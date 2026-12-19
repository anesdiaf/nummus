#ifndef NUMMUS_REPOSITORY_H
#define NUMMUS_REPOSITORY_H

#include "database/database.h"

#include <stddef.h>

/* Result codes shared by all repositories. */
typedef enum repo_status {
    REPO_OK = 0,
    REPO_ERR_INVALID,    /* caller supplied bad data */
    REPO_ERR_NOT_FOUND,  /* record does not exist */
    REPO_ERR_CONFLICT,   /* duplicate value, or record is still in use */
    REPO_ERR_REFERENCE,  /* referenced account or category does not exist */
    REPO_ERR_CONSTRAINT, /* another database rule was broken */
    REPO_ERR_DB,         /* SQLite failure that is not a rule violation */
    REPO_ERR_ALLOC,      /* out of memory */
    REPO_ERR_OVERFLOW    /* a money calculation would overflow int64_t */
} repo_status;

/* Writes a formatted message into err when there is room. */
void repo_set_error(char *err, size_t cap, const char *fmt, ...);

/* Turns a failed SQLite result into a repo_status and a readable message.
 * conflict_msg is used for unique or delete-restrict conflicts, and
 * reference_msg for foreign-key failures. Both may be NULL for defaults. */
repo_status repo_status_from_sqlite(sqlite3 *handle, int rc,
                                    const char *conflict_msg,
                                    const char *reference_msg,
                                    char *err, size_t err_cap);

#endif /* NUMMUS_REPOSITORY_H */
