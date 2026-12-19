#ifndef NUMMUS_SETTINGS_SERVICE_H
#define NUMMUS_SETTINGS_SERVICE_H

#include "database/database.h"
#include "repositories/repository.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Settings and backup/restore use cases. No CUI dependency. */

typedef struct app_settings {
    char currency[16];
    char date_format[16];
} app_settings;

repo_status settings_load(database *db, app_settings *out, char *err, size_t err_cap);
repo_status settings_save(database *db, const app_settings *in, char *err, size_t err_cap);

/* Exports all transactions to a CSV file at out_path. Returns the path used. */
repo_status settings_export_csv(database *db, const char *out_path, char *err, size_t err_cap);

/* Filtered export. from_date/to_date may be NULL or empty for all dates.
 * account_id 0 means all accounts. type_filter: 0 = all, 1 = income, 2 = expense. */
repo_status settings_export_csv_filtered(database *db, const char *out_path,
                                         const char *from_date, const char *to_date,
                                         int64_t account_id, int type_filter,
                                         char *err, size_t err_cap);

/* Creates a safe backup copy of the open database. Writes the backup path into
 * out_path. The backup is made with SQLite's online backup API. */
repo_status settings_backup(database *db, const char *db_path, char *out_path, size_t out_cap, char *err, size_t err_cap);

/* Restores from source_path. Validates the source, keeps a recovery copy of the
 * current database, replaces it, and reopens. On failure the previous database
 * is put back when possible. */
repo_status settings_restore(database *db, const char *db_path, const char *source_path, char *err, size_t err_cap);

#endif /* NUMMUS_SETTINGS_SERVICE_H */