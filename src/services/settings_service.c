#include "services/settings_service.h"

#include "core/date.h"
#include "repositories/transaction_repository.h"
#include "repositories/account_repository.h"
#include "repositories/category_repository.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static bool is_allowed_currency(const char *s) {
    return s && (strcmp(s, "DZD") == 0 || strcmp(s, "USD") == 0 || strcmp(s, "EUR") == 0);
}
static bool is_allowed_date_format(const char *s) {
    return s && (strcmp(s, "YYYY-MM-DD") == 0 || strcmp(s, "DD/MM/YYYY") == 0 || strcmp(s, "MM/DD/YYYY") == 0);
}

static repo_status set_setting(database *db, const char *key, const char *value, char *err, size_t err_cap) {
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
                                "INSERT INTO settings(key, value) VALUES(?, ?) "
                                "ON CONFLICT(key) DO UPDATE SET value = excluded.value;",
                                -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, value, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    repo_status st = (rc == SQLITE_DONE) ? REPO_OK : repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_finalize(stmt);
    return st;
}

static repo_status get_setting(database *db, const char *key, char *out, size_t cap, char *err, size_t err_cap) {
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "SELECT value FROM settings WHERE key = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    repo_status st = REPO_OK;
    if (rc == SQLITE_ROW) {
        const char *v = (const char *)sqlite3_column_text(stmt, 0);
        snprintf(out, cap, "%s", v ? v : "");
    } else if (rc == SQLITE_DONE) {
        out[0] = '\0';
    } else {
        st = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    }
    sqlite3_finalize(stmt);
    return st;
}

repo_status settings_load(database *db, app_settings *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    snprintf(out->currency, sizeof out->currency, "DZD");
    snprintf(out->date_format, sizeof out->date_format, "YYYY-MM-DD");

    char val[32];
    repo_status st = get_setting(db, "currency", val, sizeof val, err, err_cap);
    if (st != REPO_OK) return st;
    if (is_allowed_currency(val)) snprintf(out->currency, sizeof out->currency, "%s", val);

    st = get_setting(db, "date_format", val, sizeof val, err, err_cap);
    if (st != REPO_OK) return st;
    if (is_allowed_date_format(val)) snprintf(out->date_format, sizeof out->date_format, "%s", val);
    return REPO_OK;
}

repo_status settings_save(database *db, const app_settings *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (!is_allowed_currency(in->currency)) {
        repo_set_error(err, err_cap, "The currency is not supported.");
        return REPO_ERR_INVALID;
    }
    if (!is_allowed_date_format(in->date_format)) {
        repo_set_error(err, err_cap, "The date format is not supported.");
        return REPO_ERR_INVALID;
    }
    repo_status st = set_setting(db, "currency", in->currency, err, err_cap);
    if (st != REPO_OK) return st;
    return set_setting(db, "date_format", in->date_format, err, err_cap);
}

static void csv_write_field(FILE *f, const char *s) {
    fputc('"', f);
    for (const char *p = s ? s : ""; *p; p++) {
        if (*p == '"') fputc('"', f);
        fputc(*p, f);
    }
    fputc('"', f);
}

repo_status settings_export_csv(database *db, const char *out_path, char *err, size_t err_cap) {
    return settings_export_csv_filtered(db, out_path, NULL, NULL, 0, 0, err, err_cap);
}

repo_status settings_export_csv_filtered(database *db, const char *out_path,
                                         const char *from_date, const char *to_date,
                                         int64_t account_id, int type_filter,
                                         char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out_path || !out_path[0]) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }
    if (type_filter < 0 || type_filter > 2) {
        repo_set_error(err, err_cap, "The transaction type filter is not valid.");
        return REPO_ERR_INVALID;
    }
    if (from_date && from_date[0] && !date_text_is_valid(from_date)) {
        repo_set_error(err, err_cap, "The start date is not valid.");
        return REPO_ERR_INVALID;
    }
    if (to_date && to_date[0] && !date_text_is_valid(to_date)) {
        repo_set_error(err, err_cap, "The end date is not valid.");
        return REPO_ERR_INVALID;
    }
    if (from_date && from_date[0] && to_date && to_date[0] && strcmp(from_date, to_date) > 0) {
        repo_set_error(err, err_cap, "The start date must not be after the end date.");
        return REPO_ERR_INVALID;
    }
    if (account_id < 0) {
        repo_set_error(err, err_cap, "The account is not valid.");
        return REPO_ERR_INVALID;
    }
    if (account_id > 0) {
        account a;
        if (account_get(db, account_id, &a, err, err_cap) != REPO_OK) {
            if (err[0] == '\0') repo_set_error(err, err_cap, "The account does not exist.");
            return REPO_ERR_REFERENCE;
        }
    }

    FILE *f = fopen(out_path, "wb");
    if (!f) {
        repo_set_error(err, err_cap, "Cannot create the export file.");
        return REPO_ERR_DB;
    }
    fputs("\xEF\xBB\xBF", f);
    fputs("id,type,amount,account,category,date,note\n", f);

    transaction *items = NULL;
    int count = 0;
    repo_status st = transaction_list(db, &items, &count, err, err_cap);
    if (st != REPO_OK) {
        fclose(f);
        remove(out_path);
        return st;
    }

    account *accounts = NULL; int ac = 0;
    category *cats = NULL; int cc = 0;
    account_list(db, &accounts, &ac, NULL, 0);
    category_list(db, &cats, &cc, NULL, 0);

    for (int i = 0; i < count; i++) {
        const transaction *t = &items[i];
        if (account_id > 0 && t->account_id != account_id) continue;
        if (type_filter == 1 && t->type != TRANSACTION_TYPE_INCOME) continue;
        if (type_filter == 2 && t->type != TRANSACTION_TYPE_EXPENSE) continue;
        if (from_date && from_date[0] && strcmp(t->date, from_date) < 0) continue;
        if (to_date && to_date[0] && strcmp(t->date, to_date) > 0) continue;

        char idbuf[32], amountbuf[32];
        snprintf(idbuf, sizeof idbuf, "%lld", (long long)t->id);
        snprintf(amountbuf, sizeof amountbuf, "%lld", (long long)t->amount);
        const char *acc_name = "";
        for (int j = 0; j < ac; j++) if (accounts[j].id == t->account_id) { acc_name = accounts[j].name; break; }
        const char *cat_name = "";
        if (t->category_id != 0) {
            for (int j = 0; j < cc; j++) if (cats[j].id == t->category_id) { cat_name = cats[j].name; break; }
        }
        csv_write_field(f, idbuf); fputc(',', f);
        csv_write_field(f, t->type == 0 ? "income" : "expense"); fputc(',', f);
        csv_write_field(f, amountbuf); fputc(',', f);
        csv_write_field(f, acc_name); fputc(',', f);
        csv_write_field(f, cat_name); fputc(',', f);
        csv_write_field(f, t->date); fputc(',', f);
        csv_write_field(f, t->note); fputc('\n', f);
    }

    category_list_free(cats);
    account_list_free(accounts);
    transaction_list_free(items);
    fclose(f);
    return REPO_OK;
}

static void make_timestamp(char *out, size_t cap) {
    time_t now = time(NULL);
    struct tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    strftime(out, cap, "%Y%m%d-%H%M%S", &tmv);
}

static bool dir_from_path(const char *path, char *out, size_t cap) {
    size_t len = strlen(path);
    while (len > 0 && path[len - 1] != '/' && path[len - 1] != '\\') len--;
    if (len == 0) return false;
    if (len >= cap) len = cap - 1;
    memcpy(out, path, len);
    out[len] = '\0';
    return true;
}

static bool ensure_dir_simple(const char *path) {
#ifdef _WIN32
    return _mkdir(path) == 0 || errno == EEXIST;
#else
    return mkdir(path, 0700) == 0 || errno == EEXIST;
#endif
}

repo_status settings_backup(database *db, const char *db_path, char *out_path, size_t out_cap, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !db_path || !out_path || out_cap == 0) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }

    char dir[1024];
    if (!dir_from_path(db_path, dir, sizeof dir)) {
        repo_set_error(err, err_cap, "Cannot find the database folder.");
        return REPO_ERR_INVALID;
    }
    char backup_dir[1100];
    snprintf(backup_dir, sizeof backup_dir, "%sbackups", dir);
    ensure_dir_simple(backup_dir);

    char ts[32];
    make_timestamp(ts, sizeof ts);
    snprintf(out_path, out_cap, "%sbackups%cnummus-backup-%s.db", dir,
#ifdef _WIN32
             '\\',
#else
             '/',
#endif
             ts);

    sqlite3 *dest = NULL;
    int rc = sqlite3_open(out_path, &dest);
    if (rc != SQLITE_OK) {
        repo_set_error(err, err_cap, "Cannot create the backup file: %s", dest ? sqlite3_errmsg(dest) : "open failed");
        if (dest) sqlite3_close(dest);
        return REPO_ERR_DB;
    }

    sqlite3_backup *bak = sqlite3_backup_init(dest, "main", db->handle, "main");
    if (!bak) {
        repo_set_error(err, err_cap, "Cannot start the backup: %s", sqlite3_errmsg(dest));
        sqlite3_close(dest);
        remove(out_path);
        return REPO_ERR_DB;
    }
    rc = sqlite3_backup_step(bak, -1);
    if (rc != SQLITE_DONE) {
        repo_set_error(err, err_cap, "Backup failed: %s", sqlite3_errmsg(dest));
        sqlite3_backup_finish(bak);
        sqlite3_close(dest);
        remove(out_path);
        return REPO_ERR_DB;
    }
    sqlite3_backup_finish(bak);
    sqlite3_close(dest);
    return REPO_OK;
}

static bool copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) return false;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return false; }
    char buf[16384];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
    }
    if (ferror(in)) ok = false;
    fclose(in);
    if (fclose(out) != 0) ok = false;
    if (!ok) remove(dst);
    return ok;
}

repo_status settings_restore(database *db, const char *db_path, const char *source_path, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !db_path || !source_path || !source_path[0]) {
        repo_set_error(err, err_cap, "Invalid argument.");
        return REPO_ERR_INVALID;
    }

    sqlite3 *src = NULL;
    int rc = sqlite3_open_v2(source_path, &src, SQLITE_OPEN_READONLY, NULL);
    if (rc != SQLITE_OK) {
        repo_set_error(err, err_cap, "Cannot open the backup file: %s", src ? sqlite3_errmsg(src) : "open failed");
        if (src) sqlite3_close(src);
        return REPO_ERR_DB;
    }
    sqlite3_stmt *stmt = NULL;
    rc = sqlite3_prepare_v2(src, "SELECT name FROM sqlite_master WHERE type='table' AND name='transactions';", -1, &stmt, NULL);
    bool has_tx = false;
    if (rc == SQLITE_OK && sqlite3_step(stmt) == SQLITE_ROW) has_tx = true;
    sqlite3_finalize(stmt);
    sqlite3_close(src);
    if (!has_tx) {
        repo_set_error(err, err_cap, "The selected file is not a valid Nummus database.");
        return REPO_ERR_INVALID;
    }

    char recovery[1200];
    snprintf(recovery, sizeof recovery, "%s.pre-restore.bak", db_path);

    sqlite3 *dest = NULL;
    rc = sqlite3_open(recovery, &dest);
    if (rc != SQLITE_OK) {
        repo_set_error(err, err_cap, "Cannot create a recovery copy: %s", dest ? sqlite3_errmsg(dest) : "open failed");
        if (dest) sqlite3_close(dest);
        return REPO_ERR_DB;
    }
    sqlite3_backup *bak = sqlite3_backup_init(dest, "main", db->handle, "main");
    if (!bak) {
        repo_set_error(err, err_cap, "Cannot create a recovery copy: %s", sqlite3_errmsg(dest));
        sqlite3_close(dest);
        remove(recovery);
        return REPO_ERR_DB;
    }
    rc = sqlite3_backup_step(bak, -1);
    sqlite3_backup_finish(bak);
    sqlite3_close(dest);
    if (rc != SQLITE_DONE) {
        repo_set_error(err, err_cap, "Cannot create a recovery copy.");
        remove(recovery);
        return REPO_ERR_DB;
    }

    sqlite3_close(db->handle);
    db->handle = NULL;

    bool copied = copy_file(source_path, db_path);
    if (!copied) {
        sqlite3_open(db_path, &db->handle);
        repo_set_error(err, err_cap, "Cannot copy the backup file into place. The previous database was kept.");
        if (!db->handle) sqlite3_open(recovery, &db->handle);
        return REPO_ERR_DB;
    }

    rc = sqlite3_open(db_path, &db->handle);
    if (rc != SQLITE_OK) {
        if (db->handle) { sqlite3_close(db->handle); db->handle = NULL; }
        copy_file(recovery, db_path);
        sqlite3_open(db_path, &db->handle);
        repo_set_error(err, err_cap, "The restored database could not be opened. The previous database was put back.");
        return REPO_ERR_DB;
    }

    sqlite3_exec(db->handle, "PRAGMA foreign_keys = ON;", NULL, NULL, NULL);
    sqlite3_busy_timeout(db->handle, 5000);

    return REPO_OK;
}
