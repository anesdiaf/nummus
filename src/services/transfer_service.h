#ifndef NUMMUS_TRANSFER_SERVICE_H
#define NUMMUS_TRANSFER_SERVICE_H

#include "models/models.h"
#include "repositories/repository.h"

/* Transfer use cases. A transfer moves money between two accounts; it is not
 * income or expense and does not change income/expense reports. No CUI
 * dependency. */

/* Validates and creates a transfer inside one database transaction. */
repo_status transfer_service_create(database *db, int64_t from_account_id, int64_t to_account_id,
                                    int64_t amount, const char *date, const char *note,
                                    int64_t *out_id, char *err, size_t err_cap);

repo_status transfer_service_delete(database *db, int64_t id, char *err, size_t err_cap);

repo_status transfer_service_get(database *db, int64_t id, transfer *out, char *err, size_t err_cap);

/* All transfers, newest date first. Free *out with transfer_list_free. */
repo_status transfer_service_list(database *db, transfer **out, int *count, char *err, size_t err_cap);

#endif /* NUMMUS_TRANSFER_SERVICE_H */
