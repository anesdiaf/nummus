#include "repositories/transaction_repository.h"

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

static repo_status validate_transaction(const transaction *in, char *err, size_t err_cap) {
    if (in->type != TRANSACTION_TYPE_INCOME && in->type != TRANSACTION_TYPE_EXPENSE) {
        repo_set_error(err, err_cap, "The transaction type is not valid.");
        return REPO_ERR_INVALID;
    }
    if (in->amount <= 0) {
        repo_set_error(err, err_cap, "The amount must be greater than zero.");
        return REPO_ERR_INVALID;
    }
    if (in->account_id <= 0) {
        repo_set_error(err, err_cap, "Choose an account for the transaction.");
        return REPO_ERR_INVALID;
    }
    if (in->category_id < 0) {
        repo_set_error(err, err_cap, "The category is not valid.");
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
    return REPO_OK;
}

static void bind_category(sqlite3_stmt *stmt, int index, int64_t category_id) {
    if (category_id == TRANSACTION_NO_CATEGORY) {
        sqlite3_bind_null(stmt, index);
    } else {
        sqlite3_bind_int64(stmt, index, category_id);
    }
}

static void read_transaction(sqlite3_stmt *stmt, transaction *out) {
    memset(out, 0, sizeof *out);
    out->id = sqlite3_column_int64(stmt, 0);
    out->type = (transaction_type)sqlite3_column_int(stmt, 1);
    out->amount = sqlite3_column_int64(stmt, 2);
    out->account_id = sqlite3_column_int64(stmt, 3);
    out->category_id = sqlite3_column_type(stmt, 4) == SQLITE_NULL ? TRANSACTION_NO_CATEGORY
                                                                   : sqlite3_column_int64(stmt, 4);
    const char *date = (const char *)sqlite3_column_text(stmt, 5);
    if (date) snprintf(out->date, sizeof out->date, "%s", date);
    const char *note = (const char *)sqlite3_column_text(stmt, 6);
    if (note) snprintf(out->note, sizeof out->note, "%s", note);
}

repo_status transaction_create(database *db, const transaction *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    repo_status st = validate_transaction(in, err, err_cap);
    if (st != REPO_OK) return st;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "INSERT INTO transactions(type, amount, account_id, category_id, date, note) "
                                "VALUES(?, ?, ?, ?, ?, ?);",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int(stmt, 1, (int)in->type);
    sqlite3_bind_int64(stmt, 2, in->amount);
    sqlite3_bind_int64(stmt, 3, in->account_id);
    bind_category(stmt, 4, in->category_id);
    sqlite3_bind_text(stmt, 5, in->date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, in->note, -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, NULL,
                                         "The account or category does not exist.", err, err_cap);
    } else if (out_id) {
        *out_id = sqlite3_last_insert_rowid(db->handle);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status transaction_get(database *db, int64_t id, transaction *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, type, amount, account_id, category_id, date, note "
                                "FROM transactions WHERE id = ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status result;
    if (rc == SQLITE_ROW) {
        read_transaction(stmt, out);
        result = REPO_OK;
    } else if (rc == SQLITE_DONE) {
        repo_set_error(err, err_cap, "Transaction not found.");
        result = REPO_ERR_NOT_FOUND;
    } else {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status transaction_update(database *db, const transaction *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    repo_status st = validate_transaction(in, err, err_cap);
    if (st != REPO_OK) return st;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "UPDATE transactions SET type = ?, amount = ?, account_id = ?, category_id = ?, "
                                "date = ?, note = ? WHERE id = ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int(stmt, 1, (int)in->type);
    sqlite3_bind_int64(stmt, 2, in->amount);
    sqlite3_bind_int64(stmt, 3, in->account_id);
    bind_category(stmt, 4, in->category_id);
    sqlite3_bind_text(stmt, 5, in->date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, in->note, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 7, in->id);

    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, NULL,
                                         "The account or category does not exist.", err, err_cap);
    } else if (sqlite3_changes(db->handle) == 0) {
        repo_set_error(err, err_cap, "Transaction not found.");
        result = REPO_ERR_NOT_FOUND;
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status transaction_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "DELETE FROM transactions WHERE id = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status result = REPO_OK;
    if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    } else if (sqlite3_changes(db->handle) == 0) {
        repo_set_error(err, err_cap, "Transaction not found.");
        result = REPO_ERR_NOT_FOUND;
    }
    sqlite3_finalize(stmt);
    return result;
}

/* Steps through a transaction query and stores every row. */
static repo_status collect_transactions(sqlite3 *handle, sqlite3_stmt *stmt, transaction **out, int *count,
                                        char *err, size_t err_cap) {
    transaction *items = NULL;
    int used = 0, cap = 0;
    repo_status result = REPO_OK;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (used == cap) {
            int next = cap ? cap * 2 : 16;
            transaction *grown = realloc(items, (size_t)next * sizeof *items);
            if (!grown) {
                repo_set_error(err, err_cap, "Not enough memory to list transactions.");
                result = REPO_ERR_ALLOC;
                break;
            }
            items = grown;
            cap = next;
        }
        read_transaction(stmt, &items[used]);
        used++;
    }
    if (result == REPO_OK && rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(handle, rc, NULL, NULL, err, err_cap);
    }
    if (result != REPO_OK) {
        free(items);
        return result;
    }
    *out = items;
    *count = used;
    return REPO_OK;
}

repo_status transaction_list(database *db, transaction **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, type, amount, account_id, category_id, date, note "
                                "FROM transactions ORDER BY date DESC, id DESC;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    repo_status result = collect_transactions(db->handle, stmt, out, count, err, err_cap);
    sqlite3_finalize(stmt);
    return result;
}

repo_status transaction_list_recent(database *db, int limit, transaction **out, int *count,
                                    char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count || limit <= 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT id, type, amount, account_id, category_id, date, note "
                                "FROM transactions ORDER BY date DESC, id DESC LIMIT ?;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int(stmt, 1, limit);
    repo_status result = collect_transactions(db->handle, stmt, out, count, err, err_cap);
    sqlite3_finalize(stmt);
    return result;
}

void transaction_list_free(transaction *items) {
    free(items);
}

/* Reads (type, sum) rows into income and expense totals. */
static repo_status read_totals(sqlite3 *handle, sqlite3_stmt *stmt,
                               int64_t *out_income, int64_t *out_expense,
                               char *err, size_t err_cap) {
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        int type = sqlite3_column_int(stmt, 0);
        int64_t sum = sqlite3_column_int64(stmt, 1);
        if (type == (int)TRANSACTION_TYPE_INCOME) {
            *out_income = sum;
        } else if (type == (int)TRANSACTION_TYPE_EXPENSE) {
            *out_expense = sum;
        }
    }
    if (rc != SQLITE_DONE) return repo_status_from_sqlite(handle, rc, NULL, NULL, err, err_cap);
    return REPO_OK;
}

repo_status transaction_totals_by_account(database *db, int64_t account_id,
                                          int64_t *out_income, int64_t *out_expense,
                                          char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out_income || !out_expense || account_id <= 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out_income = 0;
    *out_expense = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT type, COALESCE(SUM(amount), 0) FROM transactions "
                                "WHERE account_id = ? GROUP BY type;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int64(stmt, 1, account_id);
    repo_status result = read_totals(db->handle, stmt, out_income, out_expense, err, err_cap);
    sqlite3_finalize(stmt);
    return result;
}

repo_status transaction_totals_by_period(database *db, const char *from_date, const char *to_date,
                                         int64_t *out_income, int64_t *out_expense,
                                         char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !from_date || !to_date || !out_income || !out_expense) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out_income = 0;
    *out_expense = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT type, COALESCE(SUM(amount), 0) FROM transactions "
                                "WHERE date >= ? AND date <= ? GROUP BY type;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_text(stmt, 1, from_date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, to_date, -1, SQLITE_TRANSIENT);
    repo_status result = read_totals(db->handle, stmt, out_income, out_expense, err, err_cap);
    sqlite3_finalize(stmt);
    return result;
}

repo_status transaction_expense_by_category(database *db, const char *from_date, const char *to_date,
                                            category_spending **out, int *count,
                                            char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !from_date || !to_date || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT category_id, COALESCE(SUM(amount), 0) FROM transactions "
                                "WHERE type = ? AND date >= ? AND date <= ? "
                                "GROUP BY category_id ORDER BY SUM(amount) DESC, category_id ASC;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int(stmt, 1, (int)TRANSACTION_TYPE_EXPENSE);
    sqlite3_bind_text(stmt, 2, from_date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, to_date, -1, SQLITE_TRANSIENT);

    category_spending *items = NULL;
    int used = 0, cap = 0;
    repo_status result = REPO_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (used == cap) {
            int next = cap ? cap * 2 : 8;
            category_spending *grown = realloc(items, (size_t)next * sizeof *items);
            if (!grown) {
                repo_set_error(err, err_cap, "Not enough memory to load spending by category.");
                result = REPO_ERR_ALLOC;
                break;
            }
            items = grown;
            cap = next;
        }
        items[used].category_id = sqlite3_column_type(stmt, 0) == SQLITE_NULL ? TRANSACTION_NO_CATEGORY
                                                                              : sqlite3_column_int64(stmt, 0);
        items[used].amount = sqlite3_column_int64(stmt, 1);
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

void category_spending_free(category_spending *items) {
    free(items);
}

repo_status transaction_date_bounds(database *db, char *out_earliest, size_t earliest_cap,
                                    char *out_latest, size_t latest_cap, bool *out_has_any,
                                    char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (out_earliest && earliest_cap > 0) out_earliest[0] = '\0';
    if (out_latest && latest_cap > 0) out_latest[0] = '\0';
    if (out_has_any) *out_has_any = false;
    if (!db || !db->handle || !out_earliest || !out_latest || !out_has_any || earliest_cap == 0 || latest_cap == 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "SELECT MIN(date), MAX(date) FROM transactions;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    repo_status result = REPO_OK;
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        if (sqlite3_column_type(stmt, 0) != SQLITE_NULL) {
            const char *lo = (const char *)sqlite3_column_text(stmt, 0);
            const char *hi = (const char *)sqlite3_column_text(stmt, 1);
            snprintf(out_earliest, earliest_cap, "%s", lo ? lo : "");
            snprintf(out_latest, latest_cap, "%s", hi ? hi : "");
            *out_has_any = true;
        }
    } else if (rc != SQLITE_DONE) {
        result = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);
    return result;
}

repo_status transaction_monthly_totals(database *db, month_totals **out, int *count,
                                       char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;

    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "SELECT CAST(substr(date, 1, 4) AS INTEGER), CAST(substr(date, 6, 2) AS INTEGER), "
                                "COALESCE(SUM(CASE WHEN type = ? THEN amount ELSE 0 END), 0), "
                                "COALESCE(SUM(CASE WHEN type = ? THEN amount ELSE 0 END), 0) "
                                "FROM transactions GROUP BY substr(date, 1, 7) ORDER BY substr(date, 1, 7) ASC;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int(stmt, 1, (int)TRANSACTION_TYPE_INCOME);
    sqlite3_bind_int(stmt, 2, (int)TRANSACTION_TYPE_EXPENSE);

    month_totals *items = NULL;
    int used = 0, cap = 0;
    repo_status result = REPO_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (used == cap) {
            int next = cap ? cap * 2 : 8;
            month_totals *grown = realloc(items, (size_t)next * sizeof *items);
            if (!grown) {
                repo_set_error(err, err_cap, "Not enough memory to load the monthly totals.");
                result = REPO_ERR_ALLOC;
                break;
            }
            items = grown;
            cap = next;
        }
        items[used].year = sqlite3_column_int(stmt, 0);
        items[used].month = sqlite3_column_int(stmt, 1);
        items[used].income = sqlite3_column_int64(stmt, 2);
        items[used].expense = sqlite3_column_int64(stmt, 3);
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

void month_totals_free(month_totals *items) {
    free(items);
}

repo_status transaction_daily_totals(database *db, int64_t account_id, const char *from_date,
                                     const char *to_date, day_totals **out, int *count,
                                     char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !from_date || !to_date || !out || !count || account_id < 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;

    /* Separate statements keep the account index usable when one account is asked for. */
    const char *sql = account_id > 0
                          ? "SELECT date, "
                            "COALESCE(SUM(CASE WHEN type = ? THEN amount ELSE 0 END), 0), "
                            "COALESCE(SUM(CASE WHEN type = ? THEN amount ELSE 0 END), 0) "
                            "FROM transactions WHERE account_id = ? AND date >= ? AND date <= ? "
                            "GROUP BY date ORDER BY date ASC;"
                          : "SELECT date, "
                            "COALESCE(SUM(CASE WHEN type = ? THEN amount ELSE 0 END), 0), "
                            "COALESCE(SUM(CASE WHEN type = ? THEN amount ELSE 0 END), 0) "
                            "FROM transactions WHERE date >= ? AND date <= ? "
                            "GROUP BY date ORDER BY date ASC;";
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    sqlite3_bind_int(stmt, 1, (int)TRANSACTION_TYPE_INCOME);
    sqlite3_bind_int(stmt, 2, (int)TRANSACTION_TYPE_EXPENSE);
    if (account_id > 0) {
        sqlite3_bind_int64(stmt, 3, account_id);
        sqlite3_bind_text(stmt, 4, from_date, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 5, to_date, -1, SQLITE_TRANSIENT);
    } else {
        sqlite3_bind_text(stmt, 3, from_date, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, to_date, -1, SQLITE_TRANSIENT);
    }

    day_totals *items = NULL;
    int used = 0, cap = 0;
    repo_status result = REPO_OK;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (used == cap) {
            int next = cap ? cap * 2 : 16;
            day_totals *grown = realloc(items, (size_t)next * sizeof *items);
            if (!grown) {
                repo_set_error(err, err_cap, "Not enough memory to load the daily totals.");
                result = REPO_ERR_ALLOC;
                break;
            }
            items = grown;
            cap = next;
        }
        memset(&items[used], 0, sizeof items[used]);
        const char *date = (const char *)sqlite3_column_text(stmt, 0);
        if (date) snprintf(items[used].date, sizeof items[used].date, "%s", date);
        items[used].income = sqlite3_column_int64(stmt, 1);
        items[used].expense = sqlite3_column_int64(stmt, 2);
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

void day_totals_free(day_totals *items) {
    free(items);
}

repo_status transaction_totals_before(database *db, int64_t account_id, const char *before_date,
                                      int64_t *out_income, int64_t *out_expense,
                                      char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !before_date || !out_income || !out_expense || account_id < 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out_income = 0;
    *out_expense = 0;

    const char *sql = account_id > 0
                          ? "SELECT type, COALESCE(SUM(amount), 0) FROM transactions "
                            "WHERE account_id = ? AND date < ? GROUP BY type;"
                          : "SELECT type, COALESCE(SUM(amount), 0) FROM transactions "
                            "WHERE date < ? GROUP BY type;";
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);

    if (account_id > 0) {
        sqlite3_bind_int64(stmt, 1, account_id);
        sqlite3_bind_text(stmt, 2, before_date, -1, SQLITE_TRANSIENT);
    } else {
        sqlite3_bind_text(stmt, 1, before_date, -1, SQLITE_TRANSIENT);
    }
    repo_status result = read_totals(db->handle, stmt, out_income, out_expense, err, err_cap);
    sqlite3_finalize(stmt);
    return result;
}
