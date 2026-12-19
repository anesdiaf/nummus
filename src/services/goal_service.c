#include "services/goal_service.h"

#include "core/date.h"
#include "repositories/goal_repository.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool is_allowed_currency(const char *s) {
    return s && (strcmp(s, "DZD") == 0 || strcmp(s, "USD") == 0 || strcmp(s, "EUR") == 0);
}

/* Convert a civil date to days since 1970-01-01 (proleptic Gregorian). */
static int64_t days_from_civil(int y, int m, int d) {
    int64_t yy = y;
    if (m <= 2) { yy -= 1; m += 9; } else { m -= 3; }
    int64_t era = (yy >= 0 ? yy : yy - 399) / 400;
    int64_t yoe = yy - era * 400;
    int64_t doy = (153 * m + 2) / 5 + d - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static int64_t saved_from_entries_excluding(const goal_entry *entries, int count, int64_t exclude_id) {
    int64_t saved = 0;
    for (int i = 0; i < count; i++) {
        if (entries[i].id == exclude_id) continue;
        if (entries[i].kind == GOAL_ENTRY_CONTRIBUTION) saved += entries[i].amount;
        else saved -= entries[i].amount;
    }
    return saved;
}

repo_status goal_service_create(database *db, financial_goal *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    if (in->name[0] == '\0') { repo_set_error(err, err_cap, "Enter a goal name."); return REPO_ERR_INVALID; }
    if (in->target_amount <= 0) { repo_set_error(err, err_cap, "The target amount must be positive."); return REPO_ERR_INVALID; }
    if (!is_allowed_currency(in->currency)) { repo_set_error(err, err_cap, "The currency is not supported."); return REPO_ERR_INVALID; }
    if (in->target_date[0] && !date_text_is_valid(in->target_date)) { repo_set_error(err, err_cap, "The target date is not valid."); return REPO_ERR_INVALID; }
    if (in->status < 0 || in->status > 3) in->status = GOAL_STATUS_ACTIVE;
    return goal_create(db, in, &in->id, err, err_cap);
}

repo_status goal_service_update(database *db, financial_goal *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    if (in->name[0] == '\0') { repo_set_error(err, err_cap, "Enter a goal name."); return REPO_ERR_INVALID; }
    if (in->target_amount <= 0) { repo_set_error(err, err_cap, "The target amount must be positive."); return REPO_ERR_INVALID; }
    if (!is_allowed_currency(in->currency)) { repo_set_error(err, err_cap, "The currency is not supported."); return REPO_ERR_INVALID; }
    if (in->target_date[0] && !date_text_is_valid(in->target_date)) { repo_set_error(err, err_cap, "The target date is not valid."); return REPO_ERR_INVALID; }
    return goal_update(db, in, err, err_cap);
}

repo_status goal_service_archive(database *db, int64_t id, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    financial_goal g;
    repo_status st = goal_get(db, id, &g, err, err_cap);
    if (st != REPO_OK) return st;
    g.status = GOAL_STATUS_ARCHIVED;
    return goal_update(db, &g, err, err_cap);
}

repo_status goal_service_delete(database *db, int64_t id, char *err, size_t err_cap) {
    return goal_delete(db, id, err, err_cap);
}

int64_t goal_service_saved_amount(const goal_entry *entries, int count) {
    int64_t saved = 0;
    for (int i = 0; i < count; i++) {
        if (entries[i].kind == GOAL_ENTRY_CONTRIBUTION) saved += entries[i].amount;
        else saved -= entries[i].amount;
    }
    return saved;
}

int64_t goal_service_remaining(int64_t target, int64_t saved) {
    int64_t r = target - saved;
    return r < 0 ? 0 : r;
}

int goal_service_percent(int64_t target, int64_t saved) {
    if (target <= 0) return 0;
    /* Avoid overflow: compute in 128-bit? Use __int128 if available, else careful. */
    long double pct = (long double)saved * 100.0L / (long double)target;
    if (pct < 0.0L) pct = 0.0L;
    if (pct > 100.0L) pct = 100.0L;
    return (int)pct;
}

repo_status goal_service_add_entry(database *db, int64_t goal_id, goal_entry_kind kind, int64_t amount,
                                  const char *date, const char *note, int64_t *saved_out,
                                  char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    if (amount <= 0) { repo_set_error(err, err_cap, "The amount must be positive."); return REPO_ERR_INVALID; }
    if (!date || !date_text_is_valid(date)) { repo_set_error(err, err_cap, "The date is not valid."); return REPO_ERR_INVALID; }
    if (kind != GOAL_ENTRY_CONTRIBUTION && kind != GOAL_ENTRY_WITHDRAWAL) { repo_set_error(err, err_cap, "The entry type is not valid."); return REPO_ERR_INVALID; }

    financial_goal g;
    repo_status st = goal_get(db, goal_id, &g, err, err_cap);
    if (st != REPO_OK) return st;

    goal_entry *entries = NULL; int count = 0;
    st = goal_entry_list(db, goal_id, &entries, &count, err, err_cap);
    if (st != REPO_OK) return st;
    int64_t saved = goal_service_saved_amount(entries, count);

    int64_t new_saved = saved;
    if (kind == GOAL_ENTRY_CONTRIBUTION) new_saved += amount;
    else new_saved -= amount;
    goal_entry_list_free(entries);
    if (new_saved < 0) { repo_set_error(err, err_cap, "The withdrawal would make the saved amount negative."); return REPO_ERR_INVALID; }

    goal_entry e;
    memset(&e, 0, sizeof e);
    e.goal_id = goal_id;
    e.kind = kind;
    e.amount = amount;
    snprintf(e.date, sizeof e.date, "%s", date);
    snprintf(e.note, sizeof e.note, "%s", note ? note : "");
    st = goal_entry_create(db, &e, &e.id, err, err_cap);
    if (st == REPO_OK && saved_out) *saved_out = new_saved;
    return st;
}

repo_status goal_service_update_entry(database *db, goal_entry *in, char *err, size_t err_cap) {
    if (err && err_cap > 0) err[0] = '\0';
    if (!db || !db->handle || !in) { repo_set_error(err, err_cap, "Invalid argument."); return REPO_ERR_INVALID; }
    if (in->amount <= 0) { repo_set_error(err, err_cap, "The amount must be positive."); return REPO_ERR_INVALID; }
    if (in->kind != GOAL_ENTRY_CONTRIBUTION && in->kind != GOAL_ENTRY_WITHDRAWAL) { repo_set_error(err, err_cap, "The entry type is not valid."); return REPO_ERR_INVALID; }
    if (!date_text_is_valid(in->date)) { repo_set_error(err, err_cap, "The date is not valid."); return REPO_ERR_INVALID; }

    goal_entry old;
    repo_status st = goal_entry_get(db, in->id, &old, err, err_cap);
    if (st != REPO_OK) return st;

    goal_entry *entries = NULL; int count = 0;
    st = goal_entry_list(db, old.goal_id, &entries, &count, err, err_cap);
    if (st != REPO_OK) return st;
    int64_t base = saved_from_entries_excluding(entries, count, old.id);
    goal_entry_list_free(entries);

    int64_t new_saved = base;
    if (in->kind == GOAL_ENTRY_CONTRIBUTION) new_saved += in->amount;
    else new_saved -= in->amount;
    if (new_saved < 0) { repo_set_error(err, err_cap, "The change would make the saved amount negative."); return REPO_ERR_INVALID; }

    in->goal_id = old.goal_id;
    return goal_entry_update(db, in, err, err_cap);
}

repo_status goal_service_delete_entry(database *db, int64_t id, char *err, size_t err_cap) {
    return goal_entry_delete(db, id, err, err_cap);
}

static bool parse_date(const char *s, int *y, int *m, int *d) {
    if (!date_text_is_valid(s)) return false;
    if (!s || strlen(s) != 10 || s[4] != '-' || s[7] != '-') return false;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) continue;
        if (s[i] < '0' || s[i] > '9') return false;
    }
    *y = (s[0]-'0')*1000 + (s[1]-'0')*100 + (s[2]-'0')*10 + (s[3]-'0');
    *m = (s[5]-'0')*10 + (s[6]-'0');
    *d = (s[8]-'0')*10 + (s[9]-'0');
    return true;
}

bool goal_service_estimate_weekly(int64_t remaining, const char *target_date, const char *today_iso, int64_t *out) {
    if (!out) return false;
    *out = 0;
    if (remaining <= 0) return true;
    int ty, tm, td, cy, cm, cd;
    if (!parse_date(target_date, &ty, &tm, &td)) return false;
    if (!parse_date(today_iso, &cy, &cm, &cd)) return false;
    int64_t target_days = days_from_civil(ty, tm, td);
    int64_t today_days = days_from_civil(cy, cm, cd);
    int64_t diff = target_days - today_days;
    if (diff <= 0) return false;
    int64_t weeks = diff / 7;
    if (weeks < 1) weeks = 1;
    *out = (remaining + weeks - 1) / weeks;
    return true;
}

bool goal_service_estimate_monthly(int64_t remaining, const char *target_date, const char *today_iso, int64_t *out) {
    if (!out) return false;
    *out = 0;
    if (remaining <= 0) return true;
    int ty, tm, td, cy, cm, cd;
    if (!parse_date(target_date, &ty, &tm, &td)) return false;
    if (!parse_date(today_iso, &cy, &cm, &cd)) return false;
    int64_t target_days = days_from_civil(ty, tm, td);
    int64_t today_days = days_from_civil(cy, cm, cd);
    int64_t diff = target_days - today_days;
    if (diff <= 0) return false;
    int64_t months = diff / 30;
    if (months < 1) months = 1;
    *out = (remaining + months - 1) / months;
    return true;
}
