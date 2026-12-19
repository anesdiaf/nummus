#ifndef NUMMUS_TRANSFER_REPOSITORY_H
#define NUMMUS_TRANSFER_REPOSITORY_H

#include "models/models.h"
#include "repositories/repository.h"

/* Creates a transfer. in->id is ignored; the new id is written to *out_id
 * when out_id is not NULL. from_account_id and to_account_id must exist and
 * be different. */
repo_status transfer_create(database *db, const transfer *in, int64_t *out_id, char *err, size_t err_cap);

repo_status transfer_get(database *db, int64_t id, transfer *out, char *err, size_t err_cap);

repo_status transfer_delete(database *db, int64_t id, char *err, size_t err_cap);

/* All transfers, newest date first (same date: newest id first).
 * Allocates *out (may be NULL when *count is 0). Free with transfer_list_free. */
repo_status transfer_list(database *db, transfer **out, int *count, char *err, size_t err_cap);
void transfer_list_free(transfer *items);

/* Net transfer amount for one account: incoming minus outgoing sums.
 * Writes 0 when there are no transfers. Uses idx_transfers_from/to_date. */
repo_status transfer_totals_by_account(database *db, int64_t account_id,
                                       int64_t *out_incoming, int64_t *out_outgoing,
                                       char *err, size_t err_cap);

/* Net transfer sums for all transfers strictly before before_date (exclusive)
 * for one account. */
repo_status transfer_totals_before(database *db, int64_t account_id, const char *before_date,
                                   int64_t *out_incoming, int64_t *out_outgoing,
                                   char *err, size_t err_cap);

/* Incoming and outgoing transfer totals for each day with transfers in the
 * inclusive date range from_date..to_date, oldest day first, for one account.
 * Allocates *out (may be NULL when *count is 0). Free with day_totals_free. */
repo_status transfer_daily_totals(database *db, int64_t account_id, const char *from_date,
                                  const char *to_date, day_totals **out, int *count,
                                  char *err, size_t err_cap);

#endif /* NUMMUS_TRANSFER_REPOSITORY_H */
