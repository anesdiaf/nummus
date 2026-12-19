#include "repositories/category_repository.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool has_text(const char *text) {
    for (; *text; text++) {
        if (*text != ' ' && *text != '\t') return true;
    }
    return false;
}

static repo_status validate_category(const category *in, char *err, size_t err_cap) {
    if (!has_text(in->name)) {
        repo_set_error(err, err_cap, "The category name must not be empty.");
        return REPO_ERR_INVALID;
    }
    if (strlen(in->name) >= CATEGORY_NAME_MAX) {
        repo_set_error(err, err_cap, "The category name is too long (maximum %d characters).", CATEGORY_NAME_MAX - 1);
        return REPO_ERR_INVALID;
    }
    if ((int)in->kind != (int)CATEGORY_KIND_INCOME && (int)in->kind != (int)CATEGORY_KIND_EXPENSE) {
        repo_set_error(err, err_cap, "The category kind is not valid.");
        return REPO_ERR_INVALID;
    }
    return REPO_OK;
}

static void read_category(sqlite3_stmt *stmt, category *out) {
    memset(out, 0, sizeof *out);
    out->id = sqlite3_column_int64(stmt, 0);
    const char *name = (const char *)sqlite3_column_text(stmt, 1);
    if (name) snprintf(out->name, sizeof out->name, "%s", name);
    out->kind = (category_kind)sqlite3_column_int(stmt, 2);
    out->archived = sqlite3_column_int(stmt, 3) != 0;
}

repo_status category_create(database *db, const category *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    repo_status st = validate_category(in, err, err_cap);
    if (st != REPO_OK) return st;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "INSERT INTO categories(name, kind, archived) VALUES(?, ?, ?);",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_text(stmt, 1, in->name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, (int)in->kind);
    sqlite3_bind_int(stmt, 3, in->archived ? 1 : 0);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc,
                                         "A category with that name already exists for this kind.", NULL, err, err_cap);
    } else if (out_id) {
        *out_id = sqlite3_last_insert_rowid(db->handle);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status category_get(database *db, int64_t id, category *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, name, kind, archived FROM categories WHERE id = ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status result;
    if (rc == SQLITE_ROW) {
        read_category(stmt, out);
        result = REPO_OK;
    } else if (rc == SQLITE_DONE) {
        repo_set_error(err, err_cap, "Category not found.");
        result = REPO_ERR_NOT_FOUND;
    } else {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status category_update(database *db, const category *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    repo_status st = validate_category(in, err, err_cap);
    if (st != REPO_OK) return st;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "UPDATE categories SET name = ?, kind = ?, archived = ? WHERE id = ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_text(stmt, 1, in->name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, (int)in->kind);
    sqlite3_bind_int(stmt, 3, in->archived ? 1 : 0);
    sqlite3_bind_int64(stmt, 4, in->id);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc,
                                         "A category with that name already exists for this kind.", NULL, err, err_cap);
    } else if (sqlite3_changes(db->handle) == 0) {
        repo_set_error(err, err_cap, "Category not found.");
        result = REPO_ERR_NOT_FOUND;
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status category_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "DELETE FROM categories WHERE id = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        /* ON DELETE RESTRICT reports SQLITE_CONSTRAINT_TRIGGER (or FOREIGNKEY). */
        int ext = sqlite3_extended_errcode(db->handle);
        if (ext == SQLITE_CONSTRAINT_FOREIGNKEY || ext == SQLITE_CONSTRAINT_TRIGGER) {
            repo_set_error(err, err_cap, "This category is used by transactions and cannot be deleted.");
            result = REPO_ERR_CONFLICT;
        } else {
            result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
        }
    } else if (sqlite3_changes(db->handle) == 0) {
        repo_set_error(err, err_cap, "Category not found.");
        result = REPO_ERR_NOT_FOUND;
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status category_list(database *db, category **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, name, kind, archived FROM categories "
                                "ORDER BY kind ASC, name COLLATE NOCASE ASC, id ASC;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    category *items = NULL;
    int used = 0, cap = 0;
    repo_status result = REPO_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (used == cap) {
            int next = cap ? cap * 2 : 16;
            category *grown = realloc(items, (size_t)next * sizeof *items);
            if (!grown) {
                repo_set_error(err, err_cap, "Not enough memory to list categories.");
                result = REPO_ERR_ALLOC;
                break;
            }
            items = grown;
            cap = next;
        }
        read_category(stmt, &items[used]);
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

void category_list_free(category *items) {
    free(items);
}

repo_status category_transaction_count(database *db, int64_t category_id, int *out_count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out_count || category_id <= 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "SELECT COUNT(*) FROM transactions WHERE category_id = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, category_id);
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
