#include "repositories/budget_repository.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void read_budget(sqlite3_stmt *stmt, budget *out) {
    memset(out, 0, sizeof *out);
    out->id = sqlite3_column_int64(stmt, 0);
    out->year = sqlite3_column_int(stmt, 1);
    out->month = sqlite3_column_int(stmt, 2);
    out->category_id = sqlite3_column_type(stmt, 3) == SQLITE_NULL ? 0 : sqlite3_column_int64(stmt, 3);
    out->amount = sqlite3_column_int64(stmt, 4);
}

repo_status budget_create(database *db, const budget *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (in->year < 1 || in->year > 9999 || in->month < 1 || in->month > 12) {
        repo_set_error(err, err_cap, "The budget period is not valid.");
        return REPO_ERR_INVALID;
    }
    if (in->amount <= 0) {
        repo_set_error(err, err_cap, "The budget amount must be greater than zero.");
        return REPO_ERR_INVALID;
    }
    if (in->category_id < 0) {
        repo_set_error(err, err_cap, "The category is not valid.");
        return REPO_ERR_INVALID;
    }

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "INSERT INTO budgets(year, month, category_id, amount) VALUES(?, ?, ?, ?);",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int(stmt, 1, in->year);
    sqlite3_bind_int(stmt, 2, in->month);
    if (in->category_id == 0) sqlite3_bind_null(stmt, 3);
    else sqlite3_bind_int64(stmt, 3, in->category_id);
    sqlite3_bind_int64(stmt, 4, in->amount);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        int ext = sqlite3_extended_errcode(db->handle);
        if (ext == SQLITE_CONSTRAINT_UNIQUE) {
            repo_set_error(err, err_cap, "A budget for this period and category already exists.");
            result = REPO_ERR_CONFLICT;
        } else if (ext == SQLITE_CONSTRAINT_FOREIGNKEY) {
            repo_set_error(err, err_cap, "The category does not exist.");
            result = REPO_ERR_REFERENCE;
        } else {
            result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
        }
    } else if (out_id) {
        *out_id = sqlite3_last_insert_rowid(db->handle);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status budget_get(database *db, int64_t id, budget *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, year, month, category_id, amount FROM budgets WHERE id = ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status result;
    if (rc == SQLITE_ROW) {
        read_budget(stmt, out);
        result = REPO_OK;
    } else if (rc == SQLITE_DONE) {
        repo_set_error(err, err_cap, "Budget not found.");
        result = REPO_ERR_NOT_FOUND;
    } else {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status budget_update(database *db, const budget *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (in->id <= 0) {
        repo_set_error(err, err_cap, "Budget not found.");
        return REPO_ERR_NOT_FOUND;
    }
    if (in->year < 1 || in->year > 9999 || in->month < 1 || in->month > 12) {
        repo_set_error(err, err_cap, "The budget period is not valid.");
        return REPO_ERR_INVALID;
    }
    if (in->amount <= 0) {
        repo_set_error(err, err_cap, "The budget amount must be greater than zero.");
        return REPO_ERR_INVALID;
    }
    if (in->category_id < 0) {
        repo_set_error(err, err_cap, "The category is not valid.");
        return REPO_ERR_INVALID;
    }

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "UPDATE budgets SET year = ?, month = ?, category_id = ?, amount = ? WHERE id = ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int(stmt, 1, in->year);
    sqlite3_bind_int(stmt, 2, in->month);
    if (in->category_id == 0) sqlite3_bind_null(stmt, 3);
    else sqlite3_bind_int64(stmt, 3, in->category_id);
    sqlite3_bind_int64(stmt, 4, in->amount);
    sqlite3_bind_int64(stmt, 5, in->id);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        int ext = sqlite3_extended_errcode(db->handle);
        if (ext == SQLITE_CONSTRAINT_UNIQUE) {
            repo_set_error(err, err_cap, "A budget for this period and category already exists.");
            result = REPO_ERR_CONFLICT;
        } else if (ext == SQLITE_CONSTRAINT_FOREIGNKEY) {
            repo_set_error(err, err_cap, "The category does not exist.");
            result = REPO_ERR_REFERENCE;
        } else {
            result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
        }
    } else if (sqlite3_changes(db->handle) == 0) {
        repo_set_error(err, err_cap, "Budget not found.");
        result = REPO_ERR_NOT_FOUND;
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status budget_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "DELETE FROM budgets WHERE id = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    } else if (sqlite3_changes(db->handle) == 0) {
        repo_set_error(err, err_cap, "Budget not found.");
        result = REPO_ERR_NOT_FOUND;
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status budget_list(database *db, budget **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, year, month, category_id, amount FROM budgets "
                                "ORDER BY year DESC, month DESC, COALESCE(category_id, 0) ASC, id ASC;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    budget *items = NULL;
    int used = 0, cap = 0;
    repo_status result = REPO_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (used == cap) {
            int next = cap ? cap * 2 : 8;
            budget *grown = realloc(items, (size_t)next * sizeof *items);
            if (!grown) {
                repo_set_error(err, err_cap, "Not enough memory to list budgets.");
                result = REPO_ERR_ALLOC;
                break;
            }
            items = grown;
            cap = next;
        }
        read_budget(stmt, &items[used]);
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

void budget_list_free(budget *items) {
    free(items);
}