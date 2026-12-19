#include "services/account_service.h"

#include "core/money.h"
#include "repositories/account_repository.h"

#include <string.h>

/* Validates the fields that do not need the database. */
static repo_status validate_input(const account *in, char *err, size_t err_cap) {
    bool has_text = false;
    bool terminated = false;
    for (int i = 0; i < ACCOUNT_NAME_MAX; i++) {
        if (in->name[i] == '\0') {
            terminated = true;
            break;
        }
        if (in->name[i] != ' ' && in->name[i] != '\t') has_text = true;
    }
    if (!terminated) {
        repo_set_error(err, err_cap, "The account name is too long (maximum %d characters).", ACCOUNT_NAME_MAX - 1);
        return REPO_ERR_INVALID;
    }
    if (!has_text) {
        repo_set_error(err, err_cap, "Enter an account name.");
        return REPO_ERR_INVALID;
    }
    if ((int)in->type < (int)ACCOUNT_TYPE_CASH || (int)in->type > (int)ACCOUNT_TYPE_SAVINGS) {
        repo_set_error(err, err_cap, "The account type is not valid.");
        return REPO_ERR_INVALID;
    }
    if (in->initial_balance < -MONEY_AMOUNT_MAX || in->initial_balance > MONEY_AMOUNT_MAX) {
        repo_set_error(err, err_cap, "The initial balance is too large.");
        return REPO_ERR_INVALID;
    }
    return REPO_OK;
}

repo_status account_service_create(database *db, const account *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    repo_status st = validate_input(in, err, err_cap);
    if (st != REPO_OK) return st;
    return account_create(db, in, out_id, err, err_cap);
}

repo_status account_service_update(database *db, const account *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (in->id <= 0) {
        repo_set_error(err, err_cap, "Account not found.");
        return REPO_ERR_NOT_FOUND;
    }
    repo_status st = validate_input(in, err, err_cap);
    if (st != REPO_OK) return st;
    return account_update(db, in, err, err_cap);
}

repo_status account_service_set_archived(database *db, int64_t id, bool archived, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Account not found.");
        return REPO_ERR_NOT_FOUND;
    }
    account acc;
    repo_status st = account_get(db, id, &acc, err, err_cap);
    if (st != REPO_OK) return st;
    if (acc.archived == archived) return REPO_OK;
    acc.archived = archived;
    return account_update(db, &acc, err, err_cap);
}

repo_status account_service_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Account not found.");
        return REPO_ERR_NOT_FOUND;
    }
    int used = 0;
    repo_status st = account_transaction_count(db, id, &used, err, err_cap);
    if (st != REPO_OK) return st;
    if (used > 0) {
        repo_set_error(err, err_cap,
                       "This account is used by %d transaction%s and cannot be deleted. Archive it instead.", used,
                       used == 1 ? "" : "s");
        return REPO_ERR_CONFLICT;
    }
    return account_delete(db, id, err, err_cap);
}

repo_status account_service_list(database *db, account **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    return account_list(db, out, count, err, err_cap);
}
