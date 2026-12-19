#ifndef NUMMUS_CATEGORY_SERVICE_H
#define NUMMUS_CATEGORY_SERVICE_H

#include "models/models.h"
#include "repositories/repository.h"

/* Category use cases. The UI calls these functions; they validate input and
 * apply the safety rules, then use the repository. No CUI dependency.
 *
 * Rules:
 * - name is not empty and fits in CATEGORY_NAME_MAX bytes including the NUL.
 *   Names are unique per kind, ignoring letter case.
 * - kind is income or expense.
 * - a category that is used by transactions cannot be deleted and its kind
 *   cannot change, because every transaction must keep a matching category.
 *   Archive it instead: archived categories stay valid for old transactions
 *   and are hidden from new transactions.
 */

repo_status category_service_create(database *db, const category *in, int64_t *out_id, char *err, size_t err_cap);

/* in->id selects the category to update. */
repo_status category_service_update(database *db, const category *in, char *err, size_t err_cap);

/* Archives (archived = true) or restores (archived = false) a category. */
repo_status category_service_set_archived(database *db, int64_t id, bool archived, char *err, size_t err_cap);

/* Deletes a category that no transaction uses. Fails with REPO_ERR_CONFLICT
 * and a message that suggests archiving when transactions still use it. */
repo_status category_service_delete(database *db, int64_t id, char *err, size_t err_cap);

/* All categories, sorted by kind, then name. Free *out with category_list_free. */
repo_status category_service_list(database *db, category **out, int *count, char *err, size_t err_cap);

#endif /* NUMMUS_CATEGORY_SERVICE_H */
