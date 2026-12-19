#ifndef NUMMUS_ACCOUNT_REPOSITORY_H
#define NUMMUS_ACCOUNT_REPOSITORY_H

#include "models/models.h"
#include "repositories/repository.h"

/* Creates an account. in->id is ignored; the new id is written to *out_id
 * when out_id is not NULL. */
repo_status account_create(database *db, const account *in, int64_t *out_id, char *err, size_t err_cap);

repo_status account_get(database *db, int64_t id, account *out, char *err, size_t err_cap);

repo_status account_update(database *db, const account *in, char *err, size_t err_cap);

/* Fails with REPO_ERR_CONFLICT when transactions still use the account. */
repo_status account_delete(database *db, int64_t id, char *err, size_t err_cap);

/* Allocates *out (may be NULL when *count is 0). Free with account_list_free. */
repo_status account_list(database *db, account **out, int *count, char *err, size_t err_cap);
void account_list_free(account *items);

/* Number of transactions that use the account. Uses idx_transactions_account_date. */
repo_status account_transaction_count(database *db, int64_t account_id, int *out_count, char *err, size_t err_cap);

#endif /* NUMMUS_ACCOUNT_REPOSITORY_H */
