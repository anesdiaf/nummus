#ifndef NUMMUS_BUDGET_SERVICE_H
#define NUMMUS_BUDGET_SERVICE_H

#include "models/models.h"
#include "repositories/repository.h"

/* Budget use cases. A budget is a spending limit for one month, optionally
 * scoped to one expense category. Overall budgets (category_id 0) cover all
 * expenses in that month. No CUI dependency.
 *
 * Spent amounts are computed from expense transactions only; transfers and
 * income are never counted. */

repo_status budget_service_create(database *db, const budget *in, int64_t *out_id, char *err, size_t err_cap);

/* in->id selects the budget to update. */
repo_status budget_service_update(database *db, const budget *in, char *err, size_t err_cap);

repo_status budget_service_delete(database *db, int64_t id, char *err, size_t err_cap);

repo_status budget_service_get(database *db, int64_t id, budget *out, char *err, size_t err_cap);

/* All budgets, newest period first. Free *out with budget_list_free. */
repo_status budget_service_list(database *db, budget **out, int *count, char *err, size_t err_cap);

/* Total expense in the budget's month and scope. For an overall budget this
 * is every expense in that month; for a category budget only expenses in that
 * category. */
repo_status budget_service_spent(database *db, const budget *b, int64_t *out_spent, char *err, size_t err_cap);

#endif /* NUMMUS_BUDGET_SERVICE_H */