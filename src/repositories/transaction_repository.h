#ifndef NUMMUS_TRANSACTION_REPOSITORY_H
#define NUMMUS_TRANSACTION_REPOSITORY_H

#include "models/models.h"
#include "repositories/repository.h"

/* Creates a transaction. in->id is ignored; the new id is written to *out_id
 * when out_id is not NULL. account_id must exist; category_id must exist or
 * be TRANSACTION_NO_CATEGORY. */
repo_status transaction_create(database *db, const transaction *in, int64_t *out_id, char *err, size_t err_cap);

repo_status transaction_get(database *db, int64_t id, transaction *out, char *err, size_t err_cap);

repo_status transaction_update(database *db, const transaction *in, char *err, size_t err_cap);

repo_status transaction_delete(database *db, int64_t id, char *err, size_t err_cap);

/* All transactions, newest date first (same date: newest id first).
 * Allocates *out (may be NULL when *count is 0). Free with transaction_list_free. */
repo_status transaction_list(database *db, transaction **out, int *count, char *err, size_t err_cap);
void transaction_list_free(transaction *items);

/* The newest `limit` transactions, same order as transaction_list. limit must
 * be positive. Uses idx_transactions_date. Free *out with transaction_list_free. */
repo_status transaction_list_recent(database *db, int limit, transaction **out, int *count,
                                    char *err, size_t err_cap);

/* Sums of amounts for one account, split by transaction type. Writes 0 for a
 * type with no transactions. Uses idx_transactions_account_date. */
repo_status transaction_totals_by_account(database *db, int64_t account_id,
                                          int64_t *out_income, int64_t *out_expense,
                                          char *err, size_t err_cap);

/* Sums of amounts for the inclusive date range from_date..to_date, split by
 * transaction type. Writes 0 for a type with no transactions in the range.
 * Uses idx_transactions_date. */
repo_status transaction_totals_by_period(database *db, const char *from_date, const char *to_date,
                                         int64_t *out_income, int64_t *out_expense,
                                         char *err, size_t err_cap);

/* Expense totals grouped by category for the inclusive date range
 * from_date..to_date, largest amount first. Income is not counted. Rows with
 * no category come as category_id = TRANSACTION_NO_CATEGORY. Uses
 * idx_transactions_type_date. Allocates *out (may be NULL when *count is 0).
 * Free with category_spending_free. */
repo_status transaction_expense_by_category(database *db, const char *from_date, const char *to_date,
                                            category_spending **out, int *count,
                                            char *err, size_t err_cap);
void category_spending_free(category_spending *items);

/* First and last transaction date (oldest and newest). Writes empty strings
 * and sets *out_has_any to false when there are no transactions. */
repo_status transaction_date_bounds(database *db, char *out_earliest, size_t earliest_cap,
                                    char *out_latest, size_t latest_cap, bool *out_has_any,
                                    char *err, size_t err_cap);

/* Income and expense totals for every month that has at least one transaction,
 * oldest month first. Uses idx_transactions_date. Allocates *out (may be NULL
 * when *count is 0). Free with month_totals_free. */
repo_status transaction_monthly_totals(database *db, month_totals **out, int *count,
                                       char *err, size_t err_cap);
void month_totals_free(month_totals *items);

/* Income and expense totals for every day with transactions in the inclusive
 * date range from_date..to_date, oldest day first. account_id 0 means all
 * accounts; otherwise only that account. Allocates *out (may be NULL when
 * *count is 0). Free with day_totals_free. */
repo_status transaction_daily_totals(database *db, int64_t account_id, const char *from_date,
                                     const char *to_date, day_totals **out, int *count,
                                     char *err, size_t err_cap);
void day_totals_free(day_totals *items);

/* Income and expense totals for all dates before before_date (exclusive).
 * account_id 0 means all accounts; otherwise only that account. */
repo_status transaction_totals_before(database *db, int64_t account_id, const char *before_date,
                                      int64_t *out_income, int64_t *out_expense,
                                      char *err, size_t err_cap);

#endif /* NUMMUS_TRANSACTION_REPOSITORY_H */
