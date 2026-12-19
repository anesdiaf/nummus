#ifndef NUMMUS_CATEGORY_REPOSITORY_H
#define NUMMUS_CATEGORY_REPOSITORY_H

#include "models/models.h"
#include "repositories/repository.h"

/* Creates a category. in->id is ignored; the new id is written to *out_id
 * when out_id is not NULL. Names are unique per kind, ignoring letter case. */
repo_status category_create(database *db, const category *in, int64_t *out_id, char *err, size_t err_cap);

repo_status category_get(database *db, int64_t id, category *out, char *err, size_t err_cap);

repo_status category_update(database *db, const category *in, char *err, size_t err_cap);

/* Fails with REPO_ERR_CONFLICT when transactions still use the category. */
repo_status category_delete(database *db, int64_t id, char *err, size_t err_cap);

/* Allocates *out (may be NULL when *count is 0). Free with category_list_free. */
repo_status category_list(database *db, category **out, int *count, char *err, size_t err_cap);
void category_list_free(category *items);

/* Number of transactions that use the category. Uses idx_transactions_category_date. */
repo_status category_transaction_count(database *db, int64_t category_id, int *out_count, char *err, size_t err_cap);

#endif /* NUMMUS_CATEGORY_REPOSITORY_H */
