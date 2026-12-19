#include "repositories/transfer_repository.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool valid_date_text(const char *date) {
    if (!date || strlen(date) != 10) return false;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (date[i] != '-') return false;
        } else if (date[i] < '0' || date[i] > '9') {
            return false;
        }
    }
    int month = (date[5] - '0') * 10 + (date[6] - '0');
    int day = (date[8] - '0') * 10 + (date[9] - '0');
    return month >= 1 && month <= 12 && day >= 1 && day <= 31;
}

static void read_transfer(sqlite3_stmt *stmt, transfer *out) {
    memset(out, 0, sizeof *out);
    out->id = sqlite3_column_int64(stmt, 0);
    out->from_account_id = sqlite3_column_int64(stmt, 1);
    out->to_account_id = sqlite3_column_int64(stmt, 2);
    out->amount = sqlite3_column_int64(stmt, 3);
    const char *date = (const char *)sqlite3_column_text(stmt, 4);
    if (date) snprintf(out->date, sizeof out->date, "%s", date);
    const char *note = (const char *)sqlite3_column_text(stmt, 5);
    if (note) snprintf(out->note, sizeof out->note, "%s", note);
}

repo_status transfer_create(database *db, const transfer *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (in->from_account_id <= 0 || in->to_account_id <= 0) {
        repo_set_error(err, err_cap, "Choose both accounts for the transfer.");
        return REPO_ERR_INVALID;
    }
    if (in->from_account_id == in->to_account_id) {
        repo_set_error(err, err_cap, "The source and destination accounts must differ.");
        return REPO_ERR_INVALID;
    }
    if (in->amount <= 0) {
        repo_set_error(err, err_cap, "The amount must be greater than zero.");
        return REPO_ERR_INVALID;
    }
    if (!valid_date_text(in->date)) {
        repo_set_error(err, err_cap, "The date must be in the form YYYY-MM-DD.");
        return REPO_ERR_INVALID;
    }
    if (strlen(in->note) >= TRANSACTION_NOTE_MAX) {
        repo_set_error(err, err_cap, "The note is too long (maximum %d characters).", TRANSACTION_NOTE_MAX - 1);
        return REPO_ERR_INVALID;
    }

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "INSERT INTO transfers(from_account_id, to_account_id, amount, date, note) "
                                "VALUES(?, ?, ?, ?, ?);",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, in->from_account_id);
    sqlite3_bind_int64(stmt, 2, in->to_account_id);
    sqlite3_bind_int64(stmt, 3, in->amount);
    sqlite3_bind_text(stmt, 4, in->date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, in->note, -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, NULL,
                                         "The source or destination account does not exist.", err, err_cap);
    } else if (out_id) {
        *out_id = sqlite3_last_insert_rowid(db->handle);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status transfer_get(database *db, int64_t id, transfer *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, from_account_id, to_account_id, amount, date, note "
                                "FROM transfers WHERE id = ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status result;
    if (rc == SQLITE_ROW) {
        read_transfer(stmt, out);
        result = REPO_OK;
    } else if (rc == SQLITE_DONE) {
        repo_set_error(err, err_cap, "Transfer not found.");
        result = REPO_ERR_NOT_FOUND;
    } else {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status transfer_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Transfer not found.");
        return REPO_ERR_NOT_FOUND;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "DELETE FROM transfers WHERE id = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    } else if (sqlite3_changes(db->handle) == 0) {
        repo_set_error(err, err_cap, "Transfer not found.");
        result = REPO_ERR_NOT_FOUND;
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status transfer_list(database *db, transfer **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, from_account_id, to_account_id, amount, date, note "
                                "FROM transfers ORDER BY date DESC, id DESC;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    transfer *items = NULL;
    int used = 0, cap = 0;
    repo_status result = REPO_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (used == cap) {
            int next = cap ? cap * 2 : 16;
            transfer *grown = realloc(items, (size_t)next * sizeof *items);
            if (!grown) {
                repo_set_error(err, err_cap, "Not enough memory to list transfers.");
                result = REPO_ERR_ALLOC;
                break;
            }
            items = grown;
            cap = next;
        }
        read_transfer(stmt, &items[used]);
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

void transfer_list_free(transfer *items) {
    free(items);
}

repo_status transfer_totals_by_account(database *db, int64_t account_id,
                                       int64_t *out_incoming, int64_t *out_outgoing,
                                       char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out_incoming || !out_outgoing || account_id <= 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out_incoming = 0;
    *out_outgoing = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT COALESCE(SUM(CASE WHEN to_account_id = ? THEN amount ELSE 0 END), 0), "
                                "       COALESCE(SUM(CASE WHEN from_account_id = ? THEN amount ELSE 0 END), 0) "
                                "FROM transfers WHERE to_account_id = ? OR from_account_id = ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, account_id);
    sqlite3_bind_int64(stmt, 2, account_id);
    sqlite3_bind_int64(stmt, 3, account_id);
    sqlite3_bind_int64(stmt, 4, account_id);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc == SQLITE_ROW) {
        *out_incoming = sqlite3_column_int64(stmt, 0);
        *out_outgoing = sqlite3_column_int64(stmt, 1);
    } else if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status transfer_totals_before(database *db, int64_t account_id, const char *before_date,
                                   int64_t *out_incoming, int64_t *out_outgoing,
                                   char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !before_date || !out_incoming || !out_outgoing || account_id <= 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (!valid_date_text(before_date)) {
        repo_set_error(err, err_cap, "The date must be in the form YYYY-MM-DD.");
        return REPO_ERR_INVALID;
    }
    *out_incoming = 0;
    *out_outgoing = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT COALESCE(SUM(CASE WHEN to_account_id = ? THEN amount ELSE 0 END), 0), "
                                "       COALESCE(SUM(CASE WHEN from_account_id = ? THEN amount ELSE 0 END), 0) "
                                "FROM transfers WHERE date < ? AND (to_account_id = ? OR from_account_id = ?);",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, account_id);
    sqlite3_bind_int64(stmt, 2, account_id);
    sqlite3_bind_text(stmt, 3, before_date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, account_id);
    sqlite3_bind_int64(stmt, 5, account_id);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc == SQLITE_ROW) {
        *out_incoming = sqlite3_column_int64(stmt, 0);
        *out_outgoing = sqlite3_column_int64(stmt, 1);
    } else if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status transfer_daily_totals(database *db, int64_t account_id, const char *from_date,
                                  const char *to_date, day_totals **out, int *count,
                                  char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !from_date || !to_date || !out || !count || account_id <= 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;
    if (!valid_date_text(from_date) || !valid_date_text(to_date)) {
        repo_set_error(err, err_cap, "The date must be in the form YYYY-MM-DD.");
        return REPO_ERR_INVALID;
    }

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT date, "
                                "COALESCE(SUM(CASE WHEN to_account_id = ? THEN amount ELSE 0 END), 0), "
                                "COALESCE(SUM(CASE WHEN from_account_id = ? THEN amount ELSE 0 END), 0) "
                                "FROM transfers WHERE (to_account_id = ? OR from_account_id = ?) "
                                "AND date >= ? AND date <= ? GROUP BY date ORDER BY date ASC;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, account_id);
    sqlite3_bind_int64(stmt, 2, account_id);
    sqlite3_bind_int64(stmt, 3, account_id);
    sqlite3_bind_int64(stmt, 4, account_id);
    sqlite3_bind_text(stmt, 5, from_date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, to_date, -1, SQLITE_TRANSIENT);

    day_totals *items = NULL;
    int used = 0, cap = 0;
    repo_status result = REPO_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (used == cap) {
            int next = cap ? cap * 2 : 16;
            day_totals *grown = realloc(items, (size_t)next * sizeof *items);
            if (!grown) {
                repo_set_error(err, err_cap, "Not enough memory to load transfer totals.");
                result = REPO_ERR_ALLOC;
                break;
            }
            items = grown;
            cap = next;
        }
        memset(&items[used], 0, sizeof items[used]);
        const char *date = (const char *)sqlite3_column_text(stmt, 0);
        if (date) snprintf(items[used].date, sizeof items[used].date, "%s", date);
        items[used].income = sqlite3_column_int64(stmt, 1);   /* incoming */
        items[used].expense = sqlite3_column_int64(stmt, 2);  /* outgoing */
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
