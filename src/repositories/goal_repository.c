#include "repositories/goal_repository.h"

#include <sqlite3.h>

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void bind_text_or_null(sqlite3_stmt *stmt, int col, const char *s) {
    if (s && s[0]) sqlite3_bind_text(stmt, col, s, -1, SQLITE_TRANSIENT);
    else sqlite3_bind_null(stmt, col);
}

static void read_goal(sqlite3_stmt *stmt, financial_goal *out) {
    out->id = sqlite3_column_int64(stmt, 0);
    snprintf(out->name, sizeof out->name, "%s", (const char *)sqlite3_column_text(stmt, 1));
    const char *desc = (const char *)sqlite3_column_text(stmt, 2);
    snprintf(out->description, sizeof out->description, "%s", desc ? desc : "");
    out->target_amount = sqlite3_column_int64(stmt, 3);
    snprintf(out->currency, sizeof out->currency, "%s", (const char *)sqlite3_column_text(stmt, 4));
    const char *td = (const char *)sqlite3_column_text(stmt, 5);
    snprintf(out->target_date, sizeof out->target_date, "%s", td ? td : "");
    out->status = (goal_status)sqlite3_column_int(stmt, 6);
}

static void read_entry(sqlite3_stmt *stmt, goal_entry *out) {
    out->id = sqlite3_column_int64(stmt, 0);
    out->goal_id = sqlite3_column_int64(stmt, 1);
    out->kind = (goal_entry_kind)sqlite3_column_int(stmt, 2);
    out->amount = sqlite3_column_int64(stmt, 3);
    snprintf(out->date, sizeof out->date, "%s", (const char *)sqlite3_column_text(stmt, 4));
    const char *note = (const char *)sqlite3_column_text(stmt, 5);
    snprintf(out->note, sizeof out->note, "%s", note ? note : "");
}

repo_status goal_create(database *db, const financial_goal *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
        "INSERT INTO financial_goals(name, description, target_amount, currency, target_date, status) VALUES(?, ?, ?, ?, ?, ?);",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_text(stmt, 1, in->name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, in->description, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, in->target_amount);
    sqlite3_bind_text(stmt, 4, in->currency, -1, SQLITE_TRANSIENT);
    bind_text_or_null(stmt, 5, in->target_date);
    sqlite3_bind_int(stmt, 6, (int)in->status);
    rc = sqlite3_step(stmt);
    repo_status st = (rc == SQLITE_DONE) ? REPO_OK : repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    if (st == REPO_OK && out_id) *out_id = sqlite3_last_insert_rowid(db->handle);
    sqlite3_finalize(stmt);
    return st;
}

repo_status goal_get(database *db, int64_t id, financial_goal *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
        "SELECT id, name, description, target_amount, currency, target_date, status FROM financial_goals WHERE id = ?;",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status st;
    if (rc == SQLITE_ROW) { read_goal(stmt, out); st = REPO_OK; }
    else if (rc == SQLITE_DONE) { repo_set_error(err, err_cap, "The goal does not exist."); st = REPO_ERR_NOT_FOUND; }
    else st = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_finalize(stmt);
    return st;
}

repo_status goal_update(database *db, const financial_goal *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
        "UPDATE financial_goals SET name=?, description=?, target_amount=?, currency=?, target_date=?, status=? WHERE id=?;",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_text(stmt, 1, in->name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, in->description, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, in->target_amount);
    sqlite3_bind_text(stmt, 4, in->currency, -1, SQLITE_TRANSIENT);
    bind_text_or_null(stmt, 5, in->target_date);
    sqlite3_bind_int(stmt, 6, (int)in->status);
    sqlite3_bind_int64(stmt, 7, in->id);
    rc = sqlite3_step(stmt);
    repo_status st;
    if (rc == SQLITE_DONE) st = sqlite3_changes(db->handle) > 0 ? REPO_OK : REPO_ERR_NOT_FOUND;
    else st = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_finalize(stmt);
    if (st == REPO_ERR_NOT_FOUND) repo_set_error(err, err_cap, "The goal does not exist.");
    return st;
}

repo_status goal_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "DELETE FROM financial_goals WHERE id = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status st;
    if (rc == SQLITE_DONE) st = sqlite3_changes(db->handle) > 0 ? REPO_OK : REPO_ERR_NOT_FOUND;
    else st = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_finalize(stmt);
    if (st == REPO_ERR_NOT_FOUND) repo_set_error(err, err_cap, "The goal does not exist.");
    return st;
}

repo_status goal_list(database *db, financial_goal **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    *out = NULL; *count = 0;
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
        "SELECT id, name, description, target_amount, currency, target_date, status FROM financial_goals ORDER BY status, id DESC;",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    int cap = 8;
    financial_goal *items = malloc((size_t)cap * sizeof *items);
    if (!items) { sqlite3_finalize(stmt); repo_set_error(err, err_cap, "Not enough memory."); return REPO_ERR_DB; }
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (*count >= cap) {
            int ncap = cap * 2;
            void *n = realloc(items, (size_t)ncap * sizeof *items);
            if (!n) { free(items); sqlite3_finalize(stmt); repo_set_error(err, err_cap, "Not enough memory."); return REPO_ERR_DB; }
            items = n; cap = ncap;
        }
        read_goal(stmt, &items[*count]);
        (*count)++;
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) { free(items); *count = 0; return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap); }
    *out = items;
    return REPO_OK;
}

void goal_list_free(financial_goal *items) { free(items); }

repo_status goal_entry_list(database *db, int64_t goal_id, goal_entry **out, int *count, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out || !count) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    *out = NULL; *count = 0;
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
        "SELECT id, goal_id, kind, amount, date, note FROM goal_entries WHERE goal_id = ? ORDER BY date, id;",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_int64(stmt, 1, goal_id);
    int cap = 8;
    goal_entry *items = malloc((size_t)cap * sizeof *items);
    if (!items) { sqlite3_finalize(stmt); repo_set_error(err, err_cap, "Not enough memory."); return REPO_ERR_DB; }
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (*count >= cap) {
            int ncap = cap * 2;
            void *n = realloc(items, (size_t)ncap * sizeof *items);
            if (!n) { free(items); sqlite3_finalize(stmt); repo_set_error(err, err_cap, "Not enough memory."); return REPO_ERR_DB; }
            items = n; cap = ncap;
        }
        read_entry(stmt, &items[*count]);
        (*count)++;
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) { free(items); *count = 0; return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap); }
    *out = items;
    return REPO_OK;
}

void goal_entry_list_free(goal_entry *items) { free(items); }

repo_status goal_entry_create(database *db, const goal_entry *in, int64_t *out_id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
        "INSERT INTO goal_entries(goal_id, kind, amount, date, note) VALUES(?, ?, ?, ?, ?);",
        -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_int64(stmt, 1, in->goal_id);
    sqlite3_bind_int(stmt, 2, (int)in->kind);
    sqlite3_bind_int64(stmt, 3, in->amount);
    sqlite3_bind_text(stmt, 4, in->date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, in->note, -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    repo_status st = (rc == SQLITE_DONE) ? REPO_OK : repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    if (st == REPO_OK && out_id) *out_id = sqlite3_last_insert_rowid(db->handle);
    sqlite3_finalize(stmt);
    return st;
}

repo_status goal_entry_get(database *db, int64_t id, goal_entry *out, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !out) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
        "SELECT id, goal_id, kind, amount, date, note FROM goal_entries WHERE id = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status st;
    if (rc == SQLITE_ROW) { read_entry(stmt, out); st = REPO_OK; }
    else if (rc == SQLITE_DONE) { repo_set_error(err, err_cap, "The goal entry does not exist."); st = REPO_ERR_NOT_FOUND; }
    else st = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_finalize(stmt);
    return st;
}

repo_status goal_entry_update(database *db, const goal_entry *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle,
        "UPDATE goal_entries SET kind=?, amount=?, date=?, note=? WHERE id=?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_int(stmt, 1, (int)in->kind);
    sqlite3_bind_int64(stmt, 2, in->amount);
    sqlite3_bind_text(stmt, 3, in->date, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, in->note, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 5, in->id);
    rc = sqlite3_step(stmt);
    repo_status st;
    if (rc == SQLITE_DONE) st = sqlite3_changes(db->handle) > 0 ? REPO_OK : REPO_ERR_NOT_FOUND;
    else st = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_finalize(stmt);
    if (st == REPO_ERR_NOT_FOUND) repo_set_error(err, err_cap, "The goal entry does not exist.");
    return st;
}

repo_status goal_entry_delete(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db->handle, "DELETE FROM goal_entries WHERE id = ?;", -1, &stmt, NULL);
    if (rc != SQLITE_OK) return repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_bind_int64(stmt, 1, id);
    rc = sqlite3_step(stmt);
    repo_status st;
    if (rc == SQLITE_DONE) st = sqlite3_changes(db->handle) > 0 ? REPO_OK : REPO_ERR_NOT_FOUND;
    else st = repo_status_from_sqlite(db->handle, rc, NULL, NULL, err, err_cap);
    sqlite3_finalize(stmt);
    if (st == REPO_ERR_NOT_FOUND) repo_set_error(err, err_cap, "The goal entry does not exist.");
    return st;
}
