#include "services/transaction_service.h"

#include "core/date.h"
#include "core/money.h"
#include "repositories/account_repository.h"
#include "repositories/category_repository.h"
#include "repositories/transaction_repository.h"
#include "repositories/transfer_repository.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool note_is_terminated(const transaction *in) {
    for (int i = 0; i < TRANSACTION_NOTE_MAX; i++) {
        if (in->note[i] == '\0') return true;
    }
    return false;
}

/* Validates every rule that does not need the database, then checks the
 * account and category references. Does not write anything. */
static repo_status validate_input(database *db, const transaction *in, char *err, size_t err_cap) {
    if (in->type != TRANSACTION_TYPE_INCOME && in->type != TRANSACTION_TYPE_EXPENSE) {
        repo_set_error(err, err_cap, "The transaction type is not valid.");
        return REPO_ERR_INVALID;
    }
    if (in->amount <= 0) {
        repo_set_error(err, err_cap, "The amount must be greater than zero.");
        return REPO_ERR_INVALID;
    }
    if (in->amount > MONEY_AMOUNT_MAX) {
        repo_set_error(err, err_cap, "The amount is too large.");
        return REPO_ERR_INVALID;
    }
    if (in->account_id <= 0) {
        repo_set_error(err, err_cap, "Choose an account for the transaction.");
        return REPO_ERR_INVALID;
    }
    if (!date_text_is_valid(in->date)) {
        repo_set_error(err, err_cap, "The date must be a real date in the form YYYY-MM-DD.");
        return REPO_ERR_INVALID;
    }
    if (!note_is_terminated(in)) {
        repo_set_error(err, err_cap, "The note is too long (maximum %d characters).", TRANSACTION_NOTE_MAX - 1);
        return REPO_ERR_INVALID;
    }
    if (in->category_id < 0) {
        repo_set_error(err, err_cap, "The category is not valid.");
        return REPO_ERR_INVALID;
    }

    account acc;
    repo_status st = account_get(db, in->account_id, &acc, err, err_cap);
    if (st != REPO_OK) {
        if (st == REPO_ERR_NOT_FOUND) {
            repo_set_error(err, err_cap, "The selected account does not exist.");
            return REPO_ERR_REFERENCE;
        }
        return st;
    }

    if (in->category_id != TRANSACTION_NO_CATEGORY) {
        category cat;
        st = category_get(db, in->category_id, &cat, err, err_cap);
        if (st != REPO_OK) {
            if (st == REPO_ERR_NOT_FOUND) {
                repo_set_error(err, err_cap, "The selected category does not exist.");
                return REPO_ERR_REFERENCE;
            }
            return st;
        }
        category_kind needed = in->type == TRANSACTION_TYPE_INCOME ? CATEGORY_KIND_INCOME : CATEGORY_KIND_EXPENSE;
        if (cat.kind != needed) {
            repo_set_error(err, err_cap,
                           in->type == TRANSACTION_TYPE_INCOME
                               ? "This category is for expenses. Choose an income category."
                               : "This category is for income. Choose an expense category.");
            return REPO_ERR_INVALID;
        }
    }
    return REPO_OK;
}

repo_status transaction_service_create(database *db, const transaction *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    repo_status st = validate_input(db, in, err, err_cap);
    if (st != REPO_OK) return st;
    return transaction_create(db, in, out_id, err, err_cap);
}

repo_status transaction_service_update(database *db, const transaction *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (in->id <= 0) {
        repo_set_error(err, err_cap, "Transaction not found.");
        return REPO_ERR_NOT_FOUND;
    }
    repo_status st = validate_input(db, in, err, err_cap);
    if (st != REPO_OK) return st;
    return transaction_update(db, in, err, err_cap);
}

repo_status transaction_service_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Transaction not found.");
        return REPO_ERR_NOT_FOUND;
    }
    return transaction_delete(db, id, err, err_cap);
}

repo_status transaction_service_get(database *db, int64_t id, transaction *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (id <= 0) {
        repo_set_error(err, err_cap, "Transaction not found.");
        return REPO_ERR_NOT_FOUND;
    }
    return transaction_get(db, id, out, err, err_cap);
}

repo_status transaction_service_list(database *db, transaction **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    return transaction_list(db, out, count, err, err_cap);
}

repo_status transaction_service_list_recent(database *db, int limit, transaction **out, int *count,
                                            char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (limit <= 0) {
        repo_set_error(err, err_cap, "The recent list limit must be positive.");
        return REPO_ERR_INVALID;
    }
    return transaction_list_recent(db, limit, out, count, err, err_cap);
}

repo_status transaction_service_account_balance(database *db, int64_t account_id, int64_t *out_balance,
                                                char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out_balance || account_id <= 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }

    account acc;
    repo_status st = account_get(db, account_id, &acc, err, err_cap);
    if (st != REPO_OK) {
        if (st == REPO_ERR_NOT_FOUND) {
            repo_set_error(err, err_cap, "The selected account does not exist.");
            return REPO_ERR_REFERENCE;
        }
        return st;
    }

    int64_t income = 0, expense = 0;
    st = transaction_totals_by_account(db, account_id, &income, &expense, err, err_cap);
    if (st != REPO_OK) return st;

    int64_t incoming = 0, outgoing = 0;
    st = transfer_totals_by_account(db, account_id, &incoming, &outgoing, err, err_cap);
    if (st != REPO_OK) return st;

    int64_t balance = 0;
    if (!money_add(acc.initial_balance, income, &balance) || !money_sub(balance, expense, &balance) ||
        !money_add(balance, incoming, &balance) || !money_sub(balance, outgoing, &balance)) {
        repo_set_error(err, err_cap, "The account balance is too large to calculate.");
        return REPO_ERR_OVERFLOW;
    }
    *out_balance = balance;
    return REPO_OK;
}

repo_status transaction_service_total_balance(database *db, int64_t *out_balance, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out_balance) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }

    account *accounts = NULL;
    int count = 0;
    repo_status st = account_list(db, &accounts, &count, err, err_cap);
    if (st != REPO_OK) return st;

    int64_t total = 0;
    for (int i = 0; i < count && st == REPO_OK; i++) {
        int64_t income = 0, expense = 0;
        st = transaction_totals_by_account(db, accounts[i].id, &income, &expense, err, err_cap);
        if (st != REPO_OK) break;
        int64_t incoming = 0, outgoing = 0;
        repo_status tst = transfer_totals_by_account(db, accounts[i].id, &incoming, &outgoing, err, err_cap);
        if (tst != REPO_OK) { st = tst; break; }
        int64_t next = 0;
        if (!money_add(total, accounts[i].initial_balance, &next) || !money_add(next, income, &next) ||
            !money_sub(next, expense, &next) || !money_add(next, incoming, &next) ||
            !money_sub(next, outgoing, &next)) {
            repo_set_error(err, err_cap, "The total balance is too large to calculate.");
            st = REPO_ERR_OVERFLOW;
            break;
        }
        total = next;
    }
    account_list_free(accounts);
    if (st != REPO_OK) return st;
    *out_balance = total;
    return REPO_OK;
}

repo_status transaction_service_period_totals(database *db, const char *from_date, const char *to_date,
                                              int64_t *out_income, int64_t *out_expense, int64_t *out_net,
                                              char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !from_date || !to_date) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (!date_text_is_valid(from_date) || !date_text_is_valid(to_date)) {
        repo_set_error(err, err_cap, "The date must be a real date in the form YYYY-MM-DD.");
        return REPO_ERR_INVALID;
    }
    /* ISO dates compare correctly as text. */
    if (strcmp(from_date, to_date) > 0) {
        repo_set_error(err, err_cap, "The start date must not be after the end date.");
        return REPO_ERR_INVALID;
    }

    int64_t income = 0, expense = 0;
    repo_status st = transaction_totals_by_period(db, from_date, to_date, &income, &expense, err, err_cap);
    if (st != REPO_OK) return st;

    int64_t net = 0;
    if (!money_sub(income, expense, &net)) {
        repo_set_error(err, err_cap, "The total is too large to calculate.");
        return REPO_ERR_OVERFLOW;
    }
    if (out_income) *out_income = income;
    if (out_expense) *out_expense = expense;
    if (out_net) *out_net = net;
    return REPO_OK;
}

repo_status transaction_service_expense_by_category(database *db, const char *from_date, const char *to_date,
                                                    category_spending **out, int *count,
                                                    char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !from_date || !to_date || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;
    if (!date_text_is_valid(from_date) || !date_text_is_valid(to_date)) {
        repo_set_error(err, err_cap, "The date must be a real date in the form YYYY-MM-DD.");
        return REPO_ERR_INVALID;
    }
    if (strcmp(from_date, to_date) > 0) {
        repo_set_error(err, err_cap, "The start date must not be after the end date.");
        return REPO_ERR_INVALID;
    }
    return transaction_expense_by_category(db, from_date, to_date, out, count, err, err_cap);
}

repo_status transaction_service_year_bounds(database *db, bool *out_has_any, int *out_min_year,
                                            int *out_max_year, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out_has_any || !out_min_year || !out_max_year) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out_has_any = false;
    *out_min_year = 0;
    *out_max_year = 0;

    char earliest[11], latest[11];
    repo_status st = transaction_date_bounds(db, earliest, sizeof earliest, latest, sizeof latest, out_has_any,
                                             err, err_cap);
    if (st != REPO_OK || !*out_has_any) return st;
    if (!date_text_is_valid(earliest) || !date_text_is_valid(latest)) {
        repo_set_error(err, err_cap, "The stored transaction date is not valid.");
        return REPO_ERR_DB;
    }
    *out_min_year = (earliest[0] - '0') * 1000 + (earliest[1] - '0') * 100 + (earliest[2] - '0') * 10 +
                    (earliest[3] - '0');
    *out_max_year = (latest[0] - '0') * 1000 + (latest[1] - '0') * 100 + (latest[2] - '0') * 10 +
                    (latest[3] - '0');
    return REPO_OK;
}

repo_status transaction_service_monthly_totals(database *db, month_totals **out, int *count,
                                               char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    return transaction_monthly_totals(db, out, count, err, err_cap);
}

repo_status transaction_service_daily_totals(database *db, int year, int month, day_totals **out, int *count,
                                             char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;
    int days = date_days_in_month(year, month);
    if (days == 0) {
        repo_set_error(err, err_cap, "The month is not valid.");
        return REPO_ERR_INVALID;
    }
    char from[11], to[11];
    date_make_text(year, month, 1, from, sizeof from);
    date_make_text(year, month, days, to, sizeof to);

    day_totals *rows = NULL;
    int row_count = 0;
    repo_status st = transaction_daily_totals(db, 0, from, to, &rows, &row_count, err, err_cap);
    if (st != REPO_OK) return st;

    day_totals *items = calloc((size_t)days, sizeof *items);
    if (!items) {
        free(rows);
        repo_set_error(err, err_cap, "Not enough memory to load the daily totals.");
        return REPO_ERR_ALLOC;
    }
    int next_row = 0;
    for (int day = 1; day <= days; day++) {
        day_totals *item = &items[day - 1];
        date_make_text(year, month, day, item->date, sizeof item->date);
        if (next_row < row_count && strcmp(rows[next_row].date, item->date) == 0) {
            item->income = rows[next_row].income;
            item->expense = rows[next_row].expense;
            next_row++;
        }
    }
    free(rows);
    *out = items;
    *count = days;
    return REPO_OK;
}

/* Upper limit for one net worth series, so a very wide date range cannot
 * allocate an unbounded list. The dashboard asks for a week or a month. */
#define NET_WORTH_MAX_POINTS 4000

repo_status transaction_service_net_worth_series(database *db, int64_t account_id, const char *from_date,
                                                 const char *to_date, net_worth_point **out, int *count,
                                                 char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !from_date || !to_date || !out || !count || account_id < 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    *out = NULL;
    *count = 0;
    if (!date_text_is_valid(from_date) || !date_text_is_valid(to_date)) {
        repo_set_error(err, err_cap, "The date must be a real date in the form YYYY-MM-DD.");
        return REPO_ERR_INVALID;
    }
    if (strcmp(from_date, to_date) > 0) {
        repo_set_error(err, err_cap, "The start date must not be after the end date.");
        return REPO_ERR_INVALID;
    }

    /* Opening balance: initial balances plus every movement before the range. */
    int64_t opening = 0;
    if (account_id > 0) {
        account acc;
        repo_status st = account_get(db, account_id, &acc, err, err_cap);
        if (st != REPO_OK) {
            if (st == REPO_ERR_NOT_FOUND) {
                repo_set_error(err, err_cap, "The selected account does not exist.");
                return REPO_ERR_REFERENCE;
            }
            return st;
        }
        opening = acc.initial_balance;
    } else {
        account *accounts = NULL;
        int account_count = 0;
        repo_status st = account_list(db, &accounts, &account_count, err, err_cap);
        if (st != REPO_OK) return st;
        for (int i = 0; i < account_count; i++) {
            if (!money_add(opening, accounts[i].initial_balance, &opening)) {
                account_list_free(accounts);
                repo_set_error(err, err_cap, "The net worth is too large to calculate.");
                return REPO_ERR_OVERFLOW;
            }
        }
        account_list_free(accounts);
    }

    int64_t before_income = 0, before_expense = 0;
    repo_status st = transaction_totals_before(db, account_id, from_date, &before_income, &before_expense, err,
                                               err_cap);
    if (st != REPO_OK) return st;
    int64_t before_net = 0;
    if (!money_sub(before_income, before_expense, &before_net) || !money_add(opening, before_net, &opening)) {
        repo_set_error(err, err_cap, "The net worth is too large to calculate.");
        return REPO_ERR_OVERFLOW;
    }

    /* Transfers only affect a single account's net worth; for all accounts
     * they cancel out, so they are skipped there. */
    if (account_id > 0) {
        int64_t before_incoming = 0, before_outgoing = 0;
        st = transfer_totals_before(db, account_id, from_date, &before_incoming, &before_outgoing, err, err_cap);
        if (st != REPO_OK) return st;
        int64_t before_transfer_net = 0;
        if (!money_sub(before_incoming, before_outgoing, &before_transfer_net) ||
            !money_add(opening, before_transfer_net, &opening)) {
            repo_set_error(err, err_cap, "The net worth is too large to calculate.");
            return REPO_ERR_OVERFLOW;
        }
    }

    day_totals *days = NULL;
    int day_count = 0;
    st = transaction_daily_totals(db, account_id, from_date, to_date, &days, &day_count, err, err_cap);
    if (st != REPO_OK) return st;

    day_totals *transfer_days = NULL;
    int transfer_day_count = 0;
    if (account_id > 0) {
        st = transfer_daily_totals(db, account_id, from_date, to_date, &transfer_days, &transfer_day_count, err, err_cap);
        if (st != REPO_OK) {
            free(days);
            return st;
        }
    }

    net_worth_point *points = NULL;
    int used = 0, cap = 0;
    int64_t balance = opening;
    int next_day = 0;
    int next_transfer_day = 0;
    char date[11];
    snprintf(date, sizeof date, "%s", from_date);
    repo_status result = REPO_OK;
    while (strcmp(date, to_date) <= 0) {
        if (used == NET_WORTH_MAX_POINTS) {
            repo_set_error(err, err_cap, "The date range is too long for the net worth chart.");
            result = REPO_ERR_INVALID;
            break;
        }
        if (next_day < day_count && strcmp(days[next_day].date, date) == 0) {
            int64_t net = 0;
            if (!money_sub(days[next_day].income, days[next_day].expense, &net) ||
                !money_add(balance, net, &balance)) {
                repo_set_error(err, err_cap, "The net worth is too large to calculate.");
                result = REPO_ERR_OVERFLOW;
                break;
            }
            next_day++;
        }
        if (account_id > 0 && next_transfer_day < transfer_day_count &&
            strcmp(transfer_days[next_transfer_day].date, date) == 0) {
            int64_t tnet = 0;
            if (!money_sub(transfer_days[next_transfer_day].income, transfer_days[next_transfer_day].expense, &tnet) ||
                !money_add(balance, tnet, &balance)) {
                repo_set_error(err, err_cap, "The net worth is too large to calculate.");
                result = REPO_ERR_OVERFLOW;
                break;
            }
            next_transfer_day++;
        }
        if (used == cap) {
            int next_cap = cap ? cap * 2 : 32;
            net_worth_point *grown = realloc(points, (size_t)next_cap * sizeof *points);
            if (!grown) {
                repo_set_error(err, err_cap, "Not enough memory to load the net worth chart.");
                result = REPO_ERR_ALLOC;
                break;
            }
            points = grown;
            cap = next_cap;
        }
        memset(&points[used], 0, sizeof points[used]);
        snprintf(points[used].date, sizeof points[used].date, "%s", date);
        points[used].balance = balance;
        used++;

        char next[11];
        if (!date_next_day(date, next, sizeof next)) break; /* 9999-12-31 has no next day */
        snprintf(date, sizeof date, "%s", next);
    }
    free(days);
    free(transfer_days);
    if (result != REPO_OK) {
        free(points);
        return result;
    }
    *out = points;
    *count = used;
    return REPO_OK;
}

