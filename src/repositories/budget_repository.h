#ifndef NUMMUS_BUDGET_REPOSITORY_H
#define NUMMUS_BUDGET_REPOSITORY_H

#include "models/models.h"
#include "repositories/repository.h"

/* Creates a budget. in->id is ignored; the new id is written to *out_id
 * when out_id is not NULL. category_id 0 means an overall budget. */
repo_status budget_create(database *db, const budget *in, int64_t *out_id, char *err, size_t err_cap);

repo_status budget_get(database *db, int64_t id, budget *out, char *err, size_t err_cap);

repo_status budget_update(database *db, const budget *in, char *err, size_t err_cap);

repo_status budget_delete(database *db, int64_t id, char *err, size_t err_cap);

/* All budgets, newest period first (year, then month, then category).
 * Allocates *out (may be NULL when *count is 0). Free with budget_list_free. */
repo_status budget_list(database *db, budget **out, int *count, char *err, size_t err_cap);
void budget_list_free(budget *items);

#endif /* NUMMUS_BUDGET_REPOSITORY_H */