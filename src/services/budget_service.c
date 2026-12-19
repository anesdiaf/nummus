#include "services/budget_service.h"

#include "core/date.h"
#include "core/money.h"
#include "repositories/budget_repository.h"
#include "repositories/category_repository.h"
#include "repositories/transaction_repository.h"

#include <stdio.h>
#include <string.h>

repo_status budget_service_create(database *db, const budget *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (in->year < 1 || in->year > 9999) {
        repo_set_error(err, err_cap, "The budget year must be between 1 and 9999.");
        return REPO_ERR_INVALID;
    }
    if (in->month < 1 || in->month > 12) {
        repo_set_error(err, err_cap, "The budget month must be between 1 and 12.");
        return REPO_ERR_INVALID;
    }
    if (in->amount <= 0) {
        repo_set_error(err, err_cap, "The budget amount must be greater than zero.");
        return REPO_ERR_INVALID;
    }
    if (in->amount > MONEY_AMOUNT_MAX) {
        repo_set_error(err, err_cap, "The budget amount is too large.");
        return REPO_ERR_INVALID;
    }
    if (in->category_id < 0) {
        repo_set_error(err, err_cap, "The category is not valid.");
        return REPO_ERR_INVALID;
    }
    if (in->category_id != 0) {
        category c;
        repo_status st = category_get(db, in->category_id, &c, err, err_cap);
        if (st != REPO_OK) {
            if (st == REPO_ERR_NOT_FOUND) repo_set_error(err, err_cap, "The category does not exist.");
            return st == REPO_ERR_NOT_FOUND ? REPO_ERR_REFERENCE : st;
        }
        if (c.kind != CATEGORY_KIND_EXPENSE) {
            repo_set_error(err, err_cap, "Budgets can only use expense categories.");
            return REPO_ERR_INVALID;
        }
    }

    budget b = *in;
    return budget_create(db, &b, out_id, err, err_cap);
}

repo_status budget_service_update(database *db, const budget *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (in->id <= 0) {
        repo_set_error(err, err_cap, "Budget not found.");
        return REPO_ERR_NOT_FOUND;
    }
    if (in->year < 1 || in->year > 9999) {
        repo_set_error(err, err_cap, "The budget year must be between 1 and 9999.");
        return REPO_ERR_INVALID;
    }
    if (in->month < 1 || in->month > 12) {
        repo_set_error(err, err_cap, "The budget month must be between 1 and 12.");
        return REPO_ERR_INVALID;
    }
    if (in->amount <= 0) {
        repo_set_error(err, err_cap, "The budget amount must be greater than zero.");
        return REPO_ERR_INVALID;
    }
    if (in->amount > MONEY_AMOUNT_MAX) {
        repo_set_error(err, err_cap, "The budget amount is too large.");
        return REPO_ERR_INVALID;
    }
    if (in->category_id < 0) {
        repo_set_error(err, err_cap, "The category is not valid.");
        return REPO_ERR_INVALID;
    }
    if (in->category_id != 0) {
        category c;
        repo_status st = category_get(db, in->category_id, &c, err, err_cap);
        if (st != REPO_OK) {
            if (st == REPO_ERR_NOT_FOUND) repo_set_error(err, err_cap, "The category does not exist.");
            return st == REPO_ERR_NOT_FOUND ? REPO_ERR_REFERENCE : st;
        }
        if (c.kind != CATEGORY_KIND_EXPENSE) {
            repo_set_error(err, err_cap, "Budgets can only use expense categories.");
            return REPO_ERR_INVALID;
        }
    }

    budget b = *in;
    return budget_update(db, &b, err, err_cap);
}

repo_status budget_service_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Budget not found.");
        return REPO_ERR_NOT_FOUND;
    }
    return budget_delete(db, id, err, err_cap);
}

repo_status budget_service_get(database *db, int64_t id, budget *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Budget not found.");
        return REPO_ERR_NOT_FOUND;
    }
    return budget_get(db, id, out, err, err_cap);
}

repo_status budget_service_list(database *db, budget **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    return budget_list(db, out, count, err, err_cap);
}

repo_status budget_service_spent(database *db, const budget *b, int64_t *out_spent, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !b || !out_spent) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out_spent = 0;

    char from[11], to[11];
    if (!date_make_text(b->year, b->month, 1, from, sizeof from)) {
        repo_set_error(err, err_cap, "The budget period is not valid.");
        return REPO_ERR_INVALID;
    }
    int days = date_days_in_month(b->year, b->month);
    if (days == 0 || !date_make_text(b->year, b->month, days, to, sizeof to)) {
        repo_set_error(err, err_cap, "The budget period is not valid.");
        return REPO_ERR_INVALID;
    }

    if (b->category_id == 0) {
        int64_t income = 0, expense = 0;
        repo_status st = transaction_totals_by_period(db, from, to, &income, &expense, err, err_cap);
        if (st != REPO_OK) return st;
        *out_spent = expense;
        return REPO_OK;
    }

    category_spending *items = NULL;
    int count = 0;
    repo_status st = transaction_expense_by_category(db, from, to, &items, &count, err, err_cap);
    if (st != REPO_OK) return st;
    for (int i = 0; i < count; i++) {
        if (items[i].category_id == b->category_id) {
            *out_spent = items[i].amount;
            break;
        }
    }
    category_spending_free(items);
    return REPO_OK;
}