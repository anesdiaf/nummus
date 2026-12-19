#ifndef NUMMUS_GOAL_REPOSITORY_H
#define NUMMUS_GOAL_REPOSITORY_H

#include "models/models.h"
#include "repositories/repository.h"

/* Creates a goal. in->id is ignored; the new id is written to *out_id when not NULL. */
repo_status goal_create(database *db, const financial_goal *in, int64_t *out_id, char *err, size_t err_cap);

repo_status goal_get(database *db, int64_t id, financial_goal *out, char *err, size_t err_cap);

repo_status goal_update(database *db, const financial_goal *in, char *err, size_t err_cap);

/* Deletes the goal and its entries (cascade). */
repo_status goal_delete(database *db, int64_t id, char *err, size_t err_cap);

/* All goals. Allocates *out (may be NULL when *count is 0). Free with goal_list_free. */
repo_status goal_list(database *db, financial_goal **out, int *count, char *err, size_t err_cap);
void goal_list_free(financial_goal *items);

/* Entries for one goal, oldest first. Allocates *out. Free with goal_entry_list_free. */
repo_status goal_entry_list(database *db, int64_t goal_id, goal_entry **out, int *count, char *err, size_t err_cap);
void goal_entry_list_free(goal_entry *items);

/* Creates an entry. in->id is ignored. */
repo_status goal_entry_create(database *db, const goal_entry *in, int64_t *out_id, char *err, size_t err_cap);

repo_status goal_entry_get(database *db, int64_t id, goal_entry *out, char *err, size_t err_cap);

repo_status goal_entry_update(database *db, const goal_entry *in, char *err, size_t err_cap);

repo_status goal_entry_delete(database *db, int64_t id, char *err, size_t err_cap);

#endif /* NUMMUS_GOAL_REPOSITORY_H */