#ifndef NUMMUS_TRANSACTION_SERVICE_H
#define NUMMUS_TRANSACTION_SERVICE_H

#include "models/models.h"
#include "repositories/repository.h"

/* Transaction use cases and financial rules. The UI calls these functions;
 * they validate input and then use the repositories. No CUI dependency.
 *
 * Rules for a transaction:
 * - type is income or expense.
 * - amount is positive and at most MONEY_AMOUNT_MAX minor units.
 * - the account exists.
 * - the category is optional (TRANSACTION_NO_CATEGORY). When set, it must
 *   exist and match the type: an income category for income, an expense
 *   category for expense.
 * - date is a real calendar date in ISO form YYYY-MM-DD.
 * - note fits in TRANSACTION_NOTE_MAX bytes including the terminating NUL.
 *
 * Account balance = initial_balance + sum of income amounts
 *                                     - sum of expense amounts.
 * Period totals count only transactions whose date is inside the inclusive
 * range from_date..to_date. Income, expense, and net = income - expense.
 */

repo_status transaction_service_create(database *db, const transaction *in, int64_t *out_id, char *err, size_t err_cap);

/* in->id selects the transaction to update. */
repo_status transaction_service_update(database *db, const transaction *in, char *err, size_t err_cap);

repo_status transaction_service_delete(database *db, int64_t id, char *err, size_t err_cap);
repo_status transaction_service_get(database *db, int64_t id, transaction *out, char *err, size_t err_cap);

/* All transactions, newest date first. Free *out with transaction_list_free. */
repo_status transaction_service_list(database *db, transaction **out, int *count, char *err, size_t err_cap);

/* The newest `limit` transactions (limit must be positive), newest first.
 * Free *out with transaction_list_free. */
repo_status transaction_service_list_recent(database *db, int limit, transaction **out, int *count,
                                            char *err, size_t err_cap);

/* Current balance of one account, using checked arithmetic. Returns
 * REPO_ERR_OVERFLOW when the result does not fit in int64_t. */
repo_status transaction_service_account_balance(database *db, int64_t account_id, int64_t *out_balance,
                                                char *err, size_t err_cap);

/* Total balance across all accounts, active and archived: the sum of each
 * account's balance (initial balance + income - expenses, all dates). Uses
 * checked arithmetic and returns REPO_ERR_OVERFLOW when any step overflows. */
repo_status transaction_service_total_balance(database *db, int64_t *out_balance, char *err, size_t err_cap);

/* Income, expense, and net for the inclusive date range from_date..to_date.
 * Both dates must be valid and from_date must not be after to_date. Any of the
 * three output pointers may be NULL when that value is not needed. */
repo_status transaction_service_period_totals(database *db, const char *from_date, const char *to_date,
                                              int64_t *out_income, int64_t *out_expense, int64_t *out_net,
                                              char *err, size_t err_cap);

/* Expense totals grouped by category for the inclusive date range
 * from_date..to_date, largest first. Income is not counted; expenses without a
 * category come as TRANSACTION_NO_CATEGORY. Both dates must be valid and
 * from_date must not be after to_date. *out is NULL when *count is 0; free it
 * with category_spending_free. */
repo_status transaction_service_expense_by_category(database *db, const char *from_date, const char *to_date,
                                                    category_spending **out, int *count,
                                                    char *err, size_t err_cap);

/* First and last year that has a transaction. *out_has_any is false and both
 * years are 0 when there are no transactions. */
repo_status transaction_service_year_bounds(database *db, bool *out_has_any, int *out_min_year,
                                            int *out_max_year, char *err, size_t err_cap);

/* Income and expense totals for every month with at least one transaction,
 * oldest month first. *out is NULL when *count is 0; free it with
 * month_totals_free. */
repo_status transaction_service_monthly_totals(database *db, month_totals **out, int *count,
                                               char *err, size_t err_cap);

/* Income and expense totals for each day of a real calendar month, day 1 to
 * the last day, in order. Days without transactions have zero totals. year
 * must be 1..9999 and month 1..12. Free *out with day_totals_free. */
repo_status transaction_service_daily_totals(database *db, int year, int month, day_totals **out, int *count,
                                             char *err, size_t err_cap);

/* Net worth at the end of each day in from_date..to_date, for one account or
 * for all accounts when account_id is 0. All accounts include archived ones.
 * Net worth = initial balances + income - expenses up to that day. Transfers
 * (a later task) keep net worth unchanged across all accounts. Uses checked
 * arithmetic and returns REPO_ERR_OVERFLOW when a step overflows. Free *out
 * with net_worth_points_free. */
repo_status transaction_service_net_worth_series(database *db, int64_t account_id, const char *from_date,
                                                 const char *to_date, net_worth_point **out, int *count,
                                                 char *err, size_t err_cap);

#endif /* NUMMUS_TRANSACTION_SERVICE_H */
