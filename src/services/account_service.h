#ifndef NUMMUS_ACCOUNT_SERVICE_H
#define NUMMUS_ACCOUNT_SERVICE_H

#include "models/models.h"
#include "repositories/repository.h"

/* Account use cases. The UI calls these functions; they validate input and
 * apply the safety rules, then use the repository. No CUI dependency.
 *
 * Rules:
 * - name is not empty and fits in ACCOUNT_NAME_MAX bytes including the NUL.
 * - type is cash, bank, or savings.
 * - initial_balance is between -MONEY_AMOUNT_MAX and MONEY_AMOUNT_MAX.
 * - an account that is used by transactions cannot be deleted. Archive it
 *   instead: archived accounts stay valid for old transactions and are
 *   hidden from new transactions.
 */

repo_status account_service_create(database *db, const account *in, int64_t *out_id, char *err, size_t err_cap);

/* in->id selects the account to update. */
repo_status account_service_update(database *db, const account *in, char *err, size_t err_cap);

/* Archives (archived = true) or restores (archived = false) an account. */
repo_status account_service_set_archived(database *db, int64_t id, bool archived, char *err, size_t err_cap);

/* Deletes an account that no transaction uses. Fails with REPO_ERR_CONFLICT
 * and a message that suggests archiving when transactions still use it. */
repo_status account_service_delete(database *db, int64_t id, char *err, size_t err_cap);

/* All accounts, sorted by name. Free *out with account_list_free. */
repo_status account_service_list(database *db, account **out, int *count, char *err, size_t err_cap);

#endif /* NUMMUS_ACCOUNT_SERVICE_H */
