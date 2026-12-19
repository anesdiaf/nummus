#include "services/transfer_service.h"

#include "core/date.h"
#include "core/money.h"
#include "repositories/account_repository.h"
#include "repositories/transfer_repository.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool note_is_terminated(const char *note) {
    for (int i = 0; i < TRANSACTION_NOTE_MAX; i++) {
        if (note[i] == '\0') return true;
    }
    return false;
}

repo_status transfer_service_create(database *db, int64_t from_account_id, int64_t to_account_id,
                                    int64_t amount, const char *date, const char *note,
                                    int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (from_account_id <= 0 || to_account_id <= 0) {
        repo_set_error(err, err_cap, "Choose both accounts for the transfer.");
        return REPO_ERR_INVALID;
    }
    if (from_account_id == to_account_id) {
        repo_set_error(err, err_cap, "The source and destination accounts must differ.");
        return REPO_ERR_INVALID;
    }
    if (amount <= 0) {
        repo_set_error(err, err_cap, "The amount must be greater than zero.");
        return REPO_ERR_INVALID;
    }
    if (amount > MONEY_AMOUNT_MAX) {
        repo_set_error(err, err_cap, "The amount is too large.");
        return REPO_ERR_INVALID;
    }
    if (!date || !date_text_is_valid(date)) {
        repo_set_error(err, err_cap, "The date must be a real date in the form YYYY-MM-DD.");
        return REPO_ERR_INVALID;
    }
    const char *safe_note = note ? note : "";
    if (!note_is_terminated(safe_note)) {
        repo_set_error(err, err_cap, "The note is too long (maximum %d characters).", TRANSACTION_NOTE_MAX - 1);
        return REPO_ERR_INVALID;
    }

    account from_acc, to_acc;
    repo_status st = account_get(db, from_account_id, &from_acc, err, err_cap);
    if (st != REPO_OK) {
        if (st == REPO_ERR_NOT_FOUND) {
            repo_set_error(err, err_cap, "The source account does not exist.");
            return REPO_ERR_REFERENCE;
        }
        return st;
    }
    st = account_get(db, to_account_id, &to_acc, err, err_cap);
    if (st != REPO_OK) {
        if (st == REPO_ERR_NOT_FOUND) {
            repo_set_error(err, err_cap, "The destination account does not exist.");
            return REPO_ERR_REFERENCE;
        }
        return st;
    }

    transfer t = { 0 };
    t.from_account_id = from_account_id;
    t.to_account_id = to_account_id;
    t.amount = amount;
    snprintf(t.date, sizeof t.date, "%s", date);
    snprintf(t.note, sizeof t.note, "%s", safe_note);

    /* Atomic: begin, insert, commit. */
    char *msg = NULL;
    if (sqlite3_exec(db->handle, "BEGIN IMMEDIATE;", NULL, NULL, &msg) != SQLITE_OK) {
        repo_set_error(err, err_cap, "Cannot start the transfer: %s", msg ? msg : sqlite3_errmsg(db->handle));
        sqlite3_free(msg);
        return REPO_ERR_DB;
    }
    sqlite3_free(msg);
    msg = NULL;

    int64_t new_id = 0;
    st = transfer_create(db, &t, &new_id, err, err_cap);
    if (st != REPO_OK) {
        sqlite3_exec(db->handle, "ROLLBACK;", NULL, NULL, NULL);
        return st;
    }

    if (sqlite3_exec(db->handle, "COMMIT;", NULL, NULL, &msg) != SQLITE_OK) {
        repo_set_error(err, err_cap, "Cannot commit the transfer: %s", msg ? msg : sqlite3_errmsg(db->handle));
        sqlite3_free(msg);
        sqlite3_exec(db->handle, "ROLLBACK;", NULL, NULL, NULL);
        return REPO_ERR_DB;
    }
    sqlite3_free(msg);

    if (out_id) *out_id = new_id;
    return REPO_OK;
}

repo_status transfer_service_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Transfer not found.");
        return REPO_ERR_NOT_FOUND;
    }
    return transfer_delete(db, id, err, err_cap);
}

repo_status transfer_service_get(database *db, int64_t id, transfer *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Transfer not found.");
        return REPO_ERR_NOT_FOUND;
    }
    return transfer_get(db, id, out, err, err_cap);
}

repo_status transfer_service_list(database *db, transfer **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    return transfer_list(db, out, count, err, err_cap);
}
