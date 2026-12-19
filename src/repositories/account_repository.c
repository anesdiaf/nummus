#include "repositories/account_repository.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool has_text(const char *text) {
    for (; *text; text++) {
        if (*text != ' ' && *text != '\t') return true;
    }
    return false;
}

static repo_status validate_account(const account *in, char *err, size_t err_cap) {
    if (!has_text(in->name)) {
        repo_set_error(err, err_cap, "The account name must not be empty.");
        return REPO_ERR_INVALID;
    }
    if (strlen(in->name) >= ACCOUNT_NAME_MAX) {
        repo_set_error(err, err_cap, "The account name is too long (maximum %d characters).", ACCOUNT_NAME_MAX - 1);
        return REPO_ERR_INVALID;
    }
    if ((int)in->type < (int)ACCOUNT_TYPE_CASH || (int)in->type > (int)ACCOUNT_TYPE_SAVINGS) {
        repo_set_error(err, err_cap, "The account type is not valid.");
        return REPO_ERR_INVALID;
    }
    return REPO_OK;
}

static void read_account(sqlite3_stmt *stmt, account *out) {
    memset(out, 0, sizeof *out);
    out->id = sqlite3_column_int64(stmt, 0);
    const char *name = (const char *)sqlite3_column_text(stmt, 1);
    if (name) snprintf(out->name, sizeof out->name, "%s", name);
    out->type = (account_type)sqlite3_column_int(stmt, 2);
    out->initial_balance = sqlite3_column_int64(stmt, 3);
    out->archived = sqlite3_column_int(stmt, 4) != 0;
}

repo_status account_create(database *db, const account *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    repo_status st = validate_account(in, err, err_cap);
    if (st != REPO_OK) return st;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "INSERT INTO accounts(name, type, initial_balance, archived) VALUES(?, ?, ?, ?);",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_text(stmt, 1, in->name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, (int)in->type);
    sqlite3_bind_int64(stmt, 3, in->initial_balance);
    sqlite3_bind_int(stmt, 4, in->archived ? 1 : 0);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, "An account with that name already exists.", NULL, err, err_cap);
    } else if (out_id) {
        *out_id = sqlite3_last_insert_rowid(db->handle);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status account_get(database *db, int64_t id, account *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, name, type, initial_balance, archived FROM accounts WHERE id = ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status result;
    if (rc == SQLITE_ROW) {
        read_account(stmt, out);
        result = REPO_OK;
    } else if (rc == SQLITE_DONE) {
        repo_set_error(err, err_cap, "Account not found.");
        result = REPO_ERR_NOT_FOUND;
    } else {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status account_update(database *db, const account *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    repo_status st = validate_account(in, err, err_cap);
    if (st != REPO_OK) return st;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "UPDATE accounts SET name = ?, type = ?, initial_balance = ?, archived = ? WHERE id = ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_text(stmt, 1, in->name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, (int)in->type);
    sqlite3_bind_int64(stmt, 3, in->initial_balance);
    sqlite3_bind_int(stmt, 4, in->archived ? 1 : 0);
    sqlite3_bind_int64(stmt, 5, in->id);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, "An account with that name already exists.", NULL, err, err_cap);
    } else if (sqlite3_changes(db->handle) == 0) {
        repo_set_error(err, err_cap, "Account not found.");
        result = REPO_ERR_NOT_FOUND;
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status account_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "DELETE FROM accounts WHERE id = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        /* ON DELETE RESTRICT reports SQLITE_CONSTRAINT_TRIGGER (or FOREIGNKEY). */
        int ext = sqlite3_extended_errcode(db->handle);
        if (ext == SQLITE_CONSTRAINT_FOREIGNKEY || ext == SQLITE_CONSTRAINT_TRIGGER) {
            repo_set_error(err, err_cap, "This account is used by transactions or transfers and cannot be deleted.");
            result = REPO_ERR_CONFLICT;
        } else {
            result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
        }
    } else if (sqlite3_changes(db->handle) == 0) {
        repo_set_error(err, err_cap, "Account not found.");
        result = REPO_ERR_NOT_FOUND;
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status account_list(database *db, account **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, name, type, initial_balance, archived FROM accounts "
                                "ORDER BY name COLLATE NOCASE ASC, id ASC;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    account *items = NULL;
    int used = 0, cap = 0;
    repo_status result = REPO_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (used == cap) {
            int next = cap ? cap * 2 : 8;
            account *grown = realloc(items, (size_t)next * sizeof *items);
            if (!grown) {
                repo_set_error(err, err_cap, "Not enough memory to list accounts.");
                result = REPO_ERR_ALLOC;
                break;
            }
            items = grown;
            cap = next;
        }
        read_account(stmt, &items[used]);
        used++;
    }
    if (result == REPO_OK && rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);

    if (result != REPO_OK) {
        free(items);
        return result;
    }
    *out = items;
    *count = used;
    return REPO_OK;
}

void account_list_free(account *items) {
    free(items);
}

repo_status account_transaction_count(database *db, int64_t account_id, int *out_count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out_count || account_id <= 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "SELECT COUNT(*) FROM transactions WHERE account_id = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, account_id);
    rc = sqlite3_step(stmt);
    repo_status result;
    if (rc == SQLITE_ROW) {
        *out_count = sqlite3_column_int(stmt, 0);
        result = REPO_OK;
    } else {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);
    return result;
}
