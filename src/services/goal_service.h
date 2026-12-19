#ifndef NUMMUS_GOAL_SERVICE_H
#define NUMMUS_GOAL_SERVICE_H

#include "models/models.h"
#include "repositories/repository.h"

/* Currency validation: reuse the allowed list. */
repo_status goal_service_create(database *db, financial_goal *in, char *err, size_t err_cap);
repo_status goal_service_update(database *db, financial_goal *in, char *err, size_t err_cap);
repo_status goal_service_archive(database *db, int64_t id, char *err, size_t err_cap);
repo_status goal_service_delete(database *db, int64_t id, char *err, size_t err_cap);

/* Add a contribution or withdrawal. Rejects withdrawals that make the saved
 * amount negative. Returns the new saved amount in *saved_out when not NULL. */
repo_status goal_service_add_entry(database *db, int64_t goal_id, goal_entry_kind kind, int64_t amount,
                                  const char *date, const char *note, int64_t *saved_out,
                                  char *err, size_t err_cap);

/* Update an existing entry. Rejects changes that make the saved amount negative. */
repo_status goal_service_update_entry(database *db, goal_entry *in, char *err, size_t err_cap);

repo_status goal_service_delete_entry(database *db, int64_t id, char *err, size_t err_cap);

/* Saved amount derived from entries. */
int64_t goal_service_saved_amount(const goal_entry *entries, int count);

/* Remaining amount, clamped at 0. */
int64_t goal_service_remaining(int64_t target, int64_t saved);

/* Completion percentage in whole percent, clamped 0..100. */
int goal_service_percent(int64_t target, int64_t saved);

/* Average amount needed per week or per month to reach the target by target_date.
 * Returns false when the estimate cannot be made. Writes 0 when already reached. */
bool goal_service_estimate_weekly(int64_t remaining, const char *target_date, const char *today_iso, int64_t *out);
bool goal_service_estimate_monthly(int64_t remaining, const char *target_date, const char *today_iso, int64_t *out);

#endif /* NUMMUS_GOAL_SERVICE_H */